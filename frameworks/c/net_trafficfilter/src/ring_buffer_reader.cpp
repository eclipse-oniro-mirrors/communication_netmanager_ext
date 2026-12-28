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

#include "ring_buffer_reader.h"

#include <cerrno>
#include <fcntl.h>
#include <securec.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <unistd.h>

#include <limits>

#include "net_manager_constants.h"
#include "net_trafficfilter_type.h"
#include "packet_capture_parcel.h"

namespace OHOS::NetManagerStandard::TrafficFilter {
namespace {
constexpr uint32_t RINGBUF_BUSY_BIT = 1U << 31;
constexpr uint32_t RINGBUF_DISCARD_BIT = 1U << 30;
constexpr uint32_t RINGBUF_LENGTH_MASK = ~(RINGBUF_BUSY_BIT | RINGBUF_DISCARD_BIT);
constexpr size_t RINGBUF_HEADER_SIZE = 8;
constexpr size_t RINGBUF_ALIGNMENT = 8;
constexpr int EPOLL_EVENTS = 2;
constexpr size_t RINGBUF_DATA_MIRRORS = 2;
constexpr uint8_t IPV4_VERSION = 4;
constexpr uint8_t IPV6_VERSION = 6;

bool IsPowerOfTwo(size_t value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

size_t AlignRecordSize(size_t length)
{
    return (length + RINGBUF_ALIGNMENT - 1) & ~(RINGBUF_ALIGNMENT - 1);
}

void CloseFd(int &fd)
{
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}
} // namespace

RingBufferReader::~RingBufferReader()
{
    Close();
}

int32_t RingBufferReader::Map(int fd, uint32_t dataSize)
{
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0 || !IsPowerOfTwo(dataSize) ||
        dataSize > (std::numeric_limits<size_t>::max() - static_cast<size_t>(pageSize)) / RINGBUF_DATA_MIRRORS) {
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    pageSize_ = static_cast<size_t>(pageSize);
    consumerMapping_ = mmap(nullptr, pageSize_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (consumerMapping_ == MAP_FAILED) {
        consumerMapping_ = nullptr;
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    producerMappingSize_ = pageSize_ + RINGBUF_DATA_MIRRORS * static_cast<size_t>(dataSize);
    producerMapping_ = mmap(nullptr, producerMappingSize_, PROT_READ, MAP_SHARED, fd, static_cast<off_t>(pageSize_));
    if (producerMapping_ == MAP_FAILED) {
        producerMapping_ = nullptr;
        munmap(consumerMapping_, pageSize_);
        consumerMapping_ = nullptr;
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    consumerPos_ = static_cast<std::atomic<uint64_t> *>(consumerMapping_);
    producerPos_ = static_cast<const std::atomic<uint64_t> *>(producerMapping_);
    data_ = static_cast<const uint8_t *>(producerMapping_) + pageSize_;
    dataSize_ = dataSize;
    return NETMANAGER_SUCCESS;
}

int32_t RingBufferReader::Open(int fd)
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (fd < 0 || consumerPos_ != nullptr || ringFd_ >= 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    const int fdFlags = fcntl(fd, F_GETFD);
    if (fdFlags < 0 || fcntl(fd, F_SETFD, fdFlags | FD_CLOEXEC) < 0) {
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    ringFd_ = fd;
    int32_t result = Map(ringFd_, NetsysNative::CAPTURE_RING_BUFFER_SIZE);
    if (result != NETMANAGER_SUCCESS) {
        ringFd_ = -1;
        CloseLocked();
        return result;
    }
    epollFd_ = epoll_create1(EPOLL_CLOEXEC);
    wakeFd_ = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (epollFd_ < 0 || wakeFd_ < 0) {
        ringFd_ = -1;
        CloseLocked();
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    epoll_event ringEvent = {.events = EPOLLIN, .data = {.fd = ringFd_}};
    epoll_event wakeEvent = {.events = EPOLLIN, .data = {.fd = wakeFd_}};
    if (epoll_ctl(epollFd_, EPOLL_CTL_ADD, ringFd_, &ringEvent) != 0 ||
        epoll_ctl(epollFd_, EPOLL_CTL_ADD, wakeFd_, &wakeEvent) != 0) {
        ringFd_ = -1;
        CloseLocked();
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    malformedRecords_.store(0, std::memory_order_relaxed);
    ResetSequence();
    return NETMANAGER_SUCCESS;
}

void RingBufferReader::Close()
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    CloseLocked();
}

bool RingBufferReader::IsOpen() const
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return consumerPos_ != nullptr && producerPos_ != nullptr && data_ != nullptr;
}

void RingBufferReader::CloseLocked()
{
    if (consumerMapping_ != nullptr) {
        munmap(consumerMapping_, pageSize_);
        consumerMapping_ = nullptr;
    }
    if (producerMapping_ != nullptr) {
        munmap(producerMapping_, producerMappingSize_);
        producerMapping_ = nullptr;
    }
    consumerPos_ = nullptr;
    producerPos_ = nullptr;
    data_ = nullptr;
    dataSize_ = 0;
    pageSize_ = 0;
    producerMappingSize_ = 0;
    CloseFd(ringFd_);
    CloseFd(epollFd_);
    CloseFd(wakeFd_);
}

int32_t RingBufferReader::Wait(int timeoutMs)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    if (epollFd_ < 0) {
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    epoll_event events[EPOLL_EVENTS] = {};
    const int count = epoll_wait(epollFd_, events, EPOLL_EVENTS, timeoutMs);
    if (count < 0 && errno != EINTR) {
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    for (int index = 0; index < count; ++index) {
        if ((events[index].events & (EPOLLERR | EPOLLHUP)) != 0) {
            return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
        }
        if (events[index].data.fd == wakeFd_) {
            uint64_t value = 0;
            const ssize_t result = read(wakeFd_, &value, sizeof(value));
            (void)result;
        }
    }
    return NETMANAGER_SUCCESS;
}

void RingBufferReader::Interrupt()
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    if (wakeFd_ >= 0) {
        const uint64_t value = 1;
        const ssize_t result = write(wakeFd_, &value, sizeof(value));
        (void)result;
    }
}

int32_t RingBufferReader::Consume(const RecordVisitor &visitor)
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (!visitor || consumerPos_ == nullptr || producerPos_ == nullptr || data_ == nullptr ||
        !IsPowerOfTwo(dataSize_)) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    uint64_t consumer = consumerPos_->load(std::memory_order_relaxed);
    bool consumed = false;
    do {
        consumed = false;
        const uint64_t producer = producerPos_->load(std::memory_order_acquire);
        while (consumer < producer) {
            if (!ProcessRecord(consumer, producer, visitor)) {
                return NETMANAGER_SUCCESS;
            }
            consumed = true;
        }
    } while (consumed);
    return NETMANAGER_SUCCESS;
}

bool RingBufferReader::ProcessRecord(uint64_t &consumer, uint64_t producer,
    const RecordVisitor &visitor)
{
    const uint64_t available = producer - consumer;
    if (available > dataSize_) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        consumer = producer;
        consumerPos_->store(consumer, std::memory_order_release);
        return true;
    }
    const auto *lengthPointer = reinterpret_cast<const std::atomic<uint32_t> *>(data_ + (consumer & (dataSize_ - 1)));
    const uint32_t rawLength = lengthPointer->load(std::memory_order_acquire);
    if ((rawLength & RINGBUF_BUSY_BIT) != 0) {
        return false;
    }
    const size_t payloadLength = rawLength & RINGBUF_LENGTH_MASK;
    const size_t recordSize = AlignRecordSize(payloadLength + RINGBUF_HEADER_SIZE);
    if (recordSize > dataSize_ || recordSize > available) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        consumer = producer;
        consumerPos_->store(consumer, std::memory_order_release);
        return true;
    }
    const uint8_t *recordData = data_ + (consumer & (dataSize_ - 1)) + RINGBUF_HEADER_SIZE;
    consumer += recordSize;
    if ((rawLength & RINGBUF_DISCARD_BIT) != 0) {
        consumerPos_->store(consumer, std::memory_order_release);
        return true;
    }
    CaptureRecord &record = record_;
    if (!BuildRecord(recordData, payloadLength, record)) {
        consumerPos_->store(consumer, std::memory_order_release);
        return true;
    }
    consumerPos_->store(consumer, std::memory_order_release);
    if (!visitor(record)) {
        return false;
    }
    return true;
}

bool RingBufferReader::BuildRecord(const uint8_t *recordData, size_t payloadLength, CaptureRecord &record)
{
    if (payloadLength < sizeof(CaptureRecordHeader)) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    if (memcpy_s(&record.header, sizeof(record.header), recordData, sizeof(record.header)) != EOK) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    TrackSequence(record.header.seq);
    const uint32_t direction = static_cast<uint32_t>(record.header.direction);
    if (record.header.reserved[0] != 0 || record.header.reserved[1] != 0 ||
        record.header.capLen > record.header.packetLen ||
        record.header.capLen > NetsysNative::CAPTURE_MAX_SNAPLEN ||
        (record.header.ipVersion != IPV4_VERSION && record.header.ipVersion != IPV6_VERSION) ||
        direction < static_cast<uint32_t>(OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS) ||
        direction > static_cast<uint32_t>(OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS)) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    const size_t payloadOffset = sizeof(CaptureRecordHeader);
    if (static_cast<uint64_t>(payloadOffset) + record.header.capLen > payloadLength) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    record.payload.resize(record.header.capLen);
    if (record.header.capLen != 0 &&
        memcpy_s(record.payload.data(), record.payload.size(), recordData + payloadOffset,
            record.header.capLen) != EOK) {
        malformedRecords_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    return true;
}

int32_t RingBufferReader::DiscardPendingRecords()
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (consumerPos_ == nullptr || producerPos_ == nullptr) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    consumerPos_->store(producerPos_->load(std::memory_order_acquire), std::memory_order_release);
    lastSeq_ = 0;
    hasLastSeq_ = false;
    return NETMANAGER_SUCCESS;
}

uint64_t RingBufferReader::MalformedRecords() const
{
    return malformedRecords_.load(std::memory_order_relaxed);
}

uint64_t RingBufferReader::GappedRecords() const
{
    return gappedRecords_.load(std::memory_order_relaxed);
}

void RingBufferReader::TrackSequence(uint32_t seq)
{
    if (hasLastSeq_ && seq > lastSeq_) {
        const uint32_t delta = seq - lastSeq_;
        if (delta > 1) {
            gappedRecords_.fetch_add(static_cast<uint64_t>(delta - 1), std::memory_order_relaxed);
        }
    }
    lastSeq_ = seq;
    hasLastSeq_ = true;
}

void RingBufferReader::ResetSequence()
{
    lastSeq_ = 0;
    hasLastSeq_ = false;
    gappedRecords_.store(0, std::memory_order_relaxed);
}

#ifdef NETMANAGER_TEST
int32_t RingBufferReader::SetWaitFdsForTest(int epollFd, int wakeFd)
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (epollFd < 0 || wakeFd < 0 || epollFd_ >= 0 || wakeFd_ >= 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    epollFd_ = epollFd;
    wakeFd_ = wakeFd;
    return NETMANAGER_SUCCESS;
}

int32_t RingBufferReader::InitializeForTest(std::atomic<uint64_t> &consumer, std::atomic<uint64_t> &producer,
                                            uint8_t *data, size_t dataSize)
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    CloseLocked();
    if (data == nullptr || !IsPowerOfTwo(dataSize)) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    consumerPos_ = &consumer;
    producerPos_ = &producer;
    data_ = data;
    dataSize_ = dataSize;
    malformedRecords_.store(0, std::memory_order_relaxed);
    ResetSequence();
    return NETMANAGER_SUCCESS;
}
#endif
} // namespace OHOS::NetManagerStandard::TrafficFilter
