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

#include "get_chain_rules_context.h"

#include "constant.h"
#include "napi_utils.h"
#include "net_firewall_rule_parse.h"
#include "net_manager_constants.h"
#include "netfirewall_common.h"
#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {
static bool CheckParamsType(napi_env env, napi_value *params, size_t paramsCount)
{
    if (paramsCount < PARAM_DOUBLE_OPTIONS || paramsCount > PARAM_DOUBLE_OPTIONS_AND_CALLBACK + 1) {
        return false;
    }
    return NapiUtils::GetValueType(env, params[ARG_INDEX_0]) == napi_number &&
           NapiUtils::GetValueType(env, params[ARG_INDEX_1]) == napi_object;
}

GetNetFirewallChainRulesContext::GetNetFirewallChainRulesContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{
}

void GetNetFirewallChainRulesContext::ParseParams(napi_value *params, size_t paramsCount)
{
    if (!CheckParamsType(GetEnv(), params, paramsCount)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    chainId_ = NapiUtils::GetInt32FromValue(GetEnv(), params[ARG_INDEX_0]);
    if (chainId_ < 0) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRulesContext chainId param invalid.");
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    requestParam_ = new (std::nothrow) RequestParam();
    if (requestParam_ == nullptr) {
        NETMGR_EXT_LOG_E("firewall requestParam_ object is nullptr.");
        SetErrorCode(FIREWALL_ERR_INTERNAL);
        return;
    }
    int32_t ret = NetFirewallRuleParse::ParsePageParam(GetEnv(), params[ARG_INDEX_1], requestParam_, true);
    if (ret != FIREWALL_SUCCESS) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    if (paramsCount >= PARAM_DOUBLE_OPTIONS_AND_CALLBACK) {
        napi_value third = params[ARG_INDEX_2];
        if (NapiUtils::GetValueType(GetEnv(), third) == napi_number) {
            ownerAppId_ = NapiUtils::GetInt32FromValue(GetEnv(), third);
            if (ownerAppId_ < 0) {
                SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
                return;
            }
        } else if (paramsCount == PARAM_DOUBLE_OPTIONS_AND_CALLBACK &&
                   NapiUtils::GetValueType(GetEnv(), third) == napi_function) {
            SetParseOK(SetCallback(third) == napi_ok);
            return;
        } else {
            SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
            return;
        }
    }
    if (paramsCount == PARAM_DOUBLE_OPTIONS_AND_CALLBACK + 1) {
        if (NapiUtils::GetValueType(GetEnv(), params[ARG_INDEX_3]) != napi_function) {
            SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
            return;
        }
        SetParseOK(SetCallback(params[ARG_INDEX_3]) == napi_ok);
        return;
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
