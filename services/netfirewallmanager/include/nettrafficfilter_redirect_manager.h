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

#ifndef NETTRAFFICFILTER_REDIRECT_MANAGER_H
#define NETTRAFFICFILTER_REDIRECT_MANAGER_H

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <map>
#include <vector>
#include "ffrt.h"
#include "netfirewall_common.h"
#include "nettrafficfilter_redirector_context.h"
#include "nettrafficfilter_tproxy_resource_allocator.h"
#include "application_state_observer_stub.h"
#include "app_mgr_client.h"
#include "net_port_states_info.h"

namespace OHOS {
namespace NetManagerStandard {

class NetTrafficFilterRedirectManager : public std::enable_shared_from_this<NetTrafficFilterRedirectManager> {
public:
    static NetTrafficFilterRedirectManager& GetInstance();
    ~NetTrafficFilterRedirectManager();

    int32_t CreateRedirector(const std::string& bundleName, uint32_t groupId, uint32_t priority,
        std::string& redirectorId);
    int32_t DestroyRedirector(const std::string& redirectorId);
    int32_t AddRedirectRule(const std::string& redirectorId, const TrafficFilterRedirectRule* rule);
    int32_t ClearRedirectRule(const std::string& redirectorId);

    int32_t EnsureTproxyResource(const std::string& redirectorId, TrafficFilterIPFamily ruleFamily,
        const TrafficFilterRedirectRule& rule);
    int32_t GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd);
    int32_t SetPolicyRouting(uint32_t mark, uint32_t tableId, uint8_t family);
    int32_t CleanupPolicyRouting(uint32_t mark, uint32_t tableId, uint8_t family);
    int32_t ReleaseTproxyResource(const std::string& redirectorId);
    int32_t AppendRulesAtomic(const std::vector<std::string>& cmds, TrafficFilterIPFamily family);

    int32_t DestroyRedirectorsByBundleName(const std::string& bundleName);

    int32_t PauseAllRedirectors();
    int32_t ResumeAllRedirectors();
    int32_t ResumeAllRedirectorsLocked(std::unique_lock<std::mutex>& lock);
    int32_t ResumeRedirectorsByBundleName(const std::string& bundleName);

    int32_t GlobalEnableTrafficFilter();
    int32_t GlobalDisableTrafficFilter();
    int32_t GetTrafficFilterGlobalStatus(bool& isEnabled);
    int32_t QueryProcess(const std::string& srcIp, uint16_t srcPort,
        const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid);

private:
    NetTrafficFilterRedirectManager();
    NetTrafficFilterRedirectManager(const NetTrafficFilterRedirectManager&) = delete;
    NetTrafficFilterRedirectManager& operator=(const NetTrafficFilterRedirectManager&) = delete;

    class TrafficFilterHapObserver : public AppExecFwk::ApplicationStateObserverStub {
    public:
        explicit TrafficFilterHapObserver(std::weak_ptr<NetTrafficFilterRedirectManager> manager,
                                          const std::string& bundleName,
                                          int32_t uid)
            : redirectManager_(std::move(manager)), bundleName_(bundleName), uid_(uid) {}
        virtual ~TrafficFilterHapObserver() = default;
        void OnProcessDied(const AppExecFwk::ProcessData& processData) override;
        void OnProcessStateChanged(const AppExecFwk::ProcessData& processData) override {}
        void OnProcessCreated(const AppExecFwk::ProcessData& processData) override {}
        void OnExtensionStateChanged(const AppExecFwk::AbilityStateData& abilityStateData) override {}
    private:
        std::weak_ptr<NetTrafficFilterRedirectManager> redirectManager_;
        std::string bundleName_;
        int32_t uid_;
    };

    void HandleTrafficFilterObserverRegistration(const std::string& bundleName, int32_t uid, int32_t pid);
    /* unregister the observer of the uid from appmgr;
     * observer == nullptr matches any registered observer (caller only knows the uid) */
    void UnregisterTrafficFilterObserver(int32_t uid, const sptr<TrafficFilterHapObserver>& observer);
    int32_t DestroyRedirectorInternal(const std::string& redirectorId, bool checkCaller);
    int32_t CleanupRedirectorsByUid(int32_t uid, int32_t pid);
    int32_t CleanupRedirectorsByBundleName(const std::string& bundleName, int32_t uid, int32_t pid);
    std::string GenerateRedirectorId();
    static bool ValidateRedirectRuleFields(const TrafficFilterRedirectRule& rule);
    static bool ValidateUdpRuleConstraints(const TrafficFilterRedirectRule& rule);
    static bool ValidateCreateRedirectorParams(const std::string& bundleName, uint32_t groupId, uint32_t priority);
    static bool ValidateIPFamilyConsistency(const TrafficFilterIPMatch& srcIp, const TrafficFilterIPMatch& dstIp);
    static TrafficFilterIPFamily DetermineRuleFamily(const TrafficFilterRedirectRule& rule);
    static TrafficFilterIPFamily GetIPFamilyFromMatch(const TrafficFilterIPMatch& ipMatch);
    static bool ValidateIPMatch(const TrafficFilterIPMatch& ipMatch);
    static bool ValidatePortMatch(const TrafficFilterPortMatch& portMatch);
    static bool ValidateInterfaceMatch(const TrafficFilterInterfaceMatch& ifMatch);
    static bool ValidateUidMatch(const TrafficFilterRedirectRule& rule);
    static bool ValidateProxyFamilyConsistency(const TrafficFilterRedirectRule& rule);
    static bool ValidateRuleForAdd(const TrafficFilterRedirectRule& rule);
    static bool ValidateCidrIPMatch(const TrafficFilterIPMatch& ipMatch);
    static bool ValidateRangeIPMatch(const TrafficFilterIPMatch& ipMatch);
    static bool ValidateMultiIPMatch(const TrafficFilterIPMatch& ipMatch);
    bool IsRedirectorExists(const std::string& bundleName, uint32_t groupId);
    int32_t CleanupRedirectorIptablesResources(const std::string& chainName,
        const std::set<TrafficFilterHookPoint>& usedHookPoints);
    void RemoveRedirectorFromDataStructures(const std::string& redirectorId, const std::string& bundleName);
    void RebuildGlobalJumpRulesAfterDestroy(const std::set<TrafficFilterHookPoint>& usedHookPoints);
    bool HasOtherRedirectorsForUid(int32_t callingUid);
    int32_t RollbackRedirectorRules(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& chainName, const std::vector<TrafficFilterRedirectRule>& oldRules,
        const std::set<TrafficFilterHookPoint>& affectedHookPoints);

    /* SA 8300 惰性残留清理与 SA 1158 代次恢复 */
    int32_t EnsureSa8300TproxyRecovery();
    int32_t RecoverTproxyResourceLocked(const std::string& redirectorId,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector);
    int32_t OpenTproxySocketForRecovery(const TproxyResource& oldRes, uint64_t generation,
        int32_t& newId, int32_t& newFd);
    void RollbackNewTproxySocket(uint64_t generation, int32_t& newId, int32_t& newFd);
    void CloseLocalTproxyFd(TproxyResource& ctxRes);
    int32_t RebuildTproxyDataPlaneLocked(const std::string& redirectorId,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const TproxyResource& res);
    void CleanupTproxyDataPlane(const std::string& chainBase, const TproxyResource& res);

    /* TPROXY 资源保障（EnsureTproxyResource 拆分） */
    bool FindRedirectorById(const std::string& redirectorId,
        std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector);
    int32_t PrepareExistingTproxyResourceLocked(const std::string& redirectorId,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        uint8_t resourceFamily, const TrafficFilterRedirectRule& rule, bool& handled);
    int32_t CreateTproxyResourceLocked(const std::string& redirectorId,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        uint8_t resourceFamily, const TrafficFilterRedirectRule& rule);
    void RollbackTproxyAllocation(const TproxyResourceRes& allocated, bool cleanupPolicy);
    int32_t CommitTproxyResource(const std::string& redirectorId,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const TproxyResourceRes& allocated);

    /* AddRedirectRule 拆分 */
    uint32_t CalcUdpJumpPosition(const std::string& redirectorId, uint32_t priority,
        TrafficFilterIPFamily family) const;
    int32_t EnsureUdpTproxyBeforeAdd(const std::string& redirectorId,
        const TrafficFilterRedirectRule& rule, TrafficFilterIPFamily& udpFamily);
    int32_t ApplyUdpRuleAfterPrepare(std::unique_lock<std::mutex>& lock,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& redirectorId, const TrafficFilterRedirectRule& rule,
        const std::string& chainName, bool hasUdpRule,
        const std::vector<TrafficFilterRedirectRule>& oldRules, TrafficFilterIPFamily udpFamily);
    bool AppendTproxyRuleIo(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::vector<std::string>& chainCmds, const std::vector<std::string>& pauseCmds,
        const std::vector<std::string>& ruleCmds, TrafficFilterIPFamily udpFamily, bool hasUdpRule);
    int32_t ApplyTcpRuleAfterPrepare(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& chainName, const std::vector<TrafficFilterRedirectRule>& oldRules,
        TrafficFilterHookPoint newHookPoint, const std::set<TrafficFilterHookPoint>& affectedHookPoints);
    void HandleGlobalDisabledAfterAdd(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector);
    struct RedirectRuleAddContext {
        std::string chainName;
        std::vector<TrafficFilterRedirectRule> oldRules;
        std::set<TrafficFilterHookPoint> affectedHookPoints;
        TrafficFilterHookPoint newHookPoint = TrafficFilterHookPoint::HOOK_INPUT;
        bool hasUdpRule = false;
        TrafficFilterIPFamily udpFamily = TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
    };
    int32_t PrepareRedirectRuleAdd(const std::string& redirectorId,
        const TrafficFilterRedirectRule& rule,
        std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector, RedirectRuleAddContext& ctx);
    int32_t DispatchRedirectRuleAfterAdd(std::unique_lock<std::mutex>& lock,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& redirectorId, const TrafficFilterRedirectRule& rule,
        const RedirectRuleAddContext& ctx);

    /* 跳转规则删除与暂停标记（Clear/Pause/Resume 共用） */
    void RemoveJumpRulesForChain(const std::string& chainName,
        const std::set<TrafficFilterHookPoint>& usedHookPoints);
    void SetTproxyPauseMarkerIoOut(std::unique_lock<std::mutex>& lock,
        const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& chainName, bool pause);
    int32_t UpdateGlobalJumpRulesBothFamilies(TrafficFilterHookPoint hookPoint);
    std::set<TrafficFilterHookPoint> CollectHookPointsToReorder();

    /* DestroyRedirectorInternal / ReleaseTproxyResource 拆分 */
    int32_t ReleaseAndCleanupRedirectorIo(std::unique_lock<std::mutex>& lock,
        const std::string& redirectorId, const std::string& bundleName, const std::string& chainName,
        const std::set<TrafficFilterHookPoint>& usedHookPoints);
    void CleanupObserverAfterDestroy(int32_t callingUid);
    void ReleaseTproxyResourceIo(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
        const std::string& redirectorId, const TproxyResource& res, const std::string& chainBase);

    void SortRedirectorList();
    int32_t UpdateGlobalJumpRules(TrafficFilterHookPoint hookPoint, TrafficFilterIPFamily family);
    std::vector<std::string> GetActiveRedirectorsForHookPoint(TrafficFilterHookPoint hookPoint,
        TrafficFilterIPFamily family) const;
    int32_t RemoveJumpRulesFromHookPoint(TrafficFilterHookPoint hookPoint, TrafficFilterIPFamily family);
    int32_t ApplyRulesToChain(const std::shared_ptr<NetTrafficFilterRedirectorContext>& redirector,
                              const std::string& chainName);
    int32_t AppendRedirectRulesToChain(const std::vector<TrafficFilterRedirectRule>& sortedRules,
        const std::string& chainName);
    int32_t ApplyGlobalJumpRules(TrafficFilterHookPoint hookPoint);
    int32_t ResumeRedirectorStateByBundleName(const std::string& bundleName);
    int32_t RebuildRedirectorRulesByBundleName(const std::string& bundleName);
    bool MatchTcpConnection(const TcpNetPortStatesInfo& tcpInfo,
        const std::string& srcIp, uint16_t srcPort, const std::string& dstIp, uint16_t dstPort);
    bool MatchUdpConnection(const UdpNetPortStatesInfo& udpInfo,
        const std::string& srcIp, uint16_t srcPort, const std::string& dstIp, uint16_t dstPort);

    std::map<std::string, std::shared_ptr<NetTrafficFilterRedirectorContext>> redirectors_;
    std::map<std::string, std::vector<std::string>> bundleNameToRedirectorsMap_;
    std::vector<std::string> redirectorIdList_;
    std::atomic<uint32_t> redirectorIdCounter_;
    mutable std::mutex mutex_;
    std::map<int32_t, sptr<TrafficFilterHapObserver>> uidToObserverMap_;
    mutable std::mutex observerMutex_;
    std::atomic<bool> isGloballyEnabled_{true};
    ffrt::mutex recoveryMutex_;
    bool recoveryPending_ = true; // 仅由首次 UDP Add 触发；失败后保持 true 等待应用重试
};

} // namespace NetManagerStandard
} // namespace OHOS

#endif // NETTRAFFICFILTER_REDIRECT_MANAGER_H
