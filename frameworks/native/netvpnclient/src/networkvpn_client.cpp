/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "networkvpn_client.h"
#include "ffrt.h"
#include <errno.h>
#include <net/if.h>
#include <linux/if_tun.h>
#include <sys/ioctl.h>
#include <thread>
#include <utility>
#ifdef SUPPORT_SYSVPN
#include <vector>
#endif // SUPPORT_SYSVPN

#include "fwmark_client.h"
#include "iservice_registry.h"
#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netmgr_ext_log_wrapper.h"
#include "securec.h"
#include "system_ability_definition.h"
#include "network_vpn_service_proxy.h"
#include "system_ability_status_change_stub.h"

namespace OHOS {
namespace NetManagerStandard {

static constexpr uint32_t WAIT_FOR_SERVICE_TIME_MS = 500;
static constexpr uint32_t MAX_GET_SERVICE_COUNT = 10;

class NetworkVpnClient::SystemAbilityListener : public SystemAbilityStatusChangeStub {
public:
    SystemAbilityListener() = default;
    ~SystemAbilityListener() = default;
    void OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;
    void OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;
};

int32_t VpnSetUpEventCallback::OnVpnMultiUserSetUp()
{
    NETMGR_EXT_LOG_I("vpn multiple user setup event.");
    NetworkVpnClient::GetInstance().multiUserSetUpEvent();
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::OnVpnStateChanged(bool isConnected, const sptr<VpnState> &vpnState)
{
    std::shared_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    std::list<sptr<IVpnEventCallback>> tmpList = vpnEventCbList_;
    lock.unlock();
    for (auto iter = tmpList.begin(); iter != tmpList.end(); iter++) {
        (*iter)->OnVpnStateChanged(isConnected, vpnState);
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::OnMultiVpnStateChanged(
    bool isConnected, const std::string &bundleName, const std::string &vpnId)
{
    std::shared_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    std::list<sptr<IVpnEventCallback>> tmpList = vpnEventCbList_;
    lock.unlock();
    for (auto iter = tmpList.begin(); iter != tmpList.end(); iter++) {
        (*iter)->OnMultiVpnStateChanged(isConnected, bundleName, vpnId);
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::OnVpnMultiUserSetUp()
{
    std::shared_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    std::list<sptr<IVpnEventCallback>> tmpList = vpnEventCbList_;
    lock.unlock();
    for (auto iter = tmpList.begin(); iter != tmpList.end(); iter++) {
        (*iter)->OnVpnMultiUserSetUp();
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::RegisterCallback(sptr<IVpnEventCallback> callback)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    for (auto iter = vpnEventCbList_.begin(); iter != vpnEventCbList_.end(); iter++) {
        if ((*iter)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            return NETMANAGER_EXT_ERR_OPERATION_FAILED;
        }
    }
    vpnEventCbList_.push_back(callback);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::UnregisterCallback(sptr<IVpnEventCallback> callback)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    for (auto iter = vpnEventCbList_.begin(); iter != vpnEventCbList_.end(); iter++) {
        if ((*iter)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            vpnEventCbList_.erase(iter);
            break;
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t VpnEventCallbackCollection::GetCallbackNum()
{
    std::shared_lock<std::shared_mutex> lock(vpnEventCbMutex_);
    return vpnEventCbList_.size();
}

NetworkVpnClient::NetworkVpnClient() : saStatusChangeListener_(nullptr)
{
    Subscribe();
}

NetworkVpnClient::~NetworkVpnClient()
{
    Unsubscribe();
    UnregisterVpnEventCbCollection();
#ifdef SUPPORT_SYSVPN
    UnregisterMultiVpnEventCbCollection();
#endif
}

NetworkVpnClient &NetworkVpnClient::GetInstance()
{
    static NetworkVpnClient instance;
    return instance;
}

void NetworkVpnClient::Subscribe()
{
    auto samgrProxy = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (samgrProxy != nullptr) {
        saStatusChangeListener_ = sptr<SystemAbilityListener>::MakeSptr();
        samgrProxy->SubscribeSystemAbility(COMM_VPN_MANAGER_SYS_ABILITY_ID, saStatusChangeListener_);
    }
}

void NetworkVpnClient::Unsubscribe()
{
    if (saStatusChangeListener_ != nullptr) {
        auto samgrProxy = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
        if (samgrProxy != nullptr) {
            samgrProxy->UnSubscribeSystemAbility(COMM_VPN_MANAGER_SYS_ABILITY_ID, saStatusChangeListener_);
        }
    }
}

void NetworkVpnClient::SystemAbilityListener::OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    switch (systemAbilityId) {
        case COMM_VPN_MANAGER_SYS_ABILITY_ID: {
            ffrt::submit([this] {
                NetworkVpnClient::GetInstance().SetVpnSaState(true);
                NetworkVpnClient::GetInstance().RegisterVpnEventCbCollection();
#ifdef SUPPORT_SYSVPN
                NetworkVpnClient::GetInstance().RegisterMultiVpnEventCbCollection();
#endif
            });
            break;
        }
        default:
            break;
    }
}

void NetworkVpnClient::SystemAbilityListener::OnRemoveSystemAbility(
    int32_t systemAbilityId, const std::string &deviceId)
{
    switch (systemAbilityId) {
        case COMM_VPN_MANAGER_SYS_ABILITY_ID:
            NetworkVpnClient::GetInstance().SetVpnSaState(false);
            break;
        default:
            break;
    }
}

int32_t NetworkVpnClient::Prepare(bool &isExistVpn, bool &isRun, std::string &pkg)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("Prepare proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->Prepare(isExistVpn, isRun, pkg);
}

int32_t NetworkVpnClient::Protect(int32_t socketFd, bool isVpnExtCall)
{
    if (socketFd <= 0) {
        NETMGR_EXT_LOG_E("Invalid socket file discriptor");
        return NETWORKVPN_ERROR_INVALID_FD;
    }

    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("Protect proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    int32_t result = proxy->Protect(isVpnExtCall);
    if (result != NETMANAGER_EXT_SUCCESS) {
        return result;
    }
    nmd::FwmarkClient fwmarkClient;
    int32_t protectResult = fwmarkClient.ProtectFromVpn(socketFd);
    if (protectResult == NETMANAGER_ERROR) {
        return NETWORKVPN_ERROR_INVALID_FD;
    }
    return protectResult;
}

bool NetworkVpnClient::GetTunIfName(int32_t fd, char *ifName, uint32_t ifNameLen)
{
    if (fd < 0 || ifName == nullptr || ifNameLen < IFNAMSIZ) {
        return false;
    }
    struct ifreq ifr = {};
    if (ioctl(fd, TUNGETIFF, &ifr) < 0) {
        NETMGR_EXT_LOG_E("TUNGETIFF tunfd[%{public}d] failed, errno: %{public}d", fd, errno);
        return false;
    }
    if (strcpy_s(ifName, ifNameLen, ifr.ifr_name) != EOK) {
        NETMGR_EXT_LOG_E("copy tun ifname failed");
        return false;
    }
    return true;
}

void NetworkVpnClient::CloseTunFd()
{
    std::lock_guard lock(tunFdMutex_);
    CloseTunFdLocked();
}

void NetworkVpnClient::CloseTunFdLocked()
{
    if (tunFd_ >= 0) {
        NETMGR_EXT_LOG_I("close tunfd[%{public}d] of vpn interface", tunFd_.load());
        close(tunFd_);
        tunFd_ = INVALID_TUN_FD;
    }
}

int32_t NetworkVpnClient::SetUpVpn(sptr<VpnConfig> config,
    int32_t &tunFd, bool isVpnExtCall, bool isInternalChannel)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("SetUpVpn param config is nullptr");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("SetUpVpn proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    NETMGR_EXT_LOG_I("enter SetUpVpn %{public}d, %{public}d", isVpnExtCall, isInternalChannel);
    VpnConfigRawData rawdata;
    if (!rawdata.SerializeFromVpnConfig(*config)) {
        NETMGR_EXT_LOG_E("SetUpVpn SerializeFromVpnConfig fail");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    int32_t result = proxy->SetUpVpn(rawdata, isVpnExtCall, isInternalChannel, tunFd);
    if (result != NETMANAGER_EXT_SUCCESS) {
        tunFd = INVALID_TUN_FD;
        return result;
    }
    std::unique_lock<std::shared_mutex> lock(clientVpnConfigmutex_);
    clientVpnConfig_.config = config;
    clientVpnConfig_.isVpnExtCall = isVpnExtCall;
    clientVpnConfig_.isInternalChannel = isInternalChannel;
    lock.unlock();
    {
        std::lock_guard tunFdLock(tunFdMutex_);
        CloseTunFdLocked();
        tunFd_ = tunFd;
    }
    if (tunFd < 0) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
#ifdef SUPPORT_SYSVPN
    if (!config->vpnId_.empty()) {
        return RegisterVpnEventCbInner(true);
    } else {
#endif // SUPPORT_SYSVPN
        return RegisterVpnEventCbInner(false);
#ifdef SUPPORT_SYSVPN
    }
#endif // SUPPORT_SYSVPN
}

int32_t NetworkVpnClient::UpdateVpnConfig(const sptr<VpnConfig> &config, uint32_t updateMask)
{
    if (config == nullptr || (updateMask & ~VPN_CONFIG_UPDATE_ALL) != 0) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig config or update mask is invalid");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig proxy is nullptr");
        return NETMANAGER_EXT_ERR_OPERATION_FAILED;
    }
    VpnConfigRawData rawdata;
    if (!rawdata.SerializeFromVpnConfig(*config)) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig SerializeFromVpnConfig failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    int32_t result = proxy->UpdateVpnConfig(rawdata, updateMask);
    if (result != NETMANAGER_EXT_SUCCESS) {
        if (result == NETMANAGER_EXT_ERR_PERMISSION_DENIED || result == NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL) {
            return result;
        }
        if (result == NETMANAGER_EXT_ERR_INVALID_PARAMETER || result == NETMANAGER_EXT_ERR_PARAMETER_ERROR) {
            return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
        }
        if (result == NETMANAGER_EXT_ERR_OPERATION_FAILED || result == NETMANAGER_EXT_ERR_GET_PROXY_FAIL) {
            return NETMANAGER_EXT_ERR_OPERATION_FAILED;
        }
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    std::unique_lock<std::shared_mutex> lock(clientVpnConfigmutex_);
    if (clientVpnConfig_.config != nullptr && clientVpnConfig_.config->vpnId_ == config->vpnId_) {
        auto merged = sptr<VpnConfig>::MakeSptr(*clientVpnConfig_.config);
        if (merged != nullptr) {
            MergeVpnConfigForUpdate(*merged, *config, updateMask);
            clientVpnConfig_.config = merged;
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnClient::DestroyVpn(bool isVpnExtCall)
{
    isVpnSetUp_ = false;
    CloseTunFd();
    if (vpnEventCallback_ != nullptr) {
        UnregisterVpnEvent(vpnEventCallback_);
    }
#ifdef SUPPORT_SYSVPN
    if (innerChlEventCallback_ != nullptr) {
        UnregisterMultiVpnEvent(innerChlEventCallback_);
    }
#endif // SUPPORT_SYSVPN
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DestroyVpn proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DestroyVpn(isVpnExtCall);
}

#ifdef SUPPORT_SYSVPN
int32_t NetworkVpnClient::GetVpnCertData(const int32_t certType, std::vector<int8_t> &certData)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetVpnCertData proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetVpnCertData(certType, certData);
}

int32_t NetworkVpnClient::DestroyVpn(const std::string &vpnId)
{
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("DestroyVpn vpnId is empty");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    isVpnSetUp_ = false;
    CloseTunFd();
    if (vpnEventCallback_ != nullptr) {
        UnregisterVpnEvent(vpnEventCallback_);
    }
    if (innerChlEventCallback_ != nullptr) {
        UnregisterMultiVpnEvent(innerChlEventCallback_);
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DestroyVpn proxy is nullptr");
        return NETMANAGER_ERR_SYSTEM_INTERNAL;
    }
    return proxy->DestroyVpn(vpnId);
}

int32_t NetworkVpnClient::SetUpVpn(const sptr<SysVpnConfig> &config, bool isVpnExtCall)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("SetUpVpn param config is nullptr");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("SetUpVpn proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    NETMGR_EXT_LOG_I("SetUpVpn id=%{public}s", config->vpnId_.c_str());
    return proxy->SetUpSysVpn(config, isVpnExtCall);
}

int32_t NetworkVpnClient::AddSysVpnConfig(sptr<SysVpnConfig> &config)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("AddSysVpnConfig config is null");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("AddSysVpnConfig proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->AddSysVpnConfig(config);
}

int32_t NetworkVpnClient::DeleteSysVpnConfig(const std::string &vpnId)
{
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("DeleteSysVpnConfig vpnId is empty");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("DeleteSysVpnConfig proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->DeleteSysVpnConfig(vpnId);
}

int32_t NetworkVpnClient::GetConnectedVpnAppInfo(std::vector<std::string> &bundleNameList)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetConnectedVpnAppInfo proxy is nullptr");
        return NETMANAGER_ERR_SYSTEM_INTERNAL;
    }
    return proxy->GetConnectedVpnAppInfo(bundleNameList);
}

int32_t NetworkVpnClient::GetSysVpnConfigList(std::vector<sptr<SysVpnConfig>> &vpnList)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetSysVpnConfigList proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetSysVpnConfigList(vpnList);
}

int32_t NetworkVpnClient::GetSysVpnConfig(sptr<SysVpnConfig> &config, const std::string &vpnId)
{
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("DeleteSysVpnConfig vpnId is empty");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetSysVpnConfig proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetSysVpnConfig(config, vpnId);
}

int32_t NetworkVpnClient::GetConnectedSysVpnConfig(sptr<SysVpnConfig> &config)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetConnectedSysVpnConfig proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetConnectedSysVpnConfig(config);
}

int32_t NetworkVpnClient::NotifyConnectStage(const std::string &stage, const int32_t &result)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("NotifyConnectStage proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->NotifyConnectStage(stage, result);
}

int32_t NetworkVpnClient::GetSysVpnCertUri(const int32_t certType, std::string &certUri)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetSysVpnCertUri proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetSysVpnCertUri(certType, certUri);
}

int32_t NetworkVpnClient::RegisterMultiVpnEvent(sptr<IVpnEventCallback> callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("RegisterMultiVpnEvent callback is null.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (multiVpnEventCbCollection_ == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    int ret = multiVpnEventCbCollection_->RegisterCallback(callback);
    if (ret == NETMANAGER_EXT_SUCCESS && multiVpnEventCbCollection_->GetCallbackNum() == 1) {
        RegisterMultiVpnEventCbCollection();
    }
    return ret;
}

int32_t NetworkVpnClient::UnregisterMultiVpnEvent(sptr<IVpnEventCallback> callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("UnregisterMultiVpnEvent callback is null.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (multiVpnEventCbCollection_ != nullptr) {
        int ret = multiVpnEventCbCollection_->UnregisterCallback(callback);
        if (ret == NETMANAGER_EXT_SUCCESS && multiVpnEventCbCollection_->GetCallbackNum() == 0) {
            UnregisterMultiVpnEventCbCollection();
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnClient::RegisterMultiVpnEventCbCollection()
{
    if (multiVpnEventCbCollection_ == nullptr || multiVpnEventCbCollection_->GetCallbackNum() == 0 || !saStart_) {
        return;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("RegisterMultiVpnEventCbCollection proxy is nullptr");
        return;
    }
    proxy->RegisterMultiVpnEvent(multiVpnEventCbCollection_);
}

void NetworkVpnClient::UnregisterMultiVpnEventCbCollection()
{
    if (multiVpnEventCbCollection_ != nullptr) {
        sptr<INetworkVpnService> proxy = GetProxy();
        if (proxy == nullptr) {
            NETMGR_EXT_LOG_E("UnregisterMultiVpnEventCbCollection proxy is nullptr");
            return;
        }
        proxy->UnregisterMultiVpnEvent(multiVpnEventCbCollection_);
    }
}

int32_t NetworkVpnClient::GetVpnConfigToAnco(std::vector<std::string> &dnsAddresses)
{
    if (!saStart_) {
        return NETMANAGER_EXT_SUCCESS;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetVpnConfigToAnco proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->GetVpnConfigToAnco(dnsAddresses);
}
#endif // SUPPORT_SYSVPN

#ifdef ENABLE_VPN_FOR_USER0
int32_t NetworkVpnClient::UpdateVpnPermission(const std::string &value)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("UpdateVpnPermission proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->UpdateVpnPermission(value);
}
#endif

int32_t NetworkVpnClient::GetConnectedVpnConfigList(int32_t userId, std::vector<sptr<VpnConfig>> &vpnConfigList)
{
    if (userId < 0) {
        NETMGR_EXT_LOG_E("GetConnectedVpnConfigList userId invalid: %{public}d", userId);
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (!saStart_) {
        // Service unavailable is not "no vpn": report an error so the caller
        // keeps its previous snapshot instead of caching an empty list. The
        // out param is deliberately left untouched on all error paths.
        NETMGR_EXT_LOG_D("GetConnectedVpnConfigList sa not started, return proxy fail");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetConnectedVpnConfigList proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    // The generated proxy appends to whatever vector it receives: pass a fresh
    // scratch vector and adopt it only on success, so the caller's out param is
    // either fully replaced by this call's result or left untouched on error.
    std::vector<sptr<VpnConfig>> result;
    int32_t ret = proxy->GetConnectedVpnConfigList(userId, result);
    if (ret == NETMANAGER_EXT_SUCCESS) {
        vpnConfigList = std::move(result);
    }
    return ret;
}

int32_t NetworkVpnClient::RegisterVpnEvent(sptr<IVpnEventCallback> callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("RegisterVpnEvent callback is null.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (vpnEventCbCollection_ == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    int ret = vpnEventCbCollection_->RegisterCallback(callback);
    if (ret == NETMANAGER_EXT_SUCCESS && vpnEventCbCollection_->GetCallbackNum() == 1) {
        RegisterVpnEventCbCollection();
    }
    return ret;
}

int32_t NetworkVpnClient::UnregisterVpnEvent(sptr<IVpnEventCallback> callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("UnregisterVpnEvent callback is null.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (vpnEventCbCollection_ != nullptr) {
        int ret = vpnEventCbCollection_->UnregisterCallback(callback);
        if (ret == NETMANAGER_EXT_SUCCESS && vpnEventCbCollection_->GetCallbackNum() == 0) {
            UnregisterVpnEventCbCollection();
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnClient::RegisterVpnEventCbCollection()
{
    if (vpnEventCbCollection_ == nullptr || vpnEventCbCollection_->GetCallbackNum() == 0 || !saStart_) {
        return;
    }
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("RegisterVpnEventCbCollection proxy is nullptr");
        return;
    }
    int32_t rc = proxy->RegisterVpnEvent(vpnEventCbCollection_);
    if (rc != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy RegisterVpnEvent failed");
    }
}

int32_t NetworkVpnClient::RegisterVpnEventCbInner(bool isMultivpn)
{
    if (isMultivpn) {
#ifdef SUPPORT_SYSVPN
        if (innerChlEventCallback_ == nullptr) {
            innerChlEventCallback_ = sptr<VpnSetUpEventCallback>::MakeSptr();
        }
        RegisterMultiVpnEvent(innerChlEventCallback_);
#endif
    } else {
        if (vpnEventCallback_ == nullptr) {
            vpnEventCallback_ = sptr<VpnSetUpEventCallback>::MakeSptr();
        }
        isVpnSetUp_ = true;
        RegisterVpnEvent(vpnEventCallback_);
    }
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnClient::UnregisterVpnEventCbCollection()
{
    if (vpnEventCbCollection_ != nullptr) {
        sptr<INetworkVpnService> proxy = GetProxy();
        if (proxy == nullptr) {
            NETMGR_EXT_LOG_E("UnregisterVpnEventCbCollection proxy is nullptr");
            return;
        }
        proxy->UnregisterVpnEvent(vpnEventCbCollection_);
    }
}

int32_t NetworkVpnClient::CreateVpnConnection(bool isVpnExtCall)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("CreateVpnConnection proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->CreateVpnConnection(isVpnExtCall);
}

sptr<INetworkVpnService> NetworkVpnClient::GetProxy()
{
    std::lock_guard lock(mutex_);
    if (networkVpnService_ != nullptr) {
        return networkVpnService_;
    }
    sptr<ISystemAbilityManager> sam = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (sam == nullptr) {
        NETMGR_EXT_LOG_E("get SystemAbilityManager failed");
        return nullptr;
    }
    sptr<IRemoteObject> remote = sam->GetSystemAbility(COMM_VPN_MANAGER_SYS_ABILITY_ID);
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("get Remote vpn service failed");
        return nullptr;
    }
    deathRecipient_ = new (std::nothrow) MonitorVpnServiceDead(*this);
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("deathRecipient_ is nullptr");
        return nullptr;
    }
    if ((remote->IsProxyObject()) && (!remote->AddDeathRecipient(deathRecipient_))) {
        NETMGR_EXT_LOG_E("add death recipient failed");
        return nullptr;
    }
    networkVpnService_ = iface_cast<INetworkVpnService>(remote);
    if (networkVpnService_ == nullptr) {
        NETMGR_EXT_LOG_E("get Remote service proxy failed");
        return nullptr;
    }
    return networkVpnService_;
}

void NetworkVpnClient::RecoverCallback()
{
    uint32_t count = 0;
    while (GetProxy() == nullptr && count < MAX_GET_SERVICE_COUNT) {
        std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_FOR_SERVICE_TIME_MS));
        count++;
    }
    auto proxy = GetProxy();
    std::shared_lock<std::shared_mutex> lock(clientVpnConfigmutex_);
    if (proxy != nullptr &&  clientVpnConfig_.config != nullptr) {
        VpnConfigRawData rawdata;
        if (!rawdata.SerializeFromVpnConfig(*clientVpnConfig_.config)) {
            NETMGR_EXT_LOG_E("SetUpVpn SerializeFromVpnConfig fail");
            return;
        }
        int32_t tunFd = INVALID_TUN_FD;
        int32_t result = proxy->SetUpVpn(rawdata,
            clientVpnConfig_.isVpnExtCall,  clientVpnConfig_.isInternalChannel, tunFd);
        if (result == NETMANAGER_EXT_SUCCESS && tunFd >= 0) {
            std::lock_guard tunFdLock(tunFdMutex_);
            char oldIfName[IFNAMSIZ] = {0};
            if (GetTunIfName(tunFd_.load(), oldIfName, IFNAMSIZ)) {
                // The old tun fd is still alive (e.g. netmanager restarted while netsysnative kept
                // the same vpn-tun device): the app-side tunnel is still working on it. Keep the old
                // fd and only drop the extra dup received in this recovery. Never close a working
                // fd in the recovery path, otherwise the data plane turns into a black hole.
                NETMGR_EXT_LOG_I("recover keep alive tunfd[%{public}d] ifname[%{public}s], drop tunfd[%{public}d]",
                    tunFd_.load(), oldIfName, tunFd);
                close(tunFd);
            } else {
                // The old tun fd is invalid (tun destroyed, or the fd number was closed and reused
                // by another open): adopt the new fd. Do not close the stale old number, otherwise
                // a reused fd owned by others may be closed by mistake.
                NETMGR_EXT_LOG_I("recover adopt new tunfd[%{public}d], stale tunfd[%{public}d]",
                    tunFd, tunFd_.load());
                tunFd_ = tunFd;
            }
        }
    }
    NETMGR_EXT_LOG_D("Get proxy %{public}s, count: %{public}u", proxy == nullptr ? "failed" : "success", count);
}

void NetworkVpnClient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("remote object is nullptr");
        return;
    }
    {
        std::lock_guard lock(mutex_);
        if (networkVpnService_ == nullptr) {
            NETMGR_EXT_LOG_E("networkVpnService_ is nullptr");
            return;
        }
        sptr<IRemoteObject> local = networkVpnService_->AsObject();
        if (local != remote.promote()) {
            NETMGR_EXT_LOG_E("proxy and stub is not same remote object");
            return;
        }
        local->RemoveDeathRecipient(deathRecipient_);
        networkVpnService_ = nullptr;
    }

    if (isVpnSetUp_) {
        NETMGR_EXT_LOG_D("on remote died recover callback");
        std::thread t([this]() {
            RecoverCallback();
        });
        std::string threadName = "networkvpnRecoverCallback";
        pthread_setname_np(t.native_handle(), threadName.c_str());
        t.detach();
    }
}

void NetworkVpnClient::multiUserSetUpEvent()
{
    isVpnSetUp_ = false;
    CloseTunFd();
    if (vpnEventCallback_ != nullptr) {
        UnregisterVpnEvent(vpnEventCallback_);
    }
}

int32_t NetworkVpnClient::GetSelfAppName(std::string &selfAppName, std::string &selfBundleName)
{
    auto proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("GetSelfAppName proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    return proxy->GetSelfAppName(selfAppName, selfBundleName);
}

void NetworkVpnClient::SetVpnSaState(bool state)
{
    saStart_ = state;
}

int32_t NetworkVpnClient::StartVpnExtensionAbility(AAFwk::Want want)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("StartVpnExtensionAbility proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->StartVpnExtensionAbility(want);
}

int32_t NetworkVpnClient::ConnectToVpnExtension(AAFwk::Want want)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("ConnectToVpnExtension proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->ConnectToVpnExtension(want);
}

int32_t NetworkVpnClient::StopVpnExtensionAbility(AAFwk::Want want)
{
    sptr<INetworkVpnService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("StopVpnExtensionAbility proxy is nullptr");
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    // LCOV_EXCL_STOP
    return proxy->StopVpnExtensionAbility(want);
}
} // namespace NetManagerStandard
} // namespace OHOS
