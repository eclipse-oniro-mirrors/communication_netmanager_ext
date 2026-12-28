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

#include "capture_session_adapter.h"

#include <accesstoken_kit.h>
#include <ipc_skeleton.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <securec.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cinttypes>
#include <climits>
#include <cstddef>
#include <cstring>
#include <ctime>
#include <limits>

#include "net_manager_constants.h"
#include "net_trafficfilter_adapter.h"
#include "netfirewall_client.h"
#include "netmanager_base_permission.h"
#include "netmgr_ext_log_wrapper.h"
#include "packet_capture_parcel.h"

namespace OHOS::NetManagerStandard::TrafficFilter {
namespace CaptureValidation = OHOS::NetsysNative::PacketCaptureValidation;
namespace {
constexpr std::chrono::seconds OPERATION_WAIT_TIMEOUT(3);
constexpr uint64_t NANOSECONDS_PER_SECOND = 1000000000;
constexpr uint64_t NANOSECONDS_PER_MICROSECOND = 1000;
constexpr int CAPTURE_CONSUME_WAIT_MS = 100;
constexpr size_t PCAP_TS_USEC_OFFSET = sizeof(uint32_t);
constexpr size_t PCAP_INCL_LEN_OFFSET = PCAP_TS_USEC_OFFSET + sizeof(uint32_t);
constexpr size_t PCAP_ORIG_LEN_OFFSET = PCAP_INCL_LEN_OFFSET + sizeof(uint32_t);
constexpr size_t PCAP_RECORD_HEADER_SIZE = PCAP_ORIG_LEN_OFFSET + sizeof(uint32_t);
static constexpr uint32_t CLEANUP_RETRY_INITIAL_DELAY_MS = 200;
static constexpr uint32_t CLEANUP_RETRY_MAX_DELAY_MS = 5000;
static constexpr uint32_t CLEANUP_RETRY_BACKOFF_FACTOR = 2;
constexpr uint32_t CLEANUP_MAX_RETRIES = 3;
thread_local TrafficFilterCaptureSession *g_currentReaderSession = nullptr;
constexpr uint32_t CAPTURE_CONFIG_MIN_SIZE =
    static_cast<uint32_t>(offsetof(OH_TrafficFilter_CaptureConfig, ifindex) + sizeof(uint32_t));
constexpr size_t MAX_EXTENSION_HEADERS = 8;
constexpr uint16_t IPV6_FRAGMENT_OFFSET_MASK = 0xfff8;
constexpr size_t IPV6_EXT_LENGTH_OFFSET = 1;
constexpr size_t IPV6_EXT_MIN_SIZE = IPV6_EXT_LENGTH_OFFSET + sizeof(uint8_t);
constexpr size_t IPV6_EXT_MIN_HEADER_SIZE = 8;
constexpr size_t IPV6_FRAGMENT_OFFSET_OFFSET = 2;
constexpr size_t IPV6_EXT_UNIT_SIZE = 8;
constexpr size_t IPV6_EXT_LENGTH_BASE = 1;
constexpr size_t IPV6_AH_UNIT_SIZE = 4;
constexpr size_t IPV6_AH_LENGTH_BASE = 2;

uint64_t NowNs(clockid_t clockId)
{
    timespec time = {};
    if (clock_gettime(clockId, &time) != 0) {
        return 0;
    }
    return static_cast<uint64_t>(time.tv_sec) * NANOSECONDS_PER_SECOND + static_cast<uint64_t>(time.tv_nsec);
}

void StoreLe32(uint8_t *output, uint32_t value)
{
    for (size_t index = 0; index < sizeof(value); ++index) {
        output[index] = static_cast<uint8_t>(value >> (index * CHAR_BIT));
    }
}

void WritePcapRecordHeader(uint8_t *output, const OH_TrafficFilter_CaptureRecord &record)
{
    StoreLe32(output, record.tsSec);
    StoreLe32(output + PCAP_TS_USEC_OFFSET, record.tsUsec);
    StoreLe32(output + PCAP_INCL_LEN_OFFSET, record.inclLen);
    StoreLe32(output + PCAP_ORIG_LEN_OFFSET, record.origLen);
}

class CallbackActiveGuard {
public:
    CallbackActiveGuard(std::mutex &mutex, bool &active, std::condition_variable &condition)
        : mutex_(mutex), active_(active), condition_(condition)
    {
    }

    ~CallbackActiveGuard()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            active_ = false;
        }
        condition_.notify_all();
    }

    CallbackActiveGuard(const CallbackActiveGuard &) = delete;
    CallbackActiveGuard &operator=(const CallbackActiveGuard &) = delete;

private:
    std::mutex &mutex_;
    bool &active_;
    std::condition_variable &condition_;
};

struct PacketInfo {
    uint8_t protocol = 0;
    uint8_t ipVersion = 0;
    std::array<uint8_t, OH_TRAFFICFILTER_IP_ADDRLEN> source = {};
    std::array<uint8_t, OH_TRAFFICFILTER_IP_ADDRLEN> destination = {};
    uint16_t sourcePort = 0;
    uint16_t destinationPort = 0;
    bool hasPorts = false;
};

bool CheckCaptureConfigSize(const char *action, const OH_TrafficFilter_CaptureConfig &config)
{
    if (config.size < CAPTURE_CONFIG_MIN_SIZE) {
        NETMGR_EXT_LOG_E("%{public}s: invalid config size=%{public}u, min=%{public}u", action, config.size,
            CAPTURE_CONFIG_MIN_SIZE);
        return false;
    }
    return true;
}

bool ValidateCaptureConfig(const OH_TrafficFilter_CaptureConfig &config)
{
    if (config.direction > OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS) {
        NETMGR_EXT_LOG_E("capture config invalid: direction=%{public}u", static_cast<uint32_t>(config.direction));
        return false;
    }
    if (!CaptureValidation::IsSupportedProtocol(config.protocol)) {
        NETMGR_EXT_LOG_E("capture config invalid: protocol=%{public}u", static_cast<uint32_t>(config.protocol));
        return false;
    }
    if (!CaptureValidation::IsValidIp(config.srcIp)) {
        NETMGR_EXT_LOG_E("capture config invalid: srcIp family=%{public}u",
            static_cast<uint32_t>(config.srcIp.family));
        return false;
    }
    if (!CaptureValidation::IsValidIp(config.dstIp)) {
        NETMGR_EXT_LOG_E("capture config invalid: dstIp family=%{public}u",
            static_cast<uint32_t>(config.dstIp.family));
        return false;
    }
    if (!CaptureValidation::IsValidPortRange(config.srcPortStart, config.srcPortEnd)) {
        NETMGR_EXT_LOG_E("capture config invalid: srcPortStart=%{public}u, srcPortEnd=%{public}u",
            static_cast<uint32_t>(config.srcPortStart), static_cast<uint32_t>(config.srcPortEnd));
        return false;
    }
    if (!CaptureValidation::IsValidPortRange(config.dstPortStart, config.dstPortEnd)) {
        NETMGR_EXT_LOG_E("capture config invalid: dstPortStart=%{public}u, dstPortEnd=%{public}u",
            static_cast<uint32_t>(config.dstPortStart), static_cast<uint32_t>(config.dstPortEnd));
        return false;
    }
    if (!CaptureValidation::IsProtocolPortCombinationValid(config)) {
        NETMGR_EXT_LOG_E("capture config invalid: protocol=%{public}u with port filter",
            static_cast<uint32_t>(config.protocol));
        return false;
    }
    if (!CaptureValidation::AreIpFamiliesCompatible(config.srcIp, config.dstIp)) {
        NETMGR_EXT_LOG_E("capture config invalid: srcIp family=%{public}u, dstIp family=%{public}u",
            static_cast<uint32_t>(config.srcIp.family), static_cast<uint32_t>(config.dstIp.family));
        return false;
    }
    if (config.ifindex > UINT16_MAX) {
        NETMGR_EXT_LOG_E("capture config invalid: ifindex=%{public}u", config.ifindex);
        return false;
    }
    return true;
}

uint16_t ReadBigEndian16(const uint8_t *data)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(data[0]) << CHAR_BIT) | data[1]);
}

void ParsePorts(const uint8_t *data, size_t length, uint8_t protocol, PacketInfo &info)
{
    if ((protocol != OH_TRAFFICFILTER_PROTO_TCP && protocol != OH_TRAFFICFILTER_PROTO_UDP) ||
        length < TRANSPORT_PORT_LEN) {
        return;
    }
    info.sourcePort = ReadBigEndian16(data);
    info.destinationPort = ReadBigEndian16(data + TRANSPORT_DST_PORT_OFFSET);
    info.hasPorts = true;
}

bool ParseIpv4(const uint8_t *data, size_t length, PacketInfo &info)
{
    if (length < IPV4_HEADER_MIN_LEN) {
        return false;
    }
    const size_t headerLength = (data[0] & IP_IHL_MASK) * IPV4_ADDR_LEN;
    if (headerLength < IPV4_HEADER_MIN_LEN || headerLength > length) {
        return false;
    }
    info.protocol = data[IPV4_PROTOCOL_OFFSET];
    info.ipVersion = IP_VERSION_V4;
    if (memcpy_s(info.source.data(), info.source.size(), data + IPV4_SRC_IP_OFFSET, IPV4_ADDR_LEN) != EOK ||
        memcpy_s(info.destination.data(), info.destination.size(), data + IPV4_DST_IP_OFFSET,
        IPV4_ADDR_LEN) != EOK) {
        return false;
    }
    if ((ReadBigEndian16(data + IPV4_FRAGMENT_OFFSET) & IP_OFFMASK) != 0) {
        return true;
    }
    ParsePorts(data + headerLength, length - headerLength, info.protocol, info);
    return true;
}

size_t Ipv6ExtensionLength(uint8_t nextHeader, const uint8_t *data, size_t offset)
{
    if (nextHeader == IPPROTO_AH) {
        return (static_cast<size_t>(data[offset + IPV6_EXT_LENGTH_OFFSET]) + IPV6_AH_LENGTH_BASE) *
               IPV6_AH_UNIT_SIZE;
    }
    return (static_cast<size_t>(data[offset + IPV6_EXT_LENGTH_OFFSET]) + IPV6_EXT_LENGTH_BASE) *
           IPV6_EXT_UNIT_SIZE;
}

bool ParseIpv6(const uint8_t *data, size_t length, PacketInfo &info)
{
    if (length < IPV6_HEADER_LEN) {
        return false;
    }
    info.ipVersion = IP_VERSION_V6;
    if (memcpy_s(info.source.data(), info.source.size(), data + IPV6_SRC_IP_OFFSET, info.source.size()) != EOK ||
        memcpy_s(info.destination.data(), info.destination.size(), data + IPV6_DST_IP_OFFSET,
        info.destination.size()) != EOK) {
        return false;
    }
    uint8_t nextHeader = data[IPV6_PROTOCOL_OFFSET];
    size_t offset = IPV6_HEADER_LEN;
    for (size_t count = 0; count < MAX_EXTENSION_HEADERS; ++count) {
        const bool fixedLength = nextHeader == IPPROTO_FRAGMENT;
        const bool authentication = nextHeader == IPPROTO_AH;
        const bool extended = nextHeader == IPPROTO_HOPOPTS || nextHeader == IPPROTO_ROUTING ||
                              nextHeader == IPPROTO_DSTOPTS || fixedLength || authentication;
        if (!extended) {
            info.protocol = nextHeader;
            ParsePorts(data + offset, length - offset, nextHeader, info);
            return true;
        }
        if (length - offset < IPV6_EXT_MIN_SIZE ||
            (fixedLength && length - offset < IPV6_EXT_MIN_HEADER_SIZE)) {
            return false;
        }
        const uint8_t following = data[offset];
        size_t headerLength = 0;
        if (fixedLength) {
            if ((ReadBigEndian16(data + offset + IPV6_FRAGMENT_OFFSET_OFFSET) & IPV6_FRAGMENT_OFFSET_MASK) != 0) {
                info.protocol = following;
                return true;
            }
            headerLength = IPV6_EXT_MIN_HEADER_SIZE;
        } else {
            headerLength = Ipv6ExtensionLength(nextHeader, data, offset);
        }
        if (headerLength < IPV6_EXT_MIN_HEADER_SIZE || headerLength > length - offset) {
            return false;
        }
        offset += headerLength;
        nextHeader = following;
    }
    return false;
}

bool ParsePacket(const uint8_t *data, size_t length, PacketInfo &info)
{
    if (data == nullptr || length == 0) {
        return false;
    }
    const uint8_t version = data[0] >> IP_VERSION_SHIFT;
    if (version == IP_VERSION_V4) {
        return ParseIpv4(data, length, info);
    }
    return version == IP_VERSION_V6 && ParseIpv6(data, length, info);
}

bool MatchIpAddresses(const OH_TrafficFilter_CaptureConfig &config, const PacketInfo &packet)
{
    const uint32_t packetFamily = packet.ipVersion == IP_VERSION_V4 ? OH_TRAFFICFILTER_IP_FAMILY_V4
                                                                    : OH_TRAFFICFILTER_IP_FAMILY_V6;
    const size_t length = packet.ipVersion == IP_VERSION_V4 ? IPV4_ADDR_LEN : OH_TRAFFICFILTER_IP_ADDRLEN;
    const auto matchAddress = [packetFamily, length](const OH_TrafficFilter_IPAddress &address,
                                                     const uint8_t *packetAddr) {
        if (CaptureValidation::IsAnyIp(address)) {
            return true;
        }
        if (CaptureValidation::NormalizeIpFamily(address) != packetFamily) {
            return false;
        }
        return memcmp(address.addr, packetAddr, length) == 0;
    };
    return matchAddress(config.srcIp, packet.source.data()) &&
           matchAddress(config.dstIp, packet.destination.data());
}

bool MatchPortRange(uint16_t startPort, uint16_t endPort, uint16_t port, bool hasPorts)
{
    if (startPort == 0 && endPort == 0) {
        return true;
    }
    if (!hasPorts) {
        return false;
    }
    const uint16_t rangeEnd = endPort == 0 ? startPort : endPort;
    return port >= startPort && port <= rangeEnd;
}

bool NeedsPacketInfo(const OH_TrafficFilter_CaptureConfig &config)
{
    return config.protocol != OH_TRAFFICFILTER_PROTO_ANY || !CaptureValidation::IsAnyIp(config.srcIp) ||
           !CaptureValidation::IsAnyIp(config.dstIp) || CaptureValidation::HasPortFilter(config);
}

bool MatchUidAndDirection(const OH_TrafficFilter_CaptureConfig &config, const CaptureRecordHeader &header)
{
    if (config.uid != UINT32_MAX && header.uid != config.uid) {
        return false;
    }
    if (config.direction == OH_TRAFFICFILTER_CAPTURE_DIR_BOTH) {
        return true;
    }
    return header.direction == config.direction;
}

bool MatchPacketInfo(const OH_TrafficFilter_CaptureConfig &config, const PacketInfo &packet)
{
    if (config.protocol != OH_TRAFFICFILTER_PROTO_ANY && config.protocol != packet.protocol) {
        return false;
    }
    if (!MatchIpAddresses(config, packet)) {
        return false;
    }
    return MatchPortRange(config.srcPortStart, config.srcPortEnd, packet.sourcePort, packet.hasPorts) &&
           MatchPortRange(config.dstPortStart, config.dstPortEnd, packet.destinationPort, packet.hasPorts);
}

NetsysNative::CaptureIpAddress ToIpcIpAddress(const OH_TrafficFilter_IPAddress &address)
{
    NetsysNative::CaptureIpAddress result = {};
    result.family = static_cast<uint32_t>(address.family);
    if (memcpy_s(result.addr, sizeof(result.addr), address.addr, sizeof(address.addr)) != EOK) {
        return {};
    }
    return result;
}

NetsysNative::CaptureSessionConfig ToIpcCaptureConfig(const OH_TrafficFilter_CaptureConfig &config)
{
    NetsysNative::CaptureSessionConfig result = {};
    result.size = sizeof(result);
    result.uid = config.uid;
    result.direction = config.direction;
    result.protocol = config.protocol;
    result.snaplen = config.snaplen;
    result.pcapHeader = config.pcapHeader;
    result.srcIp = ToIpcIpAddress(config.srcIp);
    result.dstIp = ToIpcIpAddress(config.dstIp);
    result.srcPortStart = config.srcPortStart;
    result.srcPortEnd = config.srcPortEnd;
    result.dstPortStart = config.dstPortStart;
    result.dstPortEnd = config.dstPortEnd;
    result.ifindex = config.ifindex;
    return result;
}

bool MatchCaptureConfig(const OH_TrafficFilter_CaptureConfig &config, const CaptureRecord &record)
{
    if (!MatchUidAndDirection(config, record.header)) {
        return false;
    }
    if (config.ifindex != 0 && static_cast<uint32_t>(record.header.ifindex) != config.ifindex) {
        return false;
    }
    if (!NeedsPacketInfo(config)) {
        return true;
    }
    PacketInfo packet;
    return ParsePacket(record.payload.data(), record.payload.size(), packet) && MatchPacketInfo(config, packet);
}
} // namespace

TrafficFilterCaptureSession::TrafficFilterCaptureSession(const OH_TrafficFilter_CaptureConfig &config,
    uint64_t clientSessionKey)
    : config_(config), clientSessionKey_(clientSessionKey)
{
    const uint64_t realtimeNs = NowNs(CLOCK_REALTIME);
    const uint64_t monotonicNs = NowNs(CLOCK_MONOTONIC);
    realtimeOffsetNs_ = realtimeNs > monotonicNs ? realtimeNs - monotonicNs : 0;
}

TrafficFilterCaptureSession::~TrafficFilterCaptureSession() { (void)Destroy(); }

std::unique_lock<std::timed_mutex> TrafficFilterCaptureSession::AcquireOperationLock(const char *action)
{
    std::unique_lock<std::timed_mutex> lock(operationMutex_, std::defer_lock);
    if (!lock.try_lock_for(OPERATION_WAIT_TIMEOUT)) {
        NETMGR_EXT_LOG_E("capture %{public}s wait operation timeout", action);
    }
    return lock;
}

TrafficFilterCaptureSession::SessionState TrafficFilterCaptureSession::GetState() const
{
    return state_.load(std::memory_order_acquire);
}

OH_TrafficFilter_CaptureConfig TrafficFilterCaptureSession::GetConfig()
{
    std::lock_guard<std::mutex> lock(configMutex_);
    return config_;
}

bool TrafficFilterCaptureSession::CanRegister(SessionState state) const
{
    return state == SessionState::CREATED || state == SessionState::STOPPED;
}

bool TrafficFilterCaptureSession::IsReaderThread()
{
    return g_currentReaderSession == this;
}

bool TrafficFilterCaptureSession::IsCallbackThreadLocked() const
{
    return callbackActive_ && g_currentReaderSession == this;
}

void TrafficFilterCaptureSession::WaitForCallback(std::unique_lock<std::mutex> &lock)
{
    if (IsCallbackThreadLocked()) {
        return;
    }
    if (!callbackCondition_.wait_for(lock, OPERATION_WAIT_TIMEOUT, [this]() { return !callbackActive_; })) {
        NETMGR_EXT_LOG_W("wait capture callback finish timeout");
    }
}

int32_t TrafficFilterCaptureSession::Create()
{
    auto operationLock = AcquireOperationLock("create");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (GetState() != SessionState::CREATED || remoteSessionAlive_.load(std::memory_order_acquire) ||
        reader_.IsOpen()) {
        return NETMANAGER_ERR_INCORRECT_USAGE;
    }
    int32_t ringbufFd = -1;
    const int32_t result = NetFirewallClient::GetInstance().CaptureSessionCreate(
        ToIpcCaptureConfig(config_), clientSessionKey_, ringbufFd);
    remoteSessionAlive_.store(result == NETMANAGER_SUCCESS, std::memory_order_release);
    if (result != NETMANAGER_SUCCESS) {
        if (ringbufFd >= 0) {
            close(ringbufFd);
        }
        return result;
    }

    if (ringbufFd < 0) {
        const int32_t destroyResult = NetFirewallClient::GetInstance().CaptureSessionDestroy(clientSessionKey_);
        remoteSessionAlive_.store(destroyResult != NETMANAGER_SUCCESS &&
            destroyResult != NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND, std::memory_order_release);
        state_.store(SessionState::ERROR, std::memory_order_release);
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    const int32_t openResult = reader_.Open(ringbufFd);
    if (openResult != NETMANAGER_SUCCESS) {
        close(ringbufFd);
        const int32_t destroyResult = NetFirewallClient::GetInstance().CaptureSessionDestroy(clientSessionKey_);
        remoteSessionAlive_.store(destroyResult != NETMANAGER_SUCCESS &&
            destroyResult != NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND, std::memory_order_release);
        state_.store(SessionState::ERROR, std::memory_order_release);
        return openResult;
    }
    return NETMANAGER_SUCCESS;
}

int32_t TrafficFilterCaptureSession::Destroy()
{
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("destroy");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    const SessionState state = GetState();
    if (state == SessionState::DESTROYED) {
        return NETMANAGER_SUCCESS;
    }
    if (state == SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    {
        std::unique_lock<std::mutex> lock(callbackMutex_);
        callback_ = nullptr;
        userData_ = nullptr;
        WaitForCallback(lock);
    }
    StopConsumeThread();
    reader_.Close();

    if (remoteSessionAlive_.load(std::memory_order_acquire)) {
        const int32_t result = NetFirewallClient::GetInstance().CaptureSessionDestroy(clientSessionKey_);
        if (result != NETMANAGER_SUCCESS && result != NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND) {
            state_.store(SessionState::ERROR, std::memory_order_release);
            return result;
        }
    }
    remoteSessionAlive_.store(false, std::memory_order_release);
    state_.store(SessionState::DESTROYED, std::memory_order_release);
    return NETMANAGER_SUCCESS;
}

int32_t TrafficFilterCaptureSession::Update(const OH_TrafficFilter_CaptureConfig &config)
{
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("update");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    const SessionState state = GetState();
    if (state == SessionState::REMOTE_LOST || state == SessionState::DESTROYED) {
        return NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    }
    if (state == SessionState::ERROR) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (state == SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    {
        std::lock_guard<std::mutex> lock(configMutex_);
        if (CaptureValidation::HasPcapHeader(config.pcapHeader) !=
            CaptureValidation::HasPcapHeader(config_.pcapHeader)) {
            return NETMANAGER_ERR_INVALID_PARAMETER;
        }
    }

    const int32_t result = NetFirewallClient::GetInstance().CaptureConfigUpdate(clientSessionKey_,
        ToIpcCaptureConfig(config));
    if (result == NETMANAGER_SUCCESS) {
        std::lock_guard<std::mutex> lock(configMutex_);
        config_ = config;
        return result;
    }
    if (result == NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND) {
        state_.store(SessionState::REMOTE_LOST, std::memory_order_release);
    } else if (result == NETMANAGER_EXT_ERR_CAPTURE_RESOURCE) {
        return result;
    } else if (result != NETMANAGER_ERR_INVALID_PARAMETER) {
        state_.store(SessionState::ERROR, std::memory_order_release);
    }
    return result;
}

int32_t TrafficFilterCaptureSession::Register(OH_TrafficFilter_CaptureCallback callback, void *userData)
{
    if (callback == nullptr) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("register");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    const SessionState state = GetState();
    if (state == SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (!CanRegister(state)) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    std::unique_lock<std::mutex> lock(callbackMutex_);
    WaitForCallback(lock);
    const SessionState recheck = GetState();
    if (recheck == SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (!CanRegister(recheck)) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    callback_ = callback;
    userData_ = userData;
    return NETMANAGER_SUCCESS;
}

int32_t TrafficFilterCaptureSession::Unregister()
{
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("unregister");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (GetState() == SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    std::unique_lock<std::mutex> lock(callbackMutex_);
    callback_ = nullptr;
    userData_ = nullptr;
    WaitForCallback(lock);
    return NETMANAGER_SUCCESS;
}

bool TrafficFilterCaptureSession::HasCallback()
{
    std::lock_guard<std::mutex> lock(callbackMutex_);
    return callback_ != nullptr;
}

bool TrafficFilterCaptureSession::Deliver(const CaptureRecord &record, const OH_TrafficFilter_CaptureConfig &config)
{
    const uint32_t snaplen = config.snaplen == 0 ? NetsysNative::CAPTURE_MAX_SNAPLEN : config.snaplen;
    const uint64_t timestampNs = record.header.timestampNs + realtimeOffsetNs_;
    OH_TrafficFilter_CaptureRecord output = {};
    output.tsSec = static_cast<uint32_t>(timestampNs / NANOSECONDS_PER_SECOND);
    output.tsUsec = static_cast<uint32_t>((timestampNs % NANOSECONDS_PER_SECOND) / NANOSECONDS_PER_MICROSECOND);
    output.inclLen = std::min(static_cast<uint32_t>(record.payload.size()), snaplen);
    output.origLen = record.header.packetLen;

    OH_TrafficFilter_CaptureCallback callback = nullptr;
    void *userData = nullptr;
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        if (callback_ == nullptr) {
            return false;
        }
        callbackActive_ = true;
        callback = callback_;
        userData = userData_;
    }
    if (CaptureValidation::HasPcapHeader(config.pcapHeader)) {
        pcapBuffer_.resize(PCAP_RECORD_HEADER_SIZE + output.inclLen);
        WritePcapRecordHeader(pcapBuffer_.data(), output);
        std::copy_n(record.payload.begin(), output.inclLen, pcapBuffer_.begin() + PCAP_RECORD_HEADER_SIZE);
        output.data = pcapBuffer_.data();
    } else {
        output.data = record.payload.data();
    }

    CallbackActiveGuard activeGuard(callbackMutex_, callbackActive_, callbackCondition_);
#if defined(__cpp_exceptions)
    try {
        callback(&output, userData);
    } catch (...) {
        NETMGR_EXT_LOG_E("capture callback threw an exception");
    }
#else
    callback(&output, userData);
#endif
    return true;
}

int32_t TrafficFilterCaptureSession::StartCapture()
{
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("start");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    const SessionState previous = GetState();
    if (previous == SessionState::REMOTE_LOST || previous == SessionState::DESTROYED) {
        return NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    }
    if (previous == SessionState::ERROR) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (previous != SessionState::CREATED && previous != SessionState::STOPPED) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (!HasCallback()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    if (!remoteSessionAlive_.load(std::memory_order_acquire) || !reader_.IsOpen()) {
        state_.store(SessionState::ERROR, std::memory_order_release);
        return NETMANAGER_ERR_INTERNAL;
    }

    const int32_t result = NetFirewallClient::GetInstance().CaptureStart(clientSessionKey_);
    if (result != NETMANAGER_SUCCESS) {
        state_.store(result == NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND ? SessionState::REMOTE_LOST : SessionState::ERROR,
                     std::memory_order_release);
        return result;
    }
    const int32_t spawnResult = SpawnConsumeThread();
    if (spawnResult != NETMANAGER_SUCCESS) {
        RollbackStart();
        return spawnResult;
    }

    SessionState expected = previous;
    if (!state_.compare_exchange_strong(expected, SessionState::STARTED, std::memory_order_acq_rel)) {
        StopConsumeThread();
        RollbackStart();
        return expected == SessionState::REMOTE_LOST ? NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND : NETMANAGER_ERR_INTERNAL;
    }
    return NETMANAGER_SUCCESS;
}

void TrafficFilterCaptureSession::RollbackStart()
{
    const SessionState state = GetState();
    if (state == SessionState::ERROR || state == SessionState::REMOTE_LOST) {
        return;
    }
    const int32_t stopResult = NetFirewallClient::GetInstance().CaptureStop(clientSessionKey_);
    if (stopResult == NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND) {
        state_.store(SessionState::REMOTE_LOST, std::memory_order_release);
    } else if (stopResult != NETMANAGER_SUCCESS) {
        state_.store(SessionState::ERROR, std::memory_order_release);
    } else {
        (void)reader_.DiscardPendingRecords();
    }
}

int32_t TrafficFilterCaptureSession::StopCapture()
{
    if (IsReaderThread()) {
        return NETMANAGER_ERR_INTERNAL;
    }
    auto operationLock = AcquireOperationLock("stop");
    if (!operationLock) {
        return NETMANAGER_ERR_INTERNAL;
    }
    const SessionState previous = GetState();
    if (previous == SessionState::REMOTE_LOST || previous == SessionState::DESTROYED) {
        return NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    }
    if (previous == SessionState::STOPPED) {
        return NETMANAGER_SUCCESS;
    }
    if (previous != SessionState::STARTED) {
        return NETMANAGER_ERR_INTERNAL;
    }

    StopConsumeThread();
    const int32_t result = NetFirewallClient::GetInstance().CaptureStop(clientSessionKey_);
    if (result == NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND) {
        state_.store(SessionState::REMOTE_LOST, std::memory_order_release);
        return result;
    }
    if (result == NETMANAGER_SUCCESS) {
        (void)reader_.DiscardPendingRecords();
        state_.store(SessionState::STOPPED, std::memory_order_release);
        return result;
    }

    state_.store(SessionState::ERROR, std::memory_order_release);
    return result;
}

int32_t TrafficFilterCaptureSession::SpawnConsumeThread()
{
    JoinConsumeThread();
    readerRunning_.store(true, std::memory_order_release);
    const int result = pthread_create(&readerThread_, nullptr, ReaderThreadEntry, this);
    if (result != 0) {
        readerRunning_.store(false, std::memory_order_release);
        return NETMANAGER_ERR_INTERNAL;
    }
    readerThreadJoinable_ = true;
    return NETMANAGER_SUCCESS;
}

void TrafficFilterCaptureSession::StopConsumeThread()
{
    readerRunning_.store(false, std::memory_order_release);
    reader_.Interrupt();
    JoinConsumeThread();
}

void TrafficFilterCaptureSession::JoinConsumeThread()
{
    if (readerThreadJoinable_) {
        (void)pthread_join(readerThread_, nullptr);
        readerThreadJoinable_ = false;
        readerThread_ = 0;
    }
}

void *TrafficFilterCaptureSession::ReaderThreadEntry(void *arg)
{
    auto *session = static_cast<TrafficFilterCaptureSession *>(arg);
    if (session != nullptr) {
        session->ReaderLoop();
    }
    return nullptr;
}

void TrafficFilterCaptureSession::ReaderLoop()
{
    g_currentReaderSession = this;
    const OH_TrafficFilter_CaptureConfig config = GetConfig();
    while (readerRunning_.load(std::memory_order_acquire)) {
        const int32_t waitResult = reader_.Wait(CAPTURE_CONSUME_WAIT_MS);
        if (!readerRunning_.load(std::memory_order_acquire)) {
            break;
        }
        if (waitResult != NETMANAGER_SUCCESS) {
            FatalStop();
            break;
        }
        const int32_t consumeResult = reader_.Consume(
            [this, &config](CaptureRecord &record) {
                if (!readerRunning_.load(std::memory_order_acquire)) {
                    return false;
                }
                if (!MatchCaptureConfig(config, record)) {
                    return true;
                }
                return Deliver(record, config);
            });
        if (consumeResult != NETMANAGER_SUCCESS) {
            FatalStop();
            break;
        }
    }
    readerRunning_.store(false, std::memory_order_release);
    g_currentReaderSession = nullptr;
}

void TrafficFilterCaptureSession::FatalStop()
{
    NETMGR_EXT_LOG_W("capture reader fatal stop, malformed=%{public}" PRIu64 ", gapped=%{public}" PRIu64,
        reader_.MalformedRecords(), reader_.GappedRecords());
    state_.store(SessionState::ERROR, std::memory_order_release);
    readerRunning_.store(false, std::memory_order_release);
    reader_.Close();
    if (remoteSessionAlive_.load(std::memory_order_acquire)) {
        (void)NetFirewallClient::GetInstance().CaptureSessionDestroy(clientSessionKey_);
    }
}

void TrafficFilterCaptureSession::ForceCleanup() noexcept
{
    auto operationLock = AcquireOperationLock("force cleanup");
    {
        std::unique_lock<std::mutex> lock(callbackMutex_);
        callback_ = nullptr;
        userData_ = nullptr;
        WaitForCallback(lock);
    }
    if (operationLock) {
        StopConsumeThread();
    } else {
        readerRunning_.store(false, std::memory_order_release);
        reader_.Interrupt();
    }
    reader_.Close();
    if (remoteSessionAlive_.load(std::memory_order_acquire)) {
        (void)NetFirewallClient::GetInstance().CaptureSessionDestroy(clientSessionKey_);
    }
    remoteSessionAlive_.store(false, std::memory_order_release);
    state_.store(SessionState::DESTROYED, std::memory_order_release);
}

CaptureSessionAdapterManager &CaptureSessionAdapterManager::GetInstance()
{
    static CaptureSessionAdapterManager *instance = new CaptureSessionAdapterManager();
    return *instance;
}

std::atomic<uintptr_t> CaptureSessionAdapterManager::nextCaptureHandle_{1};

OH_TrafficFilter_CaptureSession *CaptureSessionAdapterManager::NextCaptureHandle()
{
    uintptr_t id = nextCaptureHandle_.fetch_add(1, std::memory_order_relaxed);
    while (id == 0) {
        id = nextCaptureHandle_.fetch_add(1, std::memory_order_relaxed);
    }
    return reinterpret_cast<OH_TrafficFilter_CaptureSession *>(id);
}

int32_t CaptureSessionAdapterManager::CheckPermission() const
{
    const auto token = static_cast<uint32_t>(IPCSkeleton::GetSelfTokenID());
    const bool granted = Security::AccessToken::AccessTokenKit::VerifyAccessToken(token, Permission::TRAFFIC_FILTER) ==
                         Security::AccessToken::PERMISSION_GRANTED;
    return granted ? OH_TRAFFICFILTER_OK : OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED;
}

int32_t CaptureSessionAdapterManager::MapError(int32_t error)
{
    switch (error) {
        case NETMANAGER_SUCCESS:
            return OH_TRAFFICFILTER_OK;
        case NETMANAGER_ERR_INVALID_PARAMETER:
        case NETMANAGER_ERR_INCORRECT_USAGE:
            return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
        case NETMANAGER_ERR_PERMISSION_DENIED:
        case NETMANAGER_EXT_ERR_CAPTURE_PERMISSION_DENIED:
            return OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED;
        case NETMANAGER_EXT_ERR_CAPTURE_SESSION_EXISTS:
            return OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_EXISTS;
        case NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND:
        case NETMANAGER_EXT_ERR_CAPTURE_NOT_OWNER:
            return OH_TRAFFICFILTER_ERROR_NOT_FOUND;
        case NETMANAGER_EXT_ERR_CAPTURE_LIMIT_EXCEEDED:
            return OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_LIMIT;
        default:
            return OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR;
    }
}

std::shared_ptr<TrafficFilterCaptureSession> CaptureSessionAdapterManager::FindSession(
    OH_TrafficFilter_CaptureSession *session) const
{
    if (session == nullptr) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(mapMutex_);
    const auto found = sessions_.find(session);
    return found == sessions_.end() ? nullptr : found->second;
}

bool CaptureSessionAdapterManager::RemoveSession(OH_TrafficFilter_CaptureSession *session,
                                                 const std::shared_ptr<TrafficFilterCaptureSession> &impl)
{
    std::lock_guard<std::mutex> lock(mapMutex_);
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || found->second != impl) {
        return false;
    }
    sessions_.erase(found);
    return true;
}

void CaptureSessionAdapterManager::AddPendingCleanup(const std::shared_ptr<TrafficFilterCaptureSession> &impl) noexcept
{
    if (impl == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        if (std::find(pendingCleanup_.begin(), pendingCleanup_.end(), impl) == pendingCleanup_.end()) {
            pendingCleanup_.push_back(impl);
            cleanupRetryCounts_.emplace(impl.get(), 0);
        }
    }
    cleanupCondition_.notify_all();
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        if (pendingCleanup_.empty() || cleanupThreadRunning_) {
            return;
        }
        cleanupThreadRunning_ = true;
    }
    pthread_t thread = 0;
    const int result = pthread_create(&thread, nullptr, CleanupThreadEntry, this);
    if (result != 0) {
        NETMGR_EXT_LOG_E("create capture cleanup thread failed: %{public}d", result);
        {
            std::lock_guard<std::mutex> lock(mapMutex_);
            cleanupThreadRunning_ = false;
        }
        return;
    }
    (void)pthread_detach(thread);
}

void CaptureSessionAdapterManager::RetryPendingCleanup() noexcept
{
    std::vector<std::shared_ptr<TrafficFilterCaptureSession>> pending;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        pending = pendingCleanup_;
    }
    for (const auto &impl : pending) {
        if (impl == nullptr) {
            continue;
        }
        if (impl->Destroy() == NETMANAGER_SUCCESS) {
            std::lock_guard<std::mutex> lock(mapMutex_);
            pendingCleanup_.erase(std::remove(pendingCleanup_.begin(), pendingCleanup_.end(), impl),
                pendingCleanup_.end());
            cleanupRetryCounts_.erase(impl.get());
            continue;
        }
        uint32_t attempts = 0;
        bool giveUp = false;
        {
            std::lock_guard<std::mutex> lock(mapMutex_);
            uint32_t &count = cleanupRetryCounts_[impl.get()];
            ++count;
            attempts = count;
            giveUp = attempts >= CLEANUP_MAX_RETRIES;
            if (giveUp) {
                pendingCleanup_.erase(std::remove(pendingCleanup_.begin(), pendingCleanup_.end(), impl),
                    pendingCleanup_.end());
                cleanupRetryCounts_.erase(impl.get());
            }
        }
        if (giveUp) {
            NETMGR_EXT_LOG_W("capture cleanup retry limit reached, attempts=%{public}u, force cleanup", attempts);
            impl->ForceCleanup();
        }
    }
}

void *CaptureSessionAdapterManager::CleanupThreadEntry(void *arg)
{
    auto *manager = static_cast<CaptureSessionAdapterManager *>(arg);
    if (manager != nullptr) {
        manager->CleanupWorkerLoop();
    }
    return nullptr;
}

void CaptureSessionAdapterManager::CleanupWorkerLoop() noexcept
{
    std::unique_lock<std::mutex> lock(mapMutex_);
    cleanupRetryDelayMs_ = CLEANUP_RETRY_INITIAL_DELAY_MS;
    while (!pendingCleanup_.empty()) {
        lock.unlock();
        RetryPendingCleanup();
        lock.lock();
        if (pendingCleanup_.empty()) {
            break;
        }
        cleanupCondition_.wait_for(lock, std::chrono::milliseconds(cleanupRetryDelayMs_));
        cleanupRetryDelayMs_ = std::min<uint32_t>(CLEANUP_RETRY_MAX_DELAY_MS,
            cleanupRetryDelayMs_ * CLEANUP_RETRY_BACKOFF_FACTOR);
    }
    cleanupThreadRunning_ = false;
    cleanupRetryDelayMs_ = CLEANUP_RETRY_INITIAL_DELAY_MS;
}

int32_t CaptureSessionAdapterManager::CreateCaptureSession(const OH_TrafficFilter_CaptureConfig *config,
                                                           OH_TrafficFilter_CaptureSession **session)
{
    int32_t result = CheckPermission();
    if (result != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("CreateCaptureSession: permission denied");
        return result;
    }
    if (config == nullptr || session == nullptr) {
        NETMGR_EXT_LOG_E("CreateCaptureSession: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (!CheckCaptureConfigSize("CreateCaptureSession", *config) || !ValidateCaptureConfig(*config)) {
        NETMGR_EXT_LOG_E("CreateCaptureSession: config validation failed");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    OH_TrafficFilter_CaptureSession *handle = NextCaptureHandle();
    const auto clientSessionKey = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(handle));
    std::shared_ptr<TrafficFilterCaptureSession> impl(
        new (std::nothrow) TrafficFilterCaptureSession(*config, clientSessionKey));
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("CreateCaptureSession: failed to allocate session");
        return MapError(NETMANAGER_ERR_INTERNAL);
    }
    result = impl->Create();
    if (result != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("CreateCaptureSession: session create failed, ret=%{public}d", result);
        if (impl->Destroy() != NETMANAGER_SUCCESS) {
            NETMGR_EXT_LOG_E("CreateCaptureSession: rollback destroy failed, session queued for retry");
            AddPendingCleanup(impl);
        }
        return MapError(result);
    }
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        sessions_.emplace(handle, impl);
    }
    *session = handle;
    NETMGR_EXT_LOG_I("CreateCaptureSession: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::UpdateCaptureConfig(OH_TrafficFilter_CaptureSession *session,
                                                          const OH_TrafficFilter_CaptureConfig *config)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("UpdateCaptureConfig: permission denied");
        return permissionResult;
    }
    if (session == nullptr || config == nullptr) {
        NETMGR_EXT_LOG_E("UpdateCaptureConfig: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (!CheckCaptureConfigSize("UpdateCaptureConfig", *config)) {
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("UpdateCaptureConfig: session handle not found");
        return OH_TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    if (!ValidateCaptureConfig(*config)) {
        NETMGR_EXT_LOG_E("UpdateCaptureConfig: config validation failed");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const int32_t ret = impl->Update(*config);
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateCaptureConfig: update failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    NETMGR_EXT_LOG_I("UpdateCaptureConfig: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::DestroyCaptureSession(OH_TrafficFilter_CaptureSession *session)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("DestroyCaptureSession: permission denied");
        return permissionResult;
    }
    if (session == nullptr) {
        NETMGR_EXT_LOG_E("DestroyCaptureSession: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("DestroyCaptureSession: session handle not found");
        return OH_TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    const int32_t ret = impl->Destroy();
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("DestroyCaptureSession: destroy failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    (void)RemoveSession(session, impl);
    NETMGR_EXT_LOG_I("DestroyCaptureSession: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::RegisterCaptureCallback(OH_TrafficFilter_CaptureSession *session,
                                                              OH_TrafficFilter_CaptureCallback callback, void *userData)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("RegisterCaptureCallback: permission denied");
        return permissionResult;
    }
    if (session == nullptr || callback == nullptr) {
        NETMGR_EXT_LOG_E("RegisterCaptureCallback: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("RegisterCaptureCallback: session handle not found");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const int32_t ret = impl->Register(callback, userData);
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("RegisterCaptureCallback: register failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    NETMGR_EXT_LOG_I("RegisterCaptureCallback: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::StartCapture(OH_TrafficFilter_CaptureSession *session)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("StartCapture: permission denied");
        return permissionResult;
    }
    if (session == nullptr) {
        NETMGR_EXT_LOG_E("StartCapture: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("StartCapture: session handle not found");
        return OH_TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    const int32_t ret = impl->StartCapture();
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("StartCapture: start failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    NETMGR_EXT_LOG_I("StartCapture: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::StopCapture(OH_TrafficFilter_CaptureSession *session)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("StopCapture: permission denied");
        return permissionResult;
    }
    if (session == nullptr) {
        NETMGR_EXT_LOG_E("StopCapture: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("StopCapture: session handle not found");
        return OH_TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    const int32_t ret = impl->StopCapture();
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("StopCapture: stop failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    NETMGR_EXT_LOG_I("StopCapture: success");
    return OH_TRAFFICFILTER_OK;
}

int32_t CaptureSessionAdapterManager::UnregisterCaptureCallback(OH_TrafficFilter_CaptureSession *session)
{
    const int32_t permissionResult = CheckPermission();
    if (permissionResult != OH_TRAFFICFILTER_OK) {
        NETMGR_EXT_LOG_E("UnregisterCaptureCallback: permission denied");
        return permissionResult;
    }
    if (session == nullptr) {
        NETMGR_EXT_LOG_E("UnregisterCaptureCallback: invalid parameter");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const auto impl = FindSession(session);
    if (impl == nullptr) {
        NETMGR_EXT_LOG_E("UnregisterCaptureCallback: session handle not found");
        return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    const int32_t ret = impl->Unregister();
    if (ret != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UnregisterCaptureCallback: unregister failed, ret=%{public}d", ret);
        return MapError(ret);
    }
    NETMGR_EXT_LOG_I("UnregisterCaptureCallback: success");
    return OH_TRAFFICFILTER_OK;
}
} // namespace OHOS::NetManagerStandard::TrafficFilter
