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

#include "get_chains_context.h"

#include <string>
#include <vector>

#include "constant.h"
#include "napi_utils.h"
#include "net_manager_constants.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
void SetInt32ArrayProperty(napi_env env, napi_value object, const std::string &name,
    const std::vector<int32_t> &values)
{
    napi_value array = NapiUtils::CreateArray(env, values.size());
    if (array == nullptr) {
        return;
    }
    uint32_t index = 0;
    for (const auto &value : values) {
        NapiUtils::SetArrayElement(env, array, index++, NapiUtils::CreateInt32(env, value));
    }
    NapiUtils::SetNamedProperty(env, object, name, array);
}
} // namespace

GetChainsContext::GetChainsContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{}

void GetChainsContext::SetChainParams(napi_env env, napi_value object, const NetFirewallChainInfo &chain)
{
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_CHAIN_ID, chain.chainId);
    NapiUtils::SetStringPropertyUtf8(env, object, NET_FIREWALL_RULE_NAME, chain.name);
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_RULE_PRIORITY, chain.priority);
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_IN,
        static_cast<int32_t>(chain.defaultActionIn));
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_CHAIN_DEFAULT_ACTION_OUT,
        static_cast<int32_t>(chain.defaultActionOut));
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_RULE_OWNER_APP_ID, chain.ownerAppId);
    SetInt32ArrayProperty(env, object, NET_FIREWALL_CHAIN_AUTHORIZED_APP_IDS, chain.authorizedAppIds);
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_CHAIN_CREATOR_APP_ID, chain.creatorAppId);
    NapiUtils::SetInt32Property(env, object, NET_FIREWALL_CHAIN_RULE_COUNT, chain.ruleCount);
    NapiUtils::SetInt64Property(env, object, NET_FIREWALL_CHAIN_CREATE_TIME, chain.createTime);
    SetInt32ArrayProperty(env, object, NET_FIREWALL_CHAIN_USAGE_APP_IDS, chain.usageAppIds);
}

void GetChainsContext::ParseParams(napi_value *params, size_t paramsCount)
{
    if (paramsCount == PARAM_JUST_CALLBACK &&
        NapiUtils::GetValueType(GetEnv(), params[ARG_INDEX_0]) == napi_function) {
        SetParseOK(SetCallback(params[ARG_INDEX_0]) == napi_ok);
        return;
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
