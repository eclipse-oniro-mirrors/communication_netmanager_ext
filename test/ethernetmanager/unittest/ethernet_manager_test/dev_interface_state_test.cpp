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

#include <sys/socket.h>

#include <gtest/gtest.h>

#include "gtest/gtest-message.h"
#include "gtest/gtest-test-part.h"
#include "gtest/hwext/gtest-ext.h"
#include "gtest/hwext/gtest-tag.h"
#include "ethernet_ip_utils.h"
#define private public
#include "dev_interface_state.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
constexpr const char *DEVICE_NAME = "ahaha";
} // namespace

class DevInterfaceStateTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void DevInterfaceStateTest::SetUpTestCase() {}

void DevInterfaceStateTest::TearDownTestCase() {}

void DevInterfaceStateTest::SetUp() {}

void DevInterfaceStateTest::TearDown() {}

HWTEST_F(DevInterfaceStateTest, DevInterfaceStateTest001, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.SetDevName(DEVICE_NAME);
    std::set<NetCap> netCaps;
    netCaps.insert(NET_CAPABILITY_MMS);
    devInterfaceState.SetNetCaps(netCaps);
    devInterfaceState.SetLinkUp(true);
    sptr<NetLinkInfo> linkInfo;
    devInterfaceState.SetlinkInfo(linkInfo);
    devInterfaceState.SetDhcpReqState(true);
    bool getDhcpReqState = devInterfaceState.GetDhcpReqState();
    EXPECT_TRUE(getDhcpReqState);

    StaticConfiguration config;
    devInterfaceState.linkInfo_ = nullptr;
    devInterfaceState.UpdateLinkInfo(config);
    devInterfaceState.linkInfo_ = new (std::nothrow) NetLinkInfo();
    devInterfaceState.UpdateLinkInfo(config);
    std::string devName = devInterfaceState.GetDevName();
    EXPECT_STREQ(devName.c_str(), "ahaha");
    std::set<NetCap> getNetCaps = devInterfaceState.GetNetCaps();
    EXPECT_FALSE(getNetCaps.empty());
    bool linkUp = devInterfaceState.GetLinkUp();
    EXPECT_TRUE(linkUp);
}

HWTEST_F(DevInterfaceStateTest, DevInterfaceStateTest002, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.ifCfg_ = nullptr;
    IPSetMode ipSetMod = devInterfaceState.GetIPSetMode();
    EXPECT_EQ(ipSetMod, IPSetMode::STATIC);
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::UNREGISTERED;
    devInterfaceState.RemoteRegisterNetSupplier();
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::REGISTERED;
    devInterfaceState.RemoteUnregisterNetSupplier();
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::LINK_UNAVAILABLE;
    devInterfaceState.RemoteUpdateNetLinkInfo();
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::LINK_AVAILABLE;
    devInterfaceState.linkInfo_ = nullptr;
    devInterfaceState.RemoteUpdateNetLinkInfo();
    sptr<NetLinkInfo> linkInfo;
    devInterfaceState.linkInfo_ = linkInfo;
    devInterfaceState.RemoteUpdateNetLinkInfo();
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::UNREGISTERED;
    devInterfaceState.RemoteUpdateNetSupplierInfo();
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::REGISTERED;
    devInterfaceState.netSupplierInfo_ = nullptr;
    devInterfaceState.RemoteUpdateNetSupplierInfo();
    sptr<NetSupplierInfo> netSupplierInfo;
    devInterfaceState.netSupplierInfo_ = netSupplierInfo;
    devInterfaceState.RemoteUpdateNetSupplierInfo();
}

HWTEST_F(DevInterfaceStateTest, SetIfcfgTest002, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.ifCfg_ = nullptr;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = STATIC;
    devInterfaceState.SetIfcfg(ifCfg);
    EXPECT_NE(devInterfaceState.GetIfcfg(), nullptr);
    ifCfg->mode_ = DHCP;
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLinkInfo();
    EXPECT_EQ(devInterfaceState.GetIfcfg()->mode_, DHCP);
}

HWTEST_F(DevInterfaceStateTest, DevInterfaceStateBranchTest001, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = STATIC;
    devInterfaceState.SetLinkUp(true);
    devInterfaceState.UpdateSupplierAvailable();
    devInterfaceState.SetIfcfg(ifCfg);
    EXPECT_TRUE(devInterfaceState.linkUp_);

    IPSetMode mode = devInterfaceState.GetIPSetMode();
    EXPECT_EQ(mode, STATIC);

    devInterfaceState.SetLinkUp(false);
    devInterfaceState.UpdateSupplierAvailable();
    devInterfaceState.SetIfcfg(ifCfg);
    EXPECT_FALSE(devInterfaceState.linkUp_);

    devInterfaceState.RemoteRegisterNetSupplier();
    devInterfaceState.RemoteUnregisterNetSupplier();
    devInterfaceState.RemoteUpdateNetSupplierInfo();
    HttpProxy httpProxy;
    devInterfaceState.UpdateNetHttpProxy(httpProxy);

    sptr<NetLinkInfo> linkInfo = nullptr;
    devInterfaceState.SetlinkInfo(linkInfo);
    devInterfaceState.UpdateNetHttpProxy(httpProxy);
    EXPECT_TRUE(devInterfaceState.linkInfo_ == nullptr);

    std::vector<INetAddr> ipAddrList;
    std::vector<INetAddr> netMaskList;
    devInterfaceState.CreateLocalRoute("", ipAddrList, netMaskList);
    EXPECT_TRUE(devInterfaceState.linkInfo_ == nullptr);

    std::string testString = "";
    auto result = devInterfaceState.GetIpv4Prefix(testString, netMaskList);
    EXPECT_TRUE(result.empty());

    StaticConfiguration config;
    devInterfaceState.UpdateLanLinkInfo(config);

    INetAddr targetNetAddr = {};
    devInterfaceState.GetTargetNetAddrWithSameFamily("", ipAddrList, targetNetAddr);
    devInterfaceState.GetDumpInfo(testString);
    EXPECT_TRUE(result.empty());
}

HWTEST_F(DevInterfaceStateTest, DevInterfaceStateBranchTest002, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.GetNetCaps();

    sptr<NetLinkInfo> linkInfo = nullptr;
    devInterfaceState.SetlinkInfo(linkInfo);
    StaticConfiguration config;
    devInterfaceState.UpdateLanLinkInfo(config);

    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = STATIC;
    devInterfaceState.SetLancfg(ifCfg);
    bool ret = devInterfaceState.IsLanIface();
    EXPECT_FALSE(ret);

    ifCfg->mode_ = LAN_STATIC;
    devInterfaceState.SetLancfg(ifCfg);
    ret = devInterfaceState.IsLanIface();
    EXPECT_TRUE(ret);

    ifCfg->mode_ = LAN_DHCP;
    devInterfaceState.SetLancfg(ifCfg);
    ret = devInterfaceState.IsLanIface();
    EXPECT_TRUE(ret);
}

HWTEST_F(DevInterfaceStateTest, IsLanIfaceTest001, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.ifCfg_ = nullptr;
    bool ret = devInterfaceState.IsLanIface();
    EXPECT_FALSE(ret);
}

HWTEST_F(DevInterfaceStateTest, RemoteRegisterNetSupplierTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.RemoteRegisterNetSupplier();
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
    devInterfaceState.RemoteUnregisterNetSupplier();
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
}

HWTEST_F(DevInterfaceStateTest, RemoteRegisterAndUnregisterNetSupplierTest, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.netCaps_.clear();
    EXPECT_TRUE(devInterfaceState.netCaps_.empty());

    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::UNREGISTERED;
    devInterfaceState.RemoteRegisterNetSupplier();

    std::set<NetCap> getNetCaps = devInterfaceState.GetNetCaps();
    EXPECT_FALSE(getNetCaps.empty());
    EXPECT_TRUE(getNetCaps.find(NET_CAPABILITY_INTERNET) != getNetCaps.end());
    devInterfaceState.RemoteUnregisterNetSupplier();
}

HWTEST_F(DevInterfaceStateTest, RemoteUpdateNetLinkInfoTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    devInterfaceState.RemoteUpdateNetLinkInfo();
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
    sptr<NetLinkInfo> linkInfo1 = new NetLinkInfo();
    INetAddr ipv6Addr;
    ipv6Addr.family_ = 2;
    linkInfo1->netAddrList_.push_back(ipv6Addr);
    devInterfaceState.SetlinkInfo(linkInfo1);
    devInterfaceState.RemoteUpdateNetLinkInfo();
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
}

HWTEST_F(DevInterfaceStateTest, RemoteUpdateNetLinkInfoTest002, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::LINK_AVAILABLE;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    INetAddr ipv4Addr;
    ipv4Addr.address_ = "192.168.1.100";
    ipv4Addr.family_ = static_cast<uint8_t>(AF_INET);
    INetAddr ipv6Addr;
    ipv6Addr.address_ = "fe80::2eb1";
    ipv6Addr.family_ = static_cast<uint8_t>(AF_INET6);
    INetAddr invalidAddr;
    invalidAddr.address_ = "invalid";
    invalidAddr.family_ = static_cast<uint8_t>(AF_INET);
    linkInfo->netAddrList_.push_back(ipv4Addr);
    linkInfo->netAddrList_.push_back(ipv6Addr);
    linkInfo->netAddrList_.push_back(invalidAddr);
    devInterfaceState.SetlinkInfo(linkInfo);

    for (int32_t i = 0; i < 5; ++i) {
        devInterfaceState.RemoteUpdateNetLinkInfo();
        auto it = linkInfo->netAddrList_.begin();
        EXPECT_EQ(it->family_, static_cast<uint8_t>(INetAddr::IpType::IPV4));
        ++it;
        EXPECT_EQ(it->family_, static_cast<uint8_t>(INetAddr::IpType::IPV6));
        ++it;
        EXPECT_EQ(it->family_, static_cast<uint8_t>(INetAddr::IpType::UNKNOWN));
    }
}

HWTEST_F(DevInterfaceStateTest, UpdateNetHttpProxyTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->httpProxy_.SetUserId(123);
    devInterfaceState.SetIfcfg(ifCfg);
    HttpProxy httpProxy;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    httpProxy.SetUserId(1234);
    httpProxy.SetPort(8710);
    devInterfaceState.UpdateNetHttpProxy(httpProxy);
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);

    ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->httpProxy_.SetUserId(123);
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.connLinkState_ = DevInterfaceState::ConnLinkState::LINK_AVAILABLE;
    devInterfaceState.UpdateNetHttpProxy(httpProxy);
    EXPECT_NE(devInterfaceState.linkInfo_, nullptr);

    ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->httpProxy_.SetUserId(123);
    devInterfaceState.SetIfcfg(ifCfg);
    sptr<NetLinkInfo> linkInfo1 = nullptr;
    devInterfaceState.SetlinkInfo(linkInfo1);
    devInterfaceState.UpdateNetHttpProxy(httpProxy);
    EXPECT_EQ(devInterfaceState.linkInfo_, nullptr);
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = DHCP;
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLinkInfo();
    EXPECT_NE(devInterfaceState.ifCfg_->mode_, STATIC);
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
}

HWTEST_F(DevInterfaceStateTest, UpdateLanLinkInfoTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.ifCfg_ = nullptr;
    bool ret = devInterfaceState.IsLanIface();
    EXPECT_FALSE(ret);
    devInterfaceState.UpdateLanLinkInfo();

    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = DHCP;
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLanLinkInfo();
    EXPECT_NE(devInterfaceState.ifCfg_->mode_, STATIC);
}

HWTEST_F(DevInterfaceStateTest, UpdateLanLinkInfoTest002, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    StaticConfiguration config;
    devInterfaceState.linkInfo_ = nullptr;
    devInterfaceState.UpdateLanLinkInfo(config);
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoTest002, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    StaticConfiguration config;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->httpProxy_.SetUserId(123);
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLinkInfo(config);
    EXPECT_EQ(devInterfaceState.connLinkState_, DevInterfaceState::UNREGISTERED);
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoTest003, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = DHCP;
    EXPECT_TRUE(ifCfg->ipStatic_.dnsServers_.empty());
    NetManagerStandard::INetAddr Emptydns;
    Emptydns.type_ = NetManagerStandard::INetAddr::IPV4;
    Emptydns.address_ = "";
    ifCfg->ipStatic_.dnsServers_.push_back(Emptydns);
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLinkInfo();
    EXPECT_FALSE(ifCfg->ipStatic_.dnsServers_.empty());
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoTest004, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    StaticConfiguration config = StaticConfiguration();
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    EXPECT_TRUE(config.dnsServers_.empty());
    NetManagerStandard::INetAddr Emptydns;
    Emptydns.type_ = NetManagerStandard::INetAddr::IPV4;
    Emptydns.address_ = "";
    config.dnsServers_.push_back(Emptydns);
    devInterfaceState.UpdateLinkInfo(config);
    EXPECT_FALSE(config.dnsServers_.empty());
}

HWTEST_F(DevInterfaceStateTest, GetRoutePrefixlenTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    std::string bySrcAddr = "123";
    INetAddr inetaddr;
    inetaddr.address_ = "192.168.1.1";
    std::vector<INetAddr> fromAddrList = {inetaddr};
    INetAddr targetNetAddr;
    devInterfaceState.GetRoutePrefixlen(bySrcAddr, fromAddrList, targetNetAddr);
    bySrcAddr = "192.168.1.1";
    devInterfaceState.GetRoutePrefixlen(bySrcAddr, fromAddrList, targetNetAddr);
    EXPECT_NE(targetNetAddr.prefixlen_, 0);
}

HWTEST_F(DevInterfaceStateTest, GetDumpInfoTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    devInterfaceState.netSupplierInfo_ = nullptr;
    devInterfaceState.ifCfg_ = nullptr;
    std::string info = "";
    devInterfaceState.GetDumpInfo(info);
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ifCfg->mode_ = DHCP;
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.GetDumpInfo(info);
    EXPECT_NE(info, "");
}

HWTEST_F(DevInterfaceStateTest, GetIpType001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    std::string ip1 = "192.168.1.1";
    EXPECT_EQ(devInterfaceState.GetIpType(ip1), 1);
    std::string ip2 = "::1";
    EXPECT_EQ(devInterfaceState.GetIpType(ip2), 2);
    std::string ip3 = "wrong ip";
    EXPECT_EQ(devInterfaceState.GetIpType(ip3), 0);
}

#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
HWTEST_F(DevInterfaceStateTest, GetSupplierIdTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState{};
    EXPECT_EQ(devInterfaceState.GetSupplierId(), 0);
}
#endif // FEATURE_GET_IFACE_SUPPLIER_ID

HWTEST_F(DevInterfaceStateTest, CreateDefaultRouteTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    std::vector<NetManagerStandard::INetAddr> gatewayList;
    devInterfaceState.CreateDefaultRoute(gatewayList, true, true);
    EXPECT_TRUE(linkInfo->routeList_.empty());
}

HWTEST_F(DevInterfaceStateTest, CreateDefaultRouteTest002, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    std::vector<NetManagerStandard::INetAddr> gatewayList;
    NetManagerStandard::INetAddr router1, router2;
    router1.address_ = "192.168.1.1";
    router2.address_ = "fe80::1";
    gatewayList.push_back(router1);
    gatewayList.push_back(router2);
    devInterfaceState.CreateDefaultRoute(gatewayList, true, true);
    EXPECT_FALSE(linkInfo->routeList_.empty());

    linkInfo->routeList_.clear();
    devInterfaceState.CreateDefaultRoute(gatewayList, true, false);
    EXPECT_FALSE(linkInfo->routeList_.empty());

    linkInfo->routeList_.clear();
    devInterfaceState.CreateDefaultRoute(gatewayList, false, true);
    EXPECT_FALSE(linkInfo->routeList_.empty());

    linkInfo->routeList_.clear();
    devInterfaceState.CreateDefaultRoute(gatewayList, false, false);
    EXPECT_TRUE(linkInfo->routeList_.empty());
}

HWTEST_F(DevInterfaceStateTest, CreateDefaultRouteTest004, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    sptr<NetLinkInfo> linkInfo = new NetLinkInfo();
    devInterfaceState.SetlinkInfo(linkInfo);
    std::vector<NetManagerStandard::INetAddr> gatewayList;
    NetManagerStandard::INetAddr router1, router2, router3;
    router1.address_ = "0.0.0.0";
    router2.address_ = "::";
    router3.address_ = "";
    gatewayList.push_back(router1);
    gatewayList.push_back(router2);
    gatewayList.push_back(router3);
    devInterfaceState.CreateDefaultRoute(gatewayList, true, true);
    EXPECT_TRUE(linkInfo->routeList_.empty());
}
 
HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoStaticDefaultRouteTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.SetDevName(DEVICE_NAME);
    sptr<InterfaceConfiguration> ifCfg = new (std::nothrow) InterfaceConfiguration();
    ASSERT_NE(ifCfg, nullptr);
    ifCfg->mode_ = STATIC;
    NetManagerStandard::INetAddr ipAddr;
    ipAddr.address_ = "10.2.221.224";
    ipAddr.family_ = AF_INET;
    ipAddr.prefixlen_ = 24;
    ifCfg->ipStatic_.ipAddrList_.push_back(ipAddr);
    NetManagerStandard::INetAddr netMask;
    netMask.address_ = "255.255.255.0";
    ifCfg->ipStatic_.netMaskList_.push_back(netMask);
    /* The route list only contains a route of the other address family, it must not swallow the IPv4
     * gateway: the default route of the interface has to be built from the gateway list.
     */
    NetManagerStandard::INetAddr ipv6Route;
    ipv6Route.address_ = "2001:250:209:2102::";
    ifCfg->ipStatic_.routeList_.push_back(ipv6Route);
    NetManagerStandard::INetAddr gateway;
    gateway.address_ = "10.2.221.1";
    ifCfg->ipStatic_.gatewayList_.push_back(gateway);
    devInterfaceState.SetIfcfg(ifCfg);
    devInterfaceState.UpdateLinkInfo();
    ASSERT_NE(devInterfaceState.linkInfo_, nullptr);
    bool foundDefaultRoute = false;
    for (const auto &route : devInterfaceState.linkInfo_->routeList_) {
        if (route.destination_.address_ == "0.0.0.0" && route.destination_.prefixlen_ == 0 &&
            route.gateway_.address_ == "10.2.221.1") {
            foundDefaultRoute = true;
        }
    }
    EXPECT_TRUE(foundDefaultRoute);
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoConfigDefaultRouteTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.SetDevName(DEVICE_NAME);
    sptr<NetLinkInfo> linkInfo = sptr<NetLinkInfo>::MakeSptr();
    devInterfaceState.SetlinkInfo(linkInfo);
    StaticConfiguration config;
    INetAddr v4Addr;
    v4Addr.address_ = "10.2.221.224";
    v4Addr.family_ = AF_INET;
    v4Addr.prefixlen_ = 24;
    config.ipAddrList_.push_back(v4Addr);
    INetAddr v6Addr;
    v6Addr.address_ = "2001:250:209:2102::10";
    v6Addr.family_ = AF_INET6;
    v6Addr.prefixlen_ = 64;
    config.ipAddrList_.push_back(v6Addr);
    INetAddr v4Gateway;
    v4Gateway.address_ = "10.2.221.1";
    config.gatewayList_.push_back(v4Gateway);
    INetAddr v6Gateway;
    v6Gateway.address_ = "2001:250:209:2102::1";
    config.gatewayList_.push_back(v6Gateway);
    INetAddr v4Dns;
    v4Dns.address_ = "8.8.8.8";
    config.dnsServers_.push_back(v4Dns);
    INetAddr v6Dns;
    v6Dns.address_ = "2001:4860:4860::8888";
    config.dnsServers_.push_back(v6Dns);
    sptr<InterfaceConfiguration> staticCfg = sptr<InterfaceConfiguration>::MakeSptr();
    staticCfg->mode_ = STATIC;
    staticCfg->modeIpv6_ = STATIC;
    devInterfaceState.SetIfcfg(staticCfg, false);

    devInterfaceState.UpdateLinkInfo(config);
    ASSERT_NE(devInterfaceState.linkInfo_, nullptr);
    bool hasV4Default = false;
    bool hasV6Default = false;
    for (const auto &route : devInterfaceState.linkInfo_->routeList_) {
        if (route.destination_.prefixlen_ != 0) {
            continue;
        }
        hasV4Default = hasV4Default || (route.destination_.address_ == "0.0.0.0" &&
            route.gateway_.address_ == "10.2.221.1" && route.iface_ == DEVICE_NAME &&
            route.destination_.family_ == INetAddr::IpType::IPV4);
        hasV6Default = hasV6Default || (route.destination_.address_ == "::" &&
            route.gateway_.address_ == "2001:250:209:2102::1" && route.iface_ == DEVICE_NAME &&
            route.destination_.family_ == INetAddr::IpType::IPV6);
    }
    EXPECT_TRUE(hasV4Default);
    EXPECT_TRUE(hasV6Default);
    bool hasV4Dns = false;
    bool hasV6Dns = false;
    for (const auto &dns : devInterfaceState.linkInfo_->dnsList_) {
        hasV4Dns = hasV4Dns || (dns.address_ == "8.8.8.8" && dns.family_ == INetAddr::IpType::IPV4);
        hasV6Dns = hasV6Dns || (dns.address_ == "2001:4860:4860::8888" &&
            dns.family_ == INetAddr::IpType::IPV6);
    }
    EXPECT_TRUE(hasV4Dns);
    EXPECT_TRUE(hasV6Dns);

    sptr<InterfaceConfiguration> dhcpCfg = sptr<InterfaceConfiguration>::MakeSptr();
    dhcpCfg->mode_ = DHCP;
    dhcpCfg->modeIpv6_ = DHCP;
    devInterfaceState.SetIfcfg(dhcpCfg, false);
    sptr<NetLinkInfo> linkInfoWithoutDefault = sptr<NetLinkInfo>::MakeSptr();
    devInterfaceState.SetlinkInfo(linkInfoWithoutDefault);
    devInterfaceState.UpdateLinkInfo(config);
    bool hasDefault = false;
    for (const auto &route : linkInfoWithoutDefault->routeList_) {
        hasDefault = hasDefault || route.destination_.prefixlen_ == 0;
    }
    EXPECT_FALSE(hasDefault);
}

HWTEST_F(DevInterfaceStateTest, UpdateLinkInfoMixedModeDefaultRouteTest001, TestSize.Level0)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.SetDevName(DEVICE_NAME);
    StaticConfiguration config;
    INetAddr v4Addr;
    v4Addr.address_ = "192.168.10.20";
    v4Addr.family_ = AF_INET;
    v4Addr.prefixlen_ = 24;
    config.ipAddrList_.push_back(v4Addr);
    INetAddr v6Addr;
    v6Addr.address_ = "2001:4860:4860::10";
    v6Addr.family_ = AF_INET6;
    v6Addr.prefixlen_ = 64;
    config.ipAddrList_.push_back(v6Addr);
    INetAddr v4Gateway;
    v4Gateway.address_ = "192.168.10.1";
    v4Gateway.family_ = AF_INET;
    config.gatewayList_.push_back(v4Gateway);
    INetAddr v6Gateway;
    v6Gateway.address_ = "2001:4860:4860::1";
    v6Gateway.family_ = AF_INET6;
    config.gatewayList_.push_back(v6Gateway);

    sptr<InterfaceConfiguration> mixedCfg = sptr<InterfaceConfiguration>::MakeSptr();
    mixedCfg->mode_ = DHCP;
    mixedCfg->modeIpv6_ = STATIC;
    devInterfaceState.SetIfcfg(mixedCfg, false);
    devInterfaceState.UpdateLinkInfo(config);
    ASSERT_NE(devInterfaceState.linkInfo_, nullptr);
    bool hasV4Default = false;
    bool hasV6Default = false;
    for (const auto &route : devInterfaceState.linkInfo_->routeList_) {
        if (route.destination_.prefixlen_ != 0) {
            continue;
        }
        hasV4Default = hasV4Default || (route.destination_.address_ == "0.0.0.0" &&
            route.gateway_.address_ == "192.168.10.1");
        hasV6Default = hasV6Default || (route.destination_.address_ == "::" &&
            route.gateway_.address_ == "2001:4860:4860::1");
    }
    EXPECT_FALSE(hasV4Default);
    EXPECT_TRUE(hasV6Default);

    sptr<InterfaceConfiguration> mixedCfg2 = sptr<InterfaceConfiguration>::MakeSptr();
    mixedCfg2->mode_ = STATIC;
    mixedCfg2->modeIpv6_ = DHCP;
    devInterfaceState.SetIfcfg(mixedCfg2, false);
    devInterfaceState.UpdateLinkInfo(config);
    ASSERT_NE(devInterfaceState.linkInfo_, nullptr);
    hasV4Default = false;
    hasV6Default = false;
    for (const auto &route : devInterfaceState.linkInfo_->routeList_) {
        if (route.destination_.prefixlen_ != 0) {
            continue;
        }
        hasV4Default = hasV4Default || (route.destination_.address_ == "0.0.0.0" &&
            route.gateway_.address_ == "192.168.10.1");
        hasV6Default = hasV6Default || (route.destination_.address_ == "::" &&
            route.gateway_.address_ == "2001:4860:4860::1");
    }
    EXPECT_TRUE(hasV4Default);
    EXPECT_FALSE(hasV6Default);

    devInterfaceState.ifCfg_ = nullptr;
    devInterfaceState.UpdateLinkInfo(config);
    ASSERT_NE(devInterfaceState.linkInfo_, nullptr);
    bool hasDefaultWithoutIfCfg = false;
    for (const auto &route : devInterfaceState.linkInfo_->routeList_) {
        hasDefaultWithoutIfCfg = hasDefaultWithoutIfCfg || route.destination_.prefixlen_ == 0;
    }
    EXPECT_FALSE(hasDefaultWithoutIfCfg);
}

HWTEST_F(DevInterfaceStateTest, DhcpRunningMaskAndGenerationTest001, TestSize.Level1)
{
    DevInterfaceState devInterfaceState;
    devInterfaceState.SetDhcpReqState(true);
    EXPECT_EQ(devInterfaceState.GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_ALL);
    EXPECT_TRUE(devInterfaceState.GetDhcpReqState());
    devInterfaceState.SetDhcpRunningMask(EthernetIpUtils::DHCP_FAMILY_V4);
    EXPECT_EQ(devInterfaceState.GetDhcpRunningMask(), EthernetIpUtils::DHCP_FAMILY_V4);
    EXPECT_TRUE(devInterfaceState.GetDhcpReqState());
    devInterfaceState.SetDhcpReqState(false);
    EXPECT_EQ(devInterfaceState.GetDhcpRunningMask(), 0);
    EXPECT_FALSE(devInterfaceState.GetDhcpReqState());

    uint64_t generation = devInterfaceState.GetConfigGeneration();
    sptr<InterfaceConfiguration> ifCfg = sptr<InterfaceConfiguration>::MakeSptr();
    ifCfg->mode_ = STATIC;
    devInterfaceState.SetIfcfg(ifCfg, false);
    EXPECT_EQ(devInterfaceState.GetConfigGeneration(), generation + 1);
    generation = devInterfaceState.GetConfigGeneration();
    ifCfg->mode_ = LAN_STATIC;
    devInterfaceState.SetLancfg(ifCfg, false);
    EXPECT_EQ(devInterfaceState.GetConfigGeneration(), generation + 1);
}

} // namespace NetManagerStandard
} // namespace OHOS
