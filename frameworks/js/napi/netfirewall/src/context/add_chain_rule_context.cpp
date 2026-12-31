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

#include "add_chain_rule_context.h"

#include "constant.h"
#include "napi_utils.h"
#include "net_firewall_param_check.h"
#include "net_firewall_rule_parse.h"
#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {
static bool CheckParamsType(napi_env env, napi_value *params, size_t paramsCount)
{
    if (paramsCount != PARAM_DOUBLE_OPTIONS && paramsCount != PARAM_DOUBLE_OPTIONS_AND_CALLBACK) {
        return false;
    }
    return NapiUtils::GetValueType(env, params[ARG_INDEX_0]) == napi_number &&
        NapiUtils::GetValueType(env, params[ARG_INDEX_1]) == napi_object;
}

AddChainRuleContext::AddChainRuleContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{}

void AddChainRuleContext::ParseParams(napi_value *params, size_t paramsCount)
{
    if (!CheckParamsType(GetEnv(), params, paramsCount)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    chainId_ = NapiUtils::GetInt32FromValue(GetEnv(), params[ARG_INDEX_0]);
    if (chainId_ < 0) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    rule_ = sptr<NetFirewallRule>::MakeSptr();
    if (rule_ == nullptr) {
        SetErrorCode(FIREWALL_ERR_INTERNAL);
        return;
    }
    int32_t ret = NetFirewallParamCheck::CheckAddFirewallRule(GetEnv(), params[ARG_INDEX_1]);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckAddFirewallRule failed, errorCode: %{public}d", ret);
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    NetFirewallRuleParse::ParseRuleParams(GetEnv(), params[ARG_INDEX_1], rule_);
    rule_->chainId = chainId_;
    if (paramsCount == PARAM_DOUBLE_OPTIONS_AND_CALLBACK) {
        SetParseOK(SetCallback(params[ARG_INDEX_2]) == napi_ok);
        return;
    }
    SetParseOK(true);
}
} // namespace NetManagerStandard
} // namespace OHOS
