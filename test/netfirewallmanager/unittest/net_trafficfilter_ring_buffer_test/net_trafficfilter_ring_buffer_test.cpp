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

#include <fcntl.h>
#include <gtest/gtest.h>
#include <securec.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "net_manager_constants.h"
#include "net_trafficfilter_type.h"
#include "packet_capture_parcel.h"
#include "ring_buffer_reader.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
using namespace TrafficFilter;

constexpr uint32_t BIT_SHIFT_BUSY = 31;
constexpr uint32_t BIT_SHIFT_DISCARD = 30;
constexpr uint32_t RINGBUF_BUSY_BIT = 1U << BIT_SHIFT_BUSY;
constexpr uint32_t RINGBUF_DISCARD_BIT = 1U << BIT_SHIFT_DISCARD;
constexpr size_t TEST_DATA_SIZE = 4096;
constexpr size_t RING_HEADER_SIZE = 8;
constexpr size_t RING_ALIGNMENT = 8;
constexpr size_t RING_ALIGN_MASK = RING_ALIGNMENT - 1;
constexpr size_t RING_DATA_MIRRORS = 2;
constexpr size_t RING_PAGE_EXTRA = 2;
constexpr size_t HEADER_OVERFLOW_OFFSET = 16;
constexpr size_t TWO_HEADERS_SIZE = RING_HEADER_SIZE * 2;
constexpr size_t SMALL_HEADER_SIZE = 4;
constexpr uint32_t RAW_RECORD_LENGTH = 128;
constexpr uint32_t MALFORMED_CAP_LEN = 8;
constexpr uint32_t DEFAULT_PACKET_LEN = 4;
constexpr uint32_t DEFAULT_CAP_LEN = 4;
constexpr uint32_t PAYLOAD_LEN_TWO = 2;
constexpr uint32_t INVALID_IP_VERSION = 5;
constexpr uint32_t INVALID_DIRECTION_VALUE = 5;
constexpr uint64_t DEFAULT_TIMESTAMP_NS = 123456789ULL;
constexpr int32_t TEST_SESSION_ID = 7;
constexpr uint32_t TEST_IFINDEX = 3;
constexpr uint32_t TEST_UID = 1001;
constexpr uint8_t IPV4_VERSION = 4;
constexpr uint8_t IPV6_VERSION = 6;
constexpr uint8_t IPV4_FIRST_BYTE = 0x45;
constexpr uint8_t IPV6_FIRST_BYTE = 0x60;
constexpr uint32_t SEQUENCE_FIRST = 1;
constexpr uint32_t SEQUENCE_SECOND = 2;
constexpr uint32_t SEQUENCE_THIRD = 3;
constexpr uint32_t SEQUENCE_FIFTH = 5;
constexpr uint32_t SEQUENCE_TENTH = 10;
constexpr uint32_t SEQUENCE_TWELFTH = 12;
constexpr uint32_t SEQUENCE_THIRTEENTH = 13;
constexpr uint32_t SEQUENCE_HUNDRED = 100;
constexpr int32_t INVALID_FD = -1;
constexpr int WAIT_TIMEOUT_MS = 100;
constexpr int WAIT_CLOSE_TIMEOUT_MS = 500;
constexpr int WAIT_CLOSE_ENTER_DELAY_MS = 50;
constexpr size_t NON_POWER_OF_TWO_SIZE = 100;
constexpr uint64_t EXPECTED_MALFORMED_THREE = 3;
constexpr uint64_t EXPECTED_MALFORMED_FIVE = 5;
constexpr uint64_t EXPECTED_GAPPED_TWO = 2;
constexpr int EXPECTED_CALLS_THREE = 3;

const std::vector<uint8_t> PAYLOAD_ONE = { 0x01 };
const std::vector<uint8_t> PAYLOAD_TWO = { 0x02 };
const std::vector<uint8_t> PAYLOAD_THREE = { 0x03 };
const std::vector<uint8_t> PAYLOAD_FOUR = { 0x04 };
const std::vector<uint8_t> PAYLOAD_FIVE = { 0x05 };
const std::vector<uint8_t> PAYLOAD_PAIR_12 = { 0x01, 0x02 };
const std::vector<uint8_t> PAYLOAD_PAIR_34 = { 0x03, 0x04 };
const std::vector<uint8_t> PAYLOAD_IPV4 = { IPV4_FIRST_BYTE, 0x00, 0x00, 0x04 };
const std::vector<uint8_t> PAYLOAD_IPV6 = { IPV6_FIRST_BYTE, 0x00 };

static bool CopyBuffer(void *dest, size_t destSize, const void *src, size_t srcSize)
{
    const errno_t ret = memcpy_s(dest, destSize, src, srcSize);
    if (ret != EOK) {
        ADD_FAILURE() << "memcpy_s failed, ret=" << ret;
        return false;
    }
    return true;
}

class RingBufferReaderTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override
    {
        data_.assign(TEST_DATA_SIZE, 0);
        consumer_.store(0);
        producer_.store(0);
    }

    void TearDown() override
    {
        if (memFd_ >= 0) {
            close(memFd_);
            memFd_ = INVALID_FD;
        }
    }

    size_t AppendRawRecord(uint32_t rawLength, const std::vector<uint8_t> &body, uint64_t &offset)
    {
        const size_t total =
            (body.size() + RING_HEADER_SIZE + RING_ALIGN_MASK) & ~RING_ALIGN_MASK;
        size_t pos = static_cast<size_t>(offset & (TEST_DATA_SIZE - 1));
        std::vector<uint8_t> encoded(total, 0);
        EXPECT_TRUE(CopyBuffer(encoded.data(), total, &rawLength, sizeof(rawLength)));
        if (!body.empty()) {
            EXPECT_TRUE(CopyBuffer(encoded.data() + RING_HEADER_SIZE, total - RING_HEADER_SIZE,
                body.data(), body.size()));
        }
        for (size_t index = 0; index < total; ++index) {
            data_[(pos + index) % TEST_DATA_SIZE] = encoded[index];
        }
        offset += total;
        return total;
    }

    CaptureRecordHeader MakeHeader(uint32_t seq = SEQUENCE_FIRST,
        uint8_t direction = static_cast<uint8_t>(OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS),
        uint8_t ipVersion = IPV4_VERSION, uint32_t packetLen = DEFAULT_PACKET_LEN,
        uint32_t capLen = DEFAULT_CAP_LEN)
    {
        CaptureRecordHeader header = {};
        header.timestampNs = DEFAULT_TIMESTAMP_NS;
        header.sessionId = TEST_SESSION_ID;
        header.packetLen = packetLen;
        header.capLen = capLen;
        header.ifindex = TEST_IFINDEX;
        header.direction = direction;
        header.ipVersion = ipVersion;
        header.uid = TEST_UID;
        header.seq = seq;
        return header;
    }

    void PushRecord(const CaptureRecordHeader &header, const std::vector<uint8_t> &payload, uint32_t extraFlags = 0)
    {
        std::vector<uint8_t> body(sizeof(header) + payload.size());
        EXPECT_TRUE(CopyBuffer(body.data(), body.size(), &header, sizeof(header)));
        if (!payload.empty()) {
            EXPECT_TRUE(CopyBuffer(body.data() + sizeof(header), body.size() - sizeof(header),
                payload.data(), payload.size()));
        }
        const uint32_t rawLength = static_cast<uint32_t>(body.size()) | extraFlags;
        uint64_t offset = producer_.load();
        AppendRawRecord(rawLength, body, offset);
        producer_.store(offset);
    }

    int CreateRingFd(size_t pages)
    {
        char path[] = "/data/local/tmp/net_trafficfilter_ring_XXXXXX";
        int fd = mkstemp(path);
        if (fd < 0) {
            return INVALID_FD;
        }
        unlink(path);
        const long pageSize = sysconf(_SC_PAGESIZE);
        if (ftruncate(fd, static_cast<off_t>(pageSize * pages)) != 0) {
            close(fd);
            return INVALID_FD;
        }
        return fd;
    }

    static size_t RequiredRingPages(long pageSize)
    {
        return RING_PAGE_EXTRA + (RING_DATA_MIRRORS * NetsysNative::CAPTURE_RING_BUFFER_SIZE) /
            static_cast<size_t>(pageSize) + RING_PAGE_EXTRA;
    }

    std::vector<uint8_t> data_;
    std::atomic<uint64_t> consumer_{ 0 };
    std::atomic<uint64_t> producer_{ 0 };
    int memFd_ = INVALID_FD;
};

HWTEST_F(RingBufferReaderTest, OpenInvalidFd001, TestSize.Level1)
{
    RingBufferReader reader;
    EXPECT_EQ(reader.Open(INVALID_FD), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
}

HWTEST_F(RingBufferReaderTest, OpenSuccessAndClose001, TestSize.Level1)
{
    // A regular file supports mmap but is not pollable, so it cannot be registered in epoll.
    // Open() must reject it with CAPTURE_RESOURCE and leave the caller's fd open.
    RingBufferReader fileReader;
    const long pageSize = sysconf(_SC_PAGESIZE);
    memFd_ = CreateRingFd(RequiredRingPages(pageSize));
    ASSERT_GE(memFd_, 0);
    EXPECT_EQ(fileReader.Open(memFd_), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_GE(fcntl(memFd_, F_GETFD), 0);
    close(memFd_);
    memFd_ = INVALID_FD;

    // Success path: inject wait fds (epoll/eventfd are pollable) and a test data area directly,
    // because a unit test cannot create a real BPF ring buffer fd.
    RingBufferReader reader;
    const int epollFd = epoll_create1(EPOLL_CLOEXEC);
    ASSERT_GE(epollFd, 0);
    const int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(wakeFd, 0);
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE), NETMANAGER_SUCCESS);
    ASSERT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_SUCCESS);
    reader.Interrupt();
    EXPECT_EQ(reader.Wait(WAIT_TIMEOUT_MS), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.Consume(nullptr), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.MalformedRecords(), 0u);
    EXPECT_EQ(reader.GappedRecords(), 0u);
    reader.Close();
    reader.Close();
    EXPECT_EQ(reader.Wait(0), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(RingBufferReaderTest, OpenMapFailure001, TestSize.Level1)
{
    RingBufferReader reader;
    int fd = open("/dev/null", O_RDONLY);
    ASSERT_GE(fd, 0);
    EXPECT_EQ(reader.Open(fd), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    // Open failure does not close the caller-owned fd.
    EXPECT_GE(fcntl(fd, F_GETFD), 0);
    close(fd);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(RingBufferReaderTest, OpenPipeMmapFailure001, TestSize.Level1)
{
    RingBufferReader reader;
    int pipeFd[RING_PAGE_EXTRA] = { INVALID_FD, INVALID_FD };
    ASSERT_EQ(pipe(pipeFd), 0);
    EXPECT_EQ(reader.Open(pipeFd[0]), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_GE(fcntl(pipeFd[0], F_GETFD), 0);
    close(pipeFd[0]);
    close(pipeFd[1]);
}

HWTEST_F(RingBufferReaderTest, InitializeForTestInvalid001, TestSize.Level1)
{
    RingBufferReader reader;
    EXPECT_EQ(reader.InitializeForTest(consumer_, producer_, nullptr, TEST_DATA_SIZE),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), NON_POWER_OF_TWO_SIZE),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(RingBufferReaderTest, ConsumeValidIpv4001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        DEFAULT_PACKET_LEN, DEFAULT_CAP_LEN), PAYLOAD_IPV4);

    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &record) {
        ++calls;
        EXPECT_EQ(record.header.direction, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS);
        EXPECT_EQ(record.header.ipVersion, IPV4_VERSION);
        EXPECT_EQ(record.header.uid, TEST_UID);
        EXPECT_EQ(record.header.ifindex, TEST_IFINDEX);
        EXPECT_EQ(record.header.timestampNs, DEFAULT_TIMESTAMP_NS);
        EXPECT_EQ(record.payload.size(), PAYLOAD_IPV4.size());
        if (!record.payload.empty()) {
            EXPECT_EQ(record.payload[0], IPV4_FIRST_BYTE);
        }
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(consumer_.load(), producer_.load());
    EXPECT_EQ(reader.MalformedRecords(), 0u);
    EXPECT_EQ(reader.GappedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, ConsumeValidIpv6001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    CaptureRecordHeader header = MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS,
        IPV6_VERSION, PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO);
    PushRecord(header, PAYLOAD_IPV6);
    uint64_t seenDirection = 0;
    EXPECT_EQ(reader.Consume([&seenDirection](CaptureRecord &record) {
        seenDirection = record.header.direction;
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(seenDirection, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS);
    EXPECT_EQ(reader.MalformedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, ConsumeVisitorStop001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO), PAYLOAD_PAIR_12);
    PushRecord(MakeHeader(SEQUENCE_SECOND, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO), PAYLOAD_PAIR_34);
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &) {
        ++calls;
        return false;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 1);
    EXPECT_LT(consumer_.load(), producer_.load());
    uint64_t secondSeq = 0;
    EXPECT_EQ(reader.Consume([&secondSeq](CaptureRecord &record) {
        secondSeq = record.header.seq;
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(secondSeq, SEQUENCE_SECOND);
    EXPECT_EQ(consumer_.load(), producer_.load());
}

HWTEST_F(RingBufferReaderTest, ConsumeBusyStops001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO), PAYLOAD_PAIR_12, RINGBUF_BUSY_BIT);
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &) {
        ++calls;
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(consumer_.load(), 0u);
    EXPECT_EQ(reader.MalformedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, ConsumeDiscardSkipped001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO), PAYLOAD_PAIR_12, RINGBUF_DISCARD_BIT);
    PushRecord(MakeHeader(SEQUENCE_SECOND, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        PAYLOAD_LEN_TWO, PAYLOAD_LEN_TWO), PAYLOAD_PAIR_34);
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &record) {
        ++calls;
        EXPECT_EQ(record.header.seq, SEQUENCE_SECOND);
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(reader.MalformedRecords(), 0u);
    EXPECT_EQ(reader.GappedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, ConsumeAvailableOverflow001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    producer_.store(TEST_DATA_SIZE + HEADER_OVERFLOW_OFFSET);
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &) {
        ++calls;
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(consumer_.load(), TEST_DATA_SIZE + HEADER_OVERFLOW_OFFSET);
    EXPECT_EQ(reader.MalformedRecords(), 1u);
}

HWTEST_F(RingBufferReaderTest, ConsumeRecordSizeOverflow001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    uint64_t offset = 0;
    AppendRawRecord(TEST_DATA_SIZE + RING_HEADER_SIZE, std::vector<uint8_t>(RING_HEADER_SIZE, 0), offset);
    producer_.store(offset);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.MalformedRecords(), 1u);
    EXPECT_EQ(consumer_.load(), producer_.load());
}

HWTEST_F(RingBufferReaderTest, ConsumeRecordExceedsAvailable001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    uint64_t offset = 0;
    AppendRawRecord(RAW_RECORD_LENGTH,
        std::vector<uint8_t>(RAW_RECORD_LENGTH - RING_HEADER_SIZE, 0), offset);
    producer_.store(TWO_HEADERS_SIZE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.MalformedRecords(), 1u);
    EXPECT_EQ(consumer_.load(), TWO_HEADERS_SIZE);
}

HWTEST_F(RingBufferReaderTest, ConsumeZeroCapLen001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 0, 0), {});
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &record) {
        ++calls;
        EXPECT_EQ(record.header.capLen, 0u);
        EXPECT_TRUE(record.payload.empty());
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(reader.MalformedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, BuildRecordMalformedHeader001, TestSize.Level1)
{
    RingBufferReader reader;
    CaptureRecord record;
    std::vector<uint8_t> tiny(SMALL_HEADER_SIZE, 0);
    EXPECT_FALSE(reader.BuildRecord(tiny.data(), tiny.size(), record));
    EXPECT_EQ(reader.MalformedRecords(), 1u);

    CaptureRecordHeader header = MakeHeader();
    std::vector<uint8_t> raw(sizeof(header) + SMALL_HEADER_SIZE, 0);
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_TRUE(reader.BuildRecord(raw.data(), raw.size(), record));

    header.reserved[0] = 1;
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader();
    header.reserved[1] = 1;
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));
    EXPECT_EQ(reader.MalformedRecords(), EXPECTED_MALFORMED_THREE);
}

HWTEST_F(RingBufferReaderTest, BuildRecordMalformedFields001, TestSize.Level1)
{
    RingBufferReader reader;
    CaptureRecord record;
    CaptureRecordHeader header = MakeHeader();
    std::vector<uint8_t> raw(sizeof(header) + MALFORMED_CAP_LEN, 0);

    header.capLen = MALFORMED_CAP_LEN;
    header.packetLen = DEFAULT_PACKET_LEN;
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader();
    header.capLen = NetsysNative::CAPTURE_MAX_SNAPLEN + 1;
    header.packetLen = header.capLen;
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, INVALID_IP_VERSION,
        DEFAULT_PACKET_LEN, DEFAULT_CAP_LEN);
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader(SEQUENCE_FIRST, INVALID_DIRECTION_VALUE, IPV4_VERSION,
        DEFAULT_PACKET_LEN, DEFAULT_CAP_LEN);
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_BOTH, IPV4_VERSION,
        MALFORMED_CAP_LEN, MALFORMED_CAP_LEN);
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_FALSE(reader.BuildRecord(raw.data(), raw.size(), record));

    header = MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION,
        MALFORMED_CAP_LEN, MALFORMED_CAP_LEN);
    EXPECT_TRUE(CopyBuffer(raw.data(), raw.size(), &header, sizeof(header)));
    EXPECT_TRUE(reader.BuildRecord(raw.data(), raw.size(), record));
    EXPECT_EQ(record.header.direction, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS);
    EXPECT_EQ(reader.MalformedRecords(), EXPECTED_MALFORMED_FIVE);
}

HWTEST_F(RingBufferReaderTest, SequenceGapTracking001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_TENTH, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_ONE);
    PushRecord(MakeHeader(SEQUENCE_TENTH, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_TWO);
    PushRecord(MakeHeader(SEQUENCE_THIRTEENTH, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_THREE);
    PushRecord(MakeHeader(SEQUENCE_TWELFTH, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_FOUR);
    PushRecord(MakeHeader(0, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1), PAYLOAD_FIVE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.GappedRecords(), EXPECTED_GAPPED_TWO);
}

HWTEST_F(RingBufferReaderTest, SequenceResetOnInitialize001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIFTH, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_ONE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    consumer_.store(0);
    producer_.store(0);
    std::fill(data_.begin(), data_.end(), 0);
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.GappedRecords(), 0u);
    PushRecord(MakeHeader(SEQUENCE_HUNDRED, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_ONE);
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.GappedRecords(), 0u);
}

HWTEST_F(RingBufferReaderTest, ConsumeAfterCloseReturnsInvalid001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    reader.Close();
    EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(RingBufferReaderTest, SetWaitFdsInvalid001, TestSize.Level1)
{
    RingBufferReader reader;
    EXPECT_EQ(reader.SetWaitFdsForTest(INVALID_FD, 1), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.SetWaitFdsForTest(1, INVALID_FD), NETMANAGER_ERR_INVALID_PARAMETER);
    int epollFd = epoll_create1(EPOLL_CLOEXEC);
    int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(epollFd, 0);
    ASSERT_GE(wakeFd, 0);
    EXPECT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_SUCCESS);
    reader.Interrupt();
    EXPECT_EQ(reader.Wait(WAIT_TIMEOUT_MS), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.Wait(0), NETMANAGER_SUCCESS);
    reader.Close();
    EXPECT_EQ(reader.Wait(0), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
}

HWTEST_F(RingBufferReaderTest, WaitEpollHangupReturnsResource001, TestSize.Level1)
{
    int pipeFd[RING_PAGE_EXTRA] = { INVALID_FD, INVALID_FD };
    ASSERT_EQ(pipe(pipeFd), 0);
    int epollFd = epoll_create1(EPOLL_CLOEXEC);
    int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(epollFd, 0);
    ASSERT_GE(wakeFd, 0);
    epoll_event event = {.events = EPOLLIN, .data = {.fd = pipeFd[0]}};
    ASSERT_EQ(epoll_ctl(epollFd, EPOLL_CTL_ADD, pipeFd[0], &event), 0);
    // Closing the write end makes epoll report EPOLLHUP for the read end.
    close(pipeFd[1]);
    RingBufferReader reader;
    ASSERT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_SUCCESS);
    EXPECT_EQ(reader.Wait(WAIT_TIMEOUT_MS), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    reader.Close();
    close(pipeFd[0]);
}

HWTEST_F(RingBufferReaderTest, DestructorClosesOpenResources001, TestSize.Level1)
{
    // A real BPF ring buffer fd is not available in a unit test, so inject pollable wait fds.
    const int epollFd = epoll_create1(EPOLL_CLOEXEC);
    ASSERT_GE(epollFd, 0);
    const int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(wakeFd, 0);
    {
        RingBufferReader reader;
        ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE), NETMANAGER_SUCCESS);
        ASSERT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_SUCCESS);
        EXPECT_EQ(reader.Consume([](CaptureRecord &) { return true; }), NETMANAGER_SUCCESS);
    }
    // The destructor must have closed the injected fds.
    EXPECT_EQ(fcntl(epollFd, F_GETFD), -1);
    EXPECT_EQ(fcntl(wakeFd, F_GETFD), -1);
}

HWTEST_F(RingBufferReaderTest, ConsumeMultiRecordInOneRound001, TestSize.Level1)
{
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE),
        NETMANAGER_SUCCESS);
    PushRecord(MakeHeader(SEQUENCE_FIRST, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_ONE);
    PushRecord(MakeHeader(SEQUENCE_SECOND, OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS, IPV4_VERSION, 1, 1),
        PAYLOAD_TWO);
    PushRecord(MakeHeader(SEQUENCE_THIRD, OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS, IPV6_VERSION, 1, 1),
        PAYLOAD_THREE);
    int calls = 0;
    EXPECT_EQ(reader.Consume([&calls](CaptureRecord &) {
        ++calls;
        return true;
    }), NETMANAGER_SUCCESS);
    EXPECT_EQ(calls, EXPECTED_CALLS_THREE);
    EXPECT_EQ(consumer_.load(), producer_.load());
}

HWTEST_F(RingBufferReaderTest, WaitBlocksCloseUntilTimeout001, TestSize.Level1)
{
    // Arrange: Wait holds the shared lock across epoll_wait, so Close must wait for it.
    const int epollFd = epoll_create1(EPOLL_CLOEXEC);
    ASSERT_GE(epollFd, 0);
    const int wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    ASSERT_GE(wakeFd, 0);
    RingBufferReader reader;
    ASSERT_EQ(reader.InitializeForTest(consumer_, producer_, data_.data(), TEST_DATA_SIZE), NETMANAGER_SUCCESS);
    ASSERT_EQ(reader.SetWaitFdsForTest(epollFd, wakeFd), NETMANAGER_SUCCESS);

    std::atomic<bool> waitStarted{ false };
    std::atomic<int32_t> waitResult{ NETMANAGER_EXT_ERR_CAPTURE_RESOURCE };
    std::atomic<int64_t> waitEndNs{ 0 };
    std::thread waiter([&reader, &waitStarted, &waitResult, &waitEndNs]() {
        waitStarted.store(true);
        waitResult.store(reader.Wait(WAIT_CLOSE_TIMEOUT_MS));
        waitEndNs.store(std::chrono::steady_clock::now().time_since_epoch().count());
    });
    while (!waitStarted.load()) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_CLOSE_ENTER_DELAY_MS));

    std::atomic<int64_t> closeEndNs{ 0 };
    std::thread closer([&reader, &closeEndNs]() {
        reader.Close();
        closeEndNs.store(std::chrono::steady_clock::now().time_since_epoch().count());
    });

    // Act & Assert: Close completes no earlier than Wait returns.
    waiter.join();
    closer.join();
    EXPECT_EQ(waitResult.load(), NETMANAGER_SUCCESS);
    EXPECT_GE(closeEndNs.load(), waitEndNs.load());
    EXPECT_FALSE(reader.IsOpen());
    EXPECT_EQ(reader.Wait(0), NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
}
} // namespace
} // namespace NetManagerStandard
} // namespace OHOS
