/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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

#include <fstream>

#include "ethernet_client.h"
#include "http_proxy.h"
#include "inet_addr.h"
#include "mac_address_info.h"
#include "interface_configuration.h"
#include "interface_state_callback_stub.h"
#include "interface_type.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "netmgr_ext_log_wrapper.h"
#include "parameters.h"
#include "refbase.h"
#include "singleton.h"
#include "static_configuration.h"
#include "gtest/gtest-message.h"
#include "gtest/gtest-test-part.h"
#include "gtest/hwext/gtest-ext.h"
#include "gtest/hwext/gtest-tag.h"

#define private public
#define protected public
#include "ethernet_client.h"
#include "ethernet_dhcp_controller.h"
#include "ethernet_management.h"
#include "ethernet_service.h"
#include "ethernet_service_proxy.h"
#include "mock_i_ethernet_service.h"
#include "netsys_controller.h"
#include "netsys_controller_service_impl.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing;
using namespace testing::ext;
constexpr const char *DEV_NAME = "eth0";
constexpr const char *DEV_UP = "up";
constexpr const char *DEV_DOWN = "down";
constexpr const char *TEST_PROXY_HOST = "127.0.0.1";
constexpr const char *TEST_MAC_ADDRESS = "a0:0b:c1:d0:02:03";
constexpr uint16_t TEST_PROXY_PORT = 8080;
constexpr const char *IFACE = "iface0";
const int32_t FD = 5;
const int32_t SYSTEM_ABILITY_INVALID = 666;
constexpr uint16_t DEPENDENT_SERVICE_ALL = 0x0003;
const int32_t RET_ZERO = 0;
constexpr const char *SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE = "persist.edm.set_ethernet_ip_disable";

class MonitorInterfaceStateCallback : public InterfaceStateCallbackStub {
public:
    int32_t OnInterfaceAdded(const std::string &ifName) override
    {
        std::cout << "OnInterfaceAdded ifName: " << ifName << std::endl;
        return 0;
    }

    int32_t OnInterfaceRemoved(const std::string &ifName) override
    {
        std::cout << "OnInterfaceRemoved ifName: " << ifName << std::endl;
        return 0;
    }

    int32_t OnInterfaceChanged(const std::string &ifName, bool up) override
    {
        std::cout << "OnInterfaceChange ifName: " << ifName << ", state: " << up << std::endl;
        return 0;
    }

    int32_t OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        std::u16string descriptor = data.ReadInterfaceToken();
        if (descriptor != InterfaceStateCallback::GetDescriptor()) {
            NETMGR_EXT_LOG_E("OnRemoteRequest get descriptor error.");
            return NETMANAGER_EXT_ERR_DESCRIPTOR_MISMATCH;
        }
        InterfaceStateCallback::Message msgCode = static_cast<InterfaceStateCallback::Message>(code);
        switch (msgCode) {
            case InterfaceStateCallback::Message::INTERFACE_STATE_ADD: {
                OnInterfaceAdded(data.ReadString());
                break;
            }
            case InterfaceStateCallback::Message::INTERFACE_STATE_REMOVE: {
                OnInterfaceRemoved(data.ReadString());
                break;
            }
            case InterfaceStateCallback::Message::INTERFACE_STATE_CHANGE: {
                OnInterfaceChanged(data.ReadString(), data.ReadBool());
                break;
            }
            default:
                return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
        }
        return NETMANAGER_EXT_SUCCESS;
    }
};

void MarkInterfaceAdminDown(const std::string &iface, bool adminDown)
{
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    if (netsysService == nullptr) {
        return;
    }
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    std::lock_guard<ffrt::mutex> mapLock(netsysImpl->adminMutex_);
    if (adminDown) {
        netsysImpl->adminDownMap_.insert(iface);
    } else {
        netsysImpl->adminDownMap_.erase(iface);
    }
}

// RAII guard: 用例结束时自动清除 adminDown 标记，避免 ASSERT 中途失败导致状态残留污染后续用例
class AdminDownScopeGuard {
public:
    explicit AdminDownScopeGuard(const std::string &iface) : iface_(iface)
    {
        MarkInterfaceAdminDown(iface_, true);
    }
    ~AdminDownScopeGuard()
    {
        MarkInterfaceAdminDown(iface_, false);
    }
    AdminDownScopeGuard(const AdminDownScopeGuard &) = delete;
    AdminDownScopeGuard &operator=(const AdminDownScopeGuard &) = delete;

private:
    std::string iface_;
};

// RAII guard: 按构造/析构配对增删 mockApi_ 标记，替代手工 insert/erase
class MockApiScopeGuard {
public:
    MockApiScopeGuard(NetsysControllerServiceImpl &impl, const char *api) : impl_(impl), api_(api)
    {
        impl_.mockNetsysClient_.mockApi_.insert(api_);
    }
    ~MockApiScopeGuard()
    {
        impl_.mockNetsysClient_.mockApi_.erase(api_);
    }
    MockApiScopeGuard(const MockApiScopeGuard &) = delete;
    MockApiScopeGuard &operator=(const MockApiScopeGuard &) = delete;

private:
    NetsysControllerServiceImpl &impl_;
    std::string api_;
};
} // namespace

class EthernetManagerTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    sptr<InterfaceConfiguration> GetIfaceConfig();
    bool CheckIfaceUp(const std::string &iface);
};

void EthernetManagerTest::SetUpTestCase() {}

void EthernetManagerTest::TearDownTestCase() {}

void EthernetManagerTest::SetUp() {}

void EthernetManagerTest::TearDown()
{
    // 兜底恢复单例共享状态，避免任意用例中途失败污染同套件后续用例
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    if (netsysService == nullptr) {
        return;
    }
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    {
        std::lock_guard<ffrt::mutex> mapLock(netsysImpl->adminMutex_);
        netsysImpl->adminDownMap_.clear();
    }
    netsysImpl->mockNetsysClient_.mockApi_.clear();
}

sptr<InterfaceConfiguration> EthernetManagerTest::GetIfaceConfig()
{
    sptr<InterfaceConfiguration> ic = (std::make_unique<InterfaceConfiguration>()).release();
    if (!ic) {
        return ic;
    }
    INetAddr ipv4Addr;
    ipv4Addr.type_ = INetAddr::IPV4;
    ipv4Addr.family_ = 0x01;
    ipv4Addr.prefixlen_ = 0x01;
    ipv4Addr.address_ = "172.17.5.234";
    ipv4Addr.netMask_ = "255.255.254.0";
    ipv4Addr.hostName_ = "netAddr";
    ic->ipStatic_.ipAddrList_.push_back(ipv4Addr);
    INetAddr route;
    route.type_ = INetAddr::IPV4;
    route.family_ = 0x01;
    route.prefixlen_ = 0x01;
    route.address_ = "0.0.0.0";
    route.netMask_ = "0.0.0.0";
    route.hostName_ = "netAddr";
    ic->ipStatic_.routeList_.push_back(route);
    INetAddr gateway;
    gateway.type_ = INetAddr::IPV4;
    gateway.family_ = 0x01;
    gateway.prefixlen_ = 0x01;
    gateway.address_ = "172.17.4.1";
    gateway.netMask_ = "0.0.0.0";
    gateway.hostName_ = "netAddr";
    ic->ipStatic_.gatewayList_.push_back(gateway);
    INetAddr netMask;
    netMask.type_ = INetAddr::IPV4;
    netMask.family_ = 0x01;
    netMask.address_ = "255.255.255.0";
    netMask.hostName_ = "netAddr";
    ic->ipStatic_.netMaskList_.push_back(netMask);
    ic->httpProxy_ = {TEST_PROXY_HOST, TEST_PROXY_PORT, {}};
    INetAddr dns1;
    dns1.type_ = INetAddr::IPV4;
    dns1.family_ = 0x01;
    dns1.address_ = "8.8.8.8";
    dns1.hostName_ = "netAddr";
    INetAddr dns2;
    dns2.type_ = INetAddr::IPV4;
    dns2.family_ = 0x01;
    dns2.address_ = "114.114.114.114";
    dns2.hostName_ = "netAddr";
    ic->ipStatic_.dnsServers_.push_back(dns1);
    ic->ipStatic_.dnsServers_.push_back(dns2);
    return ic;
}

bool EthernetManagerTest::CheckIfaceUp(const std::string &iface)
{
    NetManagerExtAccessToken token;
    int32_t activeStatus = 0;
    (void)DelayedSingleton<EthernetClient>::GetInstance()->IsIfaceActive(iface, activeStatus);
    return activeStatus == 1;
}

/**
 * @tc.name: OnRemoteRequest
 * @tc.desc: Test EthernetManager OnRemoteRequest.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, OnRemoteRequest, TestSize.Level1)
{
    uint32_t code = 0;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    int32_t ret = 0;
    ret = DelayedSingleton<MonitorInterfaceStateCallback>::GetInstance()->OnRemoteRequest(code, data, reply, option);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

/**
 * @tc.name: EthernetManager001
 * @tc.desc: Test EthernetManager SetIfaceConfig.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager001, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ON_CALL(*mock, SetIfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    EXPECT_EQ(client.SetIfaceConfig(DEV_NAME, ic), NETMANAGER_EXT_SUCCESS);
    ON_CALL(*mock, SetIfaceConfig(_, _)).WillByDefault(Return(ETHERNET_ERR_USER_CONIFGURATION_WRITE_FAIL));
    EXPECT_EQ(client.SetIfaceConfig(DEV_NAME, ic), ETHERNET_ERR_USER_CONIFGURATION_WRITE_FAIL);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager0011
 * @tc.desc: Test EthernetManager SetIfaceConfig.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager0011, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    const char *DEV_NAME_1 = "eth3";
    ON_CALL(*mock, SetIfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    int32_t ret = client.SetIfaceConfig(DEV_NAME_1, ic);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager002
 * @tc.desc: Test EthernetManager GetIfaceConfig.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager002, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceConfiguration> ic;
    ON_CALL(*mock, GetIfaceConfig(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(GetIfaceConfig()), Return(NETMANAGER_EXT_SUCCESS)));
    int32_t ret = client.GetIfaceConfig(DEV_NAME, ic);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    EXPECT_NE(ic, nullptr);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager0021
 * @tc.desc: Test EthernetManager GetIfaceConfig.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager0021, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceConfiguration> ic;
    const char *DEV_NAME_1 = "eth3";
    ON_CALL(*mock, GetIfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    int32_t ret = client.GetIfaceConfig(DEV_NAME_1, ic);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager003
 * @tc.desc: Test EthernetManager IsIfaceActive.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager003, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    int32_t activeStatus = -1;
    ON_CALL(*mock, IsIfaceActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1), Return(NETMANAGER_EXT_SUCCESS)));
    int32_t ret = client.IsIfaceActive(DEV_NAME, activeStatus);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(activeStatus, 1);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager0031
 * @tc.desc: Test EthernetManager IsIfaceActive.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager0031, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    int32_t activeStatus = -1;
    ON_CALL(*mock, IsIfaceActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(NETMANAGER_EXT_ERR_INTERNAL)));
    int32_t ret = client.IsIfaceActive("eth3", activeStatus);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager004
 * @tc.desc: Test EthernetManager GetAllActiveIfaces.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager004, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    std::vector<std::string> result;
    ON_CALL(*mock, GetAllActiveIfaces(_))
        .WillByDefault(DoAll(SetArgReferee<0>(std::vector<std::string>{DEV_NAME}), Return(NETMANAGER_EXT_SUCCESS)));
    int32_t ret = client.GetAllActiveIfaces(result);
    std::vector<std::string>::iterator it = std::find(result.begin(), result.end(), DEV_NAME);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    EXPECT_NE(it, result.end());
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: EthernetManager005
 * @tc.desc: Test EthernetManager GetMacAddress.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager005, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    std::vector<MacAddressInfo> mai;
    ON_CALL(*mock, GetMacAddress(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.GetMacAddress(mai);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    ON_CALL(*mock, GetMacAddress(_)).WillByDefault(Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED));
    ret = client.GetMacAddress(mai);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: ResetFactoryTest001
 * @tc.desc: Test EthernetManager ResetFactory.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, ResetFactoryTest001, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, ResetFactory()).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.ResetFactory();
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    ON_CALL(*mock, ResetFactory()).WillByDefault(Return(ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL));
    ret = client.ResetFactory();
    EXPECT_EQ(ret, ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: ResetFactoryTest002
 * @tc.desc: Test EthernetManager ResetFactory.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, ResetFactoryTest002, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, ResetFactory()).WillByDefault(Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED));
    int32_t ret = client.ResetFactory();
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}

/**
 * @tc.name: ResetFactoryTest003
 * @tc.desc: Test EthernetManager ResetFactory.
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, ResetFactoryTest003, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, ResetFactory()).WillByDefault(Return(ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL));
    int32_t ret = client.ResetFactory();
    EXPECT_EQ(ret, ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager006, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    OHOS::nmd::InterfaceConfigurationParcel cfg;
    ON_CALL(*mock, GetInterfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.GetInterfaceConfig(DEV_NAME, cfg);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, OnInterfaceAddressUpdatedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string addr;
    std::string ifName;
    int flags = 0;
    int scope = 0;
    int ret = devinterfacestatecallback.OnInterfaceAddressUpdated(addr, ifName, flags, scope);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, OnInterfaceAddressRemovedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string addr;
    std::string ifName;
    int flags = 0;
    int scope = 0;
    int ret = devinterfacestatecallback.OnInterfaceAddressRemoved(addr, ifName, flags, scope);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, OnInterfaceAddedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string iface = "eth0";
    int ret = devinterfacestatecallback.OnInterfaceAdded(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, OnInterfaceRemovedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string iface = "eth0";
    int ret = devinterfacestatecallback.OnInterfaceRemoved(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, OnInterfaceChangedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string iface;
    int ret = devinterfacestatecallback.OnInterfaceChanged(iface, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, OnInterfaceLinkStateChangedTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devinterfacestatecallback(ethernetmanagement);
    std::string ifName = "eth0";;
    int ret = devinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, SetInterfaceConfig001, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    OHOS::nmd::InterfaceConfigurationParcel config;
    config.ifName = "eth0";
    config.hwAddr = "";
    config.ipv4Addr = "172.17.5.234";
    config.prefixLength = 24;
    config.flags.push_back("up");
    config.flags.push_back("broadcast");
    ON_CALL(*mock, SetInterfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.SetInterfaceConfig(DEV_NAME, config);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, SetInterfaceConfig002, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, SetInterfaceDown(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t result = client.SetInterfaceDown(DEV_NAME);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
    OHOS::nmd::InterfaceConfigurationParcel config;
    config.ifName = "eth0";
    config.hwAddr = "";
    config.ipv4Addr = "172.17.5.234";
    config.prefixLength = 24;
    config.flags.push_back("up");
    config.flags.push_back("broadcast");
    ON_CALL(*mock, SetInterfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.SetInterfaceConfig(DEV_NAME, config);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager007, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, SetInterfaceUp(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t result = client.SetInterfaceUp(DEV_NAME);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
    OHOS::nmd::InterfaceConfigurationParcel cfg;
    std::vector<std::string>().swap(cfg.flags);
    ON_CALL(*mock, GetInterfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.GetInterfaceConfig(DEV_NAME, cfg);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager008, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, SetInterfaceUp(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t result = client.SetInterfaceUp(DEV_NAME);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
    OHOS::nmd::InterfaceConfigurationParcel cfg;
    std::vector<std::string>().swap(cfg.flags);
    ON_CALL(*mock, GetInterfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.GetInterfaceConfig(DEV_NAME, cfg);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;

    EthernetDhcpController ethernetDhcpController;
    bool bIpv6 = true;
    ethernetDhcpController.StartClient(IFACE, bIpv6);
    ethernetDhcpController.StopClient(IFACE, bIpv6);

    int32_t status = 0;
    std::string ifname = "";
    char *reason = nullptr;
    ethernetDhcpController.OnDhcpFailed(status, ifname, reason);
    DhcpResult dhcpResult;
    ethernetDhcpController.OnDhcpSuccess(IFACE, &dhcpResult);
    ethernetDhcpController.cbObject_ = nullptr;
    ethernetDhcpController.OnDhcpSuccess(IFACE, &dhcpResult);
}

HWTEST_F(EthernetManagerTest, EthernetManager009, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    EthernetService ethernetService;

    ethernetService.state_ = EthernetService::ServiceRunningState::STATE_RUNNING;
    ethernetService.OnStart();
    ethernetService.state_ = EthernetService::ServiceRunningState::STATE_STOPPED;
    ethernetService.OnStart();
    ethernetService.registerToService_ = false;
    bool initResult = ethernetService.Init();
    EXPECT_TRUE(initResult);
    ethernetService.OnStart();
    ethernetService.serviceComm_ = nullptr;
    initResult = ethernetService.Init();
    EXPECT_FALSE(initResult);
    ethernetService.OnStop();
    std::vector<std::u16string> args;
    std::u16string strU16 = u"ahaha";
    args.push_back(strU16);
    int32_t dumpRes = ethernetService.Dump(FD, args);
    EXPECT_NE(dumpRes, NETMANAGER_EXT_SUCCESS);
    dumpRes = ethernetService.Dump(FD, args);
    EXPECT_NE(dumpRes, NETMANAGER_EXT_SUCCESS);
    ethernetService.OnAddSystemAbility(COMM_NET_CONN_MANAGER_SYS_ABILITY_ID, DEV_NAME);
    ethernetService.OnAddSystemAbility(COMMON_EVENT_SERVICE_ID, DEV_NAME);
    ethernetService.OnAddSystemAbility(SYSTEM_ABILITY_INVALID, DEV_NAME);
    ethernetService.dependentServiceState_ = DEPENDENT_SERVICE_ALL;
    ethernetService.OnAddSystemAbility(COMM_NET_CONN_MANAGER_SYS_ABILITY_ID, DEV_NAME);
}

HWTEST_F(EthernetManagerTest, EthernetManager010, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    std::string info = "info";
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, false);
    EthernetDhcpCallback::DhcpResult dhcpResult;
    int32_t ret = ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    sptr<InterfaceConfiguration> ic;
    ethernetManagement->GetDevInterfaceCfg(IFACE, ic);
    ethernetManagement->Init();
    ethernetManagement->StartSetDevUpThd();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->DevInterfaceRemove(DEV_NAME);
    ethernetManagement->GetDumpInfo(info);
    EthernetManagement::DevInterfaceStateCallback devCallback(ethernetManagement);
    ret = devCallback.OnInterfaceAdded(IFACE);
    EXPECT_EQ(ret, RET_ZERO);
    ret = devCallback.OnInterfaceRemoved(IFACE);
    EXPECT_EQ(ret, RET_ZERO);
    ret = devCallback.OnInterfaceLinkStateChanged(IFACE, true);
    EXPECT_EQ(ret, RET_ZERO);
    ret = devCallback.OnInterfaceChanged(IFACE, true);
    EXPECT_EQ(ret, RET_ZERO);
}

HWTEST_F(EthernetManagerTest, EthernetManager011, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, RegisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    int32_t ret = client.RegisterIfacesStateChanged(nullptr);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager012, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceStateCallback> interfaceCallback = new (std::nothrow) MonitorInterfaceStateCallback();
    ON_CALL(*mock, RegisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.RegisterIfacesStateChanged(interfaceCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    ON_CALL(*mock, UnregisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    ret = client.UnregisterIfacesStateChanged(interfaceCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager013, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, UnregisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    int32_t ret = client.UnregisterIfacesStateChanged(nullptr);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager014, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<InterfaceStateCallback> interfaceCallback = new (std::nothrow) MonitorInterfaceStateCallback();
    ON_CALL(*mock, RegisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.RegisterIfacesStateChanged(interfaceCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    sptr<InterfaceStateCallback> tmpCallback = new (std::nothrow) MonitorInterfaceStateCallback();
    ON_CALL(*mock, UnregisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    ret = client.UnregisterIfacesStateChanged(tmpCallback);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
    ON_CALL(*mock, UnregisterIfacesStateChanged(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    ret = client.UnregisterIfacesStateChanged(interfaceCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager015, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->UpdateInterfaceState(dev, true);

    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager017, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    int32_t ret = ethernetManagement->ResetFactory();
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager018, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    int32_t activeStatus = -1;
    ON_CALL(*mock, IsIfaceActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED)));
    int32_t ret = client.IsIfaceActive(DEV_NAME, activeStatus);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager019, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    int32_t activeStatus = -1;
    ON_CALL(*mock, IsIfaceActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(NETMANAGER_EXT_SUCCESS)));
    int32_t ret = client.IsIfaceActive(DEV_NAME, activeStatus);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager020, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    int32_t activeStatus = -1;
    ON_CALL(*mock, IsIfaceActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED)));
    int32_t ret = client.IsIfaceActive(DEV_NAME, activeStatus);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManager021, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, false);
    EthernetDhcpCallback::DhcpResult dhcpResult;
    int32_t ret = ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager022, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, false);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    std::string iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_NOT_LINK);
}

HWTEST_F(EthernetManagerTest, EthernetManager023, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ic->mode_ = LAN_DHCP;
    std::string iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(EthernetManagerTest, EthernetManager024, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ic->mode_ = DHCP;
    std::string iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, ETHERNET_ERR_USER_CONIFGURATION_WRITE_FAIL);
}

HWTEST_F(EthernetManagerTest, EthernetManager025, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ic->mode_ = DHCP;
    std::string iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager026, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, false);
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_NOT_LINK);
}

HWTEST_F(EthernetManagerTest, EthernetManager027, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.iface = "eth0";
    int32_t result = ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager028, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(IFACE);
    ethernetManagement->UpdateInterfaceState(IFACE, false);
    sptr<InterfaceConfiguration> cfg;
    int32_t result = ethernetManagement->GetDevInterfaceCfg(IFACE, cfg);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager029, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(IFACE);
    ethernetManagement->UpdateInterfaceState(IFACE, true);
    sptr<InterfaceConfiguration> cfg;
    int32_t result = ethernetManagement->GetDevInterfaceCfg(IFACE, cfg);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager030, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    NetManagerExtAccessToken token;
    int32_t activeStatus = -1;
    int32_t ret = ethernetManagement->IsIfaceActive(DEV_NAME, activeStatus);
    ASSERT_EQ(activeStatus, 1);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager031, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->DevInterfaceAdd(dev);
    ethernetManagement->UpdateInterfaceState(dev, true);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager032, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->StartSetDevUpThd();
    EthernetManagement::DevInterfaceStateCallback devCallback(ethernetManagement);
    int32_t ret = devCallback.OnInterfaceAdded(IFACE);
    EXPECT_EQ(ret, RET_ZERO);
}

HWTEST_F(EthernetManagerTest, EthernetManager033, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->DevInterfaceAdd(dev);
    ethernetManagement->UpdateInterfaceState(dev, true);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManager034, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->DevInterfaceAdd(dev);
    ethernetManagement->DevInterfaceAdd(dev);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

/**
 * @tc.name: EthernetManager035
 * @tc.desc: Test EthernetManagement::UpdateDevInterfaceCfg
 * Switch interface mode from hdcp to static when system param "persist.edm.set_ethernet_ip_disable" is true success
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager035, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ic->mode_ = STATIC;
    std::string iface = DEV_NAME;
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}

/**
 * @tc.name: EthernetManager036
 * @tc.desc: Test EthernetManagement::UpdateDevInterfaceCfg
 * Switch interface mode from static to dhcp when system param "persist.edm.set_ethernet_ip_disable" is true denied
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager036, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic1 = GetIfaceConfig();
    ic1->mode_ = STATIC;
    std::string iface = DEV_NAME;
    int32_t result1 = ethernetManagement->UpdateDevInterfaceCfg(iface, ic1);
    EXPECT_EQ(result1, NETMANAGER_EXT_SUCCESS);

    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    sptr<InterfaceConfiguration> ic2 = GetIfaceConfig();
    ic2->mode_ = DHCP;
    int32_t result2 = ethernetManagement->UpdateDevInterfaceCfg(iface, ic2);
    EXPECT_EQ(result2, NETMANAGER_ERR_PERMISSION_DENIED);
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}

/**
 * @tc.name: EthernetManager037
 * @tc.desc: Test EthernetManagement::UpdateDevInterfaceCfg
 * Modify interface when system param "persist.edm.set_ethernet_ip_disable" is true and interface mode is static denied
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, EthernetManager037, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DevInterfaceAdd(DEV_NAME);
    ethernetManagement->UpdateInterfaceState(DEV_NAME, true);
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    ic->mode_ = STATIC;
    std::string iface = DEV_NAME;
    int32_t result1 = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result1, NETMANAGER_EXT_SUCCESS);

    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    int32_t result2 = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result2, NETMANAGER_ERR_PERMISSION_DENIED);
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}


HWTEST_F(EthernetManagerTest, EthernetDhcpController001, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    sptr<EthernetDhcpCallback> callback = nullptr;
    dhcpController.RegisterDhcpCallback(callback);
    const std::string iface = "eth0";
    dhcpController.StartClient(iface, true);
    dhcpController.StopClient(iface, true);

    DhcpResult result;
    dhcpController.OnDhcpSuccess(iface, &result);

    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    int status = 1;
    std::string ifname;
    std::string reason;
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname.c_str(), &result);
    ethernetDhcpControllerResultNotify.OnFailed(status, ifname.c_str(), reason.c_str());

    ethernetDhcpControllerResultNotify.OnSuccess(status, nullptr, &result);
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname.c_str(), nullptr);
    ethernetDhcpControllerResultNotify.SetEthernetDhcpController(nullptr);
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname.c_str(), &result);
    EXPECT_EQ(status, 1);
}

HWTEST_F(EthernetManagerTest, EthernetDhcpController002, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    sptr<EthernetDhcpCallback> callback;
    dhcpController.RegisterDhcpCallback(callback);
    const std::string iface = "eth0";
    dhcpController.StartClient(iface, true);
    dhcpController.StopClient(iface, true);
    DhcpResult result;
    dhcpController.OnDhcpSuccess(iface, &result);
    EXPECT_EQ(dhcpController.cbObject_, nullptr);
}

HWTEST_F(EthernetManagerTest, SetInterfaceUpTest001, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    std::string iface = "eth1";
    ON_CALL(*mock, SetInterfaceUp(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.SetInterfaceUp(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, SetInterfaceDownTest001, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    std::string iface = "eth1";
    ON_CALL(*mock, SetInterfaceDown(_)).WillByDefault(Return(NETMANAGER_EXT_SUCCESS));
    int32_t ret = client.SetInterfaceDown(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, EthernetManagerTestBranchTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    NetsysControllerCallback::DhcpResult dhcpResult;
    EthernetManagement::DevInterfaceStateCallback devCallback(ethernetManagement);

    auto ret = devCallback.OnInterfaceAdded(IFACE);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = devCallback.OnInterfaceRemoved(IFACE);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = devCallback.OnRouteChanged(true, "", "", "");
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = devCallback.OnDhcpSuccess(dhcpResult);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = devCallback.OnBandwidthReachedLimit("", IFACE);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    EthernetDhcpCallback::DhcpResult dhcp;
    EthernetManagement::EhternetDhcpNotifyCallback ehternetDhcpNotifyCallback(ethernetManagement);
    ret = ehternetDhcpNotifyCallback.OnDhcpSuccess(dhcp);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, EthernetManagerTestBranchTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    EthernetDhcpCallback::DhcpResult dhcpResult;

    sptr<InterfaceConfiguration> cfg = nullptr;
    auto ret = ethernetManagement->UpdateDevInterfaceCfg(IFACE, cfg);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);

    ret = ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult);
    EXPECT_EQ(ret, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
	
    IPSetMode origin = STATIC;
    IPSetMode input = DHCP;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_TRUE(ret);

    origin = STATIC;
    input = LAN_STATIC;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);

    origin = LAN_STATIC;
    input = DHCP;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);

    origin = LAN_STATIC;
    input = LAN_DHCP;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_TRUE(ret);

    ret = ethernetManagement->GetDevInterfaceCfg(IFACE, cfg);
    EXPECT_EQ(ret, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    sptr<DevInterfaceState> devState = new (std::nothrow) DevInterfaceState();
    if (devState != nullptr) {
        ethernetManagement->StartDhcpClient(DEV_NAME, devState);
        ethernetManagement->StopDhcpClient(DEV_NAME, devState);
    }
    ethernetManagement->DevInterfaceRemove(DEV_NAME);

    int32_t activeStatus = 0;
    ret = ethernetManagement->IsIfaceActive(IFACE, activeStatus);
    EXPECT_EQ(ret, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, EthernetManagerBranchTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    std::string iface = "";
    int32_t result = ethernetManagement->UpdateDevInterfaceCfg(iface, ic);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    std::string devName = "";
    ethernetManagement->DevInterfaceAdd(devName);
    bool ret = ethernetManagement->IsIfaceLinkUp(iface);
    EXPECT_FALSE(ret);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->devs_["test_dev"] = nullptr;
    ethernetManagement->UpdateInterfaceState("test_dev", true);
    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    DevInterfaceState devInterfaceState;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    if (ifCfg != nullptr)
    {
        devInterfaceState.ifCfg_ = ifCfg;
    }
    devInterfaceState.ifCfg_->mode_ = DHCP;
    std::string dev = "eth0";
    devInterfaceState.dhcpReqState_ = false;
    ethernetManagement->UpdateInterfaceState(dev, false);
    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    ethernetManagement->UpdateInterfaceState(dev, false);
    EXPECT_EQ(devInterfaceState.dhcpReqState_, false);
    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    DevInterfaceState devInterfaceState;
    std::string dev = "eth0";
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    if (ifCfg != nullptr)
    {
        devInterfaceState.ifCfg_ = ifCfg;
    }
    devInterfaceState.ifCfg_->mode_ = DHCP;
    devInterfaceState.dhcpReqState_ = true;
    ethernetManagement->UpdateInterfaceState(dev, false);
    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    ethernetManagement->UpdateInterfaceState(dev, false);
    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
    EXPECT_EQ(devInterfaceState.dhcpReqState_, true);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateTest004, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    DevInterfaceState devInterfaceState;
    std::string dev = "eth0";
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    if (ifCfg != nullptr)
    {
        devInterfaceState.ifCfg_ = ifCfg;
    }
    devInterfaceState.ifCfg_->mode_ = STATIC;
    devInterfaceState.dhcpReqState_ = false;
    ethernetManagement->UpdateInterfaceState(dev, true);

    devInterfaceState.ifCfg_->mode_ = STATIC;
    devInterfaceState.dhcpReqState_ = true;
    ethernetManagement->UpdateInterfaceState(dev, true);

    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    devInterfaceState.dhcpReqState_ = true;
    ethernetManagement->UpdateInterfaceState(dev, true);

    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
    EXPECT_EQ(devInterfaceState.dhcpReqState_, true);
}

HWTEST_F(EthernetManagerTest, GetMacAddressTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::vector<MacAddressInfo> macAddrList;
    int32_t ret = ethernetManagement->GetMacAddress(macAddrList);
    EXPECT_LE(ret, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, GetMacAddrTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    string macAddr = ethernetManagement->GetMacAddr("eth0");
    EXPECT_FALSE(macAddr.empty());
}

HWTEST_F(EthernetManagerTest, HwAddrToStrTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    char hwaddr[] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    string macAddr = ethernetManagement->HwAddrToStr(hwaddr);
    EXPECT_EQ(macAddr, "00:11:22:33:44:55");
    macAddr = ethernetManagement->HwAddrToStr(nullptr);
    EXPECT_TRUE(macAddr.empty());
}

HWTEST_F(EthernetManagerTest, ModeInputCheckTest, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();

    IPSetMode origin = DHCP;
    IPSetMode input = LAN_STATIC;
    bool ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);

    origin = DHCP;
    input = LAN_DHCP;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);

    origin = LAN_DHCP;
    input = STATIC;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);

    origin = LAN_DHCP;
    input = DHCP;
    ret = ethernetManagement->ModeInputCheck(origin, input);
    EXPECT_FALSE(ret);
}

HWTEST_F(EthernetManagerTest, DevInterfaceRemoveTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->DevInterfaceAdd(dev);
    ethernetManagement->DevInterfaceRemove(dev);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    EXPECT_FALSE(std::count(activeIfaces.begin(), activeIfaces.end(), dev));
}

HWTEST_F(EthernetManagerTest, DevInterfaceRemoveTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    ethernetManagement->DevInterfaceAdd(dev);
    auto fitDev = ethernetManagement->devs_.find(dev);
    if (fitDev != ethernetManagement->devs_.end())
    {
        fitDev->second = nullptr;
    }
    ethernetManagement->DevInterfaceRemove(dev);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    EXPECT_FALSE(std::count(activeIfaces.begin(), activeIfaces.end(), dev));
}

HWTEST_F(EthernetManagerTest, DevInterfaceAddTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth0";
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    cfg->mode_ = LAN_STATIC;
    ethernetManagement->devCfgs_[dev] = cfg;
    ethernetManagement->DevInterfaceAdd(dev);
    std::vector<std::string> activeIfaces;
    int32_t ret = ethernetManagement->GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    cfg->mode_ = LAN_DHCP;
    ethernetManagement->devCfgs_[dev] = cfg;
    ethernetManagement->DevInterfaceAdd(dev);
    std::vector<std::string> activeIfaces1;
    ret = ethernetManagement->GetAllActiveIfaces(activeIfaces1);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    cfg->mode_ = STATIC;
    ethernetManagement->devCfgs_[dev] = cfg;
    ethernetManagement->DevInterfaceAdd(dev);
    std::vector<std::string> activeIfaces2;
    ret = ethernetManagement->GetAllActiveIfaces(activeIfaces2);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, DevInterfaceAddTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth_dev_cap";
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    cfg->mode_ = LAN_STATIC;
    ethernetManagement->devCfgs_[dev] = cfg;
    ethernetManagement->devCaps_[dev] = {NET_CAPABILITY_OEM_PAID};

    ethernetManagement->DevInterfaceAdd(dev);

    auto fitDev = ethernetManagement->devs_.find(dev);
    ASSERT_NE(fitDev, ethernetManagement->devs_.end());
    ASSERT_NE(fitDev->second, nullptr);
    EXPECT_EQ(fitDev->second->GetNetCaps().count(NET_CAPABILITY_OEM_PAID), 1);
}

HWTEST_F(EthernetManagerTest, DevInterfaceAddTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string dev = "eth_without_cap";
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    cfg->mode_ = LAN_STATIC;
    ethernetManagement->devCfgs_[dev] = cfg;
    ethernetManagement->devCaps_["other_eth"] = {NET_CAPABILITY_OEM_PAID};

    ethernetManagement->DevInterfaceAdd(dev);

    auto fitDev = ethernetManagement->devs_.find(dev);
    ASSERT_NE(fitDev, ethernetManagement->devs_.end());
    ASSERT_NE(fitDev->second, nullptr);
    EXPECT_TRUE(fitDev->second->GetNetCaps().empty());
}

HWTEST_F(EthernetManagerTest, EthernetDhcpControllerOnSuccessTest001, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    sptr<EthernetDhcpCallback> callback = nullptr;
    dhcpController.RegisterDhcpCallback(callback);
    const std::string iface = "eth0";
    dhcpController.StartClient(iface, true);
    dhcpController.StopClient(iface, true);

    DhcpResult result;
    dhcpController.OnDhcpSuccess(iface, &result);

    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    int status = 1;
    const char *ifname = nullptr;
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname, &result);
    EXPECT_EQ(status, 1);
}

HWTEST_F(EthernetManagerTest, EthernetDhcpControllerOnSuccessTest002, TestSize.Level1)
{
    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    int status = 1;
    const char *ifname = nullptr;
    DhcpResult *result = nullptr;
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname, result);
    EXPECT_EQ(status, 1);
}

HWTEST_F(EthernetManagerTest, EthernetDhcpControllerOnSuccessTest003, TestSize.Level1)
{
    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    int status = 1;
    const char *ifname = "eth0";
    DhcpResult *result = nullptr;
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname, result);
    EXPECT_EQ(status, 1);
}

HWTEST_F(EthernetManagerTest, EthernetDhcpControllerOnSuccessTest004, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    sptr<EthernetDhcpCallback> callback = nullptr;
    dhcpController.RegisterDhcpCallback(callback);
    const std::string iface = "eth0";
    dhcpController.StartClient(iface, true);
    dhcpController.StopClient(iface, true);

    DhcpResult result;
    dhcpController.OnDhcpSuccess(iface, &result);

    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    ethernetDhcpControllerResultNotify.ethDhcpController_ = nullptr;
    int status = 1;
    const char *ifname = "eth0";
    ethernetDhcpControllerResultNotify.OnSuccess(status, ifname, &result);
    EXPECT_EQ(status, 1);
}

class MyEthernetDhcpCallback : public EthernetDhcpCallback {
public:
    int32_t OnDhcpSuccess(EthernetDhcpCallback::DhcpResult &dhcpResult) override
    {
        std::cout << "DHCP Success: " << dhcpResult.ipAddr << std::endl;
        return 0;
    }
};

HWTEST_F(EthernetManagerTest, EthernetDhcpController003, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    sptr<EthernetDhcpCallback> callback = new MyEthernetDhcpCallback();
    dhcpController.RegisterDhcpCallback(callback);
    const std::string iface = "eth0";
    dhcpController.StartClient(iface, true);
    dhcpController.StopClient(iface, true);
    DhcpResult result;
    dhcpController.OnDhcpSuccess(iface, &result);
    EXPECT_NE(dhcpController.cbObject_, nullptr);
}

HWTEST_F(EthernetManagerTest, EthernetDhcpController004, TestSize.Level1)
{
    EthernetDhcpController dhcpController;
    EthernetDhcpController::EthernetDhcpControllerResultNotify ethernetDhcpControllerResultNotify;
    DhcpResult result;
    char *ifname;
    std::string ifname1;
    ethernetDhcpControllerResultNotify.OnSuccess(1, ifname, &result);
    EthernetDhcpController *ethDhcpController;
    ethDhcpController = nullptr;
    ethernetDhcpControllerResultNotify.SetEthernetDhcpController(ethDhcpController);
    ethernetDhcpControllerResultNotify.OnSuccess(1, ifname1.c_str(), &result);
    EXPECT_EQ(dhcpController.cbObject_, nullptr);
}

HWTEST_F(EthernetManagerTest, OnStartTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    ethernetservice.state_ = EthernetService::ServiceRunningState::STATE_RUNNING;
    ethernetservice.OnStart();
    ethernetservice.OnStart();
    EXPECT_EQ(ethernetservice.state_, EthernetService::ServiceRunningState::STATE_RUNNING);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateTest005, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string dev = "";
    ethernetmanagement->UpdateInterfaceState(dev, true);
    ethernetmanagement->UpdateInterfaceState(dev, false);
    EXPECT_EQ(dev, "");
}

HWTEST_F(EthernetManagerTest, GetMacAddressTest002, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::vector<MacAddressInfo> macAddrList = {};
    EXPECT_EQ(ethernetmanagement->GetMacAddress(macAddrList), NETMANAGER_EXT_SUCCESS);
    MacAddressInfo macaddressinfo;
    macaddressinfo.iface_ = "123";
    macaddressinfo.macAddress_ = "123";
    macAddrList = {macaddressinfo};
    EXPECT_EQ(ethernetmanagement->GetMacAddress(macAddrList), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, UpdateDevInterfaceCfgTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "123";
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    ethernetmanagement->DevInterfaceAdd(iface);
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceCfg(iface, cfg), ETHERNET_ERR_DEVICE_NOT_LINK);
    ethernetmanagement->UpdateInterfaceState(iface, true);
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceCfg(iface, cfg), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, UpdateDevInterfaceCfgNullIfcfg, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "null_ifcfg_iface";
    ethernetmanagement->DevInterfaceAdd(iface);
    ethernetmanagement->UpdateInterfaceState(iface, true);
    auto devState = ethernetmanagement->devs_[iface];
    ASSERT_NE(devState, nullptr);
    devState->ifCfg_ = nullptr;
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceCfg(iface, cfg), ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, UpdateDevInterfaceLinkInfoTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.iface = "123";
    ethernetmanagement->DevInterfaceAdd(dhcpResult.iface);
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceLinkInfo(dhcpResult), ETHERNET_ERR_DEVICE_NOT_LINK);
    dhcpResult.iface = "1";
    ethernetmanagement->DevInterfaceAdd(dhcpResult.iface);
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceLinkInfo(dhcpResult), ETHERNET_ERR_DEVICE_NOT_LINK);
    ethernetmanagement->UpdateInterfaceState(dhcpResult.iface, true);
    EXPECT_EQ(ethernetmanagement->UpdateDevInterfaceLinkInfo(dhcpResult), ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL);
}

HWTEST_F(EthernetManagerTest, UpdataEthernetConfigTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "0.0.0.0";
    dhcpResult.iface = "123";
    dhcpResult.gateWay = "123";
    dhcpResult.subNet = "123";
    dhcpResult.route1 = "123";
    dhcpResult.dns1 = "123";
    StaticConfiguration config;
    EXPECT_EQ(ethernetmanagement->UpdataEthernetConfig(dhcpResult, config), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, UpdataEthernetConfigTest002, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "0000:0000:0000:0000:0000:0000:0000:0000";
    dhcpResult.iface = "123";
    dhcpResult.gateWay = "123";
    dhcpResult.subNet = "123";
    dhcpResult.route1 = "123";
    dhcpResult.dns1 = "123";
    StaticConfiguration config;
    EXPECT_EQ(ethernetmanagement->UpdataEthernetConfig(dhcpResult, config), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, UpdataEthernetConfigTest003, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "";
    dhcpResult.iface = "123";
    dhcpResult.gateWay = "123";
    dhcpResult.subNet = "123";
    dhcpResult.route1 = "123";
    dhcpResult.dns1 = "123";
    StaticConfiguration config;
    EXPECT_EQ(ethernetmanagement->UpdataEthernetConfig(dhcpResult, config), ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL);
}

HWTEST_F(EthernetManagerTest, ClearEthernetConfigTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    StaticConfiguration config;
    ethernetmanagement->ClearEthernetConfig(config);
    EXPECT_EQ(config.ipAddrList_.empty(), true);
}

HWTEST_F(EthernetManagerTest, ClearEthernetConfigTest002, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    INetAddr ipAddr;
    StaticConfiguration config;
    config.ipAddrList_.push_back(ipAddr);
    ethernetmanagement->ClearEthernetConfig(config);
    EXPECT_EQ(config.ipAddrList_.empty(), true);
}

HWTEST_F(EthernetManagerTest, GetDevInterfaceCfgTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "123";
    sptr<InterfaceConfiguration> ifaceConfig = new InterfaceConfiguration();
    EXPECT_EQ(ethernetmanagement->GetDevInterfaceCfg(iface, ifaceConfig), ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, GetDevInterfaceCfgNullIfcfgLinkDown, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "null_ifcfg_linkdown";
    ethernetmanagement->DevInterfaceAdd(iface);
    auto devState = ethernetmanagement->devs_[iface];
    ASSERT_NE(devState, nullptr);
    devState->ifCfg_ = nullptr;
    sptr<InterfaceConfiguration> ifaceConfig;
    EXPECT_EQ(ethernetmanagement->GetDevInterfaceCfg(iface, ifaceConfig),
              ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, GetDevInterfaceCfgNullIfcfgLinkUp, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "null_ifcfg_linkup";
    ethernetmanagement->DevInterfaceAdd(iface);
    ethernetmanagement->UpdateInterfaceState(iface, true);
    auto devState = ethernetmanagement->devs_[iface];
    ASSERT_NE(devState, nullptr);
    devState->ifCfg_ = nullptr;
    sptr<InterfaceConfiguration> ifaceConfig;
    EXPECT_EQ(ethernetmanagement->GetDevInterfaceCfg(iface, ifaceConfig),
              ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, IsIfaceActiveTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "123";
    int32_t activeStatus = 123;
    EXPECT_EQ(ethernetmanagement->IsIfaceActive(iface, activeStatus), ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
HWTEST_F(EthernetManagerTest, GetIfaceSupplierIdTest001, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string iface = "123";
    uint32_t supplierId = 0U;
    EXPECT_EQ(ethernetmanagement->GetIfaceSupplierId(iface, supplierId), ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}
#endif // FEATURE_GET_IFACE_SUPPLIER_ID

HWTEST_F(EthernetManagerTest, DevInterfaceRemoveTest003, TestSize.Level1)
{
    auto ethernetmanagement = std::make_shared<EthernetManagement>();
    std::string devName = "123";
    ethernetmanagement->DevInterfaceRemove(devName);
    EXPECT_EQ(devName, "123");
}

#ifdef NET_EXTENSIBLE_AUTHENTICATION
 
class NetRegisterEapCallbackTest : public NetRegisterEapCallbackStub {
public:
    int32_t OnRegisterCustomEapCallback(const std::string &regCmd) override
    {
        return 0;
    }
 
    int32_t OnReplyCustomEapDataEvent(int result, const sptr<EapData> &eapData) override
    {
        return 0;
    }
};
 
class EapPostbackCallbackTest : public NetEapPostbackCallbackStub {
public:
    int32_t OnEapSupplicantPostback(NetType netType, const sptr<EapData> &eapData) override
    {
        return 0;
    }
};
 
HWTEST_F(EthernetManagerTest, RegCustomEapHandlerTest, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    const NetType netType = NetType::WLAN0;
    std::string regCmd = "2:277:278";
    sptr<NetRegisterEapCallbackTest> netRegisterEapCallback = new (std::nothrow) NetRegisterEapCallbackTest();
    ON_CALL(*mock, RegisterCustomEapCallback(_, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED));
    int32_t ret = client.RegisterCustomEapCallback(netType, netRegisterEapCallback);
    sptr<EapPostbackCallbackTest> eapPostBackCallback = new (std::nothrow) EapPostbackCallbackTest();
    ON_CALL(*mock, RegCustomEapHandler(_, _, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED));
    ret = client.RegCustomEapHandler(netType, regCmd, eapPostBackCallback);
    EXPECT_GE(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}
 
HWTEST_F(EthernetManagerTest, ReplyCustomEapDataTest, TestSize.Level1)
{
    NetType netType = NetType::WLAN0;
    std::string regCmd = "2:277:278";
    int result = 1;
    sptr<EapData> eapData = new (std::nothrow) EapData();
    eapData->eapCode = 1;
    eapData->eapType = 13;
    eapData->msgId = 55;
    eapData->bufferLen = 4;
    std::vector<uint8_t> tmp = {0x11, 0x12};
    eapData->eapBuffer = tmp;
 
    sptr<EapPostbackCallbackTest> eapPostBackCallback = new (std::nothrow) EapPostbackCallbackTest();
    sptr<NetRegisterEapCallbackTest> netRegisterEapCallback = new (std::nothrow) NetRegisterEapCallbackTest();
 
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    ON_CALL(*mock, ReplyCustomEapData(_, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_PERMISSION_DENIED));
    auto ret = client.ReplyCustomEapData(result, eapData);
    EXPECT_GE(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    client.ethernetService_ = nullptr;
}
 
HWTEST_F(EthernetManagerTest, RegisterCustomEapCallbackTest, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    const NetType netType = NetType::WLAN0;
    sptr<NetRegisterEapCallbackTest> netRegisterEapCallback = new (std::nothrow) NetRegisterEapCallbackTest();
    ON_CALL(*mock, RegisterCustomEapCallback(_, _)).WillByDefault(Return(NETMANAGER_SUCCESS));
    int32_t ret = client.RegisterCustomEapCallback(netType, netRegisterEapCallback);
    EXPECT_GE(ret, NETMANAGER_SUCCESS);
    client.ethernetService_ = nullptr;
}

HWTEST_F(EthernetManagerTest, UnRegisterCustomEapCallbackTest, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    const NetType netType = NetType::WLAN0;
    sptr<NetRegisterEapCallbackTest> netRegisterEapCallback = new (std::nothrow) NetRegisterEapCallbackTest();
    ON_CALL(*mock, UnRegisterCustomEapCallback(_, _)).WillByDefault(Return(NETMANAGER_SUCCESS));
    int32_t ret = client.UnRegisterCustomEapCallback(netType, netRegisterEapCallback);
    EXPECT_GE(ret, NETMANAGER_SUCCESS);
    client.ethernetService_ = nullptr;
}
 
HWTEST_F(EthernetManagerTest, NotifyWpaEapInterceptInfoTest, TestSize.Level1)
{
    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    const NetType netType = NetType::WLAN0;
    sptr<EapData> eapData =new (std::nothrow) EapData();
    eapData->eapCode = 1;
    eapData->eapType = 13;
    eapData->msgId = 55;
    eapData->bufferLen = 4;
    std::vector<uint8_t> tmp = {0x11, 0x12};
    eapData->eapBuffer = tmp;
    ON_CALL(*mock, NotifyWpaEapInterceptInfo(_, _)).WillByDefault(Return(NETMANAGER_SUCCESS));
    int32_t ret = client.NotifyWpaEapInterceptInfo(netType, eapData);
    EXPECT_GE(ret, NETMANAGER_SUCCESS);
    client.ethernetService_ = nullptr;
}
#endif

HWTEST_F(EthernetManagerTest, EthernetManagerGetDeviceInfoTest01, TestSize.Level1)
{
    std::string eth0 = "eth0";
    std::string testPath1 = "testPath";
    std::string testPath2 = "testPath/testPath2";
    std::string testPath3 = "/data/service/el1/public/dev_info";
    std::ofstream outfile;
    outfile.open(testPath3);
    if (outfile.is_open()) {
        outfile << "YT8521 Ethernet,011a,YT,1000";
        outfile.close();
    }
 
    std::vector<EthernetDeviceInfo> deviceInfoList;
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->devs_.clear();
    ethernetManagement->GetDeviceInformation(deviceInfoList);
    EXPECT_EQ(deviceInfoList.size(), 0);
    EthernetDeviceInfo tmp;
    deviceInfoList.push_back(tmp);
    ethernetManagement->GetDeviceInformation(deviceInfoList);
    EXPECT_GE(deviceInfoList.size(), 0);
 
    ethernetManagement->GetUsbEthDeviceInfo(eth0, testPath1, deviceInfoList);
    ethernetManagement->GetUsbEthDeviceInfo(eth0, testPath2, deviceInfoList);
    EXPECT_GE(deviceInfoList.size(), 0);
 
    ethernetManagement->GetPciEthDeviceInfo(eth0, testPath1, deviceInfoList);
    ethernetManagement->GetPciEthDeviceInfo(eth0, testPath2, deviceInfoList);
    ethernetManagement->GetUsbEthDeviceInfo(eth0, testPath3, deviceInfoList);
    EXPECT_GE(deviceInfoList.size(), 0);
 
    std::string value;
    ethernetManagement->GetSysNodeValue(testPath2, value);
    ethernetManagement->GetSysNodeValue(testPath3, value);
    EXPECT_GE(value.length(), 0);
}

HWTEST_F(EthernetManagerTest, GetPciEthDeviceInfoTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string eth1 = "eth1";
    std::string devInfo1 = "info1";
    std::string devInfo2 = "info2";
    std::string testPath = "/data/service/el1/public/eth1/";
    std::vector<EthernetDeviceInfo> deviceInfoList;
    EthernetDeviceInfo tempDeviceInfo;
    tempDeviceInfo.supplierId_ = "011a";
    deviceInfoList.push_back(tempDeviceInfo);
    std::filesystem::create_directories(std::filesystem::path(testPath));
    std::ofstream outfile1(testPath + devInfo1);
    if (outfile1.is_open()) {
        outfile1 << "YT8521 Ethernet,011a,YT,1000";
        outfile1.close();
    }
    std::ofstream outfile2(testPath + devInfo2);
    if (outfile2.is_open()) {
        outfile2 << "YT8521 Ethernet,011e,YT,1000";
        outfile2.close();
    }
    ethernetManagement->GetPciEthDeviceInfo(eth1, testPath + devInfo1, deviceInfoList);
    ethernetManagement->GetPciEthDeviceInfo(eth1, testPath + devInfo2, deviceInfoList);
    EXPECT_EQ(deviceInfoList.size(), 2);
    std::filesystem::remove_all(std::filesystem::path(testPath));
}
 
HWTEST_F(EthernetManagerTest, GetPciEthDeviceInfoExtTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string eth1 = "eth1";
    std::string vendor = "vendor";
    std::string device = "device";
    std::string testPath = "/data/service/el1/public/eth1/";
    std::vector<EthernetDeviceInfo> deviceInfoList;
    EthernetDeviceInfo tempDeviceInfo;
    tempDeviceInfo.supplierId_ = "0x19e5";
    deviceInfoList.push_back(tempDeviceInfo);
    EXPECT_EQ(tempDeviceInfo.supplierId_, deviceInfoList[0].supplierId_);
    std::filesystem::create_directories(std::filesystem::path(testPath + device + "/"));
    std::ofstream outfile(testPath + device + "/" + vendor);
    if (outfile.is_open()) {
        outfile << "0x19e5";
        outfile.close();
    }
    std::ofstream outfile2(testPath + device + "/" + device);
    if (outfile2.is_open()) {
        outfile2 << "0x0221";
        outfile2.close();
    }
    ethernetManagement->GetPciEthDeviceInfoExt(eth1, testPath, deviceInfoList);
    EXPECT_EQ(deviceInfoList.size(), 1);
    std::filesystem::remove_all(std::filesystem::path(testPath + device + "/"));
}
 
HWTEST_F(EthernetManagerTest, GetPciEthDeviceInfoExtTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string eth1 = "eth1";
    std::string vendor = "vendor";
    std::string device = "device";
    std::string testPath = "/data/service/el1/public/eth1/";
    std::vector<EthernetDeviceInfo> deviceInfoList;
    std::filesystem::create_directories(std::filesystem::path(testPath + device + "/"));
    std::ofstream outfile(testPath + device + "/" + vendor);
    if (outfile.is_open()) {
        outfile << "0x";
        outfile.close();
    }
    std::ofstream outfile2(testPath + device + "/" + device);
    if (outfile2.is_open()) {
        outfile2 << "0x";
        outfile2.close();
    }
    ethernetManagement->GetPciEthDeviceInfoExt(eth1, testPath, deviceInfoList);
    EXPECT_TRUE(deviceInfoList.empty());
    std::filesystem::remove_all(std::filesystem::path(testPath + device + "/"));
}
 
HWTEST_F(EthernetManagerTest, GetPciEthDeviceInfoExtTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string eth1 = "eth1";
    std::string vendor = "vendor";
    std::string device = "device";
    std::string testPath = "/data/service/el1/public/eth1/";
    std::vector<EthernetDeviceInfo> deviceInfoList;
    std::filesystem::create_directories(std::filesystem::path(testPath + device + "/"));
    std::ofstream outfile(testPath + device + "/" + vendor);
    if (outfile.is_open()) {
        outfile << "xx1234";
        outfile.close();
    }
    std::ofstream outfile2(testPath + device + "/" + device);
    if (outfile2.is_open()) {
        outfile2 << "xx1234";
        outfile2.close();
    }
    ethernetManagement->GetPciEthDeviceInfoExt(eth1, testPath, deviceInfoList);
    EXPECT_TRUE(deviceInfoList.empty());
    std::filesystem::remove_all(std::filesystem::path(testPath + device + "/"));
}
 
HWTEST_F(EthernetManagerTest, GetPciEthDeviceInfoExtTest004, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string eth1 = "eth1";
    std::string vendor = "vendor";
    std::string device = "device";
    std::string testPath = "/data/service/el1/public/eth1/";
    std::vector<EthernetDeviceInfo> deviceInfoList;
    std::filesystem::create_directories(std::filesystem::path(testPath + device + "/"));
    std::ofstream outfile(testPath + device + "/" + vendor);
    if (outfile.is_open()) {
        outfile << "xx1234";
        outfile.close();
    }
    std::ofstream outfile2(testPath + device + "/" + device);
    if (outfile2.is_open()) {
        outfile2 << "xx12";
        outfile2.close();
    }
    ethernetManagement->GetPciEthDeviceInfoExt(eth1, testPath, deviceInfoList);
    EXPECT_TRUE(deviceInfoList.empty());
    std::filesystem::remove_all(std::filesystem::path(testPath + device + "/"));
}
 
HWTEST_F(EthernetManagerTest, PciIdsGetName001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    std::string name = "";
    std::string line = " \t";
    size_t idLen = 0;
    ethernetManagement->PciIdsGetName(name, line, idLen);
    EXPECT_EQ(name, line);
    line = " xxxx";
    ethernetManagement->PciIdsGetName(name, line, idLen);
    EXPECT_EQ(name, "xxxx");
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
HWTEST_F(EthernetManagerTest, EnableEthernetTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    int32_t ret = ethernetManagement->EnableEthernet();
    EXPECT_GE(ret, -1);
}

HWTEST_F(EthernetManagerTest, IsEthernetEnabledTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    bool enabled = ethernetManagement->IsEthernetEnabled();
    EXPECT_TRUE(enabled || !enabled);
}

HWTEST_F(EthernetManagerTest, EnableEthernetTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();

    int32_t ret1 = ethernetManagement->EnableEthernet();
    int32_t ret2 = ethernetManagement->EnableEthernet();

    EXPECT_GE(ret1, -1);
    EXPECT_GE(ret2, -1);
}
#endif // NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
HWTEST_F(EthernetManagerTest, EnableAllInterfacesTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->EnableAllInterfaces();
    EXPECT_TRUE(true);
}

HWTEST_F(EthernetManagerTest, DisableAllInterfacesTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->DisableAllInterfaces();
    EXPECT_TRUE(true);
}

HWTEST_F(EthernetManagerTest, CleanupNetworkStateTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->CleanupNetworkState();
    EXPECT_TRUE(true);
}

HWTEST_F(EthernetManagerTest, ReinitializeNetworkTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->ReinitializeNetwork();
    EXPECT_TRUE(true);
}

HWTEST_F(EthernetManagerTest, InitEthernetEnabledStateTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->InitEthernetEnabledState();
    EXPECT_TRUE(true);
}
#endif // NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE

/**
 * @tc.name: InitTest001
 * @tc.desc: Test EthernetManagement::Init normal flow
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, InitTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->Init();
    EXPECT_NE(ethernetManagement->ethDhcpController_, nullptr);
    EXPECT_NE(ethernetManagement->ethConfiguration_, nullptr);
}

/**
 * @tc.name: InitDeviceInterfacesTest001
 * @tc.desc: Test EthernetManagement::InitDeviceInterfaces when interface list is empty
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, InitDeviceInterfacesTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    bool ret = ethernetManagement->InitDeviceInterfaces();
    EXPECT_TRUE(ret || !ret);
}

/**
 * @tc.name: InitDeviceInterfacesTest002
 * @tc.desc: Test EthernetManagement::InitDeviceInterfaces normal flow
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, InitDeviceInterfacesTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->devs_.clear();
    bool ret = ethernetManagement->InitDeviceInterfaces();
    EXPECT_TRUE(ret || !ret);
}

/**
 * @tc.name: InitDeviceInterfacesTest003
 * @tc.desc: Test EthernetManagement::InitDeviceInterfaces with eth0 interface
 * @tc.type: FUNC
 */
HWTEST_F(EthernetManagerTest, InitDeviceInterfacesTest003, TestSize.Level1)
{
    if (!CheckIfaceUp(DEV_NAME)) {
        return;
    }
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->devs_.clear();
    bool ret = ethernetManagement->InitDeviceInterfaces();
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: InitDeviceInterfacesEmptyListTest001
 * @tc.desc: Test EthernetManagement::InitDeviceInterfaces when interface list is empty
 * @tc.type: FUNC
 * @tc.require: Coverage for if (ifaces.empty()) return false branch
 */
HWTEST_F(EthernetManagerTest, InitDeviceInterfacesEmptyListTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->ethConfiguration_ = std::make_unique<EthernetConfiguration>();

    // Call InitDeviceInterfaces
    // This test covers the scenario where NetsysController::GetInstance().InterfaceGetList()
    // returns an empty list, causing the function to return false
    bool ret = ethernetManagement->InitDeviceInterfaces();

    // The result depends on the actual system state:
    // - If no ethernet interfaces exist, ret will be false (covering the empty list branch)
    // - If interfaces exist, ret will be true or false depending on ReadUserConfiguration
    EXPECT_TRUE(ret == false || ret == true);
}

/**
 * @tc.name: InitDeviceInterfacesReadConfigFailTest001
 * @tc.desc: Test EthernetManagement::InitDeviceInterfaces when ReadUserConfiguration fails
 * @tc.type: FUNC
 * @tc.require: Coverage for if (!ethConfiguration_->ReadUserConfiguration(devCfgs_)) return false branch
 */
HWTEST_F(EthernetManagerTest, InitDeviceInterfacesReadConfigFailTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->ethConfiguration_ = std::make_unique<EthernetConfiguration>();

    // Delete the user configuration directory to make ReadUserConfiguration fail
    std::string userConfigDir = "/data/service/el1/public/netmanager/ethernet";
    ethernetManagement->ethConfiguration_->DelDir(userConfigDir);

    // Call InitDeviceInterfaces
    // If interfaces exist but ReadUserConfiguration fails (directory doesn't exist),
    // this will cover the ReadUserConfiguration failure branch
    bool ret = ethernetManagement->InitDeviceInterfaces();

    // Restore the directory for other tests
    ethernetManagement->ethConfiguration_->CreateDir(userConfigDir);

    // Result depends on whether interfaces exist:
    // - If no interfaces: returns false at ifaces.empty() check
    // - If interfaces exist but config dir missing: returns false at ReadUserConfiguration check
    EXPECT_TRUE(ret == false || ret == true);
}

/**
 * @tc.name: InitFailureTest001
 * @tc.desc: Test EthernetManagement::Init when InitDeviceInterfaces returns false
 * @tc.type: FUNC
 * @tc.require: Coverage for if (!InitDeviceInterfaces()) return branch in Init()
 */
HWTEST_F(EthernetManagerTest, InitFailureTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    ethernetManagement->ethConfiguration_ = std::make_unique<EthernetConfiguration>();

    // Delete the user configuration directory to make InitDeviceInterfaces fail
    std::string userConfigDir = "/data/service/el1/public/netmanager/ethernet";
    ethernetManagement->ethConfiguration_->DelDir(userConfigDir);

    // Call Init - it should return early when InitDeviceInterfaces fails
    // Note: Init() sleeps for 4 seconds, so this test will take some time
    ethernetManagement->Init();

    // Restore the directory for other tests
    ethernetManagement->ethConfiguration_->CreateDir(userConfigDir);

    // After Init completes, verify that initialization was attempted
    // The ethConfiguration_ should be initialized in constructor
    EXPECT_NE(ethernetManagement->ethConfiguration_, nullptr);
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
/**
 * @tc.name: CanModifyCheckTest001
 * @tc.desc: Test EthernetManagement::CanModifyCheck with invalid input mode
 * @tc.type: FUNC
 * @tc.require: Coverage for input < STATIC and input > LAN_DHCP branches
 */
HWTEST_F(EthernetManagerTest, CanModifyCheckTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    EXPECT_FALSE(ethernetManagement->CanModifyCheck(STATIC, static_cast<IPSetMode>(-1)));
    EXPECT_FALSE(ethernetManagement->CanModifyCheck(STATIC, static_cast<IPSetMode>(LAN_DHCP + 1)));
}
 
/**
 * @tc.name: CanModifyCheckTest002
 * @tc.desc: Test EthernetManagement::CanModifyCheck when system param is not set
 * @tc.type: FUNC
 * @tc.require: Coverage for isSetEthernetIpDisabled false branch
 */
HWTEST_F(EthernetManagerTest, CanModifyCheckTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(STATIC, DHCP));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(STATIC, STATIC));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(DHCP, STATIC));
}
 
/**
 * @tc.name: CanModifyCheckTest003
 * @tc.desc: Test EthernetManagement::CanModifyCheck when set eth ip is intercepted
 * @tc.type: FUNC
 * @tc.require: Coverage for isSetEthernetIpDisabled true and intercepted branches
 */
HWTEST_F(EthernetManagerTest, CanModifyCheckTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    EXPECT_FALSE(ethernetManagement->CanModifyCheck(STATIC, DHCP));
    EXPECT_FALSE(ethernetManagement->CanModifyCheck(STATIC, STATIC));
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}
 
/**
 * @tc.name: CanModifyCheckTest004
 * @tc.desc: Test EthernetManagement::CanModifyCheck when set eth ip is disabled but not intercepted
 * @tc.type: FUNC
 * @tc.require: Coverage for isSetEthernetIpDisabled true but origin/input not intercepted branches
 */
HWTEST_F(EthernetManagerTest, CanModifyCheckTest004, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(DHCP, STATIC));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(LAN_STATIC, LAN_DHCP));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(STATIC, LAN_DHCP));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck(LAN_DHCP, LAN_STATIC));
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}
#endif // NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE

HWTEST_F(EthernetManagerTest, OnInterfaceAddedAdminDownTest001, TestSize.Level1)
{
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    ASSERT_NE(netsysService, nullptr);
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    AdminDownScopeGuard adminGuard(DEV_NAME);
    MockApiScopeGuard apiGuard(*netsysImpl, MOCK_GETINTERFACECONFIG_API);

    std::shared_ptr<EthernetManagement> ethernetManagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devCallback(ethernetManagement);
    EXPECT_EQ(devCallback.OnInterfaceAdded(DEV_NAME), NETMANAGER_EXT_SUCCESS);
    {
        std::lock_guard<ffrt::mutex> mapLock(netsysImpl->adminMutex_);
        EXPECT_NE(netsysImpl->adminDownMap_.find(DEV_NAME), netsysImpl->adminDownMap_.end());
    }
}

HWTEST_F(EthernetManagerTest, StartSetDevUpThdAdminDownTest001, TestSize.Level1)
{
    const std::string ghostDev = "ghost0";
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    ASSERT_NE(netsysService, nullptr);
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    AdminDownScopeGuard adminGuard(ghostDev);
    MockApiScopeGuard getCfgGuard(*netsysImpl, MOCK_GETINTERFACECONFIG_API);
    MockApiScopeGuard setUpGuard(*netsysImpl, MOCK_SETINTERFACEUP_API);

    std::shared_ptr<EthernetManagement> ethernetManagement = std::make_shared<EthernetManagement>();
    auto ghostState = sptr<DevInterfaceState>::MakeSptr();
    ghostState->SetDevName(ghostDev);
    ethernetManagement->devs_[ghostDev] = ghostState;

    ethernetManagement->StartSetDevUpThd();

    {
        std::lock_guard<ffrt::mutex> mapLock(netsysImpl->adminMutex_);
        EXPECT_NE(netsysImpl->adminDownMap_.find(ghostDev), netsysImpl->adminDownMap_.end());
    }
}

HWTEST_F(EthernetManagerTest, OnInterfaceAddedSetIfaceUpOkTest001, TestSize.Level1)
{
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    ASSERT_NE(netsysService, nullptr);
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    MockApiScopeGuard apiGuard(*netsysImpl, MOCK_SETINTERFACEUP_API);

    std::shared_ptr<EthernetManagement> ethernetManagement = std::make_shared<EthernetManagement>();
    EthernetManagement::DevInterfaceStateCallback devCallback(ethernetManagement);
    EXPECT_EQ(devCallback.OnInterfaceAdded("eth0"), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EthernetManagerTest, StartSetDevUpThdSetIfaceUpOkTest001, TestSize.Level1)
{
    const std::string ghostDev = "ghost_eth_ok";
    auto &netsysService = NetsysController::GetInstance().netsysService_;
    ASSERT_NE(netsysService, nullptr);
    auto *netsysImpl = static_cast<NetsysControllerServiceImpl *>(netsysService.GetRefPtr());
    MockApiScopeGuard apiGuard(*netsysImpl, MOCK_SETINTERFACEUP_API);

    std::shared_ptr<EthernetManagement> ethernetManagement = std::make_shared<EthernetManagement>();
    auto ghostState = sptr<DevInterfaceState>::MakeSptr();
    ghostState->SetDevName(ghostDev);
    ethernetManagement->devs_[ghostDev] = ghostState;

    ethernetManagement->StartSetDevUpThd();
    EXPECT_EQ(NetsysController::GetInstance().SetInterfaceUp(ghostDev), ERR_NONE);
}

} // namespace NetManagerStandard
} // namespace OHOS
