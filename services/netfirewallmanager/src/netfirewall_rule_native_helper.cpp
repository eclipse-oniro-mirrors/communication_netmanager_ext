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

#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netmanager_base_common_utils.h"
#include "netmgr_ext_log_wrapper.h"
#include "netfirewall_rule_native_helper.h"
#include "netsys_controller.h"

namespace OHOS {
namespace NetManagerStandard {
NetFirewallRuleNativeHelper &NetFirewallRuleNativeHelper::GetInstance()
{
    static NetFirewallRuleNativeHelper instance;
    return instance;
}

NetFirewallRuleNativeHelper::NetFirewallRuleNativeHelper()
{
    NETMGR_EXT_LOG_I("NetFirewallRuleNativeHelper()");
}

NetFirewallRuleNativeHelper::~NetFirewallRuleNativeHelper()
{
    NETMGR_EXT_LOG_I("~NetFirewallRuleNativeHelper()");
}

/**
 * Set firewall default action
 *
 * @param userId user id
 * @param inDefault  Default action of NetFirewallRuleDirection:RULE_IN
 * @param outDefault Default action of NetFirewallRuleDirection:RULE_OUT
 * @return 0 if success or -1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::SetFirewallDefaultAction(int32_t userId, FirewallRuleAction inDefault,
    FirewallRuleAction outDefault)
{
    std::lock_guard<std::mutex> locker(callNetSysController_);
    return NetsysController::GetInstance().SetFirewallDefaultAction(userId, inDefault, outDefault);
}

/**
 * Clear firewall rules by type
 *
 * @param type ip, dns, domain, all
 * @return 0 if success or -1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::ClearFirewallRules(NetFirewallRuleType type)
{
    std::lock_guard<std::mutex> locker(callNetSysController_);
    int32_t ret = NetsysController::GetInstance().ClearFirewallRules(type);
    if (ret == FIREWALL_SUCCESS && (type == NetFirewallRuleType::RULE_IP ||
        type == NetFirewallRuleType::RULE_ALL)) {
        // Late events carrying old bits must be treated as stale after a clear.
        ClearBitToRuleTable();
    }
    return ret;
}

/**
 * Set firewall rules to bpf maps
 *
 * @param ruleList list of NetFirewallIpRule
 * @return 0 if success or -1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::SetFirewallIpRules(const std::vector<sptr<NetFirewallIpRule>> &ruleList)
{
    std::vector<sptr<NetFirewallBaseRule>> rules;
    rules.assign(ruleList.begin(), ruleList.end());
    int32_t ret = SetFirewallRulesInner(NetFirewallRuleType::RULE_IP, rules, FIREWALL_IPC_IP_RULE_PAGE_SIZE);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    return BuildBitToRuleTable(ruleList);
}

/**
 * Set the Firewall DNS rules
 *
 * @param ruleList firewall rules
 * @return 0 if success or-1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::SetFirewallDnsRules(const std::vector<sptr<NetFirewallDnsRule>> &ruleList)
{
    std::vector<sptr<NetFirewallBaseRule>> rules;
    rules.assign(ruleList.begin(), ruleList.end());
    return SetFirewallRulesInner(NetFirewallRuleType::RULE_DNS, rules, FIREWALL_RULE_SIZE_MAX);
}

/**
 * Set the Firewall domain rules
 *
 * @param  ruleList firewall rules
 * @return 0 if success or-1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::SetFirewallDomainRules(const std::vector<sptr<NetFirewallDomainRule>> &ruleList)
{
    std::vector<sptr<NetFirewallBaseRule>> rules;
    rules.assign(ruleList.begin(), ruleList.end());
    return SetFirewallRulesInner(NetFirewallRuleType::RULE_DOMAIN, rules, FIREWALL_IPC_DOMAIN_RULE_PAGE_SIZE);
}

int32_t NetFirewallRuleNativeHelper::SetFirewallChainConfigs(const std::vector<NetFirewallChainConfig> &chainList)
{
    NETMGR_EXT_LOG_I("SetFirewallChainConfigs: chainSize=%{public}zu", chainList.size());
    int32_t ret = FIREWALL_SUCCESS;
    {
        std::lock_guard<std::mutex> locker(callNetSysController_);
        ret = NetsysController::GetInstance().SetFirewallChainConfig(chainList);
    }
    if (ret == FIREWALL_SUCCESS) {
        std::unique_lock<std::shared_mutex> bitLocker(bitTableMutex_);
        chainConfigs_ = chainList;
    }
    return ret;
}

int32_t NetFirewallRuleNativeHelper::BuildBitToRuleTable(const std::vector<sptr<NetFirewallIpRule>> &ruleList)
{
    std::vector<sptr<NetFirewallIpRule>> validRules;
    validRules.reserve(ruleList.size());
    for (const auto &rule : ruleList) {
        if (rule != nullptr) {
            validRules.emplace_back(rule);
        }
    }
    std::vector<NetFirewallChainConfig> chainConfigs;
    {
        std::shared_lock<std::shared_mutex> locker(bitTableMutex_);
        chainConfigs = chainConfigs_;
    }
    SortNetFirewallIpRulesByBitContract(validRules, chainConfigs);
    std::vector<NetFirewallRuleBitRef> bitToRule;
    std::vector<bool> logEnabledBits;
    bitToRule.reserve(validRules.size() + 1);
    logEnabledBits.reserve(validRules.size() + 1);
    bitToRule.emplace_back();
    logEnabledBits.emplace_back(false);
    for (const auto &rule : validRules) {
        NetFirewallRuleBitRef ref;
        ref.ruleId = rule->ruleId;
        ref.chainId = rule->chainId;
        ref.ownerAppId = rule->ownerAppId;
        bitToRule.emplace_back(ref);
        logEnabledBits.emplace_back(rule->isLogEnabled);
    }
    {
        std::unique_lock<std::shared_mutex> locker(bitTableMutex_);
        bitToRule_.swap(bitToRule);
        logEnabledBits_.swap(logEnabledBits);
    }
    NETMGR_EXT_LOG_I("BuildBitToRuleTable: bitCount=%{public}zu", validRules.size());
    return FIREWALL_SUCCESS;
}

void NetFirewallRuleNativeHelper::ClearBitToRuleTable()
{
    std::unique_lock<std::shared_mutex> locker(bitTableMutex_);
    bitToRule_.clear();
    logEnabledBits_.clear();
}

bool NetFirewallRuleNativeHelper::GetRuleByBit(uint32_t bit, NetFirewallRuleBitRef &ref)
{
    if (bit == MATCHED_BIT_NONE) {
        return false;
    }
    std::shared_lock<std::shared_mutex> locker(bitTableMutex_);
    if (bit >= bitToRule_.size()) {
        return false;
    }
    ref = bitToRule_[bit];
    return true;
}

bool NetFirewallRuleNativeHelper::IsRuleLogEnabledByBit(uint32_t bit)
{
    if (bit == MATCHED_BIT_NONE) {
        // Default-policy events do not have a rule-level log switch.
        return true;
    }
    std::shared_lock<std::shared_mutex> locker(bitTableMutex_);
    if (bit >= logEnabledBits_.size()) {
        return false;
    }
    return logEnabledBits_[bit];
}

int32_t NetFirewallRuleNativeHelper::SetFirewallRulesInner(NetFirewallRuleType type,
    const std::vector<sptr<NetFirewallBaseRule>> &ruleList, uint32_t pageSize)
{
    NETMGR_EXT_LOG_I("SetFirewallRulesInner: type=%{public}d ruleSize=%{public}zu pageSize=%{public}d", type,
        ruleList.size(), pageSize);
    std::lock_guard<std::mutex> locker(callNetSysController_);
    return NetsysController::GetInstance().SetFirewallRules(type, ruleList, true);
}

/**
 * Set the Firewall current user id
 *
 * @param  userId firewall user id
 * @return 0 if success or-1 if an error occurred
 */
int32_t NetFirewallRuleNativeHelper::SetCurrentUserId(int32_t userId)
{
    std::lock_guard<std::mutex> locker(callNetSysController_);
    return NetsysController::GetInstance().SetFirewallCurrentUserId(userId);
}
} // namespace NetManagerStandard
} // namespace OHOS
