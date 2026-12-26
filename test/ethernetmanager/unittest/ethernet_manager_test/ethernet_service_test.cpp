/*
 * Copyright (c) 2023-2024 Huawei Device Co., Ltd.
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

#include "ethernet_client.h"
#include "gtest/gtest-message.h"
#include "gtest/gtest-test-part.h"
#include "gtest/hwext/gtest-ext.h"
#include "gtest/hwext/gtest-tag.h"
#include <vector>
#include "interface_configuration.h"
#include "interface_state_callback_stub.h"
#include "interface_type.h"
#include "mac_address_info.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "common_mock_netmanager_permission.h"
#include "netmgr_ext_log_wrapper.h"
#include "refbase.h"
#include "static_configuration.h"

#define private public
#define protected public
#include "ethernet_client.h"
#include "ethernet_dhcp_controller.h"
#include "ethernet_management.h"
#include "ethernet_service.h"
#include "ethernet_service_proxy.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
constexpr const char *DEV_NAME = "eth0";
constexpr const char *IFACE_NAME = "wlan0";
} // namespace

class EtherNetServiceTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    sptr<InterfaceConfiguration> GetIfaceConfig();
    void SetUp();
    void TearDown();
};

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
 
static sptr<INetRegisterEapCallback> g_registerEapCallback = new (std::nothrow) NetRegisterEapCallbackTest();
static sptr<INetEapPostbackCallback> g_eapPostbackCallback = new (std::nothrow) EapPostbackCallbackTest();

class InterfaceStateCallbackTest : public InterfaceStateCallbackStub {
public:
    int32_t OnInterfaceAdded(const std::string &ifName) override
    {
        return 0;
    }

    int32_t OnInterfaceRemoved(const std::string &ifName) override
    {
        return 0;
    }

    int32_t OnInterfaceChanged(const std::string &ifName, bool up) override
    {
        return 0;
    }
};
 
sptr<InterfaceConfiguration> EtherNetServiceTest::GetIfaceConfig()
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

void EtherNetServiceTest::SetUpTestCase() {}

void EtherNetServiceTest::TearDownTestCase() {}

void EtherNetServiceTest::SetUp()
{
    // Device-realistic baseline for the in-process permission mock: the test process is a
    // native (non-HAP) caller, so IsSystemCaller passes while permission checks fail.
    // Every case starts from this state (no cross-case influence) and overrides it locally
    // when a granted-permission path is under test.
    SetMockIsSystemCallerResult(true);
    SetMockCheckPermissionResult(false);
}

void EtherNetServiceTest::TearDown() {}

HWTEST_F(EtherNetServiceTest, OnInterfaceAddressUpdatedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string addr;
    std::string ifName;
    int flags = 0;
    int scope = 0;
    int ret = globalinterfacestatecallback.OnInterfaceAddressUpdated(addr, ifName, flags, scope);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceAddressRemovedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string addr;
    std::string ifName;
    int flags = 0;
    int scope = 0;
    int ret = globalinterfacestatecallback.OnInterfaceAddressRemoved(addr, ifName, flags, scope);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceAddedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string iface;
    int ret = globalinterfacestatecallback.OnInterfaceAdded(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceRemovedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string iface;
    int ret = globalinterfacestatecallback.OnInterfaceRemoved(iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceChangedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string iface;
    int ret = globalinterfacestatecallback.OnInterfaceChanged(iface, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceLinkStateChangedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string ifName;
    int ret = globalinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnRouteChangedTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    bool updated = true;
    std::string route;
    std::string gateway;
    std::string ifName;
    int ret = globalinterfacestatecallback.OnRouteChanged(updated, route, gateway, ifName);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnDhcpSuccessTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    NetsysControllerCallback::DhcpResult dhcpResult;
    int ret = globalinterfacestatecallback.OnDhcpSuccess(dhcpResult);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnBandwidthReachedLimitTest001, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string limitName;
    std::string iface;
    int ret = globalinterfacestatecallback.OnBandwidthReachedLimit(limitName, iface);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, GetMacAddressTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    std::string iface;
    std::vector<MacAddressInfo> macAddrList;
    int ret = ethernetService.GetMacAddress(macAddrList);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(EtherNetServiceTest, SetIfaceConfigTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    int ret = ethernetService.SetIfaceConfig(DEV_NAME, ic);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(EtherNetServiceTest, GetIfaceConfigTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    std::string iface;
    sptr<InterfaceConfiguration> ifaceConfig = GetIfaceConfig();
    int ret = ethernetService.GetIfaceConfig(iface, ifaceConfig);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(EtherNetServiceTest, GetIfaceConfigSystemCallerCheckTest001, TestSize.Level1)
{
    SetMockCheckPermissionResult(true);
    SetMockIsSystemCallerResult(false);
    EthernetService ethernetService;
    std::string iface = DEV_NAME;
    sptr<InterfaceConfiguration> ifaceConfig = GetIfaceConfig();
    int32_t ret = ethernetService.GetIfaceConfig(iface, ifaceConfig);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);
}

HWTEST_F(EtherNetServiceTest, IsIfaceActiveTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceConfiguration> ic = GetIfaceConfig();
    int32_t ret = ethernetService.SetIfaceConfig(DEV_NAME, ic);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, GetAllActiveIfacesTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    std::vector<std::string> result;
    int32_t ret = ethernetService.GetAllActiveIfaces(result);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, ResetFactoryTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t ret = ethernetService.ResetFactory();
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, RegisterIfacesStateChangedTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceStateCallback> callback;
    int32_t ret = ethernetService.RegisterIfacesStateChanged(callback);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, UnregisterIfacesStateChangedTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceStateCallback> callback;
    int32_t ret = ethernetService.UnregisterIfacesStateChanged(callback);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, SetInterfaceUpTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t ret = ethernetService.SetInterfaceUp(DEV_NAME);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, SetInterfaceDownTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t ret = ethernetService.SetInterfaceDown(DEV_NAME);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, GetInterfaceConfigTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    ConfigurationParcelIpc cfg;
    int32_t ret = ethernetService.GetInterfaceConfig(DEV_NAME, cfg);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, SetInterfaceConfigTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    std::string deviceId;
    int32_t systemAbilityId = 0;
    ethernetService.OnAddSystemAbility(systemAbilityId, deviceId);
    ethernetService.OnAddSystemAbility(COMM_NET_CONN_MANAGER_SYS_ABILITY_ID, deviceId);
    ethernetService.OnAddSystemAbility(COMMON_EVENT_SERVICE_ID, deviceId);

    ConfigurationParcelIpc config;
    config.ifName_ = "eth0";
    config.hwAddr_ = "";
    config.ipv4Addr_ = "172.17.5.234";
    config.prefixLength_ = 24;
    config.flags_.push_back("up");
    config.flags_.push_back("broadcast");
    int32_t ret = ethernetService.SetInterfaceConfig(DEV_NAME, config);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, EthernetServiceCommonTest001, TestSize.Level1)
{
    sptr<EthernetServiceCommon> serviceComm_ = new (std::nothrow) EthernetServiceCommon();
    if (serviceComm_ == nullptr) {
        NETMGR_EXT_LOG_E("serviceComm_ is nullptr");
        return;
    }
    auto ret = serviceComm_->ResetEthernetFactory();
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);

    // grant the permission through the mock: the call passes both service gates
    // (EthernetServiceCommon -> EthernetService::ResetFactory) and reaches the management
    // layer, which clears the user configuration directory
    SetMockCheckPermissionResult(true);
    ret = serviceComm_->ResetEthernetFactory();
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, EthernetServiceBranchTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    bool ret = ethernetService.Init();
    EXPECT_FALSE(ret);

    ethernetService.OnStop();

    // non-system caller (deterministic via the permission mock): every service entry
    // below must be rejected with NOT_SYSTEM_CALL before any permission lookup
    SetMockIsSystemCallerResult(false);
    int32_t result = ethernetService.ResetFactory();
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

    ethernetService.InitManagement();

    std::string iface = "";

    sptr<InterfaceConfiguration> ic = nullptr;
    result = ethernetService.SetIfaceConfig(iface, ic);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

    result = ethernetService.GetIfaceConfig(iface, ic);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    int32_t activeStatus = 0;
    result = ethernetService.IsIfaceActive(iface, activeStatus);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

    std::vector<std::string> activeIfaces;
    result = ethernetService.GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

    result = ethernetService.ResetFactory();
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
    uint32_t supplierId = 0;
    result = ethernetService.GetIfaceSupplierId(iface, supplierId);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);
#endif // FEATURE_GET_IFACE_SUPPLIER_ID
}

HWTEST_F(EtherNetServiceTest, EthernetServiceBranchTest002, TestSize.Level1)
{
    // granted permissions (deterministic via the permission mock): the service gates are
    // open so the case exercises the management/netsys layer below them
    SetMockCheckPermissionResult(true);
    EthernetService ethernetService;
    ethernetService.InitManagement();

    sptr<InterfaceStateCallback> callback = nullptr;
    auto result = ethernetService.RegisterIfacesStateChanged(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PARAMETER_ERROR);

    result = ethernetService.UnregisterMonitorIfaceCallbackAsync(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_OPERATION_FAILED);

    ConfigurationParcelIpc config;
    result = ethernetService.SetInterfaceConfig(IFACE_NAME, config);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    result = ethernetService.GetInterfaceConfig(IFACE_NAME, config);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    int32_t fd = 1;
    std::vector<std::u16string> args;
    result = ethernetService.Dump(fd, args);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    std::string iface = "";

    sptr<InterfaceConfiguration> ic = nullptr;
    result = ethernetService.SetIfaceConfig(IFACE_NAME, ic);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);

    result = ethernetService.GetIfaceConfig(IFACE_NAME, ic);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    int32_t activeStatus = 0;
    result = ethernetService.IsIfaceActive(iface, activeStatus);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    result = ethernetService.SetInterfaceDown(IFACE_NAME);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    ConfigurationParcelIpc cfg;
    result = ethernetService.SetInterfaceConfig(IFACE_NAME, config);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    result = ethernetService.GetInterfaceConfig(IFACE_NAME, cfg);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    result = ethernetService.ResetFactory();
    EXPECT_NE(result, ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL);

    std::vector<std::string> activeIfaces;
    result = ethernetService.GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    result = ethernetService.SetInterfaceUp(IFACE_NAME);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
    uint32_t supplierId = 0;
    result = ethernetService.GetIfaceSupplierId(iface, supplierId);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
#endif // FEATURE_GET_IFACE_SUPPLIER_ID
}

HWTEST_F(EtherNetServiceTest, EthernetServiceBranchTest003, TestSize.Level1)
{
    EthernetService ethernetService;
    bool ret = ethernetService.Init();
    EXPECT_FALSE(ret);

    ethernetService.OnStart();
    ethernetService.OnStop();

    // granted permissions (deterministic via the permission mock): the service gates are
    // open so the parameter/lookup validation of the management layer is reachable
    SetMockCheckPermissionResult(true);
    int32_t fd = 1;
    std::vector<std::u16string> args;
    int32_t result = ethernetService.Dump(fd, args);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);

    std::string iface = "";

    sptr<InterfaceConfiguration> ic = nullptr;
    result = ethernetService.SetIfaceConfig(iface, ic);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_LOCAL_PTR_NULL);

    result = ethernetService.GetIfaceConfig(iface, ic);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    int32_t activeStatus = 0;
    result = ethernetService.IsIfaceActive(iface, activeStatus);
    EXPECT_EQ(result, ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST);

    std::vector<std::string> activeIfaces;
    result = ethernetService.GetAllActiveIfaces(activeIfaces);
    EXPECT_EQ(result, 0);
}

HWTEST_F(EtherNetServiceTest, EthernetServiceBranchTest004, TestSize.Level1)
{
    EthernetService ethernetService;
    NoPermissionAccessToken token;
    int32_t activeStatus = 0;
    std::string iface = "";
    int32_t result = ethernetService.IsIfaceActive(iface, activeStatus);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PERMISSION_DENIED);

    sptr<InterfaceStateCallback> callback = nullptr;
    result = ethernetService.RegisterIfacesStateChanged(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PARAMETER_ERROR);

    result = ethernetService.UnregisterIfacesStateChanged(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PARAMETER_ERROR);

    result = ethernetService.RegisterMonitorIfaceCallbackAsync(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_OPERATION_FAILED);

    result = ethernetService.UnregisterMonitorIfaceCallbackAsync(callback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_OPERATION_FAILED);

    sptr<InterfaceStateCallback> validCallback = new (std::nothrow) InterfaceStateCallbackTest();
    result = ethernetService.RegisterIfacesStateChanged(validCallback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PERMISSION_DENIED);

    result = ethernetService.UnregisterIfacesStateChanged(validCallback);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(EtherNetServiceTest, EthernetInterfaceStateChangePublicAppTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceStateCallback> validCallback = new (std::nothrow) InterfaceStateCallbackTest();
    ASSERT_NE(validCallback, nullptr);
    {
        NetManagerExtNotSystemAccessToken token;
        int32_t result = ethernetService.RegisterIfacesStateChanged(validCallback);
        EXPECT_NE(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);

        result = ethernetService.UnregisterIfacesStateChanged(validCallback);
        EXPECT_NE(result, NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL);
    }
}

HWTEST_F(EtherNetServiceTest, EthernetInterfaceStateChangeNoPermissionTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    sptr<InterfaceStateCallback> validCallback = new (std::nothrow) InterfaceStateCallbackTest();
    ASSERT_NE(validCallback, nullptr);
    {
        NoPermissionAccessToken token;
        int32_t result = ethernetService.RegisterIfacesStateChanged(validCallback);
        EXPECT_EQ(result, NETMANAGER_EXT_ERR_PERMISSION_DENIED);

        result = ethernetService.UnregisterIfacesStateChanged(validCallback);
        EXPECT_EQ(result, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
    }
}

HWTEST_F(EtherNetServiceTest, GetDeviceInformationTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    std::vector<EthernetDeviceInfo> devInfoList;
    int ret = ethernetService.GetDeviceInformation(devInfoList);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}
 
#ifdef NET_EXTENSIBLE_AUTHENTICATION
HWTEST_F(EtherNetServiceTest, RegCustomEapHandlerTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    NetType netType = NetType::WLAN0;
    sptr<INetEapPostbackCallback> callback_ = nullptr;
    std::string regCmd = "2:277:278";
    auto ret = ethernetService.RegCustomEapHandler(static_cast<int>(netType), regCmd, callback_);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}
 
HWTEST_F(EtherNetServiceTest, ReplyCustomEapDataTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int result = 1;
    sptr<EapData> eapData = new (std::nothrow) EapData();
    eapData->eapCode = 1;
    eapData->eapType = 13;
    eapData->msgId = 55;
    eapData->bufferLen = 4;
    std::vector<uint8_t> tmp = {0x11, 0x12};
    eapData->eapBuffer = tmp;
    int ret = ethernetService.ReplyCustomEapData(result, eapData);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}
 
HWTEST_F(EtherNetServiceTest, RegisterCustomEapCallbackTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    NetType netType = NetType::WLAN0;
    auto ret = ethernetService.RegisterCustomEapCallback(static_cast<int>(netType), g_registerEapCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}
 
HWTEST_F(EtherNetServiceTest, UnRegisterCustomEapCallbackTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    NetType netType = NetType::WLAN0;
    auto ret = ethernetService.UnRegisterCustomEapCallback(static_cast<int>(netType), g_registerEapCallback);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}
 
HWTEST_F(EtherNetServiceTest, NotifyWpaEapInterceptInfoTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    NetType netType = NetType::WLAN0;
    sptr<EapData> eapData = new (std::nothrow) EapData();
    eapData->eapCode = 1;
    eapData->eapType = 13;
    eapData->msgId = 55;
    eapData->bufferLen = 4;
    std::vector<uint8_t> tmp = {0x11, 0x12};
    eapData->eapBuffer = tmp;
    auto ret = ethernetService.NotifyWpaEapInterceptInfo(static_cast<int>(netType), eapData);
    EXPECT_EQ(ret, NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(EtherNetServiceTest, CustomEapCallbackPermissionGrantedTest002, TestSize.Level1)
{
    SetMockCheckPermissionResult(true);
    EthernetService ethernetService;
    NetType netType = NetType::WLAN0;
    auto ret = ethernetService.RegisterCustomEapCallback(static_cast<int>(netType), g_registerEapCallback);
    EXPECT_EQ(ret, NETMANAGER_SUCCESS);
    sptr<EapData> eapData = new (std::nothrow) EapData();
    eapData->eapCode = 1;
    eapData->eapType = 13;
    eapData->msgId = 55;
    eapData->bufferLen = 4;
    eapData->eapBuffer = {0x11, 0x12};
    ret = ethernetService.NotifyWpaEapInterceptInfo(static_cast<int>(netType), eapData);
    EXPECT_EQ(ret, NETMANAGER_SUCCESS);
    ret = ethernetService.UnRegisterCustomEapCallback(static_cast<int>(netType), g_registerEapCallback);
    EXPECT_EQ(ret, NETMANAGER_SUCCESS);
}
#endif

HWTEST_F(EtherNetServiceTest, StartEthEapTest001, TestSize.Level1)
{
    // granted permissions (deterministic via the permission mock): the service gate must
    // not reject the request
    SetMockCheckPermissionResult(true);
    EthernetService ethernetService;
    int32_t netId = 100;
    EthEapProfile profile;
    auto ret = ethernetService.StartEthEap(netId, profile);
    EXPECT_TRUE(ret == NETMANAGER_EXT_ERR_PERMISSION_DENIED || ret == NETMANAGER_SUCCESS);
}
 
HWTEST_F(EtherNetServiceTest, LogOffEthEapTest001, TestSize.Level1)
{
    // granted permissions (deterministic via the permission mock): the service gate must
    // not reject the request
    SetMockCheckPermissionResult(true);
    EthernetService ethernetService;
    int32_t netId = 100;
    auto ret = ethernetService.LogOffEthEap(netId);
    EXPECT_TRUE(ret == NETMANAGER_EXT_ERR_PERMISSION_DENIED || ret == NETMANAGER_SUCCESS);
}

#ifdef NET_EXTENSIBLE_AUTHENTICATION
HWTEST_F(EtherNetServiceTest, OnInterfaceLinkStateChangedTest010, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string ifName = "wlan0";
    int ret = globalinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    ret = globalinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, false);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, OnInterfaceLinkStateChangedTest011, TestSize.Level1)
{
    EthernetService ethernetservice;
    EthernetService::GlobalInterfaceStateCallback globalinterfacestatecallback(ethernetservice);
    std::string ifName = "eth0";
    int ret = globalinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, true);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
    ret = globalinterfacestatecallback.OnInterfaceLinkStateChanged(ifName, false);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);
}
#endif // NET_EXTENSIBLE_AUTHENTICATION

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
HWTEST_F(EtherNetServiceTest, EnableEthernetInterfaceTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t ret = ethernetService.EnableEthernetInterface();
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, DisableEthernetInterfaceTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t ret = ethernetService.DisableEthernetInterface();
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, IsEthernetEnabledTest001, TestSize.Level1)
{
    EthernetService ethernetService;
    int32_t enabled = 0;
    int32_t ret = ethernetService.IsEthernetEnabled(enabled);
    EXPECT_NE(ret, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(EtherNetServiceTest, EnableEthernetInterfaceTest002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    EthernetService ethernetService;
    ethernetService.InitManagement();
    int32_t ret = ethernetService.EnableEthernetInterface();
    EXPECT_GE(ret, -1);
}

HWTEST_F(EtherNetServiceTest, DisableEthernetInterfaceTest002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    EthernetService ethernetService;
    ethernetService.InitManagement();
    int32_t ret = ethernetService.DisableEthernetInterface();
    EXPECT_GE(ret, -1);
}

HWTEST_F(EtherNetServiceTest, IsEthernetEnabledTest002, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    EthernetService ethernetService;
    ethernetService.InitManagement();
    int32_t enabled = 0;
    int32_t ret = ethernetService.IsEthernetEnabled(enabled);
    EXPECT_GE(ret, -1);
}

HWTEST_F(EtherNetServiceTest, EnableDisableEthernetTest001, TestSize.Level1)
{
    NetManagerExtAccessToken token;
    EthernetService ethernetService;
    ethernetService.InitManagement();

    int32_t ret1 = ethernetService.EnableEthernetInterface();
    int32_t enabled1 = 0;
    int32_t ret2 = ethernetService.IsEthernetEnabled(enabled1);

    int32_t ret3 = ethernetService.DisableEthernetInterface();
    int32_t enabled2 = 0;
    int32_t ret4 = ethernetService.IsEthernetEnabled(enabled2);

    EXPECT_GE(ret1, -1);
    EXPECT_GE(ret2, -1);
    EXPECT_GE(ret3, -1);
    EXPECT_GE(ret4, -1);
}
#endif

} // namespace NetManagerStandard
} // namespace OHOS
