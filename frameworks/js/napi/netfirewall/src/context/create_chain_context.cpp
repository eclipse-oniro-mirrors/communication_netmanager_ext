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

#include "create_chain_context.h"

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
    if (!NapiUtils::HasNamedProperty(env, object, name)) {
        return false;
    }
    napi_value value = NapiUtils::GetNamedProperty(env, object, name);
    if (NapiUtils::GetValueType(env, value) != napi_number) {
        return false;
    }
    result = NapiUtils::GetInt32Property(env, object, name);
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
    if (!NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_RULE_NAME) ||
        NapiUtils::GetValueType(env, NapiUtils::GetNamedProperty(env, object, NET_FIREWALL_RULE_NAME)) != napi_string) {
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

// chainId is intentionally ignored; the service assigns it. Chain count limit and caller
// permission are enforced in the service/stub layer, not in this NAPI context.
bool ParseCreateChainParams(napi_env env, napi_value object, const sptr<NetFirewallChainConfig> &chain)
{
    if (chain == nullptr || NapiUtils::GetValueType(env, object) != napi_object ||
        !ReadNameProperty(env, object, chain->name) ||
        !ReadInt32Property(env, object, NET_FIREWALL_RULE_PRIORITY, chain->priority) ||
        !ReadActionProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_IN, chain->defaultActionIn) ||
        !ReadActionProperty(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_OUT, chain->defaultActionOut)) {
        return false;
    }
    if (chain->priority < 0 || chain->priority > FIREWALL_CHAIN_CHAIN_PRIORITY_MAX) {
        return false;
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_RULE_OWNER_APP_ID)) {
        if (!ReadInt32Property(env, object, NET_FIREWALL_RULE_OWNER_APP_ID, chain->ownerAppId) ||
            chain->ownerAppId < 0) {
            return false;
        }
    }
    if (NapiUtils::HasNamedProperty(env, object, NET_FIREWALL_CHAIN_AUTHORIZED_APP_IDS)) {
        if (!ReadAppIdsProperty(env, object, chain->authorizedAppIds)) {
            return false;
        }
    }
    return true;
}
} // namespace

static bool CheckParamsType(napi_env env, napi_value *params, size_t paramsCount)
{
    if (paramsCount != PARAM_JUST_OPTIONS && paramsCount != PARAM_OPTIONS_AND_CALLBACK) {
        return false;
    }
    return NapiUtils::GetValueType(env, params[ARG_INDEX_0]) == napi_object;
}

CreateChainContext::CreateChainContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{}

void CreateChainContext::ParseParams(napi_value *params, size_t paramsCount)
{
    if (!CheckParamsType(GetEnv(), params, paramsCount)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    chain_ = sptr<NetFirewallChainConfig>::MakeSptr();
    if (chain_ == nullptr) {
        SetErrorCode(FIREWALL_ERR_INTERNAL);
        return;
    }
    if (!ParseCreateChainParams(GetEnv(), params[ARG_INDEX_0], chain_)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    if (paramsCount == PARAM_OPTIONS_AND_CALLBACK) {
        SetParseOK(SetCallback(params[ARG_INDEX_1]) == napi_ok);
        return;
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
