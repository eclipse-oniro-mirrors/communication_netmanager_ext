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

#ifndef NET_FIREWALL_SERVICE_H
#define NET_FIREWALL_SERVICE_H

#include <mutex>
#include <string>

#include "os_account_manager.h"
#include "netfirewall_common.h"
#include "netfirewall_stub.h"
#include "singleton.h"
#include "system_ability.h"
#include "common_event_manager.h"
#include "common_event_subscriber.h"
#include "common_event_support.h"

#include "netfirewall_policy_manager.h"
#include "netfirewall_rule_manager.h"
#include "netfirewall_rule_native_helper.h"
#include "ffrt.h"
#include "nettrafficfilter_redirect_manager.h"
#include "nettrafficfilter_packetrule_manager.h"

namespace OHOS {
namespace NetManagerStandard {
using namespace OHOS::EventFwk;
class NetFirewallService : public SystemAbility,
    public NetFirewallStub,
    public std::enable_shared_from_this<NetFirewallService> {
    DECLARE_DELAYED_SINGLETON(NetFirewallService);
    DECLARE_SYSTEM_ABILITY(NetFirewallService)
    enum class ServiceRunningState {
        STATE_NOT_START,
        STATE_RUNNING
    };

    enum SpaceType {
        UNKNOWN = 0,
        PERSONAL = 1,
        ENTERPRISE = 2,
    };

public:
    void SubscribeCommonEvent();

    // Broadcast Listener
    class ReceiveMessage : public OHOS::EventFwk::CommonEventSubscriber {
    public:
        explicit ReceiveMessage(const EventFwk::CommonEventSubscribeInfo &subscriberInfo,
            std::shared_ptr<NetFirewallService> netfirewallService)
            : EventFwk::CommonEventSubscriber(subscriberInfo), netfirewallService_(netfirewallService) {};

        virtual void OnReceiveEvent(const EventFwk::CommonEventData &eventData) override;

    private:
        std::shared_ptr<NetFirewallService> netfirewallService_ = nullptr;
    };

    /* *
     * Turn on or off the firewall
     *
     * @param userId User id
     * @param status The firewall status to be set
     * @return Returns 0 success. Otherwise fail
     */
    int32_t SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status) override;
    // Watermark restore retry policy, shared with the unit tests so the bound cannot drift.
    static constexpr int64_t WATER_MARK_RESTORE_DELAY_TIME_US = 1000000L;
    static constexpr int32_t WATER_MARK_RESTORE_MAX_ATTEMPTS = 3;
    int32_t SetNetworkWaterMark(const int32_t mark) override;

    /**
     * Query firewall status
     *
     * @param userId User id
     * @param status Return to firewall status
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status) override;

    /**
     * Add firewall rules
     *
     * @param rule Firewall rules
     * @param ruleId Rule id genarated by database
     * @return Returns 0 success. Otherwise fail
     */
    int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &ruleId) override;

    /**
     * Modify firewall rules
     *
     * @param rule Firewall rules
     * @return Returns 0 success. Otherwise fail
     */
    int32_t UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule) override;

    /**
     * Delete firewall rules
     *
     * @param userId User ID
     * @param ruleId Rule ID
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId) override;

    /**
     * Get all firewall rules
     *
     * @param userId User ID
     * @param requestParam Paging in parameter information
     * @param info Paging data information
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info) override;

    /**
     * Get the rules of the specified chain
     *
     * @param chainId Chain ID, 0 is the default chain
     * @param requestParam Paging in parameter information
     * @param info Paging data information
     * @param ownerAppId Owner filter requested by the caller
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) override;

    /**
     * Get information about the specified rule ID
     *
     * @param userId User ID
     * @param ruleId Rule ID
     * @param rule Return to firewall rules
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule) override;

    /**
     * Create a firewall chain; the default chain(chainId = 0) is synthesized and cannot be created.
     *
     * @param chain Chain configuration, chainId is ignored and assigned by the service
     * @param chainId Return the generated chain ID
     * @return Returns 0 success. Otherwise fail
     */
    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) override;

    /**
     * Delete a firewall chain; the default chain(chainId = 0) cannot be deleted.
     *
     * @param chainId Chain ID
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t DeleteNetFirewallChain(int32_t chainId) override;

    /**
     * Update a firewall chain's default actions, priority, owner and authorized app IDs.
     *
     * @param chainId Chain ID
     * @param chain Chain configuration to update
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) override;

    /**
     * Get all firewall chains, including the synthesized default chain.
     *
     * @param chains Return all chain information, including ruleCount and usageAppIds
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) override;

    /**
     * Begin a chain-level transaction and create the in-memory staging area for the chain.
     * The default chain(chainId = 0) is allowed; a duplicate transaction is rejected.
     *
     * @param chainId Chain ID whose rules will be staged
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t BeginNetFirewallChainTransaction(int32_t chainId) override;

    /**
     * Add a rule to the active chain transaction's staging area.
     * The rule is not written to the database and does not trigger a rebuild until commit.
     *
     * @param chainId Chain ID; overrides the chainId in the rule
     * @param rule Rule to stage; ownerAppId is forced by the service
     * @param ruleId Return the rule ID pre-allocated by the service
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t &ruleId) override;

    /**
     * Commit the active chain transaction: persist staged rules in one DB transaction and
     * trigger one full rebuild of native rules and chain configs.
     *
     * @param chainId Chain ID
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t CommitNetFirewallChainTransaction(int32_t chainId) override;

    /**
     * Abort the active chain transaction and discard all staged rules.
     * The database and native BPF maps remain unchanged.
     *
     * @param chainId Chain ID
     * @return Returns 0 success. Otherwise fail;
     */
    int32_t AbortNetFirewallChainTransaction(int32_t chainId) override;

    /**
     * Get all interception records
     *
     * @param userId User ID
     * @param requestParam Paging in parameter information
     * @param info Paging data information
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info) override;

    /**
     * Register callback for recevie intercept records
     *
     * @param callback register callback for recevie intercept records
     * @return Returns 0 success. Otherwise fail
     */
    int32_t RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override;

    /**
     * Unregister callback for recevie intercept records
     *
     * @param callback register callback for recevie intercept records
     * @return Returns 0 success. Otherwise fail
     *
     */
    int32_t UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override;

    /**
     * dump function
     *
     * @param fd File handle
     * @param args Input data
     * @return Returns 0 success. Otherwise fail
     */
    int32_t Dump(int32_t fd, const std::vector<std::u16string> &args) override;

    /**
     * Create traffic redirector
     */
    int32_t CreateRedirector(uint32_t groupId, uint32_t priority, std::string& redirectorId) override;

    /**
     * Destroy traffic redirector
     */
    int32_t DestroyRedirector(const std::string& redirectorId) override;

    /**
     * Add redirect rule to redirector
     */
    int32_t AddRedirectRule(const std::string& redirectorId,
                            const sptr<TrafficFilterRedirectRule> &rule) override;

    /**
     * Clear all rules from redirector
     */
    int32_t ClearRedirectRule(const std::string& redirectorId) override;

    /**
     * Global enable traffic filter
     */
    int32_t GlobalEnableTrafficFilter() override;

    /**
     * Global disable traffic filter
     */
    int32_t GlobalDisableTrafficFilter() override;

    /**
     * Get traffic filter global status
     */
    int32_t GetTrafficFilterGlobalStatus(bool& isEnabled) override;

    /**
     * Global enable packet filter
     */
    int32_t GlobalEnablePacketFilter() override;

    /**
     * Global disable packet filter
     */
    int32_t GlobalDisablePacketFilter() override;

    /**
     * Get packet filter global status
     */
    int32_t GetPacketFilterGlobalStatus(bool& isEnabled) override;

    int32_t QueryProcess(const std::string& srcIp, uint16_t srcPort,
        const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid) override;

    /**
     * Create packet controller for traffic filtering
     */
    int32_t CreatePacketController(uint32_t groupId, uint32_t priority,
        const sptr<TrafficFilterConfig>& config, std::string& packetControllerId, int32_t& fd) override;

    /**
     * Destroy packet controller
     */
    int32_t DestroyPacketController(const std::string& packetControllerId) override;

    /**
     * Add packet rule to packet controller
     */
    int32_t AddPacketRule(const std::string& controllerId,
                          const sptr<TrafficFilterPacketRule> &rule) override;

    /**
     * Clear all rules from packet controller
     */
    int32_t ClearPacketRule(const std::string& controllerId) override;
    int32_t SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark) override;

    /**
     * Get UDP transparent listening socket fd of redirector
     */
    int32_t GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd) override;

    /**
     * Create a packet capture session with a complete filter and its ring buffer.
     */
    int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) override;

    /**
     * Update the configuration of an existing packet capture session.
     */
    int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) override;

    /**
     * Destroy a packet capture session and release its ring buffer.
     */
    int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;

    /**
     * Start capturing: attach the session ring buffer to the capture data plane.
     */
    int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;

    /**
     * Stop capturing: detach the session ring buffer from the capture data plane.
     * Repeated calls are idempotent.
     */
    int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;

    /**
     * Get the counters maintained by the capture data plane for a session.
     */
    int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) override;

protected:
    void OnStart() override;

    void OnStop() override;

    void OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;

    void OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;

private:
    void GetDumpMessage(std::string &message);

    int32_t OnInit();

    int32_t GetCurrentAccountId();

    void SetCurrentUserId(int32_t userId);

    void InitQueryUserId(int32_t times);

    bool InitUsersOnBoot();

    void InitServiceHandler();

    void InitWaterMarkHandler();

    void InitQueryNetFirewallRules();

    std::string GetServiceState();

    std::string GetLastRulePushTime();

    std::string GetLastRulePushResult();

    int32_t GetAllUserFirewallState(std::map<int32_t, bool> &firewallStateMap);

    int32_t AddDefaultNetFirewallRule(int32_t userId);

    int32_t CheckUserExist(const int32_t userId);

    void RegisterSubscribeCommonEvent();

    bool IsSameNetFirewallPolicy(const sptr<NetFirewallPolicy> &inPolicy, const sptr<NetFirewallPolicy> &outPolicy);

    std::string GetBundleName();

    int32_t ValidateBundleOwnership(const std::string &controllerId);

    SpaceType GetUserSpaceType(int32_t userId);

    void HandleSpaceSwitched(int32_t userId);

    int32_t UpdateTrafficFilterBySpaceType(SpaceType spaceType);
private:
    // Re-applies the last accepted watermark after netsysnative restarted.
    void RestoreNetworkWaterMark();
    void RestoreNetworkWaterMarkInner(int32_t attempt, uint64_t generation);

    static std::shared_ptr<ffrt::queue> ffrtServiceHandler_;
    // Dedicated serial queue for watermark IPCs. The service queue also carries long delayed tasks
    // (InitQueryUserId retries after 300s), and a serial queue runs delayed tasks in order, so a
    // waiter on that queue could block far longer than the IPC itself.
    static std::shared_ptr<ffrt::queue> waterMarkHandler_;
    std::atomic<uint64_t> currentSetRuleSecond_ = 0;
    std::atomic<int64_t> lastRulePushResult_ = -1;
    std::atomic<uint64_t> serviceSpendTime_ = 0;
    std::atomic<int32_t> currentUserId_ = 0;
    // last watermark accepted from the caller, -1 means it was never set. It is re-applied when
    // netsysnative comes back so the watermark does not silently disappear after a crash.
    std::atomic<int32_t> lastWaterMark_ = -1;
    std::atomic<uint64_t> waterMarkGeneration_ = 0;
    // Retry delay of the restore chain. A member instead of the constant alone so a unit test can
    // shrink it and drive the same state machine without paying the production delay.
    std::atomic<int64_t> waterMarkRestoreDelayUs_ = WATER_MARK_RESTORE_DELAY_TIME_US;
    std::atomic<ServiceRunningState> state_;
    bool isServicePublished_ = false;
    bool hasSaRemoved_ = false;
    std::shared_ptr<ReceiveMessage> subscriber_ = nullptr;
    mutable std::mutex saMutex_;
    static std::once_flag waterMarkOnceFlag_;
    SpaceType currentSpaceType_ = SpaceType::UNKNOWN;
    std::mutex spaceTypeMutex_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_SERVICE_H */
