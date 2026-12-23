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

#ifndef NET_FIREWALL_GET_CHAINS_CONTEXT_H
#define NET_FIREWALL_GET_CHAINS_CONTEXT_H

#include <cstddef>
#include <napi/native_api.h>
#include <vector>

#include "base_context.h"
#include "event_manager.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
/**
 * NAPI context of getNetFirewallChains(): Promise<Array<NetFirewallChainInfo>>.
 * The context only owns the returned chain list; GET_NET_FIREWALL permission is checked
 * by the service/stub layer.
 */
class GetChainsContext : public BaseContext {
public:
    GetChainsContext() = delete;
    GetChainsContext(napi_env env, std::shared_ptr<EventManager> &manager);
    void ParseParams(napi_value *params, size_t paramsCount);

    /**
     * Write a NetFirewallChainInfo into a JS object.
     */
    static void SetChainParams(napi_env env, napi_value object, const NetFirewallChainInfo &chain);

public:
    std::vector<sptr<NetFirewallChainInfo>> chains_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // NET_FIREWALL_GET_CHAINS_CONTEXT_H
