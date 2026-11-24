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

#include <gtest/gtest.h>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "eth_eap_auto_auth_controller.h"
#include "eth_eap_config_store.h"
#include "eth_eap_state_manager.h"
#include "net_manager_constants.h"
#ifdef NET_EXTENSIBLE_AUTHENTICATION
#include "net_eap_handler.h"
#endif

namespace OHOS {
namespace NetManagerStandard {

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE

namespace {
constexpr int32_t CONTROLLER_TEST_MAX_RETRY = 3;
} // namespace

#ifdef NET_EXTENSIBLE_AUTHENTICATION
namespace {
// HDI 假桩：布局与生成代码 EthernetProxy 前缀 {impl, remote} 一致，
// remote 置空时 IEthernetReleaseInstance 回收为空操作，可用 free 安全释放
struct ControllerEthernetHdiFake {
    struct IEthernet impl;
    struct HdfRemoteService *remote;
};

std::atomic<bool> g_ctrlFakeStopBlock = false;

int32_t CtrlFakeUnregisterEapEventCallback(struct IEthernet *self, struct IEthernetCallback *cbFunc,
                                           const char *ifName)
{
    return HDF_SUCCESS;
}

int32_t CtrlFakeStopEap(struct IEthernet *self, const char *ifName)
{
    // 模拟 ethernet_host 卡死时 hdicall 挂起；上限 30s 防止用例异常时线程悬挂
    for (int32_t waited = 0; g_ctrlFakeStopBlock.load() && waited < 30000; waited += 10) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return HDF_FAILURE;
}

ControllerEthernetHdiFake *CreateCtrlEthernetHdiFake()
{
    auto *fake = static_cast<ControllerEthernetHdiFake *>(malloc(sizeof(ControllerEthernetHdiFake)));
    if (fake == nullptr) {
        return nullptr;
    }
    memset(&fake->impl, 0, sizeof(fake->impl));
    fake->impl.UnregisterEapEventCallback = CtrlFakeUnregisterEapEventCallback;
    fake->impl.StopEap = CtrlFakeStopEap;
    fake->remote = nullptr;
    return fake;
}
} // namespace
#endif // NET_EXTENSIBLE_AUTHENTICATION

using namespace testing::ext;

class EthEapAutoAuthControllerTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        ResetEnvironment();
    }
    void TearDown() override
    {
        ResetEnvironment();
    }

    static void ResetEnvironment()
    {
        auto &controller = EthEapAutoAuthController::GetInstance();
        controller.OnEnterpriseAppReleased();
        controller.OnUserResumed();
        controller.StopAutoAuth();
        controller.authenticating_.store(false);
        controller.manualRound_.store(false);
        controller.linkUp_.store(true);
        // 复位重建限流窗口：限流状态是单例静态成员，避免用例间互相污染
        controller.rebuildWindowStartMs_.store(0);
        controller.rebuildCountInWindow_.store(0);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
        // 复位参数缓存，避免上一条用例的"会话已建立"状态泄漏到后续用例
        NetEapHandler::GetInstance().hasEthEapProfile_ = false;
#endif
        EthEapConfigStore::GetInstance().DeleteConfig();
        auto &mgr = EthEapStateManager::GetInstance();
        mgr.SetRetryCount(0);
        mgr.SetState(EthEapState::STATE_IDLE, "");
    }

    static EthEapConfig MakeEnabledConfig(bool autoAuth)
    {
        EthEapConfig config;
        config.profile.eapMethod = EapMethod::EAP_PEAP;
        config.profile.identity = "controller-dt";
        config.profile.password.assign("ControllerPass@123");
        config.enabled = true;
        config.autoAuth = autoAuth;
        return config;
    }

    /** 轮询等待状态离开指定状态（认证线程为异步执行） */
    static bool WaitForStateLeave(EthEapState from, int32_t timeoutMs)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline) {
            if (EthEapStateManager::GetInstance().GetState() != from) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return EthEapStateManager::GetInstance().GetState() != from;
    }

    /** 轮询等待到达指定状态 */
    static bool WaitForState(EthEapState to, int32_t timeoutMs)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline) {
            if (EthEapStateManager::GetInstance().GetState() == to) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return EthEapStateManager::GetInstance().GetState() == to;
    }
};

/**
 * @tc.name  : EnterpriseOccupiedFlagTest001
 * @tc.number: EthEapAutoAuthControllerTest_001
 * @tc.desc  : 企业应用占用/释放标志翻转
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseOccupiedFlagTest001, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    EXPECT_FALSE(controller.IsEnterpriseOccupied());
    controller.OnEnterpriseAppOccupied();
    EXPECT_TRUE(controller.IsEnterpriseOccupied());
    controller.OnEnterpriseAppReleased();
    EXPECT_FALSE(controller.IsEnterpriseOccupied());
}

/**
 * @tc.name  : UserPausedFlagTest002
 * @tc.number: EthEapAutoAuthControllerTest_002
 * @tc.desc  : 用户断连暂停/恢复标志翻转
 */
HWTEST_F(EthEapAutoAuthControllerTest, UserPausedFlagTest002, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    EXPECT_FALSE(controller.IsUserPaused());
    controller.OnUserPaused();
    EXPECT_TRUE(controller.IsUserPaused());
    controller.OnUserResumed();
    EXPECT_FALSE(controller.IsUserPaused());
}

/**
 * @tc.name  : AutoAuthSkipNoConfigTest003
 * @tc.number: EthEapAutoAuthControllerTest_003
 * @tc.desc  : 无已保存配置时自动触发不发起认证（状态保持 IDLE）
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipNoConfigTest003, TestSize.Level1)
{
    ASSERT_FALSE(EthEapConfigStore::GetInstance().HasConfig());
    EthEapAutoAuthController::GetInstance().OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AutoAuthSkipDisabledTest004
 * @tc.number: EthEapAutoAuthControllerTest_004
 * @tc.desc  : 配置存在但功能未启用（enabled=false）时自动触发跳过
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipDisabledTest004, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    config.enabled = false;
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    EthEapAutoAuthController::GetInstance().OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AutoAuthSkipAutoAuthDisabledTest005
 * @tc.number: EthEapAutoAuthControllerTest_005
 * @tc.desc  : autoAuth=false 时自动触发跳过，手动连接不受该开关限制
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipAutoAuthDisabledTest005, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(false); // enabled=true, autoAuth=false
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    // 自动触发：被 autoAuth 开关拦截
    EthEapAutoAuthController::GetInstance().OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
    // 手动连接：绕过 autoAuth 开关，进入认证流程
    EthEapAutoAuthController::GetInstance().OnManualConnect();
    EXPECT_TRUE(WaitForStateLeave(EthEapState::STATE_IDLE, 8000));
    EthEapState finalState = EthEapStateManager::GetInstance().GetState();
    EXPECT_TRUE(finalState == EthEapState::STATE_AUTHENTICATING || finalState == EthEapState::STATE_RETRYING ||
                finalState == EthEapState::STATE_FAILED);
}

/**
 * @tc.name  : AutoAuthSkipWhenOccupiedTest006
 * @tc.number: EthEapAutoAuthControllerTest_006
 * @tc.desc  : 企业应用占用期间自动触发与手动连接均跳过认证
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipWhenOccupiedTest006, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.OnTriggerAutoAuth();
    controller.OnManualConnect();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AutoAuthSkipWhenUserPausedTest007
 * @tc.number: EthEapAutoAuthControllerTest_007
 * @tc.desc  : 用户 connect(false) 断连后自动触发跳过（防止自动重连）
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipWhenUserPausedTest007, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnUserPaused();
    controller.OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AutoAuthSkipWhenAuthenticatingTest008
 * @tc.number: EthEapAutoAuthControllerTest_008
 * @tc.desc  : 已有认证轮次进行中时重复触发跳过（防并发重入）
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipWhenAuthenticatingTest008, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    controller.OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    // 未进入 DoAuthenticate，状态保持 IDLE
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : OnLinkUpEthPrefixTest009
 * @tc.number: EthEapAutoAuthControllerTest_009
 * @tc.desc  : 非以太网卡名 link up 不触发；eth 前缀 link up 触发自动认证
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnLinkUpEthPrefixTest009, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    // wlan0：非 eth 前缀，直接返回
    controller.OnLinkUp("wlan0");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);

    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    controller.OnLinkUp("eth0");
    EXPECT_TRUE(WaitForStateLeave(EthEapState::STATE_IDLE, 8000));
}

/**
 * @tc.name  : OnBootCompletedTriggerTest010
 * @tc.number: EthEapAutoAuthControllerTest_010
 * @tc.desc  : 开机完成事件触发一次自动认证周期
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnBootCompletedTriggerTest010, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    EthEapAutoAuthController::GetInstance().OnBootCompleted();
    EXPECT_TRUE(WaitForStateLeave(EthEapState::STATE_IDLE, 8000));
}

/**
 * @tc.name  : OnAuthSuccessActiveRoundTest011
 * @tc.number: EthEapAutoAuthControllerTest_011
 * @tc.desc  : 认证轮次进行中收到成功事件：状态置已认证、重试计数清零
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthSuccessActiveRoundTest011, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(2);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnAuthSuccess();
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_AUTHENTICATED);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
    EXPECT_FALSE(controller.authenticating_.load());
}

/**
 * @tc.name  : OnAuthSuccessStaleEventTest012
 * @tc.number: EthEapAutoAuthControllerTest_012
 * @tc.desc  : 无进行中认证轮次时的陈旧成功事件被忽略（状态不变）
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthSuccessStaleEventTest012, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, "OLD_FAILURE");
    controller.OnAuthSuccess();
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
}

/**
 * @tc.name  : OnAuthFailedRetryScheduledTest013
 * @tc.number: EthEapAutoAuthControllerTest_013
 * @tc.desc  : 认证失败且未达最大重试：计数加一、状态置重试中
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedRetryScheduledTest013, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(0);

    controller.OnAuthFailed("DT_AUTH_FAIL");
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_RETRYING);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
    EthEapStateInfo info;
    EthEapStateManager::GetInstance().GetStateInfo(info);
    EXPECT_EQ(info.message, "DT_AUTH_FAIL");
    EXPECT_FALSE(controller.authenticating_.load());
}

/**
 * @tc.name  : OnAuthFailedMaxRetryReachedTest014
 * @tc.number: EthEapAutoAuthControllerTest_014
 * @tc.desc  : 达到最大重试次数后失败：状态置最终失败，不再调度重试
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedMaxRetryReachedTest014, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(CONTROLLER_TEST_MAX_RETRY);

    controller.OnAuthFailed("DT_MAX_RETRY");
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), CONTROLLER_TEST_MAX_RETRY);
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
}

/**
 * @tc.name  : OnAuthFailedStaleEventTest015
 * @tc.number: EthEapAutoAuthControllerTest_015
 * @tc.desc  : 无进行中认证轮次时的陈旧失败事件被忽略（状态不变）
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedStaleEventTest015, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATED, "");
    controller.OnAuthFailed("STALE_EVENT");
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_AUTHENTICATED);
}

/**
 * @tc.name  : OnAuthFailedOccupiedNoRetryTest016
 * @tc.number: EthEapAutoAuthControllerTest_016
 * @tc.desc  : 企业占用期间认证失败不重试（企业应用保持控制权）
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedOccupiedNoRetryTest016, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(0);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnAuthFailed("OCCUPIED_FAIL");
    // 占用期间失败：不重试、不修改状态（状态机由企业应用主导）
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_AUTHENTICATING);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
    EXPECT_FALSE(controller.authenticating_.load());
}

/**
 * @tc.name  : ScheduleRetryCancelByUserPausedTest017
 * @tc.number: EthEapAutoAuthControllerTest_017
 * @tc.desc  : 重试等待期间用户断连（connect(false)）后取消后续重试
 */
HWTEST_F(EthEapAutoAuthControllerTest, ScheduleRetryCancelByUserPausedTest017, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(0);
    controller.OnAuthFailed("RETRY_THEN_PAUSE");
    ASSERT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
    // 重试间隔内用户断连：休眠结束后取消本轮重试
    controller.OnUserPaused();
    std::this_thread::sleep_for(std::chrono::milliseconds(3500));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
}

/**
 * @tc.name  : ScheduleRetryCancelByConfigDeleteTest018
 * @tc.number: EthEapAutoAuthControllerTest_018
 * @tc.desc  : 重试等待期间配置被删除后取消后续重试
 */
HWTEST_F(EthEapAutoAuthControllerTest, ScheduleRetryCancelByConfigDeleteTest018, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(0);
    controller.OnAuthFailed("RETRY_THEN_DELETE");
    ASSERT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
    // 重试间隔内配置被删除：休眠结束后取消本轮重试
    ASSERT_EQ(EthEapConfigStore::GetInstance().DeleteConfig(), NETMANAGER_EXT_SUCCESS);
    std::this_thread::sleep_for(std::chrono::milliseconds(3500));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
}

/**
 * @tc.name  : StopAutoAuthResetsTest019
 * @tc.number: EthEapAutoAuthControllerTest_019
 * @tc.desc  : StopAutoAuth 复位认证标志与重试计数
 */
HWTEST_F(EthEapAutoAuthControllerTest, StopAutoAuthResetsTest019, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    controller.manualRound_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(2);
    controller.StopAutoAuth();
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
}

/**
 * @tc.name  : EnterpriseReleaseTriggersAutoAuthTest020
 * @tc.number: EthEapAutoAuthControllerTest_020
 * @tc.desc  : 企业应用释放后自动恢复认证周期
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseReleaseTriggersAutoAuthTest020, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.OnEnterpriseAppReleased();
    EXPECT_FALSE(controller.IsEnterpriseOccupied());
    EXPECT_TRUE(WaitForStateLeave(EthEapState::STATE_IDLE, 8000));
}

#ifdef NET_EXTENSIBLE_AUTHENTICATION
/**
 * @tc.name  : OnAuthFailedMaxRetryAsyncLogoffTest021
 * @tc.number: EthEapAutoAuthControllerTest_021
 * @tc.desc  : 最大重试失败时终态同步置位，LogOff 异步执行不阻塞 OnAuthFailed 返回
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedMaxRetryAsyncLogoffTest021, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    auto &handler = NetEapHandler::GetInstance();
    std::shared_ptr<EapHdiWpaManager> manager = handler.eapHdiWpaManager_;
    ASSERT_NE(manager, nullptr);
    ControllerEthernetHdiFake *fake = CreateCtrlEthernetHdiFake();
    ASSERT_NE(fake, nullptr);
    manager->devMgr_ = nullptr;
    manager->iEthernet_ = &fake->impl;
    g_ctrlFakeStopBlock = true; // 模拟 hdicall 挂死
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(CONTROLLER_TEST_MAX_RETRY);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    auto begin = std::chrono::steady_clock::now();
    controller.OnAuthFailed("HUNG_LOGOFF");
    int64_t elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - begin).count();
    // 终态在 OnAuthFailed 返回前同步生效
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
    // LogOff 已异步化：挂死的 hdicall 不得阻塞本线程（同步实现将卡至限时守卫超时）
    EXPECT_LT(elapsedMs, 1000);

    // 解除挂起并等待异步 LogOff 收尾（实例释放即完成标志）
    g_ctrlFakeStopBlock = false;
    bool finished = false;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(8000);
    while (std::chrono::steady_clock::now() < deadline) {
        if (manager->iEthernet_ == nullptr) {
            finished = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    EXPECT_TRUE(finished);
    manager->iEthernet_ = nullptr; // 保险复位，不影响后续用例
}
#endif // NET_EXTENSIBLE_AUTHENTICATION

/**
 * @tc.name  : OnLinkDownResetsStateTest022
 * @tc.number: EthEapAutoAuthControllerTest_022
 * @tc.desc  : 链路断开后认证轮次作废、状态回落 IDLE、重试计数清零，保证插回必须重新认证
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnLinkDownResetsStateTest022, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.linkUp_.store(true);
    controller.authenticating_.store(true);
    controller.manualRound_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(2);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATED, "");

    controller.OnLinkDown("eth0");

    EXPECT_FALSE(controller.IsLinkUp());
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
}

/**
 * @tc.name  : OnLinkDownIgnoresNonEthTest023
 * @tc.number: EthEapAutoAuthControllerTest_023
 * @tc.desc  : 非以太网卡名 link down 不影响以太网认证状态
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnLinkDownIgnoresNonEthTest023, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.linkUp_.store(true);
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATED, "");

    controller.OnLinkDown("wlan0");

    EXPECT_TRUE(controller.IsLinkUp());
    EXPECT_TRUE(controller.authenticating_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_AUTHENTICATED);
}

/**
 * @tc.name  : AutoAuthSkipWhenLinkDownTest024
 * @tc.number: EthEapAutoAuthControllerTest_024
 * @tc.desc  : 链路断开期间即使 autoAuth 打开且配置完整，也不发起自动认证轮次
 */
HWTEST_F(EthEapAutoAuthControllerTest, AutoAuthSkipWhenLinkDownTest024, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.linkUp_.store(false);

    controller.OnTriggerAutoAuth();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
    EXPECT_FALSE(controller.authenticating_.load());
}

/**
 * @tc.name  : OnAuthSuccessReturnValueTest025
 * @tc.number: EthEapAutoAuthControllerTest_025
 * @tc.desc  : 有效轮次返回 true（允许刷新网络），过期事件返回 false（禁止重启 DHCP）
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthSuccessReturnValueTest025, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EXPECT_TRUE(controller.OnAuthSuccess());
    EXPECT_FALSE(controller.OnAuthSuccess());
}

/**
 * @tc.name  : LinkDownResetsActiveRoundTest030
 * @tc.number: EthEapAutoAuthControllerTest_030
 * @tc.desc  : 认证轮次进行中链路断开：取消轮次、清重试计数、状态回落 IDLE
 */
HWTEST_F(EthEapAutoAuthControllerTest, LinkDownResetsActiveRoundTest030, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    controller.manualRound_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(2);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnLinkDown("eth0");
    EXPECT_FALSE(controller.IsLinkUp());
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : LinkUpResumesAutoAuthTest033
 * @tc.number: EthEapAutoAuthControllerTest_033
 * @tc.desc  : 链路恢复后自动认证重新触发
 */
HWTEST_F(EthEapAutoAuthControllerTest, LinkUpResumesAutoAuthTest033, TestSize.Level1)
{
    EthEapConfig config = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(config), NETMANAGER_EXT_SUCCESS);
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnLinkDown("eth0");
    EXPECT_FALSE(controller.IsLinkUp());

    controller.OnLinkUp("eth0");
    EXPECT_TRUE(controller.IsLinkUp());
    EXPECT_TRUE(WaitForStateLeave(EthEapState::STATE_IDLE, 8000));
}

/**
 * @tc.name  : ScheduleRetryCancelByLinkDownTest034
 * @tc.number: EthEapAutoAuthControllerTest_034
 * @tc.desc  : 重试等待期间链路断开后取消后续重试
 */
HWTEST_F(EthEapAutoAuthControllerTest, ScheduleRetryCancelByLinkDownTest034, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(0);
    controller.OnAuthFailed("RETRY_THEN_LINK_DOWN");
    ASSERT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);

    controller.OnLinkDown("eth0");
    std::this_thread::sleep_for(std::chrono::milliseconds(3500));
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 0);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AuthTimeoutNoRetryTest035
 * @tc.number: EthEapAutoAuthControllerTest_035
 * @tc.desc  : 认证结果超时直接置失败且不再重试
 */
HWTEST_F(EthEapAutoAuthControllerTest, AuthTimeoutNoRetryTest035, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.authenticating_.store(true);
    controller.manualRound_.store(true);
    EthEapStateManager::GetInstance().SetRetryCount(1);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnAuthTimeout();
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EXPECT_EQ(EthEapStateManager::GetInstance().GetRetryCount(), 1);
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.manualRound_.load());
}

/**
 * @tc.name  : EnterpriseAuthTimeoutRebuildOnceTest038
 * @tc.number: EthEapAutoAuthControllerTest_038
 * @tc.desc  : 企业会话认证超时升级为重建 supplicant 会话；无可复用会话时本轮放弃并收敛为空闲，同一轮只重建一次
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseAuthTimeoutRebuildOnceTest038, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    auto &handler = NetEapHandler::GetInstance();
    // 无缓存 802.1X 参数：重建在触达 HDI 前快速失败，便于验证状态收敛
    handler.hasEthEapProfile_ = false;
#endif
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(true);
    controller.ifName_ = "eth0";
    controller.authenticating_.store(true);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnAuthTimeout();

    // 首次超时：升级为重建会话（同一轮只重建一次）
    EXPECT_TRUE(controller.sessionRebuildTried_.load());
    // 参数类失败（无缓存）不代表认证失败：收敛为空闲，不残留进行中的认证轮次
    EXPECT_TRUE(WaitForState(EthEapState::STATE_IDLE, 5000));
    EXPECT_FALSE(controller.authenticating_.load());

    // 同一轮不重复重建（再次超时直接收敛为失败，不再派生重建线程）
    controller.OnAuthTimeout();
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EXPECT_TRUE(controller.sessionRebuildTried_.load());
}

/**
 * @tc.name  : EnterpriseLinkDownKeepsSessionTest040
 * @tc.number: EthEapAutoAuthControllerTest_040
 * @tc.desc  : 企业会话链路断开保留配置（不 LogOff），轮次作废、状态回落 IDLE
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseLinkDownKeepsSessionTest040, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(true);
    controller.authenticating_.store(true);
    controller.sessionRebuildTried_.store(true);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnLinkDown("eth0");

    EXPECT_FALSE(controller.IsLinkUp());
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : OnAuthSuccessEnterpriseSessionTest041
 * @tc.number: EthEapAutoAuthControllerTest_041
 * @tc.desc  : 企业会话（含应用 startEthEap 驱动的首轮、无 authenticating_）接受成功事件并置已认证；
 *             非企业且无进行中轮次才视为陈旧事件
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthSuccessEnterpriseSessionTest041, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, "OLD");

    // 企业应用驱动的会话没有 authenticating_：成功事件仍必须被接受（否则不刷新 DHCP）
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_TRUE(controller.OnAuthSuccess());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_AUTHENTICATED);

    // 企业会话释放且无进行中轮次：陈旧成功事件被忽略
    controller.OnEnterpriseAppReleased();
    controller.authenticating_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_FAILED, "OLD");
    EXPECT_FALSE(controller.OnAuthSuccess());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
}

/**
 * @tc.name  : OnAuthFailedEnterpriseRoundTest042
 * @tc.number: EthEapAutoAuthControllerTest_042
 * @tc.desc  : 企业轮次失败时置失败态、不重试、不登出
 */
HWTEST_F(EthEapAutoAuthControllerTest, OnAuthFailedEnterpriseRoundTest042, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.authenticating_.store(true);
    controller.enterpriseRound_.store(true);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_AUTHENTICATING, "");

    controller.OnAuthFailed("DT_ENTERPRISE_FAIL");

    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.enterpriseRound_.load());
}

/**
 * @tc.name  : TriggerEnterpriseRebuildBusyTest043
 * @tc.number: EthEapAutoAuthControllerTest_043
 * @tc.desc  : 已有认证轮次进行中时，链路恢复不重复触发会话重建
 */
HWTEST_F(EthEapAutoAuthControllerTest, TriggerEnterpriseRebuildBusyTest043, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(true);
    controller.authenticating_.store(true);
    controller.sessionRebuildTried_.store(false);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    // 置"会话参数仍保留"使 OnLinkUp 真正进入重建分支，从而覆盖"已有轮次进行中 -> CAS 失败不重复重建"
    NetEapHandler::GetInstance().hasEthEapProfile_ = true;
#endif
    uint32_t generation = controller.authGeneration_.load();

    controller.OnLinkUp("eth0");

    EXPECT_EQ(controller.authGeneration_.load(), generation);
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_TRUE(controller.authenticating_.load());
}

/**
 * @tc.name  : RebuildSupplicantSessionSkipTest044
 * @tc.number: EthEapAutoAuthControllerTest_044
 * @tc.desc  : 链路已断开时重建在同步前置校验阶段被拒绝（不派线程、不触达 HDI）
 */
HWTEST_F(EthEapAutoAuthControllerTest, RebuildSupplicantSessionSkipTest044, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(false);
    controller.authenticating_.store(true);
    controller.sessionRebuildTried_.store(false);

    // 同步前置校验直接拒绝：不派生线程（返回三态中的"前置不满足"）
    EXPECT_EQ(controller.RebuildSupplicantSession(controller.authGeneration_.load(), "eth0", "DT_SKIP"),
        EthEapAutoAuthController::RebuildResult::kSkipPrecondition);

    // 前置不满足不消耗本轮的"已重建"配额：条件恢复后同一轮仍允许重建（原断言固化的是旧行为）
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    // 认证轮次与状态保持原样（本函数只在真正发起重建时才改状态机）
    EXPECT_TRUE(controller.authenticating_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
}

/**
 * @tc.name  : AuthTimeoutEnterpriseLinkDownTest045
 * @tc.number: EthEapAutoAuthControllerTest_045
 * @tc.desc  : 企业会话超时且链路已断开：不重建会话，按 ETH_LINK_DOWN 上报失败
 */
HWTEST_F(EthEapAutoAuthControllerTest, AuthTimeoutEnterpriseLinkDownTest045, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(false);
    controller.authenticating_.store(true);

    controller.OnAuthTimeout();

    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
    EthEapStateInfo info;
    EthEapStateManager::GetInstance().GetStateInfo(info);
    EXPECT_EQ(info.message, "ETH_LINK_DOWN");
}

/**
 * @tc.name  : AuthTimeoutEnterpriseUserPausedTest046
 * @tc.number: EthEapAutoAuthControllerTest_046
 * @tc.desc  : 企业会话超时且用户已断连（connect(false)）：不重建会话，仅上报失败
 */
HWTEST_F(EthEapAutoAuthControllerTest, AuthTimeoutEnterpriseUserPausedTest046, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnEnterpriseAppOccupied();
    controller.linkUp_.store(true);
    controller.OnUserPaused();
    controller.authenticating_.store(true);

    controller.OnAuthTimeout();

    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
}

/**
 * @tc.name  : EnterpriseRebuildFromKeptSessionTest047
 * @tc.number: EthEapAutoAuthControllerTest_047
 * @tc.desc  : 企业占用标志缺失但会话参数仍被保留时，链路恢复同样触发会话重建
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseRebuildFromKeptSessionTest047, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    // 非企业占用会话的重建要求 802.1X 仍由用户开启（见 OnLinkUp 准入判据）：先落一份开启的配置
    EthEapConfig enabledConfig = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(enabledConfig), NETMANAGER_EXT_SUCCESS);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    auto &handler = NetEapHandler::GetInstance();
    // 会话参数仍存在（跨链路抖动被保留），但企业占用标志缺失
    handler.hasEthEapProfile_ = true;
    ASSERT_NE(handler.eapHdiWpaManager_, nullptr);
    handler.eapHdiWpaManager_->iEthernet_ = nullptr;
    handler.eapHdiWpaManager_->devMgr_ = nullptr;
#endif
    controller.enterpriseOccupied_.store(false);
    controller.linkUp_.store(true);
    controller.authenticating_.store(false);
    uint32_t generation = controller.authGeneration_.load();

    controller.OnLinkUp("eth0");

    // 第二判据生效：进入重建分支（新轮次 + 已发起重建）
    EXPECT_EQ(controller.authGeneration_.load(), generation + 1);
    EXPECT_TRUE(controller.sessionRebuildTried_.load());
    EXPECT_TRUE(controller.authenticating_.load());

    // 收尾：作废本轮，避免 worker 迟到继续访问 HDI
    controller.OnEnterpriseAppReleased();
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    handler.hasEthEapProfile_ = false;
#endif
}

/**
 * @tc.name  : EnterpriseRebuildSkippedWhilePausedTest048
 * @tc.number: EthEapAutoAuthControllerTest_048
 * @tc.desc  : connect(false) 暂停期间即使会话参数仍在，也不因链路恢复而重建
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseRebuildSkippedWhilePausedTest048, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    auto &handler = NetEapHandler::GetInstance();
    handler.hasEthEapProfile_ = true;
#endif
    controller.enterpriseOccupied_.store(true);
    controller.linkUp_.store(true);
    controller.OnUserPaused();
    controller.authenticating_.store(false);
    uint32_t generation = controller.authGeneration_.load();

    controller.OnLinkUp("eth0");

    EXPECT_EQ(controller.authGeneration_.load(), generation);
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_FALSE(controller.authenticating_.load());

    controller.OnUserResumed();
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    handler.hasEthEapProfile_ = false;
#endif
}

/**
 * @tc.name  : EnterpriseOccupiedResetsPausedTest049
 * @tc.number: EthEapAutoAuthControllerTest_049
 * @tc.desc  : 企业应用重新建链会清除 connect(false) 的暂停状态，保证后续链路恢复可重建
 */
HWTEST_F(EthEapAutoAuthControllerTest, EnterpriseOccupiedResetsPausedTest049, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.OnUserPaused();
    EXPECT_TRUE(controller.IsUserPaused());

    controller.OnEnterpriseAppOccupied();

    EXPECT_FALSE(controller.IsUserPaused());
    EXPECT_TRUE(controller.IsEnterpriseOccupied());
}

/**
 * @tc.name  : LinkUpWithoutCachedSessionNoRebuildTest050
 * @tc.number: EthEapAutoAuthControllerTest_050
 * @tc.desc  : 拔插重建仅依赖"存在可复用会话参数"；无缓存时不下发重建，保持原有认证决策不变
 */
HWTEST_F(EthEapAutoAuthControllerTest, LinkUpWithoutCachedSessionNoRebuildTest050, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.enterpriseOccupied_.store(true);
    controller.authenticating_.store(false);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    NetEapHandler::GetInstance().hasEthEapProfile_ = false;
#endif
    controller.OnLinkUp("eth0");

    // 未重建：不进入重建轮次，也不改动企业占用状态（原有流程不受影响）
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_TRUE(controller.IsEnterpriseOccupied());
}

/**
 * @tc.name  : RebuildSlotLimitTest051
 * @tc.number: EthEapAutoAuthControllerTest_051
 * @tc.desc  : 拔插重建限流：时间窗内最多两次，避免反复 Stop/Start wpa
 */
HWTEST_F(EthEapAutoAuthControllerTest, RebuildSlotLimitTest051, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.rebuildWindowStartMs_.store(0);
    controller.rebuildCountInWindow_.store(0);

    EXPECT_TRUE(controller.AcquireRebuildSlot());
    EXPECT_TRUE(controller.AcquireRebuildSlot());
    EXPECT_FALSE(controller.AcquireRebuildSlot());

    controller.rebuildWindowStartMs_.store(0);
    controller.rebuildCountInWindow_.store(0);
}

/**
 * @tc.name  : TriggerRebuildConvergeWithoutSessionTest052
 * @tc.number: EthEapAutoAuthControllerTest_052
 * @tc.desc  : 无可复用会话时重建不会真正发起，必须收敛状态而不是悬挂在 AUTHENTICATING
 */
HWTEST_F(EthEapAutoAuthControllerTest, TriggerRebuildConvergeWithoutSessionTest052, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    // 802.1X 处于开启态，使本例走到"无可复用会话"这条前置拒绝（而非被开关校验拦下）
    EthEapConfig enabledConfig = MakeEnabledConfig(true);
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(enabledConfig), NETMANAGER_EXT_SUCCESS);
    controller.enterpriseOccupied_.store(false);
    controller.authenticating_.store(false);
    controller.linkUp_.store(true);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    NetEapHandler::GetInstance().hasEthEapProfile_ = false;
#endif

    controller.TriggerEnterpriseRebuild("eth0");

    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.enterpriseRound_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_FAILED);
}

/**
 * @tc.name  : RebuildSlotWindowExpireTest053
 * @tc.number: EthEapAutoAuthControllerTest_053
 * @tc.desc  : 限流窗口滑出后重新允许重建，避免长时间无法恢复
 */
HWTEST_F(EthEapAutoAuthControllerTest, RebuildSlotWindowExpireTest053, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.rebuildWindowStartMs_.store(0);
    controller.rebuildCountInWindow_.store(0);

    EXPECT_TRUE(controller.AcquireRebuildSlot());
    EXPECT_TRUE(controller.AcquireRebuildSlot());
    EXPECT_FALSE(controller.AcquireRebuildSlot());

    // 模拟窗口已滑出（>60s）：窗口重置后应重新取得重建配额
    auto expiredStart = static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count()) - 61 * 1000;
    controller.rebuildWindowStartMs_.store(expiredStart);
    EXPECT_TRUE(controller.AcquireRebuildSlot());

    controller.rebuildWindowStartMs_.store(0);
    controller.rebuildCountInWindow_.store(0);
}

/**
 * @tc.name  : RebuildRateLimitedNoFakeFailureTest054
 * @tc.number: EthEapAutoAuthControllerTest_054
 * @tc.desc  : 限流拒绝时不做任何认证动作，也不向订阅者上报"认证失败"（状态机不被迁移）
 */
HWTEST_F(EthEapAutoAuthControllerTest, RebuildRateLimitedNoFakeFailureTest054, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    controller.enterpriseOccupied_.store(true);
    controller.linkUp_.store(true);
    controller.authenticating_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_IDLE, "");
    // 打满当前限流窗口：窗口起点置为"现在"，窗口内计数已达上限（MAX_REBUILD_PER_WINDOW = 2）
    auto nowMs = static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    controller.rebuildWindowStartMs_.store(nowMs);
    controller.rebuildCountInWindow_.store(2);

    controller.TriggerEnterpriseRebuild("eth0");

    // 限流拒绝：轮次标志回滚、状态机保持 IDLE（不会出现"凭空认证失败"的通知）
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.enterpriseRound_.load());
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);

    controller.rebuildWindowStartMs_.store(0);
    controller.rebuildCountInWindow_.store(0);
}

/**
 * @tc.name  : LinkUpKeptSessionButEthEapDisabledTest055
 * @tc.number: EthEapAutoAuthControllerTest_055
 * @tc.desc  : 用户关闭 802.1X 后，遗留的会话参数不得用于"复活"认证：链路恢复既不重建也不上报失败
 */
HWTEST_F(EthEapAutoAuthControllerTest, LinkUpKeptSessionButEthEapDisabledTest055, TestSize.Level1)
{
    auto &controller = EthEapAutoAuthController::GetInstance();
    EthEapConfig disabledConfig = MakeEnabledConfig(true);
    disabledConfig.enabled = false;
    ASSERT_EQ(EthEapConfigStore::GetInstance().SaveConfig(disabledConfig), NETMANAGER_EXT_SUCCESS);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    // 系统自动认证成功时写入的会话参数缓存仍在（SetEthEapConfig(enabled=false) 只 StopAutoAuth、不清缓存）
    NetEapHandler::GetInstance().hasEthEapProfile_ = true;
#endif
    controller.enterpriseOccupied_.store(false);
    controller.linkUp_.store(true);
    controller.authenticating_.store(false);
    EthEapStateManager::GetInstance().SetState(EthEapState::STATE_IDLE, "");
    uint32_t generation = controller.authGeneration_.load();

    controller.OnLinkUp("eth0");

    // 不重建：不新起轮次、不打重建标记、状态机不动（回到 TryStartAuth 原有的 enabled 判据）
    EXPECT_EQ(controller.authGeneration_.load(), generation);
    EXPECT_FALSE(controller.authenticating_.load());
    EXPECT_FALSE(controller.sessionRebuildTried_.load());
    EXPECT_EQ(EthEapStateManager::GetInstance().GetState(), EthEapState::STATE_IDLE);
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    NetEapHandler::GetInstance().hasEthEapProfile_ = false;
#endif
}

#endif // NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE

} // namespace NetManagerStandard
} // namespace OHOS
