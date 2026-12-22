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
#include "capture_session_test_fixture.h"

#if defined(__cpp_exceptions)
#include <stdexcept>
#endif

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace CaptureSessionTestSupport;

constexpr uint8_t TEST_SNAPLEN_128 = 128;
constexpr uint8_t TEST_SNAPLEN_64 = 64;
constexpr uint8_t TEST_SNAPLEN_3 = 3;
constexpr uint8_t TEST_SNAPLEN_4 = 4;
constexpr uint8_t TEST_PCAP_HEADER_NONZERO = 2;
constexpr uint8_t TEST_PCAP_HEADER_OTHER = 7;
constexpr uint8_t TEST_PCAP_HEADER_MAX = 255;
constexpr uint8_t TEST_INVALID_PROTOCOL = 99;
constexpr uint16_t TEST_DST_PORT_START = 9090;
constexpr uint16_t TEST_DST_PORT_END = 9099;
constexpr uint16_t TEST_SRC_PORT_END = 1001;
constexpr uint16_t TEST_PORT_999 = 999;
constexpr uint16_t TEST_PORT_2000 = 2000;
constexpr uint16_t TEST_PORT_1999 = 1999;
constexpr uint16_t TEST_PORT_53 = 53;
constexpr uint16_t TEST_PORT_54 = 54;
constexpr uint16_t TEST_PORT_1234 = 1234;
constexpr uint16_t TEST_PORT_1235 = 1235;
constexpr uint16_t TEST_PORT_5000 = 5000;
constexpr uint16_t TEST_PORT_5001 = 5001;
constexpr uint16_t TEST_PORT_90 = 90;
constexpr uint16_t TEST_PORT_91 = 91;
constexpr uint16_t TEST_PORT_100 = 100;
constexpr uint16_t TEST_PORT_200 = 200;
constexpr uint32_t TEST_IFINDEX_7 = 7;
constexpr uintptr_t TEST_UNKNOWN_HANDLE_VALUE = 0x1234;
constexpr uint64_t TEST_SESSION_KEY_9988 = 9988ULL;
constexpr uint64_t TEST_SESSION_KEY_8877 = 8877ULL;
constexpr int32_t TEST_SHORT_WAIT_MS = 100;
constexpr int32_t TEST_SLEEP_20_MS = 20;
constexpr int32_t TEST_SLEEP_50_MS = 50;
constexpr int32_t TEST_EXPECTED_CALLS_TWO = 2;
constexpr int32_t TEST_EXPECTED_CALLS_THREE = 3;
constexpr int32_t TEST_EXPECTED_CALLS_FOUR = 4;
constexpr int32_t TEST_EXPECTED_CALLS_FIVE = 5;
constexpr int32_t TEST_EXPECTED_CALLS_SIX = 6;
constexpr size_t TEST_EXPECTED_RECORDS_TWO = 2;
constexpr size_t TEST_EXPECTED_RECORDS_THREE = 3;
constexpr size_t TEST_EXPECTED_RECORDS_SIX = 6;
constexpr uint64_t TEST_TS_1000_NS = 1000ULL;
constexpr uint64_t TEST_TS_2000_NS = 2000ULL;
constexpr uint64_t TEST_TS_3000_NS = 3000ULL;
constexpr uint64_t TEST_TS_1500000123_NS = 1500000123ULL;
constexpr uint64_t TEST_TS_2000000000_NS = 2000000000ULL;
constexpr uint64_t TEST_TS_3000456000_NS = 3000456000ULL;
constexpr uint32_t TEST_PACKET_LEN_99 = 99;
constexpr uint32_t TEST_PACKET_LEN_500 = 500;
constexpr uint32_t TEST_PACKET_LEN_78 = 78;
constexpr uint32_t TEST_PCAP_TS_SEC = 3;
constexpr uint32_t TEST_PCAP_TS_USEC = 456;
constexpr size_t TEST_PCAP_TOTAL_LEN = 20;
constexpr size_t TEST_PCAP_HEADER_OFFSET = 16;
constexpr uint8_t TEST_BYTE_45 = 0x45;
constexpr uint8_t TEST_BYTE_AA = 0xAA;
constexpr uint8_t TEST_BYTE_BB = 0xBB;
constexpr uint8_t TEST_BYTE_CC = 0xCC;
constexpr uint8_t TEST_BYTE_DD = 0xDD;
constexpr uint8_t TEST_BYTE_EE = 0xEE;
constexpr uint8_t TEST_BYTE_FF = 0xFF;
constexpr uint8_t TEST_BYTE_50 = 0x50;
constexpr uint8_t TEST_BYTE_44 = 0x44;
constexpr uint8_t TEST_BYTE_4F = 0x4F;
constexpr uint8_t TEST_PAYLOAD_BYTE_1 = 1;
constexpr uint8_t TEST_PAYLOAD_BYTE_2 = 2;
constexpr uint8_t TEST_PAYLOAD_BYTE_3 = 3;
constexpr uint8_t TEST_PAYLOAD_BYTE_4 = 4;
constexpr uint8_t TEST_PAYLOAD_BYTE_5 = 5;
constexpr uint8_t TEST_PAYLOAD_BYTE_6 = 6;
constexpr uint8_t TEST_PAYLOAD_VALUE_10 = 10;
constexpr uint8_t TEST_PAYLOAD_VALUE_20 = 20;
constexpr uint8_t TEST_PAYLOAD_VALUE_30 = 30;
constexpr uint8_t TEST_PAYLOAD_VALUE_40 = 40;
constexpr uint8_t TEST_PAYLOAD_VALUE_50 = 50;
constexpr uint32_t TEST_TS_USEC_500000 = 500000;
constexpr uint8_t TEST_OCTET_2 = 2;
constexpr uint8_t TEST_OCTET_3 = 3;
constexpr uint8_t TEST_OCTET_4 = 4;
constexpr uint8_t TEST_OCTET_200 = 200;
constexpr uint32_t TEST_SMALL_LEN_2 = 2;
constexpr uint32_t TEST_SMALL_LEN_3 = 3;
constexpr uint32_t TEST_SMALL_LEN_4 = 4;
constexpr uint32_t TEST_SMALL_LEN_5 = 5;
constexpr uint32_t TEST_SMALL_LEN_6 = 6;
constexpr uint32_t TEST_SMALL_LEN_7 = 7;
constexpr uint32_t TEST_SMALL_LEN_8 = 8;
constexpr uint32_t TEST_SMALL_LEN_9 = 9;
constexpr uint32_t TEST_SMALL_LEN_10 = 10;
constexpr uint32_t TEST_SMALL_LEN_11 = 11;
constexpr uint32_t TEST_SMALL_LEN_12 = 12;
constexpr uint32_t TEST_SMALL_LEN_19 = 19;
constexpr uint32_t TEST_SMALL_LEN_22 = 22;
constexpr uint32_t TEST_SMALL_LEN_28 = 28;
constexpr size_t TEST_RESULT_INDEX_2 = 2;
constexpr size_t TEST_RESULT_INDEX_3 = 3;
constexpr size_t TEST_RESULT_INDEX_4 = 4;
constexpr size_t TEST_RESULT_INDEX_5 = 5;
constexpr uint32_t TEST_CONFIG_EXTRA_SIZE = 8;
constexpr uint8_t TEST_INVALID_DIRECTION = 3;
constexpr uint8_t TEST_INVALID_PROTOCOL_2 = 2;
constexpr uint8_t TEST_MAX_BYTE = 255;
constexpr uint8_t TEST_IPV6_SUFFIX_2 = 2;
constexpr uint8_t TEST_IPV6_SUFFIX_6 = 6;
constexpr uint8_t TEST_IPV6_SUFFIX_7 = 7;
constexpr uint8_t TEST_IPV6_SUFFIX_9 = 9;
constexpr uint32_t TEST_OTHER_UID = 12345;
constexpr uint8_t TEST_IPV4_IHL_WITH_OPTIONS = 6;
constexpr uint8_t TEST_BYTE_06 = 6;
constexpr uint16_t TEST_PORT_2 = 2;
constexpr uint16_t TEST_PORT_99 = 99;

uint32_t ReadLe32(const std::vector<uint8_t> &bytes, size_t offset)
{
    constexpr uint32_t BIT_SHIFT_8 = 8;
    constexpr uint32_t BIT_SHIFT_16 = 16;
    constexpr uint32_t BIT_SHIFT_24 = 24;
    constexpr size_t offsetOne = 1;
    constexpr size_t offsetTwo = 2;
    constexpr size_t offsetThree = 3;
    return static_cast<uint32_t>(bytes[offset]) |
        (static_cast<uint32_t>(bytes[offset + offsetOne]) << BIT_SHIFT_8) |
        (static_cast<uint32_t>(bytes[offset + offsetTwo]) << BIT_SHIFT_16) |
        (static_cast<uint32_t>(bytes[offset + offsetThree]) << BIT_SHIFT_24);
}

#if defined(__cpp_exceptions)
void ThrowingCaptureCallback(const OH_TrafficFilter_CaptureRecord *record, void *userData)
{
    (void)record;
    if (userData != nullptr) {
        static_cast<std::atomic<int32_t> *>(userData)->fetch_add(1);
    }
    throw std::runtime_error("capture callback exception");
}
#endif

HWTEST_F(CaptureSessionTest, CreateCaptureSession001, TestSize.Level1)
{
    // Arrange: null output pointer and null config.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session =
        reinterpret_cast<OH_TrafficFilter_CaptureSession *>(PROBE_HANDLE_VALUE);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_CreateCaptureSession(&config, nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_CreateCaptureSession(nullptr, &session), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(session, nullptr);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::CREATE), 0);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession002, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.uid = TEST_UID;
    config.direction = OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS;
    config.protocol = OH_TRAFFICFILTER_PROTO_UDP;
    config.snaplen = TEST_SNAPLEN_128;
    config.pcapHeader = 1;
    config.srcIp = MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1);
    config.dstIp = MakeIpv4Address(IPV4_OCTET_10, 0, 0, 0);
    config.srcPortStart = TEST_PORT;
    config.dstPortStart = TEST_DST_PORT_START;
    config.dstPortEnd = TEST_DST_PORT_END;
    config.ifindex = TEST_IFINDEX;
    OH_TrafficFilter_CaptureSession *session = nullptr;

    // Act
    const int32_t ret = CreateSession(config, &session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    ASSERT_NE(session, nullptr);
    ExpectState(session, SessionState::CREATED);
    const auto ipcConfig = GetFakeLastCreateConfig();
    EXPECT_EQ(ipcConfig.size, sizeof(ipcConfig));
    EXPECT_EQ(ipcConfig.uid, config.uid);
    EXPECT_EQ(ipcConfig.direction, config.direction);
    EXPECT_EQ(ipcConfig.protocol, config.protocol);
    EXPECT_EQ(ipcConfig.snaplen, config.snaplen);
    EXPECT_EQ(ipcConfig.pcapHeader, config.pcapHeader);
    EXPECT_EQ(ipcConfig.srcIp.family, static_cast<uint32_t>(OH_TRAFFICFILTER_IP_FAMILY_V4));
    EXPECT_EQ(ipcConfig.srcIp.addr[0], IPV4_OCTET_10);
    EXPECT_EQ(ipcConfig.srcIp.addr[IPV4_BYTE_D_INDEX], 1);
    EXPECT_EQ(ipcConfig.dstIp.family, static_cast<uint32_t>(OH_TRAFFICFILTER_IP_FAMILY_V4));
    EXPECT_EQ(ipcConfig.dstIp.addr[0], IPV4_OCTET_10);
    EXPECT_EQ(ipcConfig.srcPortStart, TEST_PORT);
    EXPECT_EQ(ipcConfig.dstPortStart, TEST_DST_PORT_START);
    EXPECT_EQ(ipcConfig.dstPortEnd, TEST_DST_PORT_END);
    EXPECT_EQ(ipcConfig.ifindex, TEST_IFINDEX);
    EXPECT_EQ(GetFakeReaderOpenCalls(), 1);
    EXPECT_EQ(GetFakeReaderLastOpenFd(), GetFakeLastRingbufFd());
    EXPECT_EQ(GetFakeReaderOpenCalls(), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession003, TestSize.Level1)
{
    // Arrange: size boundary and invalid scalar fields.
    const auto minSize = static_cast<uint32_t>(offsetof(OH_TrafficFilter_CaptureConfig, ifindex) +
        sizeof(uint32_t));
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.size = minSize;
    // Act & Assert: exact minimum size is accepted.
    ExpectValidConfigCanCreate(config);

    config.size = minSize - 1;
    ExpectCreateRejected(config);
    config.size = 0;
    ExpectCreateRejected(config);
    config.size = sizeof(config) + TEST_CONFIG_EXTRA_SIZE;
    ExpectValidConfigCanCreate(config);

    config = MakeDefaultCaptureConfig();
    config.direction = TEST_INVALID_DIRECTION;
    ExpectCreateRejected(config);

    config = MakeDefaultCaptureConfig();
    config.protocol = TEST_INVALID_PROTOCOL_2;
    ExpectCreateRejected(config);
    config.protocol = TEST_MAX_BYTE;
    ExpectCreateRejected(config);

    config = MakeDefaultCaptureConfig();
    config.pcapHeader = TEST_PCAP_HEADER_NONZERO;
    ExpectValidConfigCanCreate(config);
    config.pcapHeader = TEST_MAX_BYTE;
    ExpectValidConfigCanCreate(config);

    config = MakeDefaultCaptureConfig();
    config.ifindex = UINT16_MAX;
    ExpectValidConfigCanCreate(config);
    config.ifindex = static_cast<uint32_t>(UINT16_MAX) + 1;
    ExpectCreateRejected(config);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::CREATE), TEST_EXPECTED_CALLS_FIVE);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession004, TestSize.Level1)
{
    // Arrange & Act & Assert: single IP address validation and wildcard branches.
    ExpectCaptureIpValidationCases();
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession005, TestSize.Level1)
{
    // Arrange & Act & Assert: port range validation branches.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.srcPortStart = 0;
    config.srcPortEnd = 1;
    ExpectCreateRejected(config);

    config = MakeDefaultCaptureConfig();
    config.srcPortStart = TEST_CAPTURE_SRC_PORT;
    config.srcPortEnd = 0;
    ExpectValidConfigCanCreate(config);

    config.srcPortEnd = TEST_PORT_999;
    ExpectCreateRejected(config);

    config.srcPortEnd = TEST_CAPTURE_SRC_PORT;
    ExpectValidConfigCanCreate(config);

    config = MakeDefaultCaptureConfig();
    config.dstPortStart = 0;
    config.dstPortEnd = 1;
    ExpectCreateRejected(config);

    config = MakeDefaultCaptureConfig();
    config.dstPortStart = TEST_PORT_2000;
    config.dstPortEnd = 0;
    ExpectValidConfigCanCreate(config);

    config.dstPortEnd = TEST_PORT_1999;
    ExpectCreateRejected(config);

    config.dstPortEnd = TEST_PORT_2000;
    ExpectValidConfigCanCreate(config);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession006, TestSize.Level1)
{
    // Arrange: map each base error to public error codes.
    struct ErrorCase {
        int32_t base;
        int32_t expected;
    };
    const std::vector<ErrorCase> cases = {
        { NETMANAGER_ERR_INVALID_PARAMETER, OH_TRAFFICFILTER_ERROR_INVALID_PARAM },
        { NETMANAGER_ERR_INCORRECT_USAGE, OH_TRAFFICFILTER_ERROR_INVALID_PARAM },
        { NETMANAGER_ERR_PERMISSION_DENIED, OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED },
        { NETMANAGER_EXT_ERR_CAPTURE_PERMISSION_DENIED, OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED },
        { NETMANAGER_EXT_ERR_CAPTURE_SESSION_EXISTS, OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_EXISTS },
        { NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND, OH_TRAFFICFILTER_ERROR_NOT_FOUND },
        { NETMANAGER_EXT_ERR_CAPTURE_NOT_OWNER, OH_TRAFFICFILTER_ERROR_NOT_FOUND },
        { NETMANAGER_EXT_ERR_CAPTURE_LIMIT_EXCEEDED, OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_LIMIT },
        { NETMANAGER_ERR_INTERNAL, OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR },
        { NETMANAGER_EXT_ERR_CAPTURE_RESOURCE, OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR },
    };
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    for (const auto &item : cases) {
        ResetFakeClient();
        ResetFakeReader();
        PushFakeClientResult(FakeClientOperation::CREATE, item.base);
        OH_TrafficFilter_CaptureSession *session = nullptr;
        EXPECT_EQ(CreateSession(config, &session), item.expected);
        EXPECT_EQ(session, nullptr);
        EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::CREATE), 1);
        EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 0);
    }
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession007, TestSize.Level1)
{
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    SetFakeNextCreateOutput(FakeCreateOutput{ INVALID_FD, true });
    OH_TrafficFilter_CaptureSession *session = nullptr;
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::CREATE), 1);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession008, TestSize.Level1)
{
    // Arrange: reader open failure rolls back remote session and closes fd.
    SetFakeReaderOpenResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    int32_t ret = CreateSession(config, &session);
    EXPECT_EQ(ret, OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    const int32_t fd = GetFakeLastRingbufFd();
    EXPECT_GE(fd, 0);
    EXPECT_EQ(fcntl(fd, F_GETFD), INVALID_FD);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_GE(GetFakeReaderCloseCalls(), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession009, TestSize.Level1)
{
    // Arrange: rollback destroy failures queue pending cleanup, thread spawn failure leaves it pending.
    FailNextPthreadCreate(1);
    SetFakeReaderOpenResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.sessions_.empty());
        ASSERT_EQ(manager.pendingCleanup_.size(), 1U);
        EXPECT_FALSE(manager.cleanupThreadRunning_);
    }
    EXPECT_TRUE(WaitPendingCleanupIdle(WAIT_CALLBACK_MS));
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.pendingCleanup_.empty());
        EXPECT_TRUE(manager.cleanupRetryCounts_.empty());
        EXPECT_FALSE(manager.cleanupThreadRunning_);
    }
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_THREE);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession010, TestSize.Level1)
{
    // Arrange: direct pending cleanup handles null, deduplicates, and drains after retry.
    ResetAllTestState();
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    auto impl = std::make_shared<TrafficFilterCaptureSession>(config, TEST_SESSION_KEY_9988);
    impl->remoteSessionAlive_.store(true);
    FailNextPthreadCreate(1);
    manager.AddPendingCleanup(nullptr);
    manager.AddPendingCleanup(impl);
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_EQ(manager.pendingCleanup_.size(), 1U);
        EXPECT_FALSE(manager.cleanupThreadRunning_);
    }
    manager.AddPendingCleanup(impl);
    EXPECT_TRUE(WaitPendingCleanupIdle(WAIT_CALLBACK_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession011, TestSize.Level1)
{
    // Arrange: cleanup worker retries a failed remote destroy until it succeeds.
    ResetAllTestState();
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    auto impl = std::make_shared<TrafficFilterCaptureSession>(config, TEST_SESSION_KEY_8877);
    impl->remoteSessionAlive_.store(true);
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);
    manager.AddPendingCleanup(impl);
    EXPECT_TRUE(WaitPendingCleanupIdle(WAIT_CALLBACK_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_TWO);
    EXPECT_TRUE(WaitPendingCleanupIdle(TEST_SHORT_WAIT_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_TWO);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession015, TestSize.Level1)
{
    // Arrange: missing ringbuf fd rollback destroy keeps failing until cleanup gives up and force-cleans.
    SetFakeNextCreateOutput(FakeCreateOutput{ INVALID_FD, true });
    SetFakeClientDefaultResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    EXPECT_TRUE(WaitPendingCleanupIdle(WAIT_CALLBACK_MS));
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.sessions_.empty());
        EXPECT_TRUE(manager.pendingCleanup_.empty());
        EXPECT_TRUE(manager.cleanupRetryCounts_.empty());
        EXPECT_FALSE(manager.cleanupThreadRunning_);
    }
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_SIX);
    EXPECT_EQ(GetFakeReaderOpenCalls(), 0);
    EXPECT_GE(GetFakeReaderCloseCalls(), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession016, TestSize.Level1)
{
    // Arrange: cleanup retries destroy up to the limit, then force-cleans and removes pending entry.
    ResetAllTestState();
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    auto impl = std::make_shared<TrafficFilterCaptureSession>(config, TEST_SESSION_KEY_8877);
    impl->remoteSessionAlive_.store(true);
    SetFakeClientDefaultResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);
    manager.AddPendingCleanup(impl);

    // Act & Assert
    EXPECT_TRUE(WaitPendingCleanupIdle(WAIT_CALLBACK_MS));
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.pendingCleanup_.empty());
        EXPECT_TRUE(manager.cleanupRetryCounts_.empty());
        EXPECT_FALSE(manager.cleanupThreadRunning_);
    }
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_FOUR);
    EXPECT_EQ(impl->GetState(), SessionState::DESTROYED);
    EXPECT_FALSE(impl->remoteSessionAlive_.load());
    EXPECT_GE(GetFakeReaderCloseCalls(), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession017, TestSize.Level1)
{
    // Arrange: missing ringbuf fd treats remote NOT_FOUND as already destroyed.
    SetFakeNextCreateOutput(FakeCreateOutput{ INVALID_FD, true });
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.sessions_.empty());
        EXPECT_TRUE(manager.pendingCleanup_.empty());
        EXPECT_TRUE(manager.cleanupRetryCounts_.empty());
    }
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(GetFakeReaderOpenCalls(), 0);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession018, TestSize.Level1)
{
    // Arrange: reader open failure treats remote NOT_FOUND as already destroyed and closes the fd.
    SetFakeReaderOpenResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(session, nullptr);
    const int32_t fd = GetFakeLastRingbufFd();
    EXPECT_GE(fd, 0);
    errno = 0;
    EXPECT_EQ(fcntl(fd, F_GETFD), INVALID_FD);
    EXPECT_EQ(errno, EBADF);
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    {
        std::lock_guard<std::mutex> lock(manager.mapMutex_);
        EXPECT_TRUE(manager.pendingCleanup_.empty());
        EXPECT_TRUE(manager.cleanupRetryCounts_.empty());
    }
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession012, TestSize.Level1)
{
    // Arrange: permission is denied before any validation or service call.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = nullptr;
    SetCapturePermissionGranted(false);

    // Act & Assert
    EXPECT_EQ(CreateSession(config, &session), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(session, nullptr);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::CREATE), 0);
    SetCapturePermissionGranted(true);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession013, TestSize.Level1)
{
    // Arrange: block inside remote create and probe the not-yet-registered handle concurrently.
    std::mutex hookMutex;
    std::condition_variable hookCondition;
    bool hookEntered = false;
    bool hookRelease = false;
    uintptr_t probedHandle = 0;
    InstallBlockingCreateHook(hookMutex, hookCondition, hookEntered, hookRelease, probedHandle);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureConfig updateConfig = MakeDefaultCaptureConfig();
    updateConfig.snaplen = TEST_SNAPLEN_128;
    OH_TrafficFilter_CaptureSession *created = nullptr;
    int32_t createRet = OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR;
    std::thread createThread([&config, &created, &createRet]() {
        createRet = CreateSession(config, &created);
    });
    bool hookEnteredInTime = false;
    {
        std::unique_lock<std::mutex> lock(hookMutex);
        hookEnteredInTime = hookCondition.wait_for(lock, std::chrono::milliseconds(WAIT_CALLBACK_MS),
            [&hookEntered]() { return hookEntered; });
    }

    // Act & Assert: in-flight session handle is invisible to concurrent operations.
    auto *guessed = reinterpret_cast<OH_TrafficFilter_CaptureSession *>(probedHandle);
    auto &manager = CaptureSessionAdapterManager::GetInstance();
    if (hookEnteredInTime) {
        EXPECT_NE(guessed, nullptr);
        EXPECT_EQ(manager.UpdateCaptureConfig(guessed, &updateConfig), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
        EXPECT_EQ(manager.DestroyCaptureSession(guessed), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
        EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
        EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 0);
    }
    {
        std::lock_guard<std::mutex> lock(hookMutex);
        hookRelease = true;
    }
    hookCondition.notify_all();
    createThread.join();
    SetFakeClientHook(FakeClientOperation::CREATE, nullptr);
    EXPECT_TRUE(hookEnteredInTime);
    EXPECT_EQ(createRet, OH_TRAFFICFILTER_OK);
    ASSERT_NE(created, nullptr);
    EXPECT_EQ(created, guessed);
    ExpectState(created, SessionState::CREATED);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(created), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
}

HWTEST_F(CaptureSessionTest, CreateCaptureSession014, TestSize.Level1)
{
    // Arrange & Act & Assert: ICMP/ICMPV6 cannot carry port filters, while ANY/TCP/UDP can.
    auto expectProtocolPortSemantics = [](uint8_t protocol) {
        OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
        config.protocol = protocol;
        config.srcPortStart = TEST_CAPTURE_SRC_PORT;
        ExpectCreateRejected(config);

        config = MakeDefaultCaptureConfig();
        config.protocol = protocol;
        config.srcPortStart = TEST_CAPTURE_SRC_PORT;
        config.srcPortEnd = TEST_SRC_PORT_END;
        ExpectCreateRejected(config);

        config = MakeDefaultCaptureConfig();
        config.protocol = protocol;
        config.dstPortStart = TEST_PORT_53;
        ExpectCreateRejected(config);

        config = MakeDefaultCaptureConfig();
        config.protocol = protocol;
        config.dstPortStart = TEST_PORT_53;
        config.dstPortEnd = TEST_PORT_54;
        ExpectCreateRejected(config);

        config = MakeDefaultCaptureConfig();
        config.protocol = protocol;
        ExpectValidConfigCanCreate(config);
    };
    expectProtocolPortSemantics(OH_TRAFFICFILTER_PROTO_ICMP);
    expectProtocolPortSemantics(OH_TRAFFICFILTER_PROTO_ICMPV6);

    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.dstPortStart = TEST_PORT_53;
    config.dstPortEnd = TEST_PORT_54;
    ExpectValidConfigCanCreate(config);
    config.protocol = OH_TRAFFICFILTER_PROTO_UDP;
    ExpectValidConfigCanCreate(config);
    config.protocol = OH_TRAFFICFILTER_PROTO_TCP;
    ExpectValidConfigCanCreate(config);
}

HWTEST_F(CaptureSessionTest, CaptureSessionPermission001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *existing = CreateSessionOrNull(config);
    ASSERT_NE(existing, nullptr);
    CallbackCollector collector;
    RegisterCollector(existing, collector);
    OH_TrafficFilter_CaptureSession *session = nullptr;
    SetCapturePermissionGranted(false);

    // Act & Assert: all protected entry points deny permission.
    EXPECT_EQ(OH_TrafficFilter_CreateCaptureSession(&config, &session), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(session, nullptr);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(existing, &config), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        existing, CallbackCollector::OnRecord, &collector), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(existing), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(existing), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(existing), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(existing), OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    SetCapturePermissionGranted(true);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(existing), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(existing), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
}

HWTEST_F(CaptureSessionTest, CaptureSessionNullArgs001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto &manager = CaptureSessionAdapterManager::GetInstance();

    // Act & Assert: public wrappers and manager defensive null checks.
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(nullptr, &config), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(nullptr, CallbackCollector::OnRecord, nullptr),
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, nullptr, nullptr),
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);

    OH_TrafficFilter_CaptureSession *outSession = nullptr;
    EXPECT_EQ(manager.CreateCaptureSession(nullptr, &outSession), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.CreateCaptureSession(&config, nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.UpdateCaptureConfig(nullptr, &config), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.UpdateCaptureConfig(session, nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.DestroyCaptureSession(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.RegisterCaptureCallback(nullptr, CallbackCollector::OnRecord, nullptr),
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.RegisterCaptureCallback(session, nullptr, nullptr),
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.StartCapture(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.StopCapture(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(manager.UnregisterCaptureCallback(nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureSessionUnknownHandle001, TestSize.Level1)
{
    // Arrange
    auto *unknown = reinterpret_cast<OH_TrafficFilter_CaptureSession *>(TEST_UNKNOWN_HANDLE_VALUE);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureConfig badSize = config;
    badSize.size = 0;

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(unknown, &config), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(unknown, &badSize), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(unknown, CallbackCollector::OnRecord, nullptr),
        OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(unknown), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(unknown), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(unknown), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(unknown), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig initial = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(initial);
    ASSERT_NE(session, nullptr);
    OH_TrafficFilter_CaptureConfig updated = MakeDefaultCaptureConfig();
    updated.protocol = OH_TRAFFICFILTER_PROTO_TCP;
    updated.srcPortStart = TEST_CAPTURE_DST_PORT;
    updated.ifindex = TEST_IFINDEX_7;

    // Act
    const int32_t ret = OH_TrafficFilter_UpdateCaptureConfig(session, &updated);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::CREATED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    const auto ipcConfig = GetFakeLastUpdateConfig();
    EXPECT_EQ(ipcConfig.protocol, OH_TRAFFICFILTER_PROTO_TCP);
    EXPECT_EQ(ipcConfig.srcPortStart, TEST_CAPTURE_DST_PORT);
    EXPECT_EQ(ipcConfig.ifindex, TEST_IFINDEX_7);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->GetConfig().protocol, OH_TRAFFICFILTER_PROTO_TCP);
    EXPECT_EQ(impl->GetConfig().srcPortStart, TEST_CAPTURE_DST_PORT);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig002, TestSize.Level1)
{
    // Arrange: validation failures do not call service.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    OH_TrafficFilter_CaptureConfig invalid = config;
    invalid.protocol = TEST_INVALID_PROTOCOL;

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &invalid), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
    invalid = config;
    invalid.size = 1;
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &invalid), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
    invalid = config;
    invalid.protocol = OH_TRAFFICFILTER_PROTO_ICMP;
    invalid.srcPortStart = TEST_CAPTURE_DST_PORT;
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &invalid), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
    invalid = config;
    invalid.srcIp = MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1);
    invalid.dstIp = MakeIpv6Address(1);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &invalid), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig003, TestSize.Level1)
{
    // Arrange: immutable pcapHeader is compared by zero/nonzero semantics.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.pcapHeader = TEST_PCAP_HEADER_NONZERO;
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    OH_TrafficFilter_CaptureConfig sameEnabled = config;
    sameEnabled.pcapHeader = TEST_PCAP_HEADER_OTHER;
    sameEnabled.snaplen = TEST_SNAPLEN_64;
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &sameEnabled), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    OH_TrafficFilter_CaptureConfig changed = config;
    changed.pcapHeader = 0;
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &changed), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    // Config remains usable after rejected immutable updates.
    OH_TrafficFilter_CaptureConfig valid = config;
    valid.pcapHeader = TEST_PCAP_HEADER_MAX;
    valid.snaplen = TEST_SNAPLEN_64;
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &valid), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig004, TestSize.Level1)
{
    // Arrange: update rejected while started, and allowed again after stop.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    OH_TrafficFilter_CaptureConfig updated = MakeDefaultCaptureConfig();
    updated.protocol = OH_TRAFFICFILTER_PROTO_UDP;

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &updated), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 0);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &updated), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig005, TestSize.Level1)
{
    // Arrange: remote NOT_FOUND transitions to REMOTE_LOST and later entries fail with NOT_FOUND.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    PushFakeClientResult(FakeClientOperation::UPDATE, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    // Act
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_NOT_FOUND);

    // Assert
    ExpectState(session, SessionState::REMOTE_LOST);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, nullptr), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig006, TestSize.Level1)
{
    // Arrange: update errors map to expected state changes.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);

    // INVALID_PARAMETER keeps state unchanged.
    PushFakeClientResult(FakeClientOperation::UPDATE, NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    ExpectState(session, SessionState::CREATED);

    // RESOURCE keeps state unchanged and remains retryable.
    PushFakeClientResult(FakeClientOperation::UPDATE, NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::CREATED);

    // Generic error makes session irrecoverable.
    PushFakeClientResult(FakeClientOperation::UPDATE, NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), TEST_EXPECTED_CALLS_THREE);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UpdateCaptureConfig007, TestSize.Level1)
{
    // Arrange: NOT_OWNER maps to NOT_FOUND while state becomes ERROR.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    PushFakeClientResult(FakeClientOperation::UPDATE, NETMANAGER_EXT_ERR_CAPTURE_NOT_OWNER);

    // Act
    EXPECT_EQ(OH_TrafficFilter_UpdateCaptureConfig(session, &config), OH_TRAFFICFILTER_ERROR_NOT_FOUND);

    // Assert
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, RegisterCaptureCallback001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;

    // Act
    const int32_t ret = OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, &collector);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->callback_, CallbackCollector::OnRecord);
    EXPECT_EQ(impl->userData_, &collector);
    EXPECT_TRUE(impl->HasCallback());
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, RegisterCaptureCallback002, TestSize.Level1)
{
    // Arrange: replace callback in stopped state.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector oldCollector;
    CallbackCollector newCollector;
    RegisterCollector(session, oldCollector);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, &newCollector), OH_TRAFFICFILTER_OK);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_TRUE(newCollector.WaitForCount(1, WAIT_CALLBACK_MS));
    EXPECT_EQ(oldCollector.Count(), 0U);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, RegisterCaptureCallback003, TestSize.Level1)
{
    // Arrange: rejected states preserve existing callback.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, nullptr), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->userData_, &collector);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);

    // REMOTE_LOST and ERROR states also reject Register.
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, &collector), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    ExpectState(session, SessionState::REMOTE_LOST);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, RegisterCaptureCallback004, TestSize.Level1)
{
    // Arrange: ERROR state rejects register.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(
        session, CallbackCollector::OnRecord, &collector), OH_TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UnregisterCaptureCallback001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);

    // Act
    const int32_t ret = OH_TrafficFilter_UnregisterCaptureCallback(session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->callback_, nullptr);
    EXPECT_EQ(impl->userData_, nullptr);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UnregisterCaptureCallback002, TestSize.Level1)
{
    // Arrange: unregister while started is rejected until stopped.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->callback_, CallbackCollector::OnRecord);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(impl->callback_, nullptr);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UnregisterCaptureCallback003, TestSize.Level1)
{
    // Arrange: unregister succeeds in CREATED, STOPPED, ERROR and REMOTE_LOST.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);
    RegisterCollector(session, collector);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    RegisterCollector(session, collector);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);

    RegisterCollector(session, collector);
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    ExpectState(session, SessionState::REMOTE_LOST);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_EQ(impl->callback_, nullptr);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);

    OH_TrafficFilter_CaptureSession *errorSession = CreateSessionOrNull(config);
    ASSERT_NE(errorSession, nullptr);
    RegisterCollector(errorSession, collector);
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(errorSession), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(errorSession, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(errorSession), OH_TRAFFICFILTER_OK);
    auto errorImpl = ImplOf(errorSession);
    ASSERT_NE(errorImpl, nullptr);
    EXPECT_EQ(errorImpl->callback_, nullptr);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(errorSession), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, UnregisterCaptureCallback004, TestSize.Level1)
{
    // Arrange: old callback is not invoked after unregister and re-registering a new callback.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector oldCollector;
    CallbackCollector newCollector;
    RegisterCollector(session, oldCollector);
    StartAndWaitState(session);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);
    RegisterCollector(session, newCollector);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_TRUE(newCollector.WaitForCount(1, WAIT_CALLBACK_MS));
    EXPECT_EQ(oldCollector.Count(), 0U);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);

    // Act
    const int32_t ret = OH_TrafficFilter_StartCapture(session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(GetFakeClientCallOrder(), (std::vector<std::string>{ "create", "start" }));
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STOPPED);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), TEST_EXPECTED_CALLS_TWO);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallOrder(),
        (std::vector<std::string>{ "create", "start", "stop", "start", "stop", "destroy" }));
}

HWTEST_F(CaptureSessionTest, StartCapture002, TestSize.Level1)
{
    // Arrange: start requires callback.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 0);
    ExpectState(session, SessionState::CREATED);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture003, TestSize.Level1)
{
    // Arrange: start failures from service.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);

    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture004, TestSize.Level1)
{
    // Arrange: remote NOT_FOUND on start marks session lost.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    ExpectState(session, SessionState::REMOTE_LOST);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(GetFakeReaderOpenCalls(), 1);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture005, TestSize.Level1)
{
    // Arrange: defensive invalid local session flag/fd.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    impl->remoteSessionAlive_.store(false);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 0);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);

    ResetAllTestState();
    session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    RegisterCollector(session, collector);
    FakeReaderClose();
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture006, TestSize.Level1)
{
    // Arrange: thread spawn failure rolls back remote start and keeps session retryable.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    FailNextPthreadCreate(1);

    // Act
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);

    // Assert
    ExpectState(session, SessionState::CREATED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    EXPECT_FALSE(impl->readerRunning_.load());
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture007, TestSize.Level1)
{
    // Arrange: rollback stop returns NOT_FOUND.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    FailNextPthreadCreate(1);
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::REMOTE_LOST);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture008, TestSize.Level1)
{
    // Arrange: rollback stop fails generically, moving state to ERROR.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    FailNextPthreadCreate(1);
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_ERR_INTERNAL);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StartCapture009, TestSize.Level1)
{
    // Arrange: reader fatal error before CAS commit causes start rollback.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    SetFakeReaderHoldWait(true);
    SetPthreadCreatePostHook([impl]() {
        SetFakeReaderWaitResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
        ReleaseFakeReaderWait();
        (void)WaitUntil([impl]() { return impl->GetState() == SessionState::ERROR; }, WAIT_STATE_MS);
    });

    // Act
    const int32_t ret = OH_TrafficFilter_StartCapture(session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 0);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);

    // Act
    const int32_t ret = OH_TrafficFilter_StopCapture(session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STOPPED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_GE(GetFakeReaderInterruptCalls(), 1);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture002, TestSize.Level1)
{
    // Arrange: stop is invalid in CREATED and ERROR states.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::CREATED);

    CallbackCollector collector;
    RegisterCollector(session, collector);
    PushFakeClientResult(FakeClientOperation::START, NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture003, TestSize.Level1)
{
    // Arrange: remote NOT_FOUND on stop does not restart reader and marks session lost.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    // Act
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);

    // Assert
    ExpectState(session, SessionState::REMOTE_LOST);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    EXPECT_FALSE(collector.WaitForCount(1, TEST_SHORT_WAIT_MS));
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(GetFakeReaderOpenCalls(), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture004, TestSize.Level1)
{
    // Arrange: service stop error enters ERROR and does not restart the reader thread.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    impl->realtimeOffsetNs_ = 0;
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_ERR_INTERNAL);

    // Act
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);

    // Assert
    ExpectState(session, SessionState::ERROR);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0, DEFAULT_CAPTURE_TIMESTAMP_NS));
    EXPECT_FALSE(collector.WaitForCount(1, TEST_SHORT_WAIT_MS));
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture005, TestSize.Level1)
{
    // Arrange: service stop error enters ERROR without spawning a reader thread.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_ERR_INTERNAL);
    FailNextPthreadCreate(1);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    EXPECT_FALSE(collector.WaitForCount(1, TEST_SHORT_WAIT_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, StopCapture006, TestSize.Level1)
{
    // Arrange: reader becomes ERROR while stop waits for callback, so stop does not respawn.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackControl control;
    control.block.store(true);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ControlledCallback, &control),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    ASSERT_TRUE(WaitUntil([&control]() { return control.calls.load() >= 1; }, WAIT_CALLBACK_MS));
    PushFakeClientResult(FakeClientOperation::STOP, NETMANAGER_ERR_INTERNAL);
    SetFakeReaderConsumeResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);

    std::atomic<int> stopResult{ INVALID_RESULT_VALUE };
    std::atomic<bool> stopDone{ false };
    std::thread stopThread([session, &stopResult, &stopDone]() {
        stopResult.store(OH_TrafficFilter_StopCapture(session));
        stopDone.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_20_MS));
    EXPECT_FALSE(stopDone.load());
    ReleaseBlockedCallback(control);
    stopThread.join();

    EXPECT_EQ(stopResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    const int32_t fd = GetFakeLastRingbufFd();
    ASSERT_GE(fd, 0);

    // Act
    const int32_t ret = OH_TrafficFilter_DestroyCaptureSession(session);

    // Assert
    EXPECT_EQ(ret, OH_TRAFFICFILTER_OK);
    EXPECT_EQ(fcntl(fd, F_GETFD), INVALID_FD);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_GE(GetFakeReaderCloseCalls(), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession002, TestSize.Level1)
{
    // Arrange: destroy directly through adapter is idempotent at DESTROYED state.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);

    // Act & Assert
    EXPECT_EQ(impl->Destroy(), NETMANAGER_SUCCESS);
    EXPECT_EQ(impl->Destroy(), NETMANAGER_SUCCESS);
    ExpectState(session, SessionState::DESTROYED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession003, TestSize.Level1)
{
    // Arrange: remote NOT_FOUND is tolerated as successful destroy.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_ERROR_NOT_FOUND);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession004, TestSize.Level1)
{
    // Arrange: remote failure keeps handle valid for retry.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    const int32_t fd = GetFakeLastRingbufFd();
    PushFakeClientResult(FakeClientOperation::DESTROY, NETMANAGER_ERR_INTERNAL);

    // Act & Assert
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::ERROR);
    EXPECT_NE(ImplOf(session), nullptr);
    EXPECT_EQ(fcntl(fd, F_GETFD), INVALID_FD);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_TWO);
    EXPECT_EQ(ImplOf(session), nullptr);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession005, TestSize.Level1)
{
    // Arrange: fatal stop closes local resources and keeps handle for explicit destroy.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    const int32_t fd = GetFakeLastRingbufFd();
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    SetFakeReaderMalformedAndGapped(TEST_SMALL_LEN_3, TEST_SMALL_LEN_2);
    SetFakeReaderWaitResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    ReleaseFakeReaderWait();

    ASSERT_TRUE(WaitUntil([impl]() { return impl->GetState() == SessionState::ERROR; }, WAIT_STATE_MS));
    ASSERT_TRUE(WaitUntil([]() { return GetFakeClientCallCount(FakeClientOperation::DESTROY) >= 1; },
        WAIT_CALLBACK_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(fcntl(fd, F_GETFD), INVALID_FD);
    EXPECT_EQ(errno, EBADF);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_StartCapture(session), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_TWO);
    EXPECT_EQ(ImplOf(session), nullptr);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession006, TestSize.Level1)
{
    // Arrange: consume error triggers fatal stop after delivering the record.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    impl->realtimeOffsetNs_ = 0;
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    SetFakeReaderConsumeResult(NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, { TEST_BYTE_45, 0 }, 0, DEFAULT_CAPTURE_TIMESTAMP_NS));
    ASSERT_TRUE(collector.WaitForCount(1, WAIT_CALLBACK_MS));
    ASSERT_TRUE(WaitUntil([impl]() { return impl->GetState() == SessionState::ERROR; }, WAIT_STATE_MS));
    ASSERT_TRUE(WaitUntil([]() { return GetFakeClientCallCount(FakeClientOperation::DESTROY) >= 1; },
        WAIT_CALLBACK_MS));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), TEST_EXPECTED_CALLS_TWO);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession007, TestSize.Level1)
{
    // Arrange: destroy is rejected while started; delivery continues until stopped.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackControl control;
    control.block.store(true);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ControlledCallback, &control),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1,
        { TEST_PAYLOAD_BYTE_1, TEST_PAYLOAD_BYTE_2, TEST_PAYLOAD_BYTE_3 }, 0, TEST_TS_1000_NS));
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1,
        { TEST_PAYLOAD_BYTE_4, TEST_PAYLOAD_BYTE_5, TEST_PAYLOAD_BYTE_6 }, 0, TEST_TS_2000_NS));
    ASSERT_TRUE(WaitUntil([&control]() { return control.calls.load() >= 1; }, WAIT_CALLBACK_MS));
    std::atomic<int> destroyResult{ INVALID_RESULT_VALUE };
    std::thread destroyThread([session, &destroyResult]() {
        destroyResult.store(OH_TrafficFilter_DestroyCaptureSession(session));
    });
    destroyThread.join();

    EXPECT_EQ(destroyResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::STARTED);
    ReleaseBlockedCallback(control);
    EXPECT_TRUE(WaitUntil([&control]() { return control.calls.load() >= 2; }, WAIT_CALLBACK_MS));
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, DestroyCaptureSession008, TestSize.Level1)
{
    // Arrange: destroy from callback thread is rejected immediately.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    ReentrantCaptureData data;
    data.session = session;
    data.config = MakeDefaultCaptureConfig();
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ReentrantCallback, &data),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));

    // Act
    ASSERT_TRUE(WaitUntil([&data]() { return data.calls.load() >= 1; }, WAIT_CALLBACK_MS));

    // Assert
    EXPECT_EQ(data.updateResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(data.registerResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(data.unregisterResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(data.startResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(data.stopResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(data.destroyResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureCallbackDelivery001, TestSize.Level1)
{
    // Arrange
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    impl->realtimeOffsetNs_ = 0;
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    std::vector<uint8_t> payload = { TEST_BYTE_45, 0, TEST_PAYLOAD_BYTE_1, TEST_PAYLOAD_BYTE_2,
        TEST_PAYLOAD_BYTE_3 };
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, payload,
        TEST_IFINDEX, TEST_TS_1500000123_NS, TEST_PACKET_LEN_99));

    // Act
    ASSERT_TRUE(collector.WaitForCount(1, WAIT_CALLBACK_MS));
    const auto records = collector.Snapshot();

    // Assert
    ASSERT_EQ(records.size(), 1U);
    EXPECT_EQ(records[0].tsSec, 1U);
    EXPECT_EQ(records[0].tsUsec, TEST_TS_USEC_500000);
    EXPECT_EQ(records[0].inclLen, payload.size());
    EXPECT_EQ(records[0].origLen, TEST_PACKET_LEN_99);
    EXPECT_EQ(records[0].data, payload);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureCallbackDelivery002, TestSize.Level1)
{
    // Arrange: snaplen truncates data and preserves origLen.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.snaplen = TEST_SNAPLEN_3;
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    impl->realtimeOffsetNs_ = 0;
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1,
        { TEST_PAYLOAD_VALUE_10, TEST_PAYLOAD_VALUE_20, TEST_PAYLOAD_VALUE_30,
          TEST_PAYLOAD_VALUE_40, TEST_PAYLOAD_VALUE_50 }, 0, TEST_TS_2000000000_NS, TEST_PACKET_LEN_500));

    // Act
    ASSERT_TRUE(collector.WaitForCount(1, WAIT_CALLBACK_MS));
    const auto records = collector.Snapshot();

    // Assert
    ASSERT_EQ(records.size(), 1U);
    EXPECT_EQ(records[0].inclLen, TEST_SNAPLEN_3);
    EXPECT_EQ(records[0].origLen, TEST_PACKET_LEN_500);
    EXPECT_EQ(records[0].data, (std::vector<uint8_t>{ TEST_PAYLOAD_VALUE_10, TEST_PAYLOAD_VALUE_20,
        TEST_PAYLOAD_VALUE_30 }));
    EXPECT_EQ(records[0].tsSec, TEST_SMALL_LEN_2);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureCallbackDelivery003, TestSize.Level1)
{
    // Arrange: pcapHeader prepends a little-endian 16-byte record header.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.pcapHeader = 1;
    config.snaplen = TEST_SNAPLEN_4;
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    impl->realtimeOffsetNs_ = 0;
    PcapCaptureData data;
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, PcapCaptureCallback, &data),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1,
        { TEST_BYTE_AA, TEST_BYTE_BB, TEST_BYTE_CC, TEST_BYTE_DD, TEST_BYTE_EE }, 0,
        TEST_TS_3000456000_NS, TEST_PACKET_LEN_78));

    // Act
    ASSERT_TRUE(WaitUntil([&data]() {
        std::lock_guard<std::mutex> lock(data.mutex);
        return !data.bytes.empty();
    }, WAIT_CALLBACK_MS));
    {
        std::lock_guard<std::mutex> lock(data.mutex);

        // Assert
        EXPECT_EQ(data.inclLen, TEST_SNAPLEN_4);
        EXPECT_EQ(data.origLen, TEST_PACKET_LEN_78);
        ASSERT_EQ(data.bytes.size(), TEST_PCAP_TOTAL_LEN);
        const uint32_t tsSec = ReadLe32(data.bytes, 0);
        const uint32_t tsUsec = ReadLe32(data.bytes, sizeof(uint32_t));
        const uint32_t inclLen = ReadLe32(data.bytes, sizeof(uint32_t) * TEST_SMALL_LEN_2);
        const uint32_t origLen = ReadLe32(data.bytes, sizeof(uint32_t) * TEST_SMALL_LEN_3);
        EXPECT_EQ(tsSec, TEST_PCAP_TS_SEC);
        EXPECT_EQ(tsUsec, TEST_PCAP_TS_USEC);
        EXPECT_EQ(inclLen, TEST_SNAPLEN_4);
        EXPECT_EQ(origLen, TEST_PACKET_LEN_78);
        EXPECT_EQ((std::vector<uint8_t>(data.bytes.begin() + TEST_PCAP_HEADER_OFFSET, data.bytes.end())),
            (std::vector<uint8_t>{ TEST_BYTE_AA, TEST_BYTE_BB, TEST_BYTE_CC, TEST_BYTE_DD }));
    }
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureCallbackDelivery004, TestSize.Level1)
{
    // Arrange: no callback after unregister and repeated records preserve order.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    EnqueueFakeRecords({
        MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_1 }, 0, TEST_TS_1000_NS, 1),
        MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_2 }, 0, TEST_TS_2000_NS, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_3 }, 0, TEST_TS_3000_NS, TEST_SMALL_LEN_3),
    });
    ASSERT_TRUE(collector.WaitForCount(TEST_SMALL_LEN_3, WAIT_CALLBACK_MS));
    const auto records = collector.Snapshot();
    EXPECT_EQ(records[0].data, (std::vector<uint8_t>{ TEST_PAYLOAD_BYTE_1 }));
    EXPECT_EQ(records[1].data, (std::vector<uint8_t>{ TEST_PAYLOAD_BYTE_2 }));
    EXPECT_EQ(records[TEST_RESULT_INDEX_2].data, (std::vector<uint8_t>{ TEST_PAYLOAD_BYTE_3 }));
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_UnregisterCaptureCallback(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(collector.Count(), TEST_SMALL_LEN_3);
}

HWTEST_F(CaptureSessionTest, CaptureCallbackDelivery005, TestSize.Level1)
{
    // Arrange: register waits for callback completion only when reached in valid state.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackControl control;
    control.block.store(true);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ControlledCallback, &control),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, {}, 0));
    ASSERT_TRUE(WaitUntil([&control]() { return control.calls.load() >= 1; }, WAIT_CALLBACK_MS));
    CallbackCollector otherCollector;
    std::atomic<int> registerResult{ INVALID_RESULT_VALUE };
    std::thread registerThread([session, &registerResult, &otherCollector]() {
        registerResult.store(OH_TrafficFilter_RegisterCaptureCallback(
            session, CallbackCollector::OnRecord, &otherCollector));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_20_MS));
    ReleaseBlockedCallback(control);
    registerThread.join();
    EXPECT_EQ(registerResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, WaitForCallbackTimeout001, TestSize.Level1)
{
    // Arrange: callbackActive stays set beyond the wait timeout.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    auto impl = ImplOf(session);
    ASSERT_NE(impl, nullptr);
    {
        std::lock_guard<std::mutex> lock(impl->callbackMutex_);
        impl->callbackActive_ = true;
    }
    std::unique_lock<std::mutex> lock(impl->callbackMutex_);
    const auto start = std::chrono::steady_clock::now();

    // Act
    impl->WaitForCallback(lock);

    // Assert
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    EXPECT_GE(elapsedMs, 2500);
    EXPECT_LT(elapsedMs, 10000);
    EXPECT_TRUE(impl->callbackActive_);
    impl->callbackActive_ = false;
    lock.unlock();
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

#if defined(__cpp_exceptions)
HWTEST_F(CaptureSessionTest, CaptureCallbackExceptionSafe001, TestSize.Level1)
{
    // Arrange: callback throws for every record; delivery must swallow it and keep running.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    std::atomic<int32_t> calls{ 0 };
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ThrowingCaptureCallback, &calls),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecords({
        MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_1 }, 0, TEST_TS_1000_NS),
        MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_2 }, 0, TEST_TS_2000_NS),
    });

    // Act & Assert
    ASSERT_TRUE(WaitUntil([&calls]() { return calls.load() >= TEST_EXPECTED_CALLS_TWO; }, WAIT_CALLBACK_MS));
    ASSERT_TRUE(WaitFakeReaderVisitedCount(TEST_EXPECTED_RECORDS_TWO, WAIT_CALLBACK_MS));
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STOPPED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}
#endif

HWTEST_F(CaptureSessionTest, FilterUidDirectionIfindex001, TestSize.Level1)
{
    // Arrange: UID all, direction both, ifindex filter.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.uid = UINT32_MAX;
    config.direction = OH_TRAFFICFILTER_CAPTURE_DIR_BOTH;
    config.ifindex = TEST_IFINDEX;
    const std::vector<CaptureRecord> records = {
        MakeCaptureRecord(TEST_OTHER_UID, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, {}, TEST_IFINDEX, 1, 1),
        MakeCaptureRecord(0, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS, {}, TEST_IFINDEX,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(1, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, {}, TEST_IFINDEX + 1,
            TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
    };

    // Act
    const auto result = RunFilterCapture(config, records, TEST_EXPECTED_RECORDS_TWO);

    // Assert
    ASSERT_EQ(result.size(), TEST_EXPECTED_RECORDS_TWO);
    EXPECT_EQ(result[0].origLen, 1U);
    EXPECT_EQ(result[1].origLen, TEST_SMALL_LEN_2);
}

HWTEST_F(CaptureSessionTest, FilterUidDirectionIfindex002, TestSize.Level1)
{
    // Arrange: single uid exact match and ingress direction filter.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.uid = TEST_UID;
    config.direction = OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS;
    const std::vector<CaptureRecord> records = {
        MakeCaptureRecord(TEST_UID - 1, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, {}, 0, 1, 1),
        MakeCaptureRecord(TEST_UID, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, {}, 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID + 1, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, {}, 0,
            TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
        MakeCaptureRecord(TEST_UID, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS, {}, 0,
            TEST_SMALL_LEN_4, TEST_SMALL_LEN_4),
    };

    // Act
    const auto result = RunFilterCapture(config, records, 1);

    // Assert
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, TEST_SMALL_LEN_2);
}

HWTEST_F(CaptureSessionTest, FilterUidDirectionIfindex003, TestSize.Level1)
{
    // Arrange: egress direction match and no packet parsing when not needed.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.direction = OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS;
    const std::vector<CaptureRecord> records = {
        MakeCaptureRecord(TEST_UID, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, { TEST_BYTE_FF }, 0, 1, 1),
        MakeCaptureRecord(TEST_UID, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS, { TEST_BYTE_FF }, 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    };

    // Act
    const auto result = RunFilterCapture(config, records, 1);

    // Assert
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, TEST_SMALL_LEN_2);
}

HWTEST_F(CaptureSessionTest, FilterProtocolIpv4001, TestSize.Level1)
{
    // Arrange: TCP protocol and source port filter across IPv4 packet shapes.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.protocol = OH_TRAFFICFILTER_PROTO_TCP;
    config.srcPortStart = TEST_PORT_1234;
    const auto src = MakeIpv4Array(IPV4_OCTET_10, 0, 0, 1);
    const auto dst = MakeIpv4Array(IPV4_OCTET_10, 0, 0, TEST_OCTET_2);
    std::vector<uint8_t> withOptions = BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
        TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT, false, TEST_IPV4_IHL_WITH_OPTIONS, TEST_SMALL_LEN_28);
    std::vector<uint8_t> empty;
    std::vector<uint8_t> badVersion = { TEST_BYTE_50, 0, 0, 0 };
    std::vector<uint8_t> badIhl = { TEST_BYTE_44, 0, 0, 0, 0, 0, 0, 0, 0, TEST_BYTE_06,
        0, 0, IPV4_OCTET_10, 0, 0, 1, IPV4_OCTET_10, 0, 0, TEST_OCTET_2 };
    std::vector<uint8_t> ihlTooLarge = badIhl;
    ihlTooLarge[0] = TEST_BYTE_4F;
    std::vector<uint8_t> truncated = BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
        TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT, false, DEFAULT_IPV4_IHL, TEST_SMALL_LEN_19);
    const std::vector<CaptureRecord> records = {
        MakeCaptureRecord(TEST_UID, 1, {}, 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, empty, 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID, 1, badVersion, 0, TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
        MakeCaptureRecord(TEST_UID, 1, truncated, 0, TEST_SMALL_LEN_4, TEST_SMALL_LEN_4),
        MakeCaptureRecord(TEST_UID, 1, badIhl, 0, TEST_SMALL_LEN_5, TEST_SMALL_LEN_5),
        MakeCaptureRecord(TEST_UID, 1, ihlTooLarge, 0, TEST_SMALL_LEN_6, TEST_SMALL_LEN_6),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT), 0, TEST_SMALL_LEN_7, TEST_SMALL_LEN_7),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_1235, TEST_CAPTURE_ALT_DST_PORT), 0, TEST_SMALL_LEN_8, TEST_SMALL_LEN_8),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_UDP, src, dst,
            TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT), 0, TEST_SMALL_LEN_9, TEST_SMALL_LEN_9),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT, true), 0, TEST_SMALL_LEN_10, TEST_SMALL_LEN_10),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_1234, TEST_CAPTURE_ALT_DST_PORT, false, DEFAULT_IPV4_IHL, TEST_SMALL_LEN_22),
            0, TEST_SMALL_LEN_11, TEST_SMALL_LEN_11),
        MakeCaptureRecord(TEST_UID, 1, withOptions, 0, TEST_SMALL_LEN_12, TEST_SMALL_LEN_12),
    };

    // Act
    const auto result = RunFilterCapture(config, records, TEST_EXPECTED_RECORDS_TWO);

    // Assert
    ASSERT_EQ(result.size(), TEST_EXPECTED_RECORDS_TWO);
    EXPECT_EQ(result[0].origLen, TEST_SMALL_LEN_7);
    EXPECT_EQ(result[1].origLen, TEST_SMALL_LEN_12);
}

HWTEST_F(CaptureSessionTest, FilterProtocolIpv4002, TestSize.Level1)
{
    // Arrange: protocol-only filter exercises IPv4 protocol parser branches.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.protocol = OH_TRAFFICFILTER_PROTO_ICMP;
    const auto src = MakeIpv4Array(IPV4_OCTET_192, IPV4_OCTET_168, 1, 1);
    const auto dst = MakeIpv4Array(IPV4_OCTET_192, IPV4_OCTET_168, 1, TEST_OCTET_2);
    const std::vector<CaptureRecord> records = {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_ICMP, src, dst, 0, 0), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            1, TEST_PORT_2), 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_UDP, src, dst,
            1, TEST_PORT_2), 0, TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
    };

    // Act
    const auto result = RunFilterCapture(config, records, 1);

    // Assert
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, 1U);
}

HWTEST_F(CaptureSessionTest, FilterProtocolIpv6001, TestSize.Level1)
{
    // Arrange: IPv6 protocol, port and extension header parsing.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.protocol = OH_TRAFFICFILTER_PROTO_TCP;
    config.dstPortStart = TEST_CAPTURE_DST_PORT;
    const auto src = AddressBytes(MakeIpv6Address(1));
    const auto dst = AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_2));
    std::vector<CaptureRecord> records;
    uint32_t len = 1;
    AppendIpv6BaseProtocolRecords(records, len, src, dst);
    AppendIpv6ExtensionRecords(records, len, src, dst);

    // Act
    const auto result = RunFilterCapture(config, records, TEST_EXPECTED_RECORDS_SIX);

    // Assert
    // Matches: base TCP packet, one per extension type, AH, zero-offset fragment = 6.
    ASSERT_EQ(result.size(), TEST_EXPECTED_RECORDS_SIX);
    EXPECT_EQ(result[0].origLen, TEST_SMALL_LEN_3);
    EXPECT_EQ(result[1].origLen, TEST_SMALL_LEN_5);
    EXPECT_EQ(result[TEST_RESULT_INDEX_2].origLen, TEST_SMALL_LEN_6);
    EXPECT_EQ(result[TEST_RESULT_INDEX_3].origLen, TEST_SMALL_LEN_7);
    EXPECT_EQ(result[TEST_RESULT_INDEX_4].origLen, TEST_SMALL_LEN_8);
    EXPECT_EQ(result[TEST_RESULT_INDEX_5].origLen, TEST_SMALL_LEN_9);
}

HWTEST_F(CaptureSessionTest, FilterIpAddressMatch001, TestSize.Level1)
{
    // Arrange: IPv4 single-address matching and 0.0.0.0 wildcard.
    const auto src = MakeIpv4Array(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_3);
    const auto dst = MakeIpv4Array(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_200);
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.srcIp = MakeIpv4Address(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_3);
    const auto result = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP,
            MakeIpv4Array(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_4), dst, 1,
            TEST_PORT_2), 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, 1);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, 1U);

    config = MakeDefaultCaptureConfig();
    config.dstIp = MakeIpv4Address(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_200);
    const auto dstResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src,
            MakeIpv4Array(IPV4_OCTET_10, TEST_OCTET_2, 0, 1), 1, TEST_PORT_2), 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, 1);
    ASSERT_EQ(dstResult.size(), 1U);
    EXPECT_EQ(dstResult[0].origLen, 1U);

    config = MakeDefaultCaptureConfig();
    config.srcIp = MakeIpv4Address(0, 0, 0, 0);
    config.dstIp = MakeIpv4Address(0, 0, 0, 0);
    const auto wildcardResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP,
            MakeIpv4Array(IPV4_OCTET_10, 1, TEST_OCTET_2, TEST_OCTET_4),
            MakeIpv4Array(IPV4_OCTET_192, IPV4_OCTET_168, 1, 1), 1, TEST_PORT_2), 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, TEST_EXPECTED_RECORDS_TWO);
    ASSERT_EQ(wildcardResult.size(), TEST_EXPECTED_RECORDS_TWO);
    EXPECT_EQ(wildcardResult[0].origLen, 1U);
    EXPECT_EQ(wildcardResult[1].origLen, TEST_SMALL_LEN_2);
}

HWTEST_F(CaptureSessionTest, FilterIpAddressMatch002, TestSize.Level1)
{
    // Arrange: IPv6 single-address matching, :: wildcard, and family mismatch.
    const auto src = AddressBytes(MakeIpv6Address(1));
    const auto dst = AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_2));
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.srcIp = MakeIpv6Address(1);
    config.dstIp = MakeIpv6Address(TEST_IPV6_SUFFIX_2);
    const auto result = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP,
            AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_9)), dst, 1, TEST_PORT_2), 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, 1);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, 1U);
}

HWTEST_F(CaptureSessionTest, FilterIpAddressMatch003, TestSize.Level1)
{
    // Arrange: IPv6 :: wildcard and cross-family wildcard matching.
    const auto src = AddressBytes(MakeIpv6Address(1));
    const auto dst = AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_2));
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.srcIp = MakeZeroIpv6Address();
    config.dstIp = MakeZeroIpv6Address();
    const auto wildcardResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP,
            MakeIpv4Array(IPV4_OCTET_10, 0, 0, 1),
            MakeIpv4Array(IPV4_OCTET_10, 0, 0, TEST_OCTET_2), 1, TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP,
            AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_6)),
            AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_7)), 1, TEST_PORT_2), 0,
            TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
    }, TEST_EXPECTED_RECORDS_THREE);
    ASSERT_EQ(wildcardResult.size(), TEST_EXPECTED_RECORDS_THREE);
    EXPECT_EQ(wildcardResult[0].origLen, 1U);
    EXPECT_EQ(wildcardResult[1].origLen, TEST_SMALL_LEN_2);
    EXPECT_EQ(wildcardResult[TEST_RESULT_INDEX_2].origLen, TEST_SMALL_LEN_3);

    config = MakeDefaultCaptureConfig();
    config.srcIp = MakeIpv4Address(0, 0, 0, 0);
    config.dstIp = MakeIpv4Address(0, 0, 0, 0);
    const auto ipv4WildcardResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP,
            MakeIpv4Array(IPV4_OCTET_10, 0, 0, 1),
            MakeIpv4Array(IPV4_OCTET_10, 0, 0, TEST_OCTET_2), 1, TEST_PORT_2), 0,
            TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, TEST_EXPECTED_RECORDS_TWO);
    ASSERT_EQ(ipv4WildcardResult.size(), TEST_EXPECTED_RECORDS_TWO);
    EXPECT_EQ(ipv4WildcardResult[0].origLen, 1U);
    EXPECT_EQ(ipv4WildcardResult[1].origLen, TEST_SMALL_LEN_2);

    // Family mismatch: IPv4 matcher against IPv6 packet does not match.
    config = MakeDefaultCaptureConfig();
    config.srcIp = MakeIpv4Address(IPV4_OCTET_10, 0, 0, 1);
    const auto mismatchResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv6Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst, 1,
            TEST_PORT_2), 0, 1, 1),
    }, 0);
    EXPECT_TRUE(mismatchResult.empty());
}

HWTEST_F(CaptureSessionTest, FilterPortRange001, TestSize.Level1)
{
    // Arrange: source/destination port ranges and short-circuit branches.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.srcPortStart = TEST_PORT_100;
    config.srcPortEnd = TEST_PORT_200;
    config.dstPortStart = TEST_CAPTURE_ALT_DST_PORT;
    config.dstPortEnd = TEST_PORT_90;
    const auto src = MakeIpv4Array(IPV4_OCTET_10, 0, 0, 1);
    const auto dst = MakeIpv4Array(IPV4_OCTET_10, 0, 0, TEST_OCTET_2);
    const auto result = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_100, TEST_CAPTURE_ALT_DST_PORT), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_200, TEST_PORT_90), 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_99, TEST_CAPTURE_ALT_DST_PORT), 0, TEST_SMALL_LEN_3, TEST_SMALL_LEN_3),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_TCP, src, dst,
            TEST_PORT_100, TEST_PORT_91), 0, TEST_SMALL_LEN_4, TEST_SMALL_LEN_4),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_ICMP, src, dst, 0, 0), 0,
            TEST_SMALL_LEN_5, TEST_SMALL_LEN_5),
    }, TEST_EXPECTED_RECORDS_TWO);
    ASSERT_EQ(result.size(), TEST_EXPECTED_RECORDS_TWO);
    EXPECT_EQ(result[0].origLen, 1U);
    EXPECT_EQ(result[1].origLen, TEST_SMALL_LEN_2);

    config = MakeDefaultCaptureConfig();
    config.dstPortStart = TEST_PORT_5000;
    const auto singlePortResult = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_UDP, src, dst, 1,
            TEST_PORT_5000), 0, 1, 1),
        MakeCaptureRecord(TEST_UID, 1, BuildIpv4Packet(OH_TRAFFICFILTER_PROTO_UDP, src, dst, 1,
            TEST_PORT_5001), 0, TEST_SMALL_LEN_2, TEST_SMALL_LEN_2),
    }, 1);
    ASSERT_EQ(singlePortResult.size(), 1U);
    EXPECT_EQ(singlePortResult[0].origLen, 1U);
}

HWTEST_F(CaptureSessionTest, FilterProtocolIpv6Fragment001, TestSize.Level1)
{
    // Arrange: fragment non-zero offset matches protocol-only filter without ports.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    config.protocol = OH_TRAFFICFILTER_PROTO_TCP;
    const auto src = AddressBytes(MakeIpv6Address(1));
    const auto dst = AddressBytes(MakeIpv6Address(TEST_IPV6_SUFFIX_2));
    std::vector<uint8_t> packet = BuildIpv6WithExtension(IPPROTO_FRAGMENT, IPPROTO_FRAGMENT, 0,
        OH_TRAFFICFILTER_PROTO_TCP, src, dst, TEST_CAPTURE_SRC_PORT, TEST_CAPTURE_DST_PORT, true);
    const auto result = RunFilterCapture(config, {
        MakeCaptureRecord(TEST_UID, 1, packet, 0, 1, 1),
    }, 1);
    ASSERT_EQ(result.size(), 1U);
    EXPECT_EQ(result[0].origLen, 1U);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency001, TestSize.Level1)
{
    // Arrange: one blocked service update holds operation mutex; all other operations time out.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    std::mutex hookMutex;
    std::condition_variable hookCondition;
    bool hookEntered = false;
    bool hookRelease = false;
    InstallBlockingUpdateHook(hookMutex, hookCondition, hookEntered, hookRelease);
    std::atomic<int> firstUpdateResult{ INVALID_RESULT_VALUE };
    std::thread firstUpdate([session, &config, &firstUpdateResult]() {
        firstUpdateResult.store(OH_TrafficFilter_UpdateCaptureConfig(session, &config));
    });
    {
        std::unique_lock<std::mutex> lock(hookMutex);
        ASSERT_TRUE(hookCondition.wait_for(lock, std::chrono::milliseconds(WAIT_CALLBACK_MS),
            [&hookEntered]() { return hookEntered; }));
    }
    std::atomic<int> updateResult{ INVALID_RESULT_VALUE };
    std::atomic<int> unregisterResult{ INVALID_RESULT_VALUE };
    std::atomic<int> startResult{ INVALID_RESULT_VALUE };
    std::atomic<int> stopResult{ INVALID_RESULT_VALUE };
    std::atomic<int> destroyResult{ INVALID_RESULT_VALUE };
    RunBlockedOperations(session, config, updateResult, unregisterResult, startResult, stopResult, destroyResult);
    std::this_thread::sleep_for(std::chrono::milliseconds(OPERATION_LOCK_TIMEOUT_MARGIN_MS));
    {
        std::lock_guard<std::mutex> lock(hookMutex);
        hookRelease = true;
    }
    hookCondition.notify_all();
    firstUpdate.join();

    // Assert
    EXPECT_EQ(firstUpdateResult.load(), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(updateResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(unregisterResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(startResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(stopResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    EXPECT_EQ(destroyResult.load(), OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR);
    ExpectState(session, SessionState::CREATED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::UPDATE), 1);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 0);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 0);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 0);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency002, TestSize.Level1)
{
    // Arrange: two concurrent Start calls serialize; only one succeeds.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    std::atomic<int> result1{ INVALID_RESULT_VALUE };
    std::atomic<int> result2{ INVALID_RESULT_VALUE };
    std::atomic<bool> go{ false };
    std::thread thread1([session, &go, &result1]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result1.store(OH_TrafficFilter_StartCapture(session));
    });
    std::thread thread2([session, &go, &result2]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result2.store(OH_TrafficFilter_StartCapture(session));
    });
    go.store(true);
    thread1.join();
    thread2.join();
    const int32_t r1 = result1.load();
    const int32_t r2 = result2.load();
    EXPECT_TRUE((r1 == OH_TRAFFICFILTER_OK && r2 == OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR) ||
        (r2 == OH_TRAFFICFILTER_OK && r1 == OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR));
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::START), 1);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency003, TestSize.Level1)
{
    // Arrange: two concurrent Stop calls serialize; only one succeeds.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    StartAndWaitState(session);
    std::atomic<int> result1{ INVALID_RESULT_VALUE };
    std::atomic<int> result2{ INVALID_RESULT_VALUE };
    std::atomic<bool> go{ false };
    std::thread thread1([session, &go, &result1]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result1.store(OH_TrafficFilter_StopCapture(session));
    });
    std::thread thread2([session, &go, &result2]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result2.store(OH_TrafficFilter_StopCapture(session));
    });
    go.store(true);
    thread1.join();
    thread2.join();
    const int32_t r1 = result1.load();
    const int32_t r2 = result2.load();
    EXPECT_EQ(r1, OH_TRAFFICFILTER_OK);
    EXPECT_EQ(r2, OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STOPPED);
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::STOP), 1);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency004, TestSize.Level1)
{
    // Arrange: two concurrent Destroy calls; one removes handle, service destroy runs once.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    std::atomic<int> result1{ INVALID_RESULT_VALUE };
    std::atomic<int> result2{ INVALID_RESULT_VALUE };
    std::atomic<bool> go{ false };
    std::thread thread1([session, &go, &result1]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result1.store(OH_TrafficFilter_DestroyCaptureSession(session));
    });
    std::thread thread2([session, &go, &result2]() {
        while (!go.load()) {
            std::this_thread::yield();
        }
        result2.store(OH_TrafficFilter_DestroyCaptureSession(session));
    });
    go.store(true);
    thread1.join();
    thread2.join();
    const int32_t r1 = result1.load();
    const int32_t r2 = result2.load();
    EXPECT_TRUE((r1 == OH_TRAFFICFILTER_OK && r2 == OH_TRAFFICFILTER_ERROR_NOT_FOUND) ||
        (r2 == OH_TRAFFICFILTER_OK && r1 == OH_TRAFFICFILTER_ERROR_NOT_FOUND) ||
        (r1 == OH_TRAFFICFILTER_OK && r2 == OH_TRAFFICFILTER_OK));
    EXPECT_EQ(GetFakeClientCallCount(FakeClientOperation::DESTROY), 1);
    EXPECT_EQ(ImplOf(session), nullptr);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency005, TestSize.Level1)
{
    // Arrange: Stop blocks while callback active, then releases cleanly.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackControl control;
    control.block.store(true);
    EXPECT_EQ(OH_TrafficFilter_RegisterCaptureCallback(session, ControlledCallback, &control),
        OH_TRAFFICFILTER_OK);
    StartAndWaitState(session);
    EnqueueFakeRecord(MakeCaptureRecord(TEST_UID, 1, { TEST_PAYLOAD_BYTE_1 }, 0, TEST_TS_1000_NS));
    ASSERT_TRUE(WaitUntil([&control]() { return control.calls.load() >= 1; }, WAIT_CALLBACK_MS));
    std::atomic<int> stopResult{ INVALID_RESULT_VALUE };
    std::atomic<bool> stopDone{ false };
    std::thread stopThread([session, &stopResult, &stopDone]() {
        stopResult.store(OH_TrafficFilter_StopCapture(session));
        stopDone.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_20_MS));
    EXPECT_FALSE(stopDone.load());
    ReleaseBlockedCallback(control);
    stopThread.join();
    EXPECT_EQ(stopResult.load(), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STOPPED);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}

HWTEST_F(CaptureSessionTest, CaptureSessionConcurrency006, TestSize.Level1)
{
    // Arrange: concurrent update blocked in service while Start waits, then proceeds.
    OH_TrafficFilter_CaptureConfig config = MakeDefaultCaptureConfig();
    OH_TrafficFilter_CaptureSession *session = CreateSessionOrNull(config);
    ASSERT_NE(session, nullptr);
    CallbackCollector collector;
    RegisterCollector(session, collector);
    std::mutex hookMutex;
    std::condition_variable hookCondition;
    bool hookEntered = false;
    bool hookRelease = false;
    InstallBlockingUpdateHook(hookMutex, hookCondition, hookEntered, hookRelease);
    std::atomic<int> updateResult{ INVALID_RESULT_VALUE };
    std::atomic<int> startResult{ INVALID_RESULT_VALUE };
    std::thread updateThread([session, &config, &updateResult]() {
        updateResult.store(OH_TrafficFilter_UpdateCaptureConfig(session, &config));
    });
    {
        std::unique_lock<std::mutex> lock(hookMutex);
        ASSERT_TRUE(hookCondition.wait_for(lock, std::chrono::milliseconds(WAIT_CALLBACK_MS),
            [&hookEntered]() { return hookEntered; }));
    }
    std::thread startThread([session, &startResult]() {
        startResult.store(OH_TrafficFilter_StartCapture(session));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_50_MS));
    {
        std::lock_guard<std::mutex> lock(hookMutex);
        hookRelease = true;
    }
    hookCondition.notify_all();
    updateThread.join();
    startThread.join();
    EXPECT_EQ(updateResult.load(), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(startResult.load(), OH_TRAFFICFILTER_OK);
    ExpectState(session, SessionState::STARTED);
    EXPECT_EQ(OH_TrafficFilter_StopCapture(session), OH_TRAFFICFILTER_OK);
    EXPECT_EQ(OH_TrafficFilter_DestroyCaptureSession(session), OH_TRAFFICFILTER_OK);
}
} // namespace
} // namespace NetManagerStandard
} // namespace OHOS
