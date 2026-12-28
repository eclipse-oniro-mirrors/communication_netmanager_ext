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

#include <shared_mutex>
#include <vector>

#include "net_manager_constants.h"
#include "netmanager_ext_log.h"

#include "constant.h"
#include "mdns_callback_observer.h"
#include "mdns_instances.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr size_t MDNS_MAX_PENDING_EVENTS = 256;
}

static int32_t ErrorCodeTrans(int32_t retCode)
{
    NETMANAGER_EXT_LOGE("ErrorCodeTrans init value %{public}d", retCode);
    switch (retCode) {
        case NET_MDNS_ERR_CALLBACK_DUPLICATED:
            [[fallthrough]];
        case NET_MDNS_ERR_CALLBACK_NOT_FOUND:
            return static_cast<int32_t>(MDnsErr::ALREADY_ACTIVE);
        default:
            return static_cast<int32_t>(MDnsErr::INTERNAL_ERROR);
    }
}

int32_t MDnsRegistrationObserver::HandleRegister(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsRegistrationObserver::HandleUnRegister(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsRegistrationObserver::HandleRegisterResult(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsDiscoveryObserver::HandleStartDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsDiscoveryObserver::HandleStopDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    return NETMANAGER_EXT_SUCCESS;
}

void MDnsDiscoveryObserver::EmitFoundEvent(MDnsDiscoveryInstance *discovery, const MDnsServiceInfo &serviceInfo)
{
    if (discovery == nullptr || discovery->GetEventManager() == nullptr) {
        return;
    }
    auto manager = discovery->GetEventManager();
    if (!manager->HasEventListener(EVENT_SERVICEFOUND)) {
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICEFOUND);
        return;
    }
    manager->EmitByUv(EVENT_SERVICEFOUND, new MDnsServiceInfo(serviceInfo), ServiceCallback);
}

void MDnsDiscoveryObserver::EmitLostEvent(MDnsDiscoveryInstance *discovery, const MDnsServiceInfo &serviceInfo)
{
    if (discovery == nullptr || discovery->GetEventManager() == nullptr) {
        return;
    }
    auto manager = discovery->GetEventManager();
    if (!manager->HasEventListener(EVENT_SERVICELOST)) {
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICELOST);
        return;
    }
    manager->EmitByUv(EVENT_SERVICELOST, new MDnsServiceInfo(serviceInfo), ServiceCallback);
}

uint64_t MDnsDiscoveryObserver::BeginStartDiscover()
{
    std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
    if (state_ == DiscoveryState::RUNNING || state_ == DiscoveryState::STARTING) {
        // Duplicate/overlapping start calls join the existing start session and must not clear its pending events.
        return 0;
    }
    state_ = DiscoveryState::STARTING;
    pendingEvents_.clear();
    return ++startGeneration_;
}

void MDnsDiscoveryObserver::EmitStartDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode,
    uint64_t startToken)
{
    std::shared_lock<std::shared_mutex> lock(MDnsDiscoveryInstance::discoverMutex_);
    MDnsDiscoveryInstance *mdnsDisdicover = MDnsDiscoveryInstance::GetDiscoveryInstance(this);
    if (mdnsDisdicover == nullptr || mdnsDisdicover->GetEventManager() == nullptr) {
        NETMANAGER_EXT_LOGE("can not find MDnsDiscoveryInstance handle");
        if (startToken != 0) {
            std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
            if (startToken == startGeneration_) {
                state_ = DiscoveryState::STOPPED;
                pendingEvents_.clear();
                ++startGeneration_;
            }
        }
        return;
    }
    auto manager = mdnsDisdicover->GetEventManager();

    std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
    bool ownsSession = false;
    if (startToken != 0 && startToken == startGeneration_) {
        ownsSession = true;
        if (retCode == NETMANAGER_EXT_SUCCESS) {
            state_ = DiscoveryState::RUNNING;
        } else {
            state_ = DiscoveryState::STOPPED;
            pendingEvents_.clear();
            ++startGeneration_;
        }
    } else if (startToken == 0 && retCode == NETMANAGER_EXT_SUCCESS && state_ == DiscoveryState::STARTING) {
        // A concurrent start that joined the in-flight session may be the IPC call that actually wins;
        // adopt it as the session owner and invalidate the other overlapping caller's token.
        ownsSession = true;
        state_ = DiscoveryState::RUNNING;
        ++startGeneration_;
    }
    // For a joined duplicate/stale start call, emit only its own discoveryStart result and never touch
    // the active session's state or pending queue.
    if (manager->HasEventListener(EVENT_SERVICESTART)) {
        if (retCode == NETMANAGER_EXT_SUCCESS) {
            manager->EmitByUv(EVENT_SERVICESTART, new MDnsServiceInfo(serviceInfo), ServiceCallback);
        } else {
            auto pair = new std::pair<int32_t, MDnsServiceInfo>(ErrorCodeTrans(retCode), serviceInfo);
            manager->EmitByUv(EVENT_SERVICESTART, pair, ServiceCallbackWithError);
        }
    } else {
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICESTART);
    }
    // Found/lost events observed while StartDiscoverService was in flight must be delivered even when the
    // application did not register a "discoveryStart" listener. Only a successful owned session flushes them.
    if (ownsSession && retCode == NETMANAGER_EXT_SUCCESS) {
        for (const auto &event : pendingEvents_) {
            if (event.lost) {
                EmitLostEvent(mdnsDisdicover, event.serviceInfo);
            } else {
                EmitFoundEvent(mdnsDisdicover, event.serviceInfo);
            }
        }
        pendingEvents_.clear();
    } else if (ownsSession) {
        pendingEvents_.clear();
    }
}

void MDnsDiscoveryObserver::EmitStopDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    std::shared_lock<std::shared_mutex> lock(MDnsDiscoveryInstance::discoverMutex_);
    MDnsDiscoveryInstance *mdnsDisdicover = MDnsDiscoveryInstance::GetDiscoveryInstance(this);
    if (mdnsDisdicover == nullptr || mdnsDisdicover->GetEventManager() == nullptr) {
        NETMANAGER_EXT_LOGE("can not find MDnsDiscoveryInstance handle");
        return;
    }
    auto manager = mdnsDisdicover->GetEventManager();
    if (!manager->HasEventListener(EVENT_SERVICESTOP)) {
        {
            std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
            if (retCode == NETMANAGER_EXT_SUCCESS || retCode == NET_MDNS_ERR_CALLBACK_NOT_FOUND) {
                state_ = DiscoveryState::STOPPED;
                pendingEvents_.clear();
                ++startGeneration_;
            }
        }
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICESTOP);
        return;
    }
    {
        std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
        // A failed Stop keeps the discovery active (client restores its callback), so only transition to
        // STOPPED for terminal results.
        if (retCode == NETMANAGER_EXT_SUCCESS || retCode == NET_MDNS_ERR_CALLBACK_NOT_FOUND) {
            state_ = DiscoveryState::STOPPED;
            pendingEvents_.clear();
            ++startGeneration_;
        }
        if (retCode == NETMANAGER_EXT_SUCCESS) {
            manager->EmitByUv(EVENT_SERVICESTOP, new MDnsServiceInfo(serviceInfo), ServiceCallback);
        } else {
            auto pair = new std::pair<int32_t, MDnsServiceInfo>(ErrorCodeTrans(retCode), serviceInfo);
            manager->EmitByUv(EVENT_SERVICESTOP, pair, ServiceCallbackWithError);
        }
    }
}

int32_t MDnsDiscoveryObserver::HandleServiceFound(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    (void)retCode;
    std::shared_lock<std::shared_mutex> lock(MDnsDiscoveryInstance::discoverMutex_);
    MDnsDiscoveryInstance *mdnsDisdicover = MDnsDiscoveryInstance::GetDiscoveryInstance(this);
    if (mdnsDisdicover == nullptr || mdnsDisdicover->GetEventManager() == nullptr) {
        NETMANAGER_EXT_LOGE("can not find MDnsDiscoveryInstance handle");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto manager = mdnsDisdicover->GetEventManager();
    if (!manager->HasEventListener(EVENT_SERVICEFOUND)) {
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICEFOUND);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
    if (state_ == DiscoveryState::STARTING) {
        if (pendingEvents_.size() >= MDNS_MAX_PENDING_EVENTS) {
            pendingEvents_.pop_front();
        }
        pendingEvents_.push_back(PendingEvent{false, serviceInfo});
        return NETMANAGER_EXT_SUCCESS;
    }
    if (state_ == DiscoveryState::STOPPED) {
        return NETMANAGER_EXT_SUCCESS;
    }
    EmitFoundEvent(mdnsDisdicover, serviceInfo);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t MDnsDiscoveryObserver::HandleServiceLost(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    (void)retCode;
    std::shared_lock<std::shared_mutex> lock(MDnsDiscoveryInstance::discoverMutex_);
    MDnsDiscoveryInstance *mdnsDisdicover = MDnsDiscoveryInstance::GetDiscoveryInstance(this);
    if (mdnsDisdicover == nullptr || mdnsDisdicover->GetEventManager() == nullptr) {
        NETMANAGER_EXT_LOGE("can not find MDnsDiscoveryInstance handle");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto manager = mdnsDisdicover->GetEventManager();
    if (!manager->HasEventListener(EVENT_SERVICELOST)) {
        NETMANAGER_EXT_LOGE("no event listener find %{public}s", EVENT_SERVICELOST);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    std::lock_guard<ffrt::mutex> pendingLock(pendingMutex_);
    if (state_ == DiscoveryState::STARTING) {
        if (pendingEvents_.size() >= MDNS_MAX_PENDING_EVENTS) {
            pendingEvents_.pop_front();
        }
        pendingEvents_.push_back(PendingEvent{true, serviceInfo});
        return NETMANAGER_EXT_SUCCESS;
    }
    if (state_ == DiscoveryState::STOPPED) {
        return NETMANAGER_EXT_SUCCESS;
    }
    EmitLostEvent(mdnsDisdicover, serviceInfo);
    return NETMANAGER_EXT_SUCCESS;
}

napi_value CreateCallbackParam(const MDnsServiceInfo &serviceInfo, napi_env env)
{
    napi_value object = NapiUtils::CreateObject(env);
    NapiUtils::SetStringPropertyUtf8(env, object, SERVICEINFO_TYPE, serviceInfo.type);
    NapiUtils::SetStringPropertyUtf8(env, object, SERVICEINFO_NAME, serviceInfo.name);
    NapiUtils::SetInt32Property(env, object, SERVICEINFO_PORT, serviceInfo.port);

    napi_value eleObj = NapiUtils::CreateObject(env);
    NapiUtils::SetStringPropertyUtf8(env, eleObj, SERVICEINFO_ADDRESS, serviceInfo.addr);
    NapiUtils::SetInt32Property(env, eleObj, SERVICEINFO_PORT, serviceInfo.port);
    int32_t family = serviceInfo.family == MDnsServiceInfo::IPV6 ? 0 : 1;
    NapiUtils::SetInt32Property(env, eleObj, SERVICEINFO_FAMILY, family);

    NapiUtils::SetNamedProperty(env, object, SERVICEINFO_HOST, eleObj);
    return object;
}

napi_value MDnsDiscoveryObserver::CreateServiceWithError(napi_env env, void *data)
{
    auto pair = static_cast<std::pair<int32_t, MDnsServiceInfo> *>(data);
    napi_value obj = NapiUtils::CreateObject(env);
    NapiUtils::SetUint32Property(env, obj, ERRCODE, pair->first);
    napi_value infoObj = CreateCallbackParam(pair->second, env);
    NapiUtils::SetNamedProperty(env, obj, SERVICEINFO, infoObj);
    delete pair;
    return obj;
}

void MDnsDiscoveryObserver::ServiceCallbackWithError(uv_work_t *work, int32_t status)
{
    CallbackTemplate<CreateServiceWithError>(work, status);
}

napi_value MDnsDiscoveryObserver::CreateService(napi_env env, void *data)
{
    auto serviceInfo = static_cast<MDnsServiceInfo *>(data);
    napi_value obj = CreateCallbackParam(*serviceInfo, env);
    napi_value infoObj = CreateCallbackParam(*serviceInfo, env);
    NapiUtils::SetNamedProperty(env, obj, SERVICEINFO, infoObj);
    delete serviceInfo;
    return obj;
}

void MDnsDiscoveryObserver::ServiceCallback(uv_work_t *work, int32_t status)
{
    CallbackTemplate<CreateService>(work, status);
}

int32_t MDnsResolveObserver::HandleResolveResult(const MDnsServiceInfo &serviceInfo, int32_t retCode)
{
    NETMANAGER_EXT_LOGI("HandleResolveResult [%{public}s][%{public}s][%{public}d]", serviceInfo.name.c_str(),
                        serviceInfo.type.c_str(), serviceInfo.port);
    mutex_.lock();
    retCode_ = retCode;
    serviceInfo_ = serviceInfo;
    resolved_ = true;
    mutex_.unlock();
    cv_.notify_one();
    return NETMANAGER_EXT_SUCCESS;
}
} // namespace NetManagerStandard
} // namespace OHOS
