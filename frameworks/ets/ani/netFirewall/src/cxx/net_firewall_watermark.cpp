/*
 * Copyright (C) 2026 Huawei Device Co., Ltd.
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

#include "net_firewall_watermark.h"

#include "net_manager_constants.h"
#include "netfirewall_client.h"
#include "netfirewall_common.h"
#include "netmgr_ext_log_wrapper.h"
#include "singleton.h"

namespace OHOS {
namespace NetManagerAni {
using namespace NetManagerStandard;

// The annotation contract depends on the three watermark constants being ordered.
static_assert(NETWORK_WATER_MARK_MIN <= NETWORK_WATER_MARK_MAX &&
    NETWORK_WATER_MARK_MAX < NETWORK_WATER_MARK_DISABLED, "network watermark range must be ordered");

int32_t SetNetworkWaterMark(int32_t mark)
{
    // Same predicate as the NAPI entry: only the documented integer range reaches the client.
    if (!IsValidWaterMarkValue(static_cast<double>(mark))) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    auto client = DelayedSingleton<NetFirewallClient>::GetInstance();
    if (client == nullptr) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark client is null");
        return FIREWALL_ERR_INTERNAL;
    }
    int32_t ret = client->SetNetworkWaterMark(mark);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark failed, mark=%{public}d, ret=%{public}d", mark, ret);
    }
    // Keep the static binding contract identical to the documented API: transport codes must not
    // leak to ArkTS callers, while 801 stays visible for devices without the watermark capability.
    return NormalizeWaterMarkErrorCode(ret);
}
} // namespace NetManagerAni
} // namespace OHOS
