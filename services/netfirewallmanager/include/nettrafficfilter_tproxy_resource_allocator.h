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
 * @file nettrafficfilter_tproxy_resource_allocator.h
 * @brief TPROXY 资源分配器（ext SA 8300 侧）—— 需求③标记/策略路由资源管理
 *
 * 【真实落点】foundation/communication/netmanager_ext/
 *             services/netfirewallmanager/include/nettrafficfilter_tproxy_resource_allocator.h
 *
 * 职责（udp.md §4.3 / :417 / :659）：统一分配与回收 mark / tableId / localPort
 * 三种资源：
 *   - mark：bit21-28 段（(i+1)<<21）位图分配（避开 OH fwmark 的 netId 低 16 位与权限位）；
 *   - tableId：900 + idx 位图分配（避开系统表 0/253/254/255/32766）；
 *   - localPort：SA 侧 bind 试探探测可用端口（udp.md §4.3 原文口径），
 *     socket + bind(0.0.0.0:0) 由内核挑空闲端口，getsockname 读回后 close 探针，
 *     再把端口交给 base 侧 TproxySocketOpen 建立透明 socket。
 *
 * localPort 的竞态说明：探针 close 与 base 真正 bind 之间存在窗口，端口可能被抢；
 * base bind 失败返回 NETMANAGER_ERR_TPROXY_PORT_BIND，调用方重新 bind 试探换号重试，
 * 重试用尽仍失败则拒绝（udp.md §10.4「端口按 bind 试探，耗尽即拒绝」）。
 *
 * 并发：单例 + 单把 mutex_；锁内只做位图算术，bind 试探在锁外执行
 * （udp.md §7.6：跨内核的 I/O 不持锁）。
 */

#ifndef NETTRAFFICFILTER_TPROXY_RESOURCE_ALLOCATOR_H
#define NETTRAFFICFILTER_TPROXY_RESOURCE_ALLOCATOR_H

#include <cstdint>
#include <mutex>
#include "ffrt.h"

namespace OHOS {
namespace NetManagerStandard {

/** 一次申请拿到的三项资源（0 表示未分配）。
 *  resourceFamily / tproxyId / tproxyFd 由 EnsureTproxyResource 在后续阶段写入，
 *  便于 OpenTproxySocketWithRetry / RollbackTproxyAllocation / CommitTproxyResource
 *  共享上下文而不必层层透传参数。 */
struct TproxyResourceRes {
    uint32_t mark = 0;
    uint32_t tableId = 0;
    uint16_t localPort = 0;   /* bind 试探探测到的可用端口 */
    uint8_t family = 0;       /* 规则族（AF_INET / AF_INET6），由调用方在 OpenTproxySocketWithRetry 前设置 */
    int32_t tproxyId = -1;    /* base 侧 TproxySocketOpen 返回的 id */
    int32_t tproxyFd = -1;    /* base 侧 TproxySocketOpen 返回的监听 fd */
    uint64_t backendGeneration = 0; /* Open 前捕获的 SA 1158 代次，用于失败回滚防重号误关 */
};

class TproxyResourceAllocator {
public:
    static TproxyResourceAllocator &GetInstance();

    /**
     * 一次性分配 mark + tableId + localPort（udp.md §3.2 / §4.3 "Acquire()"）。
     * mark/tableId 走位图，localPort 走 bind 试探；任一失败则回滚已分配项并返回 false。
     * 应用可在规则扩展段显式指定三项（udp.md §5.2：0=自动分配）：
     *   - preferredMark 非 0：必须落在 bit21-28 段且未被占用，否则失败；
     *   - preferredTableId 非 0：必须落在 900+idx 且未被占用，否则失败；
     *   - preferredPort 非 0：直接采用（可用性由 base 侧严格 bind 判定），跳过 bind 试探。
     * @param family 规则族（AF_INET / AF_INET6），决定探针 socket 族
     */
    bool Acquire(TproxyResourceRes &res, uint8_t family, uint32_t preferredMark = 0,
        uint32_t preferredTableId = 0, uint16_t preferredPort = 0);

    /** 一次性回收 mark + tableId（幂等：值为 0 或越界的项直接忽略） */
    void Release(const TproxyResourceRes &res);

    /**
     * bind 试探探测一个可用端口（udp.md §4.3「SA 侧 bind 试探探测可用端口」）。
     * 内部 socket + bind(0) + getsockname + close，不持 mutex_。
     * @param family 规则族（AF_INET / AF_INET6）
     * @return 成功返回探测到的端口；失败返回 0
     */
    uint16_t ProbeFreePort(uint8_t family);

    /** 应用显式指定的 mark 是否落在 bit21-28 段内（0 表示自动分配，视为有效） */
    static bool IsPreferredMarkValid(uint32_t mark);
    /** 应用显式指定的 tableId 是否落在 900+idx 段内（0 表示自动分配，视为有效） */
    static bool IsPreferredTableIdValid(uint32_t tableId);

    /**
     * 将对外逻辑编号（0=自动分配、1~255）归一化为内部原始 mark/tableId。
     * 兼容旧版原始值：mark 仅允许 bit21-28，tableId 允许 900~1155。
     * @return false 表示取值非法
     */
    static bool NormalizeRequestedIds(uint32_t &mark, uint32_t &tableId);

private:
    TproxyResourceAllocator() = default;
    ~TproxyResourceAllocator() = default;
    TproxyResourceAllocator(const TproxyResourceAllocator &) = delete;
    TproxyResourceAllocator &operator=(const TproxyResourceAllocator &) = delete;

    uint32_t AcquireMarkLocked();
    uint32_t AcquireSpecifiedMarkLocked(uint32_t mark);
    void ReleaseMarkLocked(uint32_t mark);
    uint32_t AcquireTableIdLocked();
    uint32_t AcquireSpecifiedTableIdLocked(uint32_t tableId);
    void ReleaseTableIdLocked(uint32_t tableId);

    ffrt::mutex mutex_;

    // mark：bit21-28，mark=0 保留（表示未打标），可用 255 档
    static constexpr uint32_t MARK_MASK = 0x1FE00000;
    static constexpr uint32_t MARK_MAX_COUNT = 255;
    // tableId：900 + idx，256 档
    static constexpr uint32_t TABLE_ID_BASE = 900;
    static constexpr uint32_t TABLE_ID_MAX_COUNT = 256;
    // 位图按 32 位字管理：idx / BITMAP_WORD_BITS 定位字，idx % BITMAP_WORD_BITS 定位位
    static constexpr uint32_t BITMAP_WORD_BITS = 32;
    // mark 有效段起始位（bit21-28）
    static constexpr uint32_t MARK_BIT_SHIFT = 21;

    uint32_t markBitmap_[(MARK_MAX_COUNT + BITMAP_WORD_BITS - 1) / BITMAP_WORD_BITS] = {0};
    uint32_t tableIdBitmap_[TABLE_ID_MAX_COUNT / BITMAP_WORD_BITS] = {0};
};

} // namespace NetManagerStandard
} // namespace OHOS

#endif // NETTRAFFICFILTER_TPROXY_RESOURCE_ALLOCATOR_H
