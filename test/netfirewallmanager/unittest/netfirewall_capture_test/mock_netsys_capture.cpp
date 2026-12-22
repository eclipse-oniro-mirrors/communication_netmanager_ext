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

#include "mock_netsys_capture.h"

#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

#include <deque>
#include <mutex>
#include <string>

#include "netsys_controller.h"

// 权限桩：将 IPC 分发用例与真实权限服务解耦，固定放行。
extern "C" bool WrapNetManagerCheckPermission(const std::string &permissionName)
    asm("__wrap__ZN4OHOS18NetManagerStandard20NetManagerPermission15CheckPermissionE"
        "RKNSt3__h12basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEE");
extern "C" bool WrapNetManagerCheckPermission(const std::string &permissionName)
{
    (void)permissionName;
    return true;
}

// Wrap/real declarations must use the exact mangled names emitted for
// OHOS::NetManagerStandard::NetsysController's new scheme-B signatures.
// uint64_t 参数在 LP64 下按 m(unsigned long) 书写，与 BUILD.gn 中的 --wrap 一致。
extern "C" int32_t RealNetsysCaptureSessionCreate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::NetsysNative::CaptureSessionConfig &config, const OHOS::sptr<OHOS::IRemoteObject> &clientToken,
    uint64_t clientSessionKey, uint32_t appUid, int32_t &ringbufFd)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController20CaptureSessionCreateE"
        "RKNS_12NetsysNative20CaptureSessionConfigERKNS_4sptrINS_13IRemoteObjectEEEmjRi");
extern "C" int32_t WrapNetsysCaptureSessionCreate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::NetsysNative::CaptureSessionConfig &config, const OHOS::sptr<OHOS::IRemoteObject> &clientToken,
    uint64_t clientSessionKey, uint32_t appUid, int32_t &ringbufFd)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController20CaptureSessionCreateE"
        "RKNS_12NetsysNative20CaptureSessionConfigERKNS_4sptrINS_13IRemoteObjectEEEmjRi");
extern "C" int32_t RealNetsysCaptureConfigUpdate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const OHOS::NetsysNative::CaptureSessionConfig &config)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController19CaptureConfigUpdateE"
        "RKNS_4sptrINS_13IRemoteObjectEEEmRKNS_12NetsysNative20CaptureSessionConfigE");
extern "C" int32_t WrapNetsysCaptureConfigUpdate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const OHOS::NetsysNative::CaptureSessionConfig &config)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController19CaptureConfigUpdateE"
        "RKNS_4sptrINS_13IRemoteObjectEEEmRKNS_12NetsysNative20CaptureSessionConfigE");
extern "C" int32_t RealNetsysCaptureSessionDestroy(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController21CaptureSessionDestroyE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t WrapNetsysCaptureSessionDestroy(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController21CaptureSessionDestroyE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t RealNetsysCaptureStart(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController12CaptureStartE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t WrapNetsysCaptureStart(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController12CaptureStartE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t RealNetsysCaptureStop(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController11CaptureStopE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t WrapNetsysCaptureStop(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController11CaptureStopE"
        "RKNS_4sptrINS_13IRemoteObjectEEEm");
extern "C" int32_t RealNetsysCaptureGetStats(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    OHOS::NetsysNative::CaptureStats &stats)
    asm("__real__ZN4OHOS18NetManagerStandard16NetsysController15CaptureGetStatsE"
        "RKNS_4sptrINS_13IRemoteObjectEEEmRNS_12NetsysNative12CaptureStatsE");
extern "C" int32_t WrapNetsysCaptureGetStats(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    OHOS::NetsysNative::CaptureStats &stats)
    asm("__wrap__ZN4OHOS18NetManagerStandard16NetsysController15CaptureGetStatsE"
        "RKNS_4sptrINS_13IRemoteObjectEEEmRNS_12NetsysNative12CaptureStatsE");

namespace OHOS {
namespace NetManagerStandard {
namespace {
struct MockCaptureState {
    std::mutex mutex;
    bool active = false;
    int32_t createRet = NETMANAGER_SUCCESS;
    bool createOpenFd = true;
    int32_t createFixedFd = MOCK_CAPTURE_INVALID_FD;
    int32_t updateRet = NETMANAGER_SUCCESS;
    int32_t destroyRet = NETMANAGER_SUCCESS;
    int32_t startRet = NETMANAGER_SUCCESS;
    int32_t stopRet = NETMANAGER_SUCCESS;
    int32_t statsRet = NETMANAGER_SUCCESS;
    NetsysNative::CaptureStats statsValue{};
    std::deque<int32_t> destroyResults;
    std::function<void()> createHook;
    std::function<void()> updateHook;
    std::function<void()> destroyHook;
    int32_t createCalls = 0;
    int32_t updateCalls = 0;
    int32_t destroyCalls = 0;
    int32_t startCalls = 0;
    int32_t stopCalls = 0;
    int32_t statsCalls = 0;
    sptr<IRemoteObject> lastToken = nullptr;
    uint64_t lastKey = 0;
    uint32_t lastAppUid = 0;
    NetsysNative::CaptureSessionConfig lastUpdateConfig{};
    bool callingUidOverridden = false;
    int32_t callingUid = 0;
};

MockCaptureState &State()
{
    static MockCaptureState state;
    return state;
}
} // namespace

void ResetMockNetsysCapture()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.active = true;
    state.createRet = NETMANAGER_SUCCESS;
    state.createOpenFd = true;
    state.createFixedFd = MOCK_CAPTURE_INVALID_FD;
    state.updateRet = NETMANAGER_SUCCESS;
    state.destroyRet = NETMANAGER_SUCCESS;
    state.startRet = NETMANAGER_SUCCESS;
    state.stopRet = NETMANAGER_SUCCESS;
    state.statsRet = NETMANAGER_SUCCESS;
    state.statsValue = {};
    state.destroyResults.clear();
    state.createHook = nullptr;
    state.updateHook = nullptr;
    state.destroyHook = nullptr;
    state.createCalls = 0;
    state.updateCalls = 0;
    state.destroyCalls = 0;
    state.startCalls = 0;
    state.stopCalls = 0;
    state.statsCalls = 0;
    state.lastToken = nullptr;
    state.lastKey = 0;
    state.lastAppUid = 0;
    state.lastUpdateConfig = {};
    state.callingUidOverridden = false;
    state.callingUid = 0;
}

void SetMockCaptureCreateResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.createRet = result;
}

void SetMockCaptureCreateOutput(bool openFd, int32_t fixedFd)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.createOpenFd = openFd;
    state.createFixedFd = fixedFd;
}

void SetMockCaptureCreateHook(std::function<void()> hook)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.createHook = std::move(hook);
}

void SetMockCaptureUpdateResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.updateRet = result;
}

void SetMockCaptureUpdateHook(std::function<void()> hook)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.updateHook = std::move(hook);
}

void SetMockCaptureDestroyResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.destroyRet = result;
}

void PushMockCaptureDestroyResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.destroyResults.push_back(result);
}

void SetMockCaptureDestroyHook(std::function<void()> hook)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.destroyHook = std::move(hook);
}

void SetMockCaptureStartResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.startRet = result;
}

void SetMockCaptureStopResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.stopRet = result;
}

void SetMockCaptureStatsResult(int32_t result)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.statsRet = result;
}

void SetMockCallingUid(int32_t uid)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.callingUid = uid;
    state.callingUidOverridden = true;
}

bool GetMockCallingUidOverride(int32_t &uid)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.callingUidOverridden) {
        return false;
    }
    uid = state.callingUid;
    return true;
}

void SetMockCaptureStatsValue(const NetsysNative::CaptureStats &stats)
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.statsValue = stats;
}

int32_t GetMockCaptureCreateCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.createCalls;
}

int32_t GetMockCaptureUpdateCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.updateCalls;
}

int32_t GetMockCaptureDestroyCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.destroyCalls;
}

int32_t GetMockCaptureStartCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.startCalls;
}

int32_t GetMockCaptureStopCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.stopCalls;
}

int32_t GetMockCaptureStatsCalls()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.statsCalls;
}

sptr<IRemoteObject> GetMockCaptureLastToken()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastToken;
}

uint64_t GetMockCaptureLastKey()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastKey;
}

uint32_t GetMockCaptureLastAppUid()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastAppUid;
}

NetsysNative::CaptureSessionConfig GetMockCaptureLastUpdateConfig()
{
    auto &state = State();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastUpdateConfig;
}
} // namespace NetManagerStandard
} // namespace OHOS

int32_t WrapNetsysCaptureSessionCreate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::NetsysNative::CaptureSessionConfig &config, const OHOS::sptr<OHOS::IRemoteObject> &clientToken,
    uint64_t clientSessionKey, uint32_t appUid, int32_t &ringbufFd)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::function<void()> hook;
    int32_t result = 0;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.active) {
            return RealNetsysCaptureSessionCreate(controller, config, clientToken, clientSessionKey, appUid,
                ringbufFd);
        }
        ++state.createCalls;
        result = state.createRet;
        ringbufFd = state.createOpenFd ? open("/dev/null", O_RDONLY) : state.createFixedFd;
        state.lastToken = clientToken;
        state.lastKey = clientSessionKey;
        state.lastAppUid = appUid;
        hook = state.createHook;
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t WrapNetsysCaptureConfigUpdate(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const OHOS::NetsysNative::CaptureSessionConfig &config)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::function<void()> hook;
    int32_t result = 0;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.active) {
            return RealNetsysCaptureConfigUpdate(controller, clientToken, clientSessionKey, config);
        }
        ++state.updateCalls;
        state.lastToken = clientToken;
        state.lastKey = clientSessionKey;
        state.lastUpdateConfig = config;
        result = state.updateRet;
        hook = state.updateHook;
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t WrapNetsysCaptureSessionDestroy(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::function<void()> hook;
    int32_t result = 0;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.active) {
            return RealNetsysCaptureSessionDestroy(controller, clientToken, clientSessionKey);
        }
        ++state.destroyCalls;
        state.lastToken = clientToken;
        state.lastKey = clientSessionKey;
        if (!state.destroyResults.empty()) {
            result = state.destroyResults.front();
            state.destroyResults.pop_front();
        } else {
            result = state.destroyRet;
        }
        hook = state.destroyHook;
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t WrapNetsysCaptureStart(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.active) {
        return RealNetsysCaptureStart(controller, clientToken, clientSessionKey);
    }
    ++state.startCalls;
    state.lastToken = clientToken;
    state.lastKey = clientSessionKey;
    return state.startRet;
}

int32_t WrapNetsysCaptureStop(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.active) {
        return RealNetsysCaptureStop(controller, clientToken, clientSessionKey);
    }
    ++state.stopCalls;
    state.lastToken = clientToken;
    state.lastKey = clientSessionKey;
    return state.stopRet;
}

int32_t WrapNetsysCaptureGetStats(OHOS::NetManagerStandard::NetsysController *controller,
    const OHOS::sptr<OHOS::IRemoteObject> &clientToken, uint64_t clientSessionKey,
    OHOS::NetsysNative::CaptureStats &stats)
{
    auto &state = OHOS::NetManagerStandard::State();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.active) {
        return RealNetsysCaptureGetStats(controller, clientToken, clientSessionKey, stats);
    }
    ++state.statsCalls;
    state.lastToken = clientToken;
    state.lastKey = clientSessionKey;
    if (state.statsRet == OHOS::NetManagerStandard::NETMANAGER_SUCCESS) {
        stats = state.statsValue;
    }
    return state.statsRet;
}

extern "C" pid_t RealGetCallingUid() asm("__real__ZN4OHOS11IPCSkeleton13GetCallingUidEv");
extern "C" pid_t WrapGetCallingUid() asm("__wrap__ZN4OHOS11IPCSkeleton13GetCallingUidEv");
extern "C" pid_t WrapGetCallingUid()
{
    int32_t uid = 0;
    if (OHOS::NetManagerStandard::GetMockCallingUidOverride(uid)) {
        return static_cast<pid_t>(uid);
    }
    return RealGetCallingUid();
}
