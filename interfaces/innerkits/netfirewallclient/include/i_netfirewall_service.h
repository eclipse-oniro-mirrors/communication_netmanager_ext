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

#ifndef I_NET_FIREWALL_H
#define I_NET_FIREWALL_H

#include "iremote_broker.h"
#include "netfirewall_common.h"
#include "i_net_intercept_record_callback.h"
#include "packet_capture_parcel.h"

namespace OHOS {
namespace NetManagerStandard {
class INetFirewallService : public IRemoteBroker {
public:
    virtual int32_t SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status) = 0;

    virtual int32_t GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status) = 0;

    virtual int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &result) = 0;

    virtual int32_t UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule) = 0;

    virtual int32_t DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId) = 0;

    virtual int32_t GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info) = 0;

    virtual int32_t GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule) = 0;

    virtual int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) = 0;

    virtual int32_t DeleteNetFirewallChain(int32_t chainId) = 0;

    virtual int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) = 0;

    virtual int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) = 0;

    virtual int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) = 0;

    virtual int32_t BeginNetFirewallChainTransaction(int32_t chainId) = 0;

    virtual int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule,
        int32_t &ruleId) = 0;

    virtual int32_t CommitNetFirewallChainTransaction(int32_t chainId) = 0;

    virtual int32_t AbortNetFirewallChainTransaction(int32_t chainId) = 0;

    virtual int32_t RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) = 0;

    virtual int32_t UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) = 0;

    virtual int32_t GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info) = 0;

    virtual int32_t CreateRedirector(uint32_t groupId, uint32_t priority, std::string& redirectorId) = 0;

    virtual int32_t DestroyRedirector(const std::string& redirectorId) = 0;

    virtual int32_t AddRedirectRule(const std::string& redirectorId,
        const sptr<TrafficFilterRedirectRule> &rule) = 0;

    virtual int32_t ClearRedirectRule(const std::string& redirectorId) = 0;

    // TrafficFilter only controls traffic redirection.
    virtual int32_t GlobalEnableTrafficFilter() = 0;
    virtual int32_t GlobalDisableTrafficFilter() = 0;
    virtual int32_t GetTrafficFilterGlobalStatus(bool& isEnabled) = 0;
    // PacketFilter only controls packet filtering.
    virtual int32_t GlobalEnablePacketFilter() = 0;
    virtual int32_t GlobalDisablePacketFilter() = 0;
    virtual int32_t GetPacketFilterGlobalStatus(bool& isEnabled) = 0;

    virtual int32_t QueryProcess(const std::string& srcIp, uint16_t srcPort,
        const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid) = 0;
    virtual int32_t AddPacketRule(const std::string& controllerId,
        const sptr<TrafficFilterPacketRule>& rule) = 0;
    virtual int32_t ClearPacketRule(const std::string& controllerId) = 0;

    virtual int32_t CreatePacketController(uint32_t groupId, uint32_t priority,
        const sptr<TrafficFilterConfig>& config, std::string& packetControllerId, int32_t& fd) = 0;

    virtual int32_t DestroyPacketController(const std::string& packetControllerId) = 0;
    virtual int32_t SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark) = 0;
    virtual int32_t SetNetworkWaterMark(const int32_t mark) = 0;

    virtual int32_t GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd) = 0;

    virtual int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) = 0;
    virtual int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) = 0;
    virtual int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) = 0;
    virtual int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) = 0;
    virtual int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) = 0;
    virtual int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) = 0;

    enum {
        SET_NET_FIREWALL_STATUS,
        GET_NET_FIREWALL_STATUS,
        ADD_NET_FIREWALL_RULE,
        UPDATE_NET_FIREWALL_RULE,
        DELETE_NET_FIREWALL_RULE,
        GET_ALL_NET_FIREWALL_RULES,
        GET_NET_FIREWALL_RULE,
        GET_ALL_INTERCEPT_RECORDS,
        REGISTER_INTERCEPT_RECORDS_CALLBACK,
        UNREGISTER_INTERCEPT_RECORDS_CALLBACK,
        CREATE_REDIRECTOR,
        DESTROY_REDIRECTOR,
        ADD_REDIRECT_RULE,
        CLEAR_REDIRECT_RULE,
        GLOBAL_ENABLE_TRAFFIC_FILTER,
        GLOBAL_DISABLE_TRAFFIC_FILTER,
        GET_TRAFFIC_FILTER_GLOBAL_STATUS,
        GLOBAL_ENABLE_PACKET_FILTER,
        GLOBAL_DISABLE_PACKET_FILTER,
        GET_PACKET_FILTER_GLOBAL_STATUS,
        QUERY_PROCESS,
        ADD_PACKET_RULE,
        CLEAR_PACKET_RULE,
        CREATE_PACKET_CONTROLLER,
        DESTROY_PACKET_CONTROLLER,
        SEND_VERDICT,
        GET_TPROXY_FD,
        SET_NETWORK_WATER_MARK,
        CREATE_CAPTURE_SESSION,
        DESTROY_CAPTURE_SESSION,
        START_CAPTURE,
        STOP_CAPTURE,
        GET_CAPTURE_STATS,
        UPDATE_CAPTURE_CONFIG,
        CREATE_NET_FIREWALL_CHAIN,
        DELETE_NET_FIREWALL_CHAIN,
        UPDATE_NET_FIREWALL_CHAIN,
        GET_NET_FIREWALL_CHAINS,
        BEGIN_NET_FIREWALL_CHAIN_TRANSACTION,
        ADD_NET_FIREWALL_CHAIN_RULE,
        COMMIT_NET_FIREWALL_CHAIN_TRANSACTION,
        ABORT_NET_FIREWALL_CHAIN_TRANSACTION,
        GET_NET_FIREWALL_CHAIN_RULES,
    };
    DECLARE_INTERFACE_DESCRIPTOR(u"OHOS.NetManagerStandard.INetFirewallService");
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* I_NET_FIREWALL_H */
