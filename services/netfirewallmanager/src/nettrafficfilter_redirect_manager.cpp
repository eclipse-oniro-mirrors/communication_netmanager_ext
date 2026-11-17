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
#include <cstring>
#include <securec.h>
#include <sstream>
#include <iomanip>
#include "netmanager_base_common_utils.h"
#include "net_trafficfilter_type.h"
#include "nettrafficfilter_tproxy_resource_allocator.h"
#include "nettrafficfilter_redirect_manager_tproxy.h"
#include "netfirewall_hisysevent.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr int32_t IPV6_PREFIX_MAX = 128;
constexpr int32_t IPV4_PREFIX_MAX = 32;
constexpr int32_t BUNDLE_LEN_MAX = 255;
constexpr int32_t REDIRECTOR_ID_START = 1000;
constexpr size_t IPTABLES_OP_LEN = sizeof(" -A ") - 1;  // " -A " / " -I " / " -N "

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
    static std::shared_ptr<NetTrafficFilterRedirectManager> instance(
        new NetTrafficFilterRedirectManager());
    return *instance;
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
    int32_t recoveryRet = EnsureSa8300TproxyRecovery();
    if (recoveryRet != TRAFFICFILTER_OK) {
        return recoveryRet;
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
 * （redirectors_ 检查须持 mutex_，appmgr IPC 在 mutex_/observerMutex_ 外执行） */
void NetTrafficFilterRedirectManager::CleanupObserverAfterDestroy(int32_t callingUid)
{
    if (callingUid == -1) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (HasOtherRedirectorsForUid(callingUid)) {
            return;
        }
    }
    UnregisterTrafficFilterObserver(callingUid, nullptr);
    NETMGR_EXT_LOG_I("Cleaned up observer for uid=%{public}d (last redirector destroyed)", callingUid);
}

int32_t NetTrafficFilterRedirectManager::DestroyRedirectorInternal(const std::string& redirectorId, bool checkCaller)
{
    NETMGR_EXT_LOG_I(
        "DestroyRedirectorInternal called: redirectorId=%{public}s, checkCaller=%{public}d",
        redirectorId.c_str(),
        static_cast<int32_t>(checkCaller));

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
    // 批量清理保持 best-effort 返回约定：单项失败已记录日志，不新增部分失败返回码。
    return TRAFFICFILTER_OK;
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
    if (udpFamily == TrafficFilterIPFamily::IP_FAMILY_UNSPEC) {
        // src/dst 均为 ANY 且未声明 proxy 族时无法确定拦截面：显式拒绝，
        // 避免静默折叠为 IPv4 只拦一半（与 base TproxySocketOpen 拒绝非法族口径一致）。
        NETMGR_EXT_LOG_E("EnsureUdpTproxyBeforeAdd: udp rule family unspecified, redirector=%{public}s",
            redirectorId.c_str());
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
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
    std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());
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

/* 计算 UDP 主链跳转位置：统计优先级更小且含 UDP 规则的 redirector 个数 + 1。
 * 不能直接用业务 priority 当 -I 位置：主链现有规则数可能远小于 priority。 */
uint32_t NetTrafficFilterRedirectManager::CalcUdpJumpPosition(
    const std::string &redirectorId, uint32_t priority) const
{
    uint32_t jumpPosition = 1;
    for (const auto &otherId : redirectorIdList_) {
        if (otherId == redirectorId) {
            continue;
        }
        auto otherIt = redirectors_.find(otherId);
        if (otherIt == redirectors_.end() || otherIt->second == nullptr) {
            continue;
        }
        const auto &other = otherIt->second;
        if (!other->HasRules() || other->GetPriority() >= priority) {
            continue;
        }
        if (HasUdpRuleInRules(other->GetRules())) {
            ++jumpPosition;
        }
    }
    return jumpPosition;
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
        /* 挂链位置见 CalcUdpJumpPosition：按「已有 UDP 规则链中优先级更小的
         * 个数 + 1」计算紧凑位置，与 TCP 全局跳转的优先级排序语义保持一致。 */
        NetTrafficFilterIptablesCommandBuilder::BuildTproxyJumpCommands(
            chainName, CalcUdpJumpPosition(redirectorId, redirector->GetPriority()), chainCmds);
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
        {
            std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());
            redirector->RestoreRules(oldRules);
        }
        if (!hasUdpRule) {
            /* ReleaseTproxyResource 内部自取 manager.mutex_ 与 ruleMutex_，需先释放 ruleLock */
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

namespace {
constexpr uint32_t MAX_MULTI_IP_COUNT = 16;
constexpr uint32_t MAX_MULTI_PORT_COUNT = 64;
constexpr size_t SRC_MAC_LEN = 6;

bool IsSameIpAddress(const TrafficFilterIPAddress &lhs, const TrafficFilterIPAddress &rhs)
{
    return lhs.family_ == rhs.family_ && memcmp(lhs.addr_, rhs.addr_, sizeof(lhs.addr_)) == 0;
}

bool IsSameIpMatch(const TrafficFilterIPMatch &lhs, const TrafficFilterIPMatch &rhs)
{
    if (lhs.type_ != rhs.type_ || lhs.invert_ != rhs.invert_) {
        return false;
    }
    switch (lhs.type_) {
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY):
            return true;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE):
            return IsSameIpAddress(lhs.single_, rhs.single_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_CIDR):
            return lhs.cidr_.prefixLen_ == rhs.cidr_.prefixLen_ &&
                IsSameIpAddress(lhs.cidr_.base_, rhs.cidr_.base_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_RANGE):
            return IsSameIpAddress(lhs.range_.start_, rhs.range_.start_) &&
                IsSameIpAddress(lhs.range_.end_, rhs.range_.end_);
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI): {
            if (lhs.multi_.ipCount_ != rhs.multi_.ipCount_) {
                return false;
            }
            for (uint32_t i = 0; i < lhs.multi_.ipCount_ && i < MAX_MULTI_IP_COUNT; ++i) {
                if (!IsSameIpAddress(lhs.multi_.ips_[i], rhs.multi_.ips_[i])) {
                    return false;
                }
            }
            return true;
        }
        default:
            return false;
    }
}

bool IsSamePortMatch(const TrafficFilterPortMatch &lhs, const TrafficFilterPortMatch &rhs)
{
    if (lhs.type_ != rhs.type_ || lhs.invert_ != rhs.invert_) {
        return false;
    }
    switch (lhs.type_) {
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY):
            return true;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE):
            return lhs.single_ == rhs.single_;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_RANGE):
            return lhs.range_.startPort_ == rhs.range_.startPort_ &&
                lhs.range_.endPort_ == rhs.range_.endPort_;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_MULTI): {
            if (lhs.multi_.portCount_ != rhs.multi_.portCount_) {
                return false;
            }
            for (uint32_t i = 0; i < lhs.multi_.portCount_ && i < MAX_MULTI_PORT_COUNT; ++i) {
                if (lhs.multi_.ports_[i] != rhs.multi_.ports_[i]) {
                    return false;
                }
            }
            return true;
        }
        default:
            return false;
    }
}

bool IsSameInterfaceMatch(const TrafficFilterInterfaceMatch &lhs, const TrafficFilterInterfaceMatch &rhs)
{
    return lhs.enabled_ == rhs.enabled_ && lhs.invert_ == rhs.invert_ &&
        lhs.isPrefix_ == rhs.isPrefix_ && lhs.ifName_ == rhs.ifName_;
}

bool IsSameRedirectRule(const TrafficFilterRedirectRule &lhs, const TrafficFilterRedirectRule &rhs)
{
    if (lhs.priority_ != rhs.priority_ || lhs.hookPoint_ != rhs.hookPoint_ ||
        lhs.protocol_ != rhs.protocol_ || lhs.uidStart_ != rhs.uidStart_ ||
        lhs.uidEnd_ != rhs.uidEnd_ || lhs.proxyPort_ != rhs.proxyPort_ ||
        lhs.tproxyLocalPort_ != rhs.tproxyLocalPort_ || lhs.tproxyMark_ != rhs.tproxyMark_ ||
        lhs.tproxyTableId_ != rhs.tproxyTableId_ || lhs.srcMacEnabled_ != rhs.srcMacEnabled_) {
        return false;
    }
    if (!IsSameIpAddress(lhs.proxyIp_, rhs.proxyIp_) || !IsSameIpMatch(lhs.srcIp_, rhs.srcIp_) ||
        !IsSamePortMatch(lhs.srcPort_, rhs.srcPort_) || !IsSameIpMatch(lhs.dstIp_, rhs.dstIp_) ||
        !IsSamePortMatch(lhs.dstPort_, rhs.dstPort_) ||
        !IsSameInterfaceMatch(lhs.inInterface_, rhs.inInterface_) ||
        !IsSameInterfaceMatch(lhs.outInterface_, rhs.outInterface_)) {
        return false;
    }
    if (lhs.srcMacEnabled_ && memcmp(lhs.srcMac_, rhs.srcMac_, SRC_MAC_LEN) != 0) {
        return false;
    }
    return true;
}
} // namespace

int32_t NetTrafficFilterRedirectManager::AddRedirectRule(const std::string& redirectorId,
    const TrafficFilterRedirectRule* rule)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed: rule is null");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    /* 对外入参为 0（自动分配）或 1~255 逻辑编号，在规则校验、去重、入库之前
     * 统一归一化为内部 raw mark/tableId，后续全链路只使用 raw。 */
    TrafficFilterRedirectRule normalized = *rule;
    if (normalized.protocol_ == NETTRAFFICFILTER_PROTO_UDP &&
        !TproxyResourceAllocator::NormalizeRequestedIds(normalized.tproxyMark_, normalized.tproxyTableId_)) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed: invalid tproxyMark=%{public}u tproxyTableId=%{public}u",
            normalized.tproxyMark_, normalized.tproxyTableId_);
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (!ValidateRuleForAdd(normalized)) {
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    int32_t recoveryRet = EnsureSa8300TproxyRecovery();
    if (recoveryRet != TRAFFICFILTER_OK) {
        return recoveryRet;
    }

    RedirectRuleAddContext ctx;
    int32_t ensureRet = EnsureUdpTproxyBeforeAdd(redirectorId, normalized, ctx.udpFamily);
    if (ensureRet != TRAFFICFILTER_OK) {
        return ensureRet;
    }

    std::unique_lock<std::mutex> lock(mutex_);
    std::shared_ptr<NetTrafficFilterRedirectorContext> redirector;
    int32_t prepareRet = PrepareRedirectRuleAdd(redirectorId, normalized, redirector, ctx);
    if (prepareRet != TRAFFICFILTER_OK) {
        return prepareRet;
    }
    return DispatchRedirectRuleAfterAdd(lock, redirector, redirectorId, normalized, ctx);
}

/* 持锁阶段：定位 redirector、快照旧规则并按优先级插入（调用方需持 mutex_） */
int32_t NetTrafficFilterRedirectManager::PrepareRedirectRuleAdd(const std::string& redirectorId,
    const TrafficFilterRedirectRule& rule,
    std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector, RedirectRuleAddContext& ctx)
{
    auto it = redirectors_.find(redirectorId);
    if (it == redirectors_.end()) {
        NETMGR_EXT_LOG_E("AddRedirectRule redirector not found: %{public}s", redirectorId.c_str());
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    redirector = it->second;
    ctx.chainName = NetTrafficFilterIptablesCommandBuilder::GenerateChainName(
        redirector->GetCallingUid(), redirector->GetGroupId());
    ctx.newHookPoint = static_cast<TrafficFilterHookPoint>(rule.hookPoint_);
    ctx.oldRules = redirector->GetRules();
    for (const auto &oldRule : ctx.oldRules) {
        if (IsSameRedirectRule(oldRule, rule)) {
            NETMGR_EXT_LOG_E("AddRedirectRule failed: duplicate rule, redirector %{public}s",
                redirectorId.c_str());
            return TRAFFICFILTER_ERROR_INVALID_PARAM;
        }
    }
    ctx.hasUdpRule = HasUdpRuleInRules(ctx.oldRules);
    ctx.affectedHookPoints = redirector->GetUsedHookPoints();
    ctx.affectedHookPoints.insert(ctx.newHookPoint);
    if (redirector->AddRuleWithPriority(rule) != TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed to add rule with priority");
        redirector->RestoreRules(ctx.oldRules);
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    return TRAFFICFILTER_OK;
}

/* 收尾阶段：按协议与全局开关分发到 UDP/TCP 下发或仅入内存 */
int32_t NetTrafficFilterRedirectManager::DispatchRedirectRuleAfterAdd(std::unique_lock<std::mutex>& lock,
    const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
    const std::string& redirectorId, const TrafficFilterRedirectRule& rule,
    const RedirectRuleAddContext& ctx)
{
    if (rule.protocol_ == NETTRAFFICFILTER_PROTO_UDP) {
        return ApplyUdpRuleAfterPrepare(lock, redirector, redirectorId, rule, ctx.chainName,
            ctx.hasUdpRule, ctx.oldRules, ctx.udpFamily);
    }
    if (isGloballyEnabled_.load()) {
        return ApplyTcpRuleAfterPrepare(redirector, ctx.chainName, ctx.oldRules, ctx.newHookPoint,
            ctx.affectedHookPoints);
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
        std::lock_guard<ffrt::mutex> ruleLock(redirector->GetRuleMutex());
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
        new TrafficFilterHapObserver(weak_from_this(), bundleName, uid);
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

    std::shared_ptr<NetTrafficFilterRedirectManager> manager = redirectManager_.lock();
    if (manager == nullptr) {
        NETMGR_EXT_LOG_W("OnProcessDied: redirect manager has been destroyed, ignore callback");
        return;
    }
    manager->CleanupRedirectorsByBundleName(bundleName_, processData.uid, processData.pid);
    manager->UnregisterTrafficFilterObserver(processData.uid, this);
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
        size_t jpos = cmd.find(" -j ", pos);
        size_t chainStart = pos + IPTABLES_OP_LEN;
        size_t chainEnd = cmd.find(' ', chainStart);
        if (jpos == std::string::npos || chainEnd == std::string::npos || chainEnd == chainStart) {
            return "";
        }
        std::string head = cmd.substr(0, pos);
        std::string chainName = cmd.substr(chainStart, chainEnd - chainStart);
        std::string jump = cmd.substr(jpos);
        return head + " -D " + chainName + jump;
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
            return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
        }
        rollbackStack.push_back(cmd);
    }
    return TRAFFICFILTER_OK;
}

} // namespace NetManagerStandard
} // namespace OHOS
