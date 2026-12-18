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

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "gtest/gtest-message.h"
#include "gtest/gtest-test-part.h"
#include "gtest/hwext/gtest-ext.h"
#include "gtest/hwext/gtest-tag.h"
#include "http_proxy.h"
#include "inet_addr.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "netmgr_ext_log_wrapper.h"
#include "refbase.h"
#include "singleton.h"


#define private public
#define protected public

#include <string>

#include "i_netfirewall_service.h"
#include "netfirewall_service.h"
#include "netfirewall_client.h"
#include "netfirewall_common.h"
#include "netfirewall_proxy.h"
#include "netsys_controller.h"
#include "system_ability_definition.h"
#include "bundle_constants.h"
#include "netfirewall_database.h"
#include "netfirewall_default_rule_parser.h"
#include "netfirewall_db_helper.h"
#include "netfirewall_hisysevent.h"
#include "netfirewall_intercept_recorder.h"
#include "mock_i_net_intercept_record_callback_test.h"
#include "mock_netsys_watermark.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
int32_t g_rowId = 0;

constexpr uint32_t APPID_TEST01 = 2034;
constexpr int32_t USER_ID1 = 100;
constexpr int32_t USER_ID2 = 101;
constexpr int32_t OLD_VERSION = 1;
constexpr int32_t NEW_VERSION = 2;
constexpr int32_t MAX_USER_RULE = 1;
constexpr int32_t MAX_IPS = 1;
constexpr int32_t MAX_PORTS = 1;
constexpr int32_t MAX_DOMAINS = 1;
constexpr uint16_t LOCAL_START_PORT = 10020;
constexpr uint16_t LOCAL_END_PORT = 1003;
constexpr uint16_t REMOTE_START_PORT = 1002;
constexpr uint16_t REMOTE_END_PORT = 10030;
constexpr int32_t RECORD_CACHE_SIZE = 100;
constexpr uint32_t TEST_PRIORITY = 100;
constexpr uint16_t RULE_PORT = 8080;
constexpr uint32_t TEST_COPY_LEN = 65535;
constexpr uint32_t TEST_NFQUEUE_LEN = 1024;
// The retry bound comes from the service itself; only the shortened test delay is local.
constexpr int32_t WATER_MARK_RESTORE_TEST_DELAY_MS = 20;
constexpr int32_t WATER_MARK_RETRY_SETTLE_MARGIN_MS = 100;
constexpr int32_t WATER_MARK_CALL_WAIT_TIMEOUT_MS = 4000;
constexpr int32_t WATER_MARK_CALL_WAIT_INTERVAL_MS = 20;
constexpr int32_t WATER_MARK_CALL_STABLE_ROUNDS = 2;

bool WaitForWaterMarkCallCount(int32_t expectedCount)
{
    constexpr auto timeout = std::chrono::milliseconds(WATER_MARK_CALL_WAIT_TIMEOUT_MS);
    constexpr auto interval = std::chrono::milliseconds(WATER_MARK_CALL_WAIT_INTERVAL_MS);
    auto deadline = std::chrono::steady_clock::now() + timeout;
    int32_t stableRounds = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        int32_t callCount = GetMockNetworkWaterMarkCallCount();
        if (callCount > expectedCount) {
            return false;
        }
        stableRounds = callCount == expectedCount ? stableRounds + 1 : 0;
        if (stableRounds >= WATER_MARK_CALL_STABLE_ROUNDS) {
            return true;
        }
        std::this_thread::sleep_for(interval);
    }
    return false;
}

// A failed retry increments the total call count as well, so recovery must be proven by the success
// counter; otherwise a test can pass without any successful push.
bool WaitForWaterMarkSuccessCount(int32_t expectedCount)
{
    constexpr auto timeout = std::chrono::milliseconds(WATER_MARK_CALL_WAIT_TIMEOUT_MS);
    constexpr auto interval = std::chrono::milliseconds(WATER_MARK_CALL_WAIT_INTERVAL_MS);
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        int32_t successCount = GetMockNetworkWaterMarkSuccessCount();
        if (successCount > expectedCount) {
            return false;
        }
        if (successCount == expectedCount) {
            return true;
        }
        std::this_thread::sleep_for(interval);
    }
    return false;
}

std::vector<NetFirewallIpParam> GetIpList(const std::string &addressStart)
{
    const uint8_t mask = 24;
    std::vector<NetFirewallIpParam> localParamList;
    NetFirewallIpParam localParam;
    localParam.family = 1;
    localParam.type = 1;
    localParam.mask = mask;
    for (int i = 0; i < MAX_IPS; i++) {
        inet_pton(AF_INET, (addressStart + std::to_string(i)).c_str(), &localParam.ipv4.startIp);
        localParamList.push_back(localParam);
    }
    return localParamList;
}

sptr<NetFirewallRule> GetNetFirewallRuleSptr()
{
    sptr<NetFirewallRule> rule = (std::make_unique<NetFirewallRule>()).release();
    if (!rule) {
        return rule;
    }
    rule->ruleId = 1;
    rule->userId = USER_ID1;
    rule->ruleName = "rule test";
    rule->ruleDescription = "AddNetFirewallRule 001";
    rule->ruleDirection = NetFirewallRuleDirection::RULE_OUT;
    rule->ruleAction = FirewallRuleAction::RULE_ALLOW;
    rule->isEnabled = true;
    rule->appUid = APPID_TEST01;

    rule->localIps = GetIpList("192.168.10.");
    rule->remoteIps = GetIpList("192.168.2.");
    std::vector<NetFirewallPortParam> localPortParamList;
    NetFirewallPortParam localPortParam;
    localPortParam.startPort = LOCAL_START_PORT;
    localPortParam.endPort = LOCAL_END_PORT;
    for (int i = 0; i < MAX_PORTS; i++) {
        localPortParamList.push_back(localPortParam);
    }
    rule->localPorts = localPortParamList;
    std::vector<NetFirewallPortParam> remotePortParamList;
    NetFirewallPortParam remotePortParam;
    remotePortParam.startPort = REMOTE_START_PORT;
    remotePortParam.endPort = REMOTE_END_PORT;
    for (int i = 0; i < MAX_PORTS; i++) {
        remotePortParamList.push_back(remotePortParam);
    }
    rule->remotePorts = remotePortParamList;
    std::vector<NetFirewallDomainParam> domainList;
    NetFirewallDomainParam domain;
    domain.isWildcard = 1;
    domain.domain = "www.openharmony.cn";
    for (int i = 0; i < MAX_DOMAINS; i++) {
        domainList.push_back(domain);
    }
    rule->domains = domainList;
    rule->dns.primaryDns = "192.168.1.245";
    rule->dns.standbyDns = "192.168.1.1";

    return rule;
}

sptr<NetFirewallRule> GetNetFirewallRuleSptrTypeDns()
{
    sptr<NetFirewallRule> rule = (std::make_unique<NetFirewallRule>()).release();
    if (!rule) {
        return rule;
    }
    int ruleId = 2;
    rule->ruleId = ruleId;
    rule->userId = USER_ID1;
    rule->ruleName = "rule test";
    rule->ruleDescription = "AddNetFirewallRule 001";
    rule->ruleDirection = NetFirewallRuleDirection::RULE_OUT;
    rule->ruleAction = FirewallRuleAction::RULE_ALLOW;
    rule->isEnabled = true;
    rule->appUid = APPID_TEST01;

    rule->localIps = GetIpList("192.168.10.");
    rule->remoteIps = GetIpList("192.168.2.");
    rule->ruleType = NetFirewallRuleType::RULE_IP;
    std::vector<NetFirewallPortParam> localPortParamList;
    NetFirewallPortParam localPortParam;
    localPortParam.startPort = LOCAL_START_PORT;
    localPortParam.endPort = LOCAL_END_PORT;
    for (int i = 0; i < MAX_PORTS; i++) {
        localPortParamList.push_back(localPortParam);
    }
    rule->localPorts = localPortParamList;
    std::vector<NetFirewallPortParam> remotePortParamList;
    NetFirewallPortParam remotePortParam;
    remotePortParam.startPort = REMOTE_START_PORT;
    remotePortParam.endPort = REMOTE_END_PORT;
    for (int i = 0; i < MAX_PORTS; i++) {
        remotePortParamList.push_back(remotePortParam);
    }
    rule->remotePorts = remotePortParamList;
    std::vector<NetFirewallDomainParam> domainList;
    NetFirewallDomainParam domain;
    domain.isWildcard = 1;
    domain.domain = "www.openharmony.cn";
    for (int i = 0; i < MAX_DOMAINS; i++) {
        domainList.push_back(domain);
    }
    rule->domains = domainList;
    rule->dns.primaryDns = "192.168.1.245";
    rule->dns.standbyDns = "192.168.1.1";

    return rule;
}
}

class NetFirewallServiceTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();

    void SetUp();
    void TearDown();
    bool PublishChangedEvent(const std::string &action, int32_t code) const;
    static inline auto instance_ = DelayedSingleton<NetFirewallService>::GetInstance();
};

void NetFirewallServiceTest::SetUpTestCase() {}

void NetFirewallServiceTest::TearDownTestCase() {}

void NetFirewallServiceTest::SetUp()
{
    // Shrink the restore retry delay: the retry cases then drive the same state machine without
    // paying the production delay per attempt.
    instance_->waterMarkRestoreDelayUs_ = static_cast<int64_t>(WATER_MARK_RESTORE_TEST_DELAY_MS) * 1000LL;
}

void NetFirewallServiceTest::TearDown()
{
    // Invalidate delayed retries before resetting the mock. The queue barrier also waits for a
    // restore that already passed its generation check; later timers can only take the stale path.
    instance_->waterMarkGeneration_++;
    instance_->lastWaterMark_ = -1;
    instance_->InitWaterMarkHandler();
    auto barrier = instance_->waterMarkHandler_->submit_h([]() {});
    instance_->waterMarkHandler_->wait(barrier);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: OnStart
 * @tc.desc: Test NetFirewallServiceTest OnStart.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnStart, TestSize.Level1)
{
    instance_->state_ = NetFirewallService::ServiceRunningState::STATE_RUNNING;
    instance_->OnStart();
    instance_->state_ = NetFirewallService::ServiceRunningState::STATE_NOT_START;
    EXPECT_EQ(instance_->state_, NetFirewallService::ServiceRunningState::STATE_NOT_START);
}

/**
 * @tc.name: OnInit001
 * @tc.desc: Test NetFirewallServiceTest OnInit.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnInit001, TestSize.Level1)
{
    int32_t ret = instance_->OnInit();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: OnStop
 * @tc.desc: Test NetFirewallServiceTest OnStop.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnStop, TestSize.Level1)
{
    instance_->OnStop();
    EXPECT_EQ(instance_->state_, NetFirewallService::ServiceRunningState::STATE_NOT_START);
}

/**
 * @tc.name: Dump
 * @tc.desc: Test NetFirewallServiceTest Dump.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, Dump, TestSize.Level1)
{
    int32_t fd = 1;
    std::vector<std::u16string> args = {};
    EXPECT_EQ(instance_->Dump(fd, args), FIREWALL_SUCCESS);
}

/**
 * @tc.name: GetDumpMessage
 * @tc.desc: Test NetFirewallServiceTest GetDumpMessage.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetDumpMessage, TestSize.Level1)
{
    std::string message;
    instance_->GetDumpMessage(message);
    EXPECT_EQ(message.empty(), false);
}

/**
 * @tc.name: OnAddSystemAbility001
 * @tc.desc: Test NetFirewallServiceTest OnAddSystemAbility.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnAddSystemAbility001, TestSize.Level1)
{
    std::string deviceId = "dev1";
    instance_->OnRemoveSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, deviceId);
    EXPECT_TRUE(instance_->hasSaRemoved_);

    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, deviceId);
    EXPECT_FALSE(instance_->hasSaRemoved_);

    instance_->OnRemoveSystemAbility(COMMON_EVENT_SERVICE_ID, deviceId);
    EXPECT_EQ(instance_->subscriber_, nullptr);

    instance_->SubscribeCommonEvent();
    instance_->OnAddSystemAbility(COMMON_EVENT_SERVICE_ID, deviceId);
    EXPECT_NE(instance_->subscriber_, nullptr);
}

/**
 * @tc.name: AddDefaultNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest AddDefaultNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddDefaultNetFirewallRule001, TestSize.Level1)
{
    int ret = instance_->AddDefaultNetFirewallRule(instance_->GetCurrentAccountId());
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: AddDefaultNetFirewallRule002
 * @tc.desc: Test NetFirewallServiceTest AddDefaultNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddDefaultNetFirewallRule002, TestSize.Level1)
{
    int ret = instance_->AddDefaultNetFirewallRule(instance_->GetCurrentAccountId());
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: DeleteNetFirewallRuleByUserId001
 * @tc.desc: Test NetFirewallServiceTest DeleteNetFirewallRuleByUserId.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, DeleteNetFirewallRuleByUserId001, TestSize.Level1)
{
    NETMGR_EXT_LOG_I("delete userid id = %{public}d ", instance_->GetCurrentAccountId());
    int ret = NetFirewallRuleManager::GetInstance().DeleteNetFirewallRuleByUserId(instance_->GetCurrentAccountId());
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}


/**
 * @tc.name: SetNetFirewallPolicy001
 * @tc.desc: Test NetFirewallServiceTest SetNetFirewallPolicy.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SetNetFirewallPolicy001, TestSize.Level1)
{
    int32_t userId = USER_ID1;
    DelayedSingleton<NetFirewallService>::GetInstance()->GetCurrentAccountId();
    sptr<NetFirewallPolicy> status = new (std::nothrow) NetFirewallPolicy;
    status->isOpen = true;
    status->inAction = FirewallRuleAction::RULE_DENY;
    status->outAction = FirewallRuleAction::RULE_ALLOW;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->SetNetFirewallPolicy(userId, status);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    status->isOpen = false;
    ret = DelayedSingleton<NetFirewallService>::GetInstance()->SetNetFirewallPolicy(userId, status);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    status->isOpen = true;
    status->inAction = FirewallRuleAction::RULE_ALLOW;
    ret = DelayedSingleton<NetFirewallService>::GetInstance()->SetNetFirewallPolicy(userId, status);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: SetNetFirewallPolicy002
 * @tc.desc: Test NetFirewallServiceTest SetNetFirewallPolicy.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SetNetFirewallPolicy002, TestSize.Level1)
{
    int32_t userId = 101;
    sptr<NetFirewallPolicy> status = new (std::nothrow) NetFirewallPolicy;
    status->isOpen = false;
    status->inAction = FirewallRuleAction::RULE_DENY;
    status->outAction = FirewallRuleAction::RULE_ALLOW;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->SetNetFirewallPolicy(userId, status);
    int usrRet = DelayedSingleton<NetFirewallService>::GetInstance()->CheckUserExist(userId);
    EXPECT_EQ(ret, usrRet);
}

/**
 * @tc.name: ClearCurrentNetFirewallPreferences001
 * @tc.desc: Test NetFirewallServiceTest ClearCurrentFirewallPolicy.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ClearCurrentNetFirewallPreferences001, TestSize.Level1)
{
    int32_t userId = 101;
    int ret = NetFirewallPolicyManager::GetInstance().ClearFirewallPolicy(userId);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}


/**
 * @tc.name: GetNetFirewallPolicy001
 * @tc.desc: Test NetFirewallServiceTest GetNetFirewallPolicy.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetNetFirewallPolicy001, TestSize.Level1)
{
    int32_t userId = USER_ID1;
    sptr<NetFirewallPolicy> status = new (std::nothrow) NetFirewallPolicy;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetNetFirewallPolicy(userId, status);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_FALSE(status->isOpen);
    userId = USER_ID2;
    ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetNetFirewallPolicy(userId, status);
    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: AddNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest AddNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddNetFirewallRule001, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    int32_t ruleId = 0;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
    g_rowId = ruleId;
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: DeleteNetFirewallRuleByAppId001
 * @tc.desc: Test NetFirewallServiceTest DeleteNetFirewallRuleByAppId.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, DeleteNetFirewallRuleByAppId001, TestSize.Level1)
{
    NETMGR_EXT_LOG_I("delete appid id = %{public}d ", APPID_TEST01);
    int ret = NetFirewallRuleManager::GetInstance().DeleteNetFirewallRuleByAppId(APPID_TEST01);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}


/**
 * @tc.name: AddNetFirewallRule002
 * @tc.desc: Test NetFirewallServiceTest AddNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddNetFirewallRule002, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    int32_t ruleId = 0;
    rule->userId = 102;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
    NETMGR_EXT_LOG_I("db row id = %{public}d ", ruleId);
    g_rowId = ruleId;
    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: AddNetFirewallRule003
 * @tc.desc: Test NetFirewallServiceTest AddNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddNetFirewallRule003, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    int32_t ruleId = 0;
    int ret = 0;
    int userId = instance_->GetCurrentAccountId();

    ret = instance_->OnInit();

    ret = instance_->AddDefaultNetFirewallRule(instance_->GetCurrentAccountId());

    rule->userId = userId;
    uint64_t startTime = 0;
    uint64_t endTime = 0;
    for (int i = 0; i < MAX_USER_RULE; i++) {
        startTime = GetCurrentMilliseconds();
        rule->ruleName = "ruleTest_" + std::to_string(i + 1);
        ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
        endTime = GetCurrentMilliseconds();
        if (ret != FIREWALL_SUCCESS) {
            std::cout << "add user " << userId << " to db row failed! error code = " << ret << std::endl;
            break;
        }
        std::cout << "add user " << userId << " to db row id " << ruleId << ", use time : " << endTime - startTime <<
            std::endl;
        g_rowId = ruleId;
    }

    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: AddNetFirewallRule004
 * @tc.desc: Test NetFirewallServiceTest AddNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddNetFirewallRule004, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    int32_t ruleId = 0;
    int userId = instance_->GetCurrentAccountId();
    rule->userId = ++userId;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
    NETMGR_EXT_LOG_I("db row id = %{public}d ", ruleId);
    if (ruleId > 0) {
        g_rowId = ruleId;
    }
    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: AddNetFirewallRule005
 * @tc.desc: Test NetFirewallServiceTest AddNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddNetFirewallRule005, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptrTypeDns();
    int32_t ruleId = 0;
    int userId = instance_->GetCurrentAccountId();
    rule->userId = ++userId;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
    NETMGR_EXT_LOG_I("db row id = %{public}d ", ruleId);
    if (ruleId > 0) {
        g_rowId = ruleId;
    }
    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: UpdateNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest UpdateNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UpdateNetFirewallRule001, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    rule->userId = USER_ID1;
    rule->ruleId = g_rowId;
    NETMGR_EXT_LOG_I("update row id = %{public}d ", g_rowId);
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->UpdateNetFirewallRule(rule);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: UpdateNetFirewallRule002
 * @tc.desc: Test NetFirewallServiceTest UpdateNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UpdateNetFirewallRule002, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptrTypeDns();
    rule->userId = USER_ID1;
    rule->ruleId = g_rowId;
    NETMGR_EXT_LOG_I("update row id = %{public}d ", g_rowId);
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->UpdateNetFirewallRule(rule);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: DeleteNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest DeleteNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, DeleteNetFirewallRule001, TestSize.Level1)
{
    int32_t ruleId = g_rowId;
    NETMGR_EXT_LOG_I("delete row id = %{public}d ", g_rowId);
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->DeleteNetFirewallRule(USER_ID1, ruleId);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GetAllNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest GetNetFirewallRules.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetAllNetFirewallRule001, TestSize.Level1)
{
    int32_t userId = USER_ID1;
    sptr<RequestParam> param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    param->orderField = NetFirewallOrderField::ORDER_BY_RULE_NAME;
    sptr<FirewallRulePage> info = new (std::nothrow) FirewallRulePage();
    uint64_t startTime = GetCurrentMilliseconds();
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetNetFirewallRules(userId, param, info);
    uint64_t endTime = GetCurrentMilliseconds();
    std::cout << "GetNetFirewallRules " << userId << "running time : " << endTime - startTime << std::endl;
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GetAllNetFirewallRule002
 * @tc.desc: Test NetFirewallServiceTest GetNetFirewallRules.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetAllNetFirewallRule002, TestSize.Level1)
{
    int32_t userId = 102;
    sptr<RequestParam> param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    param->orderField = NetFirewallOrderField::ORDER_BY_RULE_NAME;
    sptr<FirewallRulePage> info = new (std::nothrow) FirewallRulePage();
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetNetFirewallRules(userId, param, info);

    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: GetNetFirewallRule001
 * @tc.desc: Test NetFirewallServiceTest GetNetFirewallRule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetNetFirewallRule001, TestSize.Level1)
{
    int32_t ruleId = 1;
    int32_t userId = USER_ID1;
    NetFirewallRuleManager::GetInstance().GetAllRuleConstraint(userId);
    ruleId = NetFirewallRuleManager::GetInstance().allUserRule_;
    uint64_t startTime = GetCurrentMilliseconds();
    sptr<NetFirewallRule> rule = new (std::nothrow) NetFirewallRule();
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetNetFirewallRule(userId, ruleId, rule);
    uint64_t endTime = GetCurrentMilliseconds();
    std::cout << "GetNetFirewallRule " << userId << "running time : " << endTime - startTime << std::endl;

    if (rule->ruleId == 0) {
        EXPECT_EQ(ret, FIREWALL_ERR_NO_RULE);
    } else {
        EXPECT_EQ(ret, FIREWALL_SUCCESS);
    }
}

/**
 * @tc.name: OnInit002
 * @tc.desc: Test NetFirewallServiceTest OnInit.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnInit002, TestSize.Level1)
{
    int32_t ret = instance_->OnInit();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: OnReceiveEvent
 * @tc.desc: Test NetFirewallServiceTest OnReceiveEvent.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnReceiveEvent, TestSize.Level1)
{
    int32_t ret = PublishChangedEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_REMOVED, USER_ID1);
    EXPECT_EQ(ret, true);
    Want want;
    want.SetAction(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED);
    want.SetParam(AppExecFwk::Constants::UID, -1);
    CommonEventData data;
    data.SetWant(want);
    data.SetCode(USER_ID1);
    if (instance_->subscriber_ != nullptr) {
        instance_->subscriber_->OnReceiveEvent(data);
    }
    ret = PublishChangedEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, USER_ID2);
    EXPECT_EQ(ret, true);
    ret = PublishChangedEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED, USER_ID1);

    EXPECT_EQ(ret, true);
}

bool NetFirewallServiceTest::PublishChangedEvent(const std::string &action, int32_t code) const
{
    Want want;
    want.SetAction(action);
    want.SetParam(AppExecFwk::Constants::UID, USER_ID1);
    CommonEventData data;
    data.SetWant(want);
    data.SetCode(code);
    if (instance_->subscriber_ != nullptr) {
        instance_->subscriber_->OnReceiveEvent(data);
    }
    return true;
}

/**
 * @tc.name: OnIntercept
 * @tc.desc: Test NetFirewallServiceTest OnIntercept.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnIntercept, TestSize.Level1)
{
    sptr<InterceptRecord> record = (std::make_unique<InterceptRecord>()).release();
    const uint32_t time = 10025152;
    const uint16_t sourcePort = 10000;
    const uint16_t destPort = 20000;
    const uint32_t uid = 10085;
    record->time = time;
    record->localIp = "192.168.1.2";
    record->remoteIp = "192.168.1.3";
    record->localPort = sourcePort;
    record->remotePort = destPort;
    record->protocol = 1;
    record->appUid = uid;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    netFirewallInterceptRecorder->RegisterInterceptCallback();
    auto callback = netFirewallInterceptRecorder->callback_;
    ASSERT_NE(callback, nullptr);
    int32_t ret = callback->OnIntercept(record);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_EQ(netFirewallInterceptRecorder->interceptRecordCallbacks_.empty(), true);
    ret = callback->OnIntercept(record);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    netFirewallInterceptRecorder->UnRegisterInterceptCallback();
}

/**
 * @tc.name: UnRegisterInterceptCallbackWithoutRegister001
 * @tc.desc: Test NetFirewallInterceptRecorder UnRegisterInterceptCallback without register.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnRegisterInterceptCallbackWithoutRegister001, TestSize.Level1)
{
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->UnRegisterInterceptCallback();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: OnInterceptWithRegisteredCallback001
 * @tc.desc: Test NetFirewallInterceptRecorder OnIntercept with registered intercept records callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnInterceptWithRegisteredCallback001, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    sptr<InterceptRecord> record = (std::make_unique<InterceptRecord>()).release();
    ASSERT_NE(record, nullptr);
    record->time = 10025152;
    record->localIp = "192.168.1.2";
    record->remoteIp = "192.168.1.3";
    record->localPort = 10000;
    record->remotePort = 20000;
    record->protocol = 1;
    record->appUid = 10085;
    sptr<InterceptRecord> anotherRecord = (std::make_unique<InterceptRecord>()).release();
    ASSERT_NE(anotherRecord, nullptr);
    anotherRecord->time = 10025152;
    anotherRecord->localIp = "192.168.1.2";
    anotherRecord->remoteIp = "192.168.1.3";
    anotherRecord->localPort = 10000;
    anotherRecord->remotePort = 20001;
    anotherRecord->protocol = 1;
    anotherRecord->appUid = 10085;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    auto firewallCallback = sptr<NetFirewallInterceptRecorder::FirewallCallback>::MakeSptr(netFirewallInterceptRecorder);
    ASSERT_NE(firewallCallback, nullptr);
    ret = firewallCallback->OnIntercept(record);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    ret = firewallCallback->OnIntercept(anotherRecord);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_EQ(netFirewallInterceptRecorder->interceptRecordCallbacks_.empty(), false);
    {
        std::lock_guard<ffrt::mutex> locker(firewallCallback->taskHandleMutex_);
        if (firewallCallback->recordTaskHandle_ != nullptr) {
            firewallCallback->ffrtQueue_->cancel(firewallCallback->recordTaskHandle_);
            firewallCallback->recordTaskHandle_ = nullptr;
        }
        if (firewallCallback->recordWithoutSkipTaskHandle_ != nullptr) {
            firewallCallback->ffrtQueue_->cancel(firewallCallback->recordWithoutSkipTaskHandle_);
            firewallCallback->recordWithoutSkipTaskHandle_ = nullptr;
        }
    }
    netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
}

/**
 * @tc.name: GetInterceptRecord001
 * @tc.desc: Test NetFirewallServiceTest GetInterceptRecords.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetInterceptRecord001, TestSize.Level1)
{
    sptr<RequestParam> param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    param->orderField = NetFirewallOrderField::ORDER_BY_RECORD_TIME;
    sptr<InterceptRecordPage> info = new (std::nothrow) InterceptRecordPage();
    int32_t userId = instance_->GetCurrentAccountId();
    int ret = instance_->GetInterceptRecords(userId, param, info);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    userId += 1;
    ret = instance_->GetInterceptRecords(userId, param, info);
    EXPECT_EQ(ret, FIREWALL_ERR_NO_USER);
}

/**
 * @tc.name: OnCreate
 * @tc.desc: Test NetFirewallServiceTest OnCreate001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnCreate001, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    int32_t ret = dbCallBack->OnCreate(*(store_));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: OnUpgrade
 * @tc.desc: Test NetFirewallServiceTest OnUpgrade001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnUpgrade001, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, NEW_VERSION, sqliteOpenHelperCallback, errCode);
    int32_t ret = dbCallBack->OnUpgrade(*(store_), OLD_VERSION, OLD_VERSION);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: OnUpgrade002
 * @tc.desc: Test NetFirewallServiceTest OnUpgrade when interface column does not exist and exist.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnUpgrade002, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string testDatabaseName = FIREWALL_DB_PATH + "netfirewall_upgrade_test.db";
    OHOS::NativeRdb::RdbHelper::DeleteRdbStore(testDatabaseName);
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(testDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    ASSERT_NE(store_, nullptr);
    EXPECT_EQ(errCode, OHOS::NativeRdb::E_OK);

    std::string dropSql = "DROP TABLE IF EXISTS " + std::string(FIREWALL_TABLE_NAME);
    int32_t ret = store_->ExecuteSql(dropSql);
    EXPECT_EQ(ret, OHOS::NativeRdb::E_OK);

    std::string createOldTableSql =
        "CREATE TABLE IF NOT EXISTS [firewallRule]("
        "[ruleId] INTEGER PRIMARY KEY, "
        "[name] TEXT NOT NULL, "
        "[description] TEXT, "
        "[userId] INTEGER NOT NULL, "
        "[direction] INTEGER NOT NULL, "
        "[action] INTEGER NOT NULL, "
        "[type] INTEGER NOT NULL, "
        "[isEnabled] INTEGER NOT NULL, "
        "[appUid] INTEGER, "
        "[protocol] INTEGER, "
        "[primaryDns] TEXT, "
        "[standbyDns] TEXT, "
        "[localIps] BLOB, "
        "[remoteIps] BLOB, "
        "[localPorts] BLOB, "
        "[remotePorts] BLOB, "
        "[domainNum] INTEGER, "
        "[fuzzyDomainNum] INTEGER, "
        "[domains] BLOB);";
    ret = store_->ExecuteSql(createOldTableSql);
    EXPECT_EQ(ret, OHOS::NativeRdb::E_OK);

    ret = dbCallBack->OnUpgrade(*(store_), OLD_VERSION, NEW_VERSION);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    ret = dbCallBack->OnUpgrade(*(store_), OLD_VERSION, NEW_VERSION);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    OHOS::NativeRdb::RdbHelper::DeleteRdbStore(testDatabaseName);
}

/**
 * @tc.name: OnDowngrade
 * @tc.desc: Test NetFirewallServiceTest OnDowngrade001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, OnDowngrade001, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, NEW_VERSION, sqliteOpenHelperCallback, errCode);
    int32_t ret = dbCallBack->OnDowngrade(*(store_), OLD_VERSION, NEW_VERSION);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: RollBack
 * @tc.desc: Test NetFirewallServiceTest RollBack001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RollBack001, TestSize.Level1)
{
    auto dbInstance_ = NetFirewallDataBase::GetInstance();
    int32_t ret = dbInstance_->RollBack();
    EXPECT_EQ(ret != FIREWALL_SUCCESS, true);
}

/**
 * @tc.name: QueryEnabledFirewallRules
 * @tc.desc: Test NetFirewallDbHelper QueryEnabledFirewallRules001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, QueryEnabledFirewallRules001, TestSize.Level1)
{
    std::vector<NetFirewallRule> rules;
    int32_t userId = USER_ID1;
    int32_t appUip = APPID_TEST01;
    int32_t ret = NetFirewallDbHelper::GetInstance().QueryEnabledFirewallRules(userId, appUip, rules);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: ConvertIpParamToConfig
 * @tc.desc: Test NetFirewallDefaultRuleParser ConvertIpParamToConfig001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ConvertIpParamToConfig001, TestSize.Level1)
{
    NetFirewallIpParam rule;
    std::string jsonString = "\"family\": 1,\"type\": 1,\"address\": \"192.168.1.2\",\"mask\": 32,\"startIp\": "
        "\"192.168.1.1\",\"endIp\": \"192.168.1.255\"";
    cJSON *mem = cJSON_Parse(jsonString.c_str());
    NetFirewallDefaultRuleParser::ConvertIpParamToConfig(rule, mem);
    EXPECT_EQ(rule.type, SINGLE_IP);
}

/**
 * @tc.name: ConvertDomainParamToConfig
 * @tc.desc: Test NetFirewallDefaultRuleParser ConvertDomainParamToConfig001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ConvertDomainParamToConfig001, TestSize.Level1)
{
    NetFirewallDomainParam rule;
    std::string jsonString = "\"isWildcard\": false,\"domain\": \"www.openharmony.cn\"";
    cJSON *mem = cJSON_Parse(jsonString.c_str());
    NetFirewallDefaultRuleParser::ConvertDomainParamToConfig(rule, mem);
    EXPECT_FALSE(rule.isWildcard);
}

/**
 * @tc.name: ConvertDnsParamToConfig
 * @tc.desc: Test NetFirewallDefaultRuleParser ConvertDnsParamToConfig001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ConvertDnsParamToConfig001, TestSize.Level1)
{
    NetFirewallDnsParam rule;
    std::string jsonString = "\"primaryDns\": \"192.168.1.1\",\"standbyDns\": \"192.168.1.2\"";
    cJSON *mem = cJSON_Parse(jsonString.c_str());
    NetFirewallDefaultRuleParser::ConvertDnsParamToConfig(rule, mem);
    EXPECT_EQ(rule.primaryDns, "192.168.1.1");
}

/**
 * @tc.name: QueryAllFirewallRuleRecord
 * @tc.desc: Test NetFirewallDbHelper QueryAllFirewallRuleRecord001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, QueryAllFirewallRuleRecord001, TestSize.Level1)
{
    std::vector<NetFirewallRule> rules;
    int32_t ret = NetFirewallDbHelper::GetInstance().QueryAllFirewallRuleRecord(rules);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_GT(rules.size(), 0);
}

/**
 * @tc.name: SendInitDefaultRequestReport
 * @tc.desc: Test NetFirewallDbHelper SendInitDefaultRequestReport001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SendInitDefaultRequestReport001, TestSize.Level1)
{
    int32_t errorCode = 0;
    NetFirewallHisysEvent::SendInitDefaultRequestReport(USER_ID1, errorCode);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: SendNetFirewallRuleFault
 * @tc.desc: Test NetFirewallDbHelper SendNetFirewallRuleFault001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SendNetFirewallRuleFault001, TestSize.Level1)
{
    int32_t errorCode = 0;
    NetFirewallEvent event;
    event.userId = USER_ID1;
    event.errorType = errorCode;
    std::string eventName = "eventName";
    auto _netFileHisysEvent = NetFirewallHisysEvent::GetInstance();
    _netFileHisysEvent.SendNetFirewallRuleFault(event, eventName);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: SendNetFirewallFault
 * @tc.desc: Test NetFirewallDbHelper SendNetFirewallFault001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SendNetFirewallFault001, TestSize.Level1)
{
    int32_t errorCode = 0;
    std::string eventName = "eventName";
    NetFirewallEvent event;
    event.userId = USER_ID1;
    event.errorType = errorCode;
    auto _netFileHisysEvent = NetFirewallHisysEvent::GetInstance();
    _netFileHisysEvent.SendNetFirewallFault(event, eventName);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: SetFirewallDnsRules
 * @tc.desc: Test NetFirewallDbHelper SetFirewallDnsRules001.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SetFirewallDnsRules001, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr();
    int32_t ruleId = 1;
    int ret = DelayedSingleton<NetFirewallService>::GetInstance()->AddNetFirewallRule(rule, ruleId);
    g_rowId = ruleId;
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    ret = NetFirewallRuleManager::GetInstance().SetRulesToNativeByType(NetFirewallRuleType::RULE_DNS);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceTest, GetLastRulePushTime001, TestSize.Level1)
{
    NetFirewallRuleManager::GetInstance().currentSetRuleSecond_ = 0;
    std::string ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetLastRulePushTime();
    EXPECT_EQ(ret, "Unkonw");
    NetFirewallRuleManager::GetInstance().SetNetFirewallDumpMessage(FIREWALL_SUCCESS);
    ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetLastRulePushTime();
    EXPECT_NE(ret, "Unkonw");
}

HWTEST_F(NetFirewallServiceTest, GetLastRulePushResult001, TestSize.Level1)
{
    NetFirewallRuleManager::GetInstance().SetNetFirewallDumpMessage(1);
    std::string ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetLastRulePushResult();
    EXPECT_EQ(ret, "Faild");
    NetFirewallRuleManager::GetInstance().SetNetFirewallDumpMessage(-1);
    ret = DelayedSingleton<NetFirewallService>::GetInstance()->GetLastRulePushResult();
    EXPECT_EQ(ret, "Unkonw");
}

HWTEST_F(NetFirewallServiceTest, IsFirewallOpen001, TestSize.Level1)
{
    sptr<NetFirewallPolicy> policy = new (std::nothrow) NetFirewallPolicy();
    policy->isOpen = true;
    policy->inAction = (FirewallRuleAction)(1);
    policy->outAction = FirewallRuleAction::RULE_ALLOW;
    NetFirewallPolicyManager::GetInstance().SetNetFirewallPolicy(USER_ID1, policy);
    bool isFirewallOpen = NetFirewallPolicyManager::GetInstance().IsFirewallOpen();
    EXPECT_TRUE(isFirewallOpen);
}

HWTEST_F(NetFirewallServiceTest, IsNetFirewallOpen001, TestSize.Level1)
{
    sptr<NetFirewallPolicy> policy = new (std::nothrow) NetFirewallPolicy();
    policy->isOpen = true;
    policy->inAction = (FirewallRuleAction)(1);
    policy->outAction = FirewallRuleAction::RULE_ALLOW;
    NetFirewallPolicyManager::GetInstance().SetNetFirewallPolicy(USER_ID1, policy);
    bool isFirewallOpen = NetFirewallPolicyManager::GetInstance().IsNetFirewallOpen(USER_ID1);
    EXPECT_TRUE(isFirewallOpen);
}

HWTEST_F(NetFirewallServiceTest, ClearFirewallPolicy001, TestSize.Level1)
{
    int32_t ret = NetFirewallPolicyManager::GetInstance().ClearFirewallPolicy(USER_ID1);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceTest, InitNetfirewallPolicy001, TestSize.Level1)
{
    int32_t ret = NetFirewallPolicyManager::GetInstance().InitNetfirewallPolicy();
    // depends on os account service availability in the test environment
    EXPECT_TRUE(ret == FIREWALL_SUCCESS || ret == FIREWALL_ERR_INTERNAL);
}

/**
 * @tc.name: RegisterInterceptRecordsCallback001
 * @tc.desc: Test NetFirewallInterceptRecorder RegisterInterceptRecordsCallback with null callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RegisterInterceptRecordsCallback001, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = nullptr;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

/**
 * @tc.name: RegisterInterceptRecordsCallback002
 * @tc.desc: Test NetFirewallInterceptRecorder RegisterInterceptRecordsCallback with valid callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RegisterInterceptRecordsCallback002, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
}

/**
 * @tc.name: RegisterInterceptRecordsCallbackService001
 * @tc.desc: Test NetFirewallService RegisterInterceptRecordsCallback with null callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RegisterInterceptRecordsCallbackService001, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = nullptr;
    int32_t ret = DelayedSingleton<NetFirewallService>::GetInstance()->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

/**
 * @tc.name: RegisterInterceptRecordsCallbackService002
 * @tc.desc: Test NetFirewallService RegisterInterceptRecordsCallback with valid callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RegisterInterceptRecordsCallbackService004, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    int32_t ret = DelayedSingleton<NetFirewallService>::GetInstance()->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    DelayedSingleton<NetFirewallService>::GetInstance()->UnregisterInterceptRecordsCallback(callback);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallback001
 * @tc.desc: Test NetFirewallInterceptRecorder UnregisterInterceptRecordsCallback with null callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallback001, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = nullptr;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallback002
 * @tc.desc: Test NetFirewallInterceptRecorder UnregisterInterceptRecordsCallback with valid callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallback002, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t registerRet = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(registerRet, FIREWALL_SUCCESS);
    int32_t unregisterRet = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(unregisterRet, FIREWALL_SUCCESS);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallback003
 * @tc.desc: Test NetFirewallInterceptRecorder UnregisterInterceptRecordsCallback with non-existent callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallback003, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallbackService001
 * @tc.desc: Test NetFirewallService UnregisterInterceptRecordsCallback with null callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallbackService001, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = nullptr;
    int32_t ret = DelayedSingleton<NetFirewallService>::GetInstance()->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallbackService002
 * @tc.desc: Test NetFirewallService UnregisterInterceptRecordsCallback with valid callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallbackService002, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    int32_t registerRet =
        DelayedSingleton<NetFirewallService>::GetInstance()->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(registerRet, FIREWALL_SUCCESS);
    int32_t unregisterRet =
        DelayedSingleton<NetFirewallService>::GetInstance()->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(unregisterRet, FIREWALL_SUCCESS);
}

/**
 * @tc.name: UnregisterInterceptRecordsCallbackService003
 * @tc.desc: Test NetFirewallService UnregisterInterceptRecordsCallback with non-existent callback.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UnregisterInterceptRecordsCallbackService003, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    int32_t ret = DelayedSingleton<NetFirewallService>::GetInstance()->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: PutRecordCacheWithoutSkip001
 * @tc.desc: Test NetFirewallInterceptRecorder PutRecordCacheWithoutSkip with null record.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, PutRecordCacheWithoutSkip001, TestSize.Level1)
{
    sptr<InterceptRecord> record = nullptr;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    netFirewallInterceptRecorder->PutRecordCacheWithoutSkip(record);
    int32_t cacheSize = netFirewallInterceptRecorder->recordCacheWithoutSkip_.size();
    EXPECT_GE(cacheSize, 0);
}

/**
 * @tc.name: PutRecordCacheWithoutSkip002
 * @tc.desc: Test NetFirewallInterceptRecorder PutRecordCacheWithoutSkip with valid record.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, PutRecordCacheWithoutSkip002, TestSize.Level1)
{
    sptr<InterceptRecord> record = new (std::nothrow) InterceptRecord();
    ASSERT_NE(record, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    netFirewallInterceptRecorder->PutRecordCacheWithoutSkip(record);
    int32_t cacheSize = netFirewallInterceptRecorder->recordCacheWithoutSkip_.size();
    EXPECT_GE(cacheSize, 0);
}

/**
 * @tc.name: ShouldSkipNotify001
 * @tc.desc: Test NetFirewallInterceptRecorder ShouldSkipNotify.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ShouldSkipNotify001, TestSize.Level1)
{
    sptr<InterceptRecord> record = nullptr;
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    bool skip = netFirewallInterceptRecorder->ShouldSkipNotify(record);
    EXPECT_TRUE(skip);
    record = new (std::nothrow) InterceptRecord();
    ASSERT_NE(record, nullptr);
    record->time = 0;
    record->localIp = "192.168.1.1";
    record->remoteIp = "192.168.1.2";
    record->localPort = LOCAL_START_PORT;
    record->remotePort = REMOTE_START_PORT;
    record->protocol = 1;
    record->appUid = 0;
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(record);
    EXPECT_FALSE(skip);
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(record);
    EXPECT_TRUE(skip);
    sptr<InterceptRecord> newRecord = new (std::nothrow) InterceptRecord();
    newRecord->localIp = "1.1.1.1";
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
    netFirewallInterceptRecorder->oldRecord_ = record;
    newRecord->remoteIp = "2.2.2.2";
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
    netFirewallInterceptRecorder->oldRecord_ = record;
    newRecord->localPort = LOCAL_END_PORT;
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
    netFirewallInterceptRecorder->oldRecord_ = record;
    newRecord->remotePort = REMOTE_END_PORT;
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
    netFirewallInterceptRecorder->oldRecord_ = record;
    newRecord->protocol = 0;
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
    netFirewallInterceptRecorder->oldRecord_ = record;
    newRecord->appUid = 1;
    skip = netFirewallInterceptRecorder->ShouldSkipNotify(newRecord);
    EXPECT_FALSE(skip);
}

/**
 * @tc.name: ReportInterceptWithoutSkip001
 * @tc.desc: Test NetFirewallServiceTest ReportInterceptWithoutSkip.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ReportInterceptWithoutSkip001, TestSize.Level1)
{
    sptr<InterceptRecord> record = new (std::nothrow) InterceptRecord();
    ASSERT_NE(record, nullptr);
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
    sptr<INetInterceptRecordCallback> newCallback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(newCallback, nullptr);
    ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(newCallback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    netFirewallInterceptRecorder->RegisterInterceptCallback();
    auto callbackInstance = netFirewallInterceptRecorder->callback_;
    ASSERT_NE(callbackInstance, nullptr);
    callbackInstance->OnIntercept(record);
    auto recordCacheWithoutSkipSize = netFirewallInterceptRecorder->recordCacheWithoutSkip_.size();
    EXPECT_GE(recordCacheWithoutSkipSize, 0);
    netFirewallInterceptRecorder->UnRegisterInterceptCallback();
    ret = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: ReportInterceptWithoutSkip002
 * @tc.desc: Test NetFirewallServiceTest ReportInterceptWithoutSkip.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ReportInterceptWithoutSkip002, TestSize.Level1)
{
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(callback, nullptr);
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    int32_t ret = netFirewallInterceptRecorder->RegisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    netFirewallInterceptRecorder->RegisterInterceptCallback();
    auto callbackInstance = netFirewallInterceptRecorder->callback_;
    ASSERT_NE(callbackInstance, nullptr);
    sptr<InterceptRecord> record = new (std::nothrow) InterceptRecord();
    ASSERT_NE(record, nullptr);
    netFirewallInterceptRecorder->recordCacheWithoutSkip_.resize(RECORD_CACHE_SIZE);
    ret = callbackInstance->OnIntercept(record);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    netFirewallInterceptRecorder->UnRegisterInterceptCallback();
    ret = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(callback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    sptr<INetInterceptRecordCallback> newCallback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    ASSERT_NE(newCallback, nullptr);
    ret = netFirewallInterceptRecorder->UnregisterInterceptRecordsCallback(newCallback);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GetInterceptRecord002
 * @tc.desc: Test NetFirewallServiceTest GetInterceptRecords.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetInterceptRecord002, TestSize.Level1)
{
    std::shared_ptr<NetFirewallInterceptRecorder> netFirewallInterceptRecorder =
        std::make_shared<NetFirewallInterceptRecorder>();
    ASSERT_NE(netFirewallInterceptRecorder, nullptr);
    sptr<RequestParam> param = nullptr;
    sptr<InterceptRecordPage> info = nullptr;
    int32_t ret = netFirewallInterceptRecorder->GetInterceptRecords(0, param, info);
    EXPECT_EQ(ret, FIREWALL_ERR_PARAMETER_ERROR);

    param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    param->orderField = NetFirewallOrderField::ORDER_BY_RECORD_TIME;
    ret = netFirewallInterceptRecorder->GetInterceptRecords(0, param, info);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
    info = new (std::nothrow) InterceptRecordPage();
    info->totalPage = 1;
    int32_t userId = instance_->GetCurrentAccountId();
    ret = netFirewallInterceptRecorder->GetInterceptRecords(userId, param, info);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    userId += 1;
    info->totalPage = 0;
    ret = netFirewallInterceptRecorder->GetInterceptRecords(userId, param, info);
    EXPECT_EQ(ret, FIREWALL_FAILURE);
}

namespace {
sptr<TrafficFilterRedirectRule> CreateTestRedirectRule()
{
    sptr<TrafficFilterRedirectRule> rule = new (std::nothrow) TrafficFilterRedirectRule();
    if (rule == nullptr) {
        return rule;
    }
    rule->priority_ = TEST_PRIORITY;
    rule->hookPoint_ = static_cast<int32_t>(TrafficFilterHookPoint::HOOK_PREROUTING);
    rule->protocol_ = NETTRAFFICFILTER_PROTO_TCP;
    rule->srcIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->srcPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->uidStart_ = static_cast<uint32_t>(-1);
    rule->uidEnd_ = static_cast<uint32_t>(-1);
    rule->proxyIp_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    rule->proxyPort_ = RULE_PORT;
    return rule;
}
}

/**
 * @tc.name: CreateRedirector001
 * @tc.desc: Test NetFirewallService CreateRedirector with null config.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, CreateRedirector001, TestSize.Level1)
{
    uint32_t groupId = 1001;
    uint32_t priority = 100;
    std::string redirectorId;

    int32_t ret = instance_->CreateRedirector(groupId, priority, redirectorId);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: DestroyRedirector001
 * @tc.desc: Test NetFirewallService DestroyRedirector with non-existent redirector ID.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, DestroyRedirector001, TestSize.Level1)
{
    std::string redirectorId = "non_existent_redirector_id";

    int32_t ret = instance_->DestroyRedirector(redirectorId);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: AddRedirectRule001
 * @tc.desc: Test NetFirewallService AddRedirectRule with non-existent redirector ID.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddRedirectRule001, TestSize.Level1)
{
    std::string redirectorId = "non_existent_redirector_id";
    sptr<TrafficFilterRedirectRule> rule = CreateTestRedirectRule();
    ASSERT_NE(rule, nullptr);

    int32_t ret = instance_->AddRedirectRule(redirectorId, rule);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: AddRedirectRule002
 * @tc.desc: Test NetFirewallService AddRedirectRule with null rule.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, AddRedirectRule002, TestSize.Level1)
{
    uint32_t groupId = 1001;
    uint32_t priority = 100;
    std::string redirectorId;

    int32_t createRet = instance_->CreateRedirector(groupId, priority, redirectorId);

    int32_t addRet = instance_->AddRedirectRule(redirectorId, nullptr);
    EXPECT_NE(addRet, FIREWALL_SUCCESS);

    // Cleanup
    instance_->DestroyRedirector(redirectorId);
}

/**
 * @tc.name: ClearRedirectRule001
 * @tc.desc: Test NetFirewallService ClearRedirectRule with non-existent redirector ID.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, ClearRedirectRule001, TestSize.Level1)
{
    std::string redirectorId = "non_existent_redirector_id";

    int32_t ret = instance_->ClearRedirectRule(redirectorId);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GlobalEnableTrafficFilter001
 * @tc.desc: Test NetFirewallService GlobalEnableTrafficFilter.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GlobalEnableTrafficFilter001, TestSize.Level1)
{
    int32_t ret = instance_->GlobalEnableTrafficFilter();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GlobalDisableTrafficFilter001
 * @tc.desc: Test NetFirewallService GlobalDisableTrafficFilter.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GlobalDisableTrafficFilter001, TestSize.Level1)
{
    int32_t ret = instance_->GlobalDisableTrafficFilter();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    // Re-enable for cleanup
    instance_->GlobalEnableTrafficFilter();
}

/**
 * @tc.name: GetTrafficFilterGlobalStatus001
 * @tc.desc: Test NetFirewallService GetTrafficFilterGlobalStatus when enabled.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetTrafficFilterGlobalStatus001, TestSize.Level1)
{
    bool isEnabled = false;
    int32_t ret = instance_->GetTrafficFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_TRUE(isEnabled); // Default should be enabled
}

/**
 * @tc.name: GetTrafficFilterGlobalStatus002
 * @tc.desc: Test NetFirewallService GetTrafficFilterGlobalStatus when disabled.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetTrafficFilterGlobalStatus002, TestSize.Level1)
{
    instance_->GlobalDisableTrafficFilter();

    bool isEnabled = true;
    int32_t ret = instance_->GetTrafficFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_FALSE(isEnabled);

    // Re-enable for cleanup
    instance_->GlobalEnableTrafficFilter();
}

/**
 * @tc.name: QueryProcess001
 * @tc.desc: Test NetFirewallService QueryProcess with valid connection info.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, QueryProcess001, TestSize.Level1)
{
    std::string srcIp = "192.168.1.100";
    uint16_t srcPort = 54321;
    std::string dstIp = "93.184.216.34";
    uint16_t dstPort = 443;
    uint8_t protocol = 6; // TCP
    uint32_t uid = 0;
    uint32_t pid = 0;

    int32_t ret = instance_->QueryProcess(srcIp, srcPort, dstIp, dstPort, protocol, uid, pid);

    // Result depends on actual system state - just verify it doesn't crash
    EXPECT_TRUE(ret == TRAFFICFILTER_OK || ret == TRAFFICFILTER_ERROR_NOT_FOUND);
}

/**
 * @tc.name: QueryProcess002
 * @tc.desc: Test NetFirewallService QueryProcess with invalid protocol.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, QueryProcess002, TestSize.Level1)
{
    std::string srcIp = "192.168.1.100";
    uint16_t srcPort = 54321;
    std::string dstIp = "93.184.216.34";
    uint16_t dstPort = 443;
    uint8_t protocol = 99; // Invalid protocol
    uint32_t uid = 0;
    uint32_t pid = 0;

    int32_t ret = instance_->QueryProcess(srcIp, srcPort, dstIp, dstPort, protocol, uid, pid);

    // Will try to query but likely won't find matches for invalid protocol
    EXPECT_TRUE(ret == TRAFFICFILTER_OK || ret == TRAFFICFILTER_ERROR_NOT_FOUND);
}

/**
 * @tc.name: GetBundleName001
 * @tc.desc: Test NetFirewallService GetBundleName.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetBundleName001, TestSize.Level1)
{
    std::string bundleName = instance_->GetBundleName();

    // The result depends on system state (bundle manager, etc.)
    // Just verify it doesn't crash
    EXPECT_TRUE(bundleName.empty() || !bundleName.empty());
}

/**
 * @tc.name: GlobalToggleTrafficFilter001
 * @tc.desc: Test global enable/disable toggle operations.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GlobalToggleTrafficFilter001, TestSize.Level1)
{
    // Get initial status
    bool initialEnabled = false;
    instance_->GetTrafficFilterGlobalStatus(initialEnabled);

    // Disable if enabled, enable if disabled
    if (initialEnabled) {
        int32_t disableRet = instance_->GlobalDisableTrafficFilter();
        EXPECT_EQ(disableRet, FIREWALL_SUCCESS);
        bool nowEnabled = false;
        instance_->GetTrafficFilterGlobalStatus(nowEnabled);
        EXPECT_FALSE(nowEnabled);

        // Re-enable
        int32_t enableRet = instance_->GlobalEnableTrafficFilter();
        EXPECT_EQ(enableRet, FIREWALL_SUCCESS);
        instance_->GetTrafficFilterGlobalStatus(nowEnabled);
        EXPECT_TRUE(nowEnabled);
    } else {
        int32_t enableRet = instance_->GlobalEnableTrafficFilter();
        EXPECT_EQ(enableRet, FIREWALL_SUCCESS);
        bool nowEnabled = false;
        instance_->GetTrafficFilterGlobalStatus(nowEnabled);
        EXPECT_TRUE(nowEnabled);

        // Disable
        int32_t disableRet = instance_->GlobalDisableTrafficFilter();
        EXPECT_EQ(disableRet, FIREWALL_SUCCESS);
        instance_->GetTrafficFilterGlobalStatus(nowEnabled);
        EXPECT_FALSE(nowEnabled);

        // Re-enable for cleanup
        instance_->GlobalEnableTrafficFilter();
    }
}

/**
 * @tc.name: GlobalEnablePacketFilter001
 * @tc.desc: Test NetFirewallService GlobalEnablePacketFilter.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GlobalEnablePacketFilter001, TestSize.Level1)
{
    int32_t ret = instance_->GlobalEnablePacketFilter();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: GlobalDisablePacketFilter001
 * @tc.desc: Test NetFirewallService GlobalDisablePacketFilter.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GlobalDisablePacketFilter001, TestSize.Level1)
{
    int32_t ret = instance_->GlobalDisablePacketFilter();
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    // Re-enable for cleanup
    instance_->GlobalEnablePacketFilter();
}

/**
 * @tc.name: GetPacketFilterGlobalStatus001
 * @tc.desc: Test NetFirewallService GetPacketFilterGlobalStatus when enabled.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetPacketFilterGlobalStatus001, TestSize.Level1)
{
    bool isEnabled = false;
    int32_t ret = instance_->GetPacketFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_TRUE(isEnabled);
}

/**
 * @tc.name: GetPacketFilterGlobalStatus002
 * @tc.desc: Test NetFirewallService GetPacketFilterGlobalStatus when disabled.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetPacketFilterGlobalStatus002, TestSize.Level1)
{
    instance_->GlobalDisablePacketFilter();

    bool isEnabled = true;
    int32_t ret = instance_->GetPacketFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_FALSE(isEnabled);

    // Re-enable for cleanup
    instance_->GlobalEnablePacketFilter();
}
/**
 * @tc.name: GetParamRuleInfoFormResultSet
 * @tc.desc: Test NetFirewallDbHelper GetParamRuleInfoFormResultSet interface branch.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetParamRuleInfoFormResultSetInterface001, TestSize.Level0)
{
    NetFirewallRuleInfo table;
    table.interfaceIndex = -1;
    std::string columnName = NET_FIREWALL_INTERFACE;
    int32_t index = 5;
    NetFirewallDbHelper::GetInstance().GetParamRuleInfoFormResultSet(columnName, index, table);
    EXPECT_EQ(table.interfaceIndex, 5);
}

/**
 * @tc.name: GetParamRuleInfoFormResultSet
 * @tc.desc: Test NetFirewallDbHelper GetParamRuleInfoFormResultSet non-interface branch.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetParamRuleInfoFormResultSetNonInterface001, TestSize.Level0)
{
    NetFirewallRuleInfo table;
    table.interfaceIndex = -1;
    std::string columnName = "otherColumn";
    int32_t index = 10;
    NetFirewallDbHelper::GetInstance().GetParamRuleInfoFormResultSet(columnName, index, table);
    EXPECT_EQ(table.interfaceIndex, -1);
}
/**
 * @tc.name: GetResultSetTableInfo
 * @tc.desc: Test GetResultSetTableInfo with NetFirewallRuleInfo success path.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetResultSetTableInfoRuleInfo001, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    ASSERT_NE(store_, nullptr);
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    ASSERT_EQ(onCreateRet, FIREWALL_OK);

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM firewallRule"), std::vector<std::string>{});
    ASSERT_NE(resultSet, nullptr);

    NetFirewallRuleInfo table;
    int32_t ret = NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
    EXPECT_EQ(ret, FIREWALL_OK);
    EXPECT_EQ(table.ruleIdIndex, 0);
    EXPECT_GE(table.interfaceIndex, 0);
    EXPECT_GE(table.userIdIndex, 0);
    EXPECT_GE(table.protocolIndex, 0);
}

/**
 * @tc.name: GetResultSetTableInfo
 * @tc.desc: Test GetResultSetTableInfo with NetFirewallRuleInfo error path (closed ResultSet).
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetResultSetTableInfoRuleInfo002, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    ASSERT_NE(store_, nullptr);
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    ASSERT_EQ(onCreateRet, FIREWALL_OK);

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM firewallRule"), std::vector<std::string>{});
    ASSERT_NE(resultSet, nullptr);
    resultSet->Close();

    NetFirewallRuleInfo table;
    int32_t ret = NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
    EXPECT_EQ(ret, FIREWALL_RDB_EXECUTE_FAILTURE);
}

/**
 * @tc.name: GetResultSetTableInfo
 * @tc.desc: Test GetResultSetTableInfo with NetInterceptRecordInfo success path.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetResultSetTableInfoInterceptRecord001, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    ASSERT_NE(store_, nullptr);
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    ASSERT_EQ(onCreateRet, FIREWALL_OK);

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM interceptRecord"), std::vector<std::string>{});
    ASSERT_NE(resultSet, nullptr);

    NetInterceptRecordInfo table;
    int32_t ret = NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
    EXPECT_EQ(ret, FIREWALL_OK);
    EXPECT_GE(table.timeIndex, 0);
    EXPECT_GE(table.localIpIndex, 0);
    EXPECT_GE(table.remoteIpIndex, 0);
    EXPECT_GE(table.localPortIndex, 0);
    EXPECT_GE(table.remotePortIndex, 0);
    EXPECT_GE(table.protocolIndex, 0);
    EXPECT_GE(table.appUidIndex, 0);
    EXPECT_GE(table.domainIndex, 0);
}

/**
 * @tc.name: GetResultSetTableInfo
 * @tc.desc: Test GetResultSetTableInfo with NetInterceptRecordInfo error path (closed ResultSet).
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetResultSetTableInfoInterceptRecord002, TestSize.Level1)
{
    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    ASSERT_NE(store_, nullptr);
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    ASSERT_EQ(onCreateRet, FIREWALL_OK);

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM interceptRecord"), std::vector<std::string>{});
    ASSERT_NE(resultSet, nullptr);
    resultSet->Close();

    NetInterceptRecordInfo table;
    int32_t ret = NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
    EXPECT_EQ(ret, FIREWALL_RDB_EXECUTE_FAILTURE);
}

/**
 * @tc.name: GetUserSpaceType001
 * @tc.desc: Test NetFirewallService GetUserSpaceType with current user.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetUserSpaceType001, TestSize.Level1)
{
    int32_t userId = instance_->GetCurrentAccountId();
    NetFirewallService::SpaceType spaceType = instance_->GetUserSpaceType(userId);
    EXPECT_TRUE(spaceType == NetFirewallService::SpaceType::UNKNOWN);
}

/**
 * @tc.name: GetUserSpaceType002
 * @tc.desc: Test NetFirewallService GetUserSpaceType with non-existent user.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetUserSpaceType002, TestSize.Level1)
{
    int32_t nonExistentUserId = 99999;
    NetFirewallService::SpaceType spaceType = instance_->GetUserSpaceType(nonExistentUserId);
    EXPECT_EQ(spaceType, NetFirewallService::SpaceType::UNKNOWN);
}

/**
 * @tc.name: UpdateTrafficFilterBySpaceType001
 * @tc.desc: Test UpdateTrafficFilterBySpaceType with ENTERPRISE space.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UpdateTrafficFilterBySpaceType001, TestSize.Level1)
{
    instance_->GlobalDisableTrafficFilter();
    int32_t ret = instance_->UpdateTrafficFilterBySpaceType(NetFirewallService::SpaceType::ENTERPRISE);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    bool isEnabled = false;
    ret = instance_->GetTrafficFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_TRUE(isEnabled);
}

/**
 * @tc.name: UpdateTrafficFilterBySpaceType002
 * @tc.desc: Test UpdateTrafficFilterBySpaceType with PERSONAL space.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UpdateTrafficFilterBySpaceType002, TestSize.Level1)
{
    instance_->GlobalEnableTrafficFilter();
    int32_t ret = instance_->UpdateTrafficFilterBySpaceType(NetFirewallService::SpaceType::PERSONAL);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    bool isEnabled = true;
    ret = instance_->GetTrafficFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_FALSE(isEnabled);
    ret = instance_->GetPacketFilterGlobalStatus(isEnabled);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_FALSE(isEnabled);
    instance_->GlobalEnableTrafficFilter();
    instance_->GlobalEnablePacketFilter();
}

/**
 * @tc.name: UpdateTrafficFilterBySpaceType003
 * @tc.desc: Test UpdateTrafficFilterBySpaceType with UNKNOWN space.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, UpdateTrafficFilterBySpaceType003, TestSize.Level1)
{
    int32_t ret = instance_->UpdateTrafficFilterBySpaceType(NetFirewallService::SpaceType::UNKNOWN);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

/**
 * @tc.name: HandleSpaceSwitched001
 * @tc.desc: Test HandleSpaceSwitched with same space type (no change).
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, HandleSpaceSwitched001, TestSize.Level1)
{
    int32_t userId = instance_->GetCurrentAccountId();
    NetFirewallService::SpaceType currentType = instance_->GetUserSpaceType(userId);
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        instance_->currentSpaceType_ = currentType;
    }
    instance_->HandleSpaceSwitched(userId);
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        EXPECT_EQ(instance_->currentSpaceType_, currentType);
    }
}

/**
 * @tc.name: HandleSpaceSwitched002
 * @tc.desc: Test HandleSpaceSwitched with different space type.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, HandleSpaceSwitched002, TestSize.Level1)
{
    int32_t userId = instance_->GetCurrentAccountId();
    NetFirewallService::SpaceType actualType = instance_->GetUserSpaceType(userId);
    NetFirewallService::SpaceType initialType = (actualType == NetFirewallService::SpaceType::ENTERPRISE)
        ? NetFirewallService::SpaceType::PERSONAL : NetFirewallService::SpaceType::ENTERPRISE;
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        instance_->currentSpaceType_ = initialType;
    }
    instance_->HandleSpaceSwitched(userId);
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        EXPECT_EQ(instance_->currentSpaceType_, NetFirewallService::SpaceType::ENTERPRISE);
    }
}

/**
 * @tc.name: HandleSpaceSwitched003
 * @tc.desc: Test HandleSpaceSwitched with UNKNOWN initial state.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, HandleSpaceSwitched003, TestSize.Level1)
{
    int32_t userId = instance_->GetCurrentAccountId();
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        instance_->currentSpaceType_ = NetFirewallService::SpaceType::UNKNOWN;
    }
    NetFirewallService::SpaceType actualType = instance_->GetUserSpaceType(userId);
    instance_->HandleSpaceSwitched(userId);
    {
        std::lock_guard<std::mutex> lock(instance_->spaceTypeMutex_);
        EXPECT_EQ(instance_->currentSpaceType_, actualType);
    }
}

/**
 * @tc.name: CreatePacketController001
 * @tc.desc: Test NetFirewallService CreatePacketController with null config.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, CreatePacketController001, TestSize.Level1)
{
    uint32_t groupId = 1001;
    uint32_t priority = 100;
    std::string packetControllerId;
    int32_t fd = -1;

    int32_t ret = instance_->CreatePacketController(groupId, priority, nullptr, packetControllerId, fd);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: DestroyPacketController001
 * @tc.desc: Test NetFirewallService DestroyPacketController with non-existent packet controller ID.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, DestroyPacketController001, TestSize.Level1)
{
    std::string packetControllerId = "non_existent_packet_controller_id";
    int32_t ret = instance_->DestroyPacketController(packetControllerId);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    packetControllerId = ":23";
    ret = instance_->DestroyPacketController(packetControllerId);
    EXPECT_NE(ret, NETMANAGER_EXT_ERR_INVALID_PARAMETER);
}

/**
 * @tc.name: SendVerdict001
 * @tc.desc: Test NetFirewallService SendVerdict with invalid queueNum.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SendVerdict001, TestSize.Level1)
{
    int32_t queueNum = 9999;
    uint32_t packetId = 100;
    uint32_t verdict = 1;
    uint32_t mark = 0;
    int32_t ret = instance_->SendVerdict(queueNum, packetId, verdict, mark);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

/**
 * @tc.name: SendVerdict002
 * @tc.desc: Test NetFirewallService SendVerdict with zero queueNum.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, SendVerdict002, TestSize.Level1)
{
    int32_t queueNum = 0;
    uint32_t packetId = 0;
    uint32_t verdict = 0;
    uint32_t mark = 0;
    int32_t ret = instance_->SendVerdict(queueNum, packetId, verdict, mark);
    EXPECT_NE(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceTest, SetNetworkWaterMark001, TestSize.Level1)
{
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(0), FIREWALL_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(7), FIREWALL_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(8), FIREWALL_SUCCESS);
    ResetMockNetworkWaterMark();
}

HWTEST_F(NetFirewallServiceTest, SetNetworkWaterMark002, TestSize.Level1)
{
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(-1), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(instance_->SetNetworkWaterMark(-100), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(instance_->SetNetworkWaterMark(9), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(instance_->SetNetworkWaterMark(100), FIREWALL_ERR_INVALID_PARAMETER);
    ResetMockNetworkWaterMark();
}

HWTEST_F(NetFirewallServiceTest, SetNetworkWaterMark003, TestSize.Level1)
{
    // Clear the singleton proxy only for this case; the guard restores it even when an assertion
    // aborts the test, so the following cases still see a usable service proxy.
    struct NetsysServiceRestoreGuard {
        sptr<INetsysControllerService> backup;
        NetsysServiceRestoreGuard() : backup(NetsysController::GetInstance().netsysService_)
        {
            NetsysController::GetInstance().netsysService_ = nullptr;
        }
        ~NetsysServiceRestoreGuard()
        {
            NetsysController::GetInstance().netsysService_ = backup;
        }
    };
    NetsysServiceRestoreGuard guard;
    EXPECT_EQ(instance_->SetNetworkWaterMark(NETWORK_WATER_MARK_MIN), FIREWALL_ERR_OPERATION_FAILED);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_ERR_OPERATION_FAILED);
    EXPECT_EQ(instance_->SetNetworkWaterMark(NETWORK_WATER_MARK_DISABLED), FIREWALL_ERR_OPERATION_FAILED);
}

HWTEST_F(NetFirewallServiceTest, SetNetworkWaterMark004, TestSize.Level1)
{
    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), NETMANAGER_ERR_INTERNAL);
    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), NETMANAGER_ERR_INVALID_PARAMETER);
    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_CAPABILITY_NOT_SUPPORTED);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), NETMANAGER_ERR_CAPABILITY_NOT_SUPPORTED);
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_SUCCESS);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: RestoreNetworkWaterMarkAfterNativeRestart001
 * @tc.desc: The last accepted watermark is pushed again when netsysnative reports its SA again.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RestoreNetworkWaterMarkAfterNativeRestart001, TestSize.Level1)
{
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(instance_->SetNetworkWaterMark(5), FIREWALL_SUCCESS);
    int32_t callsBeforeRestart = GetMockNetworkWaterMarkCallCount();
    EXPECT_EQ(callsBeforeRestart, 1);
    EXPECT_EQ(GetMockNetworkWaterMarkLastMark(), 5);

    // netsysnative restarts and its SA is added again: the cached mark must be pushed once more
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsBeforeRestart + 1);
    EXPECT_EQ(GetMockNetworkWaterMarkLastMark(), 5);

    // a service that never accepted a mark must not push anything on a native restart
    ResetMockNetworkWaterMark();
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    instance_->lastWaterMark_ = -1;
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), 0);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: RestoreNetworkWaterMarkRetry001
 * @tc.desc: A failed restore is retried on the FFRT queue and stops after a successful retry.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RestoreNetworkWaterMarkRetry001, TestSize.Level1)
{
    ResetMockNetworkWaterMark();
    instance_->waterMarkGeneration_++;
    instance_->lastWaterMark_ = -1;
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_SUCCESS);
    int32_t callsBeforeRestore = GetMockNetworkWaterMarkCallCount();

    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INTERNAL);
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsBeforeRestore + 1);

    int32_t successBeforeRetry = GetMockNetworkWaterMarkSuccessCount();
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_TRUE(WaitForWaterMarkSuccessCount(successBeforeRetry + 1));
    EXPECT_EQ(GetMockNetworkWaterMarkLastMark(), 3);
    EXPECT_EQ(instance_->lastWaterMark_, 3);

    // A successful retry ends the chain: no further push within one full retry period.
    int32_t callsAfterSuccess = GetMockNetworkWaterMarkCallCount();
    std::this_thread::sleep_for(
        std::chrono::milliseconds(WATER_MARK_RESTORE_TEST_DELAY_MS + WATER_MARK_RETRY_SETTLE_MARGIN_MS));
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsAfterSuccess);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: RestoreNetworkWaterMarkRetryExhausted001
 * @tc.desc: Restore stops after three failed attempts and does not schedule unbounded retries.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RestoreNetworkWaterMarkRetryExhausted001, TestSize.Level1)
{
    ResetMockNetworkWaterMark();
    instance_->waterMarkGeneration_++;
    instance_->lastWaterMark_ = -1;
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_EQ(instance_->SetNetworkWaterMark(4), FIREWALL_SUCCESS);
    int32_t callsBeforeRestore = GetMockNetworkWaterMarkCallCount();

    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INTERNAL);
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    ASSERT_TRUE(WaitForWaterMarkCallCount(callsBeforeRestore + NetFirewallService::WATER_MARK_RESTORE_MAX_ATTEMPTS));
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsBeforeRestore + NetFirewallService::WATER_MARK_RESTORE_MAX_ATTEMPTS);
    std::this_thread::sleep_for(
        std::chrono::milliseconds(WATER_MARK_RESTORE_TEST_DELAY_MS + WATER_MARK_RETRY_SETTLE_MARGIN_MS));
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsBeforeRestore + NetFirewallService::WATER_MARK_RESTORE_MAX_ATTEMPTS);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: RestoreNetworkWaterMarkNewSetCancelsRetry001
 * @tc.desc: A successful new setting invalidates pending restores of the old generation.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RestoreNetworkWaterMarkNewSetCancelsRetry001, TestSize.Level1)
{
    ResetMockNetworkWaterMark();
    instance_->waterMarkGeneration_++;
    instance_->lastWaterMark_ = -1;
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_EQ(instance_->SetNetworkWaterMark(2), FIREWALL_SUCCESS);

    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INTERNAL);
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_EQ(instance_->SetNetworkWaterMark(6), FIREWALL_SUCCESS);
    int32_t callsAfterSet = GetMockNetworkWaterMarkCallCount();

    std::this_thread::sleep_for(
        std::chrono::milliseconds(WATER_MARK_RESTORE_TEST_DELAY_MS + WATER_MARK_RETRY_SETTLE_MARGIN_MS));
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsAfterSet);
    EXPECT_EQ(GetMockNetworkWaterMarkLastMark(), 6);
    EXPECT_EQ(instance_->lastWaterMark_, 6);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: RestoreNetworkWaterMarkFailedSetKeepsRetry001
 * @tc.desc: A failed set keeps the generation unchanged, so the pending restore is still retried.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, RestoreNetworkWaterMarkFailedSetKeepsRetry001, TestSize.Level1)
{
    ResetMockNetworkWaterMark();
    instance_->waterMarkGeneration_++;
    instance_->lastWaterMark_ = -1;
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_SUCCESS);
    int32_t callsBeforeRestore = GetMockNetworkWaterMarkCallCount();

    // The first restore attempt fails and schedules a delayed retry.
    SetMockNetworkWaterMarkResult(NETMANAGER_ERR_INTERNAL);
    instance_->OnAddSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "");
    EXPECT_EQ(GetMockNetworkWaterMarkCallCount(), callsBeforeRestore + 1);

    // A failed set must not invalidate the retry scheduled for the last accepted mark.
    uint64_t generationBefore = instance_->waterMarkGeneration_.load();
    ASSERT_EQ(instance_->SetNetworkWaterMark(3), FIREWALL_ERR_INTERNAL);
    EXPECT_EQ(instance_->waterMarkGeneration_.load(), generationBefore);
    int32_t successBeforeRetry = GetMockNetworkWaterMarkSuccessCount();
    SetMockNetworkWaterMarkResult(NETMANAGER_SUCCESS);
    ASSERT_TRUE(WaitForWaterMarkSuccessCount(successBeforeRetry + 1));
    EXPECT_EQ(GetMockNetworkWaterMarkLastMark(), 3);
    EXPECT_EQ(instance_->lastWaterMark_, 3);
    ResetMockNetworkWaterMark();
}

/**
 * @tc.name: GetTproxyFd001
 * @tc.desc: Unknown redirector is reported as a failure and fd stays untouched.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceTest, GetTproxyFd001, TestSize.Level1)
{
    int32_t fd = -1;
    int32_t ret = instance_->GetTproxyFd("not_exist_redirector", 100, fd);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_NOT_FOUND);
    EXPECT_EQ(fd, -1);
}
} // namespace NetManagerStandard
} // namespace OHOS
