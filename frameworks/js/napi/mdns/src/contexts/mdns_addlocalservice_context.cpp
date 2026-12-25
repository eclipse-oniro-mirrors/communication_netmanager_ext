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

#include "napi_utils.h"
#include "netmanager_ext_log.h"

#include "constant.h"
#include "mdns_addlocalservice_context.h"
#include "mdns_common.h"

namespace OHOS::NetManagerStandard {
std::map<std::string, sptr<IRegistrationCallback>> MDnsAddLocalServiceContext::registerCallbackMap_;
std::map<std::string, const void *> MDnsAddLocalServiceContext::removingCallbackKeys_;
std::mutex MDnsAddLocalServiceContext::registerCallbackMutex_;

MDnsAddLocalServiceContext::MDnsAddLocalServiceContext(napi_env env, std::shared_ptr<EventManager>& manager)
    : MDnsBaseContext(env, manager)
{
}

void MDnsAddLocalServiceContext::ParseParams(napi_value *params, size_t paramsCount)
{
    if (!CheckParamsType(params, paramsCount)) {
        SetNeedThrowException(true);
        SetErrorCode(NET_MDNS_ERR_ILLEGAL_ARGUMENT);
        return;
    }

    std::string bundleName = GetContextIdString(GetEnv(), params[ARG_NUM_0]);
    // LCOV_EXCL_START
    if (bundleName.empty()) {
        /* reject invalid context without a bundle name */
        NETMANAGER_EXT_LOGE("bundle name in context is empty");
        SetNeedThrowException(true);
        SetErrorCode(NET_MDNS_ERR_ILLEGAL_ARGUMENT);
        return;
    }
    // LCOV_EXCL_STOP
    ParseServiceInfo(GetEnv(), params[ARG_NUM_1]);
    std::string key = MakeObserverKey(bundleName, GetServiceInfo().name, GetServiceInfo().type);
    registerKey_ = key;

    std::lock_guard<std::mutex> lock(registerCallbackMutex_);
    auto iter = registerCallbackMap_.find(key);
    bool pendingRemove = removingCallbackKeys_.count(key) != 0;
    if (iter == registerCallbackMap_.end() || iter->second == nullptr || pendingRemove) {
        regObserver_ = new (std::nothrow) MDnsRegistrationObserver();
        if (regObserver_ == nullptr) {
            NETMANAGER_EXT_LOGE("new MDnsRegistrationObserver failed");
            SetParseOK(false);
            return;
        }
        // If a removal for the old observer is still in flight, replace the map entry with a fresh observer;
        // the remove completion compares pointers and will not erase this new entry.
        registerCallbackMap_[key] = regObserver_;
        removingCallbackKeys_.erase(key);
        createdObserver_ = true;
    } else {
        regObserver_ = iter->second;
    }

    if (paramsCount == PARAM_OPTIONS_AND_CALLBACK) {
        SetParseOK(SetCallback(params[ARG_NUM_2]) == napi_ok);
        return;
    }

    SetParseOK(true);
}

sptr<IRegistrationCallback> MDnsAddLocalServiceContext::GetObserver() const
{
    return regObserver_;
}

const void *MDnsAddLocalServiceContext::GetObserverIdentity(const sptr<IRegistrationCallback> &observer)
{
    if (observer == nullptr || observer->AsObject() == nullptr) {
        return nullptr;
    }
    return observer->AsObject().GetRefPtr();
}

std::string MDnsAddLocalServiceContext::MakeObserverKey(const std::string &bundleName, const std::string &name,
    const std::string &type)
{
    return std::to_string(bundleName.size()) + MDNS_HOSTPORT_SPLITER_STR + bundleName +
        MDNS_HOSTPORT_SPLITER_STR + std::to_string(name.size()) + MDNS_HOSTPORT_SPLITER_STR + name +
        MDNS_HOSTPORT_SPLITER_STR + std::to_string(type.size()) + MDNS_HOSTPORT_SPLITER_STR + type;
}

void MDnsAddLocalServiceContext::EraseRegisterCallback()
{
    if (!createdObserver_ || registerKey_.empty()) {
        return;
    }
    EraseRegisterCallback(registerKey_, regObserver_);
}

void MDnsAddLocalServiceContext::EraseRegisterCallback(const std::string &key,
    const sptr<IRegistrationCallback> &observer)
{
    if (key.empty() || observer == nullptr || observer->AsObject() == nullptr) {
        return;
    }
    const void *identity = GetObserverIdentity(observer);
    if (identity == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(registerCallbackMutex_);
    auto iter = registerCallbackMap_.find(key);
    if (iter != registerCallbackMap_.end() && GetObserverIdentity(iter->second) == identity) {
        registerCallbackMap_.erase(iter);
    }
    auto removing = removingCallbackKeys_.find(key);
    if (removing != removingCallbackKeys_.end() && removing->second == identity) {
        removingCallbackKeys_.erase(removing);
    }
}

void MDnsAddLocalServiceContext::CancelRemoveRegisterCallback(const std::string &key,
    const sptr<IRegistrationCallback> &observer)
{
    if (key.empty()) {
        return;
    }
    const void *identity = GetObserverIdentity(observer);
    if (identity == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(registerCallbackMutex_);
    auto removing = removingCallbackKeys_.find(key);
    if (removing != removingCallbackKeys_.end() && removing->second == identity) {
        removingCallbackKeys_.erase(removing);
    }
}

bool MDnsAddLocalServiceContext::CheckParamsType(napi_value *params, size_t paramsCount)
{
    bool bRet = false;
    if (paramsCount == PARAM_JUST_OPTIONS) {
        bRet = NapiUtils::GetValueType(GetEnv(), params[ARG_NUM_0]) == napi_object &&
               NapiUtils::GetValueType(GetEnv(), params[ARG_NUM_1]) == napi_object;
    } else if (paramsCount == PARAM_OPTIONS_AND_CALLBACK) {
        bRet = NapiUtils::GetValueType(GetEnv(), params[ARG_NUM_0]) == napi_object &&
               NapiUtils::GetValueType(GetEnv(), params[ARG_NUM_1]) == napi_object &&
               NapiUtils::GetValueType(GetEnv(), params[ARG_NUM_2]) == napi_function;
    }
    return bRet;
}
} // namespace OHOS::NetManagerStandard
