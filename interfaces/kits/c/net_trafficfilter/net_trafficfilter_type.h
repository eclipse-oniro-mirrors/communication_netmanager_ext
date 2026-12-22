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

/**
 * @addtogroup TrafficFilter
 * @{
 *
 * @brief Traffic filter and redirection subsystem - common types and error codes definition.
 *
 * @since 26.0.0
 */

/**
 * @file net_trafficfilter_type.h
 * @brief Traffic filter and redirection subsystem - common types and error codes definition.
 *
 * @library libnet_trafficfilter.so
 * @kit NetworkKit
 * @syscap SystemCapability.Communication.NetManager.NetFirewall
 * @since 26.0.0
 */

#ifndef NET_TRAFFICFILTER_TYPE_H
#define NET_TRAFFICFILTER_TYPE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Maximum length of IP address (compatible with IPv4 and IPv6)
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_IP_ADDRLEN       16

/**
 * @brief Maximum number of IPs supported in multi-IP matching
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MAX_MULTI_IP_COUNT  16

/**
 * @brief Maximum number of ports supported in multi-port matching
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MAX_MULTI_PORT_COUNT 64

/**
 * @brief NFQueue packet copy mode: copy metadata only
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_NFQUEUE_COPY_META   0

/**
 * @brief NFQueue packet copy mode: copy entire packet
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_NFQUEUE_COPY_PACKET 0xFFFF

/**
 * @brief Default NFQueue packet copy length in bytes
 * Set to 0xFFFF to copy the entire packet, smaller values (e.g., 128) copy only the packet header
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_DEFAULT_COPY_LEN    0xFFFF

/**
 * @brief Default NFQueue maximum queue length (number of packets)
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_DEFAULT_QUEUE_MAXLEN  1024

/**
 * @brief NFQueue queue flag: FAIL-OPEN mode
 * When userspace process crashes, kernel automatically accepts packets to avoid network interruption
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_NFQUEUE_FLAG_FAIL_OPEN  0x1

/**
 * @brief Maximum length of MAC address string (XX:XX:XX:XX:XX:XX)
 * @since 26.1.0
 */
#define OH_TRAFFICFILTER_MAC_ADDRSTRLEN       18

/**
 * @brief Minimum priority value
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MIN_PRIORITY        1

/**
 * @brief Maximum priority value
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MAX_PRIORITY        10000

/**
 * @brief Minimum Group ID value
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MIN_GROUP_ID        1

/**
 * @brief Maximum Group ID value
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_MAX_GROUP_ID        65535

/**
 * @brief Maximum length of interface name
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_IFNAMSIZ            32

/**
 * @brief Protocol type constants
 * @since 26.0.0
 */
#define OH_TRAFFICFILTER_PROTO_ANY           0
#define OH_TRAFFICFILTER_PROTO_TCP           6
#define OH_TRAFFICFILTER_PROTO_UDP           17
#define OH_TRAFFICFILTER_PROTO_ICMP          1
#define OH_TRAFFICFILTER_PROTO_ICMPV6        58

/**
 * @brief TCP flag
 * @since 26.1.0
 */
#define OH_TRAFFICFILTER_TCP_FLAG_SYN        0x01
#define OH_TRAFFICFILTER_TCP_FLAG_ACK        0x02
#define OH_TRAFFICFILTER_TCP_FLAG_FIN        0x04
#define OH_TRAFFICFILTER_TCP_FLAG_RST        0x08
#define OH_TRAFFICFILTER_TCP_FLAG_PSH        0x10
#define OH_TRAFFICFILTER_TCP_FLAG_URG        0x20
#define OH_TRAFFICFILTER_TCP_FLAG_ALL        0x3F
#define OH_TRAFFICFILTER_TCP_FLAG_NONE       0x00

/**
 * @brief Connection state bitmap
 * @since 26.1.0
 */
#define OH_TRAFFICFILTER_CT_STATE_ANY         0x00
#define OH_TRAFFICFILTER_CT_STATE_NEW         0x01
#define OH_TRAFFICFILTER_CT_STATE_ESTABLISHED 0x02
#define OH_TRAFFICFILTER_CT_STATE_RELATED     0x04
#define OH_TRAFFICFILTER_CT_STATE_INVALID     0x08
#define OH_TRAFFICFILTER_CT_STATE_UNTRACKED   0x10

/**
 * @brief Traffic filter and redirection error codes
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_ErrCode {
    /**
     * @brief Operation successful
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_OK = 0,

    /**
     * @brief Error code base value
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_E_BASE = 29410000,

    /**
     * @brief Permission denied
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED = 201,

    /**
     * @brief Invalid parameter (invalid priority, IP address, port, or group ID)
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_INVALID_PARAM = (OH_TRAFFICFILTER_E_BASE + 101),

    /**
     * @brief Resource not found (rule, target, process, or group ID not found)
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_NOT_FOUND = (OH_TRAFFICFILTER_E_BASE + 102),

    /**
     * @brief Too many rules
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_TOO_MANY_RULES = (OH_TRAFFICFILTER_E_BASE + 103),

    /**
     * @brief Group ID already in use
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_GROUP_ID_IN_USE = (OH_TRAFFICFILTER_E_BASE + 104),

    /**
     * @brief NFQueue error (initialization failed or no available queue)
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_ERROR_NFQUEUE_ERROR = (OH_TRAFFICFILTER_E_BASE + 105),

    /**
     * @brief TPROXY-based UDP redirection failed
     *
     * Covers transparent socket creation failure, TPROXY resource allocation
     * exhaustion, policy routing or rule installation failure, and service
     * unavailable or IPC failure.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_ERROR_TPROXY_ERROR = (OH_TRAFFICFILTER_E_BASE + 106),

    /**
     * @brief The calling application already has a capture session with the same session key.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_EXISTS = (OH_TRAFFICFILTER_E_BASE + 107),

    /**
     * @brief The system-wide capture session limit (5 sessions) or the per-user capture session
     * limit (2 sessions) has been reached.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_LIMIT = (OH_TRAFFICFILTER_E_BASE + 108),

    /**
     * @brief Capture service internal error.
     *
     * Returned when the capture service is unavailable, an IPC call fails,
     * or capture resource allocation fails.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR = (OH_TRAFFICFILTER_E_BASE + 109),
} OH_TrafficFilter_ErrCode;

/**
 * @brief IP match type
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_IPMatchType {
    /**
     * @brief Any IP
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_MATCH_ANY = 0,
    /**
     * @brief Single IP
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_MATCH_SINGLE,
    /**
     * @brief CIDR format
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_MATCH_CIDR,
    /**
     * @brief IP range
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_MATCH_RANGE,
    /**
     * @brief Multiple IPs
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_MATCH_MULTI
} OH_TrafficFilter_IPMatchType;

/**
 * @brief IP address family
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_IPFamily {
    /**
     * @brief Unspecified IP family
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_FAMILY_UNSPEC = 0,
    /**
     * @brief IPv4 address family
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_FAMILY_V4 = 1,
    /**
     * @brief IPv6 address family
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_IP_FAMILY_V6 = 2
} OH_TrafficFilter_IPFamily;

/**
 * @brief Port match type
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_PortMatchType {
    /**
     * @brief Any port
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_PORT_MATCH_ANY = 0,
    /**
     * @brief Single port
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_PORT_MATCH_SINGLE,
    /**
     * @brief Port range
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_PORT_MATCH_RANGE,
    /**
     * @brief Multiple port
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_PORT_MATCH_MULTI
} OH_TrafficFilter_PortMatchType;

/**
 * @brief Hook point type
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_HookPoint {
    /**
     * @brief INPUT chain
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_HOOK_INPUT = 0,
    /**
     * @brief OUTPUT chain
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_HOOK_OUTPUT,
    /**
     * @brief FORWARD chain
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_HOOK_FORWARD,
    /**
     * @brief PREROUTING chain
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_HOOK_PREROUTING,
    /**
     * @brief POSTROUTING chain
     * @since 26.0.0
     */
    OH_TRAFFICFILTER_HOOK_POSTROUTING
} OH_TrafficFilter_HookPoint;

/**
 * @brief NFQueue packet copy mode
 * @since 26.0.0
 */
typedef enum OH_TrafficFilter_PacketCopyMode {
    /**
    * @brief Copy only metadata (no packet data)
    * @since 26.0.0
    */
    OH_TRAFFICFILTER_COPY_MODE_META = 0,
    /**
    * @brief Copy packet header only (specified by packetCopyLen)
    * @since 26.0.0
    */
    OH_TRAFFICFILTER_COPY_MODE_HEADER = 1,
    /**
    * @brief Copy entire packet
    * @since 26.0.0
    */
    OH_TRAFFICFILTER_COPY_MODE_FULL = 2,
    /**
    * @brief Copy packet with specified maximum length
    * @since 26.0.0
    */
    OH_TRAFFICFILTER_COPY_MODE_MAXLEN = 3
} OH_TrafficFilter_PacketCopyMode;

/**
 * @brief IP address in binary form, supports both IPv4 and IPv6
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_IPAddress {
    /**
     * @brief Address family, If not explicitly set, IPv4 is used by default.
     * @since 26.0.0
     */
    OH_TrafficFilter_IPFamily family;
    /**
     * @brief IP address bytes.
     *
     * The bytes must be stored in network byte order.
     * For IPv4, {@link addr}[0] to {@link addr}[3] store the IPv4 address,
     * and {@link addr}[4] to {@link addr}[15] must be set to 0.
     * For IPv6, {@link addr}[0] to {@link addr}[15] store the IPv6 address.
     *
     * If the bytes do not match the address layout required by {@link family},
     * APIs using this structure return {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
     *
     * @since 26.0.0
     */
    uint8_t addr[OH_TRAFFICFILTER_IP_ADDRLEN];
} OH_TrafficFilter_IPAddress;

/**
 * @brief IP match value for CIDR match
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_IPCidr {
    /**
     * @brief Base IP address of the CIDR block
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress base;
    /**
     * @brief CIDR prefix length
     * @since 26.0.0
     */
    uint8_t prefixLen;
} OH_TrafficFilter_IPCidr;

/**
 * @brief IP match value for range match
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_IPRange {
    /**
     * @brief Start IP address of the range
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress start;
    /**
     * @brief End IP address of the range
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress end;
} OH_TrafficFilter_IPRange;

/**
 * @brief IP match value for multi-IP match
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_IPMulti {
    /**
     * @brief Number of IP addresses in the array
     * @since 26.0.0
     */
    uint32_t ipCount;
    /**
     * @brief IP address array
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress ips[OH_TRAFFICFILTER_MAX_MULTI_IP_COUNT];
} OH_TrafficFilter_IPMulti;

/**
 * @brief IP match condition
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_IPMatch {
    /**
     * @brief Match type
     * @since 26.0.0
     */
    OH_TrafficFilter_IPMatchType type;
    /**
     * @brief Whether to invert the match result
     * @since 26.0.0
     */
    bool invert;
    /**
     * @brief Match rule
     * @since 26.0.0
     */
    union {
        /**
         * @brief Single IP address, used when type is OH_TRAFFICFILTER_IP_MATCH_SINGLE
         * @since 26.0.0
         */
        OH_TrafficFilter_IPAddress single;
        /**
         * @brief CIDR match value, used when type is OH_TRAFFICFILTER_IP_MATCH_CIDR
         * @since 26.0.0
         */
        OH_TrafficFilter_IPCidr cidr;
        /**
         * @brief IP range match value, used when type is OH_TRAFFICFILTER_IP_MATCH_RANGE
         * @since 26.0.0
         */
        OH_TrafficFilter_IPRange range;
        /**
         * @brief Multi-IP match value, used when type is OH_TRAFFICFILTER_IP_MATCH_MULTI
         * @since 26.0.0
         */
        OH_TrafficFilter_IPMulti multi;
    } value;
} OH_TrafficFilter_IPMatch;

/**
 * @brief interface match condition
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_InterfaceMatch {
    /**
     * @brief Whether interface matching is enabled
     * @since 26.0.0
     */
    bool enabled;
    /**
     * @brief Whether to invert the match result
     * @since 26.0.0
     */
    bool invert;
    /**
     * @brief Whether the interface name is matched by prefix
     * @since 26.0.0
     */
    bool isPrefix;
    /**
     * @brief Interface name.
     *
     * The string must be encoded in UTF-8 and must be NUL-terminated.
     * The capacity of this buffer is {@link OH_TRAFFICFILTER_IFNAMSIZ} bytes,
     * including the terminating NUL character. Therefore, the maximum length
     * of the interface name is {@link OH_TRAFFICFILTER_IFNAMSIZ} - 1 bytes,
     * excluding the terminating NUL character.
     *
     * If {@link enabled} is true, this string must not be empty.
     * If the string is not NUL-terminated within {@link OH_TRAFFICFILTER_IFNAMSIZ}
     * bytes, or if its length exceeds {@link OH_TRAFFICFILTER_IFNAMSIZ} - 1 bytes,
     * APIs using this structure return {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
     *
     * If {@link enabled} is false, this field is ignored. It is recommended to set
     * this buffer to all zeros when interface matching is disabled.
     *
     * @since 26.0.0
     */
    char ifName[OH_TRAFFICFILTER_IFNAMSIZ];
} OH_TrafficFilter_InterfaceMatch;

/**
 * @brief Port match value for range match
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_PortRange {
    /**
     * @brief Start port of the range
     * @since 26.0.0
     */
    uint16_t startPort;
    /**
     * @brief End port of the range
     * @since 26.0.0
     */
    uint16_t endPort;
} OH_TrafficFilter_PortRange;

/**
 * @brief Port match value for multi-port match
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_PortMulti {
    /**
     * @brief Number of ports in the array
     * @since 26.0.0
     */
    uint32_t portCount;
    /**
     * @brief Port array
     * @since 26.0.0
     */
    uint16_t ports[OH_TRAFFICFILTER_MAX_MULTI_PORT_COUNT];
} OH_TrafficFilter_PortMulti;

/**
 * @brief Port match condition
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_PortMatch {
    /**
     * @brief Match type
     * @since 26.0.0
     */
    OH_TrafficFilter_PortMatchType type;
    /**
     * @brief Whether to invert the match result
     * @since 26.0.0
     */
    bool invert;
    /**
     * @brief Match rule
     * @since 26.0.0
     */
    union {
        /**
         * @brief Single port, used when type is OH_TRAFFICFILTER_PORT_MATCH_SINGLE
         * @since 26.0.0
         */
        uint16_t single;
        /**
         * @brief Port range match value, used when type is OH_TRAFFICFILTER_PORT_MATCH_RANGE
         * @since 26.0.0
         */
        OH_TrafficFilter_PortRange range;
        /**
         * @brief Multi-port match value, used when type is OH_TRAFFICFILTER_PORT_MATCH_MULTI
         * @since 26.0.0
         */
        OH_TrafficFilter_PortMulti multi;
    } value;
} OH_TrafficFilter_PortMatch;

/**
 * @brief MAC address match condition
 *
 * Matches packets based on MAC address
 * Only source MAC is supported
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_MACMatch {
    /**
     * @brief Enable MAC address matching
     * @since 26.1.0
     */
    bool enable;
    /**
     * @brief Whether to invert the match result
     * @since 26.1.0
     */
    bool invert;
    /**
     * @brief Source MAC address (XX:XX:XX:XX:XX:XX format)
     * @since 26.1.0
     */
    char srcMac[OH_TRAFFICFILTER_MAC_ADDRSTRLEN];
} OH_TrafficFilter_MACMatch;

/**
 * @brief TCP flags match condition
 *
 * Matches TCP packets based on TCP flag settings
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_TCPFlagsMatch {
    /**
     * @brief Enable TCP flags matching
     * @since 26.1.0
     */
    bool enable;
    /**
     * @brief Flag mask (which flags to check, use OH_TRAFFICFILTER_TCP_FLAG_* constants)
     * @since 26.1.0
     */
    uint8_t flagMask;
    /**
     * @brief Flag to compare (which flags must be set)
     * @since 26.1.0
     */
    uint8_t flagComp;
} OH_TrafficFilter_TCPFlagsMatch;

/**
 * @brief Connection tracking match condition
 *
 * Matches packets based on connection tracking states
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_ConntrackMatch {
    /**
     * @brief Enable conntrack matching
     * @since 26.1.0
     */
    bool enable;
    /**
     * @brief Connection states (use OH_TRAFFICFILTER_CT_STATE_* bitmap)
     * @since 26.1.0
     */
    uint8_t stateMask;
} OH_TrafficFilter_ConntrackMatch;

/**
 * @brief NFQueue configuration structure
 *
 * This structure only contains NFQueue queue configuration, excluding application layer configuration
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_Config {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.1.0
     */
    uint32_t size;
    /**
    * @brief NFQueue packet copy mode, see OH_TrafficFilter_PacketCopyMode
    * @since 26.1.0
    */
    uint32_t packetCopyMode;
    /**
     * @brief NFQueue packet copy length in bytes, 0xFFFF means entire packet, smaller values copy only header
     * @since 26.1.0
     */
    uint32_t packetCopyLen;
    /**
     * @brief NFQueue maximum queue length (number of packets), 0 means system default (1024)
     * @since 26.1.0
     */
    uint32_t nfqueueMaxlen;
    /**
     * @brief NFQueue queue flags, see OH_TRAFFICFILTER_NFQUEUE_FLAG_* definitions
     * @since 26.1.0
     */
    uint32_t nfqueueFlags;
} OH_TrafficFilter_Config;

/**
 * @brief Connection information structure
 *
 * Describes five-tuple connection information used to query process information.
 *
 * Initialization rule:
 * Before calling {@link OH_TrafficFilter_QueryProcess}, the caller must clear this structure
 * to zero, for example by using memset, and then set {@link size} to the actual size of the
 * structure allocated by the caller, usually sizeof(OH_TrafficFilter_ConnectionInfo).
 *
 * ABI compatibility rule:
 * The library uses {@link size} to determine which fields can be safely read.
 * If {@link size} is smaller than the minimum size required by the current API, the function
 * returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}. If {@link size} is larger than the
 * size known by the library, the extra fields are ignored. Newly added fields in future
 * versions should remain zero-initialized when not used.
 *
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_ConnectionInfo {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.0.0
     */
    uint32_t size;
    /**
     * @brief Source IP address, supports IPv4 and IPv6.
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress srcIp;
    /**
     * @brief Source port. 0 means any source port.
     * @since 26.0.0
     */
    uint16_t srcPort;
    /**
     * @brief Destination IP address, supports IPv4 and IPv6.
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress dstIp;
    /**
     * @brief Destination port. 0 means any destination port.
     * @since 26.0.0
     */
    uint16_t dstPort;
    /**
     * @brief Protocol type.
     * Supported values:
     * - OH_TRAFFICFILTER_PROTO_TCP (6)
     * - OH_TRAFFICFILTER_PROTO_UDP (17)
     * @since 26.0.0
     */
    uint8_t protocol;
} OH_TrafficFilter_ConnectionInfo;

/**
 * @brief Process information structure.
 *
 * Stores process information returned by {@link OH_TrafficFilter_QueryProcess}.
 *
 * Initialization rule:
 * Before calling {@link OH_TrafficFilter_QueryProcess}, the caller must clear this structure
 * to zero, for example by using memset, and then set {@link size} to the actual size of the
 * structure allocated by the caller, usually sizeof(OH_TrafficFilter_ProcessInfo).
 *
 * ABI compatibility rule:
 * The library uses {@link size} to determine which output fields can be safely written.
 * Only fields fully covered by {@link size} are written by the library. If {@link size} is
 * smaller than the minimum size required to read the {@link size} field itself, the function
 * returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}. If {@link size} is larger than the
 * size known by the library, the extra fields are ignored.
 *
 * Output validity rule:
 * When {@link OH_TrafficFilter_QueryProcess} returns {@link OH_TRAFFICFILTER_OK}, fields
 * covered by {@link size} contain valid output values. When the function returns an error,
 * the caller must not rely on the values of output fields other than {@link size}.
 *
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_ProcessInfo {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.0.0
     */
    uint32_t size;
    /**
     * @brief Process ID
     * @since 26.0.0
     */
    uint32_t pid;
    /**
     * @brief User ID
     * @since 26.0.0
     */
    uint32_t uid;
} OH_TrafficFilter_ProcessInfo;

/**
 * @brief Packet controller
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_PacketController OH_TrafficFilter_PacketController;

/**
 * @brief Packet decision type
 * @since 26.1.0
 */
typedef enum OH_TrafficFilter_PacketDecision {
    /**
     * @brief Accept packet
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_DECISION_ACCEPT = 0,
    /**
     * @brief Drop packet
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_DECISION_DROP
} OH_TrafficFilter_PacketDecision;

/**
 * @brief Packet descriptor
 *
 * Contains five-tuple information and packet data
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_PacketDesc {
    /**
     * @brief Packet ID (assigned by kernel when packet arrives at netfilter)
     * @since 26.1.0
     */
    uint32_t packetId;
    /**
     * @brief Protocol type
     * @since 26.1.0
     */
    uint8_t protocol;
    /**
     * @brief Source IP address (supports IPv4 and IPv6)
     * @since 26.1.0
     */
    OH_TrafficFilter_IPAddress srcIp;
    /**
     * @brief Source port
     * @since 26.1.0
     */
    uint16_t srcPort;
    /**
     * @brief Destination IP address (supports IPv4 and IPv6)
     * @since 26.1.0
     */
    OH_TrafficFilter_IPAddress dstIp;
    /**
     * @brief Destination port
     * @since 26.1.0
     */
    uint16_t dstPort;
    /**
     * @brief Packet length
     * @since 26.1.0
     */
    uint32_t packetLen;
    /**
     * @brief Packet data pointer (user can modify, memory managed by system, valid only during callback)
     * @since 26.1.0
     */
    uint8_t* data;
    /**
     * @brief User data (used in callback)
     * @since 26.1.0
     */
    void* userData;
} OH_TrafficFilter_PacketDesc;

/**
 * @brief Packet callback function type
 *
 * @param packet Packet descriptor
 * @param userData User data
 * @return Packet decision (ACCEPT or DROP)
 * @since 26.1.0
 */
typedef OH_TrafficFilter_PacketDecision (*OH_TrafficFilter_PacketCallback)(
    const OH_TrafficFilter_PacketDesc* packet,
    void* userData
);

/**
 * @brief Packet filter rule
 *
 * Defines conditions for matching packets
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_FilterRule {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.1.0
     */
    uint32_t size;
    /**
     * @brief Priority (smaller number means higher priority)
     * @since 26.1.0
     */
    uint32_t priority;
    /**
     * @brief Hook point
     * @since 26.1.0
     */
    OH_TrafficFilter_HookPoint hookPoint;
    /**
     * @brief Protocol (0=any, 6=TCP, 17=UDP)
     * @since 26.1.0
     */
    uint8_t protocol;
    /**
     * @brief Source IP match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_IPMatch srcIp;
    /**
     * @brief Source port match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_PortMatch srcPort;
    /**
     * @brief Destination IP match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_IPMatch dstIp;
    /**
     * @brief Destination port match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_PortMatch dstPort;
    /**
     * @brief Incoming interface match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_InterfaceMatch inInterface;
    /**
     * @brief Outgoing interface match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_InterfaceMatch outInterface;
    /**
     * @brief Application UID range start (UINT32_MAX means any)
     * @since 26.1.0
     */
    uint32_t uidStart;
    /**
     * @brief Application UID range end (UINT32_MAX means any)
     * @since 26.1.0
     */
    uint32_t uidEnd;
    /**
     * @brief MAC address match condition (only source MAC)
     * @since 26.1.0
     */
    OH_TrafficFilter_MACMatch macMatch;
    /**
     * @brief TCP flags match condition (valid only for TCP protocol)
     * @since 26.1.0
     */
    OH_TrafficFilter_TCPFlagsMatch tcpFlagsMatch;
    /**
     * @brief Connection tracking match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_ConntrackMatch conntrackMatch;
} OH_TrafficFilter_FilterRule;

/**
 * @brief Traffic redirector
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_Redirector OH_TrafficFilter_Redirector;

/**
 * @brief UDP TPROXY redirection rule.
 *
 * Initialization rule:
 * Before calling {@link OH_TrafficFilter_AddUdpTproxyRule}, the caller must clear this structure
 * to zero, for example by using memset, and then set {@link size} to the actual size of the
 * structure allocated by the caller, usually sizeof(OH_TrafficFilter_UdpTproxyRule).
 *
 * ABI compatibility rule:
 * The library uses {@link size} to determine which fields can be safely read.
 * If {@link size} is smaller than the minimum size required by the current API, the function
 * returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}. If {@link size} is larger than the
 * size known by the library, the extra fields are ignored. Newly added fields in future
 * versions should remain zero-initialized when not used.
 *
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_UdpTproxyRule {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.1.0
     */
    uint32_t size;
    /**
     * @brief Priority (smaller number means higher priority)
     * @since 26.1.0
     */
    uint32_t priority;
    /**
     * @brief Hook point (only PREROUTING and OUTPUT are supported)
     * @since 26.1.0
     */
    OH_TrafficFilter_HookPoint hookPoint;
    /**
     * @brief Source IP match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_IPMatch srcIp;
    /**
     * @brief Source port match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_PortMatch srcPort;
    /**
     * @brief Destination IP match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_IPMatch dstIp;
    /**
     * @brief Destination port match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_PortMatch dstPort;
    /**
     * @brief Inbound interface match condition
     * @since 26.1.0
     */
    OH_TrafficFilter_InterfaceMatch inInterface;
    /**
     * @brief Outbound interface match condition (only valid on OUTPUT hook)
     * @since 26.1.0
     */
    OH_TrafficFilter_InterfaceMatch outInterface;
    /**
     * @brief Start value of the app UID range (UINT32_MAX means any UID, only valid on OUTPUT hook)
     * @since 26.1.0
     */
    uint32_t uidStart;
    /**
     * @brief End value of the app UID range (UINT32_MAX means any UID)
     * @since 26.1.0
     */
    uint32_t uidEnd;
    /**
     * @brief Source MAC address match (valid only when srcMacEnabled is non-zero, only valid on PREROUTING hook)
     * @since 26.1.0
     */
    uint8_t srcMac[6];
    /**
     * @brief Whether source MAC match is enabled (0 means disabled)
     * @since 26.1.0
     */
    uint8_t srcMacEnabled;
    /**
     * @brief TPROXY listening port (0 means SA auto-allocates)
     * @since 26.1.0
     */
    uint16_t tproxyLocalPort;
    /**
     * @brief TPROXY resource index (0 means SA auto-allocates; valid range is 1-255).
     * The raw fwmark is derived internally. Legacy raw fwmark values in the TPROXY mark
     * segment are also accepted for compatibility.
     * @since 26.1.0
     */
    uint32_t tproxyMark;
    /**
     * @brief TPROXY policy routing table index (0 means SA auto-allocates; valid range is 1-255).
     * The raw table ID is derived internally. Legacy raw table IDs (900-1155) are also
     * accepted for compatibility.
     * @since 26.1.0
     */
    uint32_t tproxyTableId;
} OH_TrafficFilter_UdpTproxyRule;

/**
 * @brief Traffic redirection rule.
 *
 * Defines a TCP traffic redirection rule to redirect matched traffic to the specified proxy server.
 *
 * Initialization rule:
 * Before calling {@link OH_TrafficFilter_AddRedirectRule}, the caller must clear this structure
 * to zero, for example by using memset, and then set {@link size} to the actual size of the
 * structure allocated by the caller, usually sizeof(OH_TrafficFilter_RedirectRule).
 *
 * ABI compatibility rule:
 * The library uses {@link size} to determine which fields can be safely read.
 * If {@link size} is smaller than the minimum size required by the current API, the function
 * returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}. If {@link size} is larger than the
 * size known by the library, the extra fields are ignored. Newly added fields in future
 * versions should remain zero-initialized when not used.
 *
 * Failure rule:
 * If {@link OH_TrafficFilter_AddRedirectRule} returns an error, the rule is not guaranteed
 * to be added or applied. The caller should check the return value before assuming that the
 * rule takes effect.
 *
 * @since 26.0.0
 */
typedef struct OH_TrafficFilter_RedirectRule {
    /**
     * @brief the actual size of the structure allocated by the caller.
     * @since 26.0.0
     */
    uint32_t size;
    /**
     * @brief Priority (smaller number means higher priority, same rule as packet filter)
     * @since 26.0.0
     */
    uint32_t priority;
    /**
     * @brief Hook point (only PREROUTING and OUTPUT are supported)
     * @since 26.0.0
     */
    OH_TrafficFilter_HookPoint hookPoint;
    /**
     * @brief Protocol (fixed to TCP=6)
     * @since 26.0.0
     */
    uint8_t protocol;
    /**
     * @brief Source IP match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_IPMatch srcIp;
    /**
     * @brief Source port match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_PortMatch srcPort;
    /**
     * @brief Destination IP match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_IPMatch dstIp;
    /**
     * @brief Destination port match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_PortMatch dstPort;
    /**
     * @brief Incoming interface match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_InterfaceMatch inInterface;
    /**
     * @brief Outgoing interface match condition
     * @since 26.0.0
     */
    OH_TrafficFilter_InterfaceMatch outInterface;
    /**
     * @brief Application UID range start (UINT32_MAX means any)
     * @since 26.0.0
     */
    uint32_t uidStart;
    /**
     * @brief Application UID range end (UINT32_MAX means any)
     * @since 26.0.0
     */
    uint32_t uidEnd;
    /**
     * @brief Proxy server IP address (supports IPv4 and IPv6)
     * @since 26.0.0
     */
    OH_TrafficFilter_IPAddress proxyIp;
    /**
     * @brief Proxy server port
     * @since 26.0.0
     */
    uint16_t proxyPort;
} OH_TrafficFilter_RedirectRule;

/**
 * @brief Capture session handle.
 * The handle is managed inside the library. The caller must not modify it, copy it to another
 * process, or release it on its own.
 * After {@link OH_TrafficFilter_DestroyCaptureSession} is called successfully, the handle
 * becomes invalid.
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_CaptureSession OH_TrafficFilter_CaptureSession;

/**
 * @brief Capture direction.
 * @since 26.1.0
 */
typedef enum OH_TrafficFilter_CaptureDirection {
    /**
     * @brief Capture both ingress and egress packets.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_CAPTURE_DIR_BOTH = 0,
    /**
     * @brief Capture ingress packets only.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_CAPTURE_DIR_INGRESS = 1,
    /**
     * @brief Capture egress packets only.
     * @since 26.1.0
     */
    OH_TRAFFICFILTER_CAPTURE_DIR_EGRESS = 2
} OH_TrafficFilter_CaptureDirection;

/**
 * @brief Capture session configuration.
 *
 * A capture session consists of one filter rule and an independent kernel ring buffer.
 * The filter rule and the ring buffer are created by the system when
 * {@link OH_TrafficFilter_CreateCaptureSession} is called; the ring buffer file descriptor is
 * held and consumed inside the library and is not provided to the caller.
 * Capture records are delivered to the caller through the callback registered by
 * {@link OH_TrafficFilter_RegisterCaptureCallback}. After capturing is started with
 * {@link OH_TrafficFilter_StartCapture}, the library consumer thread delivers them via the
 * callback.
 *
 * The filter conditions consist of UID, direction, protocol, source/destination IP (a single
 * IP), and source/destination port ranges. When {@link ifindex} is non-zero, only packets on
 * that interface are matched. Direction is matched by the system in the kernel, while the
 * other conditions are matched in the application process. Capturing can see all packets that
 * pass the kernel capture mount point, including packets blocked by the firewall or network
 * policies.
 * Source/destination IP supports only a single IPv4 or IPv6 address; 0.0.0.0 or :: means any
 * IP. When both source and destination IPs are concrete addresses, their address families
 * must be the same; otherwise the API returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
 * The ICMP/ICMPV6 protocols do not support port filtering. When configuring them, all port
 * fields must be 0, otherwise the API returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
 *
 * UID selection (capture scope):
 * - To capture all UIDs (full capture), set {@link uid} to UINT32_MAX.
 * - To capture the UID of a specific application, set {@link uid} to that UID.
 * Only single-UID filtering is supported; UID range filtering is not supported. Any other
 * value of {@link uid} matches only packets of that UID.
 *
 * Initialization rule:
 * Before calling {@link OH_TrafficFilter_CreateCaptureSession}, the caller must clear this
 * structure to zero (for example, by using memset) and then set {@link size} to the actual
 * size of the structure allocated by the caller, usually
 * sizeof(OH_TrafficFilter_CaptureConfig).
 *
 * ABI compatibility rule:
 * The library uses {@link size} to determine which fields can be safely read.
 * If {@link size} is smaller than the minimum size required by the current API, the function
 * returns {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
 * If {@link size} is larger than the size known by the library, the extra fields are ignored.
 * Newly added fields in future versions should remain zero-initialized when not used.
 *
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_CaptureConfig {
    /**
     * @brief The actual size of the structure allocated by the caller.
     * @since 26.1.0
     */
    uint32_t size;

    /**
     * @brief Application UID. Valid range: 0 to UINT32_MAX. UINT32_MAX means capturing all
     * UIDs (full capture); any other value means capturing only packets of that UID. UID
     * range filtering is not supported.
     * @since 26.1.0
     */
    uint32_t uid;

    /**
     * @brief Capture direction, see {@link OH_TrafficFilter_CaptureDirection}.
     * @since 26.1.0
     */
    uint8_t direction;

    /**
     * @brief Protocol to filter. 0 means any protocol.
     * The value must be one of OH_TRAFFICFILTER_PROTO_ANY / OH_TRAFFICFILTER_PROTO_TCP /
     * OH_TRAFFICFILTER_PROTO_UDP / OH_TRAFFICFILTER_PROTO_ICMP /
     * OH_TRAFFICFILTER_PROTO_ICMPV6.
     * Port filtering takes effect when the protocol is TCP/UDP; when the protocol is ANY,
     * port filtering applies only to TCP/UDP packets; when the protocol is ICMP/ICMPV6, all
     * four port fields must be 0, otherwise the API returns
     * {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
     * @since 26.1.0
     */
    uint8_t protocol;

    /**
     * @brief Maximum captured bytes per packet (snaplen).
     * 0 means no truncation (upper bound 65535). A
     * larger value increases the kernel copy overhead and the ring buffer pressure.
     * @since 26.1.0
     */
    uint16_t snaplen;

    /**
     * @brief Whether to prepend a 16-byte PCAP record header before
     * {@link OH_TrafficFilter_CaptureRecord#data} of each captured record. 0 means not to
     * prepend; non-zero means to prepend (any non-zero value is equivalent; the data layout
     * is a 16-byte header followed by the raw IP packet, so the data can be written directly
     * to a pcap file). The record header is generated by the library on the consumer side and
     * does not change the kernel record format; it cannot be modified after the session is
     * created. The library generates only the per-record 16-byte header; the 24-byte global
     * header of a pcap file must be generated by the caller.
     * @since 26.1.0
     */
    uint8_t pcapHeader;

    /**
     * @brief Source IP match condition, matching a single IP only.
     * {@link OH_TrafficFilter_IPAddress#family} specifies IPv4 or IPv6; if it is not set, the
     * address is treated as IPv4. 0.0.0.0 or :: means any IP.
     * When both srcIp and dstIp are concrete addresses (not wildcard addresses), their
     * address families must be the same; otherwise the API returns
     * {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
     * @since 26.1.0
     */
    OH_TrafficFilter_IPAddress srcIp;

    /**
     * @brief Destination IP match condition, with the same semantics as {@link srcIp}.
     * @since 26.1.0
     */
    OH_TrafficFilter_IPAddress dstIp;

    /**
     * @brief Start value of the source port range. When both the start and end values are 0,
     * any port is matched; when the end value is 0 and the start value is non-zero, a single
     * port is matched.
     * @since 26.1.0
     */
    uint16_t srcPortStart;

    /**
     * @brief End value of the source port range (inclusive). For the semantics, see
     * {@link srcPortStart}.
     * @since 26.1.0
     */
    uint16_t srcPortEnd;

    /**
     * @brief Start value of the destination port range. For the semantics, see
     * {@link srcPortStart}.
     * @since 26.1.0
     */
    uint16_t dstPortStart;

    /**
     * @brief End value of the destination port range (inclusive). For the semantics, see
     * {@link srcPortStart}.
     * @since 26.1.0
     */
    uint16_t dstPortEnd;

    /**
     * @brief Interface index match condition (compared with the interface index of the
     * captured record).
     * 0 means any interface; when non-zero, only packets on that interface are matched. The
     * valid range is 0 to 65535. Values greater than 65535 make the API return
     * {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
     * @since 26.1.0
     */
    uint32_t ifindex;
} OH_TrafficFilter_CaptureConfig;

/**
 * @brief Captured record.
 *
 * One record corresponds to one captured packet (or its truncated part). The library uses an
 * internal transport header to store filter metadata such as UID and direction, followed by
 * the raw IP data; the library strips the internal header and delivers the record through
 * this structure.
 * When {@link OH_TrafficFilter_CaptureConfig#pcapHeader} is non-zero, {@link data} points to
 * a 16-byte PCAP record header followed by {@link inclLen} bytes of the raw IP packet; when
 * it is 0, {@link data} points directly to the raw IP packet.
 * @since 26.1.0
 */
typedef struct OH_TrafficFilter_CaptureRecord {
    /**
     * @brief Second part of the timestamp (actual time, aligned when the session is created).
     * @since 26.1.0
     */
    uint32_t tsSec;
    /**
     * @brief Microsecond part of the timestamp.
     * @since 26.1.0
     */
    uint32_t tsUsec;
    /**
     * @brief Captured length (after snaplen truncation), in bytes.
     * @since 26.1.0
     */
    uint32_t inclLen;
    /**
     * @brief Original packet length (before snaplen truncation), in bytes.
     * @since 26.1.0
     */
    uint32_t origLen;
    /**
     * @brief Pointer to the captured data. The layout is determined by
     * {@link OH_TrafficFilter_CaptureConfig#pcapHeader}: when it is non-zero, the data starts
     * with a 16-byte PCAP record header (ts_sec/ts_usec/incl_len/orig_len, little-endian)
     * followed by the raw IP packet; when it is 0, the data is the raw IP packet directly.
     * Valid only during the callback invocation.
     * @since 26.1.0
     */
    const uint8_t* data;
} OH_TrafficFilter_CaptureRecord;

/**
 * @brief Callback triggered for each captured record.
 *
 * @param record [in] Captured record. Valid only during the current invocation.
 * @param userData [in] User data, which is the value passed in when registering with
 * {@link OH_TrafficFilter_RegisterCaptureCallback}.
 * @since 26.1.0
 */
typedef void (*OH_TrafficFilter_CaptureCallback)(
    const OH_TrafficFilter_CaptureRecord* record,
    void* userData
);

#ifdef __cplusplus
}
#endif

#endif /* NET_TRAFFICFILTER_TYPE_H */
/** @} */
