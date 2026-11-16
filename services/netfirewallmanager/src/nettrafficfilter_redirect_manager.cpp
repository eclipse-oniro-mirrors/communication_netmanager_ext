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
#include "nettrafficfilter_iptables_command_builder.h"
#include "netsys_controller.h"
#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"
#include "singleton.h"
#include "ipc_skeleton.h"
#include "bundle_mgr_proxy.h"
#include "bundle_mgr_client.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <securec.h>
#include <sstream>
#include <iomanip>
#include "netmanager_base_common_utils.h"
#include "net_trafficfilter_type.h"
#include "nettrafficfilter_tproxy_resource_allocator.h"
#include "netfirewall_hisysevent.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr int32_t IPV6_PREFIX_MAX = 128;
constexpr int32_t IPV4_PREFIX_MAX = 32;
constexpr int32_t BUNDLE_LEN_MAX = 255;
constexpr int32_t REDIRECTOR_ID_START = 1000;

namespace {
/* 前置声明：定义在本文件后部匿名 namespace（family 显式转换/TPROXY 暂停标记
 * 命令构建），供前部 Add/Pause/Resume 等成员函数使用（先用后声明会编译失败） */
int32_t ToKernelFamily(TrafficFilterIPFamily family);
TrafficFilterIPFamily ToInternalFamily(int32_t kernelFamily);
void BuildTproxyPauseReturnCommands(const std::string &chainBase, bool insert,
    std::vector<std::string> &outCmds);
} // namespace

static bool ValidateIPMatchType(int32_t type)
{
    return type >= static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY) &&
           type <= static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI);
}

static bool ValidatePortMatchType(int32_t type)
{
    return type >= static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY) &&
           type <= static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_MULTI);
}

static bool IsValidIPFamilyValue(int32_t family)
{
    return family == static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4) ||
           family == static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V6);
}
static uint8_t GetMaxPrefixLenByFamily(int32_t family)
{
    if (family == static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V6)) {
        return IPV6_PREFIX_MAX;
    }
    return IPV4_PREFIX_MAX;
}

static bool HasUdpRuleInRules(const std::vector<TrafficFilterRedirectRule>& rules)
{
    for (const auto& rule : rules) {
        if (rule.protocol_ == NETTRAFFICFILTER_PROTO_UDP) {
            return true;
        }
    }
    return false;
}

void NetTrafficFilterRedirectManager::SortRedirectorList()
{
    NETMGR_EXT_LOG_I("SortRedirectorList started with %{public}zu redirectors", redirectorIdList_.size());
    std::sort(redirectorIdList_.begin(), redirectorIdList_.end(),
        [this](const std::string& a, const std::string& b) {
            auto itA = redirectors_.find(a);
            auto itB = redirectors_.find(b);
            if (itA == redirectors_.end() || itB == redirectors_.end() ||
                itA->second == nullptr || itB->second == nullptr) {
                return false;
            }
            return itA->second->GetPriority() < itB->second->GetPriority();
        });
    NETMGR_EXT_LOG_I("SortRedirectorList completed");
}

std::vector<std::string> NetTrafficFilterRedirectManager::GetActiveRedirectorsForHookPoint(
    TrafficFilterHookPoint hookPoint, TrafficFilterIPFamily family) const
{
    NETMGR_EXT_LOG_I("GetActiveRedirectorsForHookPoint: hookPoint=%{public}d, family=%{public}d",
        static_cast<int32_t>(hookPoint), static_cast<int32_t>(family));
    std::vector<std::string> activeRedirectors;
    for (const auto& redirectorId : redirectorIdList_) {
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end()) {
            continue;
        }
        auto redirector = it->second;
        if (redirector == nullptr) {
            continue;
        }
        if (redirector->IsPaused()) {
            continue;
        }
        if (!redirector->HasRules()) {
            continue;
        }
        std::vector<TrafficFilterRedirectRule> rules = redirector->GetRules();
        bool hasMatchedRule = false;
        for (const auto& rule : rules) {
            if (rule.hookPoint_ != static_cast<int32_t>(hookPoint)) {
                continue;
            }
            TrafficFilterIPFamily ruleFamily = DetermineRuleFamily(rule);
            if (ruleFamily == family) {
                hasMatchedRule = true;
                break;
            }
        }
        if (!hasMatchedRule) {
            continue;
        }
        activeRedirectors.push_back(redirectorId);
    }
    return activeRedirectors;
}

int32_t NetTrafficFilterRedirectManager::RemoveJumpRulesFromHookPoint(
    TrafficFilterHookPoint hookPoint, TrafficFilterIPFamily family)
{
    NETMGR_EXT_LOG_I("RemoveJumpRulesFromHookPoint: hookPoint=%{public}d, family=%{public}d",
        static_cast<int32_t>(hookPoint), static_cast<int32_t>(family));
    std::string hookPointName = NetTrafficFilterIptablesCommandBuilder::GetHookPointName(hookPoint);
    if (hookPointName.empty()) {
        NETMGR_EXT_LOG_E("invalid hook point name, hookPoint=%{public}d", static_cast<int32_t>(hookPoint));
        return -1;
    }
    for (const auto& [redirectorId, redirector] : redirectors_) {
        if (redirector == nullptr) {
            continue;
        }
        std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            redirector->GetCallingUid(), redirector->GetGroupId());
        std::string jumpCmd = NetTrafficFilterIptablesCommandBuilder::BuildDeleteJumpCommand(hookPointName, chainName);
        if (NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(jumpCmd, family) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_I("Jump rule not found or already removed, hookPoint=%{public}d, chain=%{public}s",
                static_cast<int32_t>(hookPoint), chainName.c_str());
        }
    }
    NETMGR_EXT_LOG_I("RemoveJumpRulesFromHookPoint completed");
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::UpdateGlobalJumpRules(
    TrafficFilterHookPoint hookPoint, TrafficFilterIPFamily family)
{
    NETMGR_EXT_LOG_I("UpdateGlobalJumpRules: hookPoint=%{public}d, family=%{public}d",
        static_cast<int32_t>(hookPoint), static_cast<int32_t>(family));
    if (RemoveJumpRulesFromHookPoint(hookPoint, family) != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_W("Failed to remove jump rules");
    }
    std::vector<std::string> activeRedirectors = GetActiveRedirectorsForHookPoint(hookPoint, family);
    std::string hookPointName = NetTrafficFilterIptablesCommandBuilder::GetHookPointName(hookPoint);
    if (hookPointName.empty()) {
        NETMGR_EXT_LOG_E("invalid hook point name, hookPoint=%{public}d",
            static_cast<int32_t>(hookPoint));
        return -1;
    }
    uint32_t position = 1;
    for (const auto& redirectorId : activeRedirectors) {
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end()) {
            continue;
        }
        auto redirector = it->second;
        std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            redirector->GetCallingUid(), redirector->GetGroupId());
        std::string addJumpCmd = NetTrafficFilterIptablesCommandBuilder::BuildInsertJumpToChainCommand(
            hookPointName, chainName, position);
        if (addJumpCmd.empty()) {
            NETMGR_EXT_LOG_E("empty add jump command");
            RemoveJumpRulesFromHookPoint(hookPoint, family);
            return -1;
        }
        int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(addJumpCmd, family);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to add jump rule for redirector %{public}s, position=%{public}u",
                redirectorId.c_str(), position);
            RemoveJumpRulesFromHookPoint(hookPoint, family);
            return ret;
        }
        position++;
    }
    NETMGR_EXT_LOG_I("UpdateGlobalJumpRules completed");
    return TRAFFICFILTER_OK;
}

TrafficFilterIPFamily NetTrafficFilterRedirectManager::GetIPFamilyFromMatch(const TrafficFilterIPMatch& ipMatch)
{
    NETMGR_EXT_LOG_I("GetIPFamilyFromMatch: type=%{public}d", ipMatch.type_);
    switch (ipMatch.type_) {
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE):
            return static_cast<TrafficFilterIPFamily>(ipMatch.single_.family_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_CIDR):
            return static_cast<TrafficFilterIPFamily>(ipMatch.cidr_.base_.family_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_RANGE):
            return static_cast<TrafficFilterIPFamily>(ipMatch.range_.start_.family_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI):
            if (ipMatch.multi_.ipCount_ > 0) {
                return static_cast<TrafficFilterIPFamily>(ipMatch.multi_.ips_[0].family_);
            }
            break;
        default:
            break;
    }
    return TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
}

TrafficFilterIPFamily NetTrafficFilterRedirectManager::DetermineRuleFamily(const TrafficFilterRedirectRule& rule)
{
    NETMGR_EXT_LOG_I("DetermineRuleFamily started");
    TrafficFilterIPFamily srcFamily = GetIPFamilyFromMatch(rule.srcIp_);
    TrafficFilterIPFamily dstFamily = GetIPFamilyFromMatch(rule.dstIp_);
    TrafficFilterIPFamily proxyFamily = static_cast<TrafficFilterIPFamily>(rule.proxyIp_.family_);
    if (srcFamily != TrafficFilterIPFamily::IP_FAMILY_UNSPEC &&
        dstFamily != TrafficFilterIPFamily::IP_FAMILY_UNSPEC &&
        srcFamily != dstFamily) {
        NETMGR_EXT_LOG_E("DetermineRuleFamily failed: src/dst family mismatch, src=%{public}d, dst=%{public}d",
            static_cast<int32_t>(srcFamily), static_cast<int32_t>(dstFamily));
        return TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
    }
    if (srcFamily != TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        return srcFamily;
    }
    if (dstFamily != TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        return dstFamily;
    }
    if (IsValidIPFamilyValue(static_cast<int32_t>(proxyFamily))) {
        NETMGR_EXT_LOG_I("DetermineRuleFamily result from proxyFamily=%{public}d",
            static_cast<int32_t>(proxyFamily));
        return proxyFamily;
    }
    NETMGR_EXT_LOG_E("DetermineRuleFamily failed: no valid family");
    return TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
}

bool NetTrafficFilterRedirectManager::ValidateCidrIPMatch(const TrafficFilterIPMatch& ipMatch)
{
    int32_t family = ipMatch.cidr_.base_.family_;
    if (!IsValidIPFamilyValue(family)) {
        return false;
    }
    uint8_t maxPrefix = GetMaxPrefixLenByFamily(family);
    if (ipMatch.cidr_.prefixLen_ > maxPrefix) {
        NETMGR_EXT_LOG_E("invalid CIDR prefix, family=%{public}d, prefix=%{public}u, max=%{public}u",
            family, ipMatch.cidr_.prefixLen_, maxPrefix);
        return false;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateRangeIPMatch(
    const TrafficFilterIPMatch& ipMatch)
{
    int32_t startFamily = ipMatch.range_.start_.family_;
    int32_t endFamily = ipMatch.range_.end_.family_;
    if (!IsValidIPFamilyValue(startFamily) || !IsValidIPFamilyValue(endFamily)) {
        return false;
    }
    if (startFamily != endFamily) {
        NETMGR_EXT_LOG_E("invalid IP range family mismatch, start=%{public}d, end=%{public}d",
            startFamily, endFamily);
        return false;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateMultiIPMatch(
    const TrafficFilterIPMatch& ipMatch)
{
    if (ipMatch.multi_.ipCount_ == 0 || ipMatch.multi_.ipCount_ > NETTRAFFICFILTER_MAX_MULTI_IP_COUNT) {
        return false;
    }
    int32_t firstFamily = ipMatch.multi_.ips_[0].family_;
    if (!IsValidIPFamilyValue(firstFamily)) {
        return false;
    }
    for (uint32_t i = 1; i < ipMatch.multi_.ipCount_; i++) {
        int32_t family = ipMatch.multi_.ips_[i].family_;
        if (!IsValidIPFamilyValue(family)) {
            return false;
        }
        if (family != firstFamily) {
            NETMGR_EXT_LOG_E("invalid IP multi family mismatch, first=%{public}d, family=%{public}d",
                firstFamily, family);
            return false;
        }
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateIPMatch(const TrafficFilterIPMatch& ipMatch)
{
    if (!ValidateIPMatchType(ipMatch.type_)) {
        return false;
    }
    switch (ipMatch.type_) {
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY):
            return true;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE):
            return IsValidIPFamilyValue(ipMatch.single_.family_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_CIDR):
            return ValidateCidrIPMatch(ipMatch);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_RANGE):
            return ValidateRangeIPMatch(ipMatch);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI):
            return ValidateMultiIPMatch(ipMatch);
        default:
            return false;
    }
}

bool NetTrafficFilterRedirectManager::ValidatePortMatch(const TrafficFilterPortMatch& portMatch)
{
    if (!ValidatePortMatchType(portMatch.type_)) {
        return false;
    }
    if (portMatch.type_ == static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_RANGE)) {
        if (portMatch.range_.startPort_ > portMatch.range_.endPort_) {
            NETMGR_EXT_LOG_E("invalid port range, start=%{public}u, end=%{public}u",
                portMatch.range_.startPort_, portMatch.range_.endPort_);
            return false;
        }
    }
    if (portMatch.type_ == static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_MULTI)) {
        /* iptables multiport supports at most 15 ports per rule; a rule with more ports would be
         * accepted here but always rejected by iptables, so reject it up front. */
        if (portMatch.multi_.portCount_ > NETTRAFFICFILTER_MAX_IPTABLES_MULTIPORT_COUNT) {
            NETMGR_EXT_LOG_E("multi port count %{public}u exceeds iptables limit %{public}u",
                portMatch.multi_.portCount_, NETTRAFFICFILTER_MAX_IPTABLES_MULTIPORT_COUNT);
            return false;
        }
        if (portMatch.multi_.portCount_ == 0) {
            return false;
        }
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateInterfaceMatch(const TrafficFilterInterfaceMatch& ifMatch)
{
    if (ifMatch.enabled_) {
        if (!CommonUtils::CheckIfaceName(ifMatch.ifName_)) {
            return false;
        }
        return true;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateIPFamilyConsistency(
    const TrafficFilterIPMatch& srcIp, const TrafficFilterIPMatch& dstIp)
{
    TrafficFilterIPFamily srcFamily = GetIPFamilyFromMatch(srcIp);
    TrafficFilterIPFamily dstFamily = GetIPFamilyFromMatch(dstIp);
    if (srcFamily == TrafficFilterIPFamily::IP_FAMILY_UNSPEC &&
        dstFamily == TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        return true;
    }
    if (srcFamily == TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        return true;
    }
    if (dstFamily == TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        return true;
    }
    if (srcFamily != dstFamily) {
        return false;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateUidMatch(const TrafficFilterRedirectRule& rule)
{
    bool uidStartSet = rule.uidStart_ != static_cast<uint32_t>(-1);
    bool uidEndSet = rule.uidEnd_ != static_cast<uint32_t>(-1);
    // 两者都未设置，表示不启用 UID 匹配
    if (!uidStartSet && !uidEndSet) {
        return true;
    }
    // 只设置一边，参数不完整
    if (uidStartSet != uidEndSet) {
        NETMGR_EXT_LOG_E("UID match invalid: uidStartSet=%{public}d, uidEndSet=%{public}d",
            uidStartSet, uidEndSet);
        return false;
    }
    if (rule.uidStart_ > rule.uidEnd_) {
        NETMGR_EXT_LOG_E("UID match invalid: uidStart=%{public}u > uidEnd=%{public}u",
            rule.uidStart_, rule.uidEnd_);
        return false;
    }
    if (rule.hookPoint_ != static_cast<int32_t>(TrafficFilterHookPoint::HOOK_OUTPUT)) {
        NETMGR_EXT_LOG_E("UID owner match only supports OUTPUT hook, hookPoint=%{public}d",
            rule.hookPoint_);
        return false;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateCreateRedirectorParams(
    const std::string& bundleName, uint32_t groupId, uint32_t priority)
{
    if (bundleName.empty()) {
        return false;
    }
    if (bundleName.length() > BUNDLE_LEN_MAX) {
        return false;
    }

    if (groupId < NETTRAFFICFILTER_MIN_GROUP_ID || groupId > NETTRAFFICFILTER_MAX_GROUP_ID) {
        return false;
    }

    if (priority < NETTRAFFICFILTER_MIN_PRIORITY || priority > NETTRAFFICFILTER_MAX_PRIORITY) {
        return false;
    }
    return true;
}

bool NetTrafficFilterRedirectManager::ValidateProxyFamilyConsistency(const TrafficFilterRedirectRule& rule)
{
    TrafficFilterIPFamily ruleFamily = DetermineRuleFamily(rule);
    TrafficFilterIPFamily proxyFamily = static_cast<TrafficFilterIPFamily>(rule.proxyIp_.family_);
    if (!IsValidIPFamilyValue(static_cast<int32_t>(ruleFamily))) {
        NETMGR_EXT_LOG_E("invalid rule family: %{public}d", static_cast<int32_t>(ruleFamily));
        return false;
    }
    if (!IsValidIPFamilyValue(static_cast<int32_t>(proxyFamily))) {
        NETMGR_EXT_LOG_E("invalid proxy family: %{public}d", static_cast<int32_t>(proxyFamily));
        return false;
    }
    if (ruleFamily != proxyFamily) {
        NETMGR_EXT_LOG_E("proxy family mismatch, ruleFamily=%{public}d, proxyFamily=%{public}d",
            static_cast<int32_t>(ruleFamily), static_cast<int32_t>(proxyFamily));
        return false;
    }
    return true;
}

NetTrafficFilterRedirectManager& NetTrafficFilterRedirectManager::GetInstance()
{
    static NetTrafficFilterRedirectManager instance;
    return instance;
}

NetTrafficFilterRedirectManager::NetTrafficFilterRedirectManager()
    : redirectorIdCounter_(REDIRECTOR_ID_START)
{}

NetTrafficFilterRedirectManager::~NetTrafficFilterRedirectManager() {}

int32_t NetTrafficFilterRedirectManager::CreateRedirector(const std::string& bundleName,
    uint32_t groupId, uint32_t priority, std::string& redirectorId)
{
    NETMGR_EXT_LOG_I("CreateRedirector called: bundleName=%{public}s, groupId=%{public}u, priority=%{public}u",
        bundleName.c_str(), groupId, priority);
    if (!ValidateCreateRedirectorParams(bundleName, groupId, priority)) {
        NETMGR_EXT_LOG_E("CreateRedirector parameter validation failed");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }

    int32_t callingUid = IPCSkeleton::GetCallingUid();
    int32_t callingPid = IPCSkeleton::GetCallingPid();
    std::lock_guard<std::mutex> lock(mutex_);

    if (IsRedirectorExists(bundleName, groupId)) {
        NETMGR_EXT_LOG_E("Redirector already exists for bundleName=%{public}s, groupId=%{public}u",
            bundleName.c_str(), groupId);
        return TRAFFICFILTER_ERROR_GROUP_ID_IN_USE;
    }

    redirectorId = GenerateRedirectorId();
    std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(callingUid, groupId);
    std::string createChainCmd = NetTrafficFilterIptablesCommandBuilder::BuildCreateChainCommand(chainName);
    int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
        createChainCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to create iptables chain for redirector");
        return -1;
    }

    auto redirector = std::make_shared<NetTrafficFilterRedirectorContext>(
        redirectorId, bundleName, groupId, priority);
    redirector->SetCallingInfo(callingUid, callingPid);
    redirectors_[redirectorId] = redirector;
    bundleNameToRedirectorsMap_[bundleName].push_back(redirectorId);
    redirectorIdList_.push_back(redirectorId);
    SortRedirectorList();

    NETMGR_EXT_LOG_I("Redirector created: id=%{public}s, bundleName=%{public}s, groupId=%{public}u, "
        "uid=%{public}d, pid=%{public}d, chain=%{public}s",
        redirectorId.c_str(), bundleName.c_str(), groupId, callingUid, callingPid, chainName.c_str());
    HandleTrafficFilterObserverRegistration(bundleName, callingUid, callingPid);
    return TRAFFICFILTER_OK;
}

bool NetTrafficFilterRedirectManager::IsRedirectorExists(
    const std::string& bundleName, uint32_t groupId)
{
    auto bundleMapIt = bundleNameToRedirectorsMap_.find(bundleName);
    if (bundleMapIt == bundleNameToRedirectorsMap_.end()) {
        return false;
    }

    for (const auto& existingRedirectorId : bundleMapIt->second) {
        auto existingRedirectorIt = redirectors_.find(existingRedirectorId);
        if (existingRedirectorIt != redirectors_.end() && existingRedirectorIt->second != nullptr) {
            if (existingRedirectorIt->second->GetGroupId() == groupId) {
                return true;
            }
        }
    }
    return false;
}

int32_t NetTrafficFilterRedirectManager::CleanupRedirectorIptablesResources(const std::string& chainName,
    const std::set<TrafficFilterHookPoint>& usedHookPoints)
{
    NETMGR_EXT_LOG_I("CleanupRedirectorIptablesResources: chainName=%{public}s", chainName.c_str());

    for (auto hookPoint : usedHookPoints) {
        std::string hookPointName = NetTrafficFilterIptablesCommandBuilder::GetHookPointName(hookPoint);
        std::string jumpCmd = NetTrafficFilterIptablesCommandBuilder::BuildDeleteJumpCommand(
            hookPointName, chainName);
        if (NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            jumpCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_I("Jump rule not found for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
        }
    }

    std::string clearChainCmd = NetTrafficFilterIptablesCommandBuilder::BuildFlushChainCommand(chainName);
    int32_t flushRet = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
        clearChainCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
    if (flushRet != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to flush chain");
        return flushRet;
    }

    std::string deleteChainCmd = NetTrafficFilterIptablesCommandBuilder::BuildDeleteChainCommand(chainName);
    int32_t deleteRet = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
        deleteChainCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
    if (deleteRet != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_W("Failed to delete chain");
        return deleteRet;
    }

    NETMGR_EXT_LOG_I("CleanupRedirectorIptablesResources completed");
    return TRAFFICFILTER_OK;
}

void NetTrafficFilterRedirectManager::RemoveRedirectorFromDataStructures(const std::string& redirectorId,
    const std::string& bundleName)
{
    NETMGR_EXT_LOG_I("RemoveRedirectorFromDataStructures: redirectorId=%{public}s, bundleName=%{public}s",
        redirectorId.c_str(), bundleName.c_str());

    redirectors_.erase(redirectorId);

    auto& bundleRedirectors = bundleNameToRedirectorsMap_[bundleName];
    auto redirectorIt = std::find(bundleRedirectors.begin(), bundleRedirectors.end(), redirectorId);
    if (redirectorIt != bundleRedirectors.end()) {
        bundleRedirectors.erase(redirectorIt);
    }
    if (bundleRedirectors.empty()) {
        bundleNameToRedirectorsMap_.erase(bundleName);
    }

    auto listIt = std::remove(redirectorIdList_.begin(), redirectorIdList_.end(), redirectorId);
    if (listIt != redirectorIdList_.end()) {
        redirectorIdList_.erase(listIt, redirectorIdList_.end());
    }

    NETMGR_EXT_LOG_I("RemoveRedirectorFromDataStructures completed");
}

void NetTrafficFilterRedirectManager::RebuildGlobalJumpRulesAfterDestroy(
    const std::set<TrafficFilterHookPoint>& usedHookPoints)
{
    NETMGR_EXT_LOG_I("RebuildGlobalJumpRulesAfterDestroy: %{public}zu hook points", usedHookPoints.size());

    for (auto hookPoint : usedHookPoints) {
        int32_t retV4 = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V4);
        if (retV4 != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_W("Failed to update IPv4 jump rules for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
        }

        int32_t retV6 = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V6);
        if (retV6 != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_W("Failed to update IPv6 jump rules for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
        }
    }

    NETMGR_EXT_LOG_I("RebuildGlobalJumpRulesAfterDestroy completed");
}

int32_t NetTrafficFilterRedirectManager::RollbackRedirectorRules(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector, const std::string& chainName,
    const std::vector<TrafficFilterRedirectRule>& oldRules, const std::set<TrafficFilterHookPoint>& affectedHookPoints)
{
    NETMGR_EXT_LOG_W("Rolling back redirector rules, chainName=%{public}s",
        chainName.c_str());
    if (redirector == nullptr) {
        NETMGR_EXT_LOG_E("Rollback failed: redirector is null");
        return -1;
    }
    if (redirector->RestoreRules(oldRules) != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Rollback failed: RestoreRules failed");
        return -1;
    }
    int32_t ret = ApplyRulesToChain(redirector, chainName);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Rollback failed: failed to restore old rules to iptables chain");
        return -1;
    }
    bool globalJumpFailed = false;
    for (auto hookPoint : affectedHookPoints) {
        ret = ApplyGlobalJumpRules(hookPoint);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E(
                "Rollback failed: failed to rebuild global jump rules, hookPoint=%{public}d",
                static_cast<int32_t>(hookPoint));
            globalJumpFailed = true;
        }
    }
    if (globalJumpFailed) {
        NETMGR_EXT_LOG_W("Rollback completed with some global jump rule failures");
        return -1;
    }
    NETMGR_EXT_LOG_I("Rollback redirector rules completed");
    return TRAFFICFILTER_OK;
}

bool NetTrafficFilterRedirectManager::HasOtherRedirectorsForUid(int32_t callingUid)
{
    for (const auto& [id, redir] : redirectors_) {
        if (redir == nullptr) {
            continue;
        }
        if (redir->GetCallingUid() == callingUid) {
            return true;
        }
    }
    return false;
}

int32_t NetTrafficFilterRedirectManager::DestroyRedirector(const std::string& redirectorId)
{
    NETMGR_EXT_LOG_I("DestroyRedirector called: redirectorId=%{public}s", redirectorId.c_str());
    return DestroyRedirectorInternal(redirectorId, true);
}

/* Destroy 中段：释放 TPROXY 资源 + 清 iptables + 摘表 + 重建跳转规则。
 * 锁纪律（udp.md §7.6）：调用方持 manager.mutex_（unique_lock），此处
 * 解锁执行 ReleaseTproxyResource 后重新加锁做内存收尾。 */
int32_t NetTrafficFilterRedirectManager::ReleaseAndCleanupRedirectorIo(std::unique_lock<std::mutex>& lock,
    const std::string& redirectorId, const std::string& bundleName, const std::string& chainName,
    const std::set<TrafficFilterHookPoint>& usedHookPoints)
{
    /* 释放 TPROXY 资源：iptables/ip 不得持 manager.mutex_（udp.md §7.6）。
     * 此时 redirector 仍在表中（RemoveRedirectorFromDataStructures 在下方），
     * ReleaseTproxyResource 内部自取 mutex_ 做阶段一，无死锁。 */
    lock.unlock();
    (void)ReleaseTproxyResource(redirectorId);
    lock.lock();

    int32_t cleanupRet = CleanupRedirectorIptablesResources(chainName, usedHookPoints);
    if (cleanupRet != TRAFFICFILTER_OK) {
        /* keep the in-memory redirector record so a later retry can find and clean it up again */
        NETMGR_EXT_LOG_E("Failed to clean up iptables resources, keep redirector %{public}s",
            redirectorId.c_str());
        return cleanupRet;
    }

    RemoveRedirectorFromDataStructures(redirectorId, bundleName);
    RebuildGlobalJumpRulesAfterDestroy(usedHookPoints);
    return TRAFFICFILTER_OK;
}

/* Destroy 尾段：该 uid 最后一个 redirector 销毁后注销 appmgr 观察者
 * （helper 在 observerMutex_ 外做 appmgr IPC） */
void NetTrafficFilterRedirectManager::CleanupObserverAfterDestroy(int32_t callingUid)
{
    if (callingUid != -1 && !HasOtherRedirectorsForUid(callingUid)) {
        UnregisterTrafficFilterObserver(callingUid, nullptr);
        NETMGR_EXT_LOG_I("Cleaned up observer for uid=%{public}d (last redirector destroyed)", callingUid);
    }
}

int32_t NetTrafficFilterRedirectManager::DestroyRedirectorInternal(const std::string& redirectorId, bool checkCaller)
{
    NETMGR_EXT_LOG_I("DestroyRedirectorInternal called: redirectorId=%{public}s, checkCaller=%{public}d",
        redirectorId.c_str(), static_cast<int32_t>(checkCaller));

    int32_t callingUid = -1;
    std::string bundleName;
    std::string chainName;
    std::set<TrafficFilterHookPoint> usedHookPoints;

    {
        std::unique_lock<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end()) {
            NETMGR_EXT_LOG_E("Redirector not found: %{public}s", redirectorId.c_str());
            return TRAFFICFILTER_ERROR_NOT_FOUND;
        }

        auto& redirector = it->second;
        if (redirector == nullptr) {
            NETMGR_EXT_LOG_E("DestroyRedirector redirector is null: %{public}s", redirectorId.c_str());
            return TRAFFICFILTER_ERROR_NOT_FOUND;
        }
        bundleName = redirector->GetBundleName();
        callingUid = redirector->GetCallingUid();
        int32_t callerUid = IPCSkeleton::GetCallingUid();
        if (checkCaller && callerUid != callingUid) {
            NETMGR_EXT_LOG_E("permission denied");
            return TRAFFICFILTER_ERROR_PERMISSION_DENIED;
        }
        chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            callingUid, redirector->GetGroupId());

        std::vector<TrafficFilterRedirectRule> rules = redirector->GetRules();
        for (const auto& rule : rules) {
            usedHookPoints.insert(static_cast<TrafficFilterHookPoint>(rule.hookPoint_));
        }

        int32_t cleanupRet = ReleaseAndCleanupRedirectorIo(lock, redirectorId, bundleName,
            chainName, usedHookPoints);
        if (cleanupRet != TRAFFICFILTER_OK) {
            return cleanupRet;
        }
    }

    CleanupObserverAfterDestroy(callingUid);

    NETMGR_EXT_LOG_I("Redirector destroyed: id=%{public}s, bundleName=%{public}s",
        redirectorId.c_str(), bundleName.c_str());
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::DestroyRedirectorsByBundleName(const std::string& bundleName)
{
    NETMGR_EXT_LOG_I("DestroyRedirectorsByBundleName called: bundleName=%{public}s", bundleName.c_str());
    std::vector<std::string> redirectorsToDestroy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto mapIt = bundleNameToRedirectorsMap_.find(bundleName);
        if (mapIt == bundleNameToRedirectorsMap_.end()) {
            NETMGR_EXT_LOG_I("No redirectors found for bundleName: %{public}s", bundleName.c_str());
            return -1;
        }
        redirectorsToDestroy = mapIt->second;
    }
    int32_t failCount = 0;
    for (const auto& redirectorId : redirectorsToDestroy) {
        int32_t ret = DestroyRedirectorInternal(redirectorId, false);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to destroy redirector %{public}s for bundle %{public}s",
                redirectorId.c_str(), bundleName.c_str());
            failCount++;
        }
    }
    NETMGR_EXT_LOG_I("Destroyed redirectors for bundleName: %{public}s, failCount=%{public}d",
        bundleName.c_str(), failCount);
    return failCount > 0 ? -1 : TRAFFICFILTER_OK;
}

bool NetTrafficFilterRedirectManager::ValidateRuleForAdd(const TrafficFilterRedirectRule& rule)
{
    if (!ValidateRedirectRuleFields(rule)) {
        NETMGR_EXT_LOG_E("AddRedirectRule field validation failed");
        return false;
    }
    if (!ValidateIPMatch(rule.srcIp_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule src IP validation failed");
        return false;
    }
    if (!ValidateIPMatch(rule.dstIp_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule dst IP validation failed");
        return false;
    }
    if (!ValidatePortMatch(rule.srcPort_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule src port validation failed");
        return false;
    }
    if (!ValidatePortMatch(rule.dstPort_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule dst port validation failed");
        return false;
    }
    if (!ValidateInterfaceMatch(rule.inInterface_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule in interface validation failed");
        return false;
    }
    if (!ValidateInterfaceMatch(rule.outInterface_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule out interface validation failed");
        return false;
    }
    if (!ValidateUidMatch(rule)) {
        NETMGR_EXT_LOG_E("AddRedirectRule UID match validation failed");
        return false;
    }
    if (!ValidateIPFamilyConsistency(rule.srcIp_, rule.dstIp_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule IP family consistency validation failed");
        return false;
    }
    /* proxyIp/proxyPort 是 TCP DNAT 目标；UDP 走 TPROXY 不改包，不需要填写 */
    if (rule.protocol_ != NETTRAFFICFILTER_PROTO_UDP) {
        if (!ValidateProxyFamilyConsistency(rule)) {
            NETMGR_EXT_LOG_E("AddRedirectRule proxy family consistency validation failed");
            return false;
        }
        if (rule.proxyPort_ == 0) {
            NETMGR_EXT_LOG_E("AddRedirectRule proxy port validation failed");
            return false;
        }
    }
    return true;
}

int32_t NetTrafficFilterRedirectManager::ApplyRulesToChain(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& chainName)
{
    if (redirector == nullptr) {
        NETMGR_EXT_LOG_E("ApplyRulesToChain failed: redirector is null");
        return -1;
    }
    std::string clearChainCmd = NetTrafficFilterIptablesCommandBuilder::BuildFlushChainCommand(chainName);
    int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
        clearChainCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to flush chain: %{public}s", clearChainCmd.c_str());
        return -1;
    }
    if (redirector->IsPaused()) {
        NETMGR_EXT_LOG_I("Redirector is paused, appending pause rule first");
        std::string pauseCmd = NetTrafficFilterIptablesCommandBuilder::BuildAppendPauseRuleCommand(chainName);
        if (pauseCmd.empty()) {
            NETMGR_EXT_LOG_E("Empty append pause command");
            return -1;
        }
        ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            pauseCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to append pause rule: %{private}s", pauseCmd.c_str());
            return -1;
        }
    }
    std::vector<TrafficFilterRedirectRule> sortedRules = redirector->GetSortedRules();
    if (sortedRules.empty()) {
        NETMGR_EXT_LOG_I("No rules to apply for chain: %{public}s", chainName.c_str());
        return TRAFFICFILTER_OK;
    }
    return AppendRedirectRulesToChain(sortedRules, chainName);
}

int32_t NetTrafficFilterRedirectManager::AppendRedirectRulesToChain(
    const std::vector<TrafficFilterRedirectRule>& sortedRules, const std::string& chainName)
{
    NETMGR_EXT_LOG_I("Appending %{public}zu sorted rules to chain", sortedRules.size());
    uint32_t successCount = 0;
    uint32_t failedCount = 0;
    for (const auto& sortedRule : sortedRules) {
        TrafficFilterIPFamily ruleFamily = DetermineRuleFamily(sortedRule);
        if (ruleFamily != TrafficFilterIPFamily::IP_FAMILY_V4 &&
            ruleFamily != TrafficFilterIPFamily::IP_FAMILY_V6) {
            NETMGR_EXT_LOG_E("Invalid rule family, skip rule: %{public}d", static_cast<int32_t>(ruleFamily));
            failedCount++;
            continue;
        }
        std::string addCmd = NetTrafficFilterIptablesCommandBuilder::BuildAppendRedirectCommand(sortedRule, chainName);
        if (addCmd.empty()) {
            NETMGR_EXT_LOG_E("Empty append redirect command, skip rule");
            failedCount++;
            continue;
        }
        int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            addCmd, ruleFamily);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to append redirect rule, continue next. family=%{public}d, command=%{private}s",
                static_cast<int32_t>(ruleFamily), addCmd.c_str());
            failedCount++;
            continue;
        }
        successCount++;
    }
    NETMGR_EXT_LOG_I("AppendRedirectRulesToChain finished: success=%{public}u, failed=%{public}u",
        successCount, failedCount);
    if (successCount > 0) {
        if (failedCount > 0) {
            NETMGR_EXT_LOG_W("Some rules failed, but successful rules have been applied");
        }
        return TRAFFICFILTER_OK;
    }
    NETMGR_EXT_LOG_E("All redirect rules failed to apply");
    return -1;
}

int32_t NetTrafficFilterRedirectManager::ApplyGlobalJumpRules(TrafficFilterHookPoint hookPoint)
{
    int32_t ret = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V4);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to update jump rules");
        return -1;
    }
    ret = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V6);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to update V6 jump rules, rolling back V4");
        int32_t rollbackRet = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V4);
        if (rollbackRet != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("V4 rollback also failed for hookPoint=%{public}d",
                static_cast<int32_t>(hookPoint));
        }
        return -1;
    }
    return TRAFFICFILTER_OK;
}

/* Add 前置：UDP 规则先确保 TPROXY 资源就绪。
 * EnsureTproxyResource 自行取 mutex_/ruleMutex_，在 manager.mutex_ 外执行 IPC
 * （udp.md §7.6），必须在 AddRedirectRule 的 unique_lock 之前调用。 */
int32_t NetTrafficFilterRedirectManager::EnsureUdpTproxyBeforeAdd(
    const std::string& redirectorId, const TrafficFilterRedirectRule& rule,
    TrafficFilterIPFamily& udpFamily)
{
    if (rule.protocol_ != NETTRAFFICFILTER_PROTO_UDP) {
        return TRAFFICFILTER_OK;
    }
    udpFamily = DetermineRuleFamily(rule);
    int32_t ensureRet = EnsureTproxyResource(redirectorId, udpFamily, rule);
    if (ensureRet != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("AddRedirectRule ensure tproxy resource failed: %{public}d", ensureRet);
        return ensureRet;
    }
    return TRAFFICFILTER_OK;
}

/* UDP 分支 I/O：锁内拼好的命令组在 redirector->ruleMutex_ 内原子下发。
 * 调用约定：调用方已 unlock manager.mutex_（udp.md §7.6）。
 * 锁序始终 manager→rule，与 Destroy/Release 一致无死锁。 */
bool NetTrafficFilterRedirectManager::AppendTproxyRuleIo(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::vector<std::string>& chainCmds, const std::vector<std::string>& pauseCmds,
    const std::vector<std::string>& ruleCmds, TrafficFilterIPFamily udpFamily, bool hasUdpRule)
{
    std::lock_guard<std::mutex> ruleLock(redirector->GetRuleMutex());
    bool chainOk = true;
    if (!hasUdpRule) {
        chainOk = (AppendRulesAtomic(chainCmds, udpFamily) == TRAFFICFILTER_OK);
    }
    if (chainOk && !pauseCmds.empty()) {
        (void)AppendRulesAtomic(pauseCmds, udpFamily);
    }
    if (chainOk) {
        chainOk = (AppendRulesAtomic(ruleCmds, udpFamily) == TRAFFICFILTER_OK);
    }
    return chainOk;
}

/* UDP 分支：iptables/ip 等 I/O 不得持 manager.mutex_（udp.md §7.6）。
 * 先在锁内完成内存操作并捕获所需值，再解锁、取 redirector->ruleMutex_
 * 执行 I/O。失败时回滚内存规则并回收 TPROXY 资源。 */
int32_t NetTrafficFilterRedirectManager::ApplyUdpRuleAfterPrepare(
    std::unique_lock<std::mutex>& lock,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& redirectorId, const TrafficFilterRedirectRule& rule,
    const std::string& chainName, bool hasUdpRule,
    const std::vector<TrafficFilterRedirectRule>& oldRules, TrafficFilterIPFamily udpFamily)
{
    const TproxyResource res = redirector->GetTproxyResource();
    const bool wasPaused = redirector->IsPaused();
    const bool shouldPause = wasPaused || !isGloballyEnabled_.load();

    /* 1) 首次 UDP 规则：建双链 + 挂链（锁内拼命令，锁外执行） */
    std::vector<std::string> chainCmds;
    if (!hasUdpRule) {
        NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainCreateCommands(chainName, res, chainCmds);
        NetTrafficFilterIptablesCommandBuilder::BuildTproxyJumpCommands(
            chainName, redirector->GetPriority(), chainCmds);
    }

    /* 2) 规则命令（锁内拼命令） */
    std::vector<std::string> ruleCmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(
        rule, res, chainName, static_cast<uint32_t>(redirector->GetCallingUid()), ruleCmds);

    /* 3) 暂停标记命令 */
    std::vector<std::string> pauseCmds;
    if (shouldPause && (!hasUdpRule || !wasPaused)) {
        BuildTproxyPauseReturnCommands(chainName, true, pauseCmds);
    }

    /* 释放 manager.mutex_，I/O 在 ruleMutex_ 内执行 */
    lock.unlock();
    bool chainOk = AppendTproxyRuleIo(redirector, chainCmds, pauseCmds, ruleCmds, udpFamily, hasUdpRule);
    if (!chainOk) {
        NETMGR_EXT_LOG_E("AddRedirectRule tproxy chain/rule failed");
        redirector->RestoreRules(oldRules);
        if (!hasUdpRule) {
            /* ReleaseTproxyResource 内部自取 manager.mutex_，此时无锁持有，无死锁 */
            (void)ReleaseTproxyResource(redirectorId);
        }
        return -1;
    }
    if (shouldPause) {
        redirector->SetPaused(true);
    }
    NetFirewallHisysEvent::SendTproxyRuleAddReport(redirectorId, redirector->GetCallingUid(),
        static_cast<uint8_t>(ToKernelFamily(udpFamily)), TRAFFICFILTER_OK);
    return TRAFFICFILTER_OK;
}

/* TCP 分支：下发链内规则与全局跳转规则，任一失败均回滚 */
int32_t NetTrafficFilterRedirectManager::ApplyTcpRuleAfterPrepare(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& chainName, const std::vector<TrafficFilterRedirectRule>& oldRules,
    TrafficFilterHookPoint newHookPoint, const std::set<TrafficFilterHookPoint>& affectedHookPoints)
{
    if (ApplyRulesToChain(redirector, chainName) != TRAFFICFILTER_OK) {
        if (RollbackRedirectorRules(redirector, chainName, oldRules, affectedHookPoints) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Rollback failed after ApplyRulesToChain failure");
        }
        return -1;
    }
    if (ApplyGlobalJumpRules(newHookPoint) != TRAFFICFILTER_OK) {
        if (RollbackRedirectorRules(redirector, chainName, oldRules, affectedHookPoints) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Rollback failed after ApplyGlobalJumpRules failure");
        }
        return -1;
    }
    return TRAFFICFILTER_OK;
}

/* 全局开关关闭分支：规则只入内存并置暂停态，不下发 iptables */
void NetTrafficFilterRedirectManager::HandleGlobalDisabledAfterAdd(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector)
{
    NETMGR_EXT_LOG_I("Global disabled, rules added internally but not applied to iptables");
    if (redirector->HasRules() && !redirector->IsPaused()) {
        redirector->SetPaused(true);
    }
}

int32_t NetTrafficFilterRedirectManager::AddRedirectRule(const std::string& redirectorId,
    const TrafficFilterRedirectRule* rule)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed: rule is null");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (!ValidateRuleForAdd(*rule)) {
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }

    TrafficFilterIPFamily udpFamily = TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
    int32_t ensureRet = EnsureUdpTproxyBeforeAdd(redirectorId, *rule, udpFamily);
    if (ensureRet != TRAFFICFILTER_OK) {
        return ensureRet;
    }
    const bool isUdp = (rule->protocol_ == NETTRAFFICFILTER_PROTO_UDP);

    std::unique_lock<std::mutex> lock(mutex_);
    auto it = redirectors_.find(redirectorId);
    if (it == redirectors_.end()) {
        NETMGR_EXT_LOG_E("AddRedirectRule redirector not found: %{public}s", redirectorId.c_str());
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    auto& redirector = it->second;
    std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
        redirector->GetCallingUid(), redirector->GetGroupId());
    TrafficFilterHookPoint newHookPoint = static_cast<TrafficFilterHookPoint>(rule->hookPoint_);
    std::vector<TrafficFilterRedirectRule> oldRules = redirector->GetRules();
    const bool hasUdpRule = HasUdpRuleInRules(oldRules);
    std::set<TrafficFilterHookPoint> oldHookPoints = redirector->GetUsedHookPoints();
    std::set<TrafficFilterHookPoint> affectedHookPoints = oldHookPoints;
    affectedHookPoints.insert(newHookPoint);
    int32_t addRet = redirector->AddRuleWithPriority(*rule);
    if (addRet != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed to add rule with priority");
        redirector->RestoreRules(oldRules);
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (isUdp) {
        return ApplyUdpRuleAfterPrepare(lock, redirector, redirectorId, *rule, chainName,
            hasUdpRule, oldRules, udpFamily);
    }
    if (isGloballyEnabled_.load()) {
        return ApplyTcpRuleAfterPrepare(redirector, chainName, oldRules, newHookPoint, affectedHookPoints);
    }
    HandleGlobalDisabledAfterAdd(redirector);
    NETMGR_EXT_LOG_I("Redirect rule added successfully");
    return TRAFFICFILTER_OK;
}

/* 按链删除各 hookPoint 上的跳转规则（Clear/Pause 共用；规则不存在仅记日志） */
void NetTrafficFilterRedirectManager::RemoveJumpRulesForChain(const std::string& chainName,
    const std::set<TrafficFilterHookPoint>& usedHookPoints)
{
    for (auto hookPoint : usedHookPoints) {
        std::string hookPointName = NetTrafficFilterIptablesCommandBuilder::GetHookPointName(hookPoint);
        std::string jumpCmd = NetTrafficFilterIptablesCommandBuilder::BuildDeleteJumpCommand(
            hookPointName, chainName);
        if (NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            jumpCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_I("Jump rule not found for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
        }
    }
}

int32_t NetTrafficFilterRedirectManager::ClearRedirectRule(const std::string& redirectorId)
{
    NETMGR_EXT_LOG_I("ClearRedirectRule called: redirectorId=%{public}s", redirectorId.c_str());
    std::unique_lock<std::mutex> lock(mutex_);

    auto it = redirectors_.find(redirectorId);
    if (it == redirectors_.end()) {
        NETMGR_EXT_LOG_E("ClearRedirectRule redirector not found: %{public}s", redirectorId.c_str());
        return -1;
    }

    auto& redirector = it->second;
    if (redirector == nullptr) {
        NETMGR_EXT_LOG_E("ClearRedirectRule redirector is null: %{public}s", redirectorId.c_str());
        return -1;
    }
    if (redirector->GetCallingUid() != IPCSkeleton::GetCallingUid()) {
        NETMGR_EXT_LOG_E("permission denied");
        return -1;
    }
    std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
        redirector->GetCallingUid(), redirector->GetGroupId());

    NETMGR_EXT_LOG_I("Removing jump rules for hookPoints");
    std::set<TrafficFilterHookPoint> usedHookPoints = redirector->GetUsedHookPoints();
    RemoveJumpRulesForChain(chainName, usedHookPoints);

    std::string clearChainCmd = NetTrafficFilterIptablesCommandBuilder::BuildFlushChainCommand(chainName);
    NETMGR_EXT_LOG_I("Flushing chain for clear rules: %{public}s", chainName.c_str());
    int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
        clearChainCmd, TrafficFilterIPFamily::IP_FAMILY_V4V6);
    if (ret != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to flush chain during clear rules");
        return -1;
    }

    if (redirector->ClearRules() != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_W("Failed to clear rules from internal storage");
    }
    int32_t clearUid = redirector->GetCallingUid();
    /* 释放 TPROXY 资源：iptables/ip 不得持 manager.mutex_（udp.md §7.6） */
    lock.unlock();
    (void)ReleaseTproxyResource(redirectorId);
    lock.lock();
    NetFirewallHisysEvent::SendTproxyRuleClearReport(redirectorId, clearUid, TRAFFICFILTER_OK);
    NETMGR_EXT_LOG_I("Cleared all rules from redirector: %{public}s", redirectorId.c_str());
    return TRAFFICFILTER_OK;
}

/* UDP 暂停/恢复标记 I/O：移出 manager.mutex_ 执行（udp.md §7.6）。
 * pause=true 在 _PRE/_OUT 链头插 -j RETURN 暂停标记，false 删除标记恢复。
 * 调用约定：调用方持 manager.mutex_（unique_lock），本函数解锁执行后重新加锁。 */
void NetTrafficFilterRedirectManager::SetTproxyPauseMarkerIoOut(std::unique_lock<std::mutex>& lock,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& chainName, bool pause)
{
    const TproxyResource res = redirector->GetTproxyResource();
    if (!res.valid) {
        return;
    }
    std::vector<std::string> pauseCmds;
    BuildTproxyPauseReturnCommands(chainName, pause, pauseCmds);
    const TrafficFilterIPFamily udpFamily = ToInternalFamily(static_cast<int32_t>(res.family));
    lock.unlock();
    {
        std::lock_guard<std::mutex> ruleLock(redirector->GetRuleMutex());
        (void)AppendRulesAtomic(pauseCmds, udpFamily);
    }
    lock.lock();
}

int32_t NetTrafficFilterRedirectManager::PauseAllRedirectors()
{
    NETMGR_EXT_LOG_I("PauseAllRedirectors called");
    std::unique_lock<std::mutex> lock(mutex_);
    if (redirectors_.empty()) {
        NETMGR_EXT_LOG_I("No redirectors to pause");
        return TRAFFICFILTER_OK;
    }

    for (const auto& [redirectorId, redirector] : redirectors_) {
        if (redirector == nullptr) {
            continue;
        }
        if (redirector->IsPaused()) {
            NETMGR_EXT_LOG_I("Redirector %{public}s already paused, skip", redirectorId.c_str());
            continue;
        }
        if (!redirector->HasRules()) {
            continue;
        }

        std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            redirector->GetCallingUid(), redirector->GetGroupId());

        auto usedHookPoints = redirector->GetUsedHookPoints();
        RemoveJumpRulesForChain(chainName, usedHookPoints);

        SetTproxyPauseMarkerIoOut(lock, redirector, chainName, true);
        redirector->SetPaused(true);
    }

    NETMGR_EXT_LOG_I("Paused all redirectors");
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::ResumeAllRedirectors()
{
    NETMGR_EXT_LOG_I("ResumeAllRedirectors called");
    std::unique_lock<std::mutex> lock(mutex_);
    return ResumeAllRedirectorsLocked(lock);
}

/* 收集需要重排全局跳转规则的 hookPoint（有规则且未暂停的 redirector） */
std::set<TrafficFilterHookPoint> NetTrafficFilterRedirectManager::CollectHookPointsToReorder()
{
    std::set<TrafficFilterHookPoint> hookPointsToReorder;
    for (const auto& [redirectorId, redirector] : redirectors_) {
        if (redirector == nullptr) {
            continue;
        }
        if (redirector->HasRules() && !redirector->IsPaused()) {
            auto usedHookPoints = redirector->GetUsedHookPoints();
            hookPointsToReorder.insert(usedHookPoints.begin(), usedHookPoints.end());
        }
    }
    return hookPointsToReorder;
}

/* 双栈重排全局跳转规则（v4/v6 独立执行，失败返回 -1） */
int32_t NetTrafficFilterRedirectManager::UpdateGlobalJumpRulesBothFamilies(TrafficFilterHookPoint hookPoint)
{
    int32_t retV4 = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V4);
    if (retV4 != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to update IPv4 jump rules for hook point %{public}d",
            static_cast<int32_t>(hookPoint));
        return -1;
    }
    int32_t retV6 = UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V6);
    if (retV6 != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("Failed to update IPv6 jump rules for hook point %{public}d",
            static_cast<int32_t>(hookPoint));
        return -1;
    }
    return TRAFFICFILTER_OK;
}

/* 调用约定：调用方持 manager.mutex_ 并传入该 unique_lock；UDP 恢复标记 I/O
 * 在本函数内解锁执行（udp.md §7.6），完成后重新加锁 */
int32_t NetTrafficFilterRedirectManager::ResumeAllRedirectorsLocked(std::unique_lock<std::mutex>& lock)
{
    if (redirectors_.empty()) {
        NETMGR_EXT_LOG_I("No redirectors to resume");
        return TRAFFICFILTER_OK;
    }

    for (const auto& [redirectorId, redirector] : redirectors_) {
        if (redirector == nullptr) {
            continue;
        }
        if (!redirector->IsPaused()) {
            NETMGR_EXT_LOG_I("Redirector %{public}s not paused, skip resuming", redirectorId.c_str());
            continue;
        }

        std::string chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
            redirector->GetCallingUid(), redirector->GetGroupId());
        SetTproxyPauseMarkerIoOut(lock, redirector, chainName, false);
        redirector->SetPaused(false);
    }

    std::set<TrafficFilterHookPoint> hookPointsToReorder = CollectHookPointsToReorder();
    for (auto hookPoint : hookPointsToReorder) {
        if (UpdateGlobalJumpRulesBothFamilies(hookPoint) != TRAFFICFILTER_OK) {
            return -1;
        }
    }

    NETMGR_EXT_LOG_I("Resumed all redirectors");
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::ResumeRedirectorStateByBundleName(const std::string& bundleName)
{
    NETMGR_EXT_LOG_I("ResumeRedirectorStateByBundleName called: bundleName=%{public}s", bundleName.c_str());
    std::lock_guard<std::mutex> lock(mutex_);

    auto mapIt = bundleNameToRedirectorsMap_.find(bundleName);
    if (mapIt == bundleNameToRedirectorsMap_.end()) {
        NETMGR_EXT_LOG_I("No redirectors found for bundleName: %{public}s", bundleName.c_str());
        return TRAFFICFILTER_OK;
    }

    for (const auto& redirectorId : mapIt->second) {
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end()) {
            continue;
        }
        auto& redirector = it->second;
        if (redirector == nullptr) {
            continue;
        }
        if (!redirector->IsPaused()) {
            NETMGR_EXT_LOG_I("Redirector %{public}s not paused, skip resuming", redirectorId.c_str());
            continue;
        }
        redirector->SetPaused(false);
    }
    NETMGR_EXT_LOG_I("Resumed redirector state for bundleName: %{public}s", bundleName.c_str());
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::RebuildRedirectorRulesByBundleName(const std::string& bundleName)
{
    NETMGR_EXT_LOG_I("RebuildRedirectorRulesByBundleName called: bundleName=%{public}s", bundleName.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    std::set<TrafficFilterHookPoint> hookPointsToReorder;
    auto mapIt = bundleNameToRedirectorsMap_.find(bundleName);
    if (mapIt == bundleNameToRedirectorsMap_.end()) {
        NETMGR_EXT_LOG_I("No redirectors found for bundleName: %{public}s", bundleName.c_str());
    } else {
        for (const auto& redirectorId : mapIt->second) {
            auto it = redirectors_.find(redirectorId);
            if (it == redirectors_.end()) {
                continue;
            }
            auto redirector = it->second;
            if (redirector == nullptr) {
                continue;
            }
            if (!redirector->HasRules() || redirector->IsPaused()) {
                continue;
            }
            auto usedHookPoints = redirector->GetUsedHookPoints();
            for (auto hookPoint : usedHookPoints) {
                hookPointsToReorder.insert(hookPoint);
            }
        }
    }
    for (auto hookPoint : hookPointsToReorder) {
        if (UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V4) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to update IPv4 jump rules for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
            return -1;
        }
        if (UpdateGlobalJumpRules(hookPoint, TrafficFilterIPFamily::IP_FAMILY_V6) != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to update IPv6 jump rules for hook point %{public}d",
                static_cast<int32_t>(hookPoint));
            return -1;
        }
    }
    NETMGR_EXT_LOG_I("Rebuilt redirector rules for bundleName: %{public}s", bundleName.c_str());
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::ResumeRedirectorsByBundleName(const std::string& bundleName)
{
    int32_t ret = ResumeRedirectorStateByBundleName(bundleName);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }
    return RebuildRedirectorRulesByBundleName(bundleName);
}

std::string NetTrafficFilterRedirectManager::GenerateRedirectorId()
{
    uint32_t id = redirectorIdCounter_++;
    if (redirectorIdCounter_ == 0) {
        redirectorIdCounter_ = REDIRECTOR_ID_START;
    }
    return "redir_" + std::to_string(id);
}

bool NetTrafficFilterRedirectManager::ValidateRedirectRuleFields(
    const TrafficFilterRedirectRule& rule)
{
    if (rule.priority_ < NETTRAFFICFILTER_MIN_PRIORITY ||
        rule.priority_ > NETTRAFFICFILTER_MAX_PRIORITY) {
        return false;
    }
    if (rule.protocol_ == NETTRAFFICFILTER_PROTO_UDP) {
        if (!ValidateUdpRuleConstraints(rule)) {
            return false;
        }
    } else if (rule.protocol_ != NETTRAFFICFILTER_PROTO_TCP) {
        return false;
    }
    if (rule.hookPoint_ != static_cast<int32_t>(TrafficFilterHookPoint::HOOK_PREROUTING) &&
        rule.hookPoint_ != static_cast<int32_t>(TrafficFilterHookPoint::HOOK_OUTPUT)) {
        return false;
    }
    if (!ValidateIPMatchType(rule.srcIp_.type_)) {
        return false;
    }
    if (!ValidateIPMatchType(rule.dstIp_.type_)) {
        return false;
    }
    if (!ValidatePortMatchType(rule.srcPort_.type_)) {
        return false;
    }
    if (!ValidatePortMatchType(rule.dstPort_.type_)) {
        return false;
    }
    return true;
}

void NetTrafficFilterRedirectManager::HandleTrafficFilterObserverRegistration(
    const std::string& bundleName, int32_t uid, int32_t pid)
{
    if (bundleName.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(observerMutex_);
    if (uidToObserverMap_.find(uid) != uidToObserverMap_.end()) {
        NETMGR_EXT_LOG_I("Observer for uid=%{public}d already exists, skip registration", uid);
        return;
    }
    std::vector<std::string> list = {bundleName, bundleName + ":trafficfilter"};
    sptr<TrafficFilterHapObserver> observer =
        new TrafficFilterHapObserver(*this, bundleName, uid);
    int32_t ret = Singleton<AppExecFwk::AppMgrClient>::GetInstance()
        .RegisterApplicationStateObserver(observer, list);
    if (ret != ERR_OK) {
        NETMGR_EXT_LOG_I("RegisterApplicationStateObserver failed uid %{public}d", uid);
        return;
    }
    uidToObserverMap_[uid] = observer;
    NETMGR_EXT_LOG_I("TrafficFilter observer registered: bundleName=%{public}s, uid=%{public}d, pid=%{public}d",
        bundleName.c_str(), uid, pid);
}

void NetTrafficFilterRedirectManager::UnregisterTrafficFilterObserver(
    int32_t uid, const sptr<TrafficFilterHapObserver>& observer)
{
    sptr<TrafficFilterHapObserver> observerToUnregister = nullptr;
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        auto it = uidToObserverMap_.find(uid);
        if (it == uidToObserverMap_.end()) {
            return;
        }
        /* observer == nullptr matches any registered observer, used when the caller only knows the uid */
        if (observer == nullptr || it->second.GetRefPtr() == observer) {
            observerToUnregister = it->second;
            uidToObserverMap_.erase(it);
        }
    }
    if (observerToUnregister == nullptr) {
        return;
    }
    /* do the binder ipc outside observerMutex_ so it does not block other observer operations;
     * unregister the copied instance, never re-look up by uid, a new observer may have been
     * registered for the same uid after the map entry was erased */
    Singleton<AppExecFwk::AppMgrClient>::GetInstance().UnregisterApplicationStateObserver(observerToUnregister);
    NETMGR_EXT_LOG_I("TrafficFilter observer unregistered: uid=%{public}d", uid);
}

int32_t NetTrafficFilterRedirectManager::CleanupRedirectorsByUid(int32_t uid, int32_t pid)
{
    NETMGR_EXT_LOG_I("CleanupRedirectorsByUid: uid=%{public}d, pid=%{public}d", uid, pid);
    std::vector<std::string> toRemove;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [redirectorId, redirector] : redirectors_) {
            if (redirector == nullptr) {
                continue;
            }
            if (redirector->GetCallingUid() == uid &&
                (pid == 0 || redirector->GetCallingPid() == pid)) {
                toRemove.push_back(redirectorId);
            }
        }
    }
    for (const auto& redirectorId : toRemove) {
        NETMGR_EXT_LOG_I("Cleaning up orphaned redirector: %{public}s", redirectorId.c_str());
        int32_t ret = DestroyRedirectorInternal(redirectorId, false);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to cleanup redirector %{public}s, ret=%{public}d",
                redirectorId.c_str(), ret);
        }
    }
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::CleanupRedirectorsByBundleName(
    const std::string& bundleName, int32_t uid, int32_t pid)
{
    NETMGR_EXT_LOG_I("CleanupRedirectorsByBundleName: bundleName=%{public}s, uid=%{public}d, pid=%{public}d",
        bundleName.c_str(), uid, pid);
    std::vector<std::string> toRemove;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = bundleNameToRedirectorsMap_.find(bundleName);
        if (it == bundleNameToRedirectorsMap_.end()) {
            NETMGR_EXT_LOG_I("No redirectors found for bundleName=%{public}s", bundleName.c_str());
            return TRAFFICFILTER_OK;
        }
        for (const auto& redirectorId : it->second) {
            auto redirectorIt = redirectors_.find(redirectorId);
            if (redirectorIt == redirectors_.end()) {
                continue;
            }
            if (redirectorIt->second == nullptr) {
                continue;
            }
            if (redirectorIt->second->GetCallingUid() != uid) {
                continue;
            }
            if (pid != 0 && redirectorIt->second->GetCallingPid() != pid) {
                continue;
            }
            toRemove.push_back(redirectorId);
        }
    }
    for (const auto& redirectorId : toRemove) {
        NETMGR_EXT_LOG_I("Cleaning up orphaned redirector by bundle: %{public}s", redirectorId.c_str());
        int32_t ret = DestroyRedirectorInternal(redirectorId, false);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("Failed to cleanup redirector %{public}s, ret=%{public}d",
                redirectorId.c_str(), ret);
        }
    }
    return TRAFFICFILTER_OK;
}
void NetTrafficFilterRedirectManager::TrafficFilterHapObserver::OnProcessDied(
    const AppExecFwk::ProcessData& processData)
{
    NETMGR_EXT_LOG_I("TrafficFilter OnProcessDied: died uid=%{public}d, died pid=%{public}d, observed uid=%{public}d",
        processData.uid, processData.pid, uid_);

    if (processData.uid != uid_) {
        NETMGR_EXT_LOG_I("OnProcessDied: uid mismatch, ignore");
        return;
    }

    redirectManager_.CleanupRedirectorsByBundleName(bundleName_, processData.uid, processData.pid);
    redirectManager_.UnregisterTrafficFilterObserver(processData.uid, this);
}

int32_t NetTrafficFilterRedirectManager::GlobalEnableTrafficFilter()
{
    NETMGR_EXT_LOG_I("GlobalEnableTrafficFilter called");
    bool expected = false;
    if (!isGloballyEnabled_.compare_exchange_strong(expected, true)) {
        NETMGR_EXT_LOG_I("Global traffic filter already enabled");
        return TRAFFICFILTER_OK;
    }
    /* ResumeAllRedirectorsLocked 契约为调用方持锁（函数内解锁做 UDP 恢复 I/O） */
    std::unique_lock<std::mutex> lock(mutex_);
    int32_t ret = ResumeAllRedirectorsLocked(lock);
    if (ret != TRAFFICFILTER_OK) {
        isGloballyEnabled_.store(false);
        NETMGR_EXT_LOG_E("GlobalEnableTrafficFilter failed to resume redirectors, ret: %{public}d", ret);
        return ret;
    }
    NETMGR_EXT_LOG_I("Global traffic filter enabled successfully");
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::GlobalDisableTrafficFilter()
{
    NETMGR_EXT_LOG_I("GlobalDisableTrafficFilter called");
    bool expected = true;
    if (!isGloballyEnabled_.compare_exchange_strong(expected, false)) {
        NETMGR_EXT_LOG_I("Global traffic filter already disabled");
        return TRAFFICFILTER_OK;
    }
    int32_t ret = PauseAllRedirectors();
    if (ret != TRAFFICFILTER_OK) {
        isGloballyEnabled_.store(true);
        NETMGR_EXT_LOG_E("GlobalDisableTrafficFilter failed to pause redirectors, ret: %{public}d", ret);
        return ret;
    }
    NETMGR_EXT_LOG_I("Global traffic filter disabled successfully");
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::GetTrafficFilterGlobalStatus(bool& isEnabled)
{
    NETMGR_EXT_LOG_I("GetTrafficFilterGlobalStatus called");
    isEnabled = isGloballyEnabled_.load();
    NETMGR_EXT_LOG_I("GetTrafficFilterGlobalStatus result: %{public}d", isEnabled);
    return TRAFFICFILTER_OK;
}

int32_t NetTrafficFilterRedirectManager::QueryProcess(const std::string& srcIp, uint16_t srcPort,
    const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid)
{
    NetPortStatesInfo netPortStatesInfo;
    int32_t ret = NetsysController::GetInstance().GetSystemNetPortStates(netPortStatesInfo);
    if (ret != 0) {
        NETMGR_EXT_LOG_E("QueryProcess: GetSystemNetPortStates failed, ret=%{public}d", ret);
        return ret;
    }
    if (protocol == NETTRAFFICFILTER_PROTO_TCP) {
        for (const auto& tcpInfo : netPortStatesInfo.tcpNetPortStatesInfo_) {
            if (MatchTcpConnection(tcpInfo, srcIp, srcPort, dstIp, dstPort)) {
                uid = tcpInfo.tcpUid_;
                pid = tcpInfo.tcpPid_;
                NETMGR_EXT_LOG_I("QueryProcess found TCP connection: uid=%{public}u, pid=%{public}u", uid, pid);
                return TRAFFICFILTER_OK;
            }
        }
    } else if (protocol == NETTRAFFICFILTER_PROTO_UDP) {
        for (const auto& udpInfo : netPortStatesInfo.udpNetPortStatesInfo_) {
            if (MatchUdpConnection(udpInfo, srcIp, srcPort, dstIp, dstPort)) {
                uid = udpInfo.udpUid_;
                pid = udpInfo.udpPid_;
                NETMGR_EXT_LOG_I("QueryProcess found UDP connection: uid=%{public}u, pid=%{public}u", uid, pid);
                return TRAFFICFILTER_OK;
            }
        }
    }
    NETMGR_EXT_LOG_E("QueryProcess: no matching process found");
    return TRAFFICFILTER_ERROR_NOT_FOUND;
}

bool NetTrafficFilterRedirectManager::MatchTcpConnection(const TcpNetPortStatesInfo& tcpInfo,
    const std::string& srcIp, uint16_t srcPort, const std::string& dstIp, uint16_t dstPort)
{
    bool localMatch =
        (tcpInfo.tcpLocalIp_ == dstIp &&
            (dstPort == 0 || tcpInfo.tcpLocalPort_ == dstPort)) ||
        (tcpInfo.tcpLocalIp_ == srcIp &&
            (srcPort == 0 || tcpInfo.tcpLocalPort_ == srcPort));
    bool remoteMatch =
        (tcpInfo.tcpRemoteIp_ == srcIp &&
            (srcPort == 0 || tcpInfo.tcpRemotePort_ == srcPort)) ||
        (tcpInfo.tcpRemoteIp_ == dstIp &&
            (dstPort == 0 || tcpInfo.tcpRemotePort_ == dstPort));
    return localMatch && remoteMatch;
}

bool NetTrafficFilterRedirectManager::MatchUdpConnection(const UdpNetPortStatesInfo& udpInfo,
    const std::string& srcIp, uint16_t srcPort, const std::string& dstIp, uint16_t dstPort)
{
    bool srcMatch = udpInfo.udpLocalIp_ == srcIp &&
        (srcPort == 0 || udpInfo.udpLocalPort_ == srcPort);

    bool dstMatch = udpInfo.udpLocalIp_ == dstIp &&
        (dstPort == 0 || udpInfo.udpLocalPort_ == dstPort);
    return srcMatch || dstMatch;
}
namespace {
constexpr uint32_t IP_RULE_PRIORITY = 200;   // 远早于 main 表 32766
constexpr int32_t  IP_CMD_LEN_MAX = 256;
constexpr size_t   IP_RULE_OP_LEN = sizeof(" rule add ") - 1;  // " rule add " / " rule del "
constexpr size_t   IPTABLES_OP_LEN = sizeof(" -A ") - 1;       // " -A " / " -I " / " -N "
constexpr uint32_t TPROXY_MARK_MASK = 0x1FE00000;  // bit21-28，避开 netId 低16位
/* 端口被抢占时换号重试上限：可接受偶发冲突，但不能无限循环 */
constexpr int32_t  PORT_BIND_RETRY_MAX = 8;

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
        if (snprintf_s(buf, sizeof(buf), sizeof(buf) - 1, "%s route flush table %u",
            cmd.find("ip -6 ") == 0 ? "ip -6" : "ip", tableId) < 0) {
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
constexpr const char *PAUSE_MARKER = "NETFIREWALL_PAUSE_MARKER";

/* UDP 双链暂停/恢复：_PRE/_OUT 链头各插/删一条 -j RETURN 标记。
 * 插入用 -I（位置 1），删除不能带位置；规则本身保留在 RETURN 之后。 */
void BuildTproxyPauseReturnCommands(const std::string &chainBase, bool insert,
    std::vector<std::string> &outCmds)
{
    for (const char *suffix : {"_PRE", "_OUT"}) {
        std::string chain = chainBase + suffix;
        if (insert) {
            outCmds.push_back("-t mangle -I " + chain + " 1 -j RETURN -m comment --comment " +
                std::string(PAUSE_MARKER));
        } else {
            outCmds.push_back("-t mangle -D " + chain + " -j RETURN -m comment --comment " +
                std::string(PAUSE_MARKER));
        }
    }
}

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
        return OH_TRAFFICFILTER_ERROR_MARK_ALLOC_FAIL;
    }
    return TRAFFICFILTER_OK;
}

/* EnsureTproxyResource 3.2：base 严格 bind 试探端口建透明 socket（udp.md §10.4）。
 * 端口被抢（EADDRINUSE）且应用未显式指定端口时重新探测换号重试；
 * 失败时统一埋点并回收已分配资源，调用方仅需透传返回码。 */
int32_t OpenTproxySocketWithRetry(const std::string &redirectorId, int32_t ownerUid,
    TproxyResourceRes &allocated, uint8_t resourceFamily, uint16_t preferredPort,
    int32_t &tproxyId, int32_t &tproxyFd)
{
    int32_t ret = NETMANAGER_ERR_TPROXY_PORT_BIND;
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
        return OH_TRAFFICFILTER_ERROR_TPROXY_SOCKET_FAIL;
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
 * cleanupPolicy 仅在策略路由已成功下发后的失败路径置 true。 */
void NetTrafficFilterRedirectManager::RollbackTproxyAllocation(const TproxyResourceRes& allocated,
    uint8_t resourceFamily, int32_t tproxyId, int32_t tproxyFd, bool cleanupPolicy)
{
    if (tproxyFd >= 0) {
        close(tproxyFd);
    }
    if (tproxyId >= 0) {
        (void)NetsysController::GetInstance().TproxySocketClose(tproxyId);
    }
    if (cleanupPolicy) {
        (void)CleanupPolicyRouting(allocated.mark, allocated.tableId, resourceFamily);
    }
    TproxyResourceAllocator::GetInstance().Release(allocated);
}

/* EnsureTproxyResource 阶段四+五：写回前二次确认 redirector 仍在表中（防
 * Destroy 在 IPC 窗口内将其从 redirectors_ 删除，导致资源孤儿泄漏），
 * 确认后写回资源并埋点。阶段四为 ruleMutex_ 外层嵌套 manager.mutex_ 的
 * 短临界区；全局无「持 manager.mutex_ 再取 ruleMutex_」路径，无 ABBA 死锁。 */
int32_t NetTrafficFilterRedirectManager::CommitTproxyResource(const std::string& redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const TproxyResourceRes& allocated, uint8_t resourceFamily,
    int32_t tproxyId, int32_t tproxyFd)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = redirectors_.find(redirectorId);
        if (it == redirectors_.end() || it->second != redirector) {
            RollbackTproxyAllocation(allocated, resourceFamily, tproxyId, tproxyFd, true);
            return TRAFFICFILTER_ERROR_NOT_FOUND;
        }
    }

    // 阶段五：写回资源（持 ruleMutex_，只改内存结构）
    auto &res = const_cast<TproxyResource &>(redirector->GetTproxyResource());
    res.tproxyId = tproxyId;
    res.tproxyFd = tproxyFd;
    res.proxyPort = allocated.localPort;
    res.family = resourceFamily;
    res.tproxyMark = allocated.mark;
    res.tableId = allocated.tableId;
    res.valid = true;
    NetFirewallHisysEvent::SendTproxySocketOpenReport(redirectorId, redirector->GetCallingUid(),
        allocated.mark, allocated.localPort, resourceFamily, TRAFFICFILTER_OK);
    NETMGR_EXT_LOG_I("EnsureTproxyResource ok: redirector=%{public}s port=%{public}u "
                     "mark=0x%{public}x table=%{public}u family=%{public}u",
                     redirectorId.c_str(), allocated.localPort, allocated.mark,
                     allocated.tableId, resourceFamily);
    return TRAFFICFILTER_OK;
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
    //         防止同一 redirector 并发建两个 socket（TOCTOU 泄漏）。
    //         不持 manager.mutex_，其他 redirector 的 Add/GetTproxyFd 不受阻。
    std::lock_guard<std::mutex> ruleLock(redirector->GetRuleMutex());

    // 二次检查 valid（可能在取 ruleMutex_ 前另一 Ensure 已建好）
    const auto &resCheck = redirector->GetTproxyResource();
    if (resCheck.valid) {
        if (resCheck.family != resourceFamily) {
            NETMGR_EXT_LOG_E("EnsureTproxyResource: family mismatch "
                             "(resource=%{public}u rule=%{public}u), "
                             "create another redirector for the other family",
                             resCheck.family, resourceFamily);
            return TRAFFICFILTER_ERROR_INVALID_PARAM;
        }
        // 应用显式指定的值须与已分配资源一致（资源随首条 UDP 规则定型）
        if ((rule.tproxyMark_ != 0 && rule.tproxyMark_ != resCheck.tproxyMark) ||
            (rule.tproxyTableId_ != 0 && rule.tproxyTableId_ != resCheck.tableId) ||
            (rule.tproxyLocalPort_ != 0 && rule.tproxyLocalPort_ != resCheck.proxyPort)) {
            NETMGR_EXT_LOG_E("EnsureTproxyResource: specified mark/tableId/port mismatch "
                             "with allocated resource, create another redirector");
            return TRAFFICFILTER_ERROR_INVALID_PARAM;
        }
        return TRAFFICFILTER_OK;  // 幂等：资源已就绪
    }

    // 阶段三：IPC（不持 manager.mutex_，符合 §7.6）
    // 3.1 三项资源统一分配（udp.md §4.3 / :417 / :659）：
    //     mark/tableId 位图分配，localPort 按 "SA 侧 bind 试探探测可用端口"，
    //     任一失败整体回滚，不留半套分配。
    //     应用可在规则扩展段显式指定三项（udp.md §5.2：0=自动分配），
    //     非 0 值受段范围与位图占用校验，冲突即拒绝。
    TproxyResourceRes allocated{};
    int32_t ret = AcquireTproxyResources(rule, resourceFamily, allocated);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }

    // 3.2 base 严格 bind 试探得到的端口（建透明 socket）。
    //     探针 close 与 base bind 之间存在窗口，端口可能被抢（EADDRINUSE）；
    //     此时重新 bind 试探换号重试，重试用尽仍失败则拒绝（udp.md §10.4）。
    //     应用显式指定的端口不换号（udp.md §5.2：指定即固定），冲突直接失败。
    int32_t tproxyId = -1;
    int32_t tproxyFd = -1;
    ret = OpenTproxySocketWithRetry(redirectorId, redirector->GetCallingUid(),
        allocated, resourceFamily, rule.tproxyLocalPort_, tproxyId, tproxyFd);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }

    // 3.3 策略路由按已分配的 mark/tableId 下发
    ret = SetPolicyRouting(allocated.mark, allocated.tableId, resourceFamily);
    if (ret != TRAFFICFILTER_OK) {
        RollbackTproxyAllocation(allocated, resourceFamily, tproxyId, tproxyFd, false);
        return OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }

    // 阶段四+五：写回前二次确认仍在表中，写回资源并埋点
    return CommitTproxyResource(redirectorId, redirector, allocated, resourceFamily,
        tproxyId, tproxyFd);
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
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = redirectors_.find(redirectorId);
    if (it == redirectors_.end()) {
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    if (it->second->GetCallingUid() != callingUid) {
        NETMGR_EXT_LOG_E("GetTproxyFd: uid %{public}d not owner", callingUid);
        return TRAFFICFILTER_ERROR_PERMISSION_DENIED;
    }
    const auto &res = it->second->GetTproxyResource();
    if (!res.valid || res.tproxyFd < 0) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_NOT_READY;  // 无 UDP 规则，socket 未建
    }
    outFd = ::dup(res.tproxyFd);  // SA 持原件，dup 副本给调用方
    if (outFd < 0) {
        return OH_TRAFFICFILTER_ERROR_TPROXY_SOCKET_FAIL;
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
    const char *ipCmd = isV6 ? "ip -6" : "ip";
    const char *routePrefix = isV6 ? "::/0" : "0.0.0.0/0";
    std::vector<std::string> applied;

    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1,
        "%s rule add fwmark 0x%x/0x%x lookup %u priority %u",
        ipCmd, mark, TPROXY_MARK_MASK, tableId, IP_RULE_PRIORITY) < 0) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: rule cmd failed, family=%{public}u", family);
        return OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }
    if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: rule add failed, family=%{public}u", family);
        return OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }
    applied.emplace_back(cmd);

    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s route add local %s dev lo table %u",
        ipCmd, routePrefix, tableId) < 0) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: route cmd failed, family=%{public}u", family);
        RollbackIpCommands(applied, tableId);
        return OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }
    if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SetPolicyRouting: route add failed, family=%{public}u", family);
        RollbackIpCommands(applied, tableId);
        return OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }
    return TRAFFICFILTER_OK;
}

/** 清理策略路由（与 SetPolicyRouting 逆序对称，只清该 socket 承载的族） */
int32_t NetTrafficFilterRedirectManager::CleanupPolicyRouting(uint32_t mark, uint32_t tableId,
                                                              uint8_t family)
{
    std::string respond;
    char cmd[IP_CMD_LEN_MAX];
    const char *ipCmd = (family == AF_INET6) ? "ip -6" : "ip";
    int32_t result = TRAFFICFILTER_OK;

    // 逆序：先清路由表，再删 rule
    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s route flush table %u",
        ipCmd, tableId) < 0) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: route flush cmd failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    } else if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: route flush failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    }
    if (snprintf_s(cmd, sizeof(cmd), sizeof(cmd) - 1, "%s rule del fwmark 0x%x/0x%x lookup %u",
        ipCmd, mark, TPROXY_MARK_MASK, tableId) < 0) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: rule del cmd failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
    } else if (NetsysController::GetInstance().SetIpCommandForRes(cmd, respond) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("CleanupPolicyRouting: rule del failed, table=%{public}u", tableId);
        result = OH_TRAFFICFILTER_ERROR_IP_COMMAND_FAIL;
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
/* ReleaseTproxyResource 阶段四：持 redirector->ruleMutex_ 的清理执行段
 * （调用方已锁 ruleMutex_，本函数不再取锁）。顺序纪律：先摘链清链（停流量
 * 入口，否则残留 TPROXY 规则指向已关 socket → NF_DROP 流量黑洞）→
 * 再清策略路由 → 再关 socket → 回收资源。 */
void NetTrafficFilterRedirectManager::ReleaseTproxyResourceIo(
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& redirectorId, const TproxyResource& res, const std::string& chainBase)
{
    // 1. 摘链清链（停流量入口；按该 socket 承载的族下发）
    std::vector<std::string> delCmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainDeleteCommands(chainBase, delCmds);
    const auto cmdFamily = ToInternalFamily(res.family);
    for (const auto &cmd : delCmds) {
        int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            cmd, cmdFamily);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_W("ReleaseTproxyResource: delete cmd failed, ret=%{public}d", ret);
        }
    }
    // 2. 清策略路由
    (void)CleanupPolicyRouting(res.tproxyMark, res.tableId, res.family);
    // 3. 关 base 原件
    (void)NetsysController::GetInstance().TproxySocketClose(res.tproxyId);
    if (res.tproxyFd >= 0) {
        close(res.tproxyFd);
    }
    // 4. 回收 mark/tableId（localPort 由 bind 试探得来、无位图记录，随 socket 关闭自然释放）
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
    std::lock_guard<std::mutex> ruleLock(redirector->GetRuleMutex());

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
        ctxRes.tproxyFd = -1;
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

/**
 * 生成一条 iptables 命令的逆操作（回滚用）：
 *   -A 链 ...        → -D 链 ...      （删除已追加的规则）
 *   -I 链 pos -j 子链 → -D 链 -j 子链 （删除已插入的挂链，pos 不参与匹配）
 *   -N 链            → -X 链          （删除已创建的空链）
 * 其他形态返回空串（不参与回滚）。
 */
static std::string MakeRollbackCommand(const std::string &cmd)
{
    size_t pos = cmd.find(" -A ");
    if (pos != std::string::npos) {
        std::string del = cmd;
        del.replace(pos, IPTABLES_OP_LEN, " -D ");
        return del;
    }
    pos = cmd.find(" -I ");
    if (pos != std::string::npos) {
        // "-t mangle -I PREROUTING 3 -j X_PRE" → "-t mangle -D PREROUTING -j X_PRE"
        std::string del = cmd;
        size_t jpos = del.find(" -j ", pos);
        if (jpos == std::string::npos) {
            return "";
        }
        std::string head = del.substr(0, pos);
        std::string jump = del.substr(jpos);
        return head + " -D " + del.substr(pos + IPTABLES_OP_LEN, jpos - pos - IPTABLES_OP_LEN) + jump;
    }
    pos = cmd.find(" -N ");
    if (pos != std::string::npos) {
        std::string del = cmd;
        del.replace(pos, IPTABLES_OP_LEN, " -X ");
        return del;
    }
    return "";
}

/** 回滚已成功执行的命令（逆序；单条回滚失败不阻断后续，尽力恢复） */
static void RollbackAppliedCommands(const std::vector<std::string> &applied,
                                    TrafficFilterIPFamily family)
{
    for (auto rit = applied.rbegin(); rit != applied.rend(); ++rit) {
        std::string delCmd = MakeRollbackCommand(*rit);
        if (delCmd.empty()) {
            continue;
        }
        (void)NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(delCmd, family);
    }
}

/**
 * 规则入链（原子化改造后的实现，替换存量 AppendRedirectRulesToChain :831）。
 *
 * 原实现"失败 continue 继续下一条"会留半套规则（PRE 加了 OUT 没加 →
 * 收发不对称；owner 排除没加成 → SA 自拦死循环）。
 * 改造：全有或全无——任一命令失败，按回滚栈逆序撤销，整体失败。
 *
 * 锁纪律（udp.md §7.6）：本函数执行 iptables（I/O），调用方必须在
 *   redirector->ruleMutex_ 内调用，且不得持 manager.mutex_。
 *   原 "Locked" 后缀指 manager.mutex_，已移除；现由 ruleMutex_ 保护。
 *
 * @param cmds   由 builder 一次生成的完整命令组（UDP 一条规则可能对应多条：
 *               _OUT 打标；或 _PRE 外部规则）
 * @param family 内部枚举域（TrafficFilterIPFamily，类型化传参，
 *               禁止裸 uint8_t 跨域透传）
 */
int32_t NetTrafficFilterRedirectManager::AppendRulesAtomic(
    const std::vector<std::string> &cmds, TrafficFilterIPFamily family)
{
    std::vector<std::string> rollbackStack;
    for (const auto &cmd : cmds) {
        int32_t ret = NetTrafficFilterIptablesCommandBuilder::ExecuteIptablesCommand(
            cmd, family);
        if (ret != TRAFFICFILTER_OK) {
            NETMGR_EXT_LOG_E("append failed, rollback %{public}zu cmds, ret=%{public}d",
                             rollbackStack.size(), ret);
            RollbackAppliedCommands(rollbackStack, family);
            return OH_TRAFFICFILTER_ERROR_CHAIN_ATOMIC_FAIL;
        }
        rollbackStack.push_back(cmd);
    }
    return TRAFFICFILTER_OK;
}

} // namespace NetManagerStandard
} // namespace OHOS
