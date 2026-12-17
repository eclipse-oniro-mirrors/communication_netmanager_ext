/*
 * Copyright (C) 2023 Huawei Device Co., Ltd.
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

#include "mdns_client.h"

#include <algorithm>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <unistd.h>
#include <thread>
#include <utility>
#include <vector>

#include "discovery_callback_stub.h"
#include "if_system_ability_manager.h"
#include "iservice_registry.h"
#include "netmgr_ext_log_wrapper.h"
#include "system_ability_definition.h"
#include "mdns_service_proxy.h"

#include "mdns_common.h"
#include "mdns_client_resume.h"

namespace OHOS {
namespace NetManagerStandard {

namespace
{
struct DiscoveryEntry
{
    sptr<IDiscoveryCallback> dispatcher = nullptr;
    std::vector<sptr<IDiscoveryCallback>> callbacks;
};

class DiscoveryRegistry
{
public:
    static DiscoveryRegistry &GetInstance()
    {
        static DiscoveryRegistry instance;
        return instance;
    }

    std::shared_ptr<std::mutex> GetTypeMutex(const std::string &serviceType)
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto it = typeLocks.begin(); it != typeLocks.end();)
        {
            if (it->second.expired())
            {
                it = typeLocks.erase(it);
            }
            else
            {
                ++it;
            }
        }
        auto &weak = typeLocks[serviceType];
        auto shared = weak.lock();
        if (shared == nullptr)
        {
            shared = std::make_shared<std::mutex>();
            weak = shared;
        }
        return shared;
    }

    // Lock order: per-type mutex -> mutex. Callbacks only take mutex.
    std::mutex mutex;
    std::map<std::string, DiscoveryEntry> entries;

private:
    std::map<std::string, std::weak_ptr<std::mutex>> typeLocks;
};

bool IsSameCallback(const sptr<IDiscoveryCallback> &lhs, const sptr<IDiscoveryCallback> &rhs)
{
    // LCOV_EXCL_START
    if (lhs == nullptr || rhs == nullptr || lhs->AsObject() == nullptr || rhs->AsObject() == nullptr)
    {
        return false;
    }
    // LCOV_EXCL_STOP
    return lhs->AsObject().GetRefPtr() == rhs->AsObject().GetRefPtr();
}

class MDnsDiscoveryDispatcher : public DiscoveryCallbackStub
{
public:
    explicit MDnsDiscoveryDispatcher(const std::string &serviceType) : serviceType_(serviceType) {}
    ~MDnsDiscoveryDispatcher() override = default;

    int32_t HandleStartDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return FanOut([&serviceInfo, retCode](const sptr<IDiscoveryCallback> &cb)
                    { cb->HandleStartDiscover(serviceInfo, retCode); });
    }

    int32_t HandleStopDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return FanOut([&serviceInfo, retCode](const sptr<IDiscoveryCallback> &cb)
                    { cb->HandleStopDiscover(serviceInfo, retCode); });
    }

    int32_t HandleServiceFound(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return FanOut([&serviceInfo, retCode](const sptr<IDiscoveryCallback> &cb)
                    { cb->HandleServiceFound(serviceInfo, retCode); });
    }

    int32_t HandleServiceLost(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return FanOut([&serviceInfo, retCode](const sptr<IDiscoveryCallback> &cb)
                    { cb->HandleServiceLost(serviceInfo, retCode); });
    }

private:
    template <typename Handler>
    int32_t FanOut(Handler &&handler) const
    {
        for (const auto &cb : GetCallbacks())
        {
            handler(cb);
        }
        return NETMANAGER_EXT_SUCCESS;
    }

    std::vector<sptr<IDiscoveryCallback>> GetCallbacks() const
    {
        auto &registry = DiscoveryRegistry::GetInstance();
        std::lock_guard<std::mutex> lock(registry.mutex);
        auto iter = registry.entries.find(serviceType_);
        if (iter == registry.entries.end())
        {
            return {};
        }
        return iter->second.callbacks;
    }

    std::string serviceType_;
};
} // namespace

MDnsClient::MDnsClient() : mdnsService_(nullptr) {}

MDnsClient::~MDnsClient()
{
    std::lock_guard lock(mutex_);
    NETMGR_EXT_LOG_E("~MDnsClient : Destroy MDnsClient");
    sptr<IMdnsService> proxy = GetProxy();
    if (proxy == nullptr) {
        return;
    }
 
    auto serviceRemote = proxy->AsObject();
    if (serviceRemote == nullptr) {
        return;
    }
    if (deathRecipient_) {
        serviceRemote->RemoveDeathRecipient(deathRecipient_);
    }
}

int32_t MDnsClient::RegisterService(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb)
{
    if (!(IsNameValid(serviceInfo.name) && IsTypeValid(serviceInfo.type) && IsPortValid(serviceInfo.port))) {
        NETMGR_EXT_LOG_E("RegisterService arguments are not valid");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    sptr<IMdnsService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("proxy is nullptr");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    int32_t ret = proxy->RegisterService(serviceInfo, cb);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("RegisterService return code: [%{public}d]", ret);
    } else {
        MDnsClientResume::GetInstance().SaveRegisterService(serviceInfo, cb);
    }
    return ret;
}

int32_t MDnsClient::UnRegisterService(const sptr<IRegistrationCallback> &cb)
{
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    sptr<IMdnsService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("MDnsClient::RemoveLocalService proxy is nullptr");
        return IPC_PROXY_ERR;
    }
    int32_t ret = proxy->UnRegisterService(cb);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("UnRegisterService return code: [%{public}d]", ret);
    } else {
        MDnsClientResume::GetInstance().RemoveRegisterService(cb);
    }
    return ret;
}

int32_t MDnsClient::StartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    if (!IsTypeValid(serviceType)) {
        NETMGR_EXT_LOG_E("arguments are not valid, [%{public}s]", serviceType.c_str());
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    auto &registry = DiscoveryRegistry::GetInstance();
    // Serialize check-create-IPC-insert per service type so concurrent first starts share one dispatcher,
    // without blocking starts of other types during SA loading / IPC.
    auto typeMutex = registry.GetTypeMutex(serviceType);
    std::lock_guard<std::mutex> typeLock(*typeMutex);
    sptr<IDiscoveryCallback> dispatcher = nullptr;
    {
        std::lock_guard<std::mutex> lock(registry.mutex);
        for (const auto &entry : registry.entries) {
            for (const auto &registered : entry.second.callbacks) {
                if (IsSameCallback(registered, cb)) {
                    return NET_MDNS_ERR_CALLBACK_DUPLICATED;
                }
            }
        }
        auto iter = registry.entries.find(serviceType);
        if (iter != registry.entries.end()) {
            iter->second.callbacks.emplace_back(cb);
            return NETMANAGER_EXT_SUCCESS;
        }
        dispatcher = sptr<MDnsDiscoveryDispatcher>(new (std::nothrow) MDnsDiscoveryDispatcher(serviceType));
        // LCOV_EXCL_START
        if (dispatcher == nullptr) {
            NETMGR_EXT_LOG_E("create discovery dispatcher failed");
            return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
        }
        // LCOV_EXCL_STOP
    }

    sptr<IMdnsService> proxy = GetProxy();
    // LCOV_EXCL_START
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("MDnsClient::StartDiscoverService proxy is nullptr");
        return IPC_PROXY_ERR;
    }
    // LCOV_EXCL_STOP
    int32_t ret = proxy->StartDiscoverService(serviceType, dispatcher);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("StartDiscoverService return code: [%{public}d]", ret);
        return ret;
    }
    {
        std::lock_guard<std::mutex> lock(registry.mutex);
        DiscoveryEntry &entry = registry.entries[serviceType];
        entry.dispatcher = dispatcher;
        entry.callbacks.emplace_back(cb);
    }
    MDnsClientResume::GetInstance().SaveStartDiscoverService(serviceType, dispatcher);
    return ret;
}

int32_t MDnsClient::StopDiscoverService(const sptr<IDiscoveryCallback> &cb)
{
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    auto &registry = DiscoveryRegistry::GetInstance();
    sptr<IDiscoveryCallback> dispatcher = nullptr;
    std::string serviceType;
    {
        std::lock_guard<std::mutex> lock(registry.mutex);
        bool found = false;
        for (auto iter = registry.entries.begin(); iter != registry.entries.end(); ++iter) {
            auto &callbacks = iter->second.callbacks;
            auto cbIter = std::find_if(callbacks.begin(), callbacks.end(), [&cb](const sptr<IDiscoveryCallback> &item) {
                return IsSameCallback(item, cb);
            });
            if (cbIter == callbacks.end()) {
                continue;
            }
            found = true;
            callbacks.erase(cbIter);
            if (callbacks.empty()) {
                dispatcher = iter->second.dispatcher;
                serviceType = iter->first;
                registry.entries.erase(iter);
            }
            break;
        }
        if (!found) {
            return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
        }
    }
    if (dispatcher == nullptr) {
        return NETMANAGER_EXT_SUCCESS;
    }

    sptr<IMdnsService> proxy = nullptr;
    {
        // Use the cached proxy only: the NAPI finalizer path must not trigger on-demand SA loading.
        std::lock_guard<std::mutex> lock(mutex_);
        proxy = mdnsService_;
    }
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("MDnsClient::StopSearchingMDNS proxy is nullptr, clean local state only");
        MDnsClientResume::GetInstance().RemoveStopDiscoverService(dispatcher);
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t ret = proxy->StopDiscoverService(dispatcher);
    if (ret == NETMANAGER_EXT_SUCCESS || ret == NET_MDNS_ERR_CALLBACK_NOT_FOUND) {
        if (ret != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("StopDiscoverService return code: [%{public}d]", ret);
        }
        // Registration is gone (or already removed server side); drop the resume record so an
        // SA restart cannot revive a stopped/overwritten dispatcher.
        MDnsClientResume::GetInstance().RemoveStopDiscoverService(dispatcher);
        return ret;
    }
    // Transient/server failure: restore local state so the caller can retry Stop; keep resume record.
    NETMGR_EXT_LOG_E("StopDiscoverService return code: [%{public}d], restore local state for retry", ret);
    {
        std::lock_guard<std::mutex> lock(registry.mutex);
        auto iter = registry.entries.find(serviceType);
        // Only reachable when another Start of the same type races with this failed Stop.
        if (iter != registry.entries.end()) { // LCOV_EXCL_BR_LINE
            // LCOV_EXCL_START
            iter->second.callbacks.emplace_back(cb);
            return ret;
            // LCOV_EXCL_STOP
        }
        DiscoveryEntry entry;
        entry.dispatcher = dispatcher;
        entry.callbacks.emplace_back(cb);
        registry.entries[serviceType] = entry;
    }
    return ret;
}

int32_t MDnsClient::ResolveService(const MDnsServiceInfo &serviceInfo, const sptr<IResolveCallback> &cb)
{
    if (!(IsNameValid(serviceInfo.name) && IsTypeValid(serviceInfo.type))) {
        NETMGR_EXT_LOG_E("arguments are not valid");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    sptr<IMdnsService> proxy = GetProxy();
    if (proxy == nullptr) {
        NETMGR_EXT_LOG_E("MDnsClient::ResolveService proxy is nullptr");
        return IPC_PROXY_ERR;
    }

    int32_t ret = proxy->ResolveService(serviceInfo, cb);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("ResolveService return code: [%{public}d]", ret);
    }
    return ret;
}

sptr<IRemoteObject> MDnsClient::LoadSaOnDemand()
{
    sptr<ISystemAbilityManager> sam = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (sam == nullptr) {
        NETMGR_EXT_LOG_E("GetSystemAbilityManager failed");
        return nullptr;
    }
    sptr<IRemoteObject> result = sam->GetSystemAbility(COMM_MDNS_MANAGER_SYS_ABILITY_ID);
    if (result == nullptr) {
        NETMGR_EXT_LOG_E("GetSystemAbility failed");
        return nullptr;
    }
    return result;
}

sptr<IMdnsService> MDnsClient::GetProxy()
{
    std::lock_guard lock(mutex_);
    if (mdnsService_ != nullptr) {
        NETMGR_EXT_LOG_D("get proxy is ok");
        return mdnsService_;
    }
    sptr<IRemoteObject> remote = LoadSaOnDemand();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("get Remote service failed");
        return nullptr;
    }
    deathRecipient_ = new (std::nothrow) MDnsDeathRecipient(*this);
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("deathRecipient_ is nullptr");
        return nullptr;
    }
    if ((remote->IsProxyObject()) && (!remote->AddDeathRecipient(deathRecipient_))) {
        NETMGR_EXT_LOG_E("add death recipient failed");
        return nullptr;
    }
    mdnsService_ = iface_cast<IMdnsService>(remote);
    if (mdnsService_ == nullptr) {
        NETMGR_EXT_LOG_E("get Remote service proxy failed");
        if (remote->IsProxyObject() && deathRecipient_ != nullptr) {
            remote->RemoveDeathRecipient(deathRecipient_);
        }
        deathRecipient_ = nullptr;
        return nullptr;
    }
    return mdnsService_;
}

void MDnsClient::RestartResume()
{
    NETMGR_EXT_LOG_I("MDnsClient::RestartResume");
    std::thread t([this]() {
        MDnsClientResume::GetInstance().ReRegisterService();
        MDnsClientResume::GetInstance().RestartDiscoverService();
    });
    std::string threadName = "mdnsGetProxy";
    pthread_setname_np(t.native_handle(), threadName.c_str());
    t.detach();
}

void MDnsClient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    NETMGR_EXT_LOG_D("on remote died");
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("remote object is nullptr");
        return;
    }
    std::lock_guard lock(mutex_);
    if (mdnsService_ == nullptr) {
        NETMGR_EXT_LOG_E("mdnsService_ is nullptr");
        return;
    }
    sptr<IRemoteObject> local = mdnsService_->AsObject();
    if (local != remote.promote()) {
        NETMGR_EXT_LOG_E("proxy and stub is not same remote object");
        return;
    }
    local->RemoveDeathRecipient(deathRecipient_);
    mdnsService_ = nullptr;

    RestartResume();
}
} // namespace NetManagerStandard
} // namespace OHOS