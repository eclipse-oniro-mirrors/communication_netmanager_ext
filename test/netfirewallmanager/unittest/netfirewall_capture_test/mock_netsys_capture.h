/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#ifndef MOCK_NETSYS_CAPTURE_H
#define MOCK_NETSYS_CAPTURE_H

#include <cstdint>
#include <functional>

#include "iremote_object.h"
#include "packet_capture_parcel.h"

namespace OHOS {
namespace NetManagerStandard {

constexpr int32_t MOCK_CAPTURE_INVALID_FD = -1;

void ResetMockNetsysCapture();
void SetMockCaptureCreateResult(int32_t result);
void SetMockCaptureCreateOutput(bool openFd, int32_t fixedFd = MOCK_CAPTURE_INVALID_FD);
void SetMockCaptureCreateHook(std::function<void()> hook);
void SetMockCaptureUpdateResult(int32_t result);
void SetMockCaptureUpdateHook(std::function<void()> hook);
void SetMockCaptureDestroyResult(int32_t result);
void PushMockCaptureDestroyResult(int32_t result);
void SetMockCaptureDestroyHook(std::function<void()> hook);
void SetMockCaptureStartResult(int32_t result);
void SetMockCaptureStopResult(int32_t result);
void SetMockCaptureStatsResult(int32_t result);
void SetMockCaptureStatsValue(const NetsysNative::CaptureStats &stats);
void SetMockCallingUid(int32_t uid);
bool GetMockCallingUidOverride(int32_t &uid);

int32_t GetMockCaptureCreateCalls();
int32_t GetMockCaptureUpdateCalls();
int32_t GetMockCaptureDestroyCalls();
int32_t GetMockCaptureStartCalls();
int32_t GetMockCaptureStopCalls();
int32_t GetMockCaptureStatsCalls();
// Most recent wrapped capture call's (token, key); appUid only set by Create.
sptr<IRemoteObject> GetMockCaptureLastToken();
uint64_t GetMockCaptureLastKey();
uint32_t GetMockCaptureLastAppUid();
NetsysNative::CaptureSessionConfig GetMockCaptureLastUpdateConfig();

} // namespace NetManagerStandard
} // namespace OHOS

#endif // MOCK_NETSYS_CAPTURE_H
