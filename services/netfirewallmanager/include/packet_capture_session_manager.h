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

#ifndef PACKET_CAPTURE_SESSION_MANAGER_H
#define PACKET_CAPTURE_SESSION_MANAGER_H

#include <cstdint>

#include "iremote_object.h"
#include "packet_capture_parcel.h"

namespace OHOS {
namespace NetManagerStandard {
class PacketCaptureSessionManager {
public:
    static PacketCaptureSessionManager &GetInstance();

    int32_t CreateSession(const NetsysNative::CaptureSessionConfig &config, const sptr<IRemoteObject> &clientToken,
        uint64_t clientSessionKey, uint32_t appUid, int32_t &ringbufFd);
    int32_t UpdateConfig(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config);
    int32_t DestroySession(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey);
    int32_t Start(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey);
    int32_t Stop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey);
    int32_t GetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats);

private:
    PacketCaptureSessionManager() = default;
    ~PacketCaptureSessionManager() = default;
    PacketCaptureSessionManager(const PacketCaptureSessionManager &) = delete;
    PacketCaptureSessionManager &operator=(const PacketCaptureSessionManager &) = delete;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // PACKET_CAPTURE_SESSION_MANAGER_H
