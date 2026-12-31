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

#include "delete_chain_context.h"

#include "constant.h"
#include "napi_utils.h"
#include "net_manager_constants.h"

namespace OHOS {
namespace NetManagerStandard {
static bool CheckParamsType(napi_env env, napi_value *params, size_t paramsCount)
{
    if (paramsCount != PARAM_JUST_OPTIONS && paramsCount != PARAM_OPTIONS_AND_CALLBACK) {
        return false;
    }
    return NapiUtils::GetValueType(env, params[ARG_INDEX_0]) == napi_number;
}

DeleteChainContext::DeleteChainContext(napi_env env, std::shared_ptr<EventManager> &manager)
    : BaseContext(env, manager)
{}

void DeleteChainContext::ParseParams(napi_value *params, size_t paramsCount)
{
    napi_env env = GetEnv();
    if (!CheckParamsType(env, params, paramsCount)) {
        SetErrorCode(FIREWALL_ERR_INVALID_PARAMETER);
        return;
    }
    // chainId 0 is the default chain and must not be deleted.
    chainId_ = NapiUtils::GetInt32FromValue(env, params[ARG_INDEX_0]);
    if (chainId_ <= 0) {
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
