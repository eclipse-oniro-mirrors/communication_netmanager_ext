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
#include <deque>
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

#include "ffrt.h"

#include "mdns_common.h"
#include "mdns_client_resume.h"

namespace OHOS {
namespace NetManagerStandard {

namespace {
class MDnsDiscoveryDispatcher;
constexpr size_t MDNS_MAX_CLIENT_EVENT_QUEUE = 256;
constexpr size_t MDNS_MAX_CLIENT_KNOWN_SERVICES = 256;

enum class DiscoveryEntryState {
    STARTING,
    ACTIVE,
    STOPPING,
};

struct DiscoveryEntry {
    sptr<MDnsDiscoveryDispatcher> dispatcher = nullptr;
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    DiscoveryEntryState state = DiscoveryEntryState::ACTIVE;
};

class DiscoveryRegistry {
public:
    static DiscoveryRegistry &GetInstance()
    {
        static DiscoveryRegistry instance;
        return instance;
    }

    // Registry mutex only protects in-memory entries. No IPC / callback / dispatcher lock is held under it.
    std::mutex mutex;
    std::condition_variable cv;
    std::map<std::string, DiscoveryEntry> entries;
};

bool IsSameCallback(const sptr<IDiscoveryCallback> &lhs, const sptr<IDiscoveryCallback> &rhs)
{
    // LCOV_EXCL_START
    if (lhs == nullptr || rhs == nullptr || lhs->AsObject() == nullptr || rhs->AsObject() == nullptr) {
        return false;
    }
    // LCOV_EXCL_STOP
    return lhs->AsObject().GetRefPtr() == rhs->AsObject().GetRefPtr();
}

class MDnsDiscoveryDispatcher : public DiscoveryCallbackStub {
public:
    enum class CallbackAddResult {
        ADDED,
        DUPLICATED,
        RETRY,
    };

    enum class EventKind {
        START,
        STOP,
        FOUND,
        LOST,
    };

    explicit MDnsDiscoveryDispatcher(const std::string &serviceType) : serviceType_(serviceType) {}
    ~MDnsDiscoveryDispatcher() override = default;

    int32_t HandleStartDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return EnqueueEvent(EventKind::START, serviceInfo, retCode, nullptr);
    }

    int32_t HandleStopDiscover(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return EnqueueEvent(EventKind::STOP, serviceInfo, retCode, nullptr);
    }

    int32_t HandleServiceFound(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return EnqueueEvent(EventKind::FOUND, serviceInfo, retCode, nullptr);
    }

    int32_t HandleServiceLost(const MDnsServiceInfo &serviceInfo, int32_t retCode) override
    {
        return EnqueueEvent(EventKind::LOST, serviceInfo, retCode, nullptr);
    }

    // Attach another local callback to the active shared dispatcher and replay the current live service
    // snapshot to that callback only. Registration and snapshot capture are atomic under
    // stateMutex_ -> registry.mutex, matching EnqueueEvent's lock order.
    CallbackAddResult AddCallback(const sptr<IDiscoveryCallback> &cb)
    {
        bool needDrain = false;
        {
            std::lock_guard<ffrt::mutex> stateLock(stateMutex_);
            auto &registry = DiscoveryRegistry::GetInstance();
            std::lock_guard<std::mutex> registryLock(registry.mutex);
            for (const auto &entry : registry.entries) {
                for (const auto &registered : entry.second.callbacks) {
                    if (IsSameCallback(registered, cb)) {
                        return CallbackAddResult::DUPLICATED;
                    }
                }
            }
            auto iter = registry.entries.find(serviceType_);
            if (iter == registry.entries.end() || iter->second.dispatcher == nullptr ||
                iter->second.dispatcher.GetRefPtr() != this ||
                iter->second.state != DiscoveryEntryState::ACTIVE) {
                return CallbackAddResult::RETRY;
            }
            iter->second.callbacks.emplace_back(cb);
            if (!knownServices_.empty()) {
                DeliveryEvent event;
                event.kind = EventKind::FOUND;
                event.retCode = NETMANAGER_EXT_SUCCESS;
                event.callbacks.emplace_back(cb);
                event.replayServices.reserve(knownServices_.size());
                std::vector<const KnownService *> ordered;
                ordered.reserve(knownServices_.size());
                for (const auto &item : knownServices_) {
                    ordered.emplace_back(&item.second);
                }
                std::sort(ordered.begin(), ordered.end(),
                    [](const KnownService *lhs, const KnownService *rhs) { return lhs->order < rhs->order; });
                for (const auto *item : ordered) {
                    event.replayServices.emplace_back(item->serviceInfo);
                }
                needDrain = PushEventLocked(std::move(event));
            }
        }
        if (needDrain) {
            DrainEvents();
        }
        return CallbackAddResult::ADDED;
    }

    void ClearPendingEvents()
    {
        std::lock_guard<ffrt::mutex> stateLock(stateMutex_);
        eventQueue_.clear();
        overflowLogged_ = false;
    }

private:
    struct KnownService {
        MDnsServiceInfo serviceInfo;
        uint64_t order = 0;
    };

    struct DeliveryEvent {
        EventKind kind = EventKind::START;
        MDnsServiceInfo serviceInfo;
        int32_t retCode = NETMANAGER_EXT_SUCCESS;
        std::vector<sptr<IDiscoveryCallback>> callbacks;
        std::vector<MDnsServiceInfo> replayServices;
    };

    static std::string ServiceKey(const MDnsServiceInfo &serviceInfo)
    {
        return serviceInfo.type + MDNS_DOMAIN_SPLITER_STR + serviceInfo.name;
    }

    static bool IsReplayEvent(const DeliveryEvent &event)
    {
        return !event.replayServices.empty();
    }

    void UpdateKnownServicesLocked(EventKind kind, const MDnsServiceInfo &serviceInfo, int32_t retCode)
    {
        if (retCode != NETMANAGER_EXT_SUCCESS || (kind != EventKind::FOUND && kind != EventKind::LOST)) {
            return;
        }
        std::string key = ServiceKey(serviceInfo);
        if (kind == EventKind::LOST) {
            knownServices_.erase(key);
            if (knownServices_.size() < MDNS_MAX_CLIENT_KNOWN_SERVICES) {
                knownServiceLimitLogged_ = false;
            }
            return;
        }
        auto iter = knownServices_.find(key);
        if (iter == knownServices_.end() && knownServices_.size() >= MDNS_MAX_CLIENT_KNOWN_SERVICES) {
            auto oldest = std::min_element(knownServices_.begin(), knownServices_.end(),
                [](const auto &lhs, const auto &rhs) { return lhs.second.order < rhs.second.order; });
            if (oldest != knownServices_.end()) {
                knownServices_.erase(oldest);
            }
            if (!knownServiceLimitLogged_) {
                NETMGR_EXT_LOG_W("mdns_log known service snapshot reached limit:[%{public}zu], evict oldest",
                    MDNS_MAX_CLIENT_KNOWN_SERVICES);
                knownServiceLimitLogged_ = true;
            }
        }
        knownServices_[key] = KnownService{serviceInfo, ++knownServiceOrder_};
    }

    bool PushEventLocked(DeliveryEvent &&event)
    {
        if (eventQueue_.size() < MDNS_MAX_CLIENT_EVENT_QUEUE) {
            eventQueue_.emplace_back(std::move(event));
            return true;
        }
        bool coalesced = false;
        if (!IsReplayEvent(event)) {
            coalesced = TryCoalesceEventLocked(event);
        }
        if (coalesced) {
            return true;
        }
        if (!overflowLogged_) {
            NETMGR_EXT_LOG_W("mdns_log discovery event queue reached limit:[%{public}zu], coalesce/drop",
                MDNS_MAX_CLIENT_EVENT_QUEUE);
            overflowLogged_ = true;
        }
        if (IsReplayEvent(event)) {
            auto replayIt = std::find_if(eventQueue_.begin(), eventQueue_.end(),
                [](const DeliveryEvent &item) { return IsReplayEvent(item); });
            if (replayIt == eventQueue_.end()) {
                return false;
            }
            eventQueue_.erase(replayIt);
        } else {
            auto dropIt = std::find_if(eventQueue_.begin(), eventQueue_.end(),
                [](const DeliveryEvent &item) {
                    return !IsReplayEvent(item) &&
                        (item.kind == EventKind::FOUND || item.kind == EventKind::LOST);
                });
            if (dropIt == eventQueue_.end()) {
                return false;
            }
            eventQueue_.erase(dropIt);
        }
        eventQueue_.emplace_back(std::move(event));
        return true;
    }

    bool TryCoalesceEventLocked(const DeliveryEvent &event)
    {
        if ((event.kind != EventKind::FOUND && event.kind != EventKind::LOST) || IsReplayEvent(event) ||
            eventQueue_.empty()) {
            return false;
        }
        // Only merge with the adjacent tail event of the same kind/service. Searching the whole queue could
        // merge a new FOUND ahead of an intervening LOST and invert the final application state.
        auto &queued = eventQueue_.back();
        if (IsReplayEvent(queued) || queued.kind != event.kind || queued.retCode != event.retCode ||
            ServiceKey(queued.serviceInfo) != ServiceKey(event.serviceInfo)) {
            return false;
        }
        // Keep the newest service payload (port/TXT/host may have changed) while merging callbacks.
        queued.serviceInfo = event.serviceInfo;
        for (const auto &cb : event.callbacks) {
            auto iter = std::find_if(queued.callbacks.begin(), queued.callbacks.end(),
                [&cb](const sptr<IDiscoveryCallback> &item) { return IsSameCallback(item, cb); });
            if (iter == queued.callbacks.end()) {
                queued.callbacks.emplace_back(cb);
            }
        }
        return true;
    }

    int32_t EnqueueEvent(EventKind kind, const MDnsServiceInfo &serviceInfo, int32_t retCode,
        const sptr<IDiscoveryCallback> &target)
    {
        {
            std::lock_guard<ffrt::mutex> stateLock(stateMutex_);
            UpdateKnownServicesLocked(kind, serviceInfo, retCode);
            DeliveryEvent event;
            event.kind = kind;
            event.serviceInfo = serviceInfo;
            event.retCode = retCode;
            if (target != nullptr) {
                event.callbacks.emplace_back(target);
            } else {
                event.callbacks = GetCallbacks();
            }
            (void)PushEventLocked(std::move(event));
        }
        DrainEvents();
        return NETMANAGER_EXT_SUCCESS;
    }

    // Never hold stateMutex_ while invoking callbacks: a callback may re-enter StopDiscoverService,
    // which performs IPC that can synchronously deliver another callback into this dispatcher.
    void DrainEvents()
    {
        {
            std::lock_guard<ffrt::mutex> stateLock(stateMutex_);
            if (dispatching_) {
                return;
            }
            dispatching_ = true;
        }
        while (true) {
            DeliveryEvent event;
            {
                std::lock_guard<ffrt::mutex> stateLock(stateMutex_);
                if (eventQueue_.empty()) {
                    dispatching_ = false;
                    overflowLogged_ = false;
                    return;
                }
                event = std::move(eventQueue_.front());
                eventQueue_.pop_front();
            }
            if (IsReplayEvent(event)) {
                for (const auto &info : event.replayServices) {
                    for (const auto &cb : event.callbacks) {
                        if (!IsCallbackRegistered(cb)) {
                            continue;
                        }
                        cb->HandleServiceFound(info, event.retCode);
                    }
                }
                continue;
            }
            for (const auto &cb : event.callbacks) {
                if (!IsCallbackRegistered(cb)) {
                    continue;
                }
                switch (event.kind) {
                    case EventKind::START:
                        cb->HandleStartDiscover(event.serviceInfo, event.retCode);
                        break;
                    case EventKind::STOP:
                        cb->HandleStopDiscover(event.serviceInfo, event.retCode);
                        break;
                    case EventKind::FOUND:
                        cb->HandleServiceFound(event.serviceInfo, event.retCode);
                        break;
                    case EventKind::LOST:
                        cb->HandleServiceLost(event.serviceInfo, event.retCode);
                        break;
                }
            }
        }
    }

    bool IsCallbackRegistered(const sptr<IDiscoveryCallback> &cb) const
    {
        auto &registry = DiscoveryRegistry::GetInstance();
        std::lock_guard<std::mutex> lock(registry.mutex);
        auto iter = registry.entries.find(serviceType_);
        if (iter == registry.entries.end() || iter->second.dispatcher == nullptr ||
            iter->second.dispatcher.GetRefPtr() != this || iter->second.state == DiscoveryEntryState::STOPPING) {
            return false;
        }
        for (const auto &registered : iter->second.callbacks) {
            if (IsSameCallback(registered, cb)) {
                return true;
            }
        }
        return false;
    }

    std::vector<sptr<IDiscoveryCallback>> GetCallbacks() const
    {
        auto &registry = DiscoveryRegistry::GetInstance();
        std::lock_guard<std::mutex> lock(registry.mutex);
        auto iter = registry.entries.find(serviceType_);
        if (iter == registry.entries.end() || iter->second.dispatcher == nullptr ||
            iter->second.dispatcher.GetRefPtr() != this || iter->second.state == DiscoveryEntryState::STOPPING) {
            return {};
        }
        return iter->second.callbacks;
    }

    std::string serviceType_;
    mutable ffrt::mutex stateMutex_;
    bool dispatching_ = false;
    bool overflowLogged_ = false;
    bool knownServiceLimitLogged_ = false;
    uint64_t knownServiceOrder_ = 0;
    std::deque<DeliveryEvent> eventQueue_;
    std::map<std::string, KnownService> knownServices_;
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
    }
    if (ret == NETMANAGER_EXT_SUCCESS || ret == NET_MDNS_ERR_CALLBACK_NOT_FOUND ||
        ret == NET_MDNS_ERR_SERVICE_INSTANCE_NOT_FOUND) {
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
    while (true) {
        sptr<MDnsDiscoveryDispatcher> existingDispatcher = nullptr;
        sptr<MDnsDiscoveryDispatcher> newDispatcher = nullptr;
        {
            std::unique_lock<std::mutex> lock(registry.mutex);
            for (const auto &entry : registry.entries) {
                for (const auto &registered : entry.second.callbacks) {
                    if (IsSameCallback(registered, cb)) {
                        return NET_MDNS_ERR_CALLBACK_DUPLICATED;
                    }
                }
            }
            auto iter = registry.entries.find(serviceType);
            if (iter != registry.entries.end() && iter->second.state != DiscoveryEntryState::ACTIVE) {
                registry.cv.wait(lock, [&registry, &serviceType]() {
                    auto current = registry.entries.find(serviceType);
                    return current == registry.entries.end() ||
                           current->second.state == DiscoveryEntryState::ACTIVE;
                });
                continue;
            }
            if (iter != registry.entries.end()) {
                existingDispatcher = iter->second.dispatcher;
            } else {
                newDispatcher = sptr<MDnsDiscoveryDispatcher>(new (std::nothrow) MDnsDiscoveryDispatcher(serviceType));
                // LCOV_EXCL_START
                if (newDispatcher == nullptr) {
                    NETMGR_EXT_LOG_E("create discovery dispatcher failed");
                    return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
                }
                // LCOV_EXCL_STOP
                DiscoveryEntry entry;
                entry.dispatcher = newDispatcher;
                entry.callbacks.emplace_back(cb);
                entry.state = DiscoveryEntryState::STARTING;
                registry.entries.emplace(serviceType, std::move(entry));
            }
        }
        if (existingDispatcher != nullptr) {
            auto result = existingDispatcher->AddCallback(cb);
            if (result == MDnsDiscoveryDispatcher::CallbackAddResult::RETRY) {
                continue;
            }
            if (result == MDnsDiscoveryDispatcher::CallbackAddResult::DUPLICATED) {
                return NET_MDNS_ERR_CALLBACK_DUPLICATED;
            }
            return NETMANAGER_EXT_SUCCESS;
        }

        sptr<IMdnsService> proxy = GetProxy();
        // LCOV_EXCL_START
        if (proxy == nullptr) {
            NETMGR_EXT_LOG_E("MDnsClient::StartDiscoverService proxy is nullptr");
            {
                std::lock_guard<std::mutex> lock(registry.mutex);
                auto iter = registry.entries.find(serviceType);
                if (iter != registry.entries.end() && iter->second.dispatcher == newDispatcher) {
                    registry.entries.erase(iter);
                }
            }
            registry.cv.notify_all();
            return IPC_PROXY_ERR;
        }
        // LCOV_EXCL_STOP
        // Do not hold any registry lock while doing IPC. The STARTING entry makes concurrent Stop/Start
        // wait until the server-side registration result is known.
        int32_t ret = proxy->StartDiscoverService(serviceType, newDispatcher);
        {
            std::lock_guard<std::mutex> lock(registry.mutex);
            auto iter = registry.entries.find(serviceType);
            if (iter != registry.entries.end() && iter->second.dispatcher == newDispatcher) {
                if (ret == NETMANAGER_EXT_SUCCESS) {
                    // Persist resume state before ACTIVE becomes visible, so a concurrent Stop that
                    // waits for STARTING completion cannot remove the resume record before this write.
                    MDnsClientResume::GetInstance().SaveStartDiscoverService(serviceType, newDispatcher);
                    iter->second.state = DiscoveryEntryState::ACTIVE;
                } else {
                    registry.entries.erase(iter);
                }
            }
        }
        registry.cv.notify_all();
        if (ret != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("StartDiscoverService return code: [%{public}d]", ret);
            return ret;
        }
        return ret;
    }
}

int32_t MDnsClient::StopDiscoverService(const sptr<IDiscoveryCallback> &cb)
{
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is null");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }

    auto &registry = DiscoveryRegistry::GetInstance();
    while (true) {
        std::string serviceType;
        sptr<MDnsDiscoveryDispatcher> stoppedDispatcher = nullptr;
        {
            std::unique_lock<std::mutex> lock(registry.mutex);
            for (const auto &entry : registry.entries) {
                for (const auto &registered : entry.second.callbacks) {
                    if (IsSameCallback(registered, cb)) {
                        serviceType = entry.first;
                        break;
                    }
                }
                if (!serviceType.empty()) {
                    break;
                }
            }
            if (serviceType.empty()) {
                return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
            }
            auto entryIter = registry.entries.find(serviceType);
            if (entryIter == registry.entries.end()) {
                continue;
            }
            if (entryIter->second.state != DiscoveryEntryState::ACTIVE) {
                registry.cv.wait(lock, [&registry, &serviceType]() {
                    auto current = registry.entries.find(serviceType);
                    return current == registry.entries.end() ||
                           current->second.state == DiscoveryEntryState::ACTIVE;
                });
                continue;
            }
            auto &callbacks = entryIter->second.callbacks;
            auto cbIter = std::find_if(callbacks.begin(), callbacks.end(), [&cb](const sptr<IDiscoveryCallback> &item) {
                return IsSameCallback(item, cb);
            });
            if (cbIter == callbacks.end()) {
                return NET_MDNS_ERR_CALLBACK_NOT_FOUND;
            }
            callbacks.erase(cbIter);
            if (!callbacks.empty()) {
                return NETMANAGER_EXT_SUCCESS;
            }
            stoppedDispatcher = entryIter->second.dispatcher;
            entryIter->second.state = DiscoveryEntryState::STOPPING;
        }
        if (stoppedDispatcher != nullptr) {
            stoppedDispatcher->ClearPendingEvents();
        }

        sptr<IMdnsService> proxy = nullptr;
        {
            // Use the cached proxy only: the NAPI finalizer path must not trigger on-demand SA loading.
            std::lock_guard<std::mutex> lock(mutex_);
            proxy = mdnsService_;
        }
        if (proxy == nullptr) {
            NETMGR_EXT_LOG_E("MDnsClient::StopSearchingMDNS proxy is nullptr, clean local state only");
            {
                std::lock_guard<std::mutex> lock(registry.mutex);
                auto iter = registry.entries.find(serviceType);
                if (iter != registry.entries.end() && iter->second.dispatcher == stoppedDispatcher) {
                    registry.entries.erase(iter);
                }
            }
            registry.cv.notify_all();
            MDnsClientResume::GetInstance().RemoveStopDiscoverService(stoppedDispatcher);
            return NETMANAGER_EXT_SUCCESS;
        }
        // Never hold registry/dispatcher locks while doing IPC; the server may synchronously call back
        // HandleServiceLost during StopDiscoverService.
        int32_t ret = proxy->StopDiscoverService(stoppedDispatcher);
        if (ret == NETMANAGER_EXT_SUCCESS || ret == NET_MDNS_ERR_CALLBACK_NOT_FOUND) {
            if (ret != NETMANAGER_EXT_SUCCESS) {
                NETMGR_EXT_LOG_E("StopDiscoverService return code: [%{public}d]", ret);
            }
            {
                std::lock_guard<std::mutex> lock(registry.mutex);
                auto iter = registry.entries.find(serviceType);
                if (iter != registry.entries.end() && iter->second.dispatcher == stoppedDispatcher) {
                    registry.entries.erase(iter);
                }
            }
            registry.cv.notify_all();
            // Registration is gone (or already removed server side); drop the resume record so an
            // SA restart cannot revive a stopped/overwritten dispatcher.
            MDnsClientResume::GetInstance().RemoveStopDiscoverService(stoppedDispatcher);
            return ret;
        }
        // Transient/server failure: restore local state so the caller can retry Stop; keep resume record.
        NETMGR_EXT_LOG_E("StopDiscoverService return code: [%{public}d], restore local state for retry", ret);
        {
            std::lock_guard<std::mutex> lock(registry.mutex);
            auto iter = registry.entries.find(serviceType);
            if (iter != registry.entries.end() && iter->second.dispatcher == stoppedDispatcher &&
                iter->second.state == DiscoveryEntryState::STOPPING) {
                iter->second.callbacks.emplace_back(cb);
                iter->second.state = DiscoveryEntryState::ACTIVE;
            }
        }
        registry.cv.notify_all();
        return ret;
    }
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
    {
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
    }
    RestartResume();
}
} // namespace NetManagerStandard
} // namespace OHOS