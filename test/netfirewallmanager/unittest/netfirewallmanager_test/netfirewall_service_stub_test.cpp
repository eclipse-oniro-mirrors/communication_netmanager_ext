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

#include <arpa/inet.h>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include "mock_netfirewall_service_stub_test.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "netfirewall_common.h"
#include "netfirewall_stub.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr int32_t USER_ID = 100;
constexpr int32_t TEST_INT32_NUMBER = 1;

using namespace testing::ext;

std::vector<NetFirewallIpParam> GetIpList(uint8_t num = 1)
{
    const uint8_t mask = 24;
    const int32_t gap = 10;
    const int32_t hexWidth = 4;
    std::vector<NetFirewallIpParam> localParamList;
    NetFirewallIpParam localParam;
    localParam.family = FAMILY_IPV4;
    localParam.type = SINGLE_IP;
    std::string ip;
    std::stringstream ss;
    const std::string addressStart = "192.168.1.";
    for (int32_t i = 0; i < num; i++) {
        ss.str("");
        ss.clear();
        ss << addressStart << (i * gap);
        inet_pton(AF_INET, ss.str().c_str(), &localParam.ipv4.startIp);
        localParam.mask = mask;
        localParamList.emplace_back(std::move(localParam));
    }
    return localParamList;
}

std::vector<NetFirewallPortParam> GetPortList(uint8_t num = 0)
{
    const int32_t offset = 20;
    const uint16_t localStartPort = 10020;
    std::vector<NetFirewallPortParam> localPortParamList;
    NetFirewallPortParam localPortParam;
    localPortParam.startPort = localStartPort;
    localPortParam.endPort = localStartPort;
    for (int32_t i = 0; i < num; i++) {
        localPortParamList.emplace_back(std::move(localPortParam));
        localPortParam.startPort += offset;
        localPortParam.endPort += offset;
    }
    return localPortParamList;
}


sptr<NetFirewallRule> GetNetFirewallRuleSptr(NetFirewallRuleType type, uint8_t number, uint8_t portNum = 0)
{
    sptr<NetFirewallRule> rule = (std::make_unique<NetFirewallRule>()).release();
    if (!rule) {
        return rule;
    }
    rule->ruleId = 1;
    rule->userId = USER_ID;
    rule->ruleName = "testRule";
    rule->ruleDescription = "testRuleDes";
    rule->ruleDirection = NetFirewallRuleDirection::RULE_OUT;
    rule->ruleAction = FirewallRuleAction::RULE_ALLOW;
    rule->ruleType = type;
    rule->isEnabled = true;
    rule->appUid = 0;
    switch (type) {
        case NetFirewallRuleType::RULE_IP: {
            rule->localIps = GetIpList(number);
            rule->localPorts = GetPortList(portNum);
            break;
        }
        case NetFirewallRuleType::RULE_DOMAIN: {
            std::vector<NetFirewallDomainParam> domainList;
            NetFirewallDomainParam domain;
            domain.isWildcard = false;
            const std::string tmp = "www.openharmony.cn";
            for (int32_t i = 0; i < number; i++) {
                domain.domain = tmp + std::to_string(i);
                domainList.emplace_back(domain);
            }
            rule->domains = domainList;
            break;
        }
        default:
            break;
    }

    return rule;
}
}
class NetFirewallServiceStubTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    static inline std::shared_ptr<NetFirewallStub> instance_ = std::make_shared<MockNetFirewallServiceStub>();
    static int32_t SendRemoteRequest(MessageParcel &data, int32_t code);
    int32_t receivedFd_ = -1;
};

void NetFirewallServiceStubTest::SetUpTestCase() {}

void NetFirewallServiceStubTest::TearDownTestCase() {}

void NetFirewallServiceStubTest::SetUp()
{
    MockNetFirewallServiceStub::tproxyRet_ = FIREWALL_SUCCESS;
    MockNetFirewallServiceStub::tproxyFd_ = -1;
    receivedFd_ = -1;
}

void NetFirewallServiceStubTest::TearDown()
{
    if (MockNetFirewallServiceStub::tproxyFd_ >= 0) {
        close(MockNetFirewallServiceStub::tproxyFd_);
    }
    if (receivedFd_ >= 0) {
        close(receivedFd_);
    }
    MockNetFirewallServiceStub::tproxyRet_ = FIREWALL_SUCCESS;
    MockNetFirewallServiceStub::tproxyFd_ = -1;
    receivedFd_ = -1;
}

int32_t NetFirewallServiceStubTest::SendRemoteRequest(MessageParcel &data, int32_t code)
{
    MessageParcel reply;
    MessageOption option;
    return instance_->OnRemoteRequest(static_cast<uint32_t>(code), data, reply, option);
}

HWTEST_F(NetFirewallServiceStubTest, SetNetFirewallPolicy001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    sptr<NetFirewallPolicy> status = new (std::nothrow) NetFirewallPolicy();
    EXPECT_TRUE(status != nullptr);
    if (status == nullptr) {
        return;
    }

    if (!status->Marshalling(data)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::SET_NET_FIREWALL_STATUS));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, GetNetFirewallPolicy001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    sptr<NetFirewallPolicy> status = new (std::nothrow) NetFirewallPolicy();
    EXPECT_TRUE(status != nullptr);
    if (status == nullptr) {
        return;
    }

    if (!status->Marshalling(data)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::GET_NET_FIREWALL_STATUS));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, AddNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    sptr<NetFirewallRule> status = new (std::nothrow) NetFirewallRule();
    EXPECT_TRUE(status != nullptr);
    if (status == nullptr) {
        return;
    }

    if (!status->Marshalling(data)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::ADD_NET_FIREWALL_RULE));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, UpdateNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    sptr<NetFirewallRule> status = new (std::nothrow) NetFirewallRule();
    EXPECT_TRUE(status != nullptr);
    if (status == nullptr) {
        return;
    }

    if (!status->Marshalling(data)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::UPDATE_NET_FIREWALL_RULE));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, DeleteNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(USER_ID)) {
        return;
    }

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::DELETE_NET_FIREWALL_RULE));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, GetAllNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }
    sptr<RequestParam> param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    if (!param->Marshalling(data)) {
        return;
    }
    int32_t ret = SendRemoteRequest(data, INetFirewallService::GET_ALL_NET_FIREWALL_RULES);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, GetNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    int32_t ret = SendRemoteRequest(data, (INetFirewallService::GET_NET_FIREWALL_RULE));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, GetInterceptRecord001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);

    if (!data.WriteInt32(TEST_INT32_NUMBER)) {
        return;
    }

    sptr<RequestParam> param = new (std::nothrow) RequestParam();
    param->page = 1;
    param->pageSize = 5;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    if (!param->Marshalling(data)) {
        NETMGR_EXT_LOG_E("proxy Marshalling failed");
        return;
    }
    int32_t ret = SendRemoteRequest(data, INetFirewallService::GET_ALL_INTERCEPT_RECORDS);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnRemoteRequest001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);
    MessageParcel reply;
    MessageOption option;
    std::shared_ptr<NetFirewallStub> instance = std::make_shared<MockNetFirewallServiceStub>();
    int32_t ret = instance->OnRemoteRequest(-1, data, reply, option);
    EXPECT_EQ(ret, IPC_STUB_UNKNOW_TRANS_ERR);
}

HWTEST_F(NetFirewallServiceStubTest, OnSetNetFirewallPolicy001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnSetNetFirewallPolicy(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    ret = instance_->OnSetNetFirewallPolicy(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetNetFirewallPolicy001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetNetFirewallPolicy(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnAddNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);

    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_IP, MAX_RULE_IP_COUNT + 1);
    rule->Marshalling(data);
    ret = instance_->OnAddNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_IP);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddNetFirewallRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_IP, 1, MAX_RULE_PORT_COUNT + 1);
    rule->Marshalling(data);
    MessageParcel reply;
    int32_t ret = instance_->OnAddNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_PORT);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddNetFirewallRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_DOMAIN, MAX_RULE_DOMAIN_COUNT + 1);
    rule->Marshalling(data);
    MessageParcel reply;
    int32_t ret = instance_->OnAddNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_DOMAIN);
}

HWTEST_F(NetFirewallServiceStubTest, OnUpdateNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnUpdateNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);

    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_IP, MAX_RULE_IP_COUNT + 1);
    rule->Marshalling(data);
    ret = instance_->OnUpdateNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_IP);
}

HWTEST_F(NetFirewallServiceStubTest, OnUpdateNetFirewallRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_IP, 1, MAX_RULE_PORT_COUNT + 1);
    rule->Marshalling(data);
    MessageParcel reply;
    int32_t ret = instance_->OnUpdateNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_PORT);
}

HWTEST_F(NetFirewallServiceStubTest, OnUpdateNetFirewallRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    sptr<NetFirewallRule> rule = GetNetFirewallRuleSptr(NetFirewallRuleType::RULE_DOMAIN, MAX_RULE_DOMAIN_COUNT + 1);
    rule->Marshalling(data);
    MessageParcel reply;
    int32_t ret = instance_->OnUpdateNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_EXCEED_MAX_DOMAIN);
}

HWTEST_F(NetFirewallServiceStubTest, OnDeleteNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnDeleteNetFirewallRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    int32_t userId = -1;
    data.WriteInt32(userId);
    ret = instance_->OnDeleteNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnDeleteNetFirewallRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    MessageParcel reply;
    int32_t ret = instance_->OnDeleteNetFirewallRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnDeleteNetFirewallRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    int32_t ruleId = -1;
    data.WriteInt32(ruleId);
    MessageParcel reply;
    int32_t ret = instance_->OnDeleteNetFirewallRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetNetFirewallRules001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetNetFirewallRules(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    int32_t userId = -1;
    data.WriteInt32(userId);
    ret = instance_->OnGetNetFirewallRules(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetNetFirewallRules002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    MessageParcel reply;
    int32_t ret = instance_->OnGetNetFirewallRules(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetNetFirewallRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetNetFirewallRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    ret = instance_->OnGetNetFirewallRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetInterceptRecords001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetInterceptRecords(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    int32_t userId = USER_ID;
    data.WriteInt32(userId);
    ret = instance_->OnGetInterceptRecords(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}


HWTEST_F(NetFirewallServiceStubTest, OnRegisterInterceptRecordsCallback001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    std::shared_ptr<NetFirewallStub> instance = std::make_shared<MockNetFirewallServiceStub>();
    ASSERT_NE(instance, nullptr);
    int32_t ret = instance->OnRegisterInterceptRecordsCallback(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnUnregisterInterceptRecordsCallback001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    std::shared_ptr<NetFirewallStub> instance = std::make_shared<MockNetFirewallServiceStub>();
    ASSERT_NE(instance, nullptr);
    int32_t ret = instance->OnUnregisterInterceptRecordsCallback(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreateRedirector001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnCreateRedirector(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreateRedirector002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 1001;
    data.WriteUint32(groupId);
    int32_t ret = instance_->OnCreateRedirector(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyRedirector001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnDestroyRedirector(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyRedirector002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnDestroyRedirector(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyRedirector003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "TEST_REDIRECTOR_1001";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnDestroyRedirector(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddRedirectRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnAddRedirectRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddRedirectRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnAddRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddRedirectRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "TEST_REDIRECTOR_1001";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnAddRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INTERNAL);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearRedirectRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnClearRedirectRule(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearRedirectRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnClearRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearRedirectRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "TEST_REDIRECTOR_1001";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnClearRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGlobalEnableTrafficFilter001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGlobalEnableTrafficFilter(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGlobalDisableTrafficFilter001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGlobalDisableTrafficFilter(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetTrafficFilterGlobalStatus001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetTrafficFilterGlobalStatus(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGlobalEnablePacketFilter001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGlobalEnablePacketFilter(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGlobalDisablePacketFilter001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGlobalDisablePacketFilter(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnGetPacketFilterGlobalStatus001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetPacketFilterGlobalStatus(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnQueryProcess001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string srcIp = "192.168.1.10";
    std::string dstIp = "93.184.216.34";
    uint16_t srcPort = 54321;
    uint16_t dstPort = 443;
    uint8_t protocol = NETTRAFFICFILTER_PROTO_TCP;

    data.WriteString(srcIp);
    data.WriteUint16(srcPort);
    data.WriteString(dstIp);
    data.WriteUint16(dstPort);
    data.WriteUint8(protocol);

    int32_t ret = instance_->OnQueryProcess(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnQueryProcessWithUDP, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string srcIp = "192.168.1.10";
    std::string dstIp = "8.8.8.8";
    uint16_t srcPort = 12345;
    uint16_t dstPort = 53;
    uint8_t protocol = NETTRAFFICFILTER_PROTO_UDP;

    data.WriteString(srcIp);
    data.WriteUint16(srcPort);
    data.WriteString(dstIp);
    data.WriteUint16(dstPort);
    data.WriteUint8(protocol);

    int32_t ret = instance_->OnQueryProcess(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnQueryProcessReplyWriteFailure, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    std::string srcIp = "192.168.1.10";
    std::string dstIp = "93.184.216.34";
    uint16_t srcPort = 54321;
    uint16_t dstPort = 443;
    uint8_t protocol = NETTRAFFICFILTER_PROTO_TCP;

    data.WriteString(srcIp);
    data.WriteUint16(srcPort);
    data.WriteString(dstIp);
    data.WriteUint16(dstPort);
    data.WriteUint8(protocol);

    int32_t ret = instance_->OnQueryProcess(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreateRedirectorReplyWriteFailure, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    uint32_t groupId = 1001;
    uint32_t priority = 100;
    data.WriteUint32(groupId);
    data.WriteUint32(priority);

    int32_t ret = instance_->OnCreateRedirector(data, reply);
    if (ret == FIREWALL_SUCCESS) {
        std::string testRedirectorId = "";
        EXPECT_TRUE(reply.ReadString(testRedirectorId));
    }
}

HWTEST_F(NetFirewallServiceStubTest, OnGetTrafficFilterGlobalStatusWriteFailure, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetTrafficFilterGlobalStatus(data, reply);
    if (ret == FIREWALL_SUCCESS) {
        bool isEnabled = false;
        EXPECT_TRUE(reply.ReadBool(isEnabled));
    }
}

HWTEST_F(NetFirewallServiceStubTest, OnGetPacketFilterGlobalStatusWriteFailure, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnGetPacketFilterGlobalStatus(data, reply);
    if (ret == FIREWALL_SUCCESS) {
        bool isEnabled = false;
        EXPECT_TRUE(reply.ReadBool(isEnabled));
    }
}

HWTEST_F(NetFirewallServiceStubTest, OnAddRedirectRuleWithIPv6, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    std::string redirectorId = "TEST_REDIRECTOR_1001";
    data.WriteString(redirectorId);

    sptr<TrafficFilterRedirectRule> rule = new (std::nothrow) TrafficFilterRedirectRule();
    rule->priority_ = 200;
    rule->hookPoint_ = static_cast<int32_t>(TrafficFilterHookPoint::HOOK_OUTPUT);
    rule->protocol_ = NETTRAFFICFILTER_PROTO_TCP;
    rule->srcIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->srcPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->uidStart_ = static_cast<uint32_t>(-1);
    rule->uidEnd_ = static_cast<uint32_t>(-1);
    rule->proxyIp_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V6);
    inet_pton(AF_INET6, "2001:db8::1", rule->proxyIp_.addr_);
    rule->proxyPort_ = 8080;
    rule->Marshalling(data);

    int32_t ret = instance_->OnAddRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnQueryProcessWithIPv4CIDR, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    std::string srcIp = "192.168.1.10";
    std::string dstIp = "10.0.0.5";
    uint16_t srcPort = 54321;
    uint16_t dstPort = 80;
    uint8_t protocol = NETTRAFFICFILTER_PROTO_TCP;

    data.WriteString(srcIp);
    data.WriteUint16(srcPort);
    data.WriteString(dstIp);
    data.WriteUint16(dstPort);
    data.WriteUint8(protocol);

    int32_t ret = instance_->OnQueryProcess(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreateRedirectorWithValidParams, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 65535;
    uint32_t priority = 1;
    data.WriteUint32(groupId);
    data.WriteUint32(priority);

    int32_t ret = instance_->OnCreateRedirector(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearRedirectRuleAfterCreate, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string redirectorId = "TEST_REDIRECTOR_CLEAR_1001";
    data.WriteString(redirectorId);
    int32_t ret = instance_->OnClearRedirectRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, GlobalEnableDisableSequence, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    int32_t ret = instance_->OnGlobalEnableTrafficFilter(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    MessageParcel data2;
    MessageParcel reply2;
    ret = instance_->OnGetTrafficFilterGlobalStatus(data2, reply2);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);

    MessageParcel data3;
    MessageParcel reply3;
    ret = instance_->OnGlobalDisableTrafficFilter(data3, reply3);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddPacketRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnAddPacketRule(data, reply);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_INVALID_PARAM);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddPacketRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string controllerId = "";
    data.WriteString(controllerId);
    int32_t ret = instance_->OnAddPacketRule(data, reply);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_INVALID_PARAM);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddPacketRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string controllerId = "TEST_CONTROLLER_1001";
    data.WriteString(controllerId);
    int32_t ret = instance_->OnAddPacketRule(data, reply);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_INVALID_PARAM);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearPacketRule001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnClearPacketRule(data, reply);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_INVALID_PARAM);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearPacketRule002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string controllerId = "";
    data.WriteString(controllerId);
    int32_t ret = instance_->OnClearPacketRule(data, reply);
    EXPECT_EQ(ret, TRAFFICFILTER_ERROR_INVALID_PARAM);
}

HWTEST_F(NetFirewallServiceStubTest, OnClearPacketRule003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string controllerId = "TEST_CONTROLLER_1001";
    data.WriteString(controllerId);
    int32_t ret = instance_->OnClearPacketRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnAddPacketRule004, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string controllerId = "TEST_CONTROLLER_1001";
    data.WriteString(controllerId);

    sptr<TrafficFilterPacketRule> rule = new (std::nothrow) TrafficFilterPacketRule();
    ASSERT_NE(rule, nullptr);
    rule->srcIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule->srcPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule->Marshalling(data);

    int32_t ret = instance_->OnAddPacketRule(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreatePacketController001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 1001;
    uint32_t priority = 100;
    data.WriteUint32(groupId);
    data.WriteUint32(priority);
    data.WriteBool(true);

    instance_->OnCreatePacketController(data, reply);
    std::string testPacketControllerId;
    EXPECT_TRUE(reply.ReadString(testPacketControllerId));
}

HWTEST_F(NetFirewallServiceStubTest, OnCreatePacketController002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 1001;
    uint32_t priority = 100;
    data.WriteUint32(groupId);
    data.WriteUint32(priority);
    data.WriteBool(false);

    sptr<TrafficFilterConfig> config = new (std::nothrow) TrafficFilterConfig();
    config->packetCopyMode_ = 2;
    config->packetCopyLen_ = 0xFFFF;
    config->nfqueueMaxlen_ = 1024;
    config->nfqueueFlags_ = 1;
    config->size_ = sizeof(TrafficFilterConfig);
    config->Marshalling(data);

    instance_->OnCreatePacketController(data, reply);
    std::string testPacketControllerId;
    EXPECT_TRUE(reply.ReadString(testPacketControllerId));
}

HWTEST_F(NetFirewallServiceStubTest, OnCreatePacketController003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    int32_t ret = instance_->OnCreatePacketController(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreatePacketController004, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 1001;
    data.WriteUint32(groupId);
    int32_t ret = instance_->OnCreatePacketController(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnCreatePacketController005, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    uint32_t groupId = 1001;
    uint32_t priority = 100;
    data.WriteUint32(groupId);
    data.WriteUint32(priority);
    int32_t ret = instance_->OnCreatePacketController(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyPacketController001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string packetControllerId = "TEST_PC_1001";
    data.WriteString(packetControllerId);

    int32_t ret = instance_->OnDestroyPacketController(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyPacketController002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    int32_t ret = instance_->OnDestroyPacketController(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnDestroyPacketController003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;

    std::string packetControllerId = "";
    data.WriteString(packetControllerId);
    int32_t ret = instance_->OnDestroyPacketController(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnSendVerdict001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    int32_t ret = instance_->OnSendVerdict(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSendVerdict002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    data.WriteInt32(0);
    int32_t ret = instance_->OnSendVerdict(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSendVerdict003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    data.WriteInt32(0);
    data.WriteUint32(100);
    int32_t ret = instance_->OnSendVerdict(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSendVerdict004, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    data.WriteInt32(0);
    data.WriteUint32(100);
    data.WriteInt32(1);
    int32_t ret = instance_->OnSendVerdict(data, reply);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSendVerdictFullParams, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    data.WriteInt32(0);
    data.WriteUint32(100);
    data.WriteInt32(1);
    data.WriteInt32(0);
    int32_t ret = instance_->OnSendVerdict(data, reply);
    EXPECT_NE(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSetNetworkWaterMark001, TestSize.Level1)
{
    MessageParcel noPermission;
    ASSERT_NE(noPermission.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);
    ASSERT_NE(noPermission.WriteInt32(3), false);
    int32_t ret = SendRemoteRequest(noPermission, INetFirewallService::SET_NETWORK_WATER_MARK);
    EXPECT_EQ(ret, FIREWALL_ERR_PERMISSION_DENIED);

    NetManagerExtAccessToken token;
    MessageParcel noMark;
    ASSERT_NE(noMark.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);
    ret = SendRemoteRequest(noMark, INetFirewallService::SET_NETWORK_WATER_MARK);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

HWTEST_F(NetFirewallServiceStubTest, OnSetNetworkWaterMark002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);
    ASSERT_NE(data.WriteInt32(3), false);
    int32_t ret = SendRemoteRequest(data, INetFirewallService::SET_NETWORK_WATER_MARK);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnSetNetworkWaterMark003, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_NE(data.WriteInt32(8), false);
    int32_t ret = instance_->OnSetNetworkWaterMark(data, reply);
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
}

HWTEST_F(NetFirewallServiceStubTest, OnSetNetworkWaterMark004, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    std::shared_ptr<MockNetFirewallServiceStub> mockInstance =
        std::static_pointer_cast<MockNetFirewallServiceStub>(instance_);
    ASSERT_NE(mockInstance, nullptr);
    mockInstance->waterMarkRet_ = FIREWALL_ERR_INVALID_PARAMETER;
    MessageParcel data;
    ASSERT_NE(data.WriteInterfaceToken(NetFirewallStub::GetDescriptor()), false);
    ASSERT_NE(data.WriteInt32(9), false);
    int32_t ret = SendRemoteRequest(data, INetFirewallService::SET_NETWORK_WATER_MARK);
    EXPECT_EQ(ret, FIREWALL_ERR_INVALID_PARAMETER);
    mockInstance->waterMarkRet_ = FIREWALL_SUCCESS;
}

/**
 * @tc.name: OnGetTproxyFd001
 * @tc.desc: Missing redirectorId is rejected as a read-data failure.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceStubTest, OnGetTproxyFd001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    EXPECT_EQ(instance_->OnGetTproxyFd(data, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

/**
 * @tc.name: OnGetTproxyFd002
 * @tc.desc: Success without a valid fd writes the result only and closes nothing.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceStubTest, OnGetTproxyFd002, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteString("redirector_test_123"));

    EXPECT_EQ(instance_->OnGetTproxyFd(data, reply), FIREWALL_SUCCESS);
    int32_t ret = -1;
    ASSERT_TRUE(reply.ReadInt32(ret));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    EXPECT_EQ(reply.ReadFileDescriptor(), -1);
}

/**
 * @tc.name: OnGetTproxyFd003
 * @tc.desc: Service failure code is written back and the command still succeeds.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceStubTest, OnGetTproxyFd003, TestSize.Level1)
{
    MockNetFirewallServiceStub::tproxyRet_ = -1;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteString("redirector_test_123"));

    EXPECT_EQ(instance_->OnGetTproxyFd(data, reply), -1);
    int32_t ret = 0;
    ASSERT_TRUE(reply.ReadInt32(ret));
    EXPECT_EQ(ret, -1);
}

/**
 * @tc.name: OnGetTproxyFd004
 * @tc.desc: Valid fd is transferred to the caller in the reply.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallServiceStubTest, OnGetTproxyFd004, TestSize.Level1)
{
    MockNetFirewallServiceStub::tproxyFd_ = open("/dev/null", O_RDONLY);
    ASSERT_GE(MockNetFirewallServiceStub::tproxyFd_, 0);
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteString("redirector_test_123"));

    EXPECT_EQ(instance_->OnGetTproxyFd(data, reply), FIREWALL_SUCCESS);
    int32_t ret = -1;
    ASSERT_TRUE(reply.ReadInt32(ret));
    EXPECT_EQ(ret, FIREWALL_SUCCESS);
    receivedFd_ = reply.ReadFileDescriptor();
    EXPECT_GE(receivedFd_, 0);
}
} // namespace NetManagerStandard
} // namespace OHOS