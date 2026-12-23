/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "nettrafficfilter_redirect_manager.h"
#include "net_manager_constants.h"
#include "net_trafficfilter_type.h"
#include "netfirewall_hisysevent.h"
#include "netmgr_ext_log_wrapper.h"
#include "nettrafficfilter_iptables_command_builder.h"
#include "nettrafficfilter_redirect_manager_tproxy.h"
#include "nettrafficfilter_tproxy_resource_allocator.h"
#include "netsys_controller.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <securec.h>
#include <sstream>

namespace OHOS {
namespace NetManagerStandard {

bool HasUdpRuleInRules(const std::vector<TrafficFilterRedirectRule>& rules)
{
    for (const auto& rule : rules) {
        if (rule.protocol_ == NETTRAFFICFILTER_PROTO_UDP) {
            return true;
        }
    }
    return false;
}

/* ============================================================
 * family 显式转换（规则匹配面/builder 命令分发用，禁止裸枚举混传）
 *   内部枚举域：  TrafficFilterIPFamily::IP_FAMILY_V4=1 / V6=2 / V4V6=3
 *   内核域：     AF_INET=2 / AF_INET6=10
 * （监听 socket 族=首条 UDP 规则族：经 ToKernelFamily 得 AF_*，
 *   存 TproxyResource.family，§2.5.4）
 * ============================================================ */
int32_t ToKernelFamily(TrafficFilterIPFamily family)
{
    return (family == TrafficFilterIPFamily::IP_FAMILY_V6) ? AF_INET6 : AF_INET;
}

TrafficFilterIPFamily ToInternalFamily(int32_t kernelFamily)
{
    return (kernelFamily == AF_INET6) ? TrafficFilterIPFamily::IP_FAMILY_V6
                                      : TrafficFilterIPFamily::IP_FAMILY_V4;
}

constexpr const char *PAUSE_MARKER = "NETFIREWALL_PAUSE_MARKER";

/* UDP 双链暂停/恢复：_PRE/_OUT 链头各插/删一条 -j RETURN 标记。
 * 插入用 -I（位置 1），删除不能带位置；规则本身保留在 RETURN 之后。 */
void BuildTproxyPauseReturnCommands(const std::string &chainBase, bool insert,
    std::vector<std::string> &outCmds)
{
    // 循环外构造一次，避免每轮迭代重复生成临时 string。
    const std::string marker = PAUSE_MARKER;
    for (const char *suffix : {"_PRE", "_OUT"}) {
        std::string chain = chainBase + suffix;
        if (insert) {
            outCmds.push_back("-t mangle -I " + chain + " 1 -j RETURN -m comment --comment " + marker);
        } else {
            outCmds.push_back("-t mangle -D " + chain + " -j RETURN -m comment --comment " + marker);
        }
    }
}

namespace {
constexpr uint32_t IP_RULE_PRIORITY = 200;   // 远早于 main 表 32766
/* ip 命令必须用绝对路径：底层 ForkExec 以 execv(args[0]) 执行，不做 PATH 查找，
 * 传裸 "ip" 会 execv 失败（子进程非 0 退出），此前该失败被吞掉，
 * 导致接口返回成功但 ip rule / ip route 实际未下发。 */
constexpr const char *IP_CMD_PATH = "/system/bin/ip";
constexpr int32_t  IP_CMD_LEN_MAX = 256;
constexpr size_t   IP_RULE_OP_LEN = sizeof(" rule add ") - 1;  // " rule add " / " rule del "
constexpr uint32_t TPROXY_MARK_MASK = 0x1FE00000;  // bit21-28，避开 netId 低16位
/* 端口被抢占时换号重试上限：可接受偶发冲突，但不能无限循环 */
constexpr int32_t  PORT_BIND_RETRY_MAX = 8;
constexpr uint32_t TPROXY_TABLE_ID_MIN = 900;
constexpr uint32_t TPROXY_TABLE_ID_MAX = 1155;

struct TproxyRouteResidual {
    uint32_t mark = 0;
    uint32_t tableId = 0;
};

struct TproxyResidualSnapshot {
    std::set<std::string> chainBases;
    std::vector<TproxyRouteResidual> routes;
};

bool IsDecimalToken(const std::string &token)
{
    if (token.empty()) {
        return false;
    }
    for (char ch : token) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

/* 仅接受本功能生成的链名，拒绝其他 TR_ 链及任意异常 token。 */
bool ExtractTproxyChainBase(const std::string &chainName, std::string &chainBase)
{
    constexpr const char *prefix = "TR_";
    constexpr size_t prefixLen = sizeof("TR_") - 1;
    constexpr const char *group = "_GRP_";
    constexpr size_t groupLen = sizeof("_GRP_") - 1;
    constexpr size_t suffixLen = 4; // _PRE / _OUT
    if (chainName.size() <= suffixLen || chainName.compare(0, prefixLen, prefix) != 0) {
        return false;
    }
    const size_t suffixPos = chainName.size() - suffixLen;
    if (chainName.compare(suffixPos, suffixLen, "_PRE") != 0 &&
        chainName.compare(suffixPos, suffixLen, "_OUT") != 0) {
        return false;
    }
    const size_t groupPos = chainName.find(group, prefixLen);
    if (groupPos == std::string::npos || groupPos == prefixLen ||
        groupPos + groupLen >= suffixPos) {
        return false;
    }
    if (!IsDecimalToken(chainName.substr(prefixLen, groupPos - prefixLen)) ||
        !IsDecimalToken(chainName.substr(groupPos + groupLen,
            suffixPos - groupPos - groupLen))) {
        return false;
    }
    chainBase = chainName.substr(0, suffixPos);
    return true;
}

void CollectTproxyChains(const std::string &snapshot, std::set<std::string> &chainBases)
{
    std::istringstream lines(snapshot);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream input(line);
        std::string operation;
        std::string firstChain;
        if (!(input >> operation >> firstChain) ||
            (operation != "-N" && operation != "-A" && operation != "-I")) {
            continue;
        }
        std::string chainBase;
        if (ExtractTproxyChainBase(firstChain, chainBase)) {
            chainBases.insert(chainBase);
        }
        std::string token;
        while (input >> token) {
            if (token != "-j") {
                continue;
            }
            std::string target;
            if ((input >> target) && ExtractTproxyChainBase(target, chainBase)) {
                chainBases.insert(chainBase);
            }
        }
    }
}

bool ParseUint32(const std::string &token, uint32_t &value)
{
    if (token.empty()) {
        return false;
    }
    char *end = nullptr;
    errno = 0;
    unsigned long parsed = std::strtoul(token.c_str(), &end, 0);
    if (errno != 0 || end != token.c_str() + token.size() || parsed > UINT32_MAX) {
        return false;
    }
    value = static_cast<uint32_t>(parsed);
    return true;
}

/* 只识别：priority 200 + from all + fwmark bit21-28/完整掩码 + table 900-1155。 */
bool ParseTproxyRoute(const std::string &line, TproxyRouteResidual &route)
{
    constexpr size_t priorityPos = 0;
    constexpr size_t fromPos = 1;
    constexpr size_t allPos = 2;
    constexpr size_t optionPos = 3;
    constexpr size_t minTokenCount = optionPos + 1;

    std::istringstream input(line);
    std::vector<std::string> tokens;
    std::string token;
    while (input >> token) {
        tokens.push_back(token);
    }
    if (tokens.size() < minTokenCount || tokens[fromPos] != "from" || tokens[allPos] != "all") {
        return false;
    }
    std::string priority = tokens[priorityPos];
    if (!priority.empty() && priority.back() == ':') {
        priority.pop_back();
    }
    uint32_t priorityValue = 0;
    if (!ParseUint32(priority, priorityValue) || priorityValue != IP_RULE_PRIORITY) {
        return false;
    }

    bool hasMark = false;
    bool hasTable = false;
    for (size_t i = optionPos; i < tokens.size(); ++i) {
        if (tokens[i] == "fwmark" && i + 1 < tokens.size()) {
            const std::string markAndMask = tokens[++i];
            const size_t slash = markAndMask.find('/');
            if (slash == std::string::npos) {
                return false;
            }
            uint32_t mask = 0;
            if (!ParseUint32(markAndMask.substr(0, slash), route.mark) ||
                !ParseUint32(markAndMask.substr(slash + 1), mask) || mask != TPROXY_MARK_MASK) {
                return false;
            }
            hasMark = true;
        } else if ((tokens[i] == "lookup" || tokens[i] == "table") && i + 1 < tokens.size()) {
            if (!ParseUint32(tokens[++i], route.tableId)) {
                return false;
            }
            hasTable = true;
        }
    }
    return hasMark && hasTable && route.mark != 0 &&
        TproxyResourceAllocator::IsPreferredMarkValid(route.mark) &&
        route.tableId >= TPROXY_TABLE_ID_MIN && route.tableId <= TPROXY_TABLE_ID_MAX;
}

void CollectTproxyRoutes(const std::string &snapshot, std::vector<TproxyRouteResidual> &routes)
{
    std::istringstream lines(snapshot);
    std::string line;
    while (std::getline(lines, line)) {
        TproxyRouteResidual route;
        if (ParseTproxyRoute(line, route)) {
            routes.push_back(route);
        }
    }
}

int32_t QueryTproxyResidual(uint8_t family, TproxyResidualSnapshot &snapshot)
{
    std::string output;
    const auto ipType = family == AF_INET6 ? NetsysNative::IptablesType::IPTYPE_IPV6
                                           : NetsysNative::IptablesType::IPTYPE_IPV4;
    int32_t ret = NetsysController::GetInstance().SetIptablesCommandForRes(
        "-t mangle -S", output, ipType);
    if (ret != NETMANAGER_SUCCESS) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    CollectTproxyChains(output, snapshot.chainBases);

    output.clear();
    const std::string ipCmd = family == AF_INET6 ? std::string(IP_CMD_PATH) + " -6" : IP_CMD_PATH;
    ret = NetsysController::GetInstance().SetIpCommandForRes(ipCmd + " rule show", output);
    if (ret != NETMANAGER_SUCCESS) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    CollectTproxyRoutes(output, snapshot.routes);
    return TRAFFICFILTER_OK;
}

bool HasTproxyResidual(const TproxyResidualSnapshot &snapshot)
{
    return !snapshot.chainBases.empty() || !snapshot.routes.empty();
}

/** 生成 ip 命令的逆操作（只处理 rule add / route add 两种形态） */
std::string MakeIpRollbackCommand(const std::string &cmd, uint32_t tableId)
{
    char buf[IP_CMD_LEN_MAX];
    if (cmd.find(" rule add ") != std::string::npos) {
        std::string del = cmd;
        del.replace(del.find(" rule add "), IP_RULE_OP_LEN, " rule del ");
        // 删除时不需要 priority，截断掉尾部 " priority N"
        size_t pos = del.find(" priority ");
        if (pos != std::string::npos) {
            del.erase(pos);
        }
        return del;
    }
    if (cmd.find(" route add ") != std::string::npos) {
        // 表为本 redirector 独享，flush 等价且不受 route 形态影响
        const bool isV6 = cmd.find(std::string(IP_CMD_PATH) + " -6 ") == 0;
        const std::string ipCmd = isV6 ? std::string(IP_CMD_PATH) + " -6" : IP_CMD_PATH;
        if (snprintf_s(buf, sizeof(buf), sizeof(buf) - 1, "%s route flush table %u",
            ipCmd.c_str(), tableId) < 0) {
            NETMGR_EXT_LOG_E("MakeIpRollbackCommand snprintf_s failed");
            return "";
        }
        return buf;
    }
    return "";
}

/** 逆序撤销已下发的 ip 命令（失败路径统一出口） */
void RollbackIpCommands(const std::vector<std::string> &applied, uint32_t tableId)
{
    std::string respond;
    for (auto rit = applied.rbegin(); rit != applied.rend(); ++rit) {
        std::string del = MakeIpRollbackCommand(*rit, tableId);
        if (del.empty()) {
            continue;
        }
        (void)NetsysController::GetInstance().SetIpCommandForRes(del, respond);
    }
}
} // namespace

/* SA 8300 重启后的唯一恢复入口：首次 UDP Add 串行发现、清理并复核。
 * 不在 OnStart 自动执行，不做持久化；任何一步失败都保持 pending，拒绝新资源。 */
int32_t NetTrafficFilterRedirectManager::EnsureSa8300TproxyRecovery()
{
    std::lock_guard<ffrt::mutex> recoveryLock(recoveryMutex_);
    if (!recoveryPending_) {
        return TRAFFICFILTER_OK;
    }

    for (uint8_t family : {static_cast<uint8_t>(AF_INET), static_cast<uint8_t>(AF_INET6)}) {
        TproxyResidualSnapshot snapshot;
        if (QueryTproxyResidual(family, snapshot) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("SA8300 recovery query failed, family=%{public}u", family);
            return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
        }

        const auto cmdFamily = ToInternalFamily(family);
        for (const auto &chainBase : snapshot.chainBases) {
            std::vector<std::string> delCmds;
            NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainDeleteCommands(chainBase, delCmds);
            for (const auto &cmd : delCmds) {
                // 删链/摘链对半套残留不是全成功场景；最终以重新查询零残留为准。
                (void)NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(cmd, cmdFamily);
            }
        }
        for (const auto &route : snapshot.routes) {
            (void)CleanupPolicyRouting(route.mark, route.tableId, family);
        }
    }

    for (uint8_t family : {static_cast<uint8_t>(AF_INET), static_cast<uint8_t>(AF_INET6)}) {
        TproxyResidualSnapshot remaining;
        if (QueryTproxyResidual(family, remaining) != TRAFFICFILTER_OK || HasTproxyResidual(remaining)) {
            NETMGR_EXT_LOG_E("SA8300 recovery residual remains, family=%{public}u", family);
            return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
        }
    }

    int32_t ret = NetsysController::GetInstance().TproxySocketCloseAll();
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SA8300 recovery CloseAll failed, ret=%{public}d", ret);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    recoveryPending_ = false;
    NETMGR_EXT_LOG_I("SA8300 UDP TPROXY residual recovery completed");
    return TRAFFICFILTER_OK;
}

/**
 * 确保 redirector 的 TPROXY 监听资源就绪（惰性申请，幂等）。
 *
 * 调用时机：AddRedirectRule 处理该 redirector 的 UDP 规则时
 * （调用点：AddRedirectRule 流程 :747 校验通过后、builder 拼规则前）。
 * 按族单建口径（§2.5.4/§4.5）：监听 socket 族由首条 UDP 规则的 dstIp 声明
 * （经 ToKernelFamily 得 AF_*），存 TproxyResource.family 并传 base 建
 * socket；后续 UDP 规则族与首条不一致时拒绝（INVALID_PARAM，分族管理
 * 请另建 redirector，见族一致性校验）。
 *
 * 锁纪律（udp.md §7.6）：
 *   - manager.mutex_ 仅用于查找 redirectors_ 表（读操作），不持锁做 IPC；
 *   - 同一 redirector 的 Ensure/Destroy 由 redirector->ruleMutex_ 串行化；
 *   - IPC（Acquire / TproxySocketOpen / SetPolicyRouting）全程不持
 *     manager.mutex_，仅持 redirector->ruleMutex_；
 *   - 写回资源前二次检查 redirector 是否仍在表中（防 Destroy 穿插导致
 *     孤儿资源泄漏）。
 */
namespace {
/* EnsureTproxyResource 3.1：三项资源统一分配（udp.md §4.3），失败不留半套 */
int32_t AcquireTproxyResources(const TrafficFilterRedirectRule &rule, uint8_t resourceFamily,
    TproxyResourceRes &allocated)
{
    const uint32_t preferredMark = rule.tproxyMark_;
    const uint32_t preferredTableId = rule.tproxyTableId_;
    const uint16_t preferredPort = rule.tproxyLocalPort_;
    if (!TproxyResourceAllocator::GetInstance().Acquire(allocated, resourceFamily, preferredMark,
        preferredTableId, preferredPort)) {
        NETMGR_EXT_LOG_E("EnsureTproxyResource: Acquire(mark/tableId/port) failed or exhausted, "
                         "preferred mark=0x%{public}x table=%{public}u port=%{public}u",
                         preferredMark, preferredTableId, preferredPort);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return TRAFFICFILTER_OK;
}

/* EnsureTproxyResource 3.2：base 严格 bind 试探端口建透明 socket（udp.md §10.4）。
 * 端口被抢（EADDRINUSE）且应用未显式指定端口时重新探测换号重试；
 * 失败时统一埋点并回收已分配资源，调用方仅需透传返回码。
 * family / tproxyId / tproxyFd 走 allocated 承载，避免层层透传。 */
int32_t OpenTproxySocketWithRetry(const std::string &redirectorId, int32_t ownerUid,
    TproxyResourceRes &allocated, uint16_t preferredPort)
{
    int32_t ret = NETMANAGER_ERR_TPROXY_PORT_BIND;
    const uint8_t resourceFamily = allocated.family;
    int32_t &tproxyId = allocated.tproxyId;
    int32_t &tproxyFd = allocated.tproxyFd;
    for (int32_t attempt = 0; attempt < PORT_BIND_RETRY_MAX; ++attempt) {
        ret = NetsysController::GetInstance().TproxySocketOpen(
            allocated.localPort, resourceFamily, tproxyId, tproxyFd);
        if (ret == NETMANAGER_SUCCESS) {
            break;
        }
        if (ret != NETMANAGER_ERR_TPROXY_PORT_BIND || preferredPort != 0) {
            break;  // 非端口占用（无权限/非法族等）或应用指定端口，重试无意义
        }
        uint16_t nextPort = TproxyResourceAllocator::GetInstance().ProbeFreePort(resourceFamily);
        if (nextPort == 0) {
            break;  // 无可用的可探测端口
        }
        allocated.localPort = nextPort;
    }
    if (ret != NETMANAGER_SUCCESS || tproxyFd < 0) {
        NETMGR_EXT_LOG_E("TproxySocketOpen failed, ret=%{public}d port=%{public}u",
                         ret, allocated.localPort);
        NetFirewallHisysEvent::SendTproxySocketOpenReport(redirectorId, ownerUid,
            0, 0, resourceFamily, ret);
        TproxyResourceAllocator::GetInstance().Release(allocated);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return TRAFFICFILTER_OK;
}
} // namespace

/* EnsureTproxyResource 阶段一：manager.mutex_ 内仅取 redirector 指针
 * （不持 ruleMutex_，不做 IPC） */
bool NetTrafficFilterRedirectManager::FindRedirectorById(const std::string& redirectorId,
    std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = redirectors_.find(redirectorId);
    if (it == redirectors_.end()) {
        return false;
    }
    redirector = it->second;
    return true;
}

/* TPROXY 资源失败回滚：关 socket/按需清策略路由/回收位图。
 * 全部上下文走 allocated 承载，cleanupPolicy 仅在策略路由已成功下发后的失败路径置 true。 */
void NetTrafficFilterRedirectManager::RollbackTproxyAllocation(const TproxyResourceRes& allocated,
    bool cleanupPolicy)
{
    if (allocated.tproxyFd >= 0) {
        close(allocated.tproxyFd);
    }
    if (allocated.tproxyId >= 0 && allocated.backendGeneration != 0 &&
        allocated.backendGeneration == NetsysController::GetInstance().GetTproxyBackendGeneration()) {
        (void)NetsysController::GetInstance().TproxySocketClose(allocated.tproxyId);
    }
    if (cleanupPolicy) {
        (void)CleanupPolicyRouting(allocated.mark, allocated.tableId, allocated.family);
    }
    TproxyResourceAllocator::GetInstance().Release(allocated);
}

/* EnsureTproxyResource 阶段四+五：写回前二次确认 redirector 仍在表中（防
 * Destroy 在 IPC 窗口内将其从 redirectors_ 删除，导致资源孤儿泄漏），
 * 确认后写回资源并埋点。阶段四为 ruleMutex_ 外层嵌套 manager.mutex_ 的
 * 短临界区；全局无「持 manager.mutex_ 再取 ruleMutex_」路径，无 ABBA 死锁。
 * 全部上下文走 allocated 承载。 */
int32_t NetTrafficFilterRedirectManager::CommitTproxyResource(const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const TproxyResourceRes& allocated)
{
    bool redirectorExists = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        redirectorExists = it != redirectors_.end() && it->second != nullptr && it->second == redirector;
    }
    if (!redirectorExists) {
        RollbackTproxyAllocation(allocated, true);
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }

    // 阶段五：写回资源（持 ruleMutex_，只改内存结构）
    const uint8_t resourceFamily = allocated.family;
    const int32_t tproxyId = allocated.tproxyId;
    const int32_t tproxyFd = allocated.tproxyFd;
    auto &res = const_cast<TproxyResource &>(redirector->GetTproxyResource());
    res.tproxyId = tproxyId;
    res.tproxyFd = tproxyFd;
    res.proxyPort = allocated.localPort;
    res.family = resourceFamily;
    res.tproxyMark = allocated.mark;
    res.tableId = allocated.tableId;
    res.backendGeneration = allocated.backendGeneration;
    res.recoveryNeeded = false;
    res.valid = true;
    NetFirewallHisysEvent::SendTproxySocketOpenReport(redirectorId, redirector->GetCallingUid(),
        allocated.mark, allocated.localPort, resourceFamily, TRAFFICFILTER_OK);
    NETMGR_EXT_LOG_I("EnsureTproxyResource ok: redirector=%{public}s port=%{public}u "
                     "mark=0x%{public}x table=%{public}u family=%{public}u",
                     redirectorId.c_str(), allocated.localPort, allocated.mark,
                     allocated.tableId, resourceFamily);
    return TRAFFICFILTER_OK;
}

/* 调用方已持 ruleMutex_。按 ext 保存的规则快照重建双链、跳链和暂停标记。 */
int32_t NetTrafficFilterRedirectManager::RebuildTproxyDataPlaneLocked(
    const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const TproxyResource& res)
{
    const std::string chainBase = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
        redirector->GetCallingUid(), redirector->GetGroupId());
    const auto family = ToInternalFamily(res.family);
    std::vector<std::string> chainCmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainCreateCommands(chainBase, res, chainCmds);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end() || it->second != redirector) {
            return TRAFFICFILTER_ERROR_NOT_FOUND;
        }
        NetTrafficFilterIptablesCommandBuilder::BuildTproxyJumpCommands(
            chainBase, CalcUdpJumpPosition(redirectorId, redirector->GetPriority(), family), chainCmds);
    }
    if (AppendRulesAtomic(chainCmds, family) != TRAFFICFILTER_OK) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }

    const bool shouldPause = redirector->IsPaused() || !isGloballyEnabled_.load();
    if (shouldPause) {
        std::vector<std::string> pauseCmds;
        BuildTproxyPauseReturnCommands(chainBase, true, pauseCmds);
        if (AppendRulesAtomic(pauseCmds, family) != TRAFFICFILTER_OK) {
            return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
        }
    }

    std::vector<std::string> ruleCmds;
    for (const auto &rule : redirector->GetSortedRules()) {
        if (rule.protocol_ == NETTRAFFICFILTER_PROTO_UDP) {
            NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(
                rule, res, chainBase, static_cast<uint32_t>(redirector->GetCallingUid()), ruleCmds);
        }
    }
    if (!ruleCmds.empty() && AppendRulesAtomic(ruleCmds, family) != TRAFFICFILTER_OK) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (!isGloballyEnabled_.load()) {
        redirector->SetPaused(true);
    }
    return TRAFFICFILTER_OK;
}

/* 恢复时关闭 ext 本地缓存 fd 并复位 id/fd；旧代次 base id 绝不 Close。 */
void NetTrafficFilterRedirectManager::CloseLocalTproxyFd(TproxyResource& ctxRes)
{
    if (ctxRes.tproxyFd >= 0) {
        close(ctxRes.tproxyFd);
    }
    ctxRes.tproxyFd = -1;
    ctxRes.tproxyId = -1;
}

/* 仅当代次未变时才允许 Close 新 id，防止服务再次重启后误关无关资源。 */
void NetTrafficFilterRedirectManager::RollbackNewTproxySocket(uint64_t generation,
    int32_t& newId, int32_t& newFd)
{
    if (newFd >= 0) {
        close(newFd);
        newFd = -1;
    }
    if (newId >= 0 && NetsysController::GetInstance().GetTproxyBackendGeneration() == generation) {
        (void)NetsysController::GetInstance().TproxySocketClose(newId);
    }
    newId = -1;
}

/* 按旧资源参数重开 socket 并恢复策略路由；任一步失败或代次变化即回滚新 socket。 */
int32_t NetTrafficFilterRedirectManager::OpenTproxySocketForRecovery(const TproxyResource& oldRes,
    uint64_t generation, int32_t& newId, int32_t& newFd)
{
    int32_t ret = NetsysController::GetInstance().TproxySocketOpen(
        oldRes.proxyPort, oldRes.family, newId, newFd);
    if (ret != NETMANAGER_SUCCESS || newFd < 0) {
        NETMGR_EXT_LOG_E("TPROXY recovery open failed, ret=%{public}d", ret);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (NetsysController::GetInstance().GetTproxyBackendGeneration() != generation) {
        RollbackNewTproxySocket(generation, newId, newFd);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (SetPolicyRouting(oldRes.tproxyMark, oldRes.tableId, oldRes.family) != TRAFFICFILTER_OK) {
        RollbackNewTproxySocket(generation, newId, newFd);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return TRAFFICFILTER_OK;
}

/* 调用方已持 ruleMutex_。旧代次 id 不得 Close；仅新 socket 在同代次失败时回滚。 */
int32_t NetTrafficFilterRedirectManager::RecoverTproxyResourceLocked(
    const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector)
{
    auto &ctxRes = redirector->GetTproxyResource();
    const TproxyResource oldRes = ctxRes;
    const uint64_t generation = NetsysController::GetInstance().GetTproxyBackendGeneration();
    ctxRes.recoveryNeeded = true;
    if (generation == 0) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }

    const std::string chainBase = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
        redirector->GetCallingUid(), redirector->GetGroupId());
    CleanupTproxyDataPlane(chainBase, oldRes);
    CloseLocalTproxyFd(ctxRes);

    int32_t newId = -1;
    int32_t newFd = -1;
    int32_t ret = OpenTproxySocketForRecovery(oldRes, generation, newId, newFd);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }

    TproxyResource rebuildRes = oldRes;
    rebuildRes.tproxyId = newId;
    rebuildRes.tproxyFd = newFd;
    rebuildRes.backendGeneration = generation;
    rebuildRes.recoveryNeeded = true;
    ret = RebuildTproxyDataPlaneLocked(redirectorId, redirector, rebuildRes);
    if (ret != TRAFFICFILTER_OK ||
        NetsysController::GetInstance().GetTproxyBackendGeneration() != generation) {
        CleanupTproxyDataPlane(chainBase, rebuildRes);
        RollbackNewTproxySocket(generation, newId, newFd);
        ctxRes.backendGeneration = generation;
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }

    ctxRes.tproxyId = newId;
    ctxRes.tproxyFd = newFd;
    ctxRes.backendGeneration = generation;
    ctxRes.recoveryNeeded = false;
    ctxRes.valid = true;
    NetFirewallHisysEvent::SendTproxySocketOpenReport(redirectorId, redirector->GetCallingUid(),
        oldRes.tproxyMark, oldRes.proxyPort, oldRes.family, TRAFFICFILTER_OK);
    return TRAFFICFILTER_OK;
}

/* 调用方已持 ruleMutex_。已有资源时校验族与显式指定值，并按代次决定是否重建；
 * handled=true 表示已处理 valid 分支，调用方无需再新建资源。 */
int32_t NetTrafficFilterRedirectManager::PrepareExistingTproxyResourceLocked(
    const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    uint8_t resourceFamily, const TrafficFilterRedirectRule& rule, bool& handled)
{
    const auto &resCheck = redirector->GetTproxyResource();
    handled = resCheck.valid;
    if (!resCheck.valid) {
        return TRAFFICFILTER_OK;
    }
    if (resCheck.family != resourceFamily) {
        NETMGR_EXT_LOG_E("EnsureTproxyResource: family mismatch "
                         "(resource=%{public}u rule=%{public}u), "
                         "create another redirector for the other family",
                         resCheck.family, resourceFamily);
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if ((rule.tproxyMark_ != 0 && rule.tproxyMark_ != resCheck.tproxyMark) ||
        (rule.tproxyTableId_ != 0 && rule.tproxyTableId_ != resCheck.tableId) ||
        (rule.tproxyLocalPort_ != 0 && rule.tproxyLocalPort_ != resCheck.proxyPort)) {
        NETMGR_EXT_LOG_E("EnsureTproxyResource: specified mark/tableId/port mismatch "
                         "with allocated resource, create another redirector");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const uint64_t generation = NetsysController::GetInstance().GetTproxyBackendGeneration();
    if (resCheck.recoveryNeeded || resCheck.backendGeneration != generation) {
        return RecoverTproxyResourceLocked(redirectorId, redirector);
    }
    return TRAFFICFILTER_OK;
}

/* 调用方已持 ruleMutex_。新建资源：分配 → 建 socket → 策略路由 → 代次校验 → 写回。 */
int32_t NetTrafficFilterRedirectManager::CreateTproxyResourceLocked(
    const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    uint8_t resourceFamily, const TrafficFilterRedirectRule& rule)
{
    // 3.1 三项资源统一分配（udp.md §4.3）：任一失败整体回滚，不留半套
    TproxyResourceRes allocated{};
    int32_t ret = AcquireTproxyResources(rule, resourceFamily, allocated);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }
    allocated.family = resourceFamily;
    allocated.backendGeneration = NetsysController::GetInstance().GetTproxyBackendGeneration();
    if (allocated.backendGeneration == 0) {
        TproxyResourceAllocator::GetInstance().Release(allocated);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }

    // 3.2 base 严格 bind 试探端口建透明 socket（udp.md §10.4）
    ret = OpenTproxySocketWithRetry(redirectorId, redirector->GetCallingUid(),
        allocated, rule.tproxyLocalPort_);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }

    // 3.3 策略路由按已分配的 mark/tableId 下发
    ret = SetPolicyRouting(allocated.mark, allocated.tableId, resourceFamily);
    if (ret != TRAFFICFILTER_OK) {
        RollbackTproxyAllocation(allocated, false);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (NetsysController::GetInstance().GetTproxyBackendGeneration() != allocated.backendGeneration) {
        RollbackTproxyAllocation(allocated, true);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return CommitTproxyResource(redirectorId, redirector, allocated);
}

int32_t NetTrafficFilterRedirectManager::EnsureTproxyResource(
    const std::string &redirectorId, TrafficFilterIPFamily ruleFamily,
    const TrafficFilterRedirectRule &rule)
{
    uint8_t resourceFamily = static_cast<uint8_t>(ToKernelFamily(ruleFamily));
    std::shared_ptr<NetTrafficFilterRedirectorContext> redirector;

    // 阶段一：manager.mutex_ 内仅取 redirector 指针（不持 ruleMutex_，不做 IPC）
    if (!FindRedirectorById(redirectorId, redirector)) {
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }

    // 阶段二：redirector 级锁串行化该 redirector 的 Ensure/Destroy
    std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());

    // 已有资源：一致性校验 + 按需重建，幂等返回
    bool handled = false;
    int32_t ret = PrepareExistingTproxyResourceLocked(
        redirectorId, redirector, resourceFamily, rule, handled);
    if (handled) {
        return ret;
    }

    // 阶段三至五：分配资源、建 socket、下发策略路由并写回
    return CreateTproxyResourceLocked(redirectorId, redirector, resourceFamily, rule);
}

/**
 * 取监听透明 socket fd（fd 跳②：dup 缓存 fd，stub 层 WriteFileDescriptor 过户）。
 * 监听 socket 按首条 UDP 规则的族单建（族存 TproxyResource），无 family 参数。
 * 归属校验：callingUid 实取（不信任 Parcel 入参），防 A 应用取走 B 应用的 fd。
 */
int32_t NetTrafficFilterRedirectManager::GetTproxyFd(const std::string &redirectorId,
                                                     int32_t callingUid,
                                                     int32_t &outFd)
{
    std::shared_ptr<NetTrafficFilterRedirectorContext> redirector;
    if (!FindRedirectorById(redirectorId, redirector)) {
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    if (redirector->GetCallingUid() != callingUid) {
        NETMGR_EXT_LOG_E("GetTproxyFd: uid %{public}d not owner", callingUid);
        return TRAFFICFILTER_ERROR_PERMISSION_DENIED;
    }

    std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end() || it->second != redirector) {
            return TRAFFICFILTER_ERROR_NOT_FOUND;
        }
    }
    auto &res = redirector->GetTproxyResource();
    if (!res.valid) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;  // 无 UDP 规则，socket 未建
    }
    const uint64_t generation = NetsysController::GetInstance().GetTproxyBackendGeneration();
    if (res.recoveryNeeded || res.backendGeneration != generation) {
        int32_t recoveryRet = RecoverTproxyResourceLocked(redirectorId, redirector);
        if (recoveryRet != TRAFFICFILTER_OK) {
            return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
        }
    }
    if (res.tproxyFd < 0) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    outFd = ::dup(res.tproxyFd);  // SA 持原件，dup 副本给调用方
    if (outFd < 0) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return TRAFFICFILTER_OK;
}

/**
 * 配置策略路由两件套（需求二③；只配置监听 socket 实际承载的族，全程带掩码）。
 * 命令只拼数值 token（mark/tableId 为内部分配整数），无注入面；
 * 经 base 已有 SetIpCommandForRes 通道下发（netsys_controller.cpp:1299，零改动）。
 * 任一命令失败：逆序撤销已下发命令，返回失败（不留半套路由）。
 */
int32_t NetTrafficFilterRedirectManager::SetPolicyRouting(uint32_t mark, uint32_t tableId,
                                                          uint8_t family)
{
    std::string respond;
    char cmd[IP_CMD_LEN_MAX];
    const bool isV6 = (family == AF_INET6);
    const std::string ipCmd = isV6 ? std::string(IP_CMD_PATH) + " -6" : IP_CMD_PATH;
    const char *routePrefix = isV6 ? "::/0" : "0.0.0.0/0";
    std::vector<std::string> applied;

    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1,
        "%s rule add fwmark 0x%x/0x%x lookup %u priority %u",
        ipCmd.c_str(), mark, TPROXY_MARK_MASK, tableId, IP_RULE_PRIORITY) < 0) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: rule cmd failed, family=%{public}u", family);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: rule add failed, family=%{public}u", family);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    applied.emplace_back(cmd);

    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s route add local %s dev lo table %u",
        ipCmd.c_str(), routePrefix, tableId) < 0) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: route cmd failed, family=%{public}u", family);
        RollbackIpCommands(applied, tableId);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: route add failed, family=%{public}u", family);
        RollbackIpCommands(applied, tableId);
        return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return TRAFFICFILTER_OK;
}

/** 清理策略路由（与 SetPolicyRouting 逆序对称，只清该 socket 承载的族） */
int32_t NetTrafficFilterRedirectManager::CleanupPolicyRouting(uint32_t mark, uint32_t tableId,
                                                              uint8_t family)
{
    std::string respond;
    char cmd[IP_CMD_LEN_MAX];
    const std::string ipCmd = (family == AF_INET6) ? std::string(IP_CMD_PATH) + " -6" : IP_CMD_PATH;
    int32_t result = TRAFFICFILTER_OK;

    // 逆序：先清路由表，再删 rule
    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s route flush table %u",
        ipCmd.c_str(), tableId) < 0) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: route flush cmd failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    } else if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: route flush failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s rule del fwmark 0x%x/0x%x lookup %u",
        ipCmd.c_str(), mark, TPROXY_MARK_MASK, tableId) < 0) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: rule del cmd failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    } else if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: rule del failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
    }
    return result;
}

/**
 * 释放 redirector 的 TPROXY 资源（Destroy / Clear 末条 UDP 规则 /
 * OnProcessDied 三路统一收口，全程幂等）。
 *
 * 锁纪律（udp.md §7.6）：
 *   - 不再要求调用方持 manager.mutex_（原 Locked 后缀已移除）；
 *   - 阶段一：manager.mutex_ 内仅取 redirector 指针（只改内存结构，不做 I/O）；
 *   - 阶段二：放 manager.mutex_，取 redirector->ruleMutex_ 与该 redirector 的
 *     Ensure 串行化（防 IPC 窗口内 Ensure 写回新资源后被漏回收）；
 *   - 阶段三：持 ruleMutex_ 短暂取 manager.mutex_ 拷贝资源并置 valid=false；
 *   - 阶段四：放 manager.mutex_，持 redirector->ruleMutex_ 执行 iptables/ip/Binder
 *     清理（不阻塞其他 redirector）；
 *   - 顺序纪律：先摘链清链（停流量入口，否则残留 TPROXY 规则指向已关
 *     socket → NF_DROP 流量黑洞）→ 再清策略路由 → 再关 socket → 回收资源。
 *
 * 调用点约定：Destroy/Clear/OnProcessDied 需在自身 manager.mutex_ 临界区
 * 外调用本函数（本函数自行取 mutex_ 做阶段一）。
 */
/* 仅清规则与策略路由，不操作 socket/分配器；Destroy 与 SA 1158 重建共用。 */
void NetTrafficFilterRedirectManager::CleanupTproxyDataPlane(
    const std::string& chainBase, const TproxyResource& res)
{
    std::vector<std::string> delCmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainDeleteCommands(chainBase, delCmds);
    const auto cmdFamily = ToInternalFamily(res.family);
    for (const auto &cmd : delCmds) {
        int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(cmd, cmdFamily);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_W("TPROXY delete cmd failed, ret=%{public}d", ret);
        }
    }
    (void)CleanupPolicyRouting(res.tproxyMark, res.tableId, res.family);
}

/* ReleaseTproxyResource 阶段四：持 redirector->ruleMutex_ 的清理执行段。
 * 旧代次 tproxyId 可能已被新服务分配给无关资源，只能清数据面并关闭本地 fd。 */
void NetTrafficFilterRedirectManager::ReleaseTproxyResourceIo(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& redirectorId, const TproxyResource& res, const std::string& chainBase)
{
    CleanupTproxyDataPlane(chainBase, res);
    if (res.tproxyId >= 0 && res.backendGeneration != 0 &&
        res.backendGeneration == NetsysController::GetInstance().GetTproxyBackendGeneration()) {
        (void)NetsysController::GetInstance().TproxySocketClose(res.tproxyId);
    } else if (res.tproxyId >= 0) {
        NETMGR_EXT_LOG_W("ReleaseTproxyResource skips stale id=%{public}d", res.tproxyId);
    }
    if (res.tproxyFd >= 0) {
        close(res.tproxyFd);
    }
    // 回收 mark/tableId（localPort 由 bind 试探得来、无位图记录，随 socket 关闭自然释放）
    TproxyResourceRes allocated{};
    allocated.mark = res.tproxyMark;
    allocated.tableId = res.tableId;
    TproxyResourceAllocator::GetInstance().Release(allocated);

    NetFirewallHisysEvent::SendTproxySocketCloseReport(redirectorId,
        redirector->GetCallingUid(), res.tproxyMark, TRAFFICFILTER_OK);
}

int32_t NetTrafficFilterRedirectManager::ReleaseTproxyResource(
    const std::string &redirectorId)
{
    std::shared_ptr<NetTrafficFilterRedirectorContext> redirector;
    TproxyResource res{};
    std::string chainBase;

    // 阶段一：manager.mutex_ 内只取 redirector 指针（不做 I/O、不拷贝资源）
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end()) {
            return TRAFFICFILTER_OK;  // 幂等
        }
        redirector = it->second;
    }

    // 阶段二：先取 redirector->ruleMutex_，与 EnsureTproxyResource 串行，
    //         避免 Ensure 在 IPC 窗口内写回新资源后被本函数当成旧资源漏回收。
    std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());

    // 阶段三：持 ruleMutex_ 再短暂取 manager.mutex_ 拷贝资源并置 invalid（只改内存）
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end() || it->second != redirector) {
            return TRAFFICFILTER_OK;  // 已被并发删除，无需回收
        }
        auto &ctxRes = const_cast<TproxyResource &>(redirector->GetTproxyResource());
        if (!ctxRes.valid) {
            return TRAFFICFILTER_OK;  // 幂等
        }
        res = ctxRes;
        chainBase = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            redirector->GetCallingUid(), redirector->GetGroupId());
        ctxRes.valid = false;
        ctxRes.tproxyId = -1;
        ctxRes.tproxyFd = -1;
        ctxRes.backendGeneration = 0;
        ctxRes.recoveryNeeded = false;
    }

    // 阶段四：不持 manager.mutex_，持 redirector->ruleMutex_ 执行清理
    ReleaseTproxyResourceIo(redirector, redirectorId, res, chainBase);

    NETMGR_EXT_LOG_I("ReleaseTproxyResource ok: redirector=%{public}s mark=0x%{public}x",
                     redirectorId.c_str(), res.tproxyMark);
    return TRAFFICFILTER_OK;
}

namespace {
constexpr size_t MAC_ADDR_LEN = 6;

/* family 三域显式转换（禁止裸 uint8_t 透传）——
 * 对外接口域 V4=1/V6=2、内部枚举域 V4=1/V6=2/V4V6=3、内核域 AF_INET=2/AF_INET6=10 */

/* UDP hookPoint 约束：仅 OUTPUT / PREROUTING 合法，输出两个方向标志 */
bool ValidateUdpHookPoint(const TrafficFilterRedirectRule &rule, bool &isOutput, bool &isPrerouting)
{
    isOutput = rule.hookPoint_ == static_cast<int32_t>(TrafficFilterHookPoint::HOOK_OUTPUT);
    isPrerouting = rule.hookPoint_ == static_cast<int32_t>(TrafficFilterHookPoint::HOOK_PREROUTING);
    if (!isOutput && !isPrerouting) {
        NETMGR_EXT_LOG_E("UDP rule: hookPoint must be OUTPUT or PREROUTING, got %{public}d",
                         rule.hookPoint_);
        return false;
    }
    return true;
}

/* UDP 源 MAC 约束：仅 PREROUTING 合法（入方向报文才带 MAC 头），且不能全零 */
bool ValidateUdpSrcMac(const TrafficFilterRedirectRule &rule, bool isPrerouting)
{
    if (rule.srcMacEnabled_ && !isPrerouting) {
        NETMGR_EXT_LOG_E("UDP rule: srcMac match only valid on PREROUTING hook");
        return false;
    }
    if (rule.srcMacEnabled_) {
        bool allZero = true;
        for (size_t i = 0; i < MAC_ADDR_LEN; i++) {
            if (rule.srcMac_[i] != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero) {
            NETMGR_EXT_LOG_E("UDP rule: srcMacEnabled but srcMac is all zero");
            return false;
        }
    }
    return true;
}

/* UDP 接口方向约束（与既有 ValidatePacketRule 语义一致）：
 * 入接口仅 PREROUTING 有意义；出接口仅 OUTPUT 有意义 */
bool ValidateUdpInterfaceDirection(const TrafficFilterRedirectRule &rule,
    bool isOutput, bool isPrerouting)
{
    if (rule.inInterface_.enabled_ && !isPrerouting) {
        NETMGR_EXT_LOG_E("UDP rule: inInterface only valid on PREROUTING hook");
        return false;
    }
    if (rule.outInterface_.enabled_ && !isOutput) {
        NETMGR_EXT_LOG_E("UDP rule: outInterface only valid on OUTPUT hook");
        return false;
    }
    return true;
}

/* UDP tproxy 三项段范围校验（udp.md §5.2：0=系统自动分配；非 0 必须落在
 * 系统可分配段内。监听端口可用性由 base 侧严格 bind 判定，此处只做段校验） */
bool ValidateUdpTproxyPrefs(const TrafficFilterRedirectRule &rule)
{
    if (!TproxyResourceAllocator::IsPreferredMarkValid(rule.tproxyMark_)) {
        NETMGR_EXT_LOG_E("UDP rule: invalid tproxyMark=0x%{public}x, must be bit21-28",
                         rule.tproxyMark_);
        return false;
    }
    if (!TproxyResourceAllocator::IsPreferredTableIdValid(rule.tproxyTableId_)) {
        NETMGR_EXT_LOG_E("UDP rule: invalid tproxyTableId=%{public}u, must be in 900-1155",
                         rule.tproxyTableId_);
        return false;
    }
    return true;
}
} // namespace

/**
 * UDP 规则专属约束校验（在 ValidateRedirectRuleFields :1197 的 UDP 分支中调用）。
 *
 * 约束来源（设计说明书 §3.2）：
 *   - UID 匹配仅 OUTPUT：PREROUTING 阶段内核未确定报文归属 socket，
 *     xt_owner 无法匹配（xt_owner 仅 LOCAL_OUT/POST_ROUTING 合法）；
 *   - srcMac 仅 PREROUTING：MAC 头只在入方向报文上存在；
 *   - proxyIp/proxyPort 是 TCP DNAT 目标，对 UDP 不必填（TPROXY 不改包）。
 */
bool NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(
    const TrafficFilterRedirectRule &rule)
{
    bool isOutput = false;
    bool isPrerouting = false;
    if (!ValidateUdpHookPoint(rule, isOutput, isPrerouting)) {
        return false;
    }

    // UID 匹配仅 OUTPUT 链合法（未设置语义为 UINT32_MAX，与既有 ValidateUidMatch 一致）
    const bool hasUidMatch = rule.uidStart_ != UINT32_MAX && rule.uidEnd_ != UINT32_MAX;
    if (hasUidMatch && !isOutput) {
        NETMGR_EXT_LOG_E("UDP rule: UID match only valid on OUTPUT hook");
        return false;
    }

    if (!ValidateUdpSrcMac(rule, isPrerouting)) {
        return false;
    }
    if (!ValidateUdpInterfaceDirection(rule, isOutput, isPrerouting)) {
        return false;
    }
    return ValidateUdpTproxyPrefs(rule);
}

} // namespace NetManagerStandard
} // namespace OHOS
