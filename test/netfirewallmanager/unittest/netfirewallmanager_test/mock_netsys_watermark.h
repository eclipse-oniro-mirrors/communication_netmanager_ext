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

#ifndef MOCK_NETSYS_WATERMARK_H
#define MOCK_NETSYS_WATERMARK_H

#include <cstdint>

namespace OHOS {
namespace NetManagerStandard {
/**
 * Makes NetsysController::SetNetworkWaterMark() return the given result until ResetMockNetworkWaterMark()
 * is called. While inactive the call goes to the real implementation, so other test cases are unaffected.
 */
void SetMockNetworkWaterMarkResult(int32_t result);

void ResetMockNetworkWaterMark();

bool IsMockNetworkWaterMarkActive();

int32_t GetMockNetworkWaterMarkResult();

/**
 * Records the mark of the push that actually happened, so a case can assert both the value and how
 * many times the service re-applied it (e.g. after a netsysnative restart). The result is passed in
 * by the caller so the recorded success and the returned value come from a single mocked read.
 */
void RecordMockNetworkWaterMarkCall(int32_t mark, int32_t result);

int32_t GetMockNetworkWaterMarkLastMark();

int32_t GetMockNetworkWaterMarkCallCount();

/**
 * Counts the mocked pushes that returned success. A retry case can wait for this counter instead of
 * the total call count, so a failed retry cannot be mistaken for a successful recovery.
 */
int32_t GetMockNetworkWaterMarkSuccessCount();
} // namespace NetManagerStandard
} // namespace OHOS

#endif // MOCK_NETSYS_WATERMARK_H
