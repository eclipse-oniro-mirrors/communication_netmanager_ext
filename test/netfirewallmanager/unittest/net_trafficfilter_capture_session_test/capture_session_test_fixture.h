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
#ifndef CAPTURE_SESSION_TEST_FIXTURE_H
#define CAPTURE_SESSION_TEST_FIXTURE_H


#include <fcntl.h>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "capture_session_adapter.h"
#include "capture_session_test_utils.h"
#include "net_manager_constants.h"

namespace OHOS {
namespace NetManagerStandard {
namespace CaptureSessionTestSupport {
using namespace testing::ext;
using namespace TrafficFilter;
using namespace TrafficFilter::Test;
using SessionState = TrafficFilterCaptureSession::SessionState;

inline constexpr uint32_t TEST_UID = 10005;
inline constexpr uint16_t TEST_PORT = 8080;
inline constexpr uint16_t TEST_IFINDEX = 5;
inline constexpr int32_t WAIT_CALLBACK_MS = 3000;
inline constexpr int32_t WAIT_STATE_MS = 3000;
inline constexpr int32_t OPERATION_LOCK_TIMEOUT_MARGIN_MS = 3500;
inline constexpr int32_t INVALID_RESULT_VALUE = -1;
inline constexpr size_t CAPTURE_RECORD_HEADER_LEN = 16;
inline constexpr size_t IPV4_ADDRESS_LEN = 4;
inline constexpr size_t IPV4_BYTE_C_INDEX = 2;
inline constexpr size_t IPV4_BYTE_D_INDEX = 3;
inline constexpr size_t IPV6_ADDRESS_LEN = 16;
inline constexpr uint8_t IPV6_ADDRESS_FILL_BYTE = 0x20;
inline constexpr uint8_t BYTE_MASK = 0xFF;
inline constexpr uint8_t PROBE_HANDLE_VALUE = 1;
inline constexpr size_t DEFAULT_IPV6_PAYLOAD_SIZE = 4;
inline constexpr size_t IPV6_LAST_BYTE_INDEX = IPV6_ADDRESS_LEN - 1;
inline constexpr size_t IPV6_HEADER_LEN = 40;
inline constexpr uint8_t IPV6_VERSION_FIELD = 0x60;
inline constexpr size_t IPV6_NEXT_HEADER_OFFSET = 6;
inline constexpr size_t IPV6_SRC_IP_OFFSET = 8;
inline constexpr size_t IPV6_DST_IP_OFFSET = 24;
inline constexpr size_t IPV6_EXT_HEADER_MIN_LEN = 2;
inline constexpr size_t IPV6_EXT_HEADER_LEN = 8;
inline constexpr size_t TRANSPORT_PORT_LEN = 4;
inline constexpr size_t FRAGMENT_FIELD_HIGH_OFFSET = 2;
inline constexpr size_t FRAGMENT_FIELD_LOW_OFFSET = 3;
inline constexpr size_t DST_PORT_HIGH_OFFSET = 2;
inline constexpr size_t DST_PORT_LOW_OFFSET = 3;
inline constexpr uint32_t BYTE_SHIFT = 8;
inline constexpr uint8_t IPV4_OCTET_10 = 10;
inline constexpr uint8_t IPV4_OCTET_168 = 168;
inline constexpr uint8_t IPV4_OCTET_192 = 192;
inline constexpr size_t IPV4_HIGH_BYTE_INDEX_4 = 4;
inline constexpr size_t IPV4_HIGH_BYTE_INDEX_5 = 5;
inline constexpr int32_t INVALID_IP_FAMILY_VALUE = 3;
inline constexpr uint16_t TEST_CAPTURE_SRC_PORT = 1000;
inline constexpr uint16_t TEST_CAPTURE_DST_PORT = 443;
inline constexpr uint16_t TEST_CAPTURE_ALT_DST_PORT = 80;
inline constexpr size_t AH_EXTENSION_LEN = 12;
inline constexpr uint32_t TOO_MANY_EXT_HEADER_COUNT = 9;

struct CallbackControl {
    std::mutex mutex;
    std::condition_variable condition;
    std::atomic<int> calls{ 0 };
    std::atomic<bool> block{ false };
    std::atomic<bool> release{ false };
    std::function<void()> onCall;
    CallbackCollector collector;
};

void ControlledCallback(const OH_TrafficFilter_CaptureRecord *record, void *userData);

inline void ReleaseBlockedCallback(CallbackControl &control)
{
    {
        std::lock_guard<std::mutex> lock(control.mutex);
        control.release.store(true);
    }
    control.condition.notify_all();
}

struct PcapCaptureData {
    std::mutex mutex;
    std::vector<uint8_t> bytes;
    uint32_t inclLen = 0;
    uint32_t origLen = 0;
};

inline void PcapCaptureCallback(const OH_TrafficFilter_CaptureRecord *record, void *userData)
{
    if (record == nullptr || userData == nullptr) {
        return;
    }
    auto *data = static_cast<PcapCaptureData *>(userData);
    std::lock_guard<std::mutex> lock(data->mutex);
    data->inclLen = record->inclLen;
    data->origLen = record->origLen;
    if (record->data != nullptr) {
        data->bytes.assign(record->data, record->data + CAPTURE_RECORD_HEADER_LEN + record->inclLen);
    }
}

struct ReentrantCaptureData {
    OH_TrafficFilter_CaptureSession *session = nullptr;
    OH_TrafficFilter_CaptureConfig config = {};
    std::atomic<int> updateResult{ INVALID_RESULT_VALUE };
    std::atomic<int> registerResult{ INVALID_RESULT_VALUE };
    std::atomic<int> unregisterResult{ INVALID_RESULT_VALUE };
    std::atomic<int> startResult{ INVALID_RESULT_VALUE };
    std::atomic<int> stopResult{ INVALID_RESULT_VALUE };
    std::atomic<int> destroyResult{ INVALID_RESULT_VALUE };
    std::atomic<int> calls{ 0 };
};

inline void ReentrantCallback(const OH_TrafficFilter_CaptureRecord *record, void *userData)
{
    (void)record;
    auto *data = static_cast<ReentrantCaptureData *>(userData);
    data->calls.fetch_add(1);
    data->updateResult.store(OH_TrafficFilter_UpdateCaptureConfig(data->session, &data->config));
    data->registerResult.store(
        OH_TrafficFilter_RegisterCaptureCallback(data->session, ReentrantCallback, data));
    data->unregisterResult.store(OH_TrafficFilter_UnregisterCaptureCallback(data->session));
    data->startResult.store(OH_TrafficFilter_StartCapture(data->session));
    data->stopResult.store(OH_TrafficFilter_StopCapture(data->session));
    data->destroyResult.store(OH_TrafficFilter_DestroyCaptureSession(data->session));
}

inline OH_TrafficFilter_IPAddress MakeIpv4Address(uint8_t a, uint8_t b, uint8_t c, uint8_t d,
    OH_TrafficFilter_IPFamily family = OH_TRAFFICFILTER_IP_FAMILY_V4)
{
    OH_TrafficFilter_IPAddress address = {};
    address.family = family;
    address.addr[0] = a;
    address.addr[1] = b;
    address.addr[IPV4_BYTE_C_INDEX] = c;
    address.addr[IPV4_BYTE_D_INDEX] = d;
    return address;
}

inline OH_TrafficFilter_IPAddress MakeIpv6Address(uint8_t suffix,
    OH_TrafficFilter_IPFamily family = OH_TRAFFICFILTER_IP_FAMILY_V6)
{
    OH_TrafficFilter_IPAddress address = {};
    address.family = family;
    for (size_t i = 0; i < IPV6_LAST_BYTE_INDEX; ++i) {
        address.addr[i] = IPV6_ADDRESS_FILL_BYTE;
    }
    address.addr[IPV6_LAST_BYTE_INDEX] = suffix;
    return address;
}

inline OH_TrafficFilter_IPAddress MakeZeroIpv6Address()
{
    OH_TrafficFilter_IPAddress address = {};
    address.family = OH_TRAFFICFILTER_IP_FAMILY_V6;
    return address;
}

inline std::array<uint8_t, IPV4_ADDRESS_LEN> MakeIpv4Array(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    return std::array<uint8_t, IPV4_ADDRESS_LEN>{ a, b, c, d };
}

inline std::array<uint8_t, IPV6_ADDRESS_LEN> AddressBytes(const OH_TrafficFilter_IPAddress &address)
{
    std::array<uint8_t, IPV6_ADDRESS_LEN> bytes = {};
    std::copy(std::begin(address.addr), std::end(address.addr), bytes.begin());
    return bytes;
}

std::vector<uint8_t> BuildIpv6WithExtension(uint8_t firstNextHeader, uint8_t extType, uint8_t extLengthField,
    uint8_t followingHeader, const std::array<uint8_t, IPV6_ADDRESS_LEN> &src,
    const std::array<uint8_t, IPV6_ADDRESS_LEN> &dst, uint16_t srcPort = 0, uint16_t dstPort = 0,
    bool fragmentNonZero = false, size_t extSize = 0, size_t payloadSize = DEFAULT_IPV6_PAYLOAD_SIZE,
    size_t extCount = 1);

class CaptureSessionTest : public testing::Test {
protected:
    void SetUp() override
    {
        ResetAllTestState();
    }

    void TearDown() override
    {
        CleanupAllCaptureSessions();
    }

    static int32_t CreateSession(const OH_TrafficFilter_CaptureConfig &config,
        OH_TrafficFilter_CaptureSession **session)
    {
        return OH_TrafficFilter_CreateCaptureSession(&config, session);
    }

    static OH_TrafficFilter_CaptureSession *CreateSessionOrNull(const OH_TrafficFilter_CaptureConfig &config)
    {
        OH_TrafficFilter_CaptureSession *session = nullptr;
        const int32_t ret = CreateSession(config, &session);
        EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
        EXPECT_NE(session, nullptr);
        return session;
    }

    static std::shared_ptr<TrafficFilterCaptureSession> ImplOf(OH_TrafficFilter_CaptureSession *session)
    {
        return CaptureSessionAdapterManager::GetInstance().FindSession(session);
    }

    static void ExpectState(OH_TrafficFilter_CaptureSession *session, SessionState expected)
    {
        auto impl = ImplOf(session);
        ASSERT_NE(impl, nullptr);
        EXPECT_EQ(impl->GetState(), expected);
    }

    static void ExpectCreateRejected(const OH_TrafficFilter_CaptureConfig &config, int32_t expected =
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM)
    {
        OH_TrafficFilter_CaptureSession *session =
            reinterpret_cast<OH_TrafficFilter_CaptureSession *>(PROBE_HANDLE_VALUE);
        EXPECT_EQ(CreateSession(config, &session), expected);
        EXPECT_EQ(session, nullptr);
    }

    static void ExpectValidConfigCanCreate(const OH_TrafficFilter_CaptureConfig &config)
    {
        OH_TrafficFilter_CaptureSession *session = nullptr;
        const int32_t ret = CreateSession(config, &session);
        EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
        if (session != nullptr) {
            EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
        }
    }

    static void RegisterCollector(OH_TrafficFilter_CaptureSession *session, CallbackCollector &collector)
    {
        EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
            session, CallbackCollector::OnRecord, &collector), OH_TRAFFICFILTER_OK);
    }

    static void StartAndWaitState(OH_TrafficFilter_CaptureSession *session)
    {
        EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
        ExpectState(session, SessionState::STARTED);
    }

    static std::vector<DeliveredRecord> RunFilterCapture(const OH_TrafficFilter_CaptureConfig &config,
        const std::vector<CaptureRecord> &records, size_t expectedDelivered)
    {
        std::vector<DeliveredRecord> delivered;
        OH_TrafficFilter_CaptureSession *session = nullptr;
        const int32_t createRet = CreateSession(config, &session);
        EXPECT_EQ(createRet, OH_TRAFFICFILTER_OK);
        if (session == nullptr) {
            return delivered;
        }
        CallbackCollector collector;
        RegisterCollector(session, collector);
        EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
        EnqueueFakeRecords(records);
        if (!records.empty()) {
            EXPECT_TRUE(WaitFakeReaderVisitedCount(records.size(), WAIT_CALLBACK_MS));
        }
        EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
        EXPECT_TRUE(collector.WaitForCount(expectedDelivered, WAIT_CALLBACK_MS));
        delivered = collector.Snapshot();
        EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
        return delivered;
    }

    static void ExpectCaptureIpConfig(const OH_TrafficFilter_IPAddress &src,
        const OH_TrafficFilter_IPAddress &dst, bool expectValid)
    {
        OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
        config.srcIp = src;
        config.dstIp = dst;
        if (expectValid) {
            ExpectValidConfigCanCreate(config);
        } else {
            ExpectCreateRejected(config);
        }
    }

    static OH_TrafficFilter_IPAddress MakeInvalidHighByteIpv4Address(size_t highByteIndex)
    {
        OH_TrafficFilter_IPAddress address = MakeIpv4Address(IPV4_OCTET_192, IPV4_OCTET_168, 1, 1);
        address.addr[highByteIndex] = 1;
        return address;
    }

    static void ExpectValidCaptureIpValidationCases()
    {
        const OH_TrafficFilter_IPAddress wildcard = {};
        const auto zeroV4 = MakeIpv4Address(0, 0, 0, 0);
        const auto zeroV6 = MakeZeroIpv6Address();
        ExpectCaptureIpConfig(MakeIpv4Address(IPV4_OCTET_192, IPV4_OCTET_168, 1, 1,
            OH_TRAFFICFILTER_IP_FAMILY_UNSPEC), wildcard, true);
        ExpectCaptureIpConfig(MakeIpv6Address(1), wildcard, true);
        ExpectCaptureIpConfig(zeroV4, zeroV4, true);
        ExpectCaptureIpConfig(zeroV6, zeroV6, true);
        ExpectCaptureIpConfig(MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1), zeroV6, true);
        ExpectCaptureIpConfig(zeroV6, MakeIpv6Address(1), true);
        ExpectCaptureIpConfig(zeroV4, zeroV6, true);
    }

    static void ExpectInvalidCaptureIpValidationCases()
    {
        const OH_TrafficFilter_IPAddress wildcard = {};
        const auto ipv4 = MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1);
        const auto ipv6 = MakeIpv6Address(1);
        const auto invalidFamilyV4 = MakeIpv4Address(IPV4_OCTET_192, IPV4_OCTET_168, 1, 1,
            static_cast<OH_TrafficFilter_IPFamily>(INVALID_IP_FAMILY_VALUE));
        auto invalidFamilyV6 = MakeIpv6Address(1);
        invalidFamilyV6.family = static_cast<OH_TrafficFilter_IPFamily>(INVALID_IP_FAMILY_VALUE);
        ExpectCaptureIpConfig(MakeInvalidHighByteIpv4Address(IPV4_HIGH_BYTE_INDEX_5), wildcard, false);
        ExpectCaptureIpConfig(invalidFamilyV4, wildcard, false);
        ExpectCaptureIpConfig(wildcard, MakeInvalidHighByteIpv4Address(IPV4_HIGH_BYTE_INDEX_4), false);
        ExpectCaptureIpConfig(wildcard, invalidFamilyV6, false);
        ExpectCaptureIpConfig(ipv4, ipv6, false);
        ExpectCaptureIpConfig(ipv6, ipv4, false);
        ExpectCaptureIpConfig(MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1,
            OH_TRAFFICFILTER_IP_FAMILY_UNSPEC), ipv6, false);
    }

    static void ExpectCaptureIpValidationCases()
    {
        ExpectValidCaptureIpValidationCases();
        ExpectInvalidCaptureIpValidationCases();
    }

    static void AppendIpv6BaseProtocolRecords(std::vector<CaptureRecord> &records, uint32_t &len,
        const std::array<uint8_t, IPV6_ADDRESS_LEN> &src, const std::array<uint8_t, IPV6_ADDRESS_LEN> &dst)
    {
        const uint8_t extTypes[] = { IPPROTO_HOPOPTS, IPPROTO_ROUTING, IPPROTO_DSTOPTS };
        uint64_t timestampNs = 1;
        records.push_back(MakeCaptureRecord(TEST_UID, 1, {}, 0, timestampNs++, len++));
        std::vector<uint8_t> truncated(IPV6_HEADER_LEN - 1, 0);
        truncated[0] = IPV6_VERSION_FIELD;
        records.push_back(MakeCaptureRecord(TEST_UID, 1, truncated, 0, timestampNs++, len++));
        records.push_back(MakeCaptureRecord(TEST_UID, 1,
            BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT), 0, timestampNs++, len++));
        records.push_back(MakeCaptureRecord(TEST_UID, 1,
            BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_ALT_DST_PORT), 0, timestampNs++, len++));
        for (uint8_t extType : extTypes) {
            records.push_back(MakeCaptureRecord(TEST_UID, 1,
                BuildIpv6WithExtension(extType, extType, 0, OH_TRAFFICFILTER_PROTO_TCP, src, dst,
                TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT), 0, timestampNs++, len++));
        }
    }

    static void AppendIpv6ExtensionRecords(std::vector<CaptureRecord> &records, uint32_t &len,
        const std::array<uint8_t, IPV6_ADDRESS_LEN> &src, const std::array<uint8_t, IPV6_ADDRESS_LEN> &dst)
    {
        uint64_t timestampNs = 1;
        // AH extension: (length + 2) * 4 = 12 bytes.
        std::vector<uint8_t> ahPacket(IPV6_HEADER_LEN + AH_EXTENSION_LEN + TRANSPORT_PORT_LEN, 0);
        ahPacket[0] = IPV6_VERSION_FIELD;
        ahPacket[IPV6_NEXT_HEADER_OFFSET] = IPPROTO_AH;
        std::copy(src.begin(), src.end(), ahPacket.begin() + IPV6_SRC_IP_OFFSET);
        std::copy(dst.begin(), dst.end(), ahPacket.begin() + IPV6_DST_IP_OFFSET);
        ahPacket[IPV6_HEADER_LEN] = OH_TRAFFICFILTER_PROTO_TCP;
        ahPacket[IPV6_HEADER_LEN + 1] = 1;
        const size_t ahPortOffset = IPV6_HEADER_LEN + AH_EXTENSION_LEN;
        ahPacket[ahPortOffset] = static_cast<uint8_t>(TEST_CAPTURE_SRC_PORT >> BYTE_SHIFT);
        ahPacket[ahPortOffset + 1] = static_cast<uint8_t>(TEST_CAPTURE_SRC_PORT & BYTE_MASK);
        ahPacket[ahPortOffset + DST_PORT_HIGH_OFFSET] =
            static_cast<uint8_t>(TEST_CAPTURE_DST_PORT >> BYTE_SHIFT);
        ahPacket[ahPortOffset + DST_PORT_LOW_OFFSET] =
            static_cast<uint8_t>(TEST_CAPTURE_DST_PORT & BYTE_MASK);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, ahPacket, 0, timestampNs++, len++));
        // Fragment extension with zero offset and following TCP ports.
        std::vector<uint8_t> fragmentPacket = BuildIpv6WithExtension(IPPROTO_FRAGMENT, IPPROTO_FRAGMENT, 0,
            OH_TRAFFICFILTER_PROTO_TCP, src, dst, TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, fragmentPacket, 0, timestampNs++, len++));
        // Fragment extension with non-zero offset has no ports.
        std::vector<uint8_t> fragmentNonZero = BuildIpv6WithExtension(IPPROTO_FRAGMENT, IPPROTO_FRAGMENT, 0,
            OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT, true);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, fragmentNonZero, 0, timestampNs++, len++));
        // Truncated extension header (<2 bytes).
        std::vector<uint8_t> truncatedExt = BuildIpv6WithExtension(IPPROTO_HOPOPTS, IPPROTO_HOPOPTS, 0,
            OH_TRAFFICFILTER_PROTO_TCP, src, dst, TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT);
        truncatedExt.resize(IPV6_HEADER_LEN + 1);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, truncatedExt, 0, timestampNs++, len++));
        // Extension length exceeds packet bytes.
        std::vector<uint8_t> extTooLong(IPV6_HEADER_LEN + IPV6_EXT_HEADER_LEN + TRANSPORT_PORT_LEN, 0);
        extTooLong[0] = IPV6_VERSION_FIELD;
        extTooLong[IPV6_NEXT_HEADER_OFFSET] = IPPROTO_HOPOPTS;
        std::copy(src.begin(), src.end(), extTooLong.begin() + IPV6_SRC_IP_OFFSET);
        std::copy(dst.begin(), dst.end(), extTooLong.begin() + IPV6_DST_IP_OFFSET);
        extTooLong[IPV6_HEADER_LEN] = OH_TRAFFICFILTER_PROTO_TCP;
        extTooLong[IPV6_HEADER_LEN + 1] = 1;
        records.push_back(MakeCaptureRecord(TEST_UID, 1, extTooLong, 0, timestampNs++, len++));
        // Too many extension headers (9).
        std::vector<uint8_t> tooManyExt = BuildIpv6WithExtension(IPPROTO_HOPOPTS, IPPROTO_HOPOPTS, 0,
            OH_TRAFFICFILTER_PROTO_TCP, src, dst, TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT, false,
            IPV6_EXT_HEADER_LEN * TOO_MANY_EXT_HEADER_COUNT, DEFAULT_IPV6_PAYLOAD_SIZE,
            TOO_MANY_EXT_HEADER_COUNT);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, tooManyExt, 0, timestampNs++, len++));
        // Truncated fragment header (<8 bytes).
        std::vector<uint8_t> truncatedFragment = BuildIpv6WithExtension(IPPROTO_FRAGMENT, IPPROTO_FRAGMENT, 0,
            OH_TRAFFICFILTER_PROTO_TCP, src, dst, TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT);
        truncatedFragment.resize(IPV6_HEADER_LEN + TRANSPORT_PORT_LEN);
        records.push_back(MakeCaptureRecord(TEST_UID, 1, truncatedFragment, 0, timestampNs++, len++));
    }

    static void InstallBlockingCreateHook(std::mutex &hookMutex, std::condition_variable &hookCondition,
        bool &hookEntered, bool &hookRelease, uintptr_t &probedHandle)
    {
        SetFakeClientHook(FakeClientOperation::CREATE,
            [&hookMutex, &hookCondition, &hookEntered, &hookRelease, &probedHandle]() {
                {
                    std::lock_guard<std::mutex> lock(hookMutex);
                    probedHandle = static_cast<uintptr_t>(GetFakeLastClientSessionKey());
                    hookEntered = true;
                }
                hookCondition.notify_all();
                std::unique_lock<std::mutex> lock(hookMutex);
                hookCondition.wait(lock, [&hookRelease]() { return hookRelease; });
            });
    }

    static void InstallBlockingUpdateHook(std::mutex &hookMutex, std::condition_variable &hookCondition,
        bool &hookEntered, bool &hookRelease)
    {
        SetFakeClientHook(FakeClientOperation::UPDATE, [&hookMutex, &hookCondition, &hookEntered, &hookRelease]() {
            std::unique_lock<std::mutex> lock(hookMutex);
            hookEntered = true;
            hookCondition.notify_all();
            hookCondition.wait(lock, [&hookRelease]() { return hookRelease; });
        });
    }

    static void RunBlockedOperations(OH_TrafficFilter_CaptureSession *session,
        const OH_TrafficFilter_CaptureConfig &config, std::atomic<int> &updateResult,
        std::atomic<int> &unregisterResult, std::atomic<int> &startResult, std::atomic<int> &stopResult,
        std::atomic<int> &destroyResult)
    {
        std::thread updateThread([session, &config, &updateResult]() {
            updateResult.store(OH_TrafficFilter_UpdateCaptureConfig(session, &config));
        });
        std::thread unregisterThread([session, &unregisterResult]() {
            unregisterResult.store(OH_TrafficFilter_UnregisterCaptureCallback(session));
        });
        std::thread startThread([session, &startResult]() {
            startResult.store(OH_TrafficFilter_StartCapture(session));
        });
        std::thread stopThread([session, &stopResult]() {
            stopResult.store(OH_TrafficFilter_StopCapture(session));
        });
        std::thread destroyThread([session, &destroyResult]() {
            destroyResult.store(OH_TrafficFilter_DestroyCaptureSession(session));
        });
        updateThread.join();
        unregisterThread.join();
        startThread.join();
        stopThread.join();
        destroyThread.join();
    }
};

} // namespace CaptureSessionTestSupport
} // namespace NetManagerStandard
} // namespace OHOS

#endif // CAPTURE_SESSION_TEST_FIXTURE_H
