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

#ifndef NET_FIREWALL_CREATE_CHAIN_CONTEXT_H
#define NET_FIREWALL_CREATE_CHAIN_CONTEXT_H

#include <cstddef>
#include <napi/native_api.h>

#include "base_context.h"
#include "event_manager.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
/**
 * NAPI context of createNetFirewallChain(config): Promise<int>.
 * Parses and validates a NetFirewallChainConfig; chainId is ignored and assigned by service.
 */
class CreateChainContext : public BaseContext {
public:
    CreateChainContext() = delete;
    CreateChainContext(napi_env env, std::shared_ptr<EventManager> &manager);
    void ParseParams(napi_value *params, size_t paramsCount);

public:
    sptr<NetFirewallChainConfig> chain_ = nullptr;
    int32_t chainId_ = 0; // Assigned by the service; the value in chain_ is ignored.
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // NET_FIREWALL_CREATE_CHAIN_CONTEXT_H
