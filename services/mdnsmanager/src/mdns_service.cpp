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

#include "mdns_service.h"
#include "net_conn_client.h"

#include <sys/time.h>

#include "errorcode_convertor.h"
#include "hisysevent.h"
#include "ipc_skeleton.h"
#include "netmgr_ext_log_wrapper.h"
#include "system_ability_definition.h"
#include "iservice_registry.h"

namespace OHOS {
namespace NetManagerStandard {

namespace {
constexpr const char *NET_MDNS_REQUEST_FAULT = "NET_MDNS_REQUEST_FAULT";
constexpr const char *NET_MDNS_REQUEST_BEHAVIOR = "NET_MDNS_REQUEST_BEHAVIOR";

constexpr const char *EVENT_KEY_REQUEST_TYPE = "TYPE";
constexpr const char *EVENT_KEY_REQUEST_DATA = "DATA";
constexpr const char *EVENT_KEY_ERROR_TYPE = "ERROR_TYPE";
constexpr const char *EVENT_KEY_ERROR_MSG = "ERROR_MSG";

constexpr const char *EVENT_DATA_CALLBACK = "callback";
constexpr int32_t UNLOAD_IMMEDIATELY = 0;

using HiSysEvent = OHOS::HiviewDFX::HiSysEvent;

struct EventInfo {
    int32_t type = 0;
    std::string data;
    int32_t errorType = 0;
};

void SendRequestEvent(const EventInfo &eventInfo)
{
    static NetBaseErrorCodeConvertor convertor;
    auto code = eventInfo.errorType;
    if (code == NETMANAGER_EXT_SUCCESS) {
        HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, NET_MDNS_REQUEST_BEHAVIOR,
                        HiSysEvent::EventType::BEHAVIOR, EVENT_KEY_REQUEST_TYPE, eventInfo.type, EVENT_KEY_REQUEST_DATA,
                        eventInfo.data);
    } else {
        HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, NET_MDNS_REQUEST_FAULT, HiSysEvent::EventType::FAULT,
                        EVENT_KEY_REQUEST_TYPE, eventInfo.type, EVENT_KEY_REQUEST_DATA, eventInfo.data,
                        EVENT_KEY_ERROR_TYPE, eventInfo.errorType, EVENT_KEY_ERROR_MSG,
                        convertor.ConvertErrorCode(code));
    }
}

void SendDiscoverStartEvent(const std::string &serviceType, int32_t err)
{
    EventInfo eventInfo;
    eventInfo.type = static_cast<int32_t>(IMdnsServiceIpcCode::COMMAND_START_DISCOVER_SERVICE);
    eventInfo.data = serviceType;
    eventInfo.errorType = err;
    SendRequestEvent(eventInfo);
}

bool IsValidCallback(const sptr<IDiscoveryCallback> &cb)
{
    if (cb == nullptr) {
        return false;
    }
    // LCOV_EXCL_START
    if (cb->AsObject() == nullptr) {
        return false;
    }
    // LCOV_EXCL_STOP
    return true;
}

bool IsValidCallback(const sptr<IRegistrationCallback> &cb)
{
    if (cb == nullptr) {
        return false;
    }
    // LCOV_EXCL_START
    if (cb->AsObject() == nullptr) {
        return false;
    }
    // LCOV_EXCL_STOP
    return true;
}
} // namespace

const bool REGISTER_LOCAL_RESULT_MDNS =
    SystemAbility::MakeAndRegisterAbility(DelayedSingleton<MDnsService>::GetInstance().get());

MDnsService::MDnsService()
    : SystemAbility(COMM_MDNS_MANAGER_SYS_ABILITY_ID, true), isRegistered_(false), state_(STATE_STOPPED)
{
}

MDnsService::~MDnsService()
{
    RemoveALLClientDeathRecipient();
    RemoveALLServiceDeathRecipient();
}

void MDnsService::OnStart()
{
    if (state_ == STATE_RUNNING) {
        NETMGR_EXT_LOG_D("mdns_log MDnsService the state is already running");
        return;
    }
    if (!Init()) {
        NETMGR_EXT_LOG_E("mdns_log MDnsService init failed");
        return;
    }
    state_ = STATE_RUNNING;
}

bool MDnsService::IsIdleForUnload()
{
    {
        std::lock_guard<std::mutex> autoLock(remoteMutex_);
        if (!remoteCallback_.empty()) {
            return false;
        }
    }
    {
        std::lock_guard<std::mutex> guard(discoverOpMutex_);
        if (!discoveryOwners_.empty()) {
            return false;
        }
    }
    {
        std::lock_guard<ffrt::mutex> ownerLock(registerOpMutex_);
        if (!registerOwners_.empty()) {
            return false;
        }
    }
    {
        std::lock_guard<std::mutex> serviceLock(serviceRemoteMutex_);
        if (!serviceRemoteCallback_.empty()) {
            return false;
        }
    }
    return true;
}

int32_t MDnsService::OnIdle(const SystemAbilityOnDemandReason &idleReason)
{
    if (!IsIdleForUnload()) {
        return NETMANAGER_ERROR;
    }
    return UNLOAD_IMMEDIATELY;
}

void MDnsService::OnStop()
{
    state_ = STATE_STOPPED;
    isRegistered_ = false;
}

bool MDnsService::Init()
{
    if (!REGISTER_LOCAL_RESULT_MDNS) {
        NETMGR_EXT_LOG_E("mdns_log mDnsService Register to local sa manager failed");
        return false;
    }
    if (!isRegistered_) {
        if (!Publish(DelayedSingleton<MDnsService>::GetInstance().get())) {
            NETMGR_EXT_LOG_E("mdns_log mDnsService Register to sa manager failed");
            return false;
        }
        isRegistered_ = true;
    }
    netStateCallback_ = sptr<NetInterfaceStateCallback>::MakeSptr();
    int32_t err = NetConnClient::GetInstance().RegisterNetInterfaceCallback(netStateCallback_);
    if (err != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("mdns_log Failed to register the NetInterfaceCallback, error code: [%{public}d]", err);
        return false;
    }

    if (deathRecipient_ == nullptr) {
        deathRecipient_ = sptr<MdnsCallbackDeathRecipient>::MakeSptr(*this);
    }
    if (serviceDeathRecipient_ == nullptr) {
        serviceDeathRecipient_ = sptr<MdnsServiceCallbackDeathRecipient>::MakeSptr(*this);
    }
    NETMGR_EXT_LOG_D("mdns_log Init mdns service OK");
    return true;
}

int32_t MDnsService::RegisterService(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb)
{
    if (!IsValidCallback(cb)) {
        NETMGR_EXT_LOG_E("callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    int32_t err = NETMANAGER_EXT_SUCCESS;
    bool overLimit = false;
    auto key = std::make_pair(uid, serviceInfo.name + MDNS_DOMAIN_SPLITER_STR + serviceInfo.type);
    std::unique_lock<ffrt::mutex> protocolLock(registerProtocolMutex_);
    {
        std::lock_guard<ffrt::mutex> guard(registerOpMutex_);
        auto iter = registerOwners_.find(key);
        if (iter == registerOwners_.end()) {
            size_t ownerCount = 0;
            for (const auto &owner : registerOwners_) {
                if (owner.first.first == uid) {
                    ++ownerCount;
                }
            }
            if (ownerCount >= MDNS_MAX_REGISTER_SERVICES_PER_UID) {
                NETMGR_EXT_LOG_W("mdns_log register service count of uid reached limit, service: [%{public}s]",
                    key.second.c_str());
                overLimit = true;
                err = NET_MDNS_ERR_UNKNOWN;
            }
        }
    }
    if (!overLimit) {
        // Owner-table lock is not held while protocol Register/Announce runs.
        err = MDnsManager::GetInstance().RegisterService(serviceInfo, cb, false);
        if (err != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("mdns_log manager call failed, error code: [%{public}d]", err);
        } else if (!AddServiceDeathRecipient(cb)) {
            NETMGR_EXT_LOG_E("mdns_log AddServiceDeathRecipient failed");
            (void)MDnsManager::GetInstance().UnRegisterService(cb);
            err = NET_MDNS_ERR_UNKNOWN;
        } else {
            std::lock_guard<ffrt::mutex> guard(registerOpMutex_);
            registerOwners_[key] = cb;
        }
    }
    MDnsManager::GetInstance().NotifyRegisterResult(serviceInfo, cb, err);
    EventInfo eventInfo;
    eventInfo.type = static_cast<int32_t>(IMdnsServiceIpcCode::COMMAND_REGISTER_SERVICE);
    eventInfo.data = serviceInfo.name + MDNS_DOMAIN_SPLITER_STR + serviceInfo.type + MDNS_HOSTPORT_SPLITER_STR +
                     std::to_string(serviceInfo.port);
    eventInfo.errorType = err;
    SendRequestEvent(eventInfo);
    return err;
}

int32_t MDnsService::UnRegisterService(const sptr<IRegistrationCallback> &cb)
{
    if (!IsValidCallback(cb)) {
        NETMGR_EXT_LOG_E("callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    int32_t err = NETMANAGER_EXT_SUCCESS;
    bool shouldUnload = false;
    std::unique_lock<ffrt::mutex> protocolLock(registerProtocolMutex_);
    // Protocol unregister is executed outside the owner-table lock.
    err = MDnsManager::GetInstance().UnRegisterService(cb);
    if (err != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("mdns_log manager call failed, error code: [%{public}d]", err);
    }
    {
        std::lock_guard<ffrt::mutex> guard(registerOpMutex_);
        if (err == NETMANAGER_EXT_SUCCESS || err == NET_MDNS_ERR_CALLBACK_NOT_FOUND ||
            err == NET_MDNS_ERR_SERVICE_INSTANCE_NOT_FOUND) {
            EraseRegisterOwner(cb);
            shouldUnload = EraseServiceDeathRecipient(cb) && registerOwners_.empty();
        }
    }
    EventInfo eventInfo;
    eventInfo.type = static_cast<int32_t>(IMdnsServiceIpcCode::COMMAND_UN_REGISTER_SERVICE);
    eventInfo.data = EVENT_DATA_CALLBACK;
    eventInfo.errorType = err;
    SendRequestEvent(eventInfo);
    protocolLock.unlock();
    if (shouldUnload && IsIdleForUnload()) {
        (void)UnloadSystemAbility();
    }
    return err;
}

bool MDnsService::UnloadSystemAbility()
{
    auto systemAbilityMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityMgr == nullptr) {
        return false;
    }
    int32_t ret = systemAbilityMgr->UnloadSystemAbility(COMM_MDNS_MANAGER_SYS_ABILITY_ID);
    return ret == NETMANAGER_EXT_SUCCESS;
}

void MDnsService::OnRemoteDied(const wptr<IRemoteObject> &remoteObject)
{
    NETMGR_EXT_LOG_D("mdns_log OnRemoteDied");
    sptr<IRemoteObject> diedRemoted = remoteObject.promote();
    if (diedRemoted == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log diedRemoted is null");
        return;
    }
    sptr<IDiscoveryCallback> cb = iface_cast<IDiscoveryCallback>(diedRemoted);
    StopDiscoverService(cb);
}

void MDnsService::OnServiceRemoteDied(const wptr<IRemoteObject> &remoteObject)
{
    NETMGR_EXT_LOG_D("mdns_log OnServiceRemoteDied");
    sptr<IRemoteObject> diedRemoted = remoteObject.promote();
    if (diedRemoted == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log diedRemoted is null");
        return;
    }
    sptr<IRegistrationCallback> cb = iface_cast<IRegistrationCallback>(diedRemoted);
    UnRegisterService(cb);
}

bool MDnsService::AddClientDeathRecipient(const sptr<IDiscoveryCallback> &cb)
{
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log deathRecipient is null");
        return false;
    }
    if (!IsValidCallback(cb)) {
        NETMGR_EXT_LOG_E("mdns_log cb is null");
        return false;
    }
    if (!cb->AsObject()->AddDeathRecipient(deathRecipient_)) {
        NETMGR_EXT_LOG_E("mdns_log AddClientDeathRecipient failed");
        return false;
    }
    std::lock_guard<std::mutex> autoLock(remoteMutex_);
    auto iter =
        std::find_if(remoteCallback_.cbegin(), remoteCallback_.cend(), [&cb](const sptr<IDiscoveryCallback> &item) {
            return item->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
        });
    if (iter == remoteCallback_.cend()) {
        remoteCallback_.emplace_back(cb);
    }
    return true;
}

bool MDnsService::EraseClientDeathRecipient(const sptr<IDiscoveryCallback> &cb, bool unload)
{
    (void)unload;
    if (!IsValidCallback(cb)) {
        return false;
    }
    {
        std::lock_guard<std::mutex> autoLock(remoteMutex_);
        auto iter =
            std::find_if(remoteCallback_.cbegin(), remoteCallback_.cend(),
            [&cb](const sptr<IDiscoveryCallback> &item) {
                return item->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
            });
        if (iter == remoteCallback_.cend()) {
            return false;
        }
        if (deathRecipient_ != nullptr) {
            cb->AsObject()->RemoveDeathRecipient(deathRecipient_);
        }
        remoteCallback_.erase(iter);
    }
    return true;
}

bool MDnsService::RemoveClientDeathRecipient(const sptr<IDiscoveryCallback> &cb)
{
    return EraseClientDeathRecipient(cb, true);
}

void MDnsService::RemoveALLClientDeathRecipient()
{
    {
        std::lock_guard<std::mutex> ownerLock(discoverOpMutex_);
        discoveryOwners_.clear();
    }
    std::lock_guard<std::mutex> autoLock(remoteMutex_);
    for (auto &item : remoteCallback_) {
        item->AsObject()->RemoveDeathRecipient(deathRecipient_);
    }
    remoteCallback_.clear();
    deathRecipient_ = nullptr;
}

bool MDnsService::AddServiceDeathRecipient(const sptr<IRegistrationCallback> &cb)
{
    if (serviceDeathRecipient_ == nullptr || cb == nullptr) {
        NETMGR_EXT_LOG_E("mdns_log serviceDeathRecipient or cb is null");
        return false;
    }
    std::lock_guard<std::mutex> autoLock(serviceRemoteMutex_);
    auto iter =
        std::find_if(serviceRemoteCallback_.cbegin(), serviceRemoteCallback_.cend(),
            [&cb](const sptr<IRegistrationCallback> &item) {
            return item->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
        });
    if (iter != serviceRemoteCallback_.cend()) {
        return true;
    }
    if (!cb->AsObject()->AddDeathRecipient(serviceDeathRecipient_)) {
        NETMGR_EXT_LOG_E("mdns_log AddServiceDeathRecipient failed");
        return false;
    }
    serviceRemoteCallback_.emplace_back(cb);
    return true;
}

void MDnsService::EraseRegisterOwner(const sptr<IRegistrationCallback> &cb)
{
    if (cb == nullptr) {
        return;
    }
    // LCOV_EXCL_START
    if (cb->AsObject() == nullptr) {
        return;
    }
    // LCOV_EXCL_STOP
    auto iter = std::find_if(registerOwners_.begin(), registerOwners_.end(),
        [&cb](const std::pair<const std::pair<int32_t, std::string>, sptr<IRegistrationCallback>> &item) {
            if (item.second == nullptr) {
                return false;
            }
            // LCOV_EXCL_START
            if (item.second->AsObject() == nullptr) {
                return false;
            }
            // LCOV_EXCL_STOP
            return item.second->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
        });
    if (iter != registerOwners_.end()) {
        registerOwners_.erase(iter);
    }
}

bool MDnsService::EraseServiceDeathRecipient(const sptr<IRegistrationCallback> &cb)
{
    if (cb == nullptr) {
        NETMGR_EXT_LOG_E("callback is nullptr");
        return false;
    }
    std::lock_guard<std::mutex> autoLock(serviceRemoteMutex_);
    auto iter =
        std::find_if(serviceRemoteCallback_.cbegin(), serviceRemoteCallback_.cend(),
            [&cb](const sptr<IRegistrationCallback> &item) {
            return item->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
        });
    if (iter == serviceRemoteCallback_.cend()) {
        return false;
    }
    cb->AsObject()->RemoveDeathRecipient(serviceDeathRecipient_);
    serviceRemoteCallback_.erase(iter);
    return serviceRemoteCallback_.empty();
}

void MDnsService::RemoveALLServiceDeathRecipient()
{
    {
        std::lock_guard<ffrt::mutex> ownerLock(registerOpMutex_);
        registerOwners_.clear();
    }
    std::lock_guard<std::mutex> autoLock(serviceRemoteMutex_);
    for (auto &item : serviceRemoteCallback_) {
        item->AsObject()->RemoveDeathRecipient(serviceDeathRecipient_);
    }
    serviceRemoteCallback_.clear();
    serviceDeathRecipient_ = nullptr;
}

int32_t MDnsService::StartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    if (!IsValidCallback(cb)) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        SendDiscoverStartEvent(serviceType, NET_MDNS_ERR_ILLEGAL_ARGUMENT);
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    int32_t err = NETMANAGER_EXT_SUCCESS;
    bool overLimit = false;
    {
        std::lock_guard<std::mutex> guard(discoverOpMutex_);
        auto key = std::make_pair(uid, serviceType);
        auto iter = discoveryOwners_.find(key);
        if (iter == discoveryOwners_.end()) {
            size_t ownerCount = 0;
            for (const auto &owner : discoveryOwners_) {
                if (owner.first.first == uid) {
                    ++ownerCount;
                }
            }
            if (ownerCount >= MDNS_MAX_DISCOVERY_TYPES_PER_UID) {
                NETMGR_EXT_LOG_W("mdns_log discovery type count of uid reached limit, serviceType: [%{public}s]",
                    serviceType.c_str());
                overLimit = true;
            }
        }
        if (!overLimit) {
            // Validate before touching state so a failed request keeps the old registration intact.
            err = MDnsManager::GetInstance().CheckStartDiscoverService(serviceType, cb);
        }
        sptr<IDiscoveryCallback> replacedCb = nullptr;
        if (!overLimit && err == NETMANAGER_EXT_SUCCESS && iter != discoveryOwners_.end() &&
            iter->second->AsObject().GetRefPtr() != cb->AsObject().GetRefPtr()) {
            replacedCb = iter->second;
            discoveryOwners_.erase(iter);
            MDnsManager::GetInstance().EraseDiscoverService(replacedCb);
            (void)EraseClientDeathRecipient(replacedCb, false);
        }
        if (!overLimit && err == NETMANAGER_EXT_SUCCESS) {
            err = MDnsManager::GetInstance().StartDiscoverService(serviceType, cb);
            if (err == NETMANAGER_EXT_SUCCESS && !AddClientDeathRecipient(cb)) {
                NETMGR_EXT_LOG_E("mdns_log add client death recipient failed");
                MDnsManager::GetInstance().EraseDiscoverService(cb);
                err = NET_MDNS_ERR_UNKNOWN;
            }
            if (err == NETMANAGER_EXT_SUCCESS) {
                discoveryOwners_[key] = cb;
            } else {
                NETMGR_EXT_LOG_E("mdns_log manager call failed, error code: [%{public}d]", err);
                if (replacedCb != nullptr) {
                    // LCOV_EXCL_START
                    if (MDnsManager::GetInstance().StartDiscoverService(serviceType, replacedCb) !=
                        NETMANAGER_EXT_SUCCESS) {
                        NETMGR_EXT_LOG_E("mdns_log restore replaced callback failed");
                        SendDiscoverStartEvent(serviceType, err);
                        return err;
                    }
                    // LCOV_EXCL_STOP
                    discoveryOwners_[key] = replacedCb;
                    (void)AddClientDeathRecipient(replacedCb);
                }
            }
        }
    }
    if (overLimit) {
        // Keep silent-success semantics for compatibility (no new error code),
        // but record a fault event so the drop is observable.
        SendDiscoverStartEvent(serviceType, NETMANAGER_EXT_ERR_OPERATION_FAILED);
        return NETMANAGER_EXT_SUCCESS;
    }
    SendDiscoverStartEvent(serviceType, err);
    return err;
}

int32_t MDnsService::StopDiscoverService(const sptr<IDiscoveryCallback> &cb)
{
    if (!IsValidCallback(cb)) {
        NETMGR_EXT_LOG_E("mdns_log callback is nullptr");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::vector<MDnsServiceInfo> lostInfos;
    int32_t err = NETMANAGER_EXT_SUCCESS;
    {
        // Owner removal and manager/protocol removal must be one atomic step against concurrent Start,
        // and no callback / IPC is allowed while holding discoverOpMutex_.
        std::lock_guard<std::mutex> guard(discoverOpMutex_);
        if (IsValidCallback(cb)) {
            auto iter = std::find_if(discoveryOwners_.begin(), discoveryOwners_.end(),
                [&cb](const std::pair<const std::pair<int32_t, std::string>, sptr<IDiscoveryCallback>> &item) {
                    return item.second->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
                });
            if (iter != discoveryOwners_.end()) {
                discoveryOwners_.erase(iter);
            }
        }
        err = MDnsManager::GetInstance().StopDiscoverServiceAtomic(cb, lostInfos);
    }
    if (err != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("mdns_log manager call failed, error code: [%{public}d]", err);
    }
    for (const auto &info : lostInfos) {
        cb->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
    }
    EventInfo eventInfo;
    eventInfo.type = static_cast<int32_t>(IMdnsServiceIpcCode::COMMAND_STOP_DISCOVER_SERVICE);
    eventInfo.data = EVENT_DATA_CALLBACK;
    eventInfo.errorType = err;
    SendRequestEvent(eventInfo);
    bool shouldUnload = RemoveClientDeathRecipient(cb);
    if (shouldUnload && IsIdleForUnload()) {
        (void)UnloadSystemAbility();
    }
    return err;
}

int32_t MDnsService::ResolveService(const MDnsServiceInfo &serviceInfo, const sptr<IResolveCallback> &cb)
{
    int32_t err = MDnsManager::GetInstance().ResolveService(serviceInfo, cb);
    if (err != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("mdns_log manager call failed, error code: [%{public}d]", err);
    }
    EventInfo eventInfo;
    eventInfo.type = static_cast<int32_t>(IMdnsServiceIpcCode::COMMAND_RESOLVE_SERVICE);
    eventInfo.data = serviceInfo.name + MDNS_DOMAIN_SPLITER_STR + serviceInfo.type;
    eventInfo.errorType = err;
    SendRequestEvent(eventInfo);
    return err;
}

int32_t MDnsService::Dump(int32_t fd, const std::vector<std::u16string> &args)
{
    NETMGR_EXT_LOG_D("mdns_log Start Dump, fd: %{public}d", fd);
    std::string result;
    MDnsManager::GetInstance().GetDumpMessage(result);
    int32_t ret = dprintf(fd, "%s\n", result.c_str());
    return ret < 0 ? NET_MDNS_ERR_WRITE_DUMP : NETMANAGER_EXT_SUCCESS;
}

} // namespace NetManagerStandard
} // namespace OHOS