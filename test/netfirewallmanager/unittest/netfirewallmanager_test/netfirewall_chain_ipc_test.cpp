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

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "iremote_object.h"
#include "message_option.h"
#include "message_parcel.h"

#include "i_netfirewall_service.h"
#include "mock_netfirewall_service_stub_test.h"
#include "net_manager_constants.h"
#include "netfirewall_client.h"
#include "netfirewall_common.h"
#include "netfirewall_proxy.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;

constexpr int32_t IPC_MOCK_CHAIN_ID = 9;
constexpr int32_t IPC_MOCK_CHAIN_ID_TWO = 5;
constexpr int32_t IPC_MOCK_RULE_ID = 77;
constexpr int32_t IPC_MOCK_PRIORITY = 12;
constexpr int32_t IPC_MOCK_PAGE = 1;
constexpr int32_t IPC_MOCK_PAGE_SIZE = 5;
constexpr int32_t IPC_MOCK_TOTAL_PAGE = 2;
constexpr int32_t IPC_MOCK_RULE_CHAIN_ID = 5;
constexpr int32_t IPC_MOCK_TOKEN = 1;
constexpr int32_t IPC_MOCK_UID = 1001;

class MockChainRemoteObject : public IRemoteObject {
public:
    MockChainRemoteObject() : IRemoteObject(u"mock_chain_remote") {}
    ~MockChainRemoteObject() override {}

    int32_t GetObjectRefCount() override
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        switch (code) {
            case static_cast<uint32_t>(INetFirewallService::CREATE_NET_FIREWALL_CHAIN):
                if (!skipCreateReply_) {
                    reply.WriteInt32(createChainId_);
                }
                break;
            case static_cast<uint32_t>(INetFirewallService::GET_NET_FIREWALL_CHAINS):
                WriteChainsReply(reply);
                break;
            case static_cast<uint32_t>(INetFirewallService::GET_NET_FIREWALL_CHAIN_RULES):
                if (chainRulesReplyValid_) {
                    chainRulesPage_.Marshalling(reply);
                }
                break;
            case static_cast<uint32_t>(INetFirewallService::ADD_NET_FIREWALL_CHAIN_RULE):
                if (!skipRuleIdReply_) {
                    reply.WriteInt32(addedRuleId_);
                }
                break;
            default:
                break;
        }
        return eCode_;
    }

    bool IsProxyObject() const override
    {
        return true;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        return true;
    }

    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        return 0;
    }

    std::u16string GetObjectDescriptor() const
    {
        return std::u16string();
    }

    void SetErrorCode(int32_t code)
    {
        eCode_ = code;
    }

    int32_t eCode_ = FIREWALL_SUCCESS;
    int32_t createChainId_ = IPC_MOCK_CHAIN_ID;
    uint32_t chainCount_ = 1;
    bool skipCreateReply_ = false;
    bool invalidChainReply_ = false;
    bool chainRulesReplyValid_ = true;
    int32_t addedRuleId_ = IPC_MOCK_RULE_ID;
    bool skipRuleIdReply_ = false;
    NetFirewallChainInfo chainInfo_;
    FirewallRulePage chainRulesPage_;

private:
    void WriteChainsReply(MessageParcel &reply)
    {
        reply.WriteUint32(chainCount_);
        if (chainCount_ > static_cast<uint32_t>(FIREWALL_CHAIN_MAX) || invalidChainReply_) {
            return;
        }
        for (uint32_t i = 0; i < chainCount_; ++i) {
            chainInfo_.Marshalling(reply);
        }
    }
};

sptr<NetFirewallChainConfig> MakeProxyChain()
{
    sptr<NetFirewallChainConfig> chain = sptr<NetFirewallChainConfig>::MakeSptr();
    if (chain == nullptr) {
        return nullptr;
    }
    chain->name = "proxy_chain";
    chain->priority = IPC_MOCK_PRIORITY;
    chain->defaultActionIn = FirewallRuleAction::RULE_DENY;
    chain->defaultActionOut = FirewallRuleAction::RULE_ALLOW;
    chain->ownerAppId = IPC_MOCK_UID;
    chain->authorizedAppIds = {IPC_MOCK_UID, IPC_MOCK_UID + IPC_MOCK_TOKEN};
    return chain;
}

sptr<NetFirewallChainUpdateConfig> MakeProxyUpdate()
{
    sptr<NetFirewallChainUpdateConfig> update = sptr<NetFirewallChainUpdateConfig>::MakeSptr();
    if (update == nullptr) {
        return nullptr;
    }
    update->name = std::string("proxy_chain_updated");
    update->priority = IPC_MOCK_PRIORITY;
    update->authorizedAppIds = std::vector<int32_t>{IPC_MOCK_UID};
    return update;
}

sptr<NetFirewallRule> MakeProxyRule()
{
    sptr<NetFirewallRule> rule = sptr<NetFirewallRule>::MakeSptr();
    if (rule == nullptr) {
        return nullptr;
    }
    rule->ruleId = 0;
    rule->userId = IPC_MOCK_UID;
    rule->ruleName = "proxy_rule";
    rule->ruleDescription = "proxy rule";
    rule->ruleDirection = NetFirewallRuleDirection::RULE_OUT;
    rule->ruleAction = FirewallRuleAction::RULE_ALLOW;
    rule->ruleType = NetFirewallRuleType::RULE_IP;
    rule->isEnabled = false;
    rule->appUid = IPC_MOCK_UID;
    return rule;
}

sptr<RequestParam> MakeProxyRequest()
{
    sptr<RequestParam> param = sptr<RequestParam>::MakeSptr();
    if (param == nullptr) {
        return nullptr;
    }
    param->page = IPC_MOCK_PAGE;
    param->pageSize = IPC_MOCK_PAGE_SIZE;
    param->orderField = NetFirewallOrderField::ORDER_BY_RULE_NAME;
    param->orderType = NetFirewallOrderType::ORDER_ASC;
    return param;
}

sptr<NetFirewallProxy> MakeProxy(const sptr<MockChainRemoteObject> &remote)
{
    return sptr<NetFirewallProxy>::MakeSptr(remote);
}

class MockChainClientStub : public MockNetFirewallServiceStub {
public:
    int32_t CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId) override
    {
        createCount_++;
        lastChain_ = chain;
        if (createRet_ == FIREWALL_SUCCESS) {
            chainId = IPC_MOCK_CHAIN_ID;
        }
        return createRet_;
    }

    int32_t DeleteNetFirewallChain(int32_t chainId) override
    {
        lastDeleteChainId_ = chainId;
        return deleteRet_;
    }

    int32_t UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain) override
    {
        updateCount_++;
        lastUpdateChainId_ = chainId;
        lastUpdate_ = chain;
        return updateRet_;
    }

    int32_t GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains) override
    {
        if (chainsRet_ != FIREWALL_SUCCESS) {
            return chainsRet_;
        }
        sptr<NetFirewallChainInfo> info = sptr<NetFirewallChainInfo>::MakeSptr();
        if (info == nullptr) {
            return FIREWALL_ERR_INTERNAL;
        }
        info->chainId = IPC_MOCK_CHAIN_ID_TWO;
        info->name = "client_chain";
        info->priority = IPC_MOCK_PRIORITY;
        chains.clear();
        chains.emplace_back(info);
        return FIREWALL_SUCCESS;
    }

    int32_t GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId) override
    {
        lastRulesChainId_ = chainId;
        lastRulesParam_ = requestParam;
        lastOwnerAppId_ = ownerAppId;
        if (rulesRet_ != FIREWALL_SUCCESS || info == nullptr) {
            return rulesRet_;
        }
        info->page = IPC_MOCK_PAGE;
        info->pageSize = IPC_MOCK_PAGE_SIZE;
        info->totalPage = IPC_MOCK_TOTAL_PAGE;
        NetFirewallRule rule = {};
        rule.ruleId = IPC_MOCK_TOKEN;
        rule.chainId = chainId;
        info->data = {rule};
        return FIREWALL_SUCCESS;
    }

    int32_t BeginNetFirewallChainTransaction(int32_t chainId) override
    {
        lastBeginChainId_ = chainId;
        return beginRet_;
    }

    int32_t AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t &ruleId) override
    {
        lastAddChainId_ = chainId;
        lastRule_ = rule;
        if (addRet_ == FIREWALL_SUCCESS) {
            ruleId = IPC_MOCK_RULE_ID;
        }
        return addRet_;
    }

    int32_t CommitNetFirewallChainTransaction(int32_t chainId) override
    {
        lastCommitChainId_ = chainId;
        return commitRet_;
    }

    int32_t AbortNetFirewallChainTransaction(int32_t chainId) override
    {
        lastAbortChainId_ = chainId;
        return abortRet_;
    }

    int32_t createRet_ = FIREWALL_SUCCESS;
    int32_t createCount_ = 0;
    sptr<NetFirewallChainConfig> lastChain_ = nullptr;
    int32_t deleteRet_ = FIREWALL_SUCCESS;
    int32_t lastDeleteChainId_ = -1;
    int32_t updateRet_ = FIREWALL_SUCCESS;
    int32_t updateCount_ = 0;
    int32_t lastUpdateChainId_ = -1;
    sptr<NetFirewallChainUpdateConfig> lastUpdate_ = nullptr;
    int32_t chainsRet_ = FIREWALL_SUCCESS;
    int32_t rulesRet_ = FIREWALL_SUCCESS;
    int32_t lastRulesChainId_ = -1;
    int32_t lastOwnerAppId_ = FIREWALL_OWNER_APP_ID_NONE;
    sptr<RequestParam> lastRulesParam_ = nullptr;
    int32_t beginRet_ = FIREWALL_SUCCESS;
    int32_t lastBeginChainId_ = -1;
    int32_t addRet_ = FIREWALL_SUCCESS;
    int32_t lastAddChainId_ = -1;
    sptr<NetFirewallRule> lastRule_ = nullptr;
    int32_t commitRet_ = FIREWALL_SUCCESS;
    int32_t lastCommitChainId_ = -1;
    int32_t abortRet_ = FIREWALL_SUCCESS;
    int32_t lastAbortChainId_ = -1;
};

class NetFirewallChainIpcTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp()
    {
        remote_ = sptr<MockChainRemoteObject>::MakeSptr();
        ASSERT_NE(remote_, nullptr);
        remote_->chainInfo_.chainId = IPC_MOCK_CHAIN_ID_TWO;
        remote_->chainInfo_.name = "proxy_chain";
        remote_->chainInfo_.priority = IPC_MOCK_PRIORITY;
        remote_->chainRulesPage_.page = IPC_MOCK_PAGE;
        remote_->chainRulesPage_.pageSize = IPC_MOCK_PAGE_SIZE;
        remote_->chainRulesPage_.totalPage = IPC_MOCK_TOTAL_PAGE;
        NetFirewallRule rule = {};
        rule.ruleId = IPC_MOCK_RULE_ID;
        rule.chainId = IPC_MOCK_RULE_CHAIN_ID;
        rule.userId = IPC_MOCK_UID;
        rule.ruleName = "proxy_rule";
        rule.ruleDescription = "proxy rule";
        rule.ruleDirection = NetFirewallRuleDirection::RULE_OUT;
        rule.ruleAction = FirewallRuleAction::RULE_ALLOW;
        rule.ruleType = NetFirewallRuleType::RULE_IP;
        rule.isEnabled = false;
        rule.appUid = IPC_MOCK_UID;
        rule.priority = IPC_MOCK_PRIORITY;
        rule.isLogEnabled = true;
        rule.ownerAppId = IPC_MOCK_UID;
        remote_->chainRulesPage_.data = {rule};
        proxy_ = MakeProxy(remote_);
        ASSERT_NE(proxy_, nullptr);
    }
    void TearDown()
    {
        remote_->SetErrorCode(FIREWALL_SUCCESS);
        remote_->skipCreateReply_ = false;
        remote_->invalidChainReply_ = false;
        remote_->chainRulesReplyValid_ = true;
        remote_->skipRuleIdReply_ = false;
        remote_->chainCount_ = IPC_MOCK_TOKEN;
    }

protected:
    sptr<MockChainRemoteObject> remote_ = nullptr;
    sptr<NetFirewallProxy> proxy_ = nullptr;
};
} // namespace

/**
 * @tc.name: ProxyCreateOrUpdateNullArgs001
 * @tc.desc: Proxy rejects null chain arguments before sending IPC requests.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyCreateOrUpdateNullArgs001, TestSize.Level1)
{
    int32_t chainId = -1;
    EXPECT_EQ(proxy_->CreateNetFirewallChain(nullptr, chainId), NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);
    sptr<NetFirewallChainUpdateConfig> nullUpdate = nullptr;
    EXPECT_EQ(proxy_->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, nullUpdate),
        NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);
    int32_t ruleId = -1;
    EXPECT_EQ(proxy_->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, nullptr, ruleId),
        NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);
    sptr<FirewallRulePage> page = sptr<FirewallRulePage>::MakeSptr();
    EXPECT_EQ(proxy_->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, nullptr, page, FIREWALL_OWNER_QUERY_ALL),
        NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);
}

/**
 * @tc.name: ProxyCreateChainSuccess001
 * @tc.desc: Create chain forwards the parcel and reads the returned chain id.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyCreateChainSuccess001, TestSize.Level1)
{
    sptr<NetFirewallChainConfig> chain = MakeProxyChain();
    ASSERT_NE(chain, nullptr);
    int32_t chainId = -1;
    EXPECT_EQ(proxy_->CreateNetFirewallChain(chain, chainId), FIREWALL_SUCCESS);
    EXPECT_EQ(chainId, IPC_MOCK_CHAIN_ID);

    remote_->skipCreateReply_ = true;
    EXPECT_EQ(proxy_->CreateNetFirewallChain(chain, chainId), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->skipCreateReply_ = false;
    remote_->SetErrorCode(FIREWALL_ERR_PERMISSION_DENIED);
    EXPECT_EQ(proxy_->CreateNetFirewallChain(chain, chainId), FIREWALL_ERR_PERMISSION_DENIED);
}

/**
 * @tc.name: ProxyCreateChainWriteFail001
 * @tc.desc: Oversized authorized app list makes chain marshalling fail in create and update.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyCreateChainWriteFail001, TestSize.Level1)
{
    sptr<NetFirewallChainConfig> chain = MakeProxyChain();
    ASSERT_NE(chain, nullptr);
    chain->authorizedAppIds.assign(FIREWALL_CHAIN_APP_ID_LIST_MAX + IPC_MOCK_TOKEN, IPC_MOCK_UID);
    int32_t chainId = -1;
    EXPECT_EQ(proxy_->CreateNetFirewallChain(chain, chainId),
        NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL);
    sptr<NetFirewallChainUpdateConfig> update = MakeProxyUpdate();
    ASSERT_NE(update, nullptr);
    update->authorizedAppIds = chain->authorizedAppIds;
    EXPECT_EQ(proxy_->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, update),
        NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL);
}

/**
 * @tc.name: ProxyDeleteAndUpdateChain001
 * @tc.desc: Delete and update forward chain ids and propagate remote error codes.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyDeleteAndUpdateChain001, TestSize.Level1)
{
    EXPECT_EQ(proxy_->DeleteNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    remote_->SetErrorCode(FIREWALL_ERR_CHAIN_NOT_EXIST);
    EXPECT_EQ(proxy_->DeleteNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_ERR_CHAIN_NOT_EXIST);
    remote_->SetErrorCode(FIREWALL_SUCCESS);
    sptr<NetFirewallChainUpdateConfig> update = MakeProxyUpdate();
    ASSERT_NE(update, nullptr);
    EXPECT_EQ(proxy_->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, update), FIREWALL_SUCCESS);
    remote_->SetErrorCode(FIREWALL_ERR_CHAIN_NOT_AUTHORIZED);
    EXPECT_EQ(proxy_->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, update),
        FIREWALL_ERR_CHAIN_NOT_AUTHORIZED);
}

/**
 * @tc.name: ProxyGetChainsSuccess001
 * @tc.desc: Get chains deserializes chain info entries from reply.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyGetChainsSuccess001, TestSize.Level1)
{
    std::vector<sptr<NetFirewallChainInfo>> chains;
    ASSERT_EQ(proxy_->GetNetFirewallChains(chains), FIREWALL_SUCCESS);
    ASSERT_EQ(chains.size(), static_cast<size_t>(1));
    EXPECT_EQ(chains[0]->chainId, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(chains[0]->priority, IPC_MOCK_PRIORITY);
    remote_->SetErrorCode(FIREWALL_ERR_PERMISSION_DENIED);
    EXPECT_EQ(proxy_->GetNetFirewallChains(chains), FIREWALL_ERR_PERMISSION_DENIED);
}

/**
 * @tc.name: ProxyGetChainsInvalidReply001
 * @tc.desc: Invalid chain count or malformed chain entry returns read data failure.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyGetChainsInvalidReply001, TestSize.Level1)
{
    std::vector<sptr<NetFirewallChainInfo>> chains;
    remote_->chainCount_ = FIREWALL_CHAIN_MAX + IPC_MOCK_TOKEN;
    EXPECT_EQ(proxy_->GetNetFirewallChains(chains), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->chainCount_ = 1;
    remote_->invalidChainReply_ = true;
    EXPECT_EQ(proxy_->GetNetFirewallChains(chains), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
}

/**
 * @tc.name: ProxyGetChainRules001
 * @tc.desc: Chain rules query deserializes page data and reports malformed replies.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyGetChainRules001, TestSize.Level1)
{
    sptr<RequestParam> param = MakeProxyRequest();
    sptr<FirewallRulePage> page = sptr<FirewallRulePage>::MakeSptr();
    ASSERT_NE(param, nullptr);
    ASSERT_NE(page, nullptr);
    ASSERT_EQ(proxy_->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, FIREWALL_OWNER_QUERY_ALL),
        FIREWALL_SUCCESS);
    EXPECT_EQ(page->totalPage, IPC_MOCK_TOTAL_PAGE);
    ASSERT_EQ(page->data.size(), static_cast<size_t>(1));
    EXPECT_EQ(page->data[0].chainId, IPC_MOCK_RULE_CHAIN_ID);
    remote_->chainRulesReplyValid_ = false;
    EXPECT_EQ(proxy_->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, FIREWALL_OWNER_QUERY_ALL),
        NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->SetErrorCode(FIREWALL_ERR_NO_RULE);
    EXPECT_EQ(proxy_->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, FIREWALL_OWNER_QUERY_ALL),
        FIREWALL_ERR_NO_RULE);
}

/**
 * @tc.name: ProxyTransactionMethods001
 * @tc.desc: Begin, commit and abort forward chain ids and propagate error codes.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyTransactionMethods001, TestSize.Level1)
{
    EXPECT_EQ(proxy_->BeginNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(proxy_->CommitNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(proxy_->AbortNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    remote_->SetErrorCode(FIREWALL_ERR_NO_CHAIN_TRANSACTION);
    EXPECT_EQ(proxy_->BeginNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        FIREWALL_ERR_NO_CHAIN_TRANSACTION);
    EXPECT_EQ(proxy_->CommitNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        FIREWALL_ERR_NO_CHAIN_TRANSACTION);
    EXPECT_EQ(proxy_->AbortNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        FIREWALL_ERR_NO_CHAIN_TRANSACTION);
}

/**
 * @tc.name: ProxyAddChainRule001
 * @tc.desc: Add chain rule marshals the rule, reads rule id and propagates errors.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyAddChainRule001, TestSize.Level1)
{
    sptr<NetFirewallRule> rule = MakeProxyRule();
    ASSERT_NE(rule, nullptr);
    int32_t ruleId = -1;
    EXPECT_EQ(proxy_->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId), FIREWALL_SUCCESS);
    EXPECT_EQ(ruleId, IPC_MOCK_RULE_ID);
    remote_->skipRuleIdReply_ = true;
    EXPECT_EQ(proxy_->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId),
        NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->skipRuleIdReply_ = false;
    remote_->SetErrorCode(FIREWALL_ERR_CHAIN_NOT_AUTHORIZED);
    EXPECT_EQ(proxy_->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId),
        FIREWALL_ERR_CHAIN_NOT_AUTHORIZED);
}

/**
 * @tc.name: ProxyAllMethodsWithoutRemote001
 * @tc.desc: Proxy methods return IPC connect failure when no remote object exists.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ProxyAllMethodsWithoutRemote001, TestSize.Level1)
{
    sptr<NetFirewallProxy> proxy = MakeProxy(nullptr);
    ASSERT_NE(proxy, nullptr);
    sptr<NetFirewallChainConfig> chain = MakeProxyChain();
    sptr<NetFirewallChainUpdateConfig> update = MakeProxyUpdate();
    sptr<NetFirewallRule> rule = MakeProxyRule();
    sptr<RequestParam> param = MakeProxyRequest();
    sptr<FirewallRulePage> page = sptr<FirewallRulePage>::MakeSptr();
    int32_t chainId = 0;
    int32_t ruleId = 0;
    std::vector<sptr<NetFirewallChainInfo>> chains;
    EXPECT_EQ(proxy->CreateNetFirewallChain(chain, chainId), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->DeleteNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, update),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->GetNetFirewallChains(chains), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, FIREWALL_OWNER_QUERY_ALL),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->BeginNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->CommitNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(proxy->AbortNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
}

/**
 * @tc.name: ClientChainForwarding001
 * @tc.desc: Client forwards chain CRUD calls to the bound service stub.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ClientChainForwarding001, TestSize.Level1)
{
    auto client = std::make_shared<NetFirewallClient>();
    sptr<MockChainClientStub> stub = sptr<MockChainClientStub>::MakeSptr();
    ASSERT_NE(stub, nullptr);
    client->netfirewallService_ = stub;
    sptr<NetFirewallChainConfig> chain = MakeProxyChain();
    ASSERT_NE(chain, nullptr);
    int32_t chainId = -1;
    ASSERT_EQ(client->CreateNetFirewallChain(chain, chainId), FIREWALL_SUCCESS);
    EXPECT_EQ(chainId, IPC_MOCK_CHAIN_ID);
    EXPECT_EQ(stub->createCount_, 1);
    EXPECT_EQ(stub->lastChain_, chain);
    stub->createRet_ = FIREWALL_ERR_INVALID_PARAMETER;
    chainId = -1;
    EXPECT_EQ(client->CreateNetFirewallChain(chain, chainId), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(chainId, -1);

    EXPECT_EQ(client->DeleteNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastDeleteChainId_, IPC_MOCK_CHAIN_ID_TWO);
    sptr<NetFirewallChainUpdateConfig> update = MakeProxyUpdate();
    ASSERT_NE(stub, nullptr);
    EXPECT_EQ(client->UpdateNetFirewallChain(IPC_MOCK_CHAIN_ID_TWO, update), FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastUpdateChainId_, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(stub->lastUpdate_, update);
}

/**
 * @tc.name: ClientChainQueryForwarding001
 * @tc.desc: Client forwards chain list and chain rule page queries.
 * @tc.type: FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ClientChainQueryForwarding001, TestSize.Level1)
{
    auto client = std::make_shared<NetFirewallClient>();
    sptr<MockChainClientStub> stub = sptr<MockChainClientStub>::MakeSptr();
    ASSERT_NE(stub, nullptr);
    client->netfirewallService_ = stub;

    std::vector<sptr<NetFirewallChainInfo>> chains;
    ASSERT_EQ(client->GetNetFirewallChains(chains), FIREWALL_SUCCESS);
    ASSERT_EQ(chains.size(), static_cast<size_t>(1));
    EXPECT_EQ(chains[0]->chainId, IPC_MOCK_CHAIN_ID_TWO);
    stub->chainsRet_ = FIREWALL_ERR_PERMISSION_DENIED;
    EXPECT_EQ(client->GetNetFirewallChains(chains), FIREWALL_ERR_PERMISSION_DENIED);

    sptr<RequestParam> param = MakeProxyRequest();
    sptr<FirewallRulePage> page = sptr<FirewallRulePage>::MakeSptr();
    ASSERT_NE(param, nullptr);
    ASSERT_NE(page, nullptr);
    ASSERT_EQ(client->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, IPC_MOCK_UID),
        FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastRulesChainId_, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(stub->lastRulesParam_, param);
    EXPECT_EQ(stub->lastOwnerAppId_, IPC_MOCK_UID);
    EXPECT_EQ(page->totalPage, IPC_MOCK_TOTAL_PAGE);
    stub->rulesRet_ = FIREWALL_ERR_NO_RULE;
    EXPECT_EQ(client->GetNetFirewallChainRules(IPC_MOCK_CHAIN_ID_TWO, param, page, IPC_MOCK_UID),
        FIREWALL_ERR_NO_RULE);
}

/**
 * @tc.name: ClientChainTransactionForwarding001
 * @tc.desc: Client forwards chain transaction calls and rule id output.
 * @tc.type = FUNC
 */
HWTEST_F(NetFirewallChainIpcTest, ClientChainTransactionForwarding001, TestSize.Level1)
{
    auto client = std::make_shared<NetFirewallClient>();
    sptr<MockChainClientStub> stub = sptr<MockChainClientStub>::MakeSptr();
    ASSERT_NE(stub, nullptr);
    client->netfirewallService_ = stub;
    sptr<NetFirewallRule> rule = MakeProxyRule();
    ASSERT_NE(rule, nullptr);

    EXPECT_EQ(client->BeginNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastBeginChainId_, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(client->CommitNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastCommitChainId_, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(client->AbortNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO), FIREWALL_SUCCESS);
    EXPECT_EQ(stub->lastAbortChainId_, IPC_MOCK_CHAIN_ID_TWO);
    int32_t ruleId = -1;
    ASSERT_EQ(client->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId), FIREWALL_SUCCESS);
    EXPECT_EQ(ruleId, IPC_MOCK_RULE_ID);
    EXPECT_EQ(stub->lastAddChainId_, IPC_MOCK_CHAIN_ID_TWO);
    EXPECT_EQ(stub->lastRule_, rule);

    stub->beginRet_ = FIREWALL_ERR_NO_CHAIN_TRANSACTION;
    EXPECT_EQ(client->BeginNetFirewallChainTransaction(IPC_MOCK_CHAIN_ID_TWO),
        FIREWALL_ERR_NO_CHAIN_TRANSACTION);
    stub->addRet_ = FIREWALL_ERR_CHAIN_NOT_AUTHORIZED;
    ruleId = -1;
    EXPECT_EQ(client->AddNetFirewallChainRule(IPC_MOCK_CHAIN_ID_TWO, rule, ruleId),
        FIREWALL_ERR_CHAIN_NOT_AUTHORIZED);
    EXPECT_EQ(ruleId, -1);
}
} // namespace NetManagerStandard
} // namespace OHOS
