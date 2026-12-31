/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include "mock_netfirewall_service_stub_test.h"
#include "net_manager_constants.h"
#include "netfirewall_common.h"
#include "netfirewall_db_helper.h"
#include "netfirewall_rule_manager.h"
#include "netfirewall_rule_native_helper.h"
#include "netfirewall_service.h"
#include "netmanager_ext_test_security.h"
#include "os_account_manager.h"
#include "singleton.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;

constexpr int32_t STUB_CHAIN_EXTRA_APP_COUNT = FIREWALL_CHAIN_APP_ID_LIST_MAX + 1;
constexpr int32_t TEST_APP_UID = 2034;
constexpr int32_t TEST_NO_USER_ID = 999999;
constexpr int32_t TEST_CHAIN_ID_NOT_EXIST = 99999;
constexpr int32_t TEST_PRIORITY_LOW = 11;
constexpr int32_t TEST_PRIORITY_MID = 22;
constexpr int32_t TEST_RULE_PRIORITY = 5;
constexpr int32_t TEST_AUTH_APP_ID = 10001;
constexpr int32_t TEST_INVALID_ACTION = 99;
constexpr int32_t TEST_PAGE_FIRST = 1;

static int32_t GetActiveUserId()
{
    std::vector<int32_t> accountIds;
    if (AccountSA::OsAccountManager::QueryActiveOsAccountIds(accountIds) != 0 || accountIds.empty()) {
        return -1;
    }
    return accountIds.front();
}

static sptr<NetFirewallChainConfig> MakeChainConfig(const std::string &name, int32_t priority,
    int32_t ownerAppId = FIREWALL_OWNER_APP_ID_NONE,
    FirewallRuleAction inAction = FirewallRuleAction::RULE_DENY,
    FirewallRuleAction outAction = FirewallRuleAction::RULE_DENY)
{
    sptr<NetFirewallChainConfig> chain = sptr<NetFirewallChainConfig>::MakeSptr();
    if (chain == nullptr) {
        return nullptr;
    }
    chain->name = name;
    chain->priority = priority;
    chain->ownerAppId = ownerAppId;
    chain->defaultActionIn = inAction;
    chain->defaultActionOut = outAction;
    return chain;
}

static sptr<NetFirewallRule> MakeIpRule(const std::string &name, int32_t userId, int32_t ownerAppId,
    int32_t chainId = 0, int32_t rulePriority = TEST_RULE_PRIORITY)
{
    sptr<NetFirewallRule> rule = sptr<NetFirewallRule>::MakeSptr();
    if (rule == nullptr) {
        return nullptr;
    }
    rule->ruleId = 0;
    rule->userId = userId;
    rule->ruleName = name;
    rule->ruleDescription = "chain test rule";
    rule->ruleDirection = NetFirewallRuleDirection::RULE_OUT;
    rule->ruleAction = FirewallRuleAction::RULE_ALLOW;
    rule->ruleType = NetFirewallRuleType::RULE_IP;
    rule->isEnabled = false;
    rule->appUid = TEST_APP_UID;
    rule->chainId = chainId;
    rule->priority = rulePriority;
    rule->isLogEnabled = true;
    rule->ownerAppId = ownerAppId;
    rule->protocol = NetworkProtocol::TCP;
    NetFirewallIpParam ipParam;
    ipParam.family = FAMILY_IPV4;
    ipParam.type = SINGLE_IP;
    ipParam.mask = IPV4_MASK_MAX;
    inet_pton(AF_INET, "192.168.9.6", &ipParam.ipv4.startIp);
    rule->remoteIps.emplace_back(ipParam);
    return rule;
}

static sptr<RequestParam> MakeRequestParam(int32_t page = TEST_PAGE_FIRST,
    NetFirewallOrderType orderType = NetFirewallOrderType::ORDER_ASC)
{
    sptr<RequestParam> param = sptr<RequestParam>::MakeSptr();
    if (param == nullptr) {
        return nullptr;
    }
    param->page = page;
    param->pageSize = static_cast<int32_t>(MAX_PAGE_SIZE);
    param->orderField = NetFirewallOrderField::ORDER_BY_RULE_NAME;
    param->orderType = orderType;
    return param;
}

static std::shared_ptr<NetFirewallService> GetChainService()
{
    return DelayedSingleton<NetFirewallService>::GetInstance();
}

static NetFirewallRuleManager &GetRuleManager()
{
    return NetFirewallRuleManager::GetInstance();
}

static bool FindChain(int32_t chainId, sptr<NetFirewallChainInfo> &out)
{
    std::vector<sptr<NetFirewallChainInfo>> chains;
    if (GetChainService()->GetNetFirewallChains(chains) != FIREWALL_SUCCESS) {
        return false;
    }
    for (const auto &chain : chains) {
        if (chain != nullptr && chain->chainId == chainId) {
            out = chain;
            return true;
        }
    }
    return false;
}

class ChainServiceStubForTest : public MockNetFirewallServiceStub {
public:
    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) override
    {
        return GetChainService()->CreateNetFirewallChain(chain, chainId);
    }

    int32_t DeleteNetFirewallChain(int32_t chainId) override
    {
        return GetChainService()->DeleteNetFirewallChain(chainId);
    }

    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) override
    {
        return GetChainService()->UpdateNetFirewallChain(chainId, chain);
    }

    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) override
    {
        return GetChainService()->GetNetFirewallChains(chains);
    }

    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) override
    {
        return GetChainService()->GetNetFirewallChainRules(chainId, requestParam, info, ownerAppId);
    }

    int32_t BeginNetFirewallChainTransaction(int32_t chainId) override
    {
        return GetChainService()->BeginNetFirewallChainTransaction(chainId);
    }

    int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t &ruleId) override
    {
        return GetChainService()->AddNetFirewallChainRule(chainId, rule, ruleId);
    }

    int32_t CommitNetFirewallChainTransaction(int32_t chainId) override
    {
        return GetChainService()->CommitNetFirewallChainTransaction(chainId);
    }

    int32_t AbortNetFirewallChainTransaction(int32_t chainId) override
    {
        return GetChainService()->AbortNetFirewallChainTransaction(chainId);
    }
};

static sptr<NetFirewallChainUpdateConfig> MakeStubUpdate(const std::string &name)
{
    sptr<NetFirewallChainUpdateConfig> update = sptr<NetFirewallChainUpdateConfig>::MakeSptr();
    if (update != nullptr) {
        update->name = name;
        update->priority = TEST_PRIORITY_MID;
    }
    return update;
}

static int32_t CreateStubChainByService(const std::string &name, int32_t priority)
{
    sptr<NetFirewallChainConfig> chain = MakeChainConfig(name, priority);
    if (chain == nullptr) {
        return -1;
    }
    int32_t chainId = 0;
    if (GetChainService()->CreateNetFirewallChain(chain, chainId) != FIREWALL_SUCCESS) {
        return -1;
    }
    return chainId;
}

class NetFirewallChainStubTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp()
    {
        token_ = std::make_unique<NetManagerExtAccessToken>();
        stub_ = std::make_shared<ChainServiceStubForTest>();
        ASSERT_NE(stub_, nullptr);
    }
    void TearDown()
    {
        token_.reset();
    }

protected:
    std::unique_ptr<NetManagerExtAccessToken> token_ = nullptr;
    std::shared_ptr<NetFirewallStub> stub_ = nullptr;
};
} // namespace

/**
 * @tc.name: StubCreateChainValidation001
 * @tc.desc: Stub create validates parsed chain content, rejects bad priorities and oversized app lists.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubCreateChainValidation001, TestSize.Level1)
{
    MessageParcel emptyData;
    MessageParcel reply;
    EXPECT_EQ(stub_->OnCreateNetFirewallChain(emptyData, reply), FIREWALL_ERR_INVALID_PARAMETER);

    sptr<NetFirewallChainConfig> badPriority = MakeChainConfig("chainut_stub_bad_prio",
        FIREWALL_CHAIN_CHAIN_PRIORITY_MAX + 1);
    ASSERT_NE(badPriority, nullptr);
    MessageParcel badPriorityData;
    ASSERT_TRUE(badPriority->Marshalling(badPriorityData));
    EXPECT_EQ(stub_->OnCreateNetFirewallChain(badPriorityData, reply), FIREWALL_ERR_INVALID_PARAMETER);

    sptr<NetFirewallChainConfig> tooManyApps = MakeChainConfig("chainut_stub_apps", TEST_PRIORITY_LOW);
    ASSERT_NE(tooManyApps, nullptr);
    tooManyApps->authorizedAppIds.assign(STUB_CHAIN_EXTRA_APP_COUNT, TEST_AUTH_APP_ID);
    MessageParcel tooManyData;
    EXPECT_FALSE(tooManyApps->Marshalling(tooManyData));
    EXPECT_EQ(stub_->OnCreateNetFirewallChain(tooManyData, reply), FIREWALL_ERR_INVALID_PARAMETER);

    sptr<NetFirewallChainConfig> valid = MakeChainConfig("chainut_stub_create", TEST_PRIORITY_LOW);
    ASSERT_NE(valid, nullptr);
    MessageParcel validData;
    ASSERT_TRUE(valid->Marshalling(validData));
    MessageParcel validReply;
    ASSERT_EQ(stub_->OnCreateNetFirewallChain(validData, validReply), FIREWALL_SUCCESS);
    int32_t chainId = 0;
    ASSERT_TRUE(validReply.ReadInt32(chainId));
    EXPECT_GT(chainId, 0);
    EXPECT_EQ(stub_->DeleteNetFirewallChain(chainId), FIREWALL_SUCCESS);
}

/**
 * @tc.name: StubDeleteChainValidation001
 * @tc.desc: Stub delete validates chainId and forwards existing chain deletion.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubDeleteChainValidation001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    EXPECT_EQ(stub_->OnDeleteNetFirewallChain(data, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    ASSERT_TRUE(data.WriteInt32(0));
    EXPECT_EQ(stub_->OnDeleteNetFirewallChain(data, reply), FIREWALL_ERR_INVALID_PARAMETER);

    MessageParcel negativeData;
    ASSERT_TRUE(negativeData.WriteInt32(-1));
    EXPECT_EQ(stub_->OnDeleteNetFirewallChain(negativeData, reply), FIREWALL_ERR_INVALID_PARAMETER);
    MessageParcel missingData;
    ASSERT_TRUE(missingData.WriteInt32(TEST_CHAIN_ID_NOT_EXIST));
    EXPECT_EQ(stub_->OnDeleteNetFirewallChain(missingData, reply), FIREWALL_ERR_CHAIN_NOT_EXIST);

    const int32_t chainId = CreateStubChainByService("chainut_stub_delete", TEST_PRIORITY_LOW);
    ASSERT_GT(chainId, 0);
    MessageParcel deleteData;
    ASSERT_TRUE(deleteData.WriteInt32(chainId));
    EXPECT_EQ(stub_->OnDeleteNetFirewallChain(deleteData, reply), FIREWALL_SUCCESS);
}

/**
 * @tc.name: StubUpdateChainValidation001
 * @tc.desc: Stub update validates chainId and config presence and updates existing chains.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubUpdateChainValidation001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    EXPECT_EQ(stub_->OnUpdateNetFirewallChain(data, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    ASSERT_TRUE(data.WriteInt32(1));
    EXPECT_EQ(stub_->OnUpdateNetFirewallChain(data, reply), FIREWALL_ERR_INVALID_PARAMETER);

    sptr<NetFirewallChainUpdateConfig> update = MakeStubUpdate("chainut_stub_update");
    ASSERT_NE(update, nullptr);
    MessageParcel zeroData;
    ASSERT_TRUE(zeroData.WriteInt32(0));
    ASSERT_TRUE(update->Marshalling(zeroData));
    EXPECT_EQ(stub_->OnUpdateNetFirewallChain(zeroData, reply), FIREWALL_ERR_INVALID_PARAMETER);

    MessageParcel missingData;
    ASSERT_TRUE(missingData.WriteInt32(TEST_CHAIN_ID_NOT_EXIST));
    ASSERT_TRUE(update->Marshalling(missingData));
    EXPECT_EQ(stub_->OnUpdateNetFirewallChain(missingData, reply), FIREWALL_ERR_CHAIN_NOT_EXIST);

    const int32_t chainId = CreateStubChainByService("chainut_stub_update_old", TEST_PRIORITY_LOW);
    ASSERT_GT(chainId, 0);
    MessageParcel validData;
    ASSERT_TRUE(validData.WriteInt32(chainId));
    ASSERT_TRUE(update->Marshalling(validData));
    EXPECT_EQ(stub_->OnUpdateNetFirewallChain(validData, reply), FIREWALL_SUCCESS);
    sptr<NetFirewallChainInfo> info = nullptr;
    ASSERT_TRUE(FindChain(chainId, info));
    EXPECT_EQ(info->name, "chainut_stub_update");
}

/**
 * @tc.name: StubGetChains001
 * @tc.desc: Stub get chains marshals chain count and each chain including the default chain.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubGetChains001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    ASSERT_EQ(stub_->OnGetNetFirewallChains(data, reply), FIREWALL_SUCCESS);
    uint32_t chainSize = 0;
    ASSERT_TRUE(reply.ReadUint32(chainSize));
    ASSERT_GE(chainSize, 1U);
    bool foundDefault = false;
    for (uint32_t i = 0; i < chainSize; ++i) {
        sptr<NetFirewallChainInfo> info = NetFirewallChainInfo::Unmarshalling(reply);
        ASSERT_NE(info, nullptr);
        if (info->chainId == 0) {
            foundDefault = true;
            EXPECT_EQ(info->name, "default");
        }
    }
    EXPECT_TRUE(foundDefault);
}

/**
 * @tc.name: StubChainRulesValidation001
 * @tc.desc: Stub chain rules query rejects malformed parcels and invalid paging parameters.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubChainRulesValidation001, TestSize.Level1)
{
    MessageParcel emptyData;
    MessageParcel reply;
    EXPECT_EQ(stub_->OnGetNetFirewallChainRules(emptyData, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    MessageParcel negativeData;
    ASSERT_TRUE(negativeData.WriteInt32(-1));
    EXPECT_EQ(stub_->OnGetNetFirewallChainRules(negativeData, reply), FIREWALL_ERR_INVALID_PARAMETER);

    MessageParcel noOwnerData;
    ASSERT_TRUE(noOwnerData.WriteInt32(0));
    EXPECT_EQ(stub_->OnGetNetFirewallChainRules(noOwnerData, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);

    MessageParcel noParamData;
    ASSERT_TRUE(noParamData.WriteInt32(0));
    ASSERT_TRUE(noParamData.WriteInt32(FIREWALL_OWNER_QUERY_ALL));
    EXPECT_EQ(stub_->OnGetNetFirewallChainRules(noParamData, reply), FIREWALL_ERR_INTERNAL);

    sptr<RequestParam> badParam = MakeRequestParam();
    badParam->page = 0;
    MessageParcel badParamData;
    ASSERT_TRUE(badParamData.WriteInt32(0));
    ASSERT_TRUE(badParamData.WriteInt32(FIREWALL_OWNER_QUERY_ALL));
    ASSERT_TRUE(badParam->Marshalling(badParamData));
    EXPECT_EQ(stub_->OnGetNetFirewallChainRules(badParamData, reply), FIREWALL_ERR_INVALID_PARAMETER);
}

/**
 * @tc.name: StubChainRulesValidation002
 * @tc.desc: Stub chain rules query rejects invalid page size, order field and order type.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubChainRulesValidation002, TestSize.Level1)
{
    std::vector<sptr<RequestParam>> badParams;
    sptr<RequestParam> badSize = MakeRequestParam();
    badSize->pageSize = static_cast<int32_t>(MAX_PAGE_SIZE) + 1;
    badParams.emplace_back(badSize);
    sptr<RequestParam> badField = MakeRequestParam();
    badField->orderField = NetFirewallOrderField::ORDER_BY_RECORD_TIME;
    badParams.emplace_back(badField);
    sptr<RequestParam> badOrder = MakeRequestParam();
    badOrder->orderType = static_cast<NetFirewallOrderType>(TEST_INVALID_ACTION);
    badParams.emplace_back(badOrder);
    for (const auto &param : badParams) {
        MessageParcel data;
        MessageParcel reply;
        ASSERT_TRUE(data.WriteInt32(0));
        ASSERT_TRUE(data.WriteInt32(FIREWALL_OWNER_QUERY_ALL));
        ASSERT_TRUE(param->Marshalling(data));
        EXPECT_EQ(stub_->OnGetNetFirewallChainRules(data, reply), FIREWALL_ERR_INVALID_PARAMETER);
    }
}

/**
 * @tc.name: StubChainRulesQuerySuccess001
 * @tc.desc: Stub chain rules query marshals a valid rule page on success.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubChainRulesQuerySuccess001, TestSize.Level1)
{
    sptr<RequestParam> param = MakeRequestParam();
    ASSERT_NE(param, nullptr);
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteInt32(0));
    ASSERT_TRUE(data.WriteInt32(FIREWALL_OWNER_QUERY_ALL));
    ASSERT_TRUE(param->Marshalling(data));
    ASSERT_EQ(stub_->OnGetNetFirewallChainRules(data, reply), FIREWALL_SUCCESS);
    sptr<FirewallRulePage> page = FirewallRulePage::Unmarshalling(reply);
    ASSERT_NE(page, nullptr);
    EXPECT_GE(page->totalPage, 0);
}

/**
 * @tc.name: StubTransactionValidation001
 * @tc.desc: Stub begin, commit and abort methods validate parcels and transaction state.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainStubTest, StubTransactionValidation001, TestSize.Level1)
{
    MessageParcel emptyData;
    MessageParcel reply;
    EXPECT_EQ(stub_->OnBeginNetFirewallChainTransaction(emptyData, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    EXPECT_EQ(stub_->OnCommitNetFirewallChainTransaction(emptyData, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    EXPECT_EQ(stub_->OnAbortNetFirewallChainTransaction(emptyData, reply), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
 
    MessageParcel negativeData;
    ASSERT_TRUE(negativeData.WriteInt32(-1));
    EXPECT_EQ(stub_->OnBeginNetFirewallChainTransaction(negativeData, reply), FIREWALL_ERR_INVALID_PARAMETER);
    MessageParcel missingData;
    ASSERT_TRUE(missingData.WriteInt32(TEST_CHAIN_ID_NOT_EXIST));
    EXPECT_EQ(stub_->OnBeginNetFirewallChainTransaction(missingData, reply), FIREWALL_ERR_CHAIN_NOT_EXIST);
 
    MessageParcel commitData;
    ASSERT_TRUE(commitData.WriteInt32(0));
    EXPECT_EQ(stub_->OnCommitNetFirewallChainTransaction(commitData, reply), FIREWALL_ERR_NO_CHAIN_TRANSACTION);
    MessageParcel beginData;
    ASSERT_TRUE(beginData.WriteInt32(0));
    EXPECT_EQ(stub_->OnBeginNetFirewallChainTransaction(beginData, reply), FIREWALL_SUCCESS);
    MessageParcel abortData;
    ASSERT_TRUE(abortData.WriteInt32(0));
    ASSERT_EQ(stub_->OnAbortNetFirewallChainTransaction(abortData, reply), FIREWALL_SUCCESS);
}
} // namespace NetManagerStandard
} // namespace OHOS
