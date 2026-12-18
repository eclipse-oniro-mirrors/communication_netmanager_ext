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

#include "mock_netsys_watermark.h"

#include <atomic>

#include "netsys_controller.h"

// In this test binary NetsysController is a null service (the UT build defines NETMANAGER_TEST, so
// netsysService_ is never created). The link wrapper below is what lets the firewall service cases
// drive both the success and the failure branch of NetFirewallService::SetNetworkWaterMark without
// a running netsysnative process. It is inactive by default, so every other case keeps using the
// real implementation, the same pattern as vpn_manager_test.
extern "C" int32_t RealNetsysControllerSetNetworkWaterMark(
    OHOS::NetManagerStandard::NetsysController *controller, int32_t mark)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController19SetNetworkWaterMarkEi");
extern "C" int32_t WrapNetsysControllerSetNetworkWaterMark(
    OHOS::NetManagerStandard::NetsysController *controller, int32_t mark)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController19SetNetworkWaterMarkEi");

namespace OHOS {
namespace NetManagerStandard {
namespace {
// Watermark restore retries run asynchronously on the watermark FFRT queue.
std::atomic<bool> g_waterMarkMocked = false;
std::atomic<int32_t> g_waterMarkResult = 0;
std::atomic<int32_t> g_waterMarkLastMark = -1;
std::atomic<int32_t> g_waterMarkCalls = 0;
std::atomic<int32_t> g_waterMarkSuccessCalls = 0;
} // namespace

void SetMockNetworkWaterMarkResult(int32_t result)
{
    g_waterMarkMocked = true;
    g_waterMarkResult = result;
}

void ResetMockNetworkWaterMark()
{
    g_waterMarkMocked = false;
    g_waterMarkResult = 0;
    g_waterMarkLastMark = -1;
    g_waterMarkCalls = 0;
    g_waterMarkSuccessCalls = 0;
}

bool IsMockNetworkWaterMarkActive()
{
    return g_waterMarkMocked.load();
}

int32_t GetMockNetworkWaterMarkResult()
{
    return g_waterMarkResult.load();
}

int32_t GetMockNetworkWaterMarkLastMark()
{
    return g_waterMarkLastMark.load();
}

int32_t GetMockNetworkWaterMarkCallCount()
{
    return g_waterMarkCalls.load();
}

int32_t GetMockNetworkWaterMarkSuccessCount()
{
    return g_waterMarkSuccessCalls.load();
}

void RecordMockNetworkWaterMarkCall(int32_t mark, int32_t result)
{
    g_waterMarkLastMark = mark;
    ++g_waterMarkCalls;
    if (result == NETMANAGER_SUCCESS) {
        ++g_waterMarkSuccessCalls;
    }
}
} // namespace NetManagerStandard
} // namespace OHOS

// The definition carries no linkage specification on purpose: the asm label on the declaration
// above already pins the emitted symbol, the same shape net_vpn_dns_family_test.cpp uses.
int32_t WrapNetsysControllerSetNetworkWaterMark(
    OHOS::NetManagerStandard::NetsysController *controller, int32_t mark)
{
    if (OHOS::NetManagerStandard::IsMockNetworkWaterMarkActive()) {
        // Read the mocked result once: the success counter and the return value must describe the
        // same push even if another thread switches the result between two loads.
        const int32_t result = OHOS::NetManagerStandard::GetMockNetworkWaterMarkResult();
        OHOS::NetManagerStandard::RecordMockNetworkWaterMarkCall(mark, result);
        return result;
    }
    return RealNetsysControllerSetNetworkWaterMark(controller, mark);
}