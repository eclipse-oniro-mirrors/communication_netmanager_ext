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

#ifndef VPN_CONNECTION_H
#define VPN_CONNECTION_H

#include <napi/native_api.h>

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr const char *VPN_EXT_MODULE_NAME = "net.vpnExtension";
constexpr const char *CREATE_VPN_CONNECTION = "createVpnConnection";
constexpr const char *START_VPN_EXTENSION = "startVpnExtensionAbility";
constexpr const char *CONNECT_TO_VPN_EXTENSION = "connectToVpnExtension";
constexpr const char *STOP_VPN_EXTENSION = "stopVpnExtensionAbility";
constexpr const char *UPDATE_VPN_AUTHORIZE = "updateVpnAuthorizedState";
constexpr const char *VPN_CONNECTION_EXT = "VpnConnectionExt";
constexpr const char *PREPARE = "prepare";
constexpr const char *SET_UP_EXT = "create";
constexpr const char *UPDATE_VPN_CONFIG_EXT = "updateVpnConfig";
constexpr const char *PROTECT_EXT = "protect";
constexpr const char *PROTECT_SYNC_EXT = "protectSync";
constexpr const char *DESTROY_EXT = "destroy";
constexpr const char *PROTECT_PROCESS_NET_EXT = "protectProcessNet";
constexpr const char *ON = "on";
constexpr const char *OFF = "off";
constexpr const char *VPNEXT_MODE_URI =
    "datashare:///com.ohos.settingsdata/entry/settingsdata/SETTINGSDATA?Proxy=true&key=vpnext_mode";
#ifdef SUPPORT_SYSVPN
constexpr const char *GENERATE_VPN_ID_EXT = "generateVpnId";
#endif // SUPPORT_SYSVPN
constexpr const char *CREATE_VPN_OBSERVER = "createVpnObserver";
constexpr const char *VPN_OBSERVER_EXT = "VpnObserverExt";
constexpr const char *EVENT_AUTHORIZATION = "authorizationResult";
constexpr const char *ON_AUTHORIZATION = "onAuthorizationResult";
constexpr const char *OFF_AUTHORIZATION = "offAuthorizationResult";
} // namespace

namespace VpnConnectionExt {
napi_value Prepare(napi_env env, napi_callback_info info);
napi_value SetUp(napi_env env, napi_callback_info info);
napi_value UpdateVpnConfig(napi_env env, napi_callback_info info);
napi_value Protect(napi_env env, napi_callback_info info);
napi_value ProtectSync(napi_env env, napi_callback_info info);
napi_value ProtectProcessNet(napi_env env, napi_callback_info info);
napi_value Destroy(napi_env env, napi_callback_info info);
napi_value On(napi_env env, napi_callback_info info);
napi_value Off(napi_env env, napi_callback_info info);
#ifdef SUPPORT_SYSVPN
napi_value GenerateVpnId(napi_env env, napi_callback_info info);
#endif // SUPPORT_SYSVPN
} // namespace VpnConnectionExt

namespace VpnObserverExt {
napi_value OnAuthorization(napi_env env, napi_callback_info info);
napi_value OffAuthorization(napi_env env, napi_callback_info info);
} // namespace VpnObserverExt
} // namespace NetManagerStandard
} // namespace OHOS
#endif // VPN_CONNECTION_H
