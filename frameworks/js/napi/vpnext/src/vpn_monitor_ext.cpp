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

#include "vpn_monitor_ext.h"

#include <cstddef>
#include <string>

#include <napi/native_common.h>
#include <uv.h>

#include "module_template.h"
#include "napi_utils.h"
#include "netmanager_ext_log.h"
#include "networkvpn_client.h"
#include "want.h"
#include "want_params.h"
#include "ability_manager_client.h"
#include "extension_ability_info.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr const char *CONNECT = "connect";
constexpr const char *VPN_EXT_KEEPALIVE_PARAM = "systemProxyKeepalive";
constexpr int32_t PARAM_JUST_OPTIONS = 1;
constexpr int32_t PARAM_OPTIONS_AND_CALLBACK = 2;

void EventConnectCallback(uv_work_t *work, int status)
{
    if (work == nullptr) {
        NETMANAGER_EXT_LOGE("work is nullptr");
        return;
    }
    // LCOV_EXCL_START
    if (status == UV_ECANCELED) {
        /* the loop is closing, env and manager may already be destroyed, only clean up here */
        NETMGR_EXT_LOG_I("work is canceled, status: %{public}d", status);
        auto canceledWrapper = reinterpret_cast<UvWorkWrapper *>(work->data);
        if (canceledWrapper != nullptr) {
            delete reinterpret_cast<bool *>(canceledWrapper->data);
            delete canceledWrapper;
        }
        delete work;
        return;
    }
    // LCOV_EXCL_STOP
    auto workWrapper = reinterpret_cast<UvWorkWrapper *>(work->data);
    if (workWrapper == nullptr) {
        NETMANAGER_EXT_LOGE("workWrapper is nullptr");
        delete work;
        return;
    }
    bool *data = reinterpret_cast<bool *>(workWrapper->data);
    if (data == nullptr) {
        NETMANAGER_EXT_LOGE("isConnected is nullptr");
        delete workWrapper;
        delete work;
        return;
    }

    napi_env env = workWrapper->env;
    napi_handle_scope scope = NapiUtils::OpenScope(env);
    napi_value isConnected = NapiUtils::GetBoolean(env, *data);
    napi_value result = NapiUtils::CreateObject(env);
    NapiUtils::SetNamedProperty(env, result, "isConnected", isConnected);
    workWrapper->manager->Emit(CONNECT, std::make_pair(NapiUtils::GetUndefined(env), result));
    NapiUtils::CloseScope(env, scope);
    delete data;
    delete workWrapper;
    delete work;
}

bool CheckParamType(napi_env env, napi_value *params, size_t paramsCount)
{
    switch (paramsCount) {
        case PARAM_JUST_OPTIONS:
            return (NapiUtils::GetValueType(env, params[0]) == napi_string);
        case PARAM_OPTIONS_AND_CALLBACK:
            return ((NapiUtils::GetValueType(env, params[0]) == napi_string) &&
                    (NapiUtils::GetValueType(env, params[1]) == napi_function));
        default:
            return false;
    }
}
} // namespace

int32_t VpnEventCallback::OnVpnStateChanged(bool isConnected, const sptr<VpnState> &vpnState)
{
    auto manager = VpnMonitor::GetInstance().GetManager();
    bool *data = new bool(isConnected);
    manager->EmitByUv(CONNECT, reinterpret_cast<void *>(data), EventConnectCallback);
    return ERR_OK;
}

VpnMonitor &VpnMonitor::GetInstance()
{
    static VpnMonitor instance;
    return instance;
}

napi_value VpnMonitor::On(napi_env env, napi_callback_info info)
{
    if (!ParseParams(env, info)) {
        NETMANAGER_EXT_LOGE("parse failed");
        NAPI_CALL(env, napi_throw_error(env, "0", "parse failed"));
        return NapiUtils::GetUndefined(env);
    }
    Register(env);
    return NapiUtils::GetUndefined(env);
}

napi_value VpnMonitor::Off(napi_env env, napi_callback_info info)
{
    if (!ParseParams(env, info)) {
        NETMANAGER_EXT_LOGE("parse failed");
        NAPI_CALL(env, napi_throw_error(env, "0", "parse failed"));
        return NapiUtils::GetUndefined(env);
    }
    Unregister(env);
    return NapiUtils::GetUndefined(env);
}

bool VpnMonitor::ParseParams(napi_env env, napi_callback_info info)
{
    napi_value jsObject = nullptr;
    size_t paramsCount = MAX_PARAM_NUM;
    napi_value params[MAX_PARAM_NUM] = {nullptr};
    NAPI_CALL_BASE(env, napi_get_cb_info(env, info, &paramsCount, params, &jsObject, nullptr), false);

    if (!CheckParamType(env, params, paramsCount)) {
        return false;
    }
    if (!UnwrapManager(env, jsObject)) {
        return false;
    }
    const std::string event = NapiUtils::GetStringFromValueUtf8(env, params[0]);
    if (CONNECT != event) {
        NETMANAGER_EXT_LOGE("%{public}s event is error", event.c_str());
        return false;
    }
    if (paramsCount == PARAM_OPTIONS_AND_CALLBACK) {
        callback_ = params[1];
    } else {
        // LCOV_EXCL_START
        /* on("connect") without callback: drop the previously registered callback instead of reusing it */
        callback_ = nullptr;
        // LCOV_EXCL_STOP
    }
    return true;
}

bool VpnMonitor::UnwrapManager(napi_env env, napi_value jsObject)
{
    NAPI_CALL_BASE(env, napi_unwrap(env, jsObject, reinterpret_cast<void **>(&manager_)), false);
    if (manager_ == nullptr) {
        return false;
    }
    return true;
}

void VpnMonitor::Register(napi_env env)
{
    auto vpnClient = reinterpret_cast<NetworkVpnClient *>(manager_->GetData());
    if (vpnClient == nullptr) {
        NETMANAGER_EXT_LOGE("vpnClient is nullptr");
        return;
    }
    manager_->AddListener(env, CONNECT, callback_, false, false);

    if (eventCallback_ != nullptr) {
        vpnClient->UnregisterVpnEvent(eventCallback_);
    }
    eventCallback_ = new (std::nothrow) VpnEventCallback();
    if (nullptr == eventCallback_) {
        NETMANAGER_EXT_LOGE("eventCallback_ is nullptr");
        return;
    }
    vpnClient->RegisterVpnEvent(eventCallback_);
}

void VpnMonitor::Unregister(napi_env env)
{
    auto vpnClient = reinterpret_cast<NetworkVpnClient *>(manager_->GetData());
    if (vpnClient == nullptr) {
        NETMANAGER_EXT_LOGE("vpnClient is nullptr");
        return;
    }
    NETMANAGER_EXT_LOGI("SubEvent op=off_all kit=networkKit event=%{public}s", CONNECT);
    manager_->DeleteListener(CONNECT);
    vpnClient->UnregisterVpnEvent(eventCallback_);
}

bool VpnMonitor::ShowVpnDialog(const std::string &bundleName, const std::string &abilityName,
                               const std::string &appName)
{
    auto abmc = AAFwk::AbilityManagerClient::GetInstance();
    if (abmc == nullptr) {
        NETMANAGER_EXT_LOGE("GetInstance failed");
        return false;
    }

    AAFwk::Want cachedwant = VpnMonitor::GetInstance().GetCachedWant();
    if (cachedwant.GetElement().GetBundleName().empty()) {
        NETMANAGER_EXT_LOGE("GetCachedWant empty");
        return false;
    }
    AAFwk::WantParams cachedParams = cachedwant.GetParams();
    AAFwk::Want want;
    AAFwk::WantParams wantParams = want.GetParams();
    wantParams.SetParam("myParams", AAFwk::WantParamWrapper::Box(cachedParams));
    want.SetParams(wantParams);
    // VpnDialog forwards its top-level parameters when starting the VPN extension.
    want.SetParam(VPN_EXT_KEEPALIVE_PARAM, cachedwant.GetBoolParam(VPN_EXT_KEEPALIVE_PARAM, false));
    want.SetElementName(VPN_DIALOG_BUNDLENAME, "VpnServiceExtAbility");
    want.SetParam("bundleName", bundleName);
    want.SetParam("abilityName", abilityName + VPN_DIALOG_POSTFIX);
    want.SetParam("appName", appName);

    sptr<VpnMonitor::VpnAbilityConn> vpnAbilityConn_ = sptr<VpnMonitor::VpnAbilityConn>::MakeSptr();
    auto ret = abmc->ConnectAbility(want, vpnAbilityConn_, -1);
    if (ret != 0) {
        NETMANAGER_EXT_LOGE("connectAbility failed %{public}d", ret);
        return false;
    }
    /* Waiting for the user to click */
    NETMANAGER_EXT_LOGI("click done");
    return true;
}

void VpnMonitor::CacheCurrentWant(const AAFwk::Want &want)
{
    std::lock_guard<std::mutex> lock(wantMutex_);
    cachedWant_ = want;
    NETMANAGER_EXT_LOGI("CacheCurrentWant: cached want from %{public}s", want.GetElement().GetBundleName().c_str());
}

AAFwk::Want VpnMonitor::GetCachedWant()
{
    std::lock_guard<std::mutex> lock(wantMutex_);
    if (!cachedWant_.GetElement().GetBundleName().empty()) {
        NETMANAGER_EXT_LOGI("GetCachedWant: get cachedwant success");
        return cachedWant_;
    }
    return AAFwk::Want();
}
} // namespace NetManagerStandard
} // namespace OHOS
