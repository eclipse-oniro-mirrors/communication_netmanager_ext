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

#ifndef NET_FIREWALL_RULES_MANAGER_H
#define NET_FIREWALL_RULES_MANAGER_H

#include <map>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
class NetFirewallRuleManager {
public:
    static NetFirewallRuleManager &GetInstance();
    NetFirewallRuleManager();
    ~NetFirewallRuleManager();

    /**
     * Add firewall rules
     *
     * @param rule Firewall rules
     * @param ruleId Rule id pre-allocated by the service, used as the database primary key
     * @return Returns 0 success. Otherwise fail
     */
    int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &ruleId);

    /**
     * Modify firewall rules
     *
     * @param rule Firewall rules
     * @param callerAppId AppId(uid) of the caller; FIREWALL_OWNER_APP_ID_NONE means an internal call
     * @param isSystemOrMdm True when the caller is a system app or holds MANAGE_EDM_POLICY
     * @return Returns 0 success. Otherwise fail
     */
    int32_t UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule,
        int32_t callerAppId = FIREWALL_OWNER_APP_ID_NONE, bool isSystemOrMdm = true);

    /**
     * Delete firewall rules
     *
     * @param userId User ID
     * @param ruleId Rule ID
     * @param callerAppId AppId(uid) of the caller; FIREWALL_OWNER_APP_ID_NONE means an internal call
     * @param isSystemOrMdm True when the caller is a system app or holds MANAGE_EDM_POLICY
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId,
        int32_t callerAppId = FIREWALL_OWNER_APP_ID_NONE, bool isSystemOrMdm = true);

    /**
     * Get all firewall rules
     *
     * @param userId User ID
     * @param requestParam Paging in parameter information
     * @param info Paging data information
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info);

    /**
     * Get the rules of the specified chain, filtered by the caller's ownership
     *
     * @param chainId Chain ID, 0 is the default chain, a negative value is rejected
     * @param requestParam Paging in parameter information
     * @param info Paging data information, totalPage is calculated from the filtered rules and
     *        is set to 1 when no rule matches
     * @param ownerAppId Owner filter requested by the caller, overwritten by callerAppId when the
     *        caller can not query all rules; FIREWALL_OWNER_QUERY_ALL means no filter
     * @param callerAppId AppId(uid) of the caller, used for the ownership check
     * @param isSystemOrMdm True when the caller is a system app or holds MANAGE_EDM_POLICY
     * @return Returns 0 success; FIREWALL_ERR_INVALID_PARAMETER if chainId is negative or ownerAppId
     *         is negative and not FIREWALL_OWNER_QUERY_ALL, FIREWALL_ERR_CHAIN_NOT_EXIST if the chain
     *         does not exist, FIREWALL_ERR_INTERNAL if an argument is null or the query fails
     */
    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId, int32_t callerAppId, bool isSystemOrMdm);

    /**
     * Get information about the specified rule ID
     *
     * @param ruleId Rule ID
     * @param rule Return to firewall rules
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule);

    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t creatorAppId, int32_t &chainId);

    int32_t DeleteNetFirewallChain(int32_t chainId);

    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain);

    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains);

    int32_t CheckRuleChainPermission(const sptr<NetFirewallRule> &rule, int32_t callerAppId);

    int32_t BeginChainTransaction(int32_t chainId, int32_t callerAppId);

    int32_t AddChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t callerAppId, int32_t &ruleId);

    int32_t CommitChainTransaction(int32_t chainId, int32_t callerAppId);

    int32_t AbortChainTransaction(int32_t chainId, int32_t callerAppId);

    int32_t DeleteNetFirewallRuleByUserId(const int32_t userId);

    int32_t DeleteNetFirewallRuleByAppId(const int32_t appUid);

    int32_t GetEnabledNetFirewallRules(std::vector<NetFirewallRule> &ruleList,
        NetFirewallRuleType type = NetFirewallRuleType::RULE_ALL);

    int32_t AddDefaultNetFirewallRule(int32_t userId);

    void DeleteUserRuleSize(const int32_t userId);

    int32_t OpenOrCloseNativeFirewall(bool isOpen);

    uint64_t GetCurrentSetRuleSecond();

    int64_t GetLastRulePushResult();

private:
    int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, bool isNotify, int32_t &ruleId);

    int32_t CheckUserExist(const int32_t userId);

    int32_t CheckRuleExist(const int32_t ruleId, NetFirewallRule &oldRule);

    int32_t CheckRuleOperationPermission(const NetFirewallRule &rule, int32_t callerAppId, bool isSystemOrMdm);

    int32_t CheckUpdateRulePermission(const sptr<NetFirewallRule> &rule,
        int32_t callerAppId, bool isSystemOrMdm, NetFirewallRule &oldRule);

    int32_t GetAllRuleConstraint(const int32_t userId);

    int32_t CheckRuleConstraint(const sptr<NetFirewallRule> &rule);

    int32_t CheckChainConstraint(const NetFirewallChainConfig &chain);

    int32_t GetChainsInternal(std::vector<sptr<NetFirewallChainInfo>> &chains);

    int32_t GetNextChainId(const std::vector<sptr<NetFirewallChainInfo>> &chains);

    int32_t DistributeChainConfigsToNative();

    int64_t GetStagingRuleCount() const;

    int32_t InsertStagedRules(const std::vector<sptr<NetFirewallRule>> &stagedRules,
        std::vector<sptr<NetFirewallRule>> &insertedRules);

    int32_t CommitStagedRulesToDb(const std::vector<sptr<NetFirewallRule>> &stagedRules,
        std::vector<int32_t> &stagedRuleIds, std::vector<sptr<NetFirewallRule>> &insertedRules,
        int32_t chainId, int32_t callerAppId);

    bool DeleteCommittedChainRules(const std::vector<sptr<NetFirewallRule>> &insertedRules);

    void RollbackCommittedChainOnDistributeFailure(const std::vector<sptr<NetFirewallRule>> &stagedRules,
        const std::vector<int32_t> &stagedRuleIds, const std::vector<sptr<NetFirewallRule>> &insertedRules,
        const std::pair<int32_t, int32_t> &stagingKey);

    bool CheckAccountExist(int32_t userId);

    bool ExtractIpRules(const std::vector<NetFirewallRule> &rules, std::vector<sptr<NetFirewallIpRule>> &ipRules);

    bool ExtractDomainRules(const std::vector<NetFirewallRule> &rules,
        std::vector<sptr<NetFirewallDomainRule>> &domainRules);

    bool ExtractDnsRules(const std::vector<NetFirewallRule> &rules, std::vector<sptr<NetFirewallDnsRule>> &dnsRules);

    int32_t HandleIpTypeForDistributeRules(std::vector<NetFirewallRule> &rules);

    int32_t HandleDnsTypeForDistributeRules(std::vector<NetFirewallRule> &rules);

    int32_t HandleDomainTypeForDistributeRules(std::vector<NetFirewallRule> &rules);

    int32_t GetCurrentAccountId();

    int32_t SetRulesToNativeByType(const NetFirewallRuleType type);

    int32_t DistributeRulesToNative(NetFirewallRuleType type = NetFirewallRuleType::RULE_ALL);

    void SetNetFirewallDumpMessage(const int32_t result);

    void UpdateUserRuleSize(const int32_t userId, bool isInc);

    int32_t AllocateRuleId();

private:
    std::atomic<int64_t> allUserRule_ = 0;
    int32_t allUserDomain_ = 0;
    int64_t maxDefaultRuleSize_ = 0;
    std::shared_mutex setFirewallRuleMutex_;
    std::map<int32_t, int64_t> userRuleSize_;
    // keyed by (chainId, callerAppId)
    std::map<std::pair<int32_t, int32_t>, std::vector<sptr<NetFirewallRule>>> chainStagingRules_;
    std::atomic<uint64_t> currentSetRuleSecond_ = 0;
    std::atomic<int64_t> lastRulePushResult_ = -1;
    int32_t nextRuleId_ = 0;
    int32_t ruleIdBound_ = 0;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_RULES_MANAGER_H */
