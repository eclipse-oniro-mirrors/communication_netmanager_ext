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

#ifndef CAPTURE_SESSION_TEST_UTILS_H
#define CAPTURE_SESSION_TEST_UTILS_H

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "net_trafficfilter.h"
#include "packet_capture_parcel.h"
#include "ring_buffer_reader.h"

namespace OHOS::NetManagerStandard::TrafficFilter::Test {
constexpr int32_t INVALID_FD = -1;
constexpr uint16_t DEFAULT_CAPTURE_IFINDEX = 1;
constexpr uint64_t DEFAULT_CAPTURE_TIMESTAMP_NS = 1000000000ULL;
constexpr uint8_t DEFAULT_IPV4_IHL = 5;
constexpr size_t TEST_IPV4_ADDRESS_LEN = 4;
constexpr size_t TEST_IPV6_ADDRESS_LEN = 16;
constexpr int DEFAULT_CALLBACK_WAIT_TIMEOUT_MS = 2000;
constexpr int DEFAULT_CLEANUP_WAIT_TIMEOUT_MS = 3000;

enum class FakeClientOperation {
    CREATE,
    UPDATE,
    DESTROY,
    START,
    STOP,
};

struct FakeCreateOutput {
    int32_t ringbufFd = INVALID_FD;
    bool explicitFd = false;
};

void ResetFakeClient();
void PushFakeClientResult(FakeClientOperation operation, int32_t result);
void SetFakeClientDefaultResult(FakeClientOperation operation, int32_t result);
void SetFakeNextCreateOutput(const FakeCreateOutput &output);
void SetFakeClientHook(FakeClientOperation operation, std::function<void()> hook);
int32_t GetFakeClientCallCount(FakeClientOperation operation);
std::vector<std::string> GetFakeClientCallOrder();
uint64_t GetFakeLastClientSessionKey();
NetsysNative::CaptureSessionConfig GetFakeLastCreateConfig();
NetsysNative::CaptureSessionConfig GetFakeLastUpdateConfig();
int32_t GetFakeLastRingbufFd();
int32_t FakeClientCreate(const NetsysNative::CaptureSessionConfig &config, uint64_t clientSessionKey,
                         int32_t &ringbufFd);
int32_t FakeClientUpdate(uint64_t clientSessionKey, const NetsysNative::CaptureSessionConfig &config);
int32_t FakeClientDestroy(uint64_t clientSessionKey);
int32_t FakeClientStart(uint64_t clientSessionKey);
int32_t FakeClientStop(uint64_t clientSessionKey);

void ResetFakeReader();
void SetFakeReaderOpenResult(int32_t result);
void SetFakeReaderWaitResult(int32_t result);
void SetFakeReaderConsumeResult(int32_t result);
void SetFakeReaderHoldWait(bool hold);
void ReleaseFakeReaderWait();
void SetFakeReaderCloseHook(std::function<void()> hook);
void SetFakeReaderMalformedAndGapped(uint64_t malformed, uint64_t gapped);
void EnqueueFakeRecord(CaptureRecord record);
void EnqueueFakeRecords(const std::vector<CaptureRecord> &records);
uint64_t GetFakeReaderVisitedCount();
bool WaitFakeReaderVisitedCount(uint64_t target, int timeoutMs);
int32_t GetFakeReaderOpenCalls();
int32_t GetFakeReaderCloseCalls();
int32_t GetFakeReaderWaitCalls();
int32_t GetFakeReaderInterruptCalls();
int32_t GetFakeReaderConsumeCalls();
int32_t GetFakeReaderLastOpenFd();
int32_t FakeReaderOpen(int fd);
void FakeReaderClose();
bool FakeReaderIsOpen();
int32_t FakeReaderWait(int timeoutMs);
void FakeReaderInterrupt();
int32_t FakeReaderConsume(const RingBufferReader::RecordVisitor &visitor);
int32_t FakeReaderDiscardPendingRecords();
uint64_t FakeReaderMalformedRecords();
uint64_t FakeReaderGappedRecords();

void ResetFakeRuntime();
void SetCapturePermissionGranted(bool granted);
void SetFakeSelfTokenId(uint64_t tokenId);
void FailNextPthreadCreate(int32_t count);
void SetPthreadCreatePostHook(std::function<void()> hook);
uint64_t ReadFakeSelfTokenId();
int32_t VerifyFakeAccessToken(uint32_t tokenId, const std::string &permissionName);
int32_t MaybeFailPthreadCreate();
void RunPthreadCreatePostHook();

OH_TrafficFilter_CaptureConfig MakeDefaultCaptureConfig();
CaptureRecord MakeCaptureRecord(uint32_t uid, uint8_t direction, std::vector<uint8_t> payload,
                                uint16_t ifindex = DEFAULT_CAPTURE_IFINDEX,
                                uint64_t timestampNs = DEFAULT_CAPTURE_TIMESTAMP_NS, uint32_t packetLen = 0);
std::vector<uint8_t> BuildIpv4Packet(uint8_t protocol, const std::array<uint8_t, TEST_IPV4_ADDRESS_LEN> &src,
                                     const std::array<uint8_t, TEST_IPV4_ADDRESS_LEN> &dst, uint16_t srcPort,
                                     uint16_t dstPort, bool fragmented = false, uint8_t ihl = DEFAULT_IPV4_IHL,
                                     size_t totalLength = 0);
std::vector<uint8_t> BuildIpv6Packet(uint8_t nextHeader, const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &src,
                                     const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &dst, uint16_t srcPort,
                                     uint16_t dstPort, const std::vector<uint8_t> &extensionHeaders = {});

bool WaitUntil(const std::function<bool()> &predicate, int timeoutMs);

struct DeliveredRecord {
    uint32_t tsSec = 0;
    uint32_t tsUsec = 0;
    uint32_t inclLen = 0;
    uint32_t origLen = 0;
    std::vector<uint8_t> data;
};

class CallbackCollector {
public:
    static void OnRecord(const OH_TrafficFilter_CaptureRecord *record, void *userData);

    bool WaitForCount(size_t expected, int timeoutMs = DEFAULT_CALLBACK_WAIT_TIMEOUT_MS);
    size_t Count() const;
    std::vector<DeliveredRecord> Snapshot() const;
    void Reset();

private:
    void Push(const OH_TrafficFilter_CaptureRecord &record);

    mutable std::mutex mutex_;
    std::condition_variable condition_;
    std::vector<DeliveredRecord> records_;
};

void PrepareManagerForTeardown();
void DestroyAllCaptureSessions();
bool WaitPendingCleanupIdle(int timeoutMs = DEFAULT_CLEANUP_WAIT_TIMEOUT_MS);
void ResetAllTestState();

void CleanupAllCaptureSessions();
} // namespace OHOS::NetManagerStandard::TrafficFilter::Test

#endif // CAPTURE_SESSION_TEST_UTILS_H
