/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "eth_eap_auto_auth_controller.h"

#include <chrono>
#include <thread>

#include "eth_eap_cert_store.h"
#include "eth_eap_config_store.h"
#include "eth_eap_state_manager.h"
#include "net_eap_handler.h"
#include "netmgr_ext_log_wrapper.h"
#include "net_manager_constants.h"

namespace OHOS {
namespace NetManagerStandard {

static constexpr int32_t MAX_RETRY_COUNT = 3;
static constexpr int32_t RETRY_INTERVAL_MS = 3000;
static constexpr int32_t AUTH_TIMEOUT_MS = 30000;
static constexpr int32_t DEFAULT_ETH_EAP_NETID = -1;
static constexpr const char *ETH_PREFIX = "eth";
// 重建限流（仅拔插重建链路）：避免拔插风暴导致反复 Stop/Start wpa（每次重建都会重建 HDI host）
static constexpr int32_t MAX_REBUILD_PER_WINDOW = 2;
static constexpr int64_t REBUILD_WINDOW_MS = 60 * 1000;

EthEapAutoAuthController &EthEapAutoAuthController::GetInstance()
{
    static EthEapAutoAuthController instance;
    return instance;
}

bool EthEapAutoAuthController::IsEnterpriseOccupied() const
{
    return enterpriseOccupied_.load();
}

void EthEapAutoAuthController::OnEnterpriseAppOccupied()
{
    NETMGR_EXT_LOG_I("Enterprise app occupied, stopping auto auth");
    // 企业应用开始建链等同用户意图连接：清除 connect(false) 留下的暂停标记。
    // 否则链路恢复时既不会重建会话也不会自动认证（TryStartAuth 会被 userPaused_ 拦下），
    // 表现为只有 "OnLinkUp: eth0" 而后继逻辑全部静默。
    if (userPaused_.exchange(false)) {
        NETMGR_EXT_LOG_I("Enterprise app occupied: reset user paused state");
    }
    enterpriseOccupied_.store(true);
    StopAutoAuth();
}

void EthEapAutoAuthController::OnEnterpriseAppReleased()
{
    NETMGR_EXT_LOG_I("Enterprise app released, auto auth may resume");
    enterpriseOccupied_.store(false);
    // 应用 logoff 结束其会话：作废进行中的企业会话轮次
    authGeneration_.fetch_add(1);
    StopAutoAuth();
    OnTriggerAutoAuth();
}

void EthEapAutoAuthController::OnLinkUp(const std::string &ifName)
{
    if (ifName.find(ETH_PREFIX) == std::string::npos) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ifName_ = ifName;
        linkUp_.store(true);
    }
    NETMGR_EXT_LOG_I("OnLinkUp: %{public}s", ifName.c_str());
    bool enterprise = enterpriseOccupied_.load();
    bool paused = userPaused_.load();
    // 第二判据：参数缓存仍存在 => 会话曾成功建立且未被 LogOff 清理（即跨链路抖动被保留），
    // 避免 enterpriseOccupied_ 标志异常时链路恢复后完全没有任何动作
    bool sessionKept = NetEapHandler::GetInstance().HasCachedEthEapProfile();
    NETMGR_EXT_LOG_I("OnLinkUp decision: enterprise=%{public}d paused=%{public}d sessionKept=%{public}d",
        static_cast<int32_t>(enterprise), static_cast<int32_t>(paused), static_cast<int32_t>(sessionKept));
    // 重建准入：非企业占用会话必须仍处于"用户开启 802.1X"状态——会话参数缓存由系统自动认证
    // 成功时写入，若用户在认证成功后关闭 802.1X（SetEthEapConfig(enabled=false) 只 StopAutoAuth、
    // 不清缓存），直接重建会用旧凭据把认证"复活"，违背用户显式关闭意图。
    // 企业应用 startEthEap 建立的会话不受系统开关约束，保持原有重建能力。
    bool rebuildAllowed = !paused && sessionKept && (enterprise || IsEthEapEnabledByConfig());
    if (!paused && sessionKept && !rebuildAllowed) {
        NETMGR_EXT_LOG_I("OnLinkUp: 802.1X disabled or no config, keep original auto-auth decision");
    }
    if (rebuildAllowed) {
        if (enterpriseRound_.load()) {
            // 超时路径正在重建本轮会话（enterpriseRound_ 已置位）：
            // 让给已发起的一方收敛，避免重复拆建 wpa 与状态抖动
            NETMGR_EXT_LOG_I("OnLinkUp: rebuild round in progress, yield to timeout path");
            return;
        }
        // startEthEap 会话未 logoff：链路抖动可能已重建 netdev（ifindex 变化），
        // 旧 supplicant 会话无法恢复，直接重建会话而不是下发 REAUTHENTICATE。
        // 只有"存在可复用会话参数"时才重建：企业占用但从未建链成功（无缓存）时不做任何
        // 重建动作，保持原有的自动认证决策不变（避免误报 REBUILD_FAILED）。
        NETMGR_EXT_LOG_I("OnLinkUp: eap session kept, rebuild supplicant session");
        TriggerEnterpriseRebuild(ifName);
        return;
    }
    OnTriggerAutoAuth();
}

void EthEapAutoAuthController::OnLinkDown(const std::string &ifName)
{
    if (ifName.find(ETH_PREFIX) == std::string::npos) {
        return;
    }
    linkUp_.store(false);
    uint32_t generation = authGeneration_.fetch_add(1) + 1;
    bool wasAuthenticating = authenticating_.exchange(false);
    manualRound_.store(false);
    enterpriseRound_.store(false);
    sessionRebuildTried_.store(false);
    EthEapStateManager::GetInstance().ResetRetryCount();
    bool hasSession = wasAuthenticating ||
        EthEapStateManager::GetInstance().GetState() != EthEapState::STATE_IDLE;
    NETMGR_EXT_LOG_I("OnLinkDown: %{public}s, cancel auth round, generation=%{public}u",
        ifName.c_str(), generation);
    if (EthEapStateManager::GetInstance().GetState() != EthEapState::STATE_IDLE) {
        EthEapStateManager::GetInstance().SetState(EthEapState::STATE_IDLE);
    }
    if (enterpriseOccupied_.load()) {
        // 企业应用会话：保留配置，链路恢复后由 TriggerEnterpriseRebuild 重建 wpa 会话
        NETMGR_EXT_LOG_I("OnLinkDown: enterprise eap session active, keep supplicant session");
        return;
    }
    if (!hasSession) {
        return;
    }
    EthEapConfig config;
    if (EthEapConfigStore::GetInstance().LoadConfig(config) != NETMANAGER_EXT_SUCCESS || !config.enabled) {
        return;
    }
    std::thread([this, generation]() {
        std::lock_guard<std::mutex> lock(hdiSessionMutex_);
        if (authGeneration_.load() != generation || linkUp_.load() || authenticating_.load()) {
            NETMGR_EXT_LOG_I("AsyncLogOff(link down): new auth round or link up, skip");
            return;
        }
        NetEapHandler::GetInstance().LogOffEthEap(DEFAULT_ETH_EAP_NETID);
    }).detach();
}

void EthEapAutoAuthController::OnBootCompleted()
{
    NETMGR_EXT_LOG_I("OnBootCompleted, triggering auto auth");
    OnTriggerAutoAuth();
}

void EthEapAutoAuthController::OnTriggerAutoAuth()
{
    TryStartAuth(false);
}

void EthEapAutoAuthController::OnManualConnect()
{
    // 手动连接（connect(true)）：不受 autoAuth 开关限制，
    // autoAuth 仅约束网线插入/开机等自动触发场景
    NETMGR_EXT_LOG_I("OnManualConnect, manual auth triggered");
    TryStartAuth(true);
}

void EthEapAutoAuthController::StopAutoAuth()
{
    NETMGR_EXT_LOG_I("StopAutoAuth");
    authenticating_.store(false);
    manualRound_.store(false);
    enterpriseRound_.store(false);
    sessionRebuildTried_.store(false);
    EthEapStateManager::GetInstance().ResetRetryCount();
}

void EthEapAutoAuthController::OnUserPaused()
{
    NETMGR_EXT_LOG_I("OnUserPaused: user disconnected via connect(false), auto auth paused until user resumes");
    userPaused_.store(true);
}

void EthEapAutoAuthController::OnUserResumed()
{
    if (userPaused_.exchange(false)) {
        NETMGR_EXT_LOG_I("OnUserResumed: user resume, auto auth available again");
    }
}

bool EthEapAutoAuthController::IsUserPaused() const
{
    return userPaused_.load();
}

bool EthEapAutoAuthController::IsLinkUp() const
{
    return linkUp_.load();
}

void EthEapAutoAuthController::TryStartAuth(bool manual)
{
    if (enterpriseOccupied_.load()) {
        NETMGR_EXT_LOG_D("TryStartAuth: enterprise occupied, skip");
        return;
    }
    if (userPaused_.load()) {
        NETMGR_EXT_LOG_D("TryStartAuth: user paused (connect(false)), skip");
        return;
    }
    if (!linkUp_.load()) {
        NETMGR_EXT_LOG_I("TryStartAuth: link down, skip auth");
        return;
    }
    EthEapConfig config;
    if (EthEapConfigStore::GetInstance().LoadConfig(config) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_D("TryStartAuth: no config or load failed, skip");
        return;
    }
    if (!config.enabled) {
        NETMGR_EXT_LOG_D("TryStartAuth: 802.1X not enabled, skip");
        return;
    }
    // autoAuth 开关仅约束自动触发场景（插线/开机/企业释放）；
    // 手动连接（connect 按钮）不受该开关限制
    if (!manual && !config.autoAuth) {
        NETMGR_EXT_LOG_D("TryStartAuth: autoAuth disabled, skip");
        return;
    }
    if (authenticating_.load()) {
        NETMGR_EXT_LOG_I("TryStartAuth: already authenticating, skip");
        return;
    }
    DoAuthenticate(manual);
}

void EthEapAutoAuthController::DoAuthenticate(bool manual)
{
    // CAS 保证并发触发（插线/开机/手动/重试线程）时仅启动一个认证轮次
    bool expected = false;
    if (!authenticating_.compare_exchange_strong(expected, true)) {
        NETMGR_EXT_LOG_I("DoAuthenticate: already authenticating, skip");
        return;
    }
    // 记录本轮认证是否为手动发起：失败重试沿用同一模式
    //（手动发起的认证在 autoAuth=false 时仍继续重试，直至成功或耗尽次数）
    manualRound_.store(manual);
    sessionRebuildTried_.store(false);
    EthEapStateManager::GetInstance().ResetRetryCount();
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING);

    EthEapConfig config;
    if (EthEapConfigStore::GetInstance().LoadConfig(config) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("DoAuthenticate: load config failed");
        EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, "CONFIG_LOAD_FAILED");
        authenticating_.store(false);
        return;
    }
    // 认证前自愈：落盘证书文件缺失时用持久化数据重建（失败仅告警，认证结果兜底反馈）
    if (EthEapCertStore::GetInstance().EnsureCertFiles(config.profile) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_W("DoAuthenticate: ensure cert files failed, continue auth");
    }
    uint32_t generation = authGeneration_.fetch_add(1) + 1;
    int32_t ret = EAP_ERRCODE_INTERNAL_ERROR;
    {
        std::lock_guard<std::mutex> lock(hdiSessionMutex_);
        ret = NetEapHandler::GetInstance().StartEthEap(DEFAULT_ETH_EAP_NETID, config.profile);
    }
    if (ret != EAP_ERRCODE_SUCCESS) {
        NETMGR_EXT_LOG_E("DoAuthenticate: StartEthEap failed: %{public}d", ret);
        OnAuthFailed("INTERNAL_ERROR");
        return;
    }
    ScheduleAuthTimeoutCheck(generation);
}

bool EthEapAutoAuthController::OnAuthSuccess()
{
    bool enterpriseSession = enterpriseOccupied_.load();
    // 企业应用通过 startEthEap 驱动的会话不会置 authenticating_（该标志只用于 ext 自发轮次），
    // 因此企业占用本身也必须被视为"有效轮次"，否则 802.1X 成功事件会被误判为陈旧事件，
    // 从而不置 AUTHENTICATED、也不刷新 DHCP（表现为能收到 EAP 报文但拿不到 IP）。
    if (!authenticating_.load() && !enterpriseSession) {
        NETMGR_EXT_LOG_I("OnAuthSuccess: no active auth round or enterprise session, ignore stale event");
        return false;
    }
    NETMGR_EXT_LOG_I("OnAuthSuccess: enterpriseSession=%{public}d", static_cast<int32_t>(enterpriseSession));
    authenticating_.store(false);
    enterpriseRound_.store(false);
    manualRound_.store(false);
    EthEapStateManager::GetInstance().ResetRetryCount();
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATED);
    return true;
}

void EthEapAutoAuthController::OnAuthFailed(const std::string &reason)
{
    if (!authenticating_.load() && !enterpriseOccupied_.load()) {
        enterpriseRound_.store(false);
        NETMGR_EXT_LOG_I("OnAuthFailed: no active auth round, ignore stale event");
        return;
    }
    bool enterpriseRound = enterpriseRound_.exchange(false);
    NETMGR_EXT_LOG_I("OnAuthFailed: %{public}s", reason.c_str());
    authenticating_.store(false);
    if (enterpriseOccupied_.load()) {
        NETMGR_EXT_LOG_D("OnAuthFailed: enterprise occupied, no retry");
        manualRound_.store(false);
        if (enterpriseRound) {
            // 企业会话认证失败由应用/对端重传兜底，不自动重试、不登出 wpa
            EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, reason);
        }
        return;
    }
    int32_t currentRetry = EthEapStateManager::GetInstance().GetRetryCount();
    if (currentRetry >= MAX_RETRY_COUNT) {
        NETMGR_EXT_LOG_I("OnAuthFailed: max retry reached (%{public}d), state=Failed", currentRetry);
        manualRound_.store(false);
        EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, reason);
        // LogOff 异步化：OnAuthFailed 可能运行在 HDI 事件回调线程（OnEapEventReport）
        // 上下文中，同步反调 HDI（Unregister/StopEap）会与 ethernet_host 的 wpa 线程
        // 构成同线程重入互锁；与 ScheduleRetry 的既有做法一致，登出动作在独立线程执行。
        // 竞态防护：记录发起时的认证代数，执行前若有新一轮认证启动（代数变化或
        // 正在认证中），迟到 LogOff 会误杀新会话，直接跳过
        uint32_t logoffGeneration = authGeneration_.load();
        std::thread([this, logoffGeneration]() {
            std::lock_guard<std::mutex> lock(hdiSessionMutex_);
            if (authGeneration_.load() != logoffGeneration) {
                NETMGR_EXT_LOG_I("AsyncLogOff: new auth round started (generation changed), skip");
                return;
            }
            if (authenticating_.load()) {
                NETMGR_EXT_LOG_I("AsyncLogOff: authentication in progress, skip");
                return;
            }
            NetEapHandler::GetInstance().LogOffEthEap(DEFAULT_ETH_EAP_NETID);
        }).detach();
        return;
    }
    int32_t newRetry = currentRetry + 1;
    EthEapStateManager::GetInstance().SetRetryCount(newRetry);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_RETRYING, reason);
    ScheduleRetry(reason);
}

void EthEapAutoAuthController::ScheduleRetry(const std::string &reason)
{
    std::thread([this, reason]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(RETRY_INTERVAL_MS));
        if (!linkUp_.load()) {
            NETMGR_EXT_LOG_I("ScheduleRetry: link down after sleep, cancel retry");
            return;
        }
        if (enterpriseOccupied_.load()) {
            NETMGR_EXT_LOG_D("ScheduleRetry: enterprise occupied after sleep, cancel");
            return;
        }
        if (userPaused_.load()) {
            NETMGR_EXT_LOG_D("ScheduleRetry: user paused (connect(false)) after sleep, cancel");
            return;
        }
        if (!EthEapConfigStore::GetInstance().HasConfig()) {
            NETMGR_EXT_LOG_D("ScheduleRetry: config deleted, cancel");
            return;
        }
        EthEapConfig config;
        if (EthEapConfigStore::GetInstance().LoadConfig(config) != NETMANAGER_EXT_SUCCESS) {
            return;
        }
        // 功能关闭取消重试；autoAuth 关闭仅在非手动轮次时取消
        //（手动发起的认证轮次不受 autoAuth 开关影响）
        if (!config.enabled || (!config.autoAuth && !manualRound_.load())) {
            NETMGR_EXT_LOG_D("ScheduleRetry: disabled, cancel");
            return;
        }
        if (authenticating_.load()) {
            NETMGR_EXT_LOG_I("ScheduleRetry: new auth round in progress, cancel stale retry");
            return;
        }
        NETMGR_EXT_LOG_I("ScheduleRetry: retrying authentication (attempt %{public}d)",
            EthEapStateManager::GetInstance().GetRetryCount());
        uint32_t generation = 0;
        int32_t ret = EAP_ERRCODE_INTERNAL_ERROR;
        {
            std::lock_guard<std::mutex> lock(hdiSessionMutex_);
            if (!linkUp_.load()) {
                NETMGR_EXT_LOG_I("ScheduleRetry: link down before restart, cancel retry");
                return;
            }
            NetEapHandler::GetInstance().LogOffEthEap(DEFAULT_ETH_EAP_NETID);
            authenticating_.store(true);
            sessionRebuildTried_.store(false);
            EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING);
            generation = authGeneration_.fetch_add(1) + 1;
            ret = NetEapHandler::GetInstance().StartEthEap(DEFAULT_ETH_EAP_NETID, config.profile);
        }
        if (ret != EAP_ERRCODE_SUCCESS) {
            OnAuthFailed(reason);
            return;
        }
        ScheduleAuthTimeoutCheck(generation);
    }).detach();
}

void EthEapAutoAuthController::OnAuthTimeout()
{
    NETMGR_EXT_LOG_I("OnAuthTimeout: no auth result event, give up retry");
    const std::string failReason = linkUp_.load() ? "AUTH_TIMEOUT" : "ETH_LINK_DOWN";
    if (enterpriseOccupied_.load()) {
        // 企业会话超时：先决定走哪条路径，再一次性落状态。
        // 禁止"先清 authenticating_/enterpriseRound_ 再重设"：中间窗口会让并发 OnLinkUp 抢到
        // CAS 各触发一次重建，或让 OnAuthSuccess 在半状态下走成功分支，最终既不重建又报超时失败。
        bool canRebuild = linkUp_.load() && !userPaused_.load() && !sessionRebuildTried_.load();
        if (canRebuild) {
            // 重建轮次仍属企业会话轮次：接受其成功事件并刷新 DHCP。
            // authenticating_ 保持 true（不清再设），由成功/失败路径统一收敛。
            enterpriseRound_.store(true);
            authenticating_.store(true);
            if (RebuildSupplicantSession(authGeneration_.load(), GetCurrentIfName(), "AUTH_TIMEOUT") ==
                RebuildResult::kStarted) {
                return;
            }
        }
        // 本轮无法/无需重建：统一收敛为失败上报；企业会话保留配置，不登出 wpa
        ConvergeRoundToFailed(failReason);
        NETMGR_EXT_LOG_I("OnAuthTimeout: enterprise eap session active, keep supplicant session");
        return;
    }
    ConvergeRoundToFailed(failReason);
    uint32_t logoffGeneration = authGeneration_.load();
    std::thread([this, logoffGeneration]() {
        std::lock_guard<std::mutex> lock(hdiSessionMutex_);
        if (authGeneration_.load() != logoffGeneration || authenticating_.load()) {
            return;
        }
        NetEapHandler::GetInstance().LogOffEthEap(DEFAULT_ETH_EAP_NETID);
    }).detach();
}

void EthEapAutoAuthController::ConvergeRoundToFailed(const std::string &reason)
{
    // 统一收敛动作：三个轮次标志一次清干净（避免各分支各写一遍、漏清某个标志），再落 FAILED。
    // 订阅者只会收到这一次终态通知。
    enterpriseRound_.store(false);
    authenticating_.store(false);
    manualRound_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, reason);
}

bool EthEapAutoAuthController::IsEthEapEnabledByConfig()
{
    EthEapConfig config;
    if (EthEapConfigStore::GetInstance().LoadConfig(config) != NETMANAGER_EXT_SUCCESS) {
        // 无配置/读取失败视为未开启：不做重建（与 TryStartAuth 的判据保持一致）
        return false;
    }
    return config.enabled;
}

void EthEapAutoAuthController::TriggerEnterpriseRebuild(const std::string &ifName)
{
    NETMGR_EXT_LOG_I("TriggerEnterpriseRebuild enter ifName=%{public}s", ifName.c_str());
    // 复用认证轮次互斥：同一时刻仅允许一个认证动作
    bool expected = false;
    if (!authenticating_.compare_exchange_strong(expected, true)) {
        NETMGR_EXT_LOG_I("TriggerEnterpriseRebuild: authentication already in progress, skip");
        return;
    }
    enterpriseRound_.store(true);
    sessionRebuildTried_.store(false);
    EthEapStateManager::GetInstance().ResetRetryCount();
    uint32_t generation = authGeneration_.fetch_add(1) + 1;
    // 链路抖动可能已重建 netdev（ifindex 变化）：旧 supplicant 会话的 PF_PACKET 仍绑在
    // 失效网卡上，REAUTHENTICATE 不会产生任何 EAP 交互。直接重建会话：
    // 停止内嵌 wpa -> 在当前网卡上重新建链 -> 重放 EXT_AUTH_REG
    // RebuildSupplicantSession 内部先完成全部可行性判定（前置 + 限流），只有真正发起时才
    // 落 STATE_AUTHENTICATING，避免"先置中间态、同步拒绝后立刻 FAILED"对订阅者造成抖动。
    RebuildResult result = RebuildSupplicantSession(generation, ifName, "REBUILD_FAILED");
    if (result == RebuildResult::kStarted) {
        return;
    }
    enterpriseRound_.store(false);
    authenticating_.store(false);
    if (result == RebuildResult::kSkipRateLimited) {
        // 限流拒绝：本次没有任何认证动作，企业会话与配置均保留，因此既不迁移状态机也不上报
        // 失败（避免 UI/应用看到一次"凭空认证失败"）；待限流窗口滑出后由下一次链路事件自然
        // 恢复（RebuildSlotWindowExpireTest053 已覆盖恢复路径）。
        NETMGR_EXT_LOG_W("TriggerEnterpriseRebuild: rate limited, keep state unchanged (no failure report)");
        return;
    }
    ConvergeRoundToFailed("REBUILD_SKIPPED");
}

bool EthEapAutoAuthController::AcquireRebuildSlot()
{
    auto nowMs = static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    // 窗口判定与计数更新必须在同一临界区内完成：两个独立原子各做"读-判-改"时，
    // 并发拔插会各自判定未超限再各自累加，同窗重建次数突破 MAX_REBUILD_PER_WINDOW
    std::lock_guard<std::mutex> lock(rebuildLimitMutex_);
    if (nowMs - rebuildWindowStartMs_.load() >= REBUILD_WINDOW_MS) {
        rebuildWindowStartMs_.store(nowMs);
        rebuildCountInWindow_.store(0);
    }
    if (rebuildCountInWindow_.load() >= MAX_REBUILD_PER_WINDOW) {
        NETMGR_EXT_LOG_E("RebuildSupplicantSession: rebuild limit (%{public}d) reached in window, skip",
            MAX_REBUILD_PER_WINDOW);
        return false;
    }
    // 超限分支不自增计数：否则计数虚高会吞掉后续窗口内的合法配额
    rebuildCountInWindow_.fetch_add(1);
    return true;
}

EthEapAutoAuthController::RebuildResult EthEapAutoAuthController::RebuildSupplicantSession(
    uint32_t generation, const std::string &ifName, const std::string &reason)
{
    // 同一轮只重建一次：重建后若仍失败，交由认证超时路径上报，避免反复重启 wpa
    if (sessionRebuildTried_.load()) {
        NETMGR_EXT_LOG_I("RebuildSupplicantSession: already tried in this round, skip");
        return RebuildResult::kSkipPrecondition;
    }
    // 非企业占用会话：802.1X 已被用户关闭时不得用缓存凭据"复活"认证
    if (!enterpriseOccupied_.load() && !IsEthEapEnabledByConfig()) {
        NETMGR_EXT_LOG_I("RebuildSupplicantSession: 802.1X disabled or no config, skip rebuild");
        return RebuildResult::kSkipPrecondition;
    }
    // 前置条件不满足时直接收敛（不派生线程、不排队超时，避免 30s 空转轮次）；
    // 此处不消耗本轮的"已重建"配额，条件恢复后同一轮仍允许重建
    bool sessionAlive = enterpriseOccupied_.load() || NetEapHandler::GetInstance().HasCachedEthEapProfile();
    if (!authenticating_.load() || !linkUp_.load() || !sessionAlive || userPaused_.load()) {
        NETMGR_EXT_LOG_I("RebuildSupplicantSession: state not ready, skip");
        return RebuildResult::kSkipPrecondition;
    }
    // 限流：拔插风暴下不允许无限 Stop/Start wpa（每次重建都会重建 HDI host）
    if (!AcquireRebuildSlot()) {
        return RebuildResult::kSkipRateLimited;
    }
    // 提交点：真正发起前才标记本轮"已重建"；若并发方抢先，则由它负责收敛，本方不兜底
    if (sessionRebuildTried_.exchange(true)) {
        NETMGR_EXT_LOG_I("RebuildSupplicantSession: another rebuild started concurrently, yield");
        return RebuildResult::kStarted;
    }
    // 只有真正发起重建时才落中间态：判定失败的分支不会再出现"AUTHENTICATING 立刻被 FAILED 覆盖"
    // 的抖动（订阅者看到的状态迁移保证是 AUTHENTICATING -> 终态）。
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING);
    std::thread([this, generation, ifName, reason]() {
        // 与 StartEap/StopEap 串行：重建过程包含停止内嵌 wpa 与重新建链，耗时可达秒级
        std::lock_guard<std::mutex> lock(hdiSessionMutex_);
        // 与 OnLinkUp 的判据保持一致：企业占用或"会话参数仍被保留"（应用 startEthEap /
        // connect(true) 建立的会话）都允许重建；仅当会话已被 LogOff（缓存清空）且非企业占用、
        // 或链路/轮次已变化时才跳过，避免重复拆链或复活已登出的会话。
        bool sessionAlive = enterpriseOccupied_.load() ||
            NetEapHandler::GetInstance().HasCachedEthEapProfile();
        if (authGeneration_.load() != generation || !authenticating_.load() || !linkUp_.load() ||
            !sessionAlive || userPaused_.load()) {
            NETMGR_EXT_LOG_I("AsyncRebuild: state changed, skip");
            return;
        }
        int32_t ret = NetEapHandler::GetInstance().RestartEthEapSession(ifName);
        if (ret == EAP_ERRCODE_INVALID_PROFILE || ret == EAP_ERRCODE_INVALID_NETID) {
            // 参数类失败（无缓存 / 无网口名）不代表认证失败：本轮放弃并收敛为空闲，
            // 不调用 OnAuthFailed，避免把状态机打成永久失败（仅作用于重建链路）。
            NETMGR_EXT_LOG_W("AsyncRebuild: no reusable session (%{public}d), give up this round", ret);
            enterpriseRound_.store(false);
            authenticating_.store(false);
            EthEapStateManager::GetInstance().SetState(EthEapState::STATE_IDLE);
            return;
        }
        if (ret != EAP_ERRCODE_SUCCESS) {
            NETMGR_EXT_LOG_E("AsyncRebuild: rebuild supplicant session failed: %{public}d", ret);
            OnAuthFailed(reason);
            return;
        }
        NETMGR_EXT_LOG_I("AsyncRebuild: supplicant session rebuilt on %{public}s, wait for auth result",
            ifName.c_str());
    }).detach();
    // 真正发起重建后才重新计时等待认证结果；跳过分支不再排超时，避免 30s 空转轮次
    ScheduleAuthTimeoutCheck(generation);
    return RebuildResult::kStarted;
}

std::string EthEapAutoAuthController::GetCurrentIfName()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return ifName_;
}

void EthEapAutoAuthController::ScheduleAuthTimeoutCheck(uint32_t generation)
{
    std::thread([this, generation]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(AUTH_TIMEOUT_MS));
        if (authGeneration_.load() != generation || !authenticating_.load()) {
            return;
        }
        NETMGR_EXT_LOG_I("AuthTimeout: no auth result event, generation=%{public}u", generation);
        OnAuthTimeout();
    }).detach();
}

} // namespace NetManagerStandard
} // namespace OHOS
