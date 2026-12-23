/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <sys/socket.h>
#include <sys/types.h>

#include <algorithm>
#include <climits>
#include <cstdint>

#include "net_manager_constants.h"
#include "netfirewall_db_helper.h"
#include "netfirewall_default_rule_parser.h"
#include "netfirewall_intercept_recorder.h"
#include "netfirewall_policy_manager.h"
#include "netfirewall_rule_manager.h"
#include "netfirewall_rule_native_helper.h"
#include "netmanager_hitrace.h"
#include "netmgr_ext_log_wrapper.h"
#include "os_account_manager.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr int32_t DEFAULT_CHAIN_PRIORITY = INT32_MAX;
constexpr int32_t RULE_ID_BLOCK = 64;
} // namespace

NetFirewallRuleManager &NetFirewallRuleManager::GetInstance()
{
    static NetFirewallRuleManager instance;
    return instance;
}

NetFirewallRuleManager::NetFirewallRuleManager()
{
    NETMGR_EXT_LOG_I("NetFirewallRuleManager()");
}

NetFirewallRuleManager::~NetFirewallRuleManager()
{
    NETMGR_EXT_LOG_I("~NetFirewallRuleManager()");
}

int32_t NetFirewallRuleManager::AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &ruleId)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("AddNetFirewallRule rule is null");
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    return AddNetFirewallRule(rule, true, ruleId);
}

int32_t NetFirewallRuleManager::AddNetFirewallRule(const sptr<NetFirewallRule> &rule, bool isNotify, int32_t &ruleId)
{
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = CheckRuleConstraint(rule);
    if (ret != FIREWALL_OK) {
        NETMGR_EXT_LOG_E("addNetFirewallRule error code=%{public}d", ret);
    } else {
        int32_t newRuleId = AllocateRuleId();
        if (newRuleId < 0) {
            NETMGR_EXT_LOG_E("AddNetFirewallRule allocate ruleId failed");
            ret = FIREWALL_ERR_INTERNAL;
        } else {
            rule->ruleId = newRuleId;
            ruleId = NetFirewallDbHelper::GetInstance().AddFirewallRuleRecord(*rule);
            NETMGR_EXT_LOG_I("AddNetFirewallRule:: dbRuleId: %{public}d.", ruleId);
            if (ruleId < 0) {
                ret = FIREWALL_ERR_INTERNAL;
            } else {
                allUserRule_++;
                UpdateUserRuleSize(rule->userId, true);
            }
        }
    }
    if (ret == FIREWALL_OK && isNotify && rule->isEnabled) {
        ret = DistributeRulesToNative(rule->ruleType);
    }
    return ret;
}

int32_t NetFirewallRuleManager::AllocateRuleId()
{
    if (nextRuleId_ == 0) {
        int32_t maxRuleId = 0;
        int32_t maxRecordId = 0;
        int32_t metaBound = 0;
        if (NetFirewallDbHelper::GetInstance().QueryMaxRuleId(maxRuleId) != FIREWALL_SUCCESS ||
            NetFirewallDbHelper::GetInstance().QueryMaxInterceptRuleId(maxRecordId) != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("AllocateRuleId init: query table watermark failed");
            return -1;
        }
        if (NetFirewallDbHelper::GetInstance().QueryRuleIdBound(metaBound) != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("AllocateRuleId init: query meta bound failed");
            return -1;
        }
        nextRuleId_ = std::max({metaBound, maxRuleId + 1, maxRecordId + 1, 1});
        ruleIdBound_ = metaBound;
    }
    if (nextRuleId_ >= ruleIdBound_) {
        if (nextRuleId_ > INT32_MAX - RULE_ID_BLOCK) {
            NETMGR_EXT_LOG_E("AllocateRuleId rule id space exhausted");
            return -1;
        }
        int32_t newBound = nextRuleId_ + RULE_ID_BLOCK;
        if (NetFirewallDbHelper::GetInstance().SaveRuleIdBound(newBound) != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("AllocateRuleId save bound failed, reject allocation");
            return -1;
        }
        ruleIdBound_ = newBound;
    }
    return nextRuleId_++;
}

int32_t NetFirewallRuleManager::AddDefaultNetFirewallRule(int32_t userId)
{
    if (!userRuleSize_.empty() && userRuleSize_.count(userId) && userRuleSize_.at(userId) > 0) {
        NETMGR_EXT_LOG_W("AddDefaultNetFirewallRule , current user rule is exist.");
        return 0;
    }
    std::vector<sptr<NetFirewallRule>> rules;
    NetFirewallDefaultRuleParser::GetDefaultRules(rules);
    if (rules.empty()) {
        return FIREWALL_SUCCESS;
    }
    maxDefaultRuleSize_ = static_cast<int64_t>(rules.size());

    int32_t ret = FIREWALL_OK;
    int32_t ruleId = 0;
    for (const auto &rule : rules) {
        ret = AddNetFirewallRule(rule, false, ruleId);
        if (ret != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_W("AddDefaultNetFirewallRule error, ret=%{public}d", ret);
            return ret;
        }
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    return DistributeRulesToNative();
}

int32_t NetFirewallRuleManager::CheckUpdateRulePermission(const sptr<NetFirewallRule> &rule,
    int32_t callerAppId, bool isSystemOrMdm, NetFirewallRule &oldRule)
{
    if (callerAppId >= 0) {
        int32_t ret = CheckRuleChainPermission(rule, callerAppId);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
        ret = CheckUserExist(rule->userId);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
        ret = CheckRuleExist(rule->ruleId, oldRule);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
        if (oldRule.userId != rule->userId) {
            return FIREWALL_ERR_NO_RULE;
        }
        ret = CheckRuleOperationPermission(oldRule, callerAppId, isSystemOrMdm);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
    }
    int32_t ret = CheckRuleConstraint(rule);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (callerAppId < 0) {
        ret = CheckRuleExist(rule->ruleId, oldRule);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
        if (oldRule.userId != rule->userId) {
            return FIREWALL_ERR_NO_RULE;
        }
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule,
    int32_t callerAppId, bool isSystemOrMdm)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("UpdateNetFirewallRule rule is null");
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    NETMGR_EXT_LOG_I("UpdateNetFirewallRule");
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    NetFirewallRule oldRule;
    int32_t ret = CheckUpdateRulePermission(rule, callerAppId, isSystemOrMdm, oldRule);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    rule->ownerAppId = oldRule.ownerAppId;
    ret = NetFirewallDbHelper::GetInstance().UpdateFirewallRuleRecord(*rule);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (oldRule.ruleId <= 0 || (!oldRule.isEnabled && !rule->isEnabled)) {
        return FIREWALL_SUCCESS;
    }
    if (oldRule.isEnabled && (rule->ruleType != oldRule.ruleType || !rule->isEnabled)) {
        ret = DistributeRulesToNative(oldRule.ruleType);
    }
    if (rule->isEnabled) {
        ret += DistributeRulesToNative(rule->ruleType);
    }
    return ret;
}

int32_t NetFirewallRuleManager::DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId,
    int32_t callerAppId, bool isSystemOrMdm)
{
    NETMGR_EXT_LOG_I("DeleteNetFirewallRule");
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }

    NetFirewallRule oldRule;
    ret = CheckRuleExist(ruleId, oldRule);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (oldRule.userId != userId) {
        return FIREWALL_ERR_NO_RULE;
    }
    if (callerAppId >= 0) {
        ret = CheckRuleOperationPermission(oldRule, callerAppId, isSystemOrMdm);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
    }
    ret = NetFirewallDbHelper::GetInstance().DeleteFirewallRuleRecord(userId, ruleId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DeleteFirewallRuleRecord error");
        return FIREWALL_ERR_INTERNAL;
    }
    allUserRule_--;
    if (oldRule.ruleId > 0) {
        UpdateUserRuleSize(userId, false);
    }
    if (oldRule.ruleId <= 0 || !oldRule.isEnabled) {
        return FIREWALL_SUCCESS;
    }
    return DistributeRulesToNative(oldRule.ruleType);
}

int32_t NetFirewallRuleManager::DeleteNetFirewallRuleByUserId(const int32_t userId)
{
    NETMGR_EXT_LOG_I("DeleteNetFirewallRule");
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = NetFirewallDbHelper::GetInstance().DeleteFirewallRuleRecordByUserId(userId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DeleteFirewallRuleRecord error");
        return FIREWALL_ERR_INTERNAL;
    }
    // reset
    allUserRule_ = userRuleSize_.count(userId) ? (allUserRule_ - userRuleSize_.at(userId)) : 0;
    DeleteUserRuleSize(userId);
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::DeleteNetFirewallRuleByAppId(const int32_t appUid)
{
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    std::vector<NetFirewallRule> rules;
    NetFirewallDbHelper::GetInstance().QueryEnabledFirewallRules(GetCurrentAccountId(), appUid, rules);
    if (rules.empty()) {
        NETMGR_EXT_LOG_I("DeleteNetFirewallRuleByAppId: current appUid has no rule");
        return FIREWALL_SUCCESS;
    }
    int32_t ret = NetFirewallDbHelper::GetInstance().DeleteFirewallRuleRecordByAppId(appUid);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DeleteNetFirewallRuleByAppId error");
        return FIREWALL_ERR_INTERNAL;
    }
    allUserRule_ = 0;
    userRuleSize_.clear();
    bool hasEnabledIpRule = false;
    bool hasEnabledDomainRule = false;
    bool hasEnabledDnsRule = false;
    for (const auto &rule : rules) {
        if (!rule.isEnabled) {
            continue;
        }
        if (rule.ruleType == NetFirewallRuleType::RULE_DNS) {
            hasEnabledDnsRule = true;
        } else if (rule.ruleType == NetFirewallRuleType::RULE_DOMAIN) {
            hasEnabledDomainRule = true;
        } else if (rule.ruleType == NetFirewallRuleType::RULE_IP) {
            hasEnabledIpRule = true;
        }
    }
    if (hasEnabledDnsRule) {
        ret = DistributeRulesToNative(NetFirewallRuleType::RULE_DNS);
    }
    if (hasEnabledDomainRule) {
        ret += DistributeRulesToNative(NetFirewallRuleType::RULE_DOMAIN);
    }
    if (hasEnabledIpRule) {
        ret += DistributeRulesToNative(NetFirewallRuleType::RULE_IP);
    }
    return ret;
}

int32_t NetFirewallRuleManager::GetEnabledNetFirewallRules(std::vector<NetFirewallRule> &ruleList,
    NetFirewallRuleType type)
{
    NETMGR_EXT_LOG_I("GetEnabledNetFirewallRules:: type=%{public}d", static_cast<int32_t>(type));
    int32_t ret = NetFirewallDbHelper::GetInstance().QueryAllUserEnabledFirewallRules(ruleList, type);
    if (ret < 0) {
        NETMGR_EXT_LOG_E("GetEnabledNetFirewallRules error");
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info)
{
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRules requestParam is null");
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    if (info == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRules info is null");
        return FIREWALL_ERR_INTERNAL;
    }
    NETMGR_EXT_LOG_I("GetNetFirewallRules");
    std::shared_lock<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    info->page = requestParam->page;
    info->pageSize = requestParam->pageSize;
    ret = NetFirewallDbHelper::GetInstance().QueryFirewallRule(userId, requestParam, info);
    if (ret < 0) {
        NETMGR_EXT_LOG_E("QueryAllFirewallRuleRecord error");
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_SUCCESS;
}

static int32_t CheckFirewallChainExist(int32_t chainId, NetFirewallChainInfo &chain)
{
    bool exists = false;
    int32_t ret = NetFirewallDbHelper::GetInstance().IsFirewallChainExist(chainId, chain, exists);
    if (ret < FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    return exists ? FIREWALL_SUCCESS : FIREWALL_ERR_CHAIN_NOT_EXIST;
}

int32_t NetFirewallRuleManager::GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info, int32_t ownerAppId, int32_t callerAppId, bool isSystemOrMdm)
{
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules requestParam is null");
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (info == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules info is null");
        return FIREWALL_ERR_INTERNAL;
    }
    if (chainId < 0) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules chainId invalid: %{public}d", chainId);
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (ownerAppId < 0 && ownerAppId != FIREWALL_OWNER_QUERY_ALL) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules ownerAppId invalid: %{public}d", ownerAppId);
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    NETMGR_EXT_LOG_I("GetNetFirewallChainRules chainId=%{public}d", chainId);
    std::shared_lock<std::shared_mutex> locker(setFirewallRuleMutex_);
    bool canQueryAllRules = isSystemOrMdm;
    if (chainId > 0) {
        NetFirewallChainInfo chain;
        int32_t chainRet = CheckFirewallChainExist(chainId, chain);
        if (chainRet != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("GetNetFirewallChainRules chain check failed: %{public}d", chainRet);
            return chainRet;
        }
        canQueryAllRules = canQueryAllRules || chain.ownerAppId == callerAppId;
    }
    if (!canQueryAllRules) {
        ownerAppId = callerAppId;
    }
    info->page = requestParam->page;
    info->pageSize = requestParam->pageSize;
    int32_t ret =
        NetFirewallDbHelper::GetInstance().QueryFirewallRuleByChainId(chainId, requestParam, info, ownerAppId);
    if (ret < FIREWALL_OK) {
        NETMGR_EXT_LOG_E("QueryFirewallRuleByChainId error: %{public}d", ret);
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::GetNetFirewallRule(const int32_t userId, const int32_t ruleId,
    sptr<NetFirewallRule> &rule)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRule rule is null");
        return FIREWALL_ERR_INTERNAL;
    }
    NETMGR_EXT_LOG_I("GetNetFirewallRule userId=%{public}d ruleId=%{public}d", userId, ruleId);
    std::shared_lock<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }

    std::vector<struct NetFirewallRule> outRules;
    ret = NetFirewallDbHelper::GetInstance().QueryFirewallRuleRecord(ruleId, userId, outRules);
    if (ret < 0) {
        NETMGR_EXT_LOG_E("QueryFirewallRuleRecord error");
        return FIREWALL_ERR_INTERNAL;
    }
    if (outRules.size() > 0) {
        const NetFirewallRule &outRule = outRules[0];
        rule->userId = outRule.userId;
        rule->ruleId = outRule.ruleId;
        rule->ruleName = outRule.ruleName;
        rule->ruleDescription = outRule.ruleDescription;
        rule->ruleAction = outRule.ruleAction;
        rule->ruleDirection = outRule.ruleDirection;
        rule->ruleType = outRule.ruleType;
        rule->appUid = outRule.appUid;
        rule->protocol = outRule.protocol;
        rule->dns = outRule.dns;
        rule->isEnabled = outRule.isEnabled;
        rule->dns.primaryDns = outRule.dns.primaryDns;
        rule->dns.standbyDns = outRule.dns.standbyDns;
        rule->domains = outRule.domains;
        rule->localIps.assign(outRule.localIps.begin(), outRule.localIps.end());
        rule->remoteIps.assign(outRule.remoteIps.begin(), outRule.remoteIps.end());
        rule->localPorts.assign(outRule.localPorts.begin(), outRule.localPorts.end());
        rule->remotePorts.assign(outRule.remotePorts.begin(), outRule.remotePorts.end());
        rule->interface = outRule.interface;
        rule->chainId = outRule.chainId;
        rule->priority = outRule.priority;
        rule->isLogEnabled = outRule.isLogEnabled;
        rule->ownerAppId = outRule.ownerAppId;
    } else {
        NETMGR_EXT_LOG_E("QueryFirewallRuleRecord size is 0");
        return FIREWALL_ERR_NO_RULE;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::CheckChainConstraint(const NetFirewallChainConfig &chain)
{
    if (chain.name.empty() || chain.name.size() > FIREWALL_CHAIN_CHAIN_NAME_MAX_LEN) {
        NETMGR_EXT_LOG_E("CheckChainConstraint invalid chain name");
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (chain.priority < 0 || chain.priority > FIREWALL_CHAIN_CHAIN_PRIORITY_MAX) {
        NETMGR_EXT_LOG_E("CheckChainConstraint invalid priority: %{public}d", chain.priority);
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if ((chain.defaultActionIn != FirewallRuleAction::RULE_ALLOW &&
         chain.defaultActionIn != FirewallRuleAction::RULE_DENY) ||
        (chain.defaultActionOut != FirewallRuleAction::RULE_ALLOW &&
         chain.defaultActionOut != FirewallRuleAction::RULE_DENY)) {
        NETMGR_EXT_LOG_E("CheckChainConstraint invalid default action");
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (chain.ownerAppId < 0 && chain.ownerAppId != FIREWALL_OWNER_APP_ID_NONE) {
        NETMGR_EXT_LOG_E("CheckChainConstraint invalid ownerAppId: %{public}d", chain.ownerAppId);
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (chain.authorizedAppIds.size() > static_cast<size_t>(FIREWALL_CHAIN_APP_ID_LIST_MAX)) {
        NETMGR_EXT_LOG_E("CheckChainConstraint authorizedAppIds too large: %{public}zu", chain.authorizedAppIds.size());
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    for (int32_t appId : chain.authorizedAppIds) {
        if (appId < 0) {
            NETMGR_EXT_LOG_E("CheckChainConstraint invalid authorized appId: %{public}d", appId);
            return FIREWALL_ERR_INVALID_PARAMETER;
        }
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::GetChainsInternal(std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    chains.clear();
    std::vector<NetFirewallChainInfo> dbChains;
    int32_t ret = NetFirewallDbHelper::GetInstance().QueryAllFirewallChainInfo(dbChains);
    if (ret < FIREWALL_OK) {
        NETMGR_EXT_LOG_E("GetChainsInternal query chains failed: %{public}d", ret);
        return FIREWALL_ERR_INTERNAL;
    }
    for (const auto &dbChain : dbChains) {
        sptr<NetFirewallChainInfo> info = sptr<NetFirewallChainInfo>::MakeSptr(dbChain);
        if (info == nullptr) {
            return FIREWALL_ERR_INTERNAL;
        }
        chains.emplace_back(std::move(info));
    }

    sptr<NetFirewallChainInfo> defaultChain = sptr<NetFirewallChainInfo>::MakeSptr();
    if (defaultChain == nullptr) {
        return FIREWALL_ERR_INTERNAL;
    }
    defaultChain->chainId = 0;
    defaultChain->name = "default";
    defaultChain->priority = DEFAULT_CHAIN_PRIORITY;
    defaultChain->defaultActionIn = FirewallRuleAction::RULE_DENY;
    defaultChain->defaultActionOut = FirewallRuleAction::RULE_DENY;
    defaultChain->ownerAppId = FIREWALL_OWNER_APP_ID_NONE;
    defaultChain->creatorAppId = FIREWALL_OWNER_APP_ID_NONE;
    int64_t ruleCount = 0;
    ret = NetFirewallDbHelper::GetInstance().QueryChainRuleCount(0, ruleCount);
    if (ret != FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    defaultChain->ruleCount = static_cast<int32_t>(ruleCount);
    ret = NetFirewallDbHelper::GetInstance().QueryChainUsageAppIds(0, defaultChain->usageAppIds);
    if (ret != FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    chains.emplace_back(std::move(defaultChain));
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    std::shared_lock<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = GetChainsInternal(chains);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    for (auto &chain : chains) {
        if (chain != nullptr && chain->chainId == 0) {
            chain->priority = FIREWALL_CHAIN_CHAIN_PRIORITY_MAX;
        }
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::DistributeChainConfigsToNative()
{
    std::vector<sptr<NetFirewallChainInfo>> chains;
    int32_t ret = GetChainsInternal(chains);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    std::vector<NetFirewallChainConfig> configs;
    configs.reserve(chains.size());
    for (const auto &chain : chains) {
        if (chain != nullptr) {
            configs.emplace_back(*chain);
        }
    }
    SortNetFirewallChainConfigsByBitContract(configs);
    return NetFirewallRuleNativeHelper::GetInstance().SetFirewallChainConfigs(configs);
}

int32_t NetFirewallRuleManager::GetNextChainId(const std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    int32_t nextChainId = 1;
    for (const auto &item : chains) {
        if (item != nullptr && item->chainId >= nextChainId) {
            nextChainId = item->chainId + 1;
        }
    }
    return nextChainId;
}

int32_t NetFirewallRuleManager::CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t creatorAppId,
    int32_t &chainId)
{
    chainId = 0;
    if (chain == nullptr) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    int32_t ret = CheckChainConstraint(*chain);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    std::vector<sptr<NetFirewallChainInfo>> chains;
    ret = GetChainsInternal(chains);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (static_cast<int32_t>(chains.size()) + 1 > FIREWALL_CHAIN_MAX) {
        NETMGR_EXT_LOG_E("CreateNetFirewallChain exceeds max chain count");
        return FIREWALL_ERR_EXCEED_MAX_CHAIN;
    }
    int32_t nextChainId = GetNextChainId(chains);
    NetFirewallChainConfig config = *chain;
    config.chainId = nextChainId;
    if (config.ownerAppId == FIREWALL_OWNER_APP_ID_NONE) {
        config.ownerAppId = creatorAppId;
    }
    ret = NetFirewallDbHelper::GetInstance().AddFirewallChainRecord(config, creatorAppId);
    if (ret != FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    ret = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (ret == FIREWALL_SUCCESS) {
        chainId = nextChainId;
        return FIREWALL_SUCCESS;
    }
    int32_t rollbackRet = NetFirewallDbHelper::GetInstance().DeleteFirewallChainRecord(nextChainId);
    if (rollbackRet != FIREWALL_OK) {
        NETMGR_EXT_LOG_E("CreateNetFirewallChain DB rollback failed: %{public}d", rollbackRet);
        return FIREWALL_ERR_INTERNAL;
    }
    rollbackRet = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (rollbackRet != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("CreateNetFirewallChain native rollback failed: %{public}d", rollbackRet);
        return FIREWALL_ERR_INTERNAL;
    }
    return ret;
}

int32_t NetFirewallRuleManager::DeleteNetFirewallChain(int32_t chainId)
{
    if (chainId <= 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    NetFirewallChainInfo chain;
    int32_t ret = CheckFirewallChainExist(chainId, chain);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    int64_t ruleCount = 0;
    ret = NetFirewallDbHelper::GetInstance().QueryChainRuleCount(chainId, ruleCount);
    if (ret < FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    if (ruleCount > 0) {
        return FIREWALL_ERR_CHAIN_NOT_EMPTY;
    }
    // Reject deletion while any transaction is in flight, including an empty staging entry.
    auto stagingIt = chainStagingRules_.lower_bound(std::make_pair(chainId, INT32_MIN));
    if (stagingIt != chainStagingRules_.end() && stagingIt->first.first == chainId) {
        NETMGR_EXT_LOG_W("DeleteNetFirewallChain rejected with active transaction, chainId=%{public}d", chainId);
        return FIREWALL_ERR_CHAIN_NOT_EMPTY;
    }
    ret = NetFirewallDbHelper::GetInstance().DeleteFirewallChainRecord(chainId);
    if (ret != FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    ret = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (ret == FIREWALL_SUCCESS) {
        NetFirewallInterceptRecorder::GetInstance()->RemoveChainLogEnabled(chainId);
        return FIREWALL_SUCCESS;
    }
    int32_t rollbackRet = NetFirewallDbHelper::GetInstance().RestoreFirewallChainRecord(chain);
    if (rollbackRet != FIREWALL_OK) {
        NETMGR_EXT_LOG_E("DeleteNetFirewallChain DB rollback failed: %{public}d", rollbackRet);
        return FIREWALL_ERR_INTERNAL;
    }
    rollbackRet = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (rollbackRet != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DeleteNetFirewallChain native rollback failed: %{public}d", rollbackRet);
        return FIREWALL_ERR_INTERNAL;
    }
    return ret;
}

static bool IsValidChainUpdateParam(const NetFirewallChainUpdateConfig &update)
{
    if (update.name.has_value() && update.name->empty()) {
        return false;
    }
    if (update.ownerAppId.has_value() && update.ownerAppId.value() < 0) {
        return false;
    }
    return !update.authorizedAppIds.has_value() ||
        (update.authorizedAppIds->size() <= static_cast<size_t>(FIREWALL_CHAIN_APP_ID_LIST_MAX) &&
            std::none_of(update.authorizedAppIds->begin(), update.authorizedAppIds->end(),
                [](int32_t appId) { return appId < 0; }));
}

static void MergeChainUpdateConfig(NetFirewallChainConfig &merged, const NetFirewallChainUpdateConfig &update)
{
    if (update.name.has_value()) {
        merged.name = update.name.value();
    }
    if (update.priority.has_value()) {
        merged.priority = update.priority.value();
    }
    if (update.defaultActionIn.has_value()) {
        merged.defaultActionIn = update.defaultActionIn.value();
    }
    if (update.defaultActionOut.has_value()) {
        merged.defaultActionOut = update.defaultActionOut.value();
    }
    if (update.ownerAppId.has_value()) {
        merged.ownerAppId = update.ownerAppId.value();
    }
    if (update.authorizedAppIds.has_value()) {
        merged.authorizedAppIds = update.authorizedAppIds.value();
    }
}

int32_t NetFirewallRuleManager::UpdateNetFirewallChain(int32_t chainId,
    const sptr<NetFirewallChainUpdateConfig> &chain)
{
    if (chain == nullptr || chainId <= 0 || !IsValidChainUpdateParam(*chain)) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    NetFirewallChainInfo oldChain;
    int32_t ret = CheckFirewallChainExist(chainId, oldChain);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    NetFirewallChainConfig merged = oldChain;
    merged.chainId = chainId;
    MergeChainUpdateConfig(merged, *chain);
    ret = CheckChainConstraint(merged);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    bool ownershipChanged = merged.ownerAppId != oldChain.ownerAppId ||
        merged.authorizedAppIds != oldChain.authorizedAppIds;
    auto stagingIt = chainStagingRules_.lower_bound(std::make_pair(chainId, INT32_MIN));
    if (ownershipChanged && stagingIt != chainStagingRules_.end() && stagingIt->first.first == chainId) {
        NETMGR_EXT_LOG_W("UpdateNetFirewallChain rejected transfer with active transaction, chainId=%{public}d",
            chainId);
        return FIREWALL_ERR_OPERATION_FAILED;
    }
    ret = NetFirewallDbHelper::GetInstance().UpdateFirewallChainRecord(merged);
    if (ret != FIREWALL_OK) {
        return FIREWALL_ERR_INTERNAL;
    }
    ret = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (ret != FIREWALL_SUCCESS) {
        if (NetFirewallDbHelper::GetInstance().UpdateFirewallChainRecord(oldChain) != FIREWALL_OK) {
            NETMGR_EXT_LOG_E("UpdateNetFirewallChain DB rollback failed.");
            return FIREWALL_ERR_INTERNAL;
        }
        if (DistributeRulesToNative(NetFirewallRuleType::RULE_ALL) != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("UpdateNetFirewallChain native rollback failed.");
            return FIREWALL_ERR_INTERNAL;
        }
    }
    return ret;
}

int32_t NetFirewallRuleManager::CheckRuleChainPermission(const sptr<NetFirewallRule> &rule, int32_t callerAppId)
{
    if (rule == nullptr) {
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    if (rule->chainId <= 0) {
        return FIREWALL_SUCCESS;
    }
    NetFirewallChainInfo chain;
    int32_t chainRet = CheckFirewallChainExist(rule->chainId, chain);
    if (chainRet != FIREWALL_SUCCESS) {
        return chainRet;
    }
    if (chain.ownerAppId == callerAppId || std::find(chain.authorizedAppIds.begin(), chain.authorizedAppIds.end(),
                                                     callerAppId) != chain.authorizedAppIds.end()) {
        return FIREWALL_SUCCESS;
    }
    NETMGR_EXT_LOG_E("CheckRuleChainPermission denied chainId=%{public}d caller=%{public}d", rule->chainId,
                     callerAppId);
    return FIREWALL_ERR_CHAIN_NOT_AUTHORIZED;
}

int32_t NetFirewallRuleManager::CheckRuleOperationPermission(const NetFirewallRule &rule, int32_t callerAppId,
    bool isSystemOrMdm)
{
    if (isSystemOrMdm || callerAppId < 0) {
        return FIREWALL_SUCCESS;
    }
    if (rule.chainId > 0) {
        NetFirewallChainInfo chain;
        int32_t chainRet = CheckFirewallChainExist(rule.chainId, chain);
        if (chainRet != FIREWALL_SUCCESS && chainRet != FIREWALL_ERR_CHAIN_NOT_EXIST) {
            return chainRet;
        }
        if ((chainRet == FIREWALL_SUCCESS && chain.ownerAppId == callerAppId) || rule.ownerAppId == callerAppId) {
            return FIREWALL_SUCCESS;
        }
    } else if (rule.ownerAppId == callerAppId) {
        return FIREWALL_SUCCESS;
    }
    NETMGR_EXT_LOG_E("CheckRuleOperationPermission denied chainId=%{public}d owner=%{public}d caller=%{public}d",
        rule.chainId, rule.ownerAppId, callerAppId);
    return FIREWALL_ERR_PERMISSION_DENIED;
}

int64_t NetFirewallRuleManager::GetStagingRuleCount() const
{
    int64_t count = 0;
    for (const auto &item : chainStagingRules_) {
        count += static_cast<int64_t>(item.second.size());
    }
    return count;
}

int32_t NetFirewallRuleManager::BeginChainTransaction(int32_t chainId, int32_t callerAppId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    sptr<NetFirewallRule> probe = sptr<NetFirewallRule>::MakeSptr();
    if (probe == nullptr) {
        return FIREWALL_ERR_INTERNAL;
    }
    probe->chainId = chainId;
    int32_t ret = CheckRuleChainPermission(probe, callerAppId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (chainId > 0) {
        auto stagingIt = chainStagingRules_.lower_bound(std::make_pair(chainId, INT32_MIN));
        if (stagingIt != chainStagingRules_.end() && stagingIt->first.first == chainId) {
            return FIREWALL_ERR_NO_CHAIN_TRANSACTION;
        }
    } else {
        auto key = std::make_pair(chainId, callerAppId);
        if (chainStagingRules_.find(key) != chainStagingRules_.end()) {
            return FIREWALL_ERR_NO_CHAIN_TRANSACTION;
        }
    }
    chainStagingRules_.emplace(std::make_pair(chainId, callerAppId), std::vector<sptr<NetFirewallRule>>());
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::AddChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t callerAppId,
                                             int32_t &ruleId)
{
    if (rule == nullptr || chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    rule->chainId = chainId;
    int32_t ret = CheckRuleChainPermission(rule, callerAppId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    auto staging = chainStagingRules_.find(std::make_pair(chainId, callerAppId));
    if (staging == chainStagingRules_.end()) {
        return FIREWALL_ERR_NO_CHAIN_TRANSACTION;
    }
    // Bit 0 is reserved as the native bitmap's unknown-rule sentinel
    if (allUserRule_ + GetStagingRuleCount() + 1 > FIREWALL_RULE_BIT_MAX - 1) {
        return FIREWALL_ERR_EXCEED_MAX_BIT;
    }
    ret = CheckRuleConstraint(rule);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    // Validation-first, allocation-last: a failed check never consumes the id space.
    int32_t newRuleId = AllocateRuleId();
    if (newRuleId < 0) {
        NETMGR_EXT_LOG_E("AddChainRule allocate ruleId failed, chainId=%{public}d", chainId);
        return FIREWALL_ERR_INTERNAL;
    }
    rule->ruleId = newRuleId;
    staging->second.emplace_back(rule);
    ruleId = newRuleId;
    NETMGR_EXT_LOG_I("AddChainRule staged ruleId=%{public}d chainId=%{public}d owner=%{public}d", newRuleId, chainId,
        rule->ownerAppId);
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::InsertStagedRules(const std::vector<sptr<NetFirewallRule>> &stagedRules,
    std::vector<sptr<NetFirewallRule>> &insertedRules)
{
    for (const auto &rule : stagedRules) {
        if (rule == nullptr) {
            return FIREWALL_ERR_INTERNAL;
        }
        // Keep the same usable bit capacity as AddChainRule and BitmapManager::BuildRuleBitTable.
        if (allUserRule_ + 1 > FIREWALL_RULE_BIT_MAX - 1) {
            return FIREWALL_ERR_EXCEED_MAX_BIT;
        }
        int32_t ret = CheckRuleConstraint(rule);
        if (ret != FIREWALL_SUCCESS) {
            return ret;
        }
        int32_t newRuleId = NetFirewallDbHelper::GetInstance().AddFirewallRuleRecord(*rule);
        if (newRuleId < 0) {
            return FIREWALL_ERR_INTERNAL;
        }
        rule->ruleId = newRuleId;
        allUserRule_++;
        UpdateUserRuleSize(rule->userId, true);
        insertedRules.emplace_back(rule);
    }
    return FIREWALL_OK;
}

int32_t NetFirewallRuleManager::CommitChainTransaction(int32_t chainId, int32_t callerAppId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    auto staging = chainStagingRules_.find(std::make_pair(chainId, callerAppId));
    if (staging == chainStagingRules_.end()) {
        return FIREWALL_ERR_NO_CHAIN_TRANSACTION;
    }
    if (chainId > 0) {
        NetFirewallChainInfo chain;
        int32_t chainRet = CheckFirewallChainExist(chainId, chain);
        if (chainRet != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("CommitChainTransaction chain not exist, chainId=%{public}d", chainId);
            chainStagingRules_.erase(staging);
            return chainRet;
        }
    }
    std::vector<sptr<NetFirewallRule>> stagedRules = staging->second;
    std::vector<int32_t> stagedRuleIds;
    std::vector<sptr<NetFirewallRule>> insertedRules;
    int32_t ret = CommitStagedRulesToDb(stagedRules, stagedRuleIds, insertedRules, chainId, callerAppId);
    if (ret != FIREWALL_OK) {
        return ret;
    }
    ret = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    if (ret == FIREWALL_SUCCESS) {
        chainStagingRules_.erase(staging);
        return ret;
    }
    RollbackCommittedChainOnDistributeFailure(stagedRules, stagedRuleIds, insertedRules,
        std::make_pair(chainId, callerAppId));
    return ret;
}

int32_t NetFirewallRuleManager::CommitStagedRulesToDb(const std::vector<sptr<NetFirewallRule>> &stagedRules,
    std::vector<int32_t> &stagedRuleIds, std::vector<sptr<NetFirewallRule>> &insertedRules,
    int32_t chainId, int32_t callerAppId)
{
    auto &dbHelper = NetFirewallDbHelper::GetInstance();
    stagedRuleIds.reserve(stagedRules.size());
    for (const auto &rule : stagedRules) {
        stagedRuleIds.push_back(rule ? rule->ruleId : 0);
    }
    auto rollback = [&]() {
        (void)dbHelper.RollBackTransaction();
        for (const auto &inserted : insertedRules) {
            allUserRule_--;
            UpdateUserRuleSize(inserted->userId, false);
            inserted->ruleId = 0;
        }
        chainStagingRules_.erase(std::make_pair(chainId, callerAppId));
    };
    int32_t ret = dbHelper.BeginTransaction();
    if (ret != FIREWALL_OK) {
        chainStagingRules_.erase(std::make_pair(chainId, callerAppId));
        return FIREWALL_ERR_INTERNAL;
    }
    ret = InsertStagedRules(stagedRules, insertedRules);
    if (ret != FIREWALL_OK) {
        rollback();
        return ret;
    }
    ret = dbHelper.CommitTransaction();
    if (ret != FIREWALL_OK) {
        rollback();
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_OK;
}

bool NetFirewallRuleManager::DeleteCommittedChainRules(const std::vector<sptr<NetFirewallRule>> &insertedRules)
{
    auto &dbHelper = NetFirewallDbHelper::GetInstance();
    if (dbHelper.BeginTransaction() != FIREWALL_OK) {
        return false;
    }
    bool allDeleted = true;
    for (const auto &inserted : insertedRules) {
        if (dbHelper.DeleteFirewallRuleRecord(inserted->userId, inserted->ruleId) != FIREWALL_OK) {
            allDeleted = false;
            break;
        }
    }
    if (!allDeleted) {
        (void)dbHelper.RollBackTransaction();
        return false;
    }
    // CommitTransaction releases transactionLock_ even when commit fails.
    return dbHelper.CommitTransaction() == FIREWALL_OK;
}

void NetFirewallRuleManager::RollbackCommittedChainOnDistributeFailure(
    const std::vector<sptr<NetFirewallRule>> &stagedRules,
    const std::vector<int32_t> &stagedRuleIds,
    const std::vector<sptr<NetFirewallRule>> &insertedRules,
    const std::pair<int32_t, int32_t> &stagingKey)
{
    // DistributeRulesToNative recorded the failed push result before this call; capture it
    // before the best-effort resync overwrites the dump state.
    int32_t pushRet = static_cast<int32_t>(lastRulePushResult_.load());
    uint64_t lastSetRuleSecond = currentSetRuleSecond_.load();
    bool dbRestored = DeleteCommittedChainRules(insertedRules);
    if (dbRestored) {
        for (const auto &inserted : insertedRules) {
            allUserRule_--;
            UpdateUserRuleSize(inserted->userId, false);
        }
        for (size_t i = 0; i < stagedRules.size(); ++i) {
            if (stagedRules[i] != nullptr) {
                stagedRules[i]->ruleId = stagedRuleIds[i];
            }
        }
    } else {
        // DB compensation failed and the committed rules remain persisted: keep counters and
        // committed ruleIds aligned with DB, and finish the transaction to avoid retrying
        // duplicate inserts from staging.
        chainStagingRules_.erase(stagingKey);
    }
    // Best-effort resync BPF from the current DB state; keep original push dump state and return code.
    (void)DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    currentSetRuleSecond_.store(lastSetRuleSecond);
    lastRulePushResult_.store(pushRet);
    if (dbRestored) {
        NETMGR_EXT_LOG_E("CommitChainTransaction push native failed: %{public}d, compensated db", pushRet);
    } else {
        NETMGR_EXT_LOG_E(
            "CommitChainTransaction push native failed: %{public}d, compensate db failed, chainId=%{public}d",
            pushRet, stagingKey.first);
    }
}

int32_t NetFirewallRuleManager::AbortChainTransaction(int32_t chainId, int32_t callerAppId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    auto staging = chainStagingRules_.find(std::make_pair(chainId, callerAppId));
    if (staging == chainStagingRules_.end()) {
        NETMGR_EXT_LOG_W("AbortChainTransaction no active transaction, chainId=%{public}d caller=%{public}d",
            chainId, callerAppId);
        return FIREWALL_ERR_NO_CHAIN_TRANSACTION;
    }
    chainStagingRules_.erase(staging);
    NETMGR_EXT_LOG_I("AbortChainTransaction success, chainId=%{public}d", chainId);
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::CheckUserExist(const int32_t userId)
{
    AccountSA::OsAccountInfo accountInfo;
    if (AccountSA::OsAccountManager::QueryOsAccountById(userId, accountInfo) != ERR_OK) {
        NETMGR_EXT_LOG_E("QueryOsAccountById error, userId: %{public}d.", userId);
        return FIREWALL_ERR_NO_USER;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::CheckRuleExist(const int32_t ruleId, NetFirewallRule &oldRule)
{
    bool isExist = NetFirewallDbHelper::GetInstance().IsFirewallRuleExist(ruleId, oldRule);
    if (!isExist) {
        NETMGR_EXT_LOG_E("Query ruleId: %{public}d is not exist.", ruleId);
        return FIREWALL_ERR_NO_RULE;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::GetAllRuleConstraint(const int32_t userId)
{
    int64_t rowCount = 0;
    if (allUserRule_ <= 0) {
        NetFirewallDbHelper::GetInstance().QueryFirewallRuleAllCount(rowCount);
        allUserRule_ = rowCount;
    }
    if (!userRuleSize_.count(userId)) {
        rowCount = 0;
        NetFirewallDbHelper::GetInstance().QueryFirewallRuleByUserIdCount(userId, rowCount);
        userRuleSize_.insert({ userId, rowCount });
    }
    allUserDomain_ = NetFirewallDbHelper::GetInstance().QueryFirewallRuleAllDomainCount();
    NETMGR_EXT_LOG_I(
        "GetAllRuleConstraint userId=%{public}d rowCount=%{public}d allUserRule=%{public}d allUserDomain=%{public}d",
        userId, static_cast<int32_t>(userRuleSize_.at(userId)), static_cast<int32_t>(allUserRule_), allUserDomain_);
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallRuleManager::CheckRuleConstraint(const sptr<NetFirewallRule> &rule)
{
    if (rule->chainId > 0) {
        NetFirewallChainInfo chain;
        int32_t chainRet = CheckFirewallChainExist(rule->chainId, chain);
        if (chainRet != FIREWALL_SUCCESS) {
            NETMGR_EXT_LOG_E("CheckRuleConstraint chain check failed: %{public}d", chainRet);
            return chainRet;
        }
    }
    int32_t ret = CheckUserExist(rule->userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    int32_t userId = rule->userId;
    GetAllRuleConstraint(userId);
    if (userRuleSize_.at(userId) < maxDefaultRuleSize_) {
        NETMGR_EXT_LOG_I("current user db size is not max than default rule size, ignore check.");
        return FIREWALL_SUCCESS;
    }

    if (allUserRule_ + 1 > FIREWALL_ALL_USER_MAX_RULE || userRuleSize_.at(userId) + 1 > FIREWALL_USER_MAX_RULE) {
        NETMGR_EXT_LOG_E("check rule constraint error, rule is large.");
        return FIREWALL_ERR_EXCEED_MAX_RULE;
    }
    int32_t domainsCount = NetFirewallDbHelper::GetInstance().QueryFirewallRuleDomainByUserIdCount(userId);
    int32_t size = static_cast<int32_t>(rule->domains.size());
    if (domainsCount + size > FIREWALL_SINGLE_USER_MAX_DOMAIN) {
        return FIREWALL_ERR_EXCEED_MAX_DOMAIN;
    }
    domainsCount = NetFirewallDbHelper::GetInstance().QueryFirewallRuleAllFuzzyDomainCount();
    int32_t fuzzySize = std::count_if(rule->domains.begin(), rule->domains.end(), [](const auto &domain) {
        return domain.isWildcard;
    });
    if (allUserDomain_ + size > FIREWALL_ALL_USER_MAX_DOMAIN ||
        domainsCount + fuzzySize > FIREWALL_ALL_USER_MAX_FUZZY_DOMAIN) {
        NETMGR_EXT_LOG_E(
            "check rule constraint domain number is more than max, all domain=%{public}d all fuzzy=%{public}d",
            allUserDomain_, static_cast<int32_t>(domainsCount));
        return FIREWALL_ERR_EXCEED_ALL_MAX_DOMAIN;
    }
    // DNS rule check duplicate
    if (NetFirewallDbHelper::GetInstance().IsDnsRuleExist(rule)) {
        NETMGR_EXT_LOG_E("check rule constraint, the dns rule is exist");
        return FIREWALL_ERR_DNS_RULE_DUPLICATION;
    }
    return FIREWALL_SUCCESS;
}

bool NetFirewallRuleManager::CheckAccountExist(int32_t userId)
{
    AccountSA::OsAccountInfo accountInfo;
    if (AccountSA::OsAccountManager::QueryOsAccountById(userId, accountInfo) != ERR_OK) {
        NETMGR_EXT_LOG_E("QueryOsAccountById error, userId: %{public}d.", userId);
        return false;
    }

    if (accountInfo.GetType() == AccountSA::OsAccountType::GUEST) {
        NETMGR_EXT_LOG_W("The guest account.");
        return false;
    }
    return true;
}

bool NetFirewallRuleManager::ExtractIpRules(const std::vector<NetFirewallRule> &rules,
    std::vector<sptr<NetFirewallIpRule>> &ipRules)
{
    if (rules.empty()) {
        return false;
    }
    for (const auto &rule : rules) {
        if (!NetFirewallPolicyManager::GetInstance().GetNetFirewallStatus(rule.userId)) {
            continue;
        }
        if (rule.ruleType != NetFirewallRuleType::RULE_IP) {
            continue;
        }
        sptr<NetFirewallIpRule> ipRule = new (std::nothrow) NetFirewallIpRule();
        if (ipRule == nullptr) {
            NETMGR_EXT_LOG_E("ExtractIpRules ipRule is null");
            return false;
        }
        ipRule->userId = rule.userId;
        ipRule->ruleDirection = rule.ruleDirection;
        ipRule->ruleAction = rule.ruleAction;
        ipRule->appUid = rule.appUid;
        ipRule->localIps = rule.localIps;
        ipRule->remoteIps = rule.remoteIps;
        ipRule->protocol = rule.protocol;
        ipRule->localPorts = rule.localPorts;
        ipRule->remotePorts = rule.remotePorts;
        ipRule->interface = rule.interface;
        ipRule->chainId = rule.chainId;
        ipRule->priority = rule.priority;
        ipRule->isLogEnabled = rule.isLogEnabled;
        ipRule->ownerAppId = rule.ownerAppId;
        ipRule->ruleId = rule.ruleId;
        ipRules.emplace_back(std::move(ipRule));
    }
    return ipRules.size() > 0;
}

bool NetFirewallRuleManager::ExtractDomainRules(const std::vector<NetFirewallRule> &rules,
    std::vector<sptr<NetFirewallDomainRule>> &domainRules)
{
    if (rules.empty()) {
        return false;
    }
    for (const auto &rule : rules) {
        if (!NetFirewallPolicyManager::GetInstance().GetNetFirewallStatus(rule.userId)) {
            continue;
        }
        if (rule.ruleType != NetFirewallRuleType::RULE_DOMAIN) {
            continue;
        }
        sptr<NetFirewallDomainRule> domainRule = new (std::nothrow) NetFirewallDomainRule();
        if (domainRule == nullptr) {
            NETMGR_EXT_LOG_E("ExtractDomainRules domainRule is null");
            return false;
        }
        domainRule->userId = rule.userId;
        domainRule->appUid = rule.appUid;
        domainRule->ruleAction = rule.ruleAction;
        domainRule->domains = rule.domains;
        domainRules.emplace_back(std::move(domainRule));
    }
    return domainRules.size() > 0;
}

bool NetFirewallRuleManager::ExtractDnsRules(const std::vector<NetFirewallRule> &rules,
    std::vector<sptr<NetFirewallDnsRule>> &dnsRules)
{
    if (rules.empty()) {
        return false;
    }
    for (const auto &rule : rules) {
        if (!NetFirewallPolicyManager::GetInstance().GetNetFirewallStatus(rule.userId)) {
            continue;
        }
        if (rule.ruleType != NetFirewallRuleType::RULE_DNS) {
            continue;
        }
        sptr<NetFirewallDnsRule> dnsRule = new (std::nothrow) NetFirewallDnsRule();
        if (dnsRule == nullptr) {
            NETMGR_EXT_LOG_E("ExtractDnsRules dnsRule is null");
            return false;
        }
        dnsRule->userId = rule.userId;
        dnsRule->appUid = rule.appUid;
        dnsRule->primaryDns = rule.dns.primaryDns;
        dnsRule->standbyDns = rule.dns.standbyDns;
        dnsRules.emplace_back(std::move(dnsRule));
    }
    return dnsRules.size() > 0;
}

int32_t NetFirewallRuleManager::HandleIpTypeForDistributeRules(std::vector<NetFirewallRule> &rules)
{
    std::vector<sptr<NetFirewallIpRule>> ipRules;
    if (ExtractIpRules(rules, ipRules)) {
        return NetFirewallRuleNativeHelper::GetInstance().SetFirewallIpRules(ipRules);
    }
    return NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_IP);
}

int32_t NetFirewallRuleManager::HandleDnsTypeForDistributeRules(std::vector<NetFirewallRule> &rules)
{
    std::vector<sptr<NetFirewallDnsRule>> dnsRules;
    if (ExtractDnsRules(rules, dnsRules)) {
        return NetFirewallRuleNativeHelper::GetInstance().SetFirewallDnsRules(dnsRules);
    }
    return NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_DNS);
}

int32_t NetFirewallRuleManager::HandleDomainTypeForDistributeRules(std::vector<NetFirewallRule> &rules)
{
    std::vector<sptr<NetFirewallDomainRule>> domainRules;
    int32_t ret = NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_DOMAIN);
    if (ret != FIREWALL_SUCCESS || !ExtractDomainRules(rules, domainRules)) {
        return ret;
    }
    return NetFirewallRuleNativeHelper::GetInstance().SetFirewallDomainRules(domainRules);
}

int32_t NetFirewallRuleManager::GetCurrentAccountId()
{
    std::vector<int32_t> accountIds;
    auto ret = AccountSA::OsAccountManager::QueryActiveOsAccountIds(accountIds);
    if (ret != ERR_OK || accountIds.empty()) {
        NETMGR_EXT_LOG_E("query active user failed errCode=%{public}d", ret);
        return FIREWALL_ERR_INTERNAL;
    }
    return accountIds.front();
}

int32_t NetFirewallRuleManager::OpenOrCloseNativeFirewall(bool isOpen)
{
    std::lock_guard<std::shared_mutex> locker(setFirewallRuleMutex_);
    NETMGR_EXT_LOG_I("OpenOrCloseNativeFirewall: isOpen=%{public}d", isOpen);
    NetmanagerHiTrace::NetmanagerStartSyncTrace("OpenOrCloseNativeFirewall");
    if (!isOpen) {
        NETMGR_EXT_LOG_I("OpenOrCloseNativeFirewall: firewall disabled");
        int32_t ret = NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_ALL);
        SetNetFirewallDumpMessage(ret);
        NetmanagerHiTrace::NetmanagerFinishSyncTrace("OpenOrCloseNativeFirewall");
        return ret;
    }
    NetFirewallPolicyManager::GetInstance().InitNetfirewallPolicy();
    int32_t ret = DistributeRulesToNative(NetFirewallRuleType::RULE_ALL);
    SetNetFirewallDumpMessage(ret);
    NetmanagerHiTrace::NetmanagerFinishSyncTrace("OpenOrCloseNativeFirewall");
    return ret;
}

int32_t NetFirewallRuleManager::DistributeRulesToNative(NetFirewallRuleType type)
{
    NETMGR_EXT_LOG_I("DistributeRulesToNative: type=%{public}d", (int)type);
    NetmanagerHiTrace::NetmanagerStartSyncTrace("DistributeRulesToNative");
    if (!NetFirewallPolicyManager::GetInstance().IsFirewallOpen()) {
        NETMGR_EXT_LOG_I("DistributeRulesToNative: firewall disabled");
        int32_t ret = NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_ALL);
        SetNetFirewallDumpMessage(ret);
        NetmanagerHiTrace::NetmanagerFinishSyncTrace("DistributeRulesToNative");
        return ret;
    }

    int32_t ret = DistributeChainConfigsToNative();
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DistributeRulesToNative: distribute chain configs failed: %{public}d", ret);
        NetmanagerHiTrace::NetmanagerFinishSyncTrace("DistributeRulesToNative");
        SetNetFirewallDumpMessage(ret);
        return ret;
    }
    ret = SetRulesToNativeByType(type);
    NetmanagerHiTrace::NetmanagerFinishSyncTrace("DistributeRulesToNative");
    SetNetFirewallDumpMessage(ret);
    return ret;
}

int32_t NetFirewallRuleManager::SetRulesToNativeByType(const NetFirewallRuleType type)
{
    int32_t ret = FIREWALL_SUCCESS;
    std::vector<NetFirewallRule> rules;
    ret = GetEnabledNetFirewallRules(rules, type);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    switch (type) {
        case NetFirewallRuleType::RULE_IP:
            ret = HandleIpTypeForDistributeRules(rules);
            break;
        case NetFirewallRuleType::RULE_DNS:
            ret = HandleDnsTypeForDistributeRules(rules);
            break;
        case NetFirewallRuleType::RULE_DOMAIN:
            ret = HandleDomainTypeForDistributeRules(rules);
            break;
        case NetFirewallRuleType::RULE_ALL: {
            NetFirewallRuleNativeHelper::GetInstance().ClearFirewallRules(NetFirewallRuleType::RULE_ALL);
            // set default action to bpf map
            NetFirewallPolicyManager::GetInstance().InitNetfirewallPolicy();
            if (!rules.empty()) {
                ret = HandleIpTypeForDistributeRules(rules);
                ret += HandleDnsTypeForDistributeRules(rules);
                ret += HandleDomainTypeForDistributeRules(rules);
            }
            ret += DistributeChainConfigsToNative();
            break;
        }
        default:
            break;
    }
    return ret;
}

void NetFirewallRuleManager::UpdateUserRuleSize(const int32_t userId, bool isInc)
{
    if (!userRuleSize_.count(userId)) {
        return;
    }
    int64_t old = userRuleSize_.at(userId);
    userRuleSize_.at(userId) = isInc ? (old + 1) : (old - 1);
}

void NetFirewallRuleManager::DeleteUserRuleSize(const int32_t userId)
{
    if (!userRuleSize_.empty() && userRuleSize_.count(userId)) {
        userRuleSize_.erase(userId);
    }
}

void NetFirewallRuleManager::SetNetFirewallDumpMessage(const int32_t result)
{
    if (result == FIREWALL_SUCCESS) {
        currentSetRuleSecond_ = GetCurrentMilliseconds();
    }
    lastRulePushResult_ = result;
}

uint64_t NetFirewallRuleManager::GetCurrentSetRuleSecond()
{
    return currentSetRuleSecond_;
}

int64_t NetFirewallRuleManager::GetLastRulePushResult()
{
    return lastRulePushResult_;
}
} // namespace NetManagerStandard
} // namespace OHOS
