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

#include "mdns_manager.h"

#include <unistd.h>

#include "discovery_callback_proxy.h"
#include "registration_callback_proxy.h"
#include "resolve_callback_proxy.h"
#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {
// LCOV_EXCL_START
MDnsManager &MDnsManager::GetInstance()
{
    static MDnsManager sInstance;
    return sInstance;
}

MDnsManager::MDnsManager()
{
    impl_->Init();
}

void MDnsManager::RestartMDnsProtocolImpl()
{
    NETMGR_EXT_LOG_D("mdns_log Network switching");
    impl_->Init();
    RestartDiscoverService();
    RestartRegisterService();
}

bool MDnsManager::IsSupportIpV6()
{
    return impl_->GetConfig().ipv6Support;
}

int32_t MDnsManager::RegisterService(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log RegisterService");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    MDnsProtocolImpl::Result result{.serviceName = serviceInfo.name,
                                    .serviceType = serviceInfo.type,
                                    .port = serviceInfo.port,
                                    .txt = serviceInfo.txtRecord};

    int32_t err = impl_->Register(result);
    impl_->AddTask([this, cb, serviceInfo, err]() {
        cb->HandleRegisterResult(serviceInfo, err);
        return true;
    });

    if (err == NETMANAGER_EXT_SUCCESS) {
        std::lock_guard<std::recursive_mutex> guard(registerMutex_);
        registerMap_.emplace(cb, serviceInfo);
    }
    return err;
}

int32_t MDnsManager::UnRegisterService(const sptr<IRegistrationCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log UnRegisterService");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    std::lock_guard<std::recursive_mutex> guard(registerMutex_);
    auto itr = registerMap_.find(cb);
    if (registerMap_.end() == itr) {
        NETMGR_EXT_LOG_W("mdns_log find registrer map failed");
        return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
    }

    int32_t err = impl_->UnRegister(itr->second.name + MDNS_DOMAIN_SPLITER_STR + itr->second.type);
    if (err == NETMANAGER_EXT_SUCCESS) {
        registerMap_.erase(itr);
    }
    return err;
}

void MDnsManager::RestartRegisterService()
{
    NETMGR_EXT_LOG_I("mdns_log RestartRegisterService");
    std::lock_guard<std::recursive_mutex> guard(registerMutex_);
    for (const auto &it : registerMap_) {
        if (it.first == nullptr || it.first->AsObject() == nullptr) {
            NETMGR_EXT_LOG_E("mdns_log RestartRegisterService callback is nullptr");
            continue;
        }
        auto serviceInfo = it.second;
        auto cb = it.first;
        int32_t err = impl_->UnRegister(serviceInfo.name + MDNS_DOMAIN_SPLITER_STR + serviceInfo.type);
        NETMGR_EXT_LOG_I("mdns_log RestartRegisterService UnRegister %{public}d", err);

        MDnsProtocolImpl::Result result{.serviceName = serviceInfo.name,
                                        .serviceType = serviceInfo.type,
                                        .port = serviceInfo.port,
                                        .txt = serviceInfo.txtRecord};
        err = impl_->Register(result);
        NETMGR_EXT_LOG_I("mdns_log RestartRegisterService Register %{public}d", err);
        impl_->AddTask([this, cb, serviceInfo, err]() {
            cb->HandleRegisterResult(serviceInfo, err);
            return true;
        });
    }
}

namespace {
int32_t CheckDiscoveryArguments(MDnsProtocolImpl &impl, const std::string &serviceType,
    const sptr<IDiscoveryCallback> &cb)
{
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (!IsTypeValid(serviceType)) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (!IsDomainValid(impl.Decorated(serviceType))) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    return NETMANAGER_EXT_SUCCESS;
}
} // namespace

int32_t MDnsManager::StartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log StartDiscoverService");
    int32_t ret = CheckDiscoveryArguments(*impl_, serviceType, cb);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        return ret;
    }

    {
        std::unique_lock<std::shared_mutex> guard(discoveryMutex_);
        if (discoveryMap_.find(cb) != discoveryMap_.end()) {
            return NET_MDNS_ERR_CALLBACK_DUPLICATED;
        }
        discoveryMap_.emplace(cb, serviceType);
    }
    return impl_->Discovery(serviceType, cb);
}

int32_t MDnsManager::StopDiscoverService(const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log StopDiscoverService");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::string key;
    {
        std::unique_lock<std::shared_mutex> guard(discoveryMutex_);
        auto local = discoveryMap_.find(cb);
        if (local == discoveryMap_.end()) {
            return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
        }
        key = local->second;
        discoveryMap_.erase(local);
    }
    return impl_->StopCbMap(key);
}

int32_t MDnsManager::CheckStartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    int32_t ret = CheckDiscoveryArguments(*impl_, serviceType, cb);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        return ret;
    }
    std::shared_lock<std::shared_mutex> guard(discoveryMutex_);
    if (discoveryMap_.find(cb) != discoveryMap_.end()) {
        return NET_MDNS_ERR_CALLBACK_DUPLICATED;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsManager::StopDiscoverServiceAtomic(const sptr<IDiscoveryCallback> &cb,
    std::vector<MDnsServiceInfo> &lostInfos)
{
    NETMGR_EXT_LOG_D("mdns_log StopDiscoverServiceAtomic");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::string key;
    {
        std::unique_lock<std::shared_mutex> guard(discoveryMutex_);
        auto local = discoveryMap_.find(cb);
        if (local == discoveryMap_.end()) {
            return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
        }
        key = local->second;
        discoveryMap_.erase(local);
    }
    lostInfos = impl_->StopCbMapSilentlyCollect(key);
    return NETMANAGER_SUCCESS;
}

int32_t MDnsManager::EraseDiscoverService(const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log EraseDiscoverService");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::string key;
    {
        std::unique_lock<std::shared_mutex> guard(discoveryMutex_);
        auto local = discoveryMap_.find(cb);
        if (local == discoveryMap_.end()) {
            return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
        }
        key = local->second;
        discoveryMap_.erase(local);
    }
    return impl_->StopCbMapSilently(key);
}

void MDnsManager::RestartDiscoverService()
{
    NETMGR_EXT_LOG_D("mdns_log RestartDiscoverService");
    std::shared_lock<std::shared_mutex> guard(discoveryMutex_);
    std::map<sptr<IDiscoveryCallback>, std::string, CompareSmartPointer> discoveryMap = discoveryMap_;
    guard.unlock();
    for (const auto &it : discoveryMap) {
        auto cb = it.first;
        if (cb == nullptr || cb->AsObject() == nullptr) {
            NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
            continue;
        }
        auto serviceType = it.second;
        impl_->StopCbMap(serviceType);
        impl_->Discovery(serviceType, cb);
    }
}

int32_t MDnsManager::ResolveService(const MDnsServiceInfo &serviceInfo, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log ResolveService");
    if (cb == nullptr || cb->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    std::string instance = serviceInfo.name + MDNS_DOMAIN_SPLITER_STR + serviceInfo.type;
    return impl_->ResolveInstance(instance, cb);
}

void MDnsManager::GetDumpMessage(std::string &message)
{
    message.append("mDNS Info:\n");
    auto config = impl_->GetConfig();
    message.append("\tIPv6 Support: " + std::to_string(config.ipv6Support) + "\n");
    message.append("\tAll Iface: " + std::to_string(config.configAllIface) + "\n");
    message.append("\tTop Domain: " + config.topDomain + "\n");
    message.append("\tHostname: " + config.hostname + "\n");
    message.append("\tImpl Service Count: " + std::to_string(impl_->GetSrvMapSize()) + "\n");
    size_t discoveryCount = 0;
    {
        std::shared_lock<std::shared_mutex> guard(discoveryMutex_);
        discoveryCount = discoveryMap_.size();
    }
    message.append("\tDiscovery Count: " + std::to_string(discoveryCount) + "\n");
}

bool MDnsManager::IsAvailableCallback(const sptr<IDiscoveryCallback> &cb)
{
    std::shared_lock<std::shared_mutex> guard(discoveryMutex_);
    return cb != nullptr && discoveryMap_.find(cb) != discoveryMap_.end();
}
// LCOV_EXCL_STOP
} // namespace NetManagerStandard
} // namespace OHOS