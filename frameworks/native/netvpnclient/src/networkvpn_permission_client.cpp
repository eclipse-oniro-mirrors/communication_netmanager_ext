/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "networkvpn_permission_client.h"

#include <mutex>

#include "iremote_object.h"
#include "iservice_registry.h"
#include "net_manager_constants.h"
#include "refbase.h"
#include "system_ability_definition.h"
#include "network_vpn_service_proxy.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
// Business error segment of netmanager, see net_manager_constants.h. Codes outside this range
// (e.g. 29189 dead object reported by the binder driver) are transport-level failures: the remote
// endpoint of the cached proxy is dead and the reply parcel was never written.
constexpr int32_t NETMANAGER_ERR_SEGMENT_BEGIN = 2200000;
constexpr int32_t NETMANAGER_ERR_SEGMENT_END = 2210000;

bool IsBusinessError(int32_t ret)
{
    return ret == NETMANAGER_EXT_ERR_PERMISSION_DENIED ||
        (ret >= NETMANAGER_ERR_SEGMENT_BEGIN && ret < NETMANAGER_ERR_SEGMENT_END);
}
} // namespace

int32_t RequestVpnPermission(int32_t uid, const std::string& bundleName, const std::string& abilityName,
    bool &isAuthorized)
{
    return NetworkVpnPermissionClient::GetInstance().RequestVpnPermission(uid, bundleName, abilityName, isAuthorized);
}

// Pimpl implementation - hide INetworkVpnService dependency in .cpp file.
// Note: this library is dlopen-ed into long-running system processes (e.g. foundation/AMS) via
// dlsym(RequestVpnPermission). Keep it dependency-minimal and intentionally free of logging so
// the exported surface and the so size stay unchanged.
class NetworkVpnPermissionClient::Impl {
public:
    // Death notification of SA 1155 (netmanager). After the netmanager process restarts, the local
    // proxy object kept by this client is still alive, but its remote endpoint points to the dead
    // stub, so every SendRequest fails immediately. Drop the cache here so that the next
    // GetProxy() fetches a fresh proxy from samgr. Same pattern as networkvpn_client.cpp.
    class VpnServiceDeathRecipient : public IRemoteObject::DeathRecipient {
    public:
        explicit VpnServiceDeathRecipient(Impl *impl) : impl_(impl) {}
        ~VpnServiceDeathRecipient() override = default;

        void OnRemoteDied(const wptr<IRemoteObject> &object) override
        {
            sptr<IRemoteObject> died = object.promote();
            if (impl_ == nullptr || died == nullptr) {
                return;
            }
            impl_->OnVpnServiceDied(died);
        }

    private:
        Impl *impl_ = nullptr;
    };

    sptr<INetworkVpnService> GetProxy()
    {
        // LCOV_EXCL_START
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (networkVpnService_ != nullptr) {
                return networkVpnService_;
            }
        }
        // samgr access is kept outside of the lock: no IPC under lock.
        auto sam = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
        if (sam == nullptr) {
            return nullptr;
        }
        sptr<IRemoteObject> remote = sam->GetSystemAbility(COMM_VPN_MANAGER_SYS_ABILITY_ID);
        if (remote == nullptr) {
            return nullptr;
        }
        auto proxy = iface_cast<INetworkVpnService>(remote);
        if (proxy == nullptr) {
            return nullptr;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (networkVpnService_ != nullptr) {
                // another thread already refreshed the cache
                return networkVpnService_;
            }
            networkVpnService_ = proxy;
            remoteObj_ = remote;
            deathRecipient_ = sptr<VpnServiceDeathRecipient>::MakeSptr(this);
        }
        // Register after the cache is committed. If the remote died just before the registration,
        // the binder driver triggers OnRemoteDied immediately and the cache is dropped again.
        if (remote->IsProxyObject() && !remote->AddDeathRecipient(deathRecipient_)) {
            // Keep the cached proxy: the transport-error check in RequestVpnPermission below is
            // the backstop which drops a dead proxy on the next call.
        }
        return networkVpnService_;
        // LCOV_EXCL_STOP
    }

    void OnVpnServiceDied(const sptr<IRemoteObject> &died)
    {
        // LCOV_EXCL_START
        std::lock_guard<std::mutex> lock(mutex_);
        if (died == nullptr || remoteObj_ != died) {
            // stale notification of a proxy which is no longer cached
            return;
        }
        networkVpnService_ = nullptr;
        remoteObj_ = nullptr;
        // LCOV_EXCL_STOP
    }

    void ResetProxyIfMatch(const sptr<INetworkVpnService> &proxy)
    {
        // LCOV_EXCL_START
        std::lock_guard<std::mutex> lock(mutex_);
        if (networkVpnService_ != nullptr && networkVpnService_ != proxy) {
            // another thread already refreshed the cache
            return;
        }
        networkVpnService_ = nullptr;
        remoteObj_ = nullptr;
        // LCOV_EXCL_STOP
    }

    ~Impl()
    {
        // LCOV_EXCL_START
        // Unregister the death recipient, paired with the registration in GetProxy().
        // Only reached on process exit: the client is a process-level singleton.
        if (remoteObj_ != nullptr && deathRecipient_ != nullptr) {
            remoteObj_->RemoveDeathRecipient(deathRecipient_);
        }
        // LCOV_EXCL_STOP
    }

    std::mutex mutex_;
    sptr<INetworkVpnService> networkVpnService_ = nullptr;
    sptr<IRemoteObject> remoteObj_ = nullptr;
    sptr<VpnServiceDeathRecipient> deathRecipient_ = nullptr;
};

NetworkVpnPermissionClient::NetworkVpnPermissionClient()
    : impl_(std::make_unique<Impl>())
{}

NetworkVpnPermissionClient::~NetworkVpnPermissionClient() = default;

NetworkVpnPermissionClient &NetworkVpnPermissionClient::GetInstance()
{
    static NetworkVpnPermissionClient instance;
    return instance;
}

int32_t NetworkVpnPermissionClient::RequestVpnPermission(int32_t uid, const std::string& bundleName,
    const std::string& abilityName, bool &isAuthorized)
{
    if (bundleName.empty()) {
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    // LCOV_EXCL_START
    // the success path needs the real vpn service via samgr; without real IPC it cannot
    // be covered by hermetic unit tests
    auto proxy = impl_->GetProxy();
    if (proxy == nullptr) {
        return NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    }
    int32_t ret = proxy->RequestVpnPermission(uid, bundleName, abilityName, isAuthorized);
    if (ret != NETMANAGER_EXT_SUCCESS && !IsBusinessError(ret)) {
        // Transport-level failure (e.g. 29189 dead object after a netmanager restart): the reply
        // was never written and isAuthorized keeps its pre-call value. Drop the dead proxy so the
        // next call fetches a fresh one from samgr instead of failing forever.
        impl_->ResetProxyIfMatch(proxy);
    }
    return ret;
    // LCOV_EXCL_STOP
}

} // namespace NetManagerStandard
} // namespace OHOS
