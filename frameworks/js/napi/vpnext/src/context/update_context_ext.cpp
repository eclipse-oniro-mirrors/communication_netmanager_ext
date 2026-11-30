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

#include "update_context_ext.h"

#include "napi_utils.h"
#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
struct UpdateFieldInfo {
    const char *name;
    uint32_t bit;
};

constexpr UpdateFieldInfo UPDATE_FIELDS[] = {
    {"routes", VPN_CONFIG_UPDATE_ROUTES},
    {"dnsAddresses", VPN_CONFIG_UPDATE_DNS_ADDRESSES},
    {"searchDomains", VPN_CONFIG_UPDATE_SEARCH_DOMAINS},
    {"mtu", VPN_CONFIG_UPDATE_MTU},
    {"isIPv4Accepted", VPN_CONFIG_UPDATE_ACCEPT_IPV4},
    {"isIPv6Accepted", VPN_CONFIG_UPDATE_ACCEPT_IPV6},
    {"isInternal", VPN_CONFIG_UPDATE_IS_INTERNAL},
    {"isBlocking", VPN_CONFIG_UPDATE_IS_BLOCKING},
    {"trustedApplications", VPN_CONFIG_UPDATE_TRUSTED_APPLICATIONS},
    {"blockedApplications", VPN_CONFIG_UPDATE_BLOCKED_APPLICATIONS},
};

bool HasType(napi_env env, napi_value object, const char *name, napi_valuetype type)
{
    return !NapiUtils::HasNamedProperty(env, object, name) ||
        NapiUtils::GetValueType(env, NapiUtils::GetNamedProperty(env, object, name)) == type;
}

bool ValidateStringArray(napi_env env, napi_value object, const char *name)
{
    if (!NapiUtils::HasNamedProperty(env, object, name)) {
        return true;
    }
    napi_value array = NapiUtils::GetNamedProperty(env, object, name);
    if (!NapiUtils::IsArray(env, array)) {
        return false;
    }
    uint32_t length = NapiUtils::GetArrayLength(env, array);
    for (uint32_t index = 0; index < length; ++index) {
        if (NapiUtils::GetValueType(env, NapiUtils::GetArrayElement(env, array, index)) != napi_string) {
            return false;
        }
    }
    return true;
}

bool ValidateNetAddress(napi_env env, napi_value address)
{
    return NapiUtils::GetValueType(env, address) == napi_object &&
        HasType(env, address, "address", napi_string) &&
        NapiUtils::HasNamedProperty(env, address, "address") &&
        HasType(env, address, "family", napi_number) &&
        HasType(env, address, "port", napi_number);
}

bool ValidateLinkAddress(napi_env env, napi_value linkAddress)
{
    if (NapiUtils::GetValueType(env, linkAddress) != napi_object ||
        !NapiUtils::HasNamedProperty(env, linkAddress, "address") ||
        !NapiUtils::HasNamedProperty(env, linkAddress, "prefixLength") ||
        !HasType(env, linkAddress, "prefixLength", napi_number)) {
        return false;
    }
    return ValidateNetAddress(env, NapiUtils::GetNamedProperty(env, linkAddress, "address"));
}

bool ValidateRoute(napi_env env, napi_value route)
{
    if (NapiUtils::GetValueType(env, route) != napi_object ||
        !NapiUtils::HasNamedProperty(env, route, "destination") ||
        !NapiUtils::HasNamedProperty(env, route, "gateway") ||
        !ValidateLinkAddress(env, NapiUtils::GetNamedProperty(env, route, "destination")) ||
        !ValidateNetAddress(env, NapiUtils::GetNamedProperty(env, route, "gateway"))) {
        return false;
    }
    return HasType(env, route, "interface", napi_string) &&
        HasType(env, route, "hasGateway", napi_boolean) &&
        HasType(env, route, "isDefaultRoute", napi_boolean) &&
        HasType(env, route, "isExcludedRoute", napi_boolean);
}

bool ValidateObjectArray(napi_env env, napi_value config, const char *name, bool required,
    bool (*validator)(napi_env, napi_value))
{
    if (!NapiUtils::HasNamedProperty(env, config, name)) {
        return !required;
    }
    napi_value array = NapiUtils::GetNamedProperty(env, config, name);
    if (!NapiUtils::IsArray(env, array)) {
        return false;
    }
    uint32_t length = NapiUtils::GetArrayLength(env, array);
    if (required && length == 0) {
        return false;
    }
    for (uint32_t index = 0; index < length; ++index) {
        if (!validator(env, NapiUtils::GetArrayElement(env, array, index))) {
            return false;
        }
    }
    return true;
}

bool ValidateUpdateConfigTypes(napi_env env, napi_value config)
{
    if (NapiUtils::HasNamedProperty(env, config, "vpnType") ||
        NapiUtils::HasNamedProperty(env, config, "isLegacy") ||
        NapiUtils::HasNamedProperty(env, config, "isMetered") ||
        NapiUtils::HasNamedProperty(env, config, "isLocalNetworkRouted") ||
        !HasType(env, config, "vpnId", napi_string) ||
        !HasType(env, config, "mtu", napi_number)) {
        return false;
    }
    constexpr const char *boolFields[] = {
        "isIPv4Accepted", "isIPv6Accepted", "isInternal", "isBlocking"
    };
    for (const auto *field : boolFields) {
        if (!HasType(env, config, field, napi_boolean)) {
            return false;
        }
    }
    if (!ValidateObjectArray(env, config, "addresses", true, ValidateLinkAddress) ||
        !ValidateObjectArray(env, config, "routes", false, ValidateRoute)) {
        return false;
    }
    constexpr const char *stringArrayFields[] = {
        "dnsAddresses", "searchDomains", "trustedApplications", "blockedApplications"
    };
    for (const auto *field : stringArrayFields) {
        if (!ValidateStringArray(env, config, field)) {
            return false;
        }
    }
    return true;
}
} // namespace

UpdateContext::UpdateContext(napi_env env, std::shared_ptr<EventManager> &manager) : SetUpContext(env, manager) {}

void UpdateContext::ParseParams(napi_value *params, size_t paramsCount)
{
    bool valid = params != nullptr && paramsCount == 1 &&
        NapiUtils::GetValueType(GetEnv(), params[0]) == napi_object;
    if (!valid || !ValidateUpdateConfigTypes(GetEnv(), params[0]) || !ParseVpnConfig(params, false) ||
        vpnConfig_ == nullptr || vpnConfig_->addresses_.empty()) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig parameters are invalid");
        SetNeedThrowException(true);
        SetErrorCode(NETMANAGER_EXT_ERR_INVALID_PARAMETER);
        return;
    }
    for (const auto &field : UPDATE_FIELDS) {
        if (NapiUtils::HasNamedProperty(GetEnv(), params[0], field.name)) {
            updateMask_ |= field.bit;
        }
    }
    if (NapiUtils::HasNamedProperty(GetEnv(), params[0], "isInternal")) {
        vpnConfig_->isLegacy_ = NapiUtils::GetBooleanProperty(GetEnv(), params[0], "isInternal");
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
