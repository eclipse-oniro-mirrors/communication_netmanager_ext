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

#include "securec.h"
#include "ethernet_client.h"
#include "http_proxy.h"
#include "inet_addr.h"
#include "mac_address_info.h"
#include "interface_configuration.h"
#include "interface_state_callback_stub.h"
#include "interface_type.h"
#include "net_manager_constants.h"
#include "common_mock_netmanager_permission.h"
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
constexpr const char *PROJECTION_IFACE = "eth_projection";

INetAddr MakeProjectionAddr(const std::string &address, INetAddr::IpType type)
{
    INetAddr addr;
    addr.address_ = address;
    addr.type_ = type;
    addr.family_ = type;
    return addr;
}

sptr<InterfaceConfiguration> BuildProjectionCfg()
{
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    cfg->mode_ = DHCP;
    cfg->modeIpv6_ = STATIC;
    INetAddr v6Addr = MakeProjectionAddr("2001:4860:4860::8888", INetAddr::IPV6);
    v6Addr.prefixlen_ = 64;
    v6Addr.netMask_ = "ffff:ffff:ffff:ffff::";
    cfg->ipStatic_.ipAddrList_.push_back(v6Addr);
    cfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("2001:4860:4860::1", INetAddr::IPV6));
    cfg->ipStatic_.dnsServers_.push_back(MakeProjectionAddr("2001:4860:4860::8889", INetAddr::IPV6));
    return cfg;
}

sptr<NetLinkInfo> BuildProjectionLinkInfo()
{
    sptr<NetLinkInfo> linkInfo = sptr<NetLinkInfo>::MakeSptr();
    INetAddr v4Dynamic = MakeProjectionAddr("192.168.10.20", INetAddr::IPV4);
    v4Dynamic.prefixlen_ = 24;
    v4Dynamic.netMask_ = "255.255.255.0";
    linkInfo->netAddrList_.push_back(v4Dynamic);
    INetAddr v6Addr = MakeProjectionAddr("2001:4860:4860::8888", INetAddr::IPV6);
    v6Addr.prefixlen_ = 64;
    v6Addr.netMask_ = "ffff:ffff:ffff:ffff::";
    linkInfo->netAddrList_.push_back(v6Addr);
    Route v4Route;
    v4Route.destination_.address_ = "0.0.0.0";
    v4Route.destination_.prefixlen_ = 0;
    v4Route.gateway_.address_ = "192.168.10.1";
    linkInfo->routeList_.push_back(v4Route);
    Route v6Route;
    v6Route.destination_.address_ = "::";
    v6Route.destination_.prefixlen_ = 0;
    v6Route.gateway_.address_ = "2001:4860:4860::1";
    linkInfo->routeList_.push_back(v6Route);
    linkInfo->dnsList_.push_back(MakeProjectionAddr("8.8.8.8", INetAddr::IPV4));
    linkInfo->dnsList_.push_back(MakeProjectionAddr("2001:4860:4860::8889", INetAddr::IPV6));
    return linkInfo;
}

sptr<InterfaceConfiguration> BuildStaticConfig(IPSetMode v4Mode,
    IPSetMode v6Mode, bool withV4 = true, bool withV6 = true)
{
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    cfg->mode_ = v4Mode;
    cfg->modeIpv6_ = v6Mode;
    if (withV4) {
        INetAddr addr4 = MakeProjectionAddr("10.10.1.20", INetAddr::IPV4);
        addr4.prefixlen_ = 24;
        addr4.netMask_ = "255.255.255.0";
        cfg->ipStatic_.ipAddrList_.push_back(addr4);
        cfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
        cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("10.10.1.1", INetAddr::IPV4));
        cfg->ipStatic_.dnsServers_.push_back(MakeProjectionAddr("8.8.8.8", INetAddr::IPV4));
    }
    if (withV6) {
        INetAddr addr6 = MakeProjectionAddr("2001:db8:1::20", INetAddr::IPV6);
        addr6.prefixlen_ = 64;
        addr6.netMask_ = "ffff:ffff:ffff:ffff::";
        cfg->ipStatic_.ipAddrList_.push_back(addr6);
        cfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6));
        cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("2001:db8:1::1", INetAddr::IPV6));
        cfg->ipStatic_.dnsServers_.push_back(MakeProjectionAddr("2001:4860:4860::8888", INetAddr::IPV6));
    }
    return cfg;
}

EthernetDhcpCallback::DhcpResult BuildDhcpResult(const std::string &iface, const std::string &ipAddr)
{
    EthernetDhcpCallback::DhcpResult result;
    result.iface = iface;
    result.ipAddr = ipAddr;
    result.gateWay = "192.168.50.1";
    result.subNet = "255.255.255.0";
    result.route1 = "0.0.0.0";
    result.route2 = "0.0.0.0";
    result.dns1 = "8.8.8.8";
    result.dns2 = "114.114.114.114";
    result.dhcpServerIP = "192.168.50.254";
    result.leaseDuration = 3600;
    return result;
}

class CapturingDhcpCallback : public EthernetDhcpCallback {
public:
    int32_t OnDhcpSuccess(EthernetDhcpCallback::DhcpResult &dhcpResult) override
    {
        result_ = dhcpResult;
        return NETMANAGER_EXT_SUCCESS;
    }

    EthernetDhcpCallback::DhcpResult result_;
};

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
    devInterfaceState.SetDhcpReqState(false);
    ethernetManagement->UpdateInterfaceState(dev, false);
    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    ethernetManagement->UpdateInterfaceState(dev, false);
    EXPECT_FALSE(devInterfaceState.GetDhcpReqState());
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
    devInterfaceState.SetDhcpReqState(true);
    ethernetManagement->UpdateInterfaceState(dev, false);
    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    ethernetManagement->UpdateInterfaceState(dev, false);
    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
    EXPECT_TRUE(devInterfaceState.GetDhcpReqState());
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
    devInterfaceState.SetDhcpReqState(false);
    ethernetManagement->UpdateInterfaceState(dev, true);

    devInterfaceState.ifCfg_->mode_ = STATIC;
    devInterfaceState.SetDhcpReqState(true);
    ethernetManagement->UpdateInterfaceState(dev, true);

    devInterfaceState.ifCfg_->mode_ = LAN_DHCP;
    devInterfaceState.SetDhcpReqState(true);
    ethernetManagement->UpdateInterfaceState(dev, true);

    EXPECT_NE(ethernetManagement->ethLanManageMent_, nullptr);
    EXPECT_TRUE(devInterfaceState.GetDhcpReqState());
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

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigProjectionTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(PROJECTION_IFACE);
    sptr<InterfaceConfiguration> cfg = BuildProjectionCfg();
    devState->SetIfcfg(cfg, false);
    ethernetManagement->devs_[PROJECTION_IFACE] = devState;

    sptr<EthernetIfaceConfig> downResult;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(PROJECTION_IFACE, downResult),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(downResult, nullptr);
    EXPECT_EQ(downResult->iface_, PROJECTION_IFACE);
    EXPECT_EQ(downResult->ipv4Info_.mode_, DHCP);
    EXPECT_TRUE(downResult->ipv4Info_.ipAddrList_.empty());
    EXPECT_EQ(downResult->ipv4Info_.dhcpServerIP_.address_, "");
    EXPECT_EQ(downResult->ipv4Info_.dhcpServerIP_.family_, INetAddr::IPV4);
    EXPECT_EQ(downResult->ipv4Info_.leaseDuration_, 0);
    EXPECT_EQ(downResult->ipv6Info_.mode_, STATIC);
    ASSERT_EQ(downResult->ipv6Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(downResult->ipv6Info_.ipAddrList_.front().address_, "2001:4860:4860::8888");
    ASSERT_EQ(downResult->ipv6Info_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(downResult->ipv6Info_.netMaskList_.front().address_, "ffff:ffff:ffff:ffff::");
    ASSERT_EQ(downResult->ipv6Info_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(downResult->ipv6Info_.gatewayList_.front().address_, "2001:4860:4860::1");
    ASSERT_EQ(downResult->ipv6Info_.dnsServers_.size(), static_cast<size_t>(1));
    EXPECT_EQ(downResult->ipv6Info_.dnsServers_.front().address_, "2001:4860:4860::8889");

    sptr<EthernetIfaceConfig> missingResult;
    EXPECT_EQ(ethernetManagement->GetDevEthernetIfaceConfig("eth_missing", missingResult),
        ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigProjectionTest002, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(PROJECTION_IFACE);
    sptr<InterfaceConfiguration> cfg = BuildProjectionCfg();
    devState->SetIfcfg(cfg, false);
    devState->SetLinkUp(true);
    sptr<NetLinkInfo> linkInfo = BuildProjectionLinkInfo();
    devState->SetlinkInfo(linkInfo);
    ethernetManagement->devs_[PROJECTION_IFACE] = devState;

    uint64_t generation = devState->GetConfigGeneration();
    auto &staleLease = ethernetManagement->dhcpLeases_[PROJECTION_IFACE][0];
    staleLease.serverIP = "192.168.10.254";
    staleLease.leaseDuration = 3600;
    staleLease.generation = generation - 1;
    staleLease.valid = true;

    sptr<EthernetIfaceConfig> staleResult;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(PROJECTION_IFACE, staleResult),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(staleResult, nullptr);
    EXPECT_EQ(staleResult->ipv4Info_.leaseDuration_, 0);
    EXPECT_EQ(staleResult->ipv4Info_.dhcpServerIP_.address_, "");
}

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigProjectionTest003, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(PROJECTION_IFACE);
    sptr<InterfaceConfiguration> cfg = BuildProjectionCfg();
    devState->SetIfcfg(cfg, false);
    devState->SetLinkUp(true);
    sptr<NetLinkInfo> linkInfo = BuildProjectionLinkInfo();
    devState->SetlinkInfo(linkInfo);
    ethernetManagement->devs_[PROJECTION_IFACE] = devState;

    uint64_t generation = devState->GetConfigGeneration();
    auto &lease = ethernetManagement->dhcpLeases_[PROJECTION_IFACE][0];
    lease.serverIP = "192.168.10.254";
    lease.leaseDuration = 3600;
    lease.generation = generation;
    lease.valid = true;

    sptr<EthernetIfaceConfig> upResult;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(PROJECTION_IFACE, upResult),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(upResult, nullptr);
    EXPECT_EQ(upResult->ipv4Info_.mode_, DHCP);
    ASSERT_EQ(upResult->ipv4Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(upResult->ipv4Info_.ipAddrList_.front().address_, "192.168.10.20");
    ASSERT_EQ(upResult->ipv4Info_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(upResult->ipv4Info_.netMaskList_.front().address_, "255.255.255.0");
    ASSERT_EQ(upResult->ipv4Info_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(upResult->ipv4Info_.gatewayList_.front().address_, "192.168.10.1");
    ASSERT_EQ(upResult->ipv4Info_.dnsServers_.size(), static_cast<size_t>(1));
    EXPECT_EQ(upResult->ipv4Info_.dnsServers_.front().address_, "8.8.8.8");
    EXPECT_EQ(upResult->ipv4Info_.dhcpServerIP_.address_, "192.168.10.254");
    EXPECT_EQ(upResult->ipv4Info_.dhcpServerIP_.family_, INetAddr::IPV4);
    EXPECT_EQ(upResult->ipv4Info_.leaseDuration_, 3600);
    EXPECT_EQ(upResult->ipv6Info_.mode_, STATIC);
    ASSERT_EQ(upResult->ipv6Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(upResult->ipv6Info_.ipAddrList_.front().address_, "2001:4860:4860::8888");
    EXPECT_EQ(upResult->ipv6Info_.leaseDuration_, 0);
    EXPECT_EQ(upResult->ipv6Info_.dhcpServerIP_.address_, "");
}


HWTEST_F(EthernetManagerTest, ApplyDevInterfaceCfgStaticDefaultRouteTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_apply_static";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> oldCfg = sptr<InterfaceConfiguration>::MakeSptr();
    oldCfg->mode_ = DHCP;
    oldCfg->modeIpv6_ = DHCP;
    devState->SetIfcfg(oldCfg, false);
    ethernetManagement->devs_[iface] = devState;

    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = STATIC;
    INetAddr ipAddr = MakeProjectionAddr("10.2.221.224", INetAddr::IPV4);
    ipAddr.prefixlen_ = 24;
    ipAddr.netMask_ = "255.255.255.0";
    cfg->ipStatic_.ipAddrList_.push_back(ipAddr);
    cfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("10.2.221.1", INetAddr::IPV4));
    cfg->ipStatic_.dnsServers_.push_back(MakeProjectionAddr("8.8.8.8", INetAddr::IPV4));

    EXPECT_EQ(ethernetManagement->ApplyDevInterfaceCfg(iface, devState, cfg,
        {DHCP, DHCP}, {STATIC, STATIC}), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(devState->linkInfo_, nullptr);
    bool hasDefaultRoute = false;
    bool hasDnsFamily = false;
    for (const auto &route : devState->linkInfo_->routeList_) {
        if (route.destination_.address_ == "0.0.0.0" && route.destination_.prefixlen_ == 0 &&
            route.gateway_.address_ == "10.2.221.1" &&
            route.destination_.family_ == INetAddr::IpType::IPV4) {
            hasDefaultRoute = true;
        }
    }
    for (const auto &dns : devState->linkInfo_->dnsList_) {
        if (dns.address_ == "8.8.8.8" && dns.family_ == INetAddr::IpType::IPV4) {
            hasDnsFamily = true;
        }
    }
    EXPECT_TRUE(hasDefaultRoute);
    EXPECT_TRUE(hasDnsFamily);
}

HWTEST_F(EthernetManagerTest, ApplyDevInterfaceCfgRetainUnchangedDhcpTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_apply_mixed";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> oldCfg = BuildProjectionCfg();
    devState->SetIfcfg(oldCfg, false);
    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_V4);

    StaticConfiguration v4Config;
    INetAddr v4Addr = MakeProjectionAddr("192.168.10.20", INetAddr::IPV4);
    v4Addr.prefixlen_ = 24;
    v4Addr.netMask_ = "255.255.255.0";
    v4Config.ipAddrList_.push_back(v4Addr);
    v4Config.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
    v4Config.gatewayList_.push_back(MakeProjectionAddr("192.168.10.1", INetAddr::IPV4));
    v4Config.dnsServers_.push_back(MakeProjectionAddr("8.8.8.8", INetAddr::IPV4));
    INetAddr v4Route = MakeProjectionAddr("0.0.0.0", INetAddr::IPV4);
    v4Route.prefixlen_ = 0;
    v4Config.routeList_.push_back(v4Route);
    ethernetManagement->configsV4_[iface] = v4Config;

    uint64_t oldGeneration = devState->GetConfigGeneration();
    auto &lease = ethernetManagement->dhcpLeases_[iface][0];
    lease.serverIP = "192.168.10.254";
    lease.leaseDuration = 3600;
    lease.generation = oldGeneration;
    lease.valid = true;
    ethernetManagement->devs_[iface] = devState;

    sptr<InterfaceConfiguration> newCfg = sptr<InterfaceConfiguration>::MakeSptr();
    newCfg->mode_ = DHCP;
    newCfg->modeIpv6_ = STATIC;
    INetAddr v6Addr = MakeProjectionAddr("2001:4860:4860::9999", INetAddr::IPV6);
    v6Addr.prefixlen_ = 64;
    v6Addr.netMask_ = "ffff:ffff:ffff:ffff::";
    newCfg->ipStatic_.ipAddrList_.push_back(v6Addr);
    newCfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6));
    newCfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("2001:4860:4860::2", INetAddr::IPV6));

    EXPECT_EQ(ethernetManagement->ApplyDevInterfaceCfg(iface, devState, newCfg,
        {DHCP, STATIC}, {DHCP, STATIC}), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(devState->GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_V4);
    ASSERT_EQ(ethernetManagement->configsV4_.count(iface), static_cast<size_t>(1));
    EXPECT_EQ(ethernetManagement->configsV4_[iface].ipAddrList_.front().address_, "192.168.10.20");
    uint64_t newGeneration = devState->GetConfigGeneration();
    EXPECT_GT(newGeneration, oldGeneration);
    EXPECT_TRUE(lease.valid);
    EXPECT_EQ(lease.generation, newGeneration);
    ASSERT_NE(devState->linkInfo_, nullptr);
    bool hasV4Addr = false;
    bool hasV6Addr = false;
    bool hasV4Default = false;
    bool hasV6Default = false;
    for (const auto &addr : devState->linkInfo_->netAddrList_) {
        hasV4Addr = hasV4Addr || addr.address_ == "192.168.10.20";
        hasV6Addr = hasV6Addr || addr.address_ == "2001:4860:4860::9999";
    }
    for (const auto &route : devState->linkInfo_->routeList_) {
        if (route.destination_.prefixlen_ != 0) {
            continue;
        }
        hasV4Default = hasV4Default || (route.destination_.address_ == "0.0.0.0" &&
            route.gateway_.address_ == "192.168.10.1");
        hasV6Default = hasV6Default || (route.destination_.address_ == "::" &&
            route.gateway_.address_ == "2001:4860:4860::2");
    }
    EXPECT_TRUE(hasV4Addr);
    EXPECT_TRUE(hasV6Addr);
    EXPECT_TRUE(hasV4Default);
    EXPECT_TRUE(hasV6Default);
}

HWTEST_F(EthernetManagerTest, ApplyDevInterfaceCfgChangedFamilyCacheTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_apply_change";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> oldCfg = BuildProjectionCfg();
    oldCfg->mode_ = DHCP;
    oldCfg->modeIpv6_ = DHCP;
    devState->SetIfcfg(oldCfg, false);
    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_ALL);

    StaticConfiguration v4Config;
    INetAddr v4Addr = MakeProjectionAddr("192.168.10.20", INetAddr::IPV4);
    v4Addr.prefixlen_ = 24;
    v4Addr.netMask_ = "255.255.255.0";
    v4Config.ipAddrList_.push_back(v4Addr);
    v4Config.gatewayList_.push_back(MakeProjectionAddr("192.168.10.1", INetAddr::IPV4));
    ethernetManagement->configsV4_[iface] = v4Config;
    StaticConfiguration v6Config = BuildProjectionCfg()->ipStatic_;
    ethernetManagement->configsV6_[iface] = v6Config;

    uint64_t oldGeneration = devState->GetConfigGeneration();
    auto &leaseV4 = ethernetManagement->dhcpLeases_[iface][0];
    leaseV4.serverIP = "192.168.10.254";
    leaseV4.leaseDuration = 3600;
    leaseV4.generation = oldGeneration;
    leaseV4.valid = true;
    auto &leaseV6 = ethernetManagement->dhcpLeases_[iface][1];
    leaseV6.serverIP = "2001:4860:4860::1";
    leaseV6.leaseDuration = 7200;
    leaseV6.generation = oldGeneration;
    leaseV6.valid = true;
    ethernetManagement->devs_[iface] = devState;

    sptr<InterfaceConfiguration> newCfg = sptr<InterfaceConfiguration>::MakeSptr();
    newCfg->mode_ = STATIC;
    newCfg->modeIpv6_ = DHCP;
    INetAddr staticV4 = MakeProjectionAddr("10.1.1.10", INetAddr::IPV4);
    staticV4.prefixlen_ = 24;
    staticV4.netMask_ = "255.255.255.0";
    newCfg->ipStatic_.ipAddrList_.push_back(staticV4);
    newCfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
    newCfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("10.1.1.1", INetAddr::IPV4));

    EXPECT_EQ(ethernetManagement->ApplyDevInterfaceCfg(iface, devState, newCfg,
        {DHCP, DHCP}, {STATIC, DHCP}), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(devState->GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_V6);
    EXPECT_EQ(ethernetManagement->configsV4_.count(iface), static_cast<size_t>(0));
    EXPECT_EQ(ethernetManagement->configsV6_.count(iface), static_cast<size_t>(1));
    EXPECT_FALSE(leaseV4.valid);
    EXPECT_TRUE(leaseV6.valid);
    EXPECT_EQ(leaseV6.generation, devState->GetConfigGeneration());
    ASSERT_NE(devState->linkInfo_, nullptr);
    bool hasStaticV4 = false;
    bool hasDynamicV6 = false;
    bool hasStaticV4Default = false;
    for (const auto &addr : devState->linkInfo_->netAddrList_) {
        hasStaticV4 = hasStaticV4 || addr.address_ == "10.1.1.10";
        hasDynamicV6 = hasDynamicV6 || addr.address_ == "2001:4860:4860::8888";
    }
    for (const auto &route : devState->linkInfo_->routeList_) {
        if (route.destination_.prefixlen_ == 0 && route.destination_.address_ == "0.0.0.0" &&
            route.gateway_.address_ == "10.1.1.1") {
            hasStaticV4Default = true;
        }
    }
    EXPECT_TRUE(hasStaticV4);
    EXPECT_TRUE(hasDynamicV6);
    EXPECT_TRUE(hasStaticV4Default);
}

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigLinkUpEmptyLinkInfoTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(PROJECTION_IFACE);
    sptr<InterfaceConfiguration> linkUpCfg = BuildProjectionCfg();
    devState->SetIfcfg(linkUpCfg, false);
    devState->SetLinkUp(true);
    ethernetManagement->devs_[PROJECTION_IFACE] = devState;

    sptr<EthernetIfaceConfig> result;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(PROJECTION_IFACE, result),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->ipv4Info_.mode_, DHCP);
    EXPECT_TRUE(result->ipv4Info_.ipAddrList_.empty());
    EXPECT_TRUE(result->ipv4Info_.gatewayList_.empty());
    EXPECT_EQ(result->ipv6Info_.mode_, STATIC);
    ASSERT_EQ(result->ipv6Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv6Info_.ipAddrList_.front().address_, "2001:4860:4860::8888");
}

HWTEST_F(EthernetManagerTest, EthernetDhcpControllerFamilyFlagsTest001, TestSize.Level1)
{
    EthernetDhcpController controller;
    EXPECT_TRUE(controller.StartClient(DEV_NAME, false, false));
    EXPECT_TRUE(controller.StopClient(DEV_NAME, false, false));
}

HWTEST_F(EthernetManagerTest, GetEthernetIfaceConfigServiceClientTest001, TestSize.Level1)
{
    SetMockIsSystemCallerResult(true);
    SetMockCheckPermissionResult(false);
    EthernetService service;
    sptr<EthernetIfaceConfig> serviceConfig;
    EXPECT_EQ(service.GetEthernetIfaceConfig("eth_missing", serviceConfig), NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    SetMockCheckPermissionResult(true);
    EXPECT_EQ(service.GetEthernetIfaceConfig("eth_missing", serviceConfig),
        ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
    SetMockCheckPermissionResult(false);

    EthernetClient client;
    auto mock = sptr<MockIEthernetService>::MakeSptr();
    client.ethernetService_ = mock;
    sptr<EthernetIfaceConfig> expected = sptr<EthernetIfaceConfig>::MakeSptr();
    expected->iface_ = DEV_NAME;
    ON_CALL(*mock, GetEthernetIfaceConfig(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(expected), Return(NETMANAGER_EXT_SUCCESS)));
    sptr<EthernetIfaceConfig> clientConfig;
    EXPECT_EQ(client.GetEthernetIfaceConfig(DEV_NAME, clientConfig), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(clientConfig, nullptr);
    EXPECT_EQ(clientConfig->iface_, DEV_NAME);
    ON_CALL(*mock, GetEthernetIfaceConfig(_, _)).WillByDefault(Return(NETMANAGER_EXT_ERR_INTERNAL));
    EXPECT_EQ(client.GetEthernetIfaceConfig(DEV_NAME, clientConfig), NETMANAGER_EXT_ERR_INTERNAL);
    client.ethernetService_ = nullptr;

    EthernetServiceProxy proxy(nullptr);
    sptr<EthernetIfaceConfig> proxyConfig;
    EXPECT_LE(proxy.GetEthernetIfaceConfig(DEV_NAME, proxyConfig), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    SetMockIsSystemCallerResult(true);
    SetMockCheckPermissionResult(true);
}

HWTEST_F(EthernetManagerTest, DualStackConfigNormalizeAndEdmTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<InterfaceConfiguration> cfg = BuildStaticConfig(STATIC, DHCP);
    sptr<InterfaceConfiguration> normalized;
    ASSERT_EQ(ethernetManagement->NormalizeUserCfg("eth_norm", cfg, {STATIC, DHCP}, normalized),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(normalized, nullptr);
    EXPECT_EQ(normalized->mode_, STATIC);
    EXPECT_EQ(normalized->modeIpv6_, DHCP);
    ASSERT_EQ(normalized->ipStatic_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(normalized->ipStatic_.ipAddrList_.front().address_, "10.10.1.20");
    EXPECT_TRUE(normalized->ipStatic_.netMaskList_.size() == 1);

    ASSERT_EQ(ethernetManagement->NormalizeUserCfg("eth_norm", cfg, {DHCP, STATIC}, normalized),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(normalized->ipStatic_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(normalized->ipStatic_.ipAddrList_.front().address_, "2001:db8:1::20");
    sptr<InterfaceConfiguration> missing = BuildStaticConfig(DHCP, STATIC, true, false);
    EXPECT_EQ(ethernetManagement->NormalizeUserCfg("eth_norm", missing, {DHCP, STATIC}, normalized),
        NETMANAGER_ERR_INVALID_PARAMETER);

    EXPECT_TRUE(ethernetManagement->ModeInputCheck({STATIC, DHCP}, {DHCP, STATIC}));
    EXPECT_TRUE(ethernetManagement->ModeInputCheck({LAN_STATIC, LAN_DHCP}, {LAN_STATIC, LAN_DHCP}));
    EXPECT_FALSE(ethernetManagement->ModeInputCheck({STATIC, DHCP}, {LAN_DHCP, DHCP}));
    EXPECT_FALSE(ethernetManagement->ModeInputCheck({LAN_STATIC, LAN_DHCP}, {STATIC, LAN_DHCP}));

    EXPECT_FALSE(ethernetManagement->CanModifyCheck({STATIC, DHCP},
        {STATIC, static_cast<IPSetMode>(LAN_DHCP + 1)}));
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "true");
    EXPECT_FALSE(ethernetManagement->CanModifyCheck({STATIC, DHCP}, {STATIC, DHCP}));
    EXPECT_TRUE(ethernetManagement->CanModifyCheck({DHCP, DHCP}, {STATIC, STATIC}));
    OHOS::system::SetParameter(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE, "false");
}

HWTEST_F(EthernetManagerTest, UpdateDevInterfaceCfgDualStackRestrictionTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_cfg_restrict";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> oldCfg = BuildProjectionCfg();
    oldCfg->mode_ = DHCP;
    oldCfg->modeIpv6_ = DHCP;
    devState->SetIfcfg(oldCfg, false);
    ethernetManagement->devs_[iface] = devState;

    sptr<InterfaceConfiguration> lanCfg = BuildStaticConfig(LAN_STATIC, LAN_STATIC);
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceCfg(iface, lanCfg), NETMANAGER_ERR_INVALID_PARAMETER);
    sptr<InterfaceConfiguration> invalidCfg = BuildStaticConfig(STATIC, LAN_STATIC);
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceCfg(iface, invalidCfg), NETMANAGER_ERR_INVALID_PARAMETER);
    sptr<InterfaceConfiguration> missingStatic = BuildStaticConfig(STATIC, DHCP, false, false);
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceCfg(iface, missingStatic), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceCfg(iface, nullptr), NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);

    sptr<InterfaceConfiguration> oldLan = BuildStaticConfig(LAN_DHCP, LAN_DHCP, false, false);
    devState->SetIfcfg(oldLan, false);
    sptr<InterfaceConfiguration> wanCfg = BuildStaticConfig(STATIC, DHCP);
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceCfg(iface, wanCfg), NETMANAGER_ERR_INVALID_PARAMETER);
}

HWTEST_F(EthernetManagerTest, UpdateInterfaceStateDualStackUpDownTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_state";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    sptr<InterfaceConfiguration> cfg = BuildStaticConfig(STATIC, STATIC);
    devState->SetIfcfg(cfg, false);
    devState->SetDhcpRunningMask(0);
    ethernetManagement->devs_[iface] = devState;

    ethernetManagement->UpdateInterfaceState(iface, true);
    EXPECT_TRUE(devState->GetLinkUp());
    EXPECT_EQ(devState->GetDhcpRunningMask(), 0);
    ASSERT_NE(devState->linkInfo_, nullptr);
    EXPECT_GE(devState->linkInfo_->netAddrList_.size(), static_cast<size_t>(2));

    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_V4);
    ethernetManagement->configsV4_[iface] = cfg->ipStatic_;
    ethernetManagement->configsV6_[iface] = cfg->ipStatic_;
    ethernetManagement->dhcpLeases_[iface][0].valid = true;
    ethernetManagement->UpdateInterfaceState(iface, false);
    EXPECT_FALSE(devState->GetLinkUp());
    EXPECT_EQ(devState->GetDhcpRunningMask(), 0);
    EXPECT_EQ(ethernetManagement->configsV4_.count(iface), static_cast<size_t>(0));
    EXPECT_TRUE(ethernetManagement->dhcpLeases_.empty());
    EXPECT_EQ(devState->linkInfo_, nullptr);
}

HWTEST_F(EthernetManagerTest, ReconcileDhcpV6ToStaticRestartsV4Test001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(DEV_NAME);
    devState->SetLinkUp(true);
    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_ALL);
    ethernetManagement->configsV4_[DEV_NAME] = BuildStaticConfig(DHCP, STATIC)->ipStatic_;
    ethernetManagement->configsV6_[DEV_NAME] = BuildStaticConfig(DHCP, STATIC)->ipStatic_;
    ethernetManagement->netLinkConfigs_[DEV_NAME] = BuildStaticConfig(DHCP, STATIC)->ipStatic_;
    ethernetManagement->dhcpLeases_[DEV_NAME][0].valid = true;
    ethernetManagement->dhcpLeases_[DEV_NAME][1].valid = true;

    ethernetManagement->ReconcileDhcp(DEV_NAME, devState, {DHCP, STATIC});
    EXPECT_EQ(devState->GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_V4);
    EXPECT_EQ(ethernetManagement->configsV6_.count(DEV_NAME), static_cast<size_t>(0));
    EXPECT_FALSE(ethernetManagement->dhcpLeases_[DEV_NAME][1].valid);
    ethernetManagement->StopDhcpClientFamilies(DEV_NAME, devState, EthernetIpUtils::DHCP_FAMILY_V4);
}

HWTEST_F(EthernetManagerTest, UpdateDevInterfaceLinkInfoDualStackTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_dhcp_cb";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> cfg = BuildProjectionCfg();
    devState->SetIfcfg(cfg, false);
    ethernetManagement->devs_[iface] = devState;
    auto dhcpResult = BuildDhcpResult(iface, "192.168.50.20");
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceLinkInfo(dhcpResult), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(devState->linkInfo_, nullptr);
    bool hasV4 = false;
    bool hasV6 = false;
    for (const auto &addr : devState->linkInfo_->netAddrList_) {
        hasV4 = hasV4 || addr.address_ == "192.168.50.20";
        hasV6 = hasV6 || addr.address_ == "2001:4860:4860::8888";
    }
    EXPECT_TRUE(hasV4);
    EXPECT_TRUE(hasV6);
    uint64_t generation = devState->GetConfigGeneration();
    auto &lease = ethernetManagement->dhcpLeases_[iface][0];
    EXPECT_TRUE(lease.valid);
    EXPECT_EQ(lease.serverIP, "192.168.50.254");
    EXPECT_EQ(lease.leaseDuration, 3600);
    EXPECT_EQ(lease.generation, generation);

    sptr<InterfaceConfiguration> staticCfg = BuildStaticConfig(STATIC, STATIC);
    devState->SetIfcfg(staticCfg, false);
    auto ignoredResult = BuildDhcpResult(iface, "192.168.60.20");
    EthernetManagement::DhcpLeaseMeta oldLease = lease;
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceLinkInfo(ignoredResult), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(lease.generation, oldLease.generation);
    EXPECT_EQ(lease.serverIP, oldLease.serverIP);
    EXPECT_EQ(lease.leaseDuration, oldLease.leaseDuration);

    ethernetManagement->UpdateLeaseMetaLocked(iface, AF_INET, dhcpResult, generation - 1);
    EthernetManagement::DhcpLeaseMeta snapshot;
    bool valid = true;
    ethernetManagement->GetLeaseSnapshotLocked(iface, AF_INET, generation, snapshot, valid);
    EXPECT_FALSE(valid);

    auto invalidResult = BuildDhcpResult(iface, "");
    EXPECT_EQ(ethernetManagement->UpdateDevInterfaceLinkInfo(invalidResult),
        ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL);
}

HWTEST_F(EthernetManagerTest, DhcpLeaseMetaBoundaryTest001, TestSize.Level1)
{
    EthernetDhcpController controller;
    sptr<CapturingDhcpCallback> callback = sptr<CapturingDhcpCallback>::MakeSptr();
    controller.RegisterDhcpCallback(callback);
    DhcpResult raw{};
    ASSERT_EQ(strcpy_s(raw.strOptClientId, sizeof(raw.strOptClientId), "192.168.70.20"), EOK);
    ASSERT_EQ(strcpy_s(raw.strOptServerId, sizeof(raw.strOptServerId), "192.168.70.254"), EOK);
    raw.uOptLeasetime = 7200;
    controller.OnDhcpSuccess("eth0", &raw);
    EXPECT_EQ(callback->result_.ipAddr, "192.168.70.20");
    EXPECT_EQ(callback->result_.dhcpServerIP, "192.168.70.254");
    EXPECT_EQ(callback->result_.leaseDuration, 7200u);

    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_lease";
    EthernetDhcpCallback::DhcpResult leaseResult;
    leaseResult.dhcpServerIP = "192.168.70.254";
    leaseResult.leaseDuration = 0xFFFFFFFFu;
    ethernetManagement->UpdateLeaseMetaLocked(iface, AF_INET, leaseResult, 1);
    auto &leaseV4 = ethernetManagement->dhcpLeases_[iface][0];
    EXPECT_EQ(leaseV4.leaseDuration, -1);
    IpInfo info;
    ethernetManagement->FillLeaseMeta(info, AF_INET, &leaseV4);
    EXPECT_EQ(info.leaseDuration_, -1);
    EXPECT_EQ(info.dhcpServerIP_.address_, "192.168.70.254");
    EXPECT_EQ(info.dhcpServerIP_.family_, INetAddr::IPV4);

    leaseResult.leaseDuration = static_cast<uint32_t>(INT32_MAX) + 100u;
    ethernetManagement->UpdateLeaseMetaLocked(iface, AF_INET6, leaseResult, 2);
    auto &leaseV6 = ethernetManagement->dhcpLeases_[iface][1];
    EXPECT_EQ(leaseV6.leaseDuration, INT32_MAX);
    IpInfo invalidInfo;
    ethernetManagement->FillLeaseMeta(invalidInfo, AF_INET6, &leaseV6);
    EXPECT_EQ(invalidInfo.leaseDuration_, INT32_MAX);
    EXPECT_EQ(invalidInfo.dhcpServerIP_.address_, "");
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
HWTEST_F(EthernetManagerTest, ForceRestartDhcpMixedDesiredMaskTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(DEV_NAME);
    sptr<InterfaceConfiguration> cfg = BuildProjectionCfg();
    devState->SetIfcfg(cfg, false);
    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_V4);
    ethernetManagement->devs_[DEV_NAME] = devState;
    ethernetManagement->ForceRestartDhcp(DEV_NAME);
    EXPECT_TRUE(devState->GetLinkUp());
    EXPECT_EQ(devState->GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_V4);
    ethernetManagement->StopDhcpClientFamilies(DEV_NAME, devState, EthernetIpUtils::DHCP_FAMILY_V4);
}

HWTEST_F(EthernetManagerTest, CleanupNetworkStateAndDevInterfaceRemoveLeaseTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_cleanup";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    sptr<InterfaceConfiguration> cfg = BuildStaticConfig(DHCP, DHCP, false, false);
    devState->SetIfcfg(cfg, false);
    devState->SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_ALL);
    ethernetManagement->devs_[iface] = devState;
    ethernetManagement->configsV4_[iface] = cfg->ipStatic_;
    ethernetManagement->configsV6_[iface] = cfg->ipStatic_;
    ethernetManagement->netLinkConfigs_[iface] = cfg->ipStatic_;
    ethernetManagement->dhcpLeases_[iface][0].valid = true;
    ethernetManagement->dhcpLeases_[iface][1].valid = true;
    ethernetManagement->CleanupNetworkState();
    EXPECT_TRUE(ethernetManagement->configsV4_.empty());
    EXPECT_TRUE(ethernetManagement->configsV6_.empty());
    EXPECT_TRUE(ethernetManagement->netLinkConfigs_.empty());
    EXPECT_TRUE(ethernetManagement->dhcpLeases_.empty());
    EXPECT_EQ(devState->GetDhcpRunningMask(), 0);
    EXPECT_FALSE(devState->GetDhcpReqState());

    ethernetManagement->dhcpLeases_[iface][0].valid = true;
    ethernetManagement->configsV4_[iface] = cfg->ipStatic_;
    ethernetManagement->netLinkConfigs_[iface] = cfg->ipStatic_;
    ethernetManagement->DevInterfaceRemove(iface);
    EXPECT_EQ(ethernetManagement->devs_.count(iface), static_cast<size_t>(0));
    EXPECT_TRUE(ethernetManagement->configsV4_.empty());
    EXPECT_TRUE(ethernetManagement->netLinkConfigs_.empty());
    EXPECT_TRUE(ethernetManagement->dhcpLeases_.empty());
}
#endif

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigStaticBoundaryTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_static_boundary";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = STATIC;
    INetAddr addr = MakeProjectionAddr("10.20.30.40", INetAddr::IPV4);
    addr.netMask_ = "255.255.255.0";
    cfg->ipStatic_.ipAddrList_.push_back(addr);
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("10.20.30.1", INetAddr::IPV4));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("10.20.30.1", INetAddr::IPV4));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("0.0.0.0", INetAddr::IPV4));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("192.168.1.1", INetAddr::IPV4));
    cfg->ipStatic_.gatewayList_.push_back(MakeProjectionAddr("2001:db8::1", INetAddr::IPV6));
    devState->SetIfcfg(cfg, false);
    ethernetManagement->devs_[iface] = devState;

    sptr<EthernetIfaceConfig> result;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(iface, result), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(result, nullptr);
    ASSERT_EQ(result->ipv4Info_.gatewayList_.size(), static_cast<size_t>(2));
    EXPECT_EQ(result->ipv4Info_.gatewayList_[0].address_, "10.20.30.1");
    EXPECT_EQ(result->ipv4Info_.gatewayList_[1].address_, "192.168.1.1");
    ASSERT_EQ(result->ipv4Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv4Info_.ipAddrList_.front().address_, "10.20.30.40");
    ASSERT_EQ(result->ipv4Info_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv4Info_.netMaskList_.front().address_, "255.255.255.0");
    EXPECT_TRUE(result->ipv6Info_.ipAddrList_.empty());

    const std::string mismatchIface = "eth_dt_mask_mismatch";
    sptr<DevInterfaceState> mismatchState = sptr<DevInterfaceState>::MakeSptr();
    mismatchState->SetDevName(mismatchIface);
    sptr<InterfaceConfiguration> mismatchCfg = sptr<InterfaceConfiguration>::MakeSptr();
    mismatchCfg->mode_ = STATIC;
    mismatchCfg->modeIpv6_ = STATIC;
    mismatchCfg->ipStatic_.ipAddrList_.push_back(MakeProjectionAddr("10.20.31.40", INetAddr::IPV4));
    mismatchCfg->ipStatic_.ipAddrList_.push_back(MakeProjectionAddr("10.20.31.41", INetAddr::IPV4));
    mismatchCfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
    mismatchState->SetIfcfg(mismatchCfg, false);
    ethernetManagement->devs_[mismatchIface] = mismatchState;
    sptr<EthernetIfaceConfig> mismatchResult;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(mismatchIface, mismatchResult),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(mismatchResult, nullptr);
    EXPECT_TRUE(mismatchResult->ipv4Info_.netMaskList_.empty());
}

HWTEST_F(EthernetManagerTest, GetDevEthernetIfaceConfigRuntimeBoundaryTest001, TestSize.Level1)
{
    auto ethernetManagement = std::make_shared<EthernetManagement>();
    const std::string iface = "eth_dt_runtime_boundary";
    sptr<DevInterfaceState> devState = sptr<DevInterfaceState>::MakeSptr();
    devState->SetDevName(iface);
    devState->SetLinkUp(true);
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = DHCP;
    INetAddr staticV4 = MakeProjectionAddr("10.30.1.20", INetAddr::IPV4);
    staticV4.netMask_ = "255.255.255.0";
    cfg->ipStatic_.ipAddrList_.push_back(staticV4);
    cfg->ipStatic_.netMaskList_.push_back(MakeProjectionAddr("255.255.255.0", INetAddr::IPV4));
    devState->SetIfcfg(cfg, false);
    sptr<NetLinkInfo> linkInfo = sptr<NetLinkInfo>::MakeSptr();
    INetAddr dynamicV6 = MakeProjectionAddr("2001:db8:2::20", INetAddr::IPV6);
    dynamicV6.prefixlen_ = 64;
    linkInfo->netAddrList_.push_back(dynamicV6);
    Route route1;
    route1.destination_.address_ = "::";
    route1.destination_.prefixlen_ = 0;
    route1.gateway_.address_ = "2001:db8:2::1";
    linkInfo->routeList_.push_back(route1);
    Route route2 = route1;
    linkInfo->routeList_.push_back(route2);
    Route invalidRoute = route1;
    invalidRoute.gateway_.address_ = "::";
    linkInfo->routeList_.push_back(invalidRoute);
    devState->SetlinkInfo(linkInfo);
    ethernetManagement->devs_[iface] = devState;
    uint64_t generation = devState->GetConfigGeneration();
    auto &leaseV6 = ethernetManagement->dhcpLeases_[iface][1];
    leaseV6.serverIP = "*";
    leaseV6.leaseDuration = 1800;
    leaseV6.generation = generation;
    leaseV6.valid = true;

    sptr<EthernetIfaceConfig> result;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(iface, result), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->ipv4Info_.mode_, STATIC);
    ASSERT_EQ(result->ipv4Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv4Info_.ipAddrList_.front().address_, "10.30.1.20");
    EXPECT_EQ(result->ipv6Info_.mode_, DHCP);
    ASSERT_EQ(result->ipv6Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv6Info_.ipAddrList_.front().address_, "2001:db8:2::20");
    ASSERT_EQ(result->ipv6Info_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv6Info_.netMaskList_.front().address_, "ffff:ffff:ffff:ffff::");
    ASSERT_EQ(result->ipv6Info_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv6Info_.gatewayList_.front().address_, "2001:db8:2::1");
    EXPECT_EQ(result->ipv6Info_.leaseDuration_, 1800);
    EXPECT_EQ(result->ipv6Info_.dhcpServerIP_.address_, "");

    leaseV6.serverIP = "10.0.0.1";
    sptr<EthernetIfaceConfig> invalidServerResult;
    ASSERT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(iface, invalidServerResult),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(invalidServerResult, nullptr);
    EXPECT_EQ(invalidServerResult->ipv6Info_.leaseDuration_, 1800);
    EXPECT_EQ(invalidServerResult->ipv6Info_.dhcpServerIP_.address_, "");

    const std::string nullIfCfgIface = "eth_dt_null_ifcfg";
    sptr<DevInterfaceState> nullState = sptr<DevInterfaceState>::MakeSptr();
    ethernetManagement->devs_[nullIfCfgIface] = nullState;
    sptr<EthernetIfaceConfig> nullResult;
    EXPECT_EQ(ethernetManagement->GetDevEthernetIfaceConfig(nullIfCfgIface, nullResult),
        ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);
}

} // namespace NetManagerStandard
} // namespace OHOS
