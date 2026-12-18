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

#ifndef NET_FIREWALL_WATERMARK_H
#define NET_FIREWALL_WATERMARK_H

#include <cstdint>

#include "net_manager_constants.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerAni {

/**
 * @brief Applies a network watermark through the ANI static binding.
 *
 * @param mark NETWORK_WATER_MARK_MIN..NETWORK_WATER_MARK_MAX enables the watermark,
 *             NETWORK_WATER_MARK_DISABLED disables it.
 * @return FIREWALL_SUCCESS on success; FIREWALL_ERR_INVALID_PARAMETER when mark is out of range;
 *         otherwise the value normalized by NormalizeWaterMarkErrorCode: 801 stays visible,
 *         transport failures become FIREWALL_ERR_OPERATION_FAILED and internal errors become
 *         FIREWALL_ERR_INTERNAL. The Rust bridge forwards this value unchanged.
 */
int32_t SetNetworkWaterMark(int32_t mark);
} // namespace NetManagerAni
} // namespace OHOS

#endif // NET_FIREWALL_WATERMARK_H
