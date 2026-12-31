/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "update_chain_context.h"

#include <string>
#include <utility>
#include <vector>

#include "constant.h"
#include "napi_utils.h"
#include "net_manager_constants.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
bool ReadInt32Property(napi_env env, napi_value object, const std::string &name, int32_t &result)
{
    napi_value value = NapiUtils::GetNamedProperty(env, object, name);
    if (NapiUtils::GetValueType(env, value) != napi_number) {
        return false;
    }
    result = NapiUtils::GetInt32FromValue(env, value);
    return true;
}

bool ReadActionProperty(napi_env env, napi_value object, const std::string &name, FirewallRuleAction &action)
{
    int32_t value = 0;
    if (!ReadInt32Property(env, object, name, value) ||
        (value != static_cast<int32_t>(FirewallRuleAction::RULE_ALLOW) &&
         value != static_cast<int32_t>(FirewallRuleAction::RULE_DENY))) {
        return false;
    }
    action = static_cast<FirewallRuleAction>(value);
    return true;
}

bool ReadNameProperty(napi_env env, napi_value object, std::string &name)
{
    if (NapiUtils::GetValueType(env, NapiUtils::GetNamedProperty(env, object,
        NET_FIREWALL_RULE_NAME)) != napi_string) {
        return false;
    }
    name = NapiUtils::GetStringPropertyUtf8(env, object, NET_FIREWALL_RULE_NAME);
    return !name.empty() && name.size() <= FIREWALL_CHAIN_CHAIN_NAME_MAX_LEN;
}

bool ReadAppIdsProperty(napi_env env, napi_value object, std::vector<int32_t> &appIds)
{
    napi_value array = NapiUtils::GetNamedProperty(env, object, NET_FIREWALL_CHAIN_AUTHORIZED_APP_IDS);
    if (!NapiUtils::IsArray(env, array)) {
        return false;
    }
    uint32_t length = NapiUtils::GetArrayLength(env, array);
    if (length > static_cast<uint32_t>(FIREWALL_CHAIN_APP_ID_LIST_MAX)) {
        return false;
    }
    std::vector<int32_t> result;
    result.reserve(length);
    for (uint32_t i = 0; i < length; i++) {
        napi_value item = NapiUtils::GetArrayElement(env, array, i);
        if (NapiUtils::GetValueType(env, item) != napi_number) {
            return false;
        }
        int32_t appId = NapiUtils::GetInt32FromValue(env, item);
        if (appId < 0) {
            return false;
        }
        result.emplace_back(appId);
    }
    appIds = std::move(result);
    return true;
}

bool ParseChainBasicUpdate(napi_env env, napi_value object, NetFirewallChainUpdateConfig &config)
{
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_RULE_NAME)) {
        std::string name;
        if (!ReadNameProperty(env, object, name)) {
            return false;
        }
        config.name = std::move(name);
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_RULE_PRIORITY)) {
        int32_t priority = 0;
        if (!ReadInt32Property(env, object, NET_FIREWALL_RULE_PRIORITY, priority) || priority < 0 ||
            priority > FIREWALL_CHAIN_CHAIN_PRIORITY_MAX) {
            return false;
        }
        config.priority = priority;
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_IN)) {
        FirewallRuleAction action = FirewallRuleAction::RULE_INVALID;
        if (!ReadActionProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_IN, action)) {
            return false;
        }
        config.defaultActionIn = action;
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_OUT)) {
        FirewallRuleAction action = FirewallRuleAction::RULE_INVALID;
        if (!ReadActionProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_OUT, action)) {
            return false;
        }
        config.defaultActionOut = action;
    }
    return true;
}

bool ParseChainOwnerUpdate(napi_env env, napi_value object, NetFirewallChainUpdateConfig &config)
{
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_RULE_OWNER_APP_ID)) {
        int32_t ownerAppId = 0;
        if (!ReadInt32Property(env, object, NET_FIREWALL_RULE_OWNER_APP_ID, ownerAppId) || ownerAppId < 0) {
            return false;
        }
        config.ownerAppId = ownerAppId;
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_CHAIN_AUTHORIZED_APP_IDS)) {
        std::vector<int32_t> appIds;
        if (!ReadAppIdsProperty(env, object, appIds)) {
            return false;
        }
        config.authorizedAppIds = std::move(appIds);
    }
    return true;
}

bool CheckParamsType(napi_env env, napi_value *params, size_t paramsCount)
{
    if (paramsCount != PARAM_DOUBLE_OPTIONS && paramsCount != PARAM_DOUBLE_OPTIONS_AND_CALLBACK) {
        return false;
    }
    return NapiUtils::GetValueType(env, params[ARG_INDEX_0]) == napi_number &&
        NapiUtils::GetValueType(env, params[ARG_INDEX_1]) == napi_object;
}
} // namespace

UpdateChainContext::UpdateChainContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{}

void UpdateChainContext::ParseParams(napi_value *params, size_t paramsCount)
{
    napi_env env = GetEnv();
    if (!CheckParamsType(env, params, paramsCount)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    chainId_ = NapiUtils::GetInt32FromValue(env, params[ARG_INDEX_0]);
    if (chainId_ <= 0) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    if (!ParseChainBasicUpdate(env, params[ARG_INDEX_1], updateConfig_) ||
        !ParseChainOwnerUpdate(env, params[ARG_INDEX_1], updateConfig_)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    if (paramsCount == PARAM_DOUBLE_OPTIONS_AND_CALLBACK) {
        SetParseOK(SetCallback(params[ARG_INDEX_2]) == napi_ok);
        return;
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
