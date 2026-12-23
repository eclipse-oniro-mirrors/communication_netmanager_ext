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

#include <thread>
#include <unistd.h>

#include "iservice_registry.h"
#include "net_manager_constants.h"
#include "netfirewall_client.h"
#include "netmgr_ext_log_wrapper.h"
#include "system_ability_definition.h"
#include "i_net_intercept_record_callback.h"

using namespace OHOS::HiviewDFX;

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr uint32_t WAIT_FOR_SERVICE_TIME_S = 1;
constexpr uint32_t MAX_GET_SERVICE_COUNT = 10;
} // namespace

NetFirewallClient &NetFirewallClient::GetInstance()
{
    static NetFirewallClient instance;
    return instance;
}

int32_t NetFirewallClient::SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("SetNetFirewallPolicy proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->SetNetFirewallPolicy(userId, status);
}

int32_t NetFirewallClient::GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallPolicy proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetNetFirewallPolicy(userId, status);
}

int32_t NetFirewallClient::AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &result)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AddNetFirewallRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->AddNetFirewallRule(rule, result);
}

int32_t NetFirewallClient::UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("UpdateNetFirewallRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->UpdateNetFirewallRule(rule);
}

int32_t NetFirewallClient::DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DeleteNetFirewallRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DeleteNetFirewallRule(userId, ruleId);
}

int32_t NetFirewallClient::GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRules proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetNetFirewallRules(userId, requestParam, info);
}

int32_t NetFirewallClient::GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetNetFirewallRule(userId, ruleId, rule);
}

int32_t NetFirewallClient::GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info, int32_t ownerAppId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetNetFirewallChainRules(chainId, requestParam, info, ownerAppId);
}

int32_t NetFirewallClient::CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CreateNetFirewallChain proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->CreateNetFirewallChain(chain, chainId);
}

int32_t NetFirewallClient::DeleteNetFirewallChain(int32_t chainId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DeleteNetFirewallChain proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DeleteNetFirewallChain(chainId);
}

int32_t NetFirewallClient::UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("UpdateNetFirewallChain proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->UpdateNetFirewallChain(chainId, chain);
}

int32_t NetFirewallClient::GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallChains proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetNetFirewallChains(chains);
}

int32_t NetFirewallClient::BeginNetFirewallChainTransaction(int32_t chainId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("BeginNetFirewallChainTransaction proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->BeginNetFirewallChainTransaction(chainId);
}

int32_t NetFirewallClient::AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule,
    int32_t &ruleId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AddNetFirewallChainRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->AddNetFirewallChainRule(chainId, rule, ruleId);
}

int32_t NetFirewallClient::CommitNetFirewallChainTransaction(int32_t chainId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CommitNetFirewallChainTransaction proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->CommitNetFirewallChainTransaction(chainId);
}

int32_t NetFirewallClient::AbortNetFirewallChainTransaction(int32_t chainId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AbortNetFirewallChainTransaction proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->AbortNetFirewallChainTransaction(chainId);
}

int32_t NetFirewallClient::RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    sptr<INetFirewallService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetAllNetMessageInterceptInfoRecords proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->RegisterInterceptRecordsCallback(callback);
}

int32_t NetFirewallClient::UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    sptr<INetFirewallService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetAllNetMessageInterceptInfoRecords proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->UnregisterInterceptRecordsCallback(callback);
}

int32_t NetFirewallClient::GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<InterceptRecordPage> &info)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetInterceptRecords proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetInterceptRecords(userId, requestParam, info);
}

sptr<INetFirewallService> NetFirewallClient::GetProxy()
{
    NETMGR_EXT_LOG_I("NetFirewallClient getproxy");
    std::lock_guard lock(mutex_);
    if (netfirewallService_ != nullptr) {
        return netfirewallService_;
    }
    sptr<IRemoteObject> remote = LoadSaOnDemand();
    if (remote == nullptr || !remote->IsProxyObject()) {
        NETMGR_EXT_LOG_E("get Remote service failed");
        return nullptr;
    }

    deathRecipient_ = new (std::nothrow) MonitorPcfirewallServiceDead(*this);
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("deathRecipient_ is nullptr");
        return nullptr;
    }
    if ((remote->IsProxyObject()) && (!remote->AddDeathRecipient(deathRecipient_))) {
        NETMGR_EXT_LOG_E("add death recipient failed");
        return nullptr;
    }
    netfirewallService_ = iface_cast<INetFirewallService>(remote);
    if (netfirewallService_ == nullptr) {
        NETMGR_EXT_LOG_E("get Remote service proxy failed");
        if (remote->IsProxyObject() && deathRecipient_ != nullptr) {
            remote->RemoveDeathRecipient(deathRecipient_);
        }
        deathRecipient_ = nullptr;
        return nullptr;
    }
    return netfirewallService_;
}

sptr<IRemoteObject> NetFirewallClient::LoadSaOnDemand()
{
    NETMGR_EXT_LOG_D("NetFirewallClient OnRemoteDied");
    sptr<ISystemAbilityManager> sam = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (sam == nullptr) {
        NETMGR_EXT_LOG_E("GetSystemAbilityManager failed");
        return nullptr;
    }
    sptr<OHOS::IRemoteObject> result = sam->GetSystemAbility(COMM_FIREWALL_MANAGER_SYS_ABILITY_ID);
    return result;
}

void NetFirewallClient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    NETMGR_EXT_LOG_D("NetFirewallClient OnRemoteDied");
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("remote object is nullptr");
        return;
    }
    std::lock_guard lock(mutex_);
    if (netfirewallService_ == nullptr) {
        NETMGR_EXT_LOG_E("netfirewallService_ is nullptr");
        return;
    }
    sptr<IRemoteObject> local = netfirewallService_->AsObject();
    if (local != remote.promote()) {
        NETMGR_EXT_LOG_E("proxy and stub is not same remote object");
        return;
    }
    local->RemoveDeathRecipient(deathRecipient_);
    netfirewallService_ = nullptr;

    std::thread([this]() { this->RestartNetFirewallManagerSysAbility(); }).detach();
}

bool NetFirewallClient::RestartNetFirewallManagerSysAbility()
{
    for (uint32_t i = 0; i < MAX_GET_SERVICE_COUNT; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(WAIT_FOR_SERVICE_TIME_S));
        sptr<INetFirewallService> proxy = GetProxy();
        if (proxy) {
            NETMGR_EXT_LOG_I("Restart NetFirewallManager success.");
            return true;
        }
    }
    NETMGR_EXT_LOG_E("Restart NetFirewallManager failed.");
    return false;
}

int32_t NetFirewallClient::CreateRedirector(uint32_t groupId, uint32_t priority,
    std::string& redirectorId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CreateRedirector proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->CreateRedirector(groupId, priority, redirectorId);
}

int32_t NetFirewallClient::DestroyRedirector(const std::string& redirectorId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DestroyRedirector proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DestroyRedirector(redirectorId);
}

int32_t NetFirewallClient::AddRedirectRule(const std::string& redirectorId,
    const sptr<TrafficFilterRedirectRule> &rule)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AddRedirectRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->AddRedirectRule(redirectorId, rule);
}

int32_t NetFirewallClient::ClearRedirectRule(const std::string& redirectorId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("ClearRedirectRule proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->ClearRedirectRule(redirectorId);
}

int32_t NetFirewallClient::GlobalEnableTrafficFilter()
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GlobalEnableTrafficFilter proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GlobalEnableTrafficFilter();
}

int32_t NetFirewallClient::GlobalDisableTrafficFilter()
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GlobalDisableTrafficFilter proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GlobalDisableTrafficFilter();
}

int32_t NetFirewallClient::GetTrafficFilterGlobalStatus(bool& isEnabled)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetTrafficFilterGlobalStatus proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetTrafficFilterGlobalStatus(isEnabled);
}

int32_t NetFirewallClient::GlobalEnablePacketFilter()
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GlobalEnablePacketFilter proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GlobalEnablePacketFilter();
}

int32_t NetFirewallClient::GlobalDisablePacketFilter()
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GlobalDisablePacketFilter proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GlobalDisablePacketFilter();
}

int32_t NetFirewallClient::GetPacketFilterGlobalStatus(bool& isEnabled)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetPacketFilterGlobalStatus proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetPacketFilterGlobalStatus(isEnabled);
}

int32_t NetFirewallClient::QueryProcess(const std::string& srcIp, uint16_t srcPort,
    const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("QueryProcess proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    int32_t ret = proxy->QueryProcess(srcIp, srcPort, dstIp, dstPort, protocol, uid, pid);
    if (ret != 0) {
        NETMGR_EXT_LOG_E("QueryProcess: service call failed, ret=%{public}d", ret);
    }
    return ret;
}

int32_t NetFirewallClient::AddPacketRule(const std::string& controllerId, const sptr<TrafficFilterPacketRule>& rule)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AddPacketRule proxy is nullptr");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    return proxy->AddPacketRule(controllerId, rule);
}

int32_t NetFirewallClient::ClearPacketRule(const std::string& controllerId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("ClearPacketRule proxy is nullptr");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    return proxy->ClearPacketRule(controllerId);
}

int32_t NetFirewallClient::CreatePacketController(uint32_t groupId,
    uint32_t priority,
    const sptr<TrafficFilterConfig>& config,
    std::string& packetControllerId, int32_t& fd)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CreatePacketController proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->CreatePacketController(groupId, priority, config, packetControllerId, fd);
}

int32_t NetFirewallClient::DestroyPacketController(const std::string& packetControllerId)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DestroyPacketController proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DestroyPacketController(packetControllerId);
}

int32_t NetFirewallClient::SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("SendVerdict proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->SendVerdict(queueNum, packetId, verdict, mark);
}

int32_t NetFirewallClient::SetNetworkWaterMark(const int32_t mark)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    int32_t ret = proxy->SetNetworkWaterMark(mark);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark failed, mark=%{public}d, raw ret=%{public}d", mark, ret);
        return ret;
    }
    NETMGR_EXT_LOG_I("SetNetworkWaterMark success, mark=%{public}d", mark);
    return ret;
}

int32_t NetFirewallClient::GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetTproxyFd proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetTproxyFd(redirectorId, callingUid, fd);
}

int32_t NetFirewallClient::CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
    uint64_t clientSessionKey, int32_t &ringbufFd)
{
    ringbufFd = -1;
    NETMGR_EXT_LOG_I("CaptureSessionCreate");
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("Create packet capture client token failed");
        return NETMANAGER_ERR_INTERNAL;
    }
    const int32_t result = proxy->CaptureSessionCreate(config, token, clientSessionKey, ringbufFd);
    if (result == NETMANAGER_SUCCESS) {
        if (ringbufFd < 0) {
            (void)proxy->CaptureSessionDestroy(token, clientSessionKey);
            NETMGR_EXT_LOG_E("CaptureSessionCreate invalid session result");
            return NETMANAGER_ERR_INTERNAL;
        }
        return result;
    }
    if (ringbufFd >= 0) {
        close(ringbufFd);
        ringbufFd = -1;
        (void)proxy->CaptureSessionDestroy(token, clientSessionKey);
        NETMGR_EXT_LOG_E("CaptureSessionCreate failed with fd, rollback session");
    }
    return result;
}

int32_t NetFirewallClient::CaptureConfigUpdate(uint64_t clientSessionKey,
    const NetsysNative::CaptureSessionConfig &config)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("CaptureConfigUpdate client token is nullptr");
        return NETMANAGER_ERR_INTERNAL;
    }
    return proxy->CaptureConfigUpdate(token, clientSessionKey, config);
}

int32_t NetFirewallClient::CaptureSessionDestroy(uint64_t clientSessionKey)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CaptureSessionDestroy proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("CaptureSessionDestroy client token is nullptr");
        return NETMANAGER_ERR_INTERNAL;
    }
    return proxy->CaptureSessionDestroy(token, clientSessionKey);
}

int32_t NetFirewallClient::CaptureStart(uint64_t clientSessionKey)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CaptureStart proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("CaptureStart client token is nullptr");
        return NETMANAGER_ERR_INTERNAL;
    }
    return proxy->CaptureStart(token, clientSessionKey);
}

int32_t NetFirewallClient::CaptureStop(uint64_t clientSessionKey)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CaptureStop proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("CaptureStop client token is nullptr");
        return NETMANAGER_ERR_INTERNAL;
    }
    return proxy->CaptureStop(token, clientSessionKey);
}

int32_t NetFirewallClient::CaptureGetStats(uint64_t clientSessionKey, NetsysNative::CaptureStats &stats)
{
    sptr<INetFirewallService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CaptureGetStats proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<IRemoteObject> token = GetCaptureClientToken();
    if (token == nullptr) {
        NETMGR_EXT_LOG_E("CaptureGetStats client token is nullptr");
        stats = {};
        return NETMANAGER_ERR_INTERNAL;
    }
    return proxy->CaptureGetStats(token, clientSessionKey, stats);
}

sptr<IRemoteObject> NetFirewallClient::GetCaptureClientToken()
{
    std::lock_guard lock(mutex_);
    if (captureClientToken_ == nullptr) {
        captureClientToken_ = new IPCObjectStub(u"OHOS.NetManagerStandard.PacketCapture.ClientToken");
    }
    return captureClientToken_;
}
} // namespace NetManagerStandard
} // namespace OHOS
