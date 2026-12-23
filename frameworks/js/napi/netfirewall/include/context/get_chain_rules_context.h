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

#ifndef NET_FIREWALL_GET_CHAIN_RULES_CONTEXT_H
#define NET_FIREWALL_GET_CHAIN_RULES_CONTEXT_H

#include <cstddef>
#include <napi/native_api.h>

#include "base_context.h"
#include "event_manager.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
class GetNetFirewallChainRulesContext : public BaseContext {
public:
    GetNetFirewallChainRulesContext() = delete;

    GetNetFirewallChainRulesContext(napi_env env, std::shared_ptr<EventManager> &manager);

    void ParseParams(napi_value *params, size_t paramsCount);

public:
    int32_t chainId_ = 0;
    // Optional owner filter, FIREWALL_OWNER_QUERY_ALL means no filter; non-system callers
    // are forced to their own uid on the server side.
    int32_t ownerAppId_ = FIREWALL_OWNER_QUERY_ALL;
    sptr<RequestParam> requestParam_ = nullptr;
    sptr<FirewallRulePage> pageInfo_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // NET_FIREWALL_GET_CHAIN_RULES_CONTEXT_H
