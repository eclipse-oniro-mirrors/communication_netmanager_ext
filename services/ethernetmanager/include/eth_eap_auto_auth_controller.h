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

#ifndef ETH_EAP_AUTO_AUTH_CONTROLLER_H
#define ETH_EAP_AUTO_AUTH_CONTROLLER_H

#include <atomic>
#include <cstdint>
#include <mutex>
#include "eth_eap_config.h"

namespace OHOS {
namespace NetManagerStandard {

class EthEapAutoAuthController {
public:
    static EthEapAutoAuthController &GetInstance();

    void OnTriggerAutoAuth();
    void OnManualConnect();
    void OnLinkUp(const std::string &ifName);
    void OnLinkDown(const std::string &ifName);
    void OnBootCompleted();
    void OnEnterpriseAppOccupied();
    void OnEnterpriseAppReleased();
    bool OnAuthSuccess();
    void OnAuthFailed(const std::string &reason);

    bool IsEnterpriseOccupied() const;
    void StopAutoAuth();
    void OnUserPaused();
    void OnUserResumed();
    bool IsUserPaused() const;
    bool IsLinkUp() const;

private:
    EthEapAutoAuthController() = default;
    ~EthEapAutoAuthController() = default;
    void TryStartAuth(bool manual);
    void ScheduleRetry(const std::string &reason);
    void DoAuthenticate(bool manual);
    void ScheduleAuthTimeoutCheck(uint32_t generation);
    void OnAuthTimeout();
    /** 企业会话链路恢复：不重认证，直接重建 supplicant 会话 */
    void TriggerEnterpriseRebuild(const std::string &ifName);
    /** 重建尝试的判定结果 */
    enum class RebuildResult {
        kStarted,          // 已发起本轮重建（STATE_AUTHENTICATING 已置位）
        kSkipPrecondition, // 前置不满足或本轮已重建过：调用方应收敛
        kSkipRateLimited,  // 触及限流窗口：本轮什么都没做，调用方不要上报失败
    };
    /**
     * 异步重建 supplicant 会话（停止内嵌 wpa 后在当前 netdev 上重新建链）。
     * 只在真正发起时才置 STATE_AUTHENTICATING，避免中间态立刻被 FAILED 覆盖（订阅者可见的状态抖动）。
     */
    RebuildResult RebuildSupplicantSession(uint32_t generation, const std::string &ifName,
        const std::string &reason);
    /** 重建限流：同一时间窗内最多允许 MAX_REBUILD_PER_WINDOW 次重建（仅作用于拔插重建链路） */
    bool AcquireRebuildSlot();
    /** 统一收敛：清本轮标志（enterpriseRound_/authenticating_/manualRound_）并落 FAILED(reason) */
    void ConvergeRoundToFailed(const std::string &reason);
    /** 802.1X 是否仍由用户开启：非企业占用会话重建前必须校验，避免用缓存凭据复活已关闭的认证 */
    bool IsEthEapEnabledByConfig();
    std::string GetCurrentIfName();

    /*
     * 轮次标志不变量表（唯一权威出处；新增入口必须先在本表登记，勿只改 .cpp 局部注释）
     * 标志                  OnLinkUp   OnLinkDown  OnAuthTimeout       TriggerRebuild      RebuildSupplicantSession
     * authenticating_       不动       清          重建时置/收敛清     CAS置true/收敛清    不动（只读）
     * enterpriseRound_      不动       清          重建时置/收敛清     置true/收敛清       不动
     * sessionRebuildTried_  不动       清          不动                清false             提交点置true
     * rebuildWindowStartMs_ 不动       不动        不动                不动                重置（窗口过期时）
     * rebuildCountInWindow_ 不动       不动        不动                不动                递增（未超限时）
     * manualRound_          不动       清          收敛时清            不动                不动
     * userPaused_           不动       不动        不动                不动                不动
     * 其余入口：
     *  OnAuthSuccess：清 authenticating_ / enterpriseRound_ / manualRound_
     *  OnAuthFailed：同上（enterpriseRound_ 用 exchange 取本轮值）
     *  StopAutoAuth / OnEnterpriseAppReleased：清 authenticating_ / enterpriseRound_ /
     *      sessionRebuildTried_ / manualRound_
     *  DoAuthenticate：置 authenticating_、清 sessionRebuildTried_、置 manualRound_
     *  ScheduleRetry：置 authenticating_、清 sessionRebuildTried_
     *  OnUserPaused 置 userPaused_；OnUserResumed / OnEnterpriseAppOccupied 清 userPaused_
     *  OnEnterpriseAppOccupied / OnEnterpriseAppReleased 分别置 / 清 enterpriseOccupied_
     */
    std::mutex mutex_;
    std::atomic<bool> enterpriseOccupied_{false};
    std::atomic<bool> userPaused_{false};
    std::atomic<bool> authenticating_{false};
    std::atomic<bool> manualRound_{false};
    // 企业会话认证轮次：接受其成功事件以刷新 DHCP
    std::atomic<bool> enterpriseRound_{false};
    std::atomic<uint32_t> authGeneration_{0};
    // 本轮是否已尝试重建 supplicant 会话（避免超时路径重复重建）
    std::atomic<bool> sessionRebuildTried_{false};
    // 重建限流窗口（仅拔插重建链路使用）：窗口起点（steady_clock 毫秒）与窗口内已重建次数
    std::atomic<int64_t> rebuildWindowStartMs_{0};
    std::atomic<int32_t> rebuildCountInWindow_{0};
    // 限流专用锁：窗口判定与计数更新必须在同一临界区内完成（两个独立原子做"读-判-改"会超发配额）
    std::mutex rebuildLimitMutex_;
    std::atomic<bool> linkUp_{true};
    std::mutex hdiSessionMutex_;
    std::string ifName_;
};

} // namespace NetManagerStandard
} // namespace OHOS
#endif // ETH_EAP_AUTO_AUTH_CONTROLLER_H
