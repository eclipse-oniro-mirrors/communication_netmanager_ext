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

#ifndef NET_FIREWALL_RULE_NATIVE_HELPER_H
#define NET_FIREWALL_RULE_NATIVE_HELPER_H

#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr uint32_t MATCHED_BIT_NONE = 0xFFFFFFFFu;

struct NetFirewallRuleBitRef {
    int32_t ruleId = 0;
    int32_t chainId = 0;
    int32_t ownerAppId = FIREWALL_OWNER_APP_ID_NONE;
};

class NetFirewallRuleNativeHelper {
public:
    static NetFirewallRuleNativeHelper &GetInstance();
    NetFirewallRuleNativeHelper();
    ~NetFirewallRuleNativeHelper();

    /**
     * Set firewall rules to bpf maps
     *
     * @param ruleList list of NetFirewallIpRule
     * @return 0 if success or -1 if an error occurred
     */
    int32_t SetFirewallIpRules(const std::vector<sptr<NetFirewallIpRule>> &ruleList);

    /**
     * Set firewall default action
     *
     * @param userId user id
     * @param inDefault  Default action of NetFirewallRuleDirection:RULE_IN
     * @param outDefault Default action of NetFirewallRuleDirection:RULE_OUT
     * @return 0 if success or -1 if an error occurred
     */
    int32_t SetFirewallDefaultAction(int32_t userId, FirewallRuleAction inDefault, FirewallRuleAction outDefault);

    /* *
     * Clear firewall rules by type
     *
     * @param type ip, dns, domain, all
     * @return 0 if success or -1 if an error occurred
     */
    int32_t ClearFirewallRules(NetFirewallRuleType type);

    /**
     * Set the Firewall DNS rules
     *
     * @param ruleList firewall rules
     * @return 0 if success or-1 if an error occurred
     */
    int32_t SetFirewallDnsRules(const std::vector<sptr<NetFirewallDnsRule>> &ruleList);

    /**
     * Set the Firewall domain rules
     *
     * @param  ruleList firewall rules
     * @return 0 if success or-1 if an error occurred
     */
    int32_t SetFirewallDomainRules(const std::vector<sptr<NetFirewallDomainRule>> &ruleList);

    /**
     * Set firewall chain configs to native
     *
     * @param chainList firewall chain configs
     * @return 0 if success or -1 if an error occurred
     */
    int32_t SetFirewallChainConfigs(const std::vector<NetFirewallChainConfig> &chainList);

    /**
     * Resolve a matched bit to the rule that owns it.
     *
     * @param bit Global bit position; MATCHED_BIT_NONE always returns false
     * @param ref Rule ownership information
     * @return true if the bit is valid and belongs to a rule; false for stale/unknown bits
     */
    bool GetRuleByBit(uint32_t bit, NetFirewallRuleBitRef &ref);

    /**
     * Check the rule-level log switch for a matched bit.
     * MATCHED_BIT_NONE is treated as enabled (default-policy event, no rule gate).
     *
     * @param bit Global bit position
     * @return true if the rule log switch is enabled
     */
    bool IsRuleLogEnabledByBit(uint32_t bit);

    /**
     * Set the Firewall current user id
     *
     * @param  userId firewall user id
     * @return 0 if success or-1 if an error occurred
     */
    int32_t SetCurrentUserId(int32_t userId);

private:
    int32_t SetFirewallRulesInner(NetFirewallRuleType type, const std::vector<sptr<NetFirewallBaseRule>> &ruleList,
                                  uint32_t pageSize);
    int32_t BuildBitToRuleTable(const std::vector<sptr<NetFirewallIpRule>> &ruleList);
    void ClearBitToRuleTable();

    std::mutex callNetSysController_;
    std::shared_mutex bitTableMutex_;
    std::vector<NetFirewallRuleBitRef> bitToRule_;
    std::vector<bool> logEnabledBits_;
    std::vector<NetFirewallChainConfig> chainConfigs_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_RULE_NATIVE_HELPER_H */
