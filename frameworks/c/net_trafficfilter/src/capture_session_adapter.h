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

#ifndef CAPTURE_SESSION_ADAPTER_H
#define CAPTURE_SESSION_ADAPTER_H

#include <pthread.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "net_trafficfilter_type.h"
#include "ring_buffer_reader.h"

namespace OHOS::NetManagerStandard::TrafficFilter {
class TrafficFilterCaptureSession {
public:
    TrafficFilterCaptureSession(const OH_TrafficFilter_CaptureConfig &config, uint64_t clientSessionKey);
    ~TrafficFilterCaptureSession();
    TrafficFilterCaptureSession(const TrafficFilterCaptureSession &) = delete;
    TrafficFilterCaptureSession &operator=(const TrafficFilterCaptureSession &) = delete;

    int32_t Create();
    int32_t Destroy();
    int32_t Update(const OH_TrafficFilter_CaptureConfig &config);
    int32_t Register(OH_TrafficFilter_CaptureCallback callback, void *userData);
    int32_t Unregister();
    int32_t StartCapture();
    int32_t StopCapture();

private:
    friend class CaptureSessionAdapterManager;

    enum class SessionState : uint8_t {
        CREATED,
        STARTED,
        STOPPED,
        DESTROYED,
        ERROR,
        REMOTE_LOST,
    };

    std::unique_lock<std::timed_mutex> AcquireOperationLock(const char *action);
    bool IsReaderThread();
    bool IsCallbackThreadLocked() const;
    void WaitForCallback(std::unique_lock<std::mutex> &lock);
    bool HasCallback();
    bool CanRegister(SessionState state) const;
    SessionState GetState() const;
    OH_TrafficFilter_CaptureConfig GetConfig();
    void RollbackStart();
    void ForceCleanup() noexcept;

    int32_t SpawnConsumeThread();
    void StopConsumeThread();
    void JoinConsumeThread();
    static void *ReaderThreadEntry(void *arg);
    void ReaderLoop();
    void FatalStop();
    bool Deliver(const CaptureRecord &record, const OH_TrafficFilter_CaptureConfig &config);

    std::mutex configMutex_;
    OH_TrafficFilter_CaptureConfig config_;
    const uint64_t clientSessionKey_;
    std::atomic<bool> remoteSessionAlive_{false};
    std::atomic<SessionState> state_{SessionState::CREATED};
    uint64_t realtimeOffsetNs_ = 0;
    std::vector<uint8_t> pcapBuffer_;
    RingBufferReader reader_;
    std::timed_mutex operationMutex_;

    std::mutex callbackMutex_;
    std::condition_variable callbackCondition_;
    OH_TrafficFilter_CaptureCallback callback_ = nullptr;
    void *userData_ = nullptr;
    bool callbackActive_ = false;
    std::atomic<bool> readerRunning_{false};
    pthread_t readerThread_ = 0;
    bool readerThreadJoinable_ = false; // protected by operationMutex_
};

class CaptureSessionAdapterManager {
public:
    static CaptureSessionAdapterManager &GetInstance();

    int32_t CreateCaptureSession(const OH_TrafficFilter_CaptureConfig *config,
                                 OH_TrafficFilter_CaptureSession **session);
    int32_t UpdateCaptureConfig(OH_TrafficFilter_CaptureSession *session, const OH_TrafficFilter_CaptureConfig *config);
    int32_t DestroyCaptureSession(OH_TrafficFilter_CaptureSession *session);
    int32_t RegisterCaptureCallback(OH_TrafficFilter_CaptureSession *session, OH_TrafficFilter_CaptureCallback callback,
                                    void *userData);
    int32_t StartCapture(OH_TrafficFilter_CaptureSession *session);
    int32_t StopCapture(OH_TrafficFilter_CaptureSession *session);
    int32_t UnregisterCaptureCallback(OH_TrafficFilter_CaptureSession *session);

private:
    CaptureSessionAdapterManager() = default;
    int32_t CheckPermission() const;
    std::shared_ptr<TrafficFilterCaptureSession> FindSession(OH_TrafficFilter_CaptureSession *session) const;
    bool RemoveSession(OH_TrafficFilter_CaptureSession *session,
                       const std::shared_ptr<TrafficFilterCaptureSession> &impl);
    void AddPendingCleanup(const std::shared_ptr<TrafficFilterCaptureSession> &impl) noexcept;
    void RetryPendingCleanup() noexcept;
    static void *CleanupThreadEntry(void *arg);
    void CleanupWorkerLoop() noexcept;
    static int32_t MapError(int32_t error);
    static OH_TrafficFilter_CaptureSession *NextCaptureHandle();

    mutable std::mutex mapMutex_;
    std::map<OH_TrafficFilter_CaptureSession *, std::shared_ptr<TrafficFilterCaptureSession>> sessions_;
    std::vector<std::shared_ptr<TrafficFilterCaptureSession>> pendingCleanup_;
    std::map<const TrafficFilterCaptureSession *, uint32_t> cleanupRetryCounts_;
    std::condition_variable cleanupCondition_;
    bool cleanupThreadRunning_ = false;
    uint32_t cleanupRetryDelayMs_ = 0;
    static std::atomic<uintptr_t> nextCaptureHandle_;
};
} // namespace OHOS::NetManagerStandard::TrafficFilter

#endif // CAPTURE_SESSION_ADAPTER_H
