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

#ifndef NET_FIREWALL_PROXY_H
#define NET_FIREWALL_PROXY_H

#include "i_netfirewall_service.h"
#include "iremote_broker.h"
#include "iremote_proxy.h"
#include "refbase.h"

namespace OHOS {
namespace NetManagerStandard {
class NetFirewallProxy : public IRemoteProxy<INetFirewallService> {
public:
    int32_t SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status) override;

    int32_t GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status) override;

    int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &result) override;

    int32_t UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule) override;

    int32_t DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId) override;

    int32_t GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info) override;

    int32_t GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule) override;

    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) override;

    int32_t DeleteNetFirewallChain(int32_t chainId) override;

    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) override;

    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) override;

    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) override;

    int32_t BeginNetFirewallChainTransaction(int32_t chainId) override;

    int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule,
        int32_t &ruleId) override;

    int32_t CommitNetFirewallChainTransaction(int32_t chainId) override;

    int32_t AbortNetFirewallChainTransaction(int32_t chainId) override;

    int32_t GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info) override;

    int32_t RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override;

    int32_t UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override;

    int32_t CreateRedirector(uint32_t groupId, uint32_t priority, std::string& redirectorId) override;
    int32_t DestroyRedirector(const std::string& redirectorId) override;
    int32_t AddRedirectRule(const std::string& redirectorId,
        const sptr<TrafficFilterRedirectRule> &rule) override;
    int32_t ClearRedirectRule(const std::string& redirectorId) override;
    int32_t GlobalEnableTrafficFilter() override;
    int32_t GlobalDisableTrafficFilter() override;
    int32_t GetTrafficFilterGlobalStatus(bool& isEnabled) override;
    int32_t GlobalEnablePacketFilter() override;
    int32_t GlobalDisablePacketFilter() override;
    int32_t GetPacketFilterGlobalStatus(bool& isEnabled) override;
    int32_t QueryProcess(const std::string& srcIp, uint16_t srcPort,
        const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid) override;
    int32_t AddPacketRule(const std::string& controllerId, const sptr<TrafficFilterPacketRule>& rule) override;
    int32_t ClearPacketRule(const std::string& controllerId) override;
    int32_t CreatePacketController(uint32_t groupId, uint32_t priority,
        const sptr<TrafficFilterConfig>& config, std::string& packetControllerId, int32_t& fd) override;
    int32_t DestroyPacketController(const std::string& packetControllerId) override;
    int32_t SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark) override;
    int32_t SetNetworkWaterMark(const int32_t mark) override;
    int32_t GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd) override;

    int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) override;
    int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) override;
    int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;
    int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;
    int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override;
    int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) override;

    explicit NetFirewallProxy(const sptr<IRemoteObject> &impl) : IRemoteProxy<INetFirewallService>(impl) {}
    ~NetFirewallProxy() = default;

private:
    int32_t SendCaptureTokenKeyRequest(uint32_t code, const sptr<IRemoteObject> &clientToken,
        uint64_t clientSessionKey);
    int32_t ReceiveRingbufFd(MessageParcel &reply, const sptr<IRemoteObject> &clientToken,
        uint64_t clientSessionKey, int32_t &ringbufFd);

    static inline BrokerDelegator<NetFirewallProxy> delegator_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_PROXY_H */
