/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#ifndef NETTRAFFICFILTER_REDIRECTOR_CONTEXT_H
#define NETTRAFFICFILTER_REDIRECTOR_CONTEXT_H

#include <cstdint>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "ffrt.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {

/**
 * TPROXY 监听资源，与 redirector 同生命周期，字段定义见设计说明书 §6.1。
 * family 保存内核族（AF_INET / AF_INET6），不是内部枚举 TrafficFilterIPFamily。
 */
struct TproxyResource {
    int32_t tproxyId = -1;   // base 监听 socket 资源表键（按族单建）
    int32_t tproxyFd = -1;   // 缓存的监听 fd（SA 持有）
    uint16_t proxyPort = 0;  // 监听端口（ext 分配器分配）
    uint8_t family = 0;      // AF_INET / AF_INET6（首条 UDP 规则声明）
    uint32_t tproxyMark = 0; // fwmark
    uint32_t tableId = 0;    // 策略路由表 ID
    uint64_t backendGeneration = 0; // 创建 socket 时的 SA 1158 服务代次
    bool recoveryNeeded = false;    // 数据面待重建；旧代次 tproxyId 禁止再用于 Close
    bool valid = false;
};

class NetTrafficFilterRedirectorContext {
public:
    NetTrafficFilterRedirectorContext(const std::string& redirectorId, const std::string& bundleName,
        uint32_t groupId, uint32_t priority);
    ~NetTrafficFilterRedirectorContext();

    int32_t AddRuleWithPriority(const TrafficFilterRedirectRule& rule);
    int32_t ClearRules();
    std::vector<TrafficFilterRedirectRule> GetRules() const;
    std::vector<TrafficFilterRedirectRule> GetSortedRules() const;
    bool HasRules() const;
    std::set<TrafficFilterHookPoint> GetUsedHookPoints() const;
    int32_t RestoreRules(const std::vector<TrafficFilterRedirectRule>& rules);

    std::string GetRedirectorId() const { return redirectorId_; }
    std::string GetBundleName() const { return bundleName_; }
    uint32_t GetGroupId() const { return groupId_; }
    uint32_t GetPriority() const { return priority_; }
    bool IsPaused() const { return isPaused_; }
    void SetPaused(bool paused) { isPaused_ = paused; }
    int32_t GetCallingUid() const { return callingUid_; }
    int32_t GetCallingPid() const { return callingPid_; }
    void SetCallingInfo(int32_t uid, int32_t pid)
    {
        callingUid_ = uid;
        callingPid_ = pid;
    }
    const TproxyResource& GetTproxyResource() const { return tproxyResource_; }
    TproxyResource& GetTproxyResource() { return tproxyResource_; }
    /**
     * redirector 级规则/资源操作互斥锁。
     * 锁纪律（udp.md §7.6）：manager.mutex_ 只保护 redirectors_ 表读写；
     * 本锁保护单个 redirector 的资源状态与规则下发，iptables/ip/Binder
     * 等 I/O 在本锁内执行，不持 manager.mutex_，避免阻塞其他 redirector。
     * 锁序约定：禁止「持有 manager.mutex_ 时再取本锁」；允许反方向
     * （持本锁后短暂取 manager.mutex_ 做查表校验），全局不存在前一种
     * 嵌套路径，故无 ABBA 死锁。
     */
    ffrt::mutex& GetRuleMutex() { return ruleMutex_; }

private:
    std::string redirectorId_;
    std::string bundleName_;
    uint32_t groupId_;
    uint32_t priority_;
    std::vector<TrafficFilterRedirectRule> rules_;
    mutable std::mutex mutex_;
    bool isPaused_;
    int32_t callingUid_;
    int32_t callingPid_;
    TproxyResource tproxyResource_;
    ffrt::mutex ruleMutex_;
};

} // namespace NetManagerStandard
} // namespace OHOS

#endif // NETTRAFFICFILTER_REDIRECTOR_CONTEXT_H
