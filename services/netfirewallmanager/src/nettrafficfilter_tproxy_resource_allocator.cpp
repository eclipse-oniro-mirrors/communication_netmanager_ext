/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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
 * @file nettrafficfilter_tproxy_resource_allocator.cpp
 * @brief TPROXY 三资源（mark / tableId / localPort）分配器实现
 *
 * 【真实落点】foundation/communication/netmanager_ext/
 *             services/netfirewallmanager/src/nettrafficfilter_tproxy_resource_allocator.cpp
 */

#include "nettrafficfilter_tproxy_resource_allocator.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {

namespace {
constexpr int32_t INVALID_PORT = 0;
} // namespace

TproxyResourceAllocator &TproxyResourceAllocator::GetInstance()
{
    static TproxyResourceAllocator instance;
    return instance;
}

uint32_t TproxyResourceAllocator::AcquireMarkLocked()
{
    // (i+1)<<21：+1 避免 0 值与"未分配"混淆；不得写成 MARK_BASE + (i+1)<<21（会双偏移）
    for (uint32_t i = 0; i < MARK_MAX_COUNT; i++) {
        uint32_t word = i / BITMAP_WORD_BITS;
        uint32_t bit = i % BITMAP_WORD_BITS;
        if ((markBitmap_[word] & (1U << bit)) == 0) {
            markBitmap_[word] |= (1U << bit);
            return (i + 1) << MARK_BIT_SHIFT;
        }
    }
    return 0;
}

uint32_t TproxyResourceAllocator::AcquireSpecifiedMarkLocked(uint32_t mark)
{
    // 应用指定值必须落在 bit21-28 段且未被占用；越段值直接拒绝（防占用系统 fwmark 位）
    if ((mark & ~MARK_MASK) != 0 || (mark >> MARK_BIT_SHIFT) == 0) {
        return 0;
    }
    uint32_t idx = (mark >> MARK_BIT_SHIFT) - 1;
    if (idx >= MARK_MAX_COUNT) {
        return 0;
    }
    if ((markBitmap_[idx / BITMAP_WORD_BITS] & (1U << (idx % BITMAP_WORD_BITS))) != 0) {
        return 0;  // 已被占用，拒绝半套复用
    }
    markBitmap_[idx / BITMAP_WORD_BITS] |= (1U << (idx % BITMAP_WORD_BITS));
    return mark;
}

void TproxyResourceAllocator::ReleaseMarkLocked(uint32_t mark)
{
    // mark=0 或掩码外值（如越界的 0x20000000）直接忽略，防 (mark>>21)-1 下溢成 UINT32_MAX
    if (mark == 0 || (mark & ~MARK_MASK) != 0) {
        return;
    }
    uint32_t idx = (mark >> MARK_BIT_SHIFT) - 1;
    if (idx < MARK_MAX_COUNT) {
        markBitmap_[idx / BITMAP_WORD_BITS] &= ~(1U << (idx % BITMAP_WORD_BITS));
    }
}

uint32_t TproxyResourceAllocator::AcquireTableIdLocked()
{
    for (uint32_t i = 0; i < TABLE_ID_MAX_COUNT; i++) {
        uint32_t word = i / BITMAP_WORD_BITS;
        uint32_t bit = i % BITMAP_WORD_BITS;
        if ((tableIdBitmap_[word] & (1U << bit)) == 0) {
            tableIdBitmap_[word] |= (1U << bit);
            return TABLE_ID_BASE + i;
        }
    }
    return 0;
}

uint32_t TproxyResourceAllocator::AcquireSpecifiedTableIdLocked(uint32_t tableId)
{
    // 应用指定值必须落在 900+idx 段且未被占用；越段值直接拒绝（防撞系统表 0/253/254/255/32766）
    if (tableId < TABLE_ID_BASE || tableId >= TABLE_ID_BASE + TABLE_ID_MAX_COUNT) {
        return 0;
    }
    uint32_t idx = tableId - TABLE_ID_BASE;
    if ((tableIdBitmap_[idx / BITMAP_WORD_BITS] & (1U << (idx % BITMAP_WORD_BITS))) != 0) {
        return 0;  // 已被占用，拒绝半套复用
    }
    tableIdBitmap_[idx / BITMAP_WORD_BITS] |= (1U << (idx % BITMAP_WORD_BITS));
    return tableId;
}

void TproxyResourceAllocator::ReleaseTableIdLocked(uint32_t tableId)
{
    if (tableId < TABLE_ID_BASE || tableId >= TABLE_ID_BASE + TABLE_ID_MAX_COUNT) {
        return;  // 幂等：非法/未分配的 id 直接忽略
    }
    uint32_t idx = tableId - TABLE_ID_BASE;
    tableIdBitmap_[idx / BITMAP_WORD_BITS] &= ~(1U << (idx % BITMAP_WORD_BITS));
}

/**
 * bind 试探探测可用端口（udp.md §4.3 原文：SA 侧 bind 试探探测可用端口）。
 *
 * 做法：建一个普通 UDP socket（>1024 端口无需特权）→ bind(0) 由内核挑空闲端口
 * → getsockname 读回真实端口 → close 探针。端口可用性由内核分配保证，
 * 与设备 ip_local_port_range 自然兼容，无需硬编码端口段。
 *
 * 探针不持 mutex_（无共享状态，且 §7.6 要求 I/O 不在锁内）。
 */
bool TproxyResourceAllocator::IsPreferredMarkValid(uint32_t mark)
{
    if (mark == 0) {
        return true;
    }
    return (mark & ~MARK_MASK) == 0 && (mark >> MARK_BIT_SHIFT) != 0 && ((mark >> MARK_BIT_SHIFT) - 1) < MARK_MAX_COUNT;
}

bool TproxyResourceAllocator::IsPreferredTableIdValid(uint32_t tableId)
{
    if (tableId == 0) {
        return true;
    }
    return tableId >= TABLE_ID_BASE && tableId < TABLE_ID_BASE + TABLE_ID_MAX_COUNT;
}

bool TproxyResourceAllocator::NormalizeRequestedIds(uint32_t &mark, uint32_t &tableId)
{
    if (mark != 0) {
        if (mark <= MARK_MAX_COUNT) {
            mark <<= MARK_BIT_SHIFT;
        } else if ((mark & ~MARK_MASK) != 0) {
            return false;
        }
    }
    if (tableId != 0) {
        constexpr uint32_t maxIndex = TABLE_ID_MAX_COUNT - 1;
        if (tableId <= maxIndex) {
            tableId = TABLE_ID_BASE + tableId - 1;
        } else if (tableId < TABLE_ID_BASE || tableId >= TABLE_ID_BASE + TABLE_ID_MAX_COUNT) {
            return false;
        }
    }
    return true;
}

uint16_t TproxyResourceAllocator::ProbeFreePort(uint8_t family)
{
    int32_t saFamily = (family == AF_INET6) ? AF_INET6 : AF_INET;
    int32_t probeFd = socket(saFamily, SOCK_DGRAM, 0);
    if (probeFd < 0) {
        NETMGR_EXT_LOG_E("ProbeFreePort: socket(family=%{public}d) failed", saFamily);
        return static_cast<uint16_t>(INVALID_PORT);
    }

    uint16_t port = static_cast<uint16_t>(INVALID_PORT);
    int32_t ret = -1;
    if (saFamily == AF_INET) {
        struct sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = 0;
        ret = bind(probeFd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));
        if (ret == 0) {
            struct sockaddr_in got = {};
            socklen_t len = sizeof(got);
            if (getsockname(probeFd, reinterpret_cast<struct sockaddr *>(&got), &len) == 0) {
                port = ntohs(got.sin_port);
            }
        }
    } else {
        struct sockaddr_in6 addr6 = {};
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_any;
        addr6.sin6_port = 0;
        ret = bind(probeFd, reinterpret_cast<struct sockaddr *>(&addr6), sizeof(addr6));
        if (ret == 0) {
            struct sockaddr_in6 got6 = {};
            socklen_t len = sizeof(got6);
            if (getsockname(probeFd, reinterpret_cast<struct sockaddr *>(&got6), &len) == 0) {
                port = ntohs(got6.sin6_port);
            }
        }
    }
    close(probeFd);
    if (port == INVALID_PORT) {
        NETMGR_EXT_LOG_E("ProbeFreePort: bind/getsockname failed, family=%{public}d ret=%{public}d",
                         saFamily, ret);
    }
    return port;
}

bool TproxyResourceAllocator::Acquire(TproxyResourceRes &res, uint8_t family, uint32_t preferredMark,
    uint32_t preferredTableId, uint16_t preferredPort)
{
    // 锁外先做 bind 试探（本地 syscall，不持锁，避免拉长临界区；§7.6）。
    // 应用显式指定端口时直接采用（udp.md §5.2：非 0 即指定），可用性交 base 严格 bind 判定。
    uint16_t port = (preferredPort != 0) ? preferredPort : ProbeFreePort(family);
    if (port == 0) {
        return false;
    }

    std::lock_guard<ffrt::mutex> lock(mutex_);
    uint32_t mark = (preferredMark != 0) ? AcquireSpecifiedMarkLocked(preferredMark) :
        AcquireMarkLocked();
    if (mark == 0) {
        return false;
    }
    uint32_t tableId = (preferredTableId != 0) ? AcquireSpecifiedTableIdLocked(preferredTableId) :
        AcquireTableIdLocked();
    if (tableId == 0) {
        ReleaseMarkLocked(mark);
        return false;
    }
    res.mark = mark;
    res.tableId = tableId;
    res.localPort = port;
    return true;
}

void TproxyResourceAllocator::Release(const TproxyResourceRes &res)
{
    // localPort 由 bind 试探得来、无位图记录，无需归还
    std::lock_guard<ffrt::mutex> lock(mutex_);
    ReleaseTableIdLocked(res.tableId);
    ReleaseMarkLocked(res.mark);
}

} // namespace NetManagerStandard
} // namespace OHOS
