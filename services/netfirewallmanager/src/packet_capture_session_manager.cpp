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

#include "packet_capture_session_manager.h"

#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"
#include "netsys_controller.h"

namespace OHOS {
namespace NetManagerStandard {
PacketCaptureSessionManager &PacketCaptureSessionManager::GetInstance()
{
    static PacketCaptureSessionManager instance;
    return instance;
}

int32_t PacketCaptureSessionManager::CreateSession(const NetsysNative::CaptureSessionConfig &config,
    const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, uint32_t appUid, int32_t &ringbufFd)
{
    ringbufFd = -1;
    if (clientToken == nullptr || clientSessionKey == 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    return NetsysController::GetInstance().CaptureSessionCreate(config, clientToken, clientSessionKey, appUid,
        ringbufFd);
}

int32_t PacketCaptureSessionManager::UpdateConfig(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const NetsysNative::CaptureSessionConfig &config)
{
    return NetsysController::GetInstance().CaptureConfigUpdate(clientToken, clientSessionKey, config);
}

int32_t PacketCaptureSessionManager::DestroySession(const sptr<IRemoteObject> &clientToken,
    uint64_t clientSessionKey)
{
    return NetsysController::GetInstance().CaptureSessionDestroy(clientToken, clientSessionKey);
}

int32_t PacketCaptureSessionManager::Start(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return NetsysController::GetInstance().CaptureStart(clientToken, clientSessionKey);
}

int32_t PacketCaptureSessionManager::Stop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return NetsysController::GetInstance().CaptureStop(clientToken, clientSessionKey);
}

int32_t PacketCaptureSessionManager::GetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    NetsysNative::CaptureStats &stats)
{
    return NetsysController::GetInstance().CaptureGetStats(clientToken, clientSessionKey, stats);
}
} // namespace NetManagerStandard
} // namespace OHOS
