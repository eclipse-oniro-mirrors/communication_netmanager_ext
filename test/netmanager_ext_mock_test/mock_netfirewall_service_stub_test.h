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

#ifndef MOCK_NETWORKVPN_SERVICE_STUB_TEST_H
#define MOCK_NETWORKVPN_SERVICE_STUB_TEST_H

#include <unistd.h>

#include "../../interfaces/kits/c/net_trafficfilter/net_trafficfilter_type.h"
#include "i_netfirewall_service.h"
#include "netfirewall_stub.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr int32_t MOCK_INVALID_FD = -1;

class MockNetFirewallServiceStub : public NetFirewallStub {
public:
    int32_t SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status) override
    {
        return 0;
    }

    int32_t GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status) override
    {
        return 0;
    }

    int32_t AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &result) override
    {
        return 0;
    }

    int32_t UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule) override
    {
        return 0;
    }

    int32_t DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId) override
    {
        return 0;
    }

    int32_t GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info) override
    {
        return 0;
    }

    int32_t GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule) override
    {
        return 0;
    }

    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) override
    {
        return 0;
    }

    int32_t DeleteNetFirewallChain(int32_t chainId) override
    {
        return 0;
    }

    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) override
    {
        return 0;
    }

    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) override
    {
        return 0;
    }

    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) override
    {
        return 0;
    }

    int32_t BeginNetFirewallChainTransaction(int32_t chainId) override
    {
        return 0;
    }

    int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t &ruleId) override
    {
        return 0;
    }

    int32_t CommitNetFirewallChainTransaction(int32_t chainId) override
    {
        return 0;
    }

    int32_t AbortNetFirewallChainTransaction(int32_t chainId) override
    {
        return 0;
    }

    int32_t GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info) override
    {
        return 0;
    }

    int32_t RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override
    {
        return 0;
    }

    int32_t UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback) override
    {
        return 0;
    }

    int32_t CreateRedirector(uint32_t groupId, uint32_t priority, std::string& redirectorId) override
    {
        return 0;
    }

    int32_t DestroyRedirector(const std::string& redirectorId) override
    {
        return 0;
    }

    int32_t AddRedirectRule(const std::string& redirectorId,
        const sptr<TrafficFilterRedirectRule> &rule) override
    {
        return 0;
    }

    int32_t ClearRedirectRule(const std::string& redirectorId) override
    {
        return 0;
    }

    int32_t GlobalEnableTrafficFilter() override
    {
        return 0;
    }
    int32_t GlobalDisableTrafficFilter() override
    {
        return 0;
    }
    int32_t GetTrafficFilterGlobalStatus(bool& isEnabled) override
    {
        return 0;
    }
    int32_t GlobalEnablePacketFilter() override
    {
        return 0;
    }
    int32_t GlobalDisablePacketFilter() override
    {
        return 0;
    }
    int32_t GetPacketFilterGlobalStatus(bool& isEnabled) override
    {
        return 0;
    }

    int32_t QueryProcess(const std::string& srcIp, uint16_t srcPort,
        const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid) override
    {
        return 0;
    }

    int32_t AddPacketRule(const std::string& controllerId, const sptr<TrafficFilterPacketRule>& rule) override
    {
        return 0;
    }
    int32_t ClearPacketRule(const std::string& controllerId) override
    {
        return 0;
    }

    int32_t CreatePacketController(uint32_t groupId, uint32_t priority,
        const sptr<TrafficFilterConfig>& config, std::string& packetControllerId, int32_t& fd) override
    {
        return 0;
    }

    int32_t DestroyPacketController(const std::string& packetControllerId) override
    {
        return 0;
    }

    int32_t SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark) override
    {
        return 0;
    }

    int32_t SetNetworkWaterMark(const int32_t mark) override
    {
        waterMarkMark_ = mark;
        return waterMarkRet_;
    }

    int32_t waterMarkRet_ = 0;
    int32_t waterMarkMark_ = MOCK_INVALID_FD;
    int32_t GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd) override
    {
        /* 与真实实现一致：交付 dup 副本，原件仍归 mock 所有，由 fixture TearDown 关闭 */
        fd = MOCK_INVALID_FD;
        if (tproxyFd_ >= 0) {
            int32_t dupedFd = dup(tproxyFd_);
            if (dupedFd < 0) {
                return OH_TRAFFICFILTER_ERROR_TPROXY_ERROR;
            }
            fd = dupedFd;
        }
        return tproxyRet_;
    }

    int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) override
    {
        (void)config;
        (void)clientToken;
        (void)clientSessionKey;
        ringbufFd = MOCK_INVALID_FD;
        return 0;
    }

    int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) override
    {
        (void)clientToken;
        (void)clientSessionKey;
        (void)config;
        return 0;
    }

    int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        (void)clientToken;
        (void)clientSessionKey;
        return 0;
    }

    int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        (void)clientToken;
        (void)clientSessionKey;
        return 0;
    }

    int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        (void)clientToken;
        (void)clientSessionKey;
        return 0;
    }

    int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) override
    {
        (void)clientToken;
        (void)clientSessionKey;
        stats = {};
        return 0;
    }

    static inline int32_t tproxyRet_ = 0;
    static inline int32_t tproxyFd_ = MOCK_INVALID_FD;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // MOCK_NETWORKVPN_SERVICE_STUB_TEST_H
