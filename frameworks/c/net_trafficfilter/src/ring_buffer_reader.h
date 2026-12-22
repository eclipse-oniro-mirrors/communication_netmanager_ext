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

#ifndef RING_BUFFER_READER_H
#define RING_BUFFER_READER_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <vector>

namespace OHOS::NetManagerStandard::TrafficFilter {

struct CaptureRecordHeader {
    uint64_t timestampNs;
    uint32_t sessionId;
    uint32_t packetLen;
    uint32_t capLen;
    uint16_t ifindex;
    uint8_t direction;
    uint8_t ipVersion;
    uint32_t uid;
    uint32_t seq;
    uint32_t reserved[2];
};

struct CaptureRecord {
    CaptureRecordHeader header = {};
    std::vector<uint8_t> payload;
};

class RingBufferReader {
public:
    using RecordVisitor = std::function<bool(CaptureRecord &)>;

    RingBufferReader() = default;
    virtual ~RingBufferReader();
    RingBufferReader(const RingBufferReader &) = delete;
    RingBufferReader &operator=(const RingBufferReader &) = delete;

    virtual int32_t Open(int fd);
    virtual void Close();
    virtual bool IsOpen() const;
    virtual int32_t Wait(int timeoutMs);
    virtual void Interrupt();
    virtual int32_t Consume(const RecordVisitor &visitor);
    virtual int32_t DiscardPendingRecords();
    virtual uint64_t MalformedRecords() const;
    virtual uint64_t GappedRecords() const;

#ifdef NETMANAGER_TEST
    int32_t SetWaitFdsForTest(int epollFd, int wakeFd);
    int32_t InitializeForTest(std::atomic<uint64_t> &consumer, std::atomic<uint64_t> &producer, uint8_t *data,
                              size_t dataSize);
#endif

private:
    int32_t Map(int fd, uint32_t dataSize);
    bool ProcessRecord(uint64_t &consumer, uint64_t producer, const RecordVisitor &visitor);
    bool BuildRecord(const uint8_t *recordData, size_t payloadLength, CaptureRecord &record);
    void TrackSequence(uint32_t seq);
    void ResetSequence();
    void CloseLocked();

    std::atomic<uint64_t> *consumerPos_ = nullptr;
    const std::atomic<uint64_t> *producerPos_ = nullptr;
    const uint8_t *data_ = nullptr;
    size_t dataSize_ = 0;
    size_t pageSize_ = 0;
    size_t producerMappingSize_ = 0;
    void *consumerMapping_ = nullptr;
    void *producerMapping_ = nullptr;
    int ringFd_ = -1;
    int epollFd_ = -1;
    int wakeFd_ = -1;
    std::atomic<uint64_t> malformedRecords_{0};
    std::atomic<uint64_t> gappedRecords_{0};
    CaptureRecord record_;
    uint32_t lastSeq_ = 0;
    bool hasLastSeq_ = false;
    mutable std::shared_mutex mutex_;
};
} // namespace OHOS::NetManagerStandard::TrafficFilter

#endif // RING_BUFFER_READER_H
