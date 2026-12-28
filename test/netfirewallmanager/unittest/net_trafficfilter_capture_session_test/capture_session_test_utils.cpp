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

#include "capture_session_test_utils.h"
#include "capture_session_test_fixture.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

#include "capture_session_adapter.h"
#include "net_manager_constants.h"

namespace OHOS::NetManagerStandard::TrafficFilter::Test {
namespace {
constexpr int32_t OPERATION_COUNT = 5;
constexpr int32_t DEFAULT_SESSION_ID = 101;
constexpr uint64_t DEFAULT_SELF_TOKEN_ID = 1001;
constexpr uint8_t IP_VERSION_SHIFT = 4;
constexpr uint8_t IP_IHL_MASK = 0x0F;
constexpr uint8_t IPV4_VERSION = 4;
constexpr uint8_t IPV4_IHL_UNIT = 4;
constexpr uint8_t IPV6_VERSION_FIELD = 0x60;
constexpr size_t IPV4_PROTOCOL_OFFSET = 9;
constexpr size_t IPV4_SRC_IP_OFFSET = 12;
constexpr size_t IPV4_DST_IP_OFFSET = 16;
constexpr size_t IPV4_MIN_HEADER_LEN = 20;
constexpr size_t IPV4_FRAGMENT_FLAG_OFFSET = 7;
constexpr uint8_t IPV4_FRAGMENT_MF_FLAG = 0x01;
constexpr size_t IPV6_HEADER_LEN = 40;
constexpr size_t IPV6_NEXT_HEADER_OFFSET = 6;
constexpr size_t IPV6_SRC_IP_OFFSET = 8;
constexpr size_t IPV6_DST_IP_OFFSET = 24;
constexpr size_t TRANSPORT_PORT_LEN = 4;
constexpr size_t TRANSPORT_SRC_PORT_OFFSET = 0;
constexpr size_t TRANSPORT_DST_PORT_OFFSET = 2;
constexpr size_t TRANSPORT_PORT_LOW_BYTE_OFFSET = 1;
constexpr uint8_t PORT_BYTE_MASK = 0xFF;
constexpr uint8_t PORT_BYTE_SHIFT = 8;
constexpr int CLEANUP_POLL_INTERVAL_MS = 5;
constexpr int32_t ACCESS_TOKEN_DENIED = -1;
constexpr uint16_t IPV6_FRAGMENT_OFFSET_NONZERO = 0x0008;
constexpr uint16_t IPV6_FRAGMENT_OFFSET_FIRST = 0x0001;

size_t OperationIndex(FakeClientOperation operation)
{
    return static_cast<size_t>(operation);
}

struct FakeClientState {
    std::mutex mutex;
    std::array<std::deque<int32_t>, OPERATION_COUNT> queuedResults;
    std::array<int32_t, OPERATION_COUNT> defaultResults = {};
    std::array<int32_t, OPERATION_COUNT> callCounts = {};
    std::array<std::function<void()>, OPERATION_COUNT> hooks;
    std::deque<FakeCreateOutput> createOutputs;
    FakeCreateOutput defaultOutput{ INVALID_FD, false };
    uint64_t lastClientSessionKey = 0;
    NetsysNative::CaptureSessionConfig lastCreateConfig = {};
    NetsysNative::CaptureSessionConfig lastUpdateConfig = {};
    int32_t lastRingbufFd = INVALID_FD;
    std::vector<std::string> callOrder;
};

FakeClientState &ClientState()
{
    static FakeClientState state;
    return state;
}

int32_t PopResultLocked(FakeClientState &state, FakeClientOperation operation)
{
    const size_t index = OperationIndex(operation);
    auto &queue = state.queuedResults[index];
    if (queue.empty()) {
        return state.defaultResults[index];
    }
    const int32_t result = queue.front();
    queue.pop_front();
    return result;
}

int32_t OpenDummyRingbufFd()
{
    return open("/dev/null", O_RDONLY | O_CLOEXEC);
}

std::string OperationName(FakeClientOperation operation)
{
    switch (operation) {
        case FakeClientOperation::CREATE:
            return "create";
        case FakeClientOperation::UPDATE:
            return "update";
        case FakeClientOperation::DESTROY:
            return "destroy";
        case FakeClientOperation::START:
            return "start";
        case FakeClientOperation::STOP:
            return "stop";
        default:
            return "unknown";
    }
}

struct FakeReaderState {
    std::mutex mutex;
    std::condition_variable condition;
    int32_t openResult = 0;
    int32_t waitResult = 0;
    int32_t consumeResult = 0;
    bool holdWait = false;
    bool interrupted = false;
    std::deque<CaptureRecord> records;
    uint64_t visited = 0;
    int32_t openCalls = 0;
    int32_t closeCalls = 0;
    int32_t waitCalls = 0;
    int32_t interruptCalls = 0;
    int32_t consumeCalls = 0;
    int32_t lastOpenFd = INVALID_FD;
    bool opened = false;
    uint64_t malformed = 0;
    uint64_t gapped = 0;
    std::function<void()> closeHook;
};

FakeReaderState &ReaderState()
{
    static FakeReaderState state;
    return state;
}

struct FakeRuntimeState {
    std::atomic<bool> permissionGranted{ true };
    std::atomic<uint64_t> selfTokenId{ DEFAULT_SELF_TOKEN_ID };
    std::atomic<int32_t> failNextPthreadCreate{ 0 };
    std::mutex hookMutex;
    std::function<void()> pthreadCreatePostHook;
};

FakeRuntimeState &RuntimeState()
{
    static FakeRuntimeState state;
    return state;
}
} // namespace

void ResetFakeClient()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    for (size_t i = 0; i < static_cast<size_t>(OPERATION_COUNT); ++i) {
        state.queuedResults[i].clear();
        state.defaultResults[i] = 0;
        state.callCounts[i] = 0;
        state.hooks[i] = nullptr;
    }
    state.createOutputs.clear();
    state.defaultOutput = FakeCreateOutput{ INVALID_FD, false };
    state.lastClientSessionKey = 0;
    state.lastCreateConfig = {};
    state.lastUpdateConfig = {};
    state.lastRingbufFd = INVALID_FD;
    state.callOrder.clear();
}

void PushFakeClientResult(FakeClientOperation operation, int32_t result)
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.queuedResults[OperationIndex(operation)].push_back(result);
}

void SetFakeClientDefaultResult(FakeClientOperation operation, int32_t result)
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.defaultResults[OperationIndex(operation)] = result;
}

void SetFakeNextCreateOutput(const FakeCreateOutput &output)
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.createOutputs.push_back(output);
}

void SetFakeClientHook(FakeClientOperation operation, std::function<void()> hook)
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.hooks[OperationIndex(operation)] = std::move(hook);
}

int32_t GetFakeClientCallCount(FakeClientOperation operation)
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.callCounts[OperationIndex(operation)];
}

std::vector<std::string> GetFakeClientCallOrder()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.callOrder;
}

uint64_t GetFakeLastClientSessionKey()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastClientSessionKey;
}

NetsysNative::CaptureSessionConfig GetFakeLastCreateConfig()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastCreateConfig;
}

NetsysNative::CaptureSessionConfig GetFakeLastUpdateConfig()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastUpdateConfig;
}

int32_t GetFakeLastRingbufFd()
{
    auto &state = ClientState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastRingbufFd;
}

int32_t FakeClientCreate(const NetsysNative::CaptureSessionConfig &config, uint64_t clientSessionKey,
                         int32_t &ringbufFd)
{
    auto &state = ClientState();
    int32_t result = 0;
    FakeCreateOutput output;
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.callCounts[OperationIndex(FakeClientOperation::CREATE)];
        state.callOrder.push_back(OperationName(FakeClientOperation::CREATE));
        state.lastClientSessionKey = clientSessionKey;
        state.lastCreateConfig = config;
        result = PopResultLocked(state, FakeClientOperation::CREATE);
        if (state.createOutputs.empty()) {
            output = state.defaultOutput;
        } else {
            output = state.createOutputs.front();
            state.createOutputs.pop_front();
        }
        hook = state.hooks[OperationIndex(FakeClientOperation::CREATE)];
    }
    int32_t actualFd = output.ringbufFd;
    if (!output.explicitFd) {
        actualFd = OpenDummyRingbufFd();
    }
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.lastRingbufFd = actualFd;
    }
    if (hook) {
        hook();
    }
    ringbufFd = actualFd;
    return result;
}

int32_t FakeClientUpdate(uint64_t clientSessionKey, const NetsysNative::CaptureSessionConfig &config)
{
    (void)clientSessionKey;
    auto &state = ClientState();
    int32_t result = 0;
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.callCounts[OperationIndex(FakeClientOperation::UPDATE)];
        state.callOrder.push_back(OperationName(FakeClientOperation::UPDATE));
        state.lastUpdateConfig = config;
        result = PopResultLocked(state, FakeClientOperation::UPDATE);
        hook = state.hooks[OperationIndex(FakeClientOperation::UPDATE)];
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t FakeClientDestroy(uint64_t clientSessionKey)
{
    (void)clientSessionKey;
    auto &state = ClientState();
    int32_t result = 0;
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.callCounts[OperationIndex(FakeClientOperation::DESTROY)];
        state.callOrder.push_back(OperationName(FakeClientOperation::DESTROY));
        result = PopResultLocked(state, FakeClientOperation::DESTROY);
        hook = state.hooks[OperationIndex(FakeClientOperation::DESTROY)];
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t FakeClientStart(uint64_t clientSessionKey)
{
    (void)clientSessionKey;
    auto &state = ClientState();
    int32_t result = 0;
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.callCounts[OperationIndex(FakeClientOperation::START)];
        state.callOrder.push_back(OperationName(FakeClientOperation::START));
        result = PopResultLocked(state, FakeClientOperation::START);
        hook = state.hooks[OperationIndex(FakeClientOperation::START)];
    }
    if (hook) {
        hook();
    }
    return result;
}

int32_t FakeClientStop(uint64_t clientSessionKey)
{
    (void)clientSessionKey;
    auto &state = ClientState();
    int32_t result = 0;
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.callCounts[OperationIndex(FakeClientOperation::STOP)];
        state.callOrder.push_back(OperationName(FakeClientOperation::STOP));
        result = PopResultLocked(state, FakeClientOperation::STOP);
        hook = state.hooks[OperationIndex(FakeClientOperation::STOP)];
    }
    if (hook) {
        hook();
    }
    return result;
}

void ResetFakeReader()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.openResult = 0;
    state.waitResult = 0;
    state.consumeResult = 0;
    state.holdWait = false;
    state.interrupted = false;
    state.records.clear();
    state.visited = 0;
    state.openCalls = 0;
    state.closeCalls = 0;
    state.waitCalls = 0;
    state.interruptCalls = 0;
    state.consumeCalls = 0;
    state.lastOpenFd = INVALID_FD;
    state.opened = false;
    state.malformed = 0;
    state.gapped = 0;
    state.closeHook = nullptr;
    state.condition.notify_all();
}

void SetFakeReaderOpenResult(int32_t result)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.openResult = result;
}

void SetFakeReaderWaitResult(int32_t result)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.waitResult = result;
    state.condition.notify_all();
}

void SetFakeReaderConsumeResult(int32_t result)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.consumeResult = result;
}

void SetFakeReaderHoldWait(bool hold)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.holdWait = hold;
    if (!hold) {
        state.condition.notify_all();
    }
}

void ReleaseFakeReaderWait()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.holdWait = false;
    state.condition.notify_all();
}

void SetFakeReaderCloseHook(std::function<void()> hook)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.closeHook = std::move(hook);
}

void SetFakeReaderMalformedAndGapped(uint64_t malformed, uint64_t gapped)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.malformed = malformed;
    state.gapped = gapped;
}

void EnqueueFakeRecord(CaptureRecord record)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.records.push_back(std::move(record));
    state.condition.notify_all();
}

void EnqueueFakeRecords(const std::vector<CaptureRecord> &records)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    for (const auto &record : records) {
        state.records.push_back(record);
    }
    state.condition.notify_all();
}

uint64_t GetFakeReaderVisitedCount()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.visited;
}

bool WaitFakeReaderVisitedCount(uint64_t target, int timeoutMs)
{
    auto &state = ReaderState();
    auto *statePtr = &state;
    std::unique_lock<std::mutex> lock(state.mutex);
    return state.condition.wait_for(lock, std::chrono::milliseconds(timeoutMs),
        [statePtr, target]() { return statePtr->visited >= target; });
}

int32_t GetFakeReaderOpenCalls()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.openCalls;
}

int32_t GetFakeReaderCloseCalls()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.closeCalls;
}

int32_t GetFakeReaderWaitCalls()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.waitCalls;
}

int32_t GetFakeReaderInterruptCalls()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.interruptCalls;
}

int32_t GetFakeReaderConsumeCalls()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.consumeCalls;
}

int32_t GetFakeReaderLastOpenFd()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.lastOpenFd;
}

int32_t FakeReaderOpen(int fd)
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    ++state.openCalls;
    state.lastOpenFd = fd;
    state.interrupted = false;
    state.visited = 0;
    const bool wasOpen = state.opened;
    state.opened = (state.openResult == 0 && fd >= 0 && !wasOpen);
    // Open failure does not close the caller-owned fd; the adapter closes it on rollback.
    return state.openResult;
}

void FakeReaderClose()
{
    auto &state = ReaderState();
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.closeCalls;
        if (state.opened && state.lastOpenFd >= 0) {
            close(state.lastOpenFd);
            state.lastOpenFd = INVALID_FD;
        }
        state.opened = false;
        state.interrupted = true;
        state.condition.notify_all();
        hook = state.closeHook;
    }
    if (hook) {
        hook();
    }
}

bool FakeReaderIsOpen()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.opened;
}

int32_t FakeReaderWait(int timeoutMs)
{
    auto &state = ReaderState();
    std::unique_lock<std::mutex> lock(state.mutex);
    ++state.waitCalls;
    if (state.interrupted) {
        state.interrupted = false;
        return 0;
    }
    if (state.waitResult != 0) {
        return state.waitResult;
    }
    if (state.holdWait) {
        state.condition.wait(lock, [&state]() { return !state.holdWait || state.interrupted; });
        if (state.interrupted) {
            state.interrupted = false;
            return 0;
        }
        if (state.waitResult != 0) {
            return state.waitResult;
        }
    }
    if (state.records.empty()) {
        state.condition.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&state]() {
            return state.interrupted || !state.records.empty() || state.waitResult != 0;
        });
    }
    if (state.interrupted) {
        state.interrupted = false;
        return 0;
    }
    return state.waitResult;
}

void FakeReaderInterrupt()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    ++state.interruptCalls;
    state.interrupted = true;
    state.condition.notify_all();
}

int32_t FakeReaderConsume(const RingBufferReader::RecordVisitor &visitor)
{
    if (!visitor) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    auto &state = ReaderState();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        ++state.consumeCalls;
    }
    auto record = std::make_unique<CaptureRecord>();
    bool keepGoing = true;
    while (keepGoing) {
        bool hasRecord = false;
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            if (!state.records.empty()) {
                *record = std::move(state.records.front());
                state.records.pop_front();
                hasRecord = true;
            }
        }
        if (!hasRecord) {
            break;
        }
        keepGoing = visitor(*record);
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            ++state.visited;
            state.condition.notify_all();
        }
    }
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.consumeResult;
}

int32_t FakeReaderDiscardPendingRecords()
{
    return NETMANAGER_SUCCESS;
}

uint64_t FakeReaderMalformedRecords()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.malformed;
}

uint64_t FakeReaderGappedRecords()
{
    auto &state = ReaderState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.gapped;
}

void ResetFakeRuntime()
{
    auto &runtime = RuntimeState();
    runtime.permissionGranted.store(true);
    runtime.selfTokenId.store(DEFAULT_SELF_TOKEN_ID);
    runtime.failNextPthreadCreate.store(0);
    std::lock_guard<std::mutex> lock(runtime.hookMutex);
    runtime.pthreadCreatePostHook = nullptr;
}

void SetCapturePermissionGranted(bool granted)
{
    RuntimeState().permissionGranted.store(granted);
}

void SetFakeSelfTokenId(uint64_t tokenId)
{
    RuntimeState().selfTokenId.store(tokenId);
}

void FailNextPthreadCreate(int32_t count)
{
    RuntimeState().failNextPthreadCreate.store(count);
}

void SetPthreadCreatePostHook(std::function<void()> hook)
{
    auto &runtime = RuntimeState();
    std::lock_guard<std::mutex> lock(runtime.hookMutex);
    runtime.pthreadCreatePostHook = std::move(hook);
}

uint64_t ReadFakeSelfTokenId()
{
    return RuntimeState().selfTokenId.load();
}

int32_t VerifyFakeAccessToken(uint32_t tokenId, const std::string &permissionName)
{
    (void)tokenId;
    (void)permissionName;
    return RuntimeState().permissionGranted.load() ? 0 : ACCESS_TOKEN_DENIED;
}

int32_t MaybeFailPthreadCreate()
{
    auto &runtime = RuntimeState();
    int32_t remaining = runtime.failNextPthreadCreate.load();
    while (remaining > 0) {
        if (runtime.failNextPthreadCreate.compare_exchange_weak(remaining, remaining - 1)) {
            return 1;
        }
    }
    return 0;
}

void RunPthreadCreatePostHook()
{
    auto &runtime = RuntimeState();
    std::function<void()> hook;
    {
        std::lock_guard<std::mutex> lock(runtime.hookMutex);
        hook = runtime.pthreadCreatePostHook;
        runtime.pthreadCreatePostHook = nullptr;
    }
    if (hook) {
        hook();
    }
}

OH_TrafficFilter_CaptureConfig MakeDefaultCaptureConfig()
{
    OH_TrafficFilter_CaptureConfig config = {};
    config.size = sizeof(config);
    config.uid = UINT32_MAX;
    config.direction = OH_TRAFFICFILTER_CAPTURE_DIR_BOTH;
    config.protocol = OH_TRAFFICFILTER_PROTO_ANY;
    config.snaplen = 0;
    config.pcapHeader = 0;
    config.ifindex = 0;
    return config;
}

CaptureRecord MakeCaptureRecord(uint32_t uid, uint8_t direction, std::vector<uint8_t> payload, uint16_t ifindex,
                                uint64_t timestampNs, uint32_t packetLen)
{
    CaptureRecord record;
    record.header.timestampNs = timestampNs;
    record.header.sessionId = DEFAULT_SESSION_ID;
    record.header.packetLen = packetLen == 0 ? static_cast<uint32_t>(payload.size()) : packetLen;
    record.header.capLen = static_cast<uint32_t>(payload.size());
    record.header.ifindex = ifindex;
    record.header.direction = direction;
    record.header.ipVersion = payload.empty() ? 0 : (payload[0] >> IP_VERSION_SHIFT);
    record.header.uid = uid;
    record.payload = std::move(payload);
    return record;
}

std::vector<uint8_t> BuildIpv4Packet(uint8_t protocol, const std::array<uint8_t, TEST_IPV4_ADDRESS_LEN> &src,
                                     const std::array<uint8_t, TEST_IPV4_ADDRESS_LEN> &dst, uint16_t srcPort,
                                     uint16_t dstPort, bool fragmented, uint8_t ihl, size_t totalLength)
{
    const bool hasPorts = protocol == OH_TRAFFICFILTER_PROTO_TCP || protocol == OH_TRAFFICFILTER_PROTO_UDP;
    const size_t baseLength = IPV4_MIN_HEADER_LEN + (hasPorts ? TRANSPORT_PORT_LEN : 0);
    const size_t length = totalLength == 0 ? baseLength : totalLength;
    std::vector<uint8_t> packet(length, 0);
    if (length == 0) {
        return packet;
    }
    packet[0] = static_cast<uint8_t>((IPV4_VERSION << IP_VERSION_SHIFT) | (ihl & IP_IHL_MASK));
    packet[IPV4_PROTOCOL_OFFSET] = protocol;
    if (length >= IPV4_SRC_IP_OFFSET + src.size()) {
        std::copy(src.begin(), src.end(), packet.begin() + IPV4_SRC_IP_OFFSET);
    }
    if (length >= IPV4_DST_IP_OFFSET + dst.size()) {
        std::copy(dst.begin(), dst.end(), packet.begin() + IPV4_DST_IP_OFFSET);
    }
    if (fragmented && length > IPV4_FRAGMENT_FLAG_OFFSET) {
        packet[IPV4_FRAGMENT_FLAG_OFFSET] = IPV4_FRAGMENT_MF_FLAG;
    }
    const size_t headerLength = static_cast<size_t>(ihl) * IPV4_IHL_UNIT;
    if (!fragmented && hasPorts && headerLength >= IPV4_MIN_HEADER_LEN &&
        headerLength + TRANSPORT_PORT_LEN <= length) {
        packet[headerLength + TRANSPORT_SRC_PORT_OFFSET] = static_cast<uint8_t>(srcPort >> PORT_BYTE_SHIFT);
        packet[headerLength + TRANSPORT_SRC_PORT_OFFSET + TRANSPORT_PORT_LOW_BYTE_OFFSET] =
            static_cast<uint8_t>(srcPort & PORT_BYTE_MASK);
        packet[headerLength + TRANSPORT_DST_PORT_OFFSET] = static_cast<uint8_t>(dstPort >> PORT_BYTE_SHIFT);
        packet[headerLength + TRANSPORT_DST_PORT_OFFSET + TRANSPORT_PORT_LOW_BYTE_OFFSET] =
            static_cast<uint8_t>(dstPort & PORT_BYTE_MASK);
    }
    return packet;
}

std::vector<uint8_t> BuildIpv6Packet(uint8_t nextHeader, const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &src,
                                     const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &dst, uint16_t srcPort,
                                     uint16_t dstPort, const std::vector<uint8_t> &extensionHeaders)
{
    const bool hasPorts = extensionHeaders.empty() &&
        (nextHeader == OH_TRAFFICFILTER_PROTO_TCP || nextHeader == OH_TRAFFICFILTER_PROTO_UDP);
    std::vector<uint8_t> packet(IPV6_HEADER_LEN + extensionHeaders.size() +
        (hasPorts ? TRANSPORT_PORT_LEN : 0), 0);
    packet[0] = IPV6_VERSION_FIELD;
    packet[IPV6_NEXT_HEADER_OFFSET] = nextHeader;
    std::copy(src.begin(), src.end(), packet.begin() + IPV6_SRC_IP_OFFSET);
    std::copy(dst.begin(), dst.end(), packet.begin() + IPV6_DST_IP_OFFSET);
    if (!extensionHeaders.empty()) {
        std::copy(extensionHeaders.begin(), extensionHeaders.end(), packet.begin() + IPV6_HEADER_LEN);
    }
    if (hasPorts) {
        packet[IPV6_HEADER_LEN + TRANSPORT_SRC_PORT_OFFSET] =
            static_cast<uint8_t>(srcPort >> PORT_BYTE_SHIFT);
        packet[IPV6_HEADER_LEN + TRANSPORT_SRC_PORT_OFFSET + TRANSPORT_PORT_LOW_BYTE_OFFSET] =
            static_cast<uint8_t>(srcPort & PORT_BYTE_MASK);
        packet[IPV6_HEADER_LEN + TRANSPORT_DST_PORT_OFFSET] =
            static_cast<uint8_t>(dstPort >> PORT_BYTE_SHIFT);
        packet[IPV6_HEADER_LEN + TRANSPORT_DST_PORT_OFFSET + TRANSPORT_PORT_LOW_BYTE_OFFSET] =
            static_cast<uint8_t>(dstPort & PORT_BYTE_MASK);
    }
    return packet;
}

bool WaitUntil(const std::function<bool()> &predicate, int timeoutMs)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return predicate();
}

void CallbackCollector::OnRecord(const OH_TrafficFilter_CaptureRecord *record, void *userData)
{
    if (record == nullptr || userData == nullptr) {
        return;
    }
    static_cast<CallbackCollector *>(userData)->Push(*record);
}

void CallbackCollector::Push(const OH_TrafficFilter_CaptureRecord &record)
{
    DeliveredRecord delivered;
    delivered.tsSec = record.tsSec;
    delivered.tsUsec = record.tsUsec;
    delivered.inclLen = record.inclLen;
    delivered.origLen = record.origLen;
    if (record.data != nullptr && record.inclLen > 0) {
        delivered.data.assign(record.data, record.data + record.inclLen);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    records_.push_back(std::move(delivered));
    condition_.notify_all();
}

bool CallbackCollector::WaitForCount(size_t expected, int timeoutMs)
{
    std::unique_lock<std::mutex> lock(mutex_);
    return condition_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
        [this, expected]() { return records_.size() >= expected; });
}

size_t CallbackCollector::Count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return records_.size();
}

std::vector<DeliveredRecord> CallbackCollector::Snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return records_;
}

void CallbackCollector::Reset()
{
    std::lock_guard<std::mutex> lock(mutex_);
    records_.clear();
}

void PrepareManagerForTeardown()
{
    SetCapturePermissionGranted(true);
    ResetFakeClient();
    ResetFakeRuntime();
    SetCapturePermissionGranted(true);
}

void DestroyAllCaptureSessions()
{
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    std::vector<OH_TrafficFilter_CaptureSession *> handles;
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        handles.reserve(manager.sessions_.size());
        for (const auto &entry : manager.sessions_) {
            handles.push_back(entry.first);
        }
    }
    for (auto *handle : handles) {
        (void)OH_TrafficFilter_StopCapture(handle);
        (void)OH_TrafficFilter_DestroyCaptureSession(handle);
    }
}

bool WaitPendingCleanupIdle(int timeoutMs)
{
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::shared_ptr<TrafficFilterCaptureSession> pendingImpl;
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        if (!manager.pendingCleanup_.empty() && !manager.cleanupThreadRunning_) {
            pendingImpl = manager.pendingCleanup_.front();
        }
    }
    if (pendingImpl != nullptr) {
        manager.AddPendingCleanup(pendingImpl);
    }
    while (std::chrono::steady_clock::now() < deadline) {
        bool idle = false;
        {
            std::lock_guard<std::mutex> lock(manager.mapMutex_);
            idle = manager.pendingCleanup_.empty() && !manager.cleanupThreadRunning_;
            if (!manager.pendingCleanup_.empty()) {
                manager.cleanupCondition_.notify_all();
            }
        }
        if (idle) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(CLEANUP_POLL_INTERVAL_MS));
    }
    std::lock_guard<std::mutex> lock(manager.mapMutex_);
    return manager.pendingCleanup_.empty() && !manager.cleanupThreadRunning_;
}

void ResetAllTestState()
{
    ResetFakeClient();
    ResetFakeReader();
    ResetFakeRuntime();
}

void CleanupAllCaptureSessions()
{
    PrepareManagerForTeardown();
    DestroyAllCaptureSessions();
    (void)WaitPendingCleanupIdle();
    ResetAllTestState();
}
} // namespace OHOS::NetManagerStandard::TrafficFilter::Test

namespace OHOS::NetManagerStandard::CaptureSessionTestSupport {
void ControlledCallback(const OH_TrafficFilter_CaptureRecord *record, void *userData)
{
    if (record == nullptr || userData == nullptr) {
        return;
    }
    auto *control = static_cast<CallbackControl *>(userData);
    control->calls.fetch_add(1);
    if (control->onCall) {
        control->onCall();
    }
    control->collector.OnRecord(record, &control->collector);
    if (control->block.load()) {
        std::unique_lock<std::mutex> lock(control->mutex);
        control->condition.notify_all();
        control->condition.wait(lock, [control]() { return control->release.load(); });
    }
}

std::vector<uint8_t> BuildIpv6WithExtension(uint8_t firstNextHeader, uint8_t extType, uint8_t extLengthField,
    uint8_t followingHeader, const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &src,
    const std::array<uint8_t, TEST_IPV6_ADDRESS_LEN> &dst, uint16_t srcPort, uint16_t dstPort, bool fragmentNonZero,
    size_t extSize, size_t payloadSize, size_t extCount)
{
    const size_t totalExtSize = extSize == 0 ? IPV6_EXT_HEADER_LEN * extCount : extSize;
    std::vector<uint8_t> packet(IPV6_HEADER_LEN + totalExtSize + payloadSize, 0);
    packet[0] = IPV6_VERSION_FIELD;
    packet[IPV6_NEXT_HEADER_OFFSET] = firstNextHeader;
    std::copy(src.begin(), src.end(), packet.begin() + IPV6_SRC_IP_OFFSET);
    std::copy(dst.begin(), dst.end(), packet.begin() + IPV6_DST_IP_OFFSET);
    size_t offset = IPV6_HEADER_LEN;
    for (size_t i = 0; i < extCount; ++i) {
        if (offset + IPV6_EXT_HEADER_MIN_LEN <= packet.size()) {
            packet[offset] = (i + 1 == extCount) ? followingHeader : extType;
            packet[offset + 1] = extLengthField;
        }
        if (extType == IPPROTO_FRAGMENT && offset + TRANSPORT_PORT_LEN <= packet.size()) {
            uint16_t fragmentField = fragmentNonZero ? IPV6_FRAGMENT_OFFSET_NONZERO : IPV6_FRAGMENT_OFFSET_FIRST;
            packet[offset + FRAGMENT_FIELD_HIGH_OFFSET] = static_cast<uint8_t>(fragmentField >> BYTE_SHIFT);
            packet[offset + FRAGMENT_FIELD_LOW_OFFSET] = static_cast<uint8_t>(fragmentField & PORT_BYTE_MASK);
        }
        offset += IPV6_EXT_HEADER_LEN;
    }
    if (offset + TRANSPORT_PORT_LEN <= packet.size()) {
        packet[offset] = static_cast<uint8_t>(srcPort >> BYTE_SHIFT);
        packet[offset + 1] = static_cast<uint8_t>(srcPort & PORT_BYTE_MASK);
        packet[offset + DST_PORT_HIGH_OFFSET] = static_cast<uint8_t>(dstPort >> BYTE_SHIFT);
        packet[offset + DST_PORT_LOW_OFFSET] = static_cast<uint8_t>(dstPort & PORT_BYTE_MASK);
    }
    return packet;
}
} // namespace OHOS::NetManagerStandard::CaptureSessionTestSupport
