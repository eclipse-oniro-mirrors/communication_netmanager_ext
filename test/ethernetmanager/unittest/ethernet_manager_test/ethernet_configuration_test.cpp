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

#include "cJSON.h"
#include "ethernet_ip_utils.h"
#include "gtest/gtest-message.h"
#include "gtest/gtest-test-part.h"
#include "gtest/hwext/gtest-ext.h"
#include "gtest/hwext/gtest-tag.h"

#define private public
#include "ethernet_configuration.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
constexpr const char *IFACE = "iface0";
std::string IFACE_NAME = "iface0";
constexpr const char *FILE_PATH = "./BUILD.gn";
constexpr const char *DIR_PATH = "./BUILD.gn";
std::string REAL_PATH = "./BUILD.gn";
std::string FILE_CONTENT = "./BUILD.gn";
constexpr const char *LAN_STATIC_KEY = "LAN_STATIC";
constexpr const char *STATIC_KEY = "STATIC";
constexpr const char *DHCP_KEY = "DHCP";
constexpr const char *LAN_DHCP_KEY = "LAN_DHCP";
constexpr const char *USER_CONFIG_DIR_TEST = "/data/service/el1/public/netmanager/ethernet";

INetAddr MakeTestAddr(const std::string &address, INetAddr::IpType type)
{
    INetAddr addr;
    addr.address_ = address;
    addr.type_ = type;
    addr.family_ = type;
    return addr;
}

cJSON *MakeModeIpv6Json()
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ip", "192.168.1.10,2001:db8::10");
    cJSON_AddStringToObject(json, "route", "192.168.1.0,2001:db8::");
    cJSON_AddStringToObject(json, "gateway", "192.168.1.1,2001:db8::1");
    cJSON_AddStringToObject(json, "netmask", "255.255.255.0,ffff:ffff:ffff:ffff::");
    cJSON_AddStringToObject(json, "dns", "8.8.8.8,2001:4860:4860::8888");
    cJSON_AddStringToObject(json, "routeMask", "255.255.255.0,ffff:ffff:ffff:ffff::");
    return json;
}
} // namespace

class EthernetConfigurationTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void EthernetConfigurationTest::SetUpTestCase() {}

void EthernetConfigurationTest::TearDownTestCase() {}

void EthernetConfigurationTest::SetUp() {}

void EthernetConfigurationTest::TearDown() {}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    bool ret = ethernetConfiguration.ReadSystemConfiguration(devCaps, devCfgs);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    EXPECT_TRUE(ret);
    sptr<InterfaceConfiguration> cfg = (std::make_unique<InterfaceConfiguration>()).release();
    ret = ethernetConfiguration.WriteUserConfiguration(IFACE, cfg);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.ClearAllUserConfiguration();
    EXPECT_TRUE(ret);
    EthernetDhcpCallback::DhcpResult dhcpResult;
    StaticConfiguration config;
    ret = ethernetConfiguration.ConvertToConfiguration(dhcpResult, config);
    EXPECT_FALSE(ret);
    std::string strRet = ethernetConfiguration.ReadJsonFile(FILE_PATH);
    ret = ethernetConfiguration.IsDirExist(DIR_PATH);
    ret = ethernetConfiguration.CreateDir(DIR_PATH);
    ret = ethernetConfiguration.DelDir(DIR_PATH);
    ret = ethernetConfiguration.IsFileExist(FILE_PATH, REAL_PATH);
    EXPECT_FALSE(ret);
    ret = ethernetConfiguration.ReadFile(FILE_PATH, FILE_CONTENT);
    EXPECT_FALSE(ret);
    ret = ethernetConfiguration.WriteFile(FILE_PATH, FILE_CONTENT);
    EXPECT_TRUE(ret);
    ethernetConfiguration.ParserFileConfig(FILE_CONTENT, IFACE_NAME, cfg);
    ethernetConfiguration.GenCfgContent(IFACE, cfg, FILE_CONTENT);
    sptr<InterfaceConfiguration> cfg2 = nullptr;
    ret = ethernetConfiguration.WriteUserConfiguration(IFACE, cfg2);
    EXPECT_FALSE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration002, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    StaticConfiguration config;
    bool ret = ethernetConfiguration.ConvertToConfiguration(dhcpResult, config);
    EXPECT_FALSE(ret);

    std::string filePath = "";
    std::string fileContent = "";
    sptr<InterfaceConfiguration> configSptr = nullptr;
    ethernetConfiguration.ParserIfaceIpAndRoute(configSptr, filePath);

    std::string iface = "";
    ethernetConfiguration.GenCfgContent(iface, nullptr, fileContent);

    ret = ethernetConfiguration.IsDirExist(filePath);
    EXPECT_FALSE(ret);

    NetLinkInfo devLinkInfo;
    configSptr = ethernetConfiguration.MakeInterfaceConfiguration(nullptr, devLinkInfo);
    EXPECT_TRUE(configSptr == nullptr);

    ret = ethernetConfiguration.DelDir(filePath);
    EXPECT_FALSE(ret);

    ret = ethernetConfiguration.ReadFile(filePath, fileContent);
    EXPECT_FALSE(ret);

    ret = ethernetConfiguration.WriteFile(filePath, fileContent);
    EXPECT_FALSE(ret);

    ret = ethernetConfiguration.IsValidDhcpResult(dhcpResult, config);
    EXPECT_FALSE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration003, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "test";
    StaticConfiguration config;
    ethernetConfiguration.IsValidDhcpResult(dhcpResult, config);

    std::string result = ethernetConfiguration.GetIfaceMode(IPSetMode::LAN_STATIC);
    EXPECT_TRUE(result == LAN_STATIC_KEY);

    result = ethernetConfiguration.GetIfaceMode(IPSetMode::LAN_DHCP);
    EXPECT_TRUE(result == LAN_DHCP_KEY);

    result = ethernetConfiguration.GetIfaceMode(IPSetMode::STATIC);
    EXPECT_TRUE(result == STATIC_KEY);

    result = ethernetConfiguration.GetIfaceMode(IPSetMode::DHCP);
    EXPECT_TRUE(result == DHCP_KEY);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration004, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    std::string fileContent = "";
    bool ret = ethernetConfiguration.CreateDir(USER_CONFIG_DIR_TEST);
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.DelDir(USER_CONFIG_DIR_TEST);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration005, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    std::string path = "/data/service/el1/public/netmanager/ethernet_test";
    bool ret = ethernetConfiguration.CreateDir(path);
    std::string fileContent = "";
    ret = ethernetConfiguration.WriteFile(path + "ethernet_user_interfaces.json", fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.DelDir(path);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration006, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    std::string fileContent = "DEVICE=eth0\nBOOTPROTO=LAN_STATIC\n";
    bool ret = ethernetConfiguration.CreateDir(USER_CONFIG_DIR_TEST);
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    fileContent = "DEVICE=eth0\nBOOTPROTO=LAN_DHCP\n";
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    fileContent = "DEVICE=eth0\nBOOTPROTO=STATIC\n";
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    fileContent = "DEVICE=eth0\nBOOTPROTO=DHCP\n";
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.DelDir(USER_CONFIG_DIR_TEST);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration007, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    std::string fileContent =
        "DEVICE=eth0\n\
        BOOTPROTO=STATIC\n\
        IPADDR=123456\n\
        NETMASK=123456\n\
        GATEWAY=123456\n\
        ROUTE=123456\n\
        ROUTE_NETMASK=123456\n\
        DNS=123456\n\
        PROXY_HOST=123456\n\
        PROXY_PORT=123456\n\
        PROXY_EXCLUSIONS=\"127.0.0.1\", \"127.0.0.1\", \"127.0.0.1\"\n";
    bool ret = ethernetConfiguration.CreateDir(USER_CONFIG_DIR_TEST);
    ret = ethernetConfiguration.WriteFile(std::string(USER_CONFIG_DIR_TEST) + "/ethernet_user_interfaces.json",
        fileContent);
    ret = ethernetConfiguration.ReadUserConfiguration(devCfgs);
    EXPECT_TRUE(ret);
    ret = ethernetConfiguration.DelDir(USER_CONFIG_DIR_TEST);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration008, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "test1";
    dhcpResult.gateWay = "test2";
    INetAddr ipv4Addr;
    ipv4Addr.address_ = "test1";
    StaticConfiguration config;
    config.ipAddrList_.push_back(ipv4Addr);
    bool ret = ethernetConfiguration.IsValidDhcpResult(dhcpResult, config);
    EXPECT_TRUE(ret);

    ipv4Addr.address_ = "test2";
    config.gatewayList_.push_back(ipv4Addr);
    ret = ethernetConfiguration.IsValidDhcpResult(dhcpResult, config);
    EXPECT_FALSE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration009, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "test1";
    dhcpResult.gateWay = "test2";
    dhcpResult.route1 = "test3";
    dhcpResult.route2 = "test4";
    StaticConfiguration config;
    bool ret = ethernetConfiguration.ConvertToConfiguration(dhcpResult, config);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration010, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "test1";
    dhcpResult.gateWay = "test2";
    dhcpResult.route1 = "*";
    dhcpResult.route2 = "test4";
    StaticConfiguration config;
    bool ret = ethernetConfiguration.ConvertToConfiguration(dhcpResult, config);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration011, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    EthernetDhcpCallback::DhcpResult dhcpResult;
    dhcpResult.ipAddr = "test1";
    dhcpResult.gateWay = "test2";
    dhcpResult.route1 = "*";
    dhcpResult.route2 = "*";
    StaticConfiguration config;
    bool ret = ethernetConfiguration.ConvertToConfiguration(dhcpResult, config);
    EXPECT_TRUE(ret);
}

HWTEST_F(EthernetConfigurationTest, EthernetConfiguration012, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> configSptr = nullptr;
    sptr<InterfaceConfiguration> devCfg = (std::make_unique<InterfaceConfiguration>()).release();
    devCfg->mode_ = STATIC;
    NetLinkInfo devLinkInfo;
    configSptr = ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);
    EXPECT_TRUE(configSptr->mode_ == STATIC);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    sptr<InterfaceConfiguration> preConfig = new InterfaceConfiguration();
    devCfgs["eth0"] = preConfig;
    cJSON *json = cJSON_CreateArray();
    cJSON *item1 = cJSON_CreateObject();
    cJSON *capsArray = cJSON_CreateArray();

    cJSON_AddItemToArray(capsArray, cJSON_CreateNumber(1));
    cJSON_AddItemToArray(capsArray, cJSON_CreateNumber(2));

    std::string CONFIG_KEY_ETH_IFACE = "iface";
    std::string CONFIG_KEY_ETH_CAPS = "caps";
    cJSON_AddItemToObject(item1, CONFIG_KEY_ETH_IFACE.c_str(), cJSON_CreateString("eth0"));
    cJSON_AddItemToObject(item1, CONFIG_KEY_ETH_CAPS.c_str(), capsArray);
    cJSON_AddItemToArray(json, item1);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCaps.size(), 1);
    EXPECT_EQ(devCaps["eth0"].size(), 2);

    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesTest002, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    sptr<InterfaceConfiguration> preConfig = new InterfaceConfiguration();
    devCfgs["eth0"] = preConfig;

    cJSON *json = cJSON_CreateArray();
    cJSON *item1 = cJSON_CreateObject();

    std::string CONFIG_KEY_ETH_IFACE = "iface";
    cJSON_AddItemToObject(item1, CONFIG_KEY_ETH_IFACE.c_str(), cJSON_CreateString("eth0"));
    cJSON_AddItemToArray(json, item1);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCaps.size(), 0);

    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesTest003, TestSize.Level1)
{
    class MockEthernetConfiguration : public EthernetConfiguration {
    public:
        sptr<InterfaceConfiguration> ConvertJsonToConfiguration(const cJSON *item, bool isLan) {
            return new InterfaceConfiguration();
        }
    };

    MockEthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    sptr<InterfaceConfiguration> preConfig = new InterfaceConfiguration();
    devCfgs["eth0"] = preConfig;
    cJSON *json = cJSON_CreateArray();
    cJSON *item1 = cJSON_CreateObject();

    std::string CONFIG_KEY_ETH_IFACE = "iface";
    std::string CONFIG_KEY_ETH_IP = "ip";
    cJSON_AddItemToObject(item1, CONFIG_KEY_ETH_IFACE.c_str(), cJSON_CreateString("eth0"));
    cJSON_AddItemToObject(item1, CONFIG_KEY_ETH_IP.c_str(), cJSON_CreateString("192.168.1.1"));

    cJSON_AddItemToArray(json, item1);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCaps.size(), 0);
    EXPECT_EQ(devCfgs.size(), 1);
    EXPECT_NE(devCfgs["eth0"], nullptr);

    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, WriteUserConfigurationTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::string iface = "iface";
    sptr<InterfaceConfiguration> cfg = new InterfaceConfiguration();
    cfg->mode_ = STATIC;
    ethernetConfiguration.WriteUserConfiguration(iface, cfg);
    cfg->mode_ = LAN_STATIC;
    ethernetConfiguration.WriteUserConfiguration(iface, cfg);
    cfg->mode_ = DHCP;
    ethernetConfiguration.WriteUserConfiguration(iface, cfg);
    EXPECT_EQ(iface, "iface");
}

HWTEST_F(EthernetConfigurationTest, GetGatewayFromRouteListTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::list<Route> routeList;
    Route route;
    INetAddr addr;
    addr.address_ = "0.0";
    route.gateway_ = addr;
    routeList.push_back(route);
    auto result = ethernetConfiguration.GetGatewayFromRouteList(routeList);
    EXPECT_TRUE(!result.empty());
}

HWTEST_F(EthernetConfigurationTest, GetGatewayFromRouteListTest002, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::list<Route> routeList;
    Route route;
    INetAddr addr;
    addr.address_ = "";
    route.gateway_ = addr;
    routeList.push_back(route);
    auto result = ethernetConfiguration.GetGatewayFromRouteList(routeList);
    EXPECT_TRUE(result.empty());
}

HWTEST_F(EthernetConfigurationTest, MakeInterfaceConfigurationTest002, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> devCfg = new (std::nothrow) InterfaceConfiguration();
    ASSERT_NE(devCfg, nullptr);
    devCfg->mode_ = STATIC;
    NetLinkInfo devLinkInfo;
    Route localRoute;
    localRoute.destination_.address_ = "10.2.221.0";
    localRoute.destination_.prefixlen_ = 24;
    localRoute.gateway_.address_ = "0.0.0.0";
    devLinkInfo.routeList_.push_back(localRoute);
    Route ipv6Route;
    ipv6Route.destination_.address_ = "2001:250:209:2102::";
    ipv6Route.gateway_.address_ = "";
    devLinkInfo.routeList_.push_back(ipv6Route);
    Route defaultRoute;
    defaultRoute.destination_.address_ = "0.0.0.0";
    defaultRoute.destination_.prefixlen_ = 0;
    defaultRoute.gateway_.address_ = "10.2.221.1";
    devLinkInfo.routeList_.push_back(defaultRoute);
    auto result = ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);
    ASSERT_NE(result, nullptr);
    ASSERT_EQ(result->ipStatic_.routeList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipStatic_.routeList_.front().address_, "0.0.0.0");
    ASSERT_EQ(result->ipStatic_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipStatic_.gatewayList_.front().address_, "10.2.221.1");
}

HWTEST_F(EthernetConfigurationTest, MakeInterfaceConfigurationTest003, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> devCfg = new (std::nothrow) InterfaceConfiguration();
    ASSERT_NE(devCfg, nullptr);
    devCfg->mode_ = STATIC;
    INetAddr storedGateway;
    storedGateway.address_ = "10.2.221.1";
    devCfg->ipStatic_.gatewayList_.push_back(storedGateway);
    NetLinkInfo devLinkInfo;
    Route ipv6Route;
    ipv6Route.destination_.address_ = "2001:250:209:2102::";
    ipv6Route.gateway_.address_ = "";
    devLinkInfo.routeList_.push_back(ipv6Route);
    auto result = ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);
    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->ipStatic_.routeList_.empty());
    ASSERT_EQ(result->ipStatic_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipStatic_.gatewayList_.front().address_, "10.2.221.1");
}

HWTEST_F(EthernetConfigurationTest, MakeInterfaceConfigurationTest004, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> devCfg = new (std::nothrow) InterfaceConfiguration();
    ASSERT_NE(devCfg, nullptr);
    devCfg->mode_ = STATIC;
    INetAddr storedGateway;
    storedGateway.address_ = "10.2.221.1";
    devCfg->ipStatic_.gatewayList_.push_back(storedGateway);
    /* A configuration damaged by the former route truncation: the only route of the link info is the
     * local subnet route whose next hop is 0.0.0.0, so no default route exists and no usable gateway
     * can be derived from the route list. The stored gateway has to be reported instead.
     */
    NetLinkInfo devLinkInfo;
    Route localRoute;
    localRoute.destination_.address_ = "10.2.221.0";
    localRoute.destination_.prefixlen_ = 24;
    localRoute.gateway_.address_ = "0.0.0.0";
    devLinkInfo.routeList_.push_back(localRoute);
    auto result = ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);
    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->ipStatic_.routeList_.empty());
    ASSERT_EQ(result->ipStatic_.gatewayList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipStatic_.gatewayList_.front().address_, "10.2.221.1");
}

HWTEST_F(EthernetConfigurationTest, MakeInterfaceConfigurationTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> devCfg = (std::make_unique<InterfaceConfiguration>()).release();
    sptr<InterfaceConfiguration> cfg = new (std::nothrow) InterfaceConfiguration();
    EXPECT_NE(cfg, nullptr);
    devCfg->mode_ = STATIC;
    NetLinkInfo devLinkInfo;
    ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);

    devCfg = nullptr;
    ethernetConfiguration.MakeInterfaceConfiguration(devCfg, devLinkInfo);
}

HWTEST_F(EthernetConfigurationTest, ParserIfaceIpAndRouteTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> cfg = new (std::nothrow) InterfaceConfiguration();

    INetAddr addr1;
    addr1.address_ = "2001:db8::/64";
    INetAddr addr2;
    addr2.address_ = "255.255.255.0";
    cfg->ipStatic_.netMaskList_.push_back(addr1);
    cfg->ipStatic_.netMaskList_.push_back(addr2);

    INetAddr ipAddr1;
    ipAddr1.address_ = "192.168.1.1";
    INetAddr ipAddr2;
    ipAddr2.address_ = "2001:db8::1";
    cfg->ipStatic_.ipAddrList_.push_back(ipAddr1);
    cfg->ipStatic_.ipAddrList_.push_back(ipAddr2);

    INetAddr route1;
    route1.address_ = "192.168.1.0";
    INetAddr route2;
    route2.address_ = "2001:db8::";
    cfg->ipStatic_.routeList_.push_back(route1);
    cfg->ipStatic_.routeList_.push_back(route2);

    std::string rootNetMask = "2001:db8::/64;255.255.255.0";

    ethernetConfiguration.ParserIfaceIpAndRoute(cfg, rootNetMask);

    for (const auto &route : cfg->ipStatic_.routeList_) {
        EXPECT_EQ(route.prefixlen_, 0);
    }
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonToConfigurationMissingFields, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ip", "192.168.1.1");
    auto result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    EXPECT_EQ(result, nullptr);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonToConfigurationAllFields, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ip", "192.168.1.1");
    cJSON_AddStringToObject(json, "route", "192.168.1.0");
    cJSON_AddStringToObject(json, "gateway", "192.168.1.254");
    cJSON_AddStringToObject(json, "netmask", "255.255.255.0");
    cJSON_AddStringToObject(json, "dns", "8.8.8.8");
    cJSON_AddStringToObject(json, "routeMask", "255.255.255.0");
    auto result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    EXPECT_NE(result, nullptr);
    EXPECT_EQ(result->mode_, STATIC);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonToConfigurationLanMode, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ip", "192.168.1.1");
    cJSON_AddStringToObject(json, "route", "192.168.1.0");
    cJSON_AddStringToObject(json, "gateway", "192.168.1.254");
    cJSON_AddStringToObject(json, "netmask", "255.255.255.0");
    cJSON_AddStringToObject(json, "dns", "8.8.8.8");
    cJSON_AddStringToObject(json, "routeMask", "255.255.255.0");
    auto result = ethernetConfiguration.ConvertJsonToConfiguration(json, true);
    EXPECT_NE(result, nullptr);
    EXPECT_EQ(result->mode_, LAN_STATIC);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonToConfigurationNonStringField, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddNumberToObject(json, "ip", 123);
    cJSON_AddStringToObject(json, "route", "192.168.1.0");
    cJSON_AddStringToObject(json, "gateway", "192.168.1.254");
    cJSON_AddStringToObject(json, "netmask", "255.255.255.0");
    cJSON_AddStringToObject(json, "dns", "8.8.8.8");
    cJSON_AddStringToObject(json, "routeMask", "255.255.255.0");
    auto result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    EXPECT_EQ(result, nullptr);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonToConfigurationNonStringRouteMask, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ip", "192.168.1.1");
    cJSON_AddStringToObject(json, "route", "192.168.1.0");
    cJSON_AddStringToObject(json, "gateway", "192.168.1.254");
    cJSON_AddStringToObject(json, "netmask", "255.255.255.0");
    cJSON_AddStringToObject(json, "dns", "8.8.8.8");
    cJSON_AddNumberToObject(json, "routeMask", 123);
    auto result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    EXPECT_EQ(result, nullptr);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesNonStringIface, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    cJSON *json = cJSON_CreateArray();
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "iface", 123);
    cJSON_AddItemToArray(json, item);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCfgs.size(), 0);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesNonStringLanIface, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    cJSON *json = cJSON_CreateArray();
    cJSON *item = cJSON_CreateObject();
    cJSON_AddNumberToObject(item, "laniface", 123);
    cJSON_AddItemToArray(json, item);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCfgs.size(), 0);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ReadEthernetInterfacesMissingIface, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::map<std::string, std::set<NetCap>> devCaps;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs;
    cJSON *json = cJSON_CreateArray();
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "other", "value");
    cJSON_AddItemToArray(json, item);

    bool result = ethernetConfiguration.ReadEthernetInterfaces(devCaps, devCfgs, json);
    EXPECT_EQ(result, true);
    EXPECT_EQ(devCfgs.size(), 0);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, MixedModeGenerateAndParseTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(cfg, nullptr);
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = DHCP;
    INetAddr ipv4 = MakeTestAddr("192.168.1.10", INetAddr::IPV4);
    ipv4.prefixlen_ = 24;
    cfg->ipStatic_.ipAddrList_.push_back(ipv4);
    cfg->ipStatic_.netMaskList_.push_back(MakeTestAddr("255.255.255.0", INetAddr::IPV4));
    INetAddr route = MakeTestAddr("0.0.0.0", INetAddr::IPV4);
    route.prefixlen_ = 0;
    cfg->ipStatic_.routeList_.push_back(route);
    cfg->ipStatic_.gatewayList_.push_back(MakeTestAddr("192.168.1.1", INetAddr::IPV4));
    cfg->ipStatic_.dnsServers_.push_back(MakeTestAddr("8.8.8.8", INetAddr::IPV4));
    cfg->ipStatic_.ipAddrList_.push_back(MakeTestAddr("2001:4860:4860::8888", INetAddr::IPV6));

    std::string fileContent;
    ethernetConfiguration.GenCfgContent(IFACE, cfg, fileContent);
    EXPECT_NE(fileContent.find("BOOTPROTO=STATIC\n"), std::string::npos);
    EXPECT_NE(fileContent.find("BOOTPROTO_IPV6=DHCP\n"), std::string::npos);
    EXPECT_NE(fileContent.find("IPADDR=192.168.1.10\n"), std::string::npos);
    EXPECT_EQ(fileContent.find("2001:4860"), std::string::npos);

    std::string parsedIface;
    sptr<InterfaceConfiguration> parsed = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(parsed, nullptr);
    ethernetConfiguration.ParserFileConfig(fileContent, parsedIface, parsed);
    EXPECT_EQ(parsedIface, IFACE);
    EXPECT_EQ(parsed->mode_, STATIC);
    EXPECT_EQ(parsed->modeIpv6_, DHCP);
    ASSERT_EQ(parsed->ipStatic_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(parsed->ipStatic_.ipAddrList_.front().address_, "192.168.1.10");
    EXPECT_EQ(parsed->ipStatic_.ipAddrList_.front().prefixlen_, 24);
    ASSERT_EQ(parsed->ipStatic_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(parsed->ipStatic_.netMaskList_.front().address_, "255.255.255.0");
    ASSERT_EQ(parsed->ipStatic_.routeList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(parsed->ipStatic_.routeList_.front().prefixlen_, 0);
}

HWTEST_F(EthernetConfigurationTest, MixedModeGenerateAndParseTest002, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(cfg, nullptr);
    cfg->mode_ = DHCP;
    cfg->modeIpv6_ = STATIC;
    INetAddr ipv6 = MakeTestAddr("2001:4860:4860::8888", INetAddr::IPV6);
    ipv6.prefixlen_ = 64;
    cfg->ipStatic_.ipAddrList_.push_back(ipv6);
    cfg->ipStatic_.netMaskList_.push_back(MakeTestAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6));
    INetAddr route = MakeTestAddr("::", INetAddr::IPV6);
    route.prefixlen_ = 0;
    cfg->ipStatic_.routeList_.push_back(route);
    cfg->ipStatic_.gatewayList_.push_back(MakeTestAddr("2001:4860:4860::1", INetAddr::IPV6));
    cfg->ipStatic_.ipAddrList_.push_back(MakeTestAddr("192.168.1.10", INetAddr::IPV4));

    std::string fileContent;
    ethernetConfiguration.GenCfgContent(IFACE, cfg, fileContent);
    EXPECT_NE(fileContent.find("BOOTPROTO=DHCP\n"), std::string::npos);
    EXPECT_NE(fileContent.find("BOOTPROTO_IPV6=STATIC\n"), std::string::npos);
    EXPECT_NE(fileContent.find("IPADDR=2001:4860:4860::8888\n"), std::string::npos);
    EXPECT_EQ(fileContent.find("192.168.1.10"), std::string::npos);

    std::string parsedIface;
    sptr<InterfaceConfiguration> parsed = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(parsed, nullptr);
    ethernetConfiguration.ParserFileConfig(fileContent, parsedIface, parsed);
    EXPECT_EQ(parsed->mode_, DHCP);
    EXPECT_EQ(parsed->modeIpv6_, STATIC);
    ASSERT_EQ(parsed->ipStatic_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(parsed->ipStatic_.ipAddrList_.front().address_, "2001:4860:4860::8888");
    EXPECT_EQ(parsed->ipStatic_.ipAddrList_.front().prefixlen_, 64);
    ASSERT_EQ(parsed->ipStatic_.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(parsed->ipStatic_.netMaskList_.front().address_, "ffff:ffff:ffff:ffff::");
}

HWTEST_F(EthernetConfigurationTest, NormalizeStaticConfigurationTest001, TestSize.Level1)
{
    StaticConfiguration src;
    INetAddr ipv4;
    ipv4.address_ = "192.168.1.10";
    src.ipAddrList_.push_back(ipv4);
    INetAddr mask4;
    mask4.address_ = "255.255.255.0";
    src.netMaskList_.push_back(mask4);
    INetAddr ipv6;
    ipv6.address_ = "2001:4860:4860::8888";
    src.ipAddrList_.push_back(ipv6);
    INetAddr mask6;
    mask6.address_ = "ffff:ffff:ffff:ffff::";
    src.netMaskList_.push_back(mask6);

    StaticConfiguration out;
    EthernetIpUtils::ModePair pair{STATIC, DHCP};
    EXPECT_TRUE(EthernetIpUtils::NormalizeStaticConfiguration(src, pair, out));
    ASSERT_EQ(out.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(out.ipAddrList_.front().address_, "192.168.1.10");
    EXPECT_EQ(out.ipAddrList_.front().prefixlen_, 24);
    ASSERT_EQ(out.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(out.netMaskList_.front().address_, "255.255.255.0");

    pair = {DHCP, STATIC};
    EXPECT_TRUE(EthernetIpUtils::NormalizeStaticConfiguration(src, pair, out));
    ASSERT_EQ(out.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(out.ipAddrList_.front().address_, "2001:4860:4860::8888");
    EXPECT_EQ(out.ipAddrList_.front().prefixlen_, 64);
    ASSERT_EQ(out.netMaskList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(out.netMaskList_.front().address_, "ffff:ffff:ffff:ffff::");
}

HWTEST_F(EthernetConfigurationTest, NormalizeStaticConfigurationTest002, TestSize.Level1)
{
    StaticConfiguration src;
    INetAddr ipv4;
    ipv4.address_ = "192.168.1.10";
    src.ipAddrList_.push_back(ipv4);

    StaticConfiguration out;
    EXPECT_FALSE(EthernetIpUtils::NormalizeStaticConfiguration(src, {STATIC, DHCP}, out));
    EXPECT_FALSE(EthernetIpUtils::NormalizeStaticConfiguration(src, {DHCP, STATIC}, out));

    INetAddr mask4;
    mask4.address_ = "255.255.255.0";
    src.netMaskList_.push_back(mask4);
    EXPECT_TRUE(EthernetIpUtils::NormalizeStaticConfiguration(src, {STATIC, STATIC}, out));
    EXPECT_TRUE(EthernetIpUtils::NormalizeStaticConfiguration(src, {STATIC, DHCP}, out));

    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(cfg, nullptr);
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = LAN_STATIC;
    EthernetIpUtils::ModePair pair{STATIC, STATIC};
    EXPECT_FALSE(EthernetIpUtils::ResolveAndValidateModePair(cfg, pair));
    cfg->mode_ = LAN_STATIC;
    cfg->modeIpv6_ = LAN_DHCP;
    EXPECT_FALSE(EthernetIpUtils::ResolveAndValidateModePair(cfg, pair));
    cfg->mode_ = STATIC;
    cfg->modeIpv6_ = static_cast<IPSetMode>(MODE_IPV6_INHERIT);
    EXPECT_TRUE(EthernetIpUtils::ResolveAndValidateModePair(cfg, pair));
    EXPECT_EQ(pair.v6, STATIC);
}

HWTEST_F(EthernetConfigurationTest, ParserIfaceIpAndRouteMultiMaskTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(cfg, nullptr);
    cfg->ipStatic_.ipAddrList_ = {
        MakeTestAddr("192.168.2.200", INetAddr::IPV4), MakeTestAddr("192.168.2.201", INetAddr::IPV4),
        MakeTestAddr("2001:db8::10", INetAddr::IPV6), MakeTestAddr("2001:db8:1::20", INetAddr::IPV6)
    };
    cfg->ipStatic_.netMaskList_ = {
        MakeTestAddr("255.255.255.0", INetAddr::IPV4), MakeTestAddr("255.255.255.128", INetAddr::IPV4),
        MakeTestAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6),
        MakeTestAddr("ffff:ffff:ffff:ffff:ffff::", INetAddr::IPV6)
    };
    INetAddr v4Route1;
    v4Route1.address_ = "10.1.1.0";
    INetAddr v4Route2;
    v4Route2.address_ = "10.1.2.0";
    cfg->ipStatic_.routeList_.push_back(v4Route1);
    cfg->ipStatic_.routeList_.push_back(v4Route2);

    ethernetConfiguration.ParserIfaceIpAndRoute(cfg, "255.255.255.128,255.255.255.0");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[0].netMask_, "255.255.255.0");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[0].prefixlen_, 24);
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[1].netMask_, "255.255.255.128");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[1].prefixlen_, 25);
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[2].netMask_, "ffff:ffff:ffff:ffff::");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[2].prefixlen_, 64);
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[3].netMask_, "ffff:ffff:ffff:ffff:ffff::");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[3].prefixlen_, 80);
    EXPECT_EQ(cfg->ipStatic_.routeList_[0].prefixlen_, 25);
    EXPECT_EQ(cfg->ipStatic_.routeList_[1].prefixlen_, 24);
}

HWTEST_F(EthernetConfigurationTest, ParseBootProtoIpv6FallbackTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    std::string parsedIface;
    sptr<InterfaceConfiguration> parsed = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(parsed, nullptr);
    std::string fileContent = "DEVICE=eth0\nBOOTPROTO=DHCP\nBOOTPROTO_IPV6=LAN_STATIC\n";
    ethernetConfiguration.ParserFileConfig(fileContent, parsedIface, parsed);
    EXPECT_EQ(parsedIface, "eth0");
    EXPECT_EQ(parsed->mode_, DHCP);
    EXPECT_EQ(parsed->modeIpv6_, DHCP);

    parsed = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(parsed, nullptr);
    fileContent = "DEVICE=eth0\nBOOTPROTO=STATIC\nBOOTPROTO_IPV6=UNKNOWN\n";
    ethernetConfiguration.ParserFileConfig(fileContent, parsedIface, parsed);
    EXPECT_EQ(parsed->mode_, STATIC);
    EXPECT_EQ(parsed->modeIpv6_, STATIC);

    parsed = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(parsed, nullptr);
    fileContent = "DEVICE=eth0\nBOOTPROTO=LAN_DHCP\nBOOTPROTO_IPV6=LAN_DHCP\n";
    ethernetConfiguration.ParserFileConfig(fileContent, parsedIface, parsed);
    EXPECT_EQ(parsed->mode_, LAN_DHCP);
    EXPECT_EQ(parsed->modeIpv6_, LAN_DHCP);
}

HWTEST_F(EthernetConfigurationTest, ConvertJsonModeIpv6Test001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    cJSON *json = MakeModeIpv6Json();
    sptr<InterfaceConfiguration> result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->mode_, STATIC);
    EXPECT_EQ(result->modeIpv6_, STATIC);
    EXPECT_EQ(result->ipStatic_.ipAddrList_.size(), static_cast<size_t>(2));
    cJSON_Delete(json);

    json = MakeModeIpv6Json();
    cJSON_AddNumberToObject(json, "modeIpv6", static_cast<int>(DHCP));
    result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->mode_, STATIC);
    EXPECT_EQ(result->modeIpv6_, DHCP);
    ASSERT_EQ(result->ipStatic_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipStatic_.ipAddrList_.front().address_, "192.168.1.10");
    cJSON_Delete(json);

    json = MakeModeIpv6Json();
    cJSON_AddNumberToObject(json, "modeIpv6", MODE_IPV6_INHERIT);
    result = ethernetConfiguration.ConvertJsonToConfiguration(json, false);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->modeIpv6_, STATIC);
    cJSON_Delete(json);

    json = MakeModeIpv6Json();
    cJSON_AddStringToObject(json, "modeIpv6", "DHCP");
    EXPECT_EQ(ethernetConfiguration.ConvertJsonToConfiguration(json, false), nullptr);
    cJSON_Delete(json);

    json = MakeModeIpv6Json();
    cJSON_AddNumberToObject(json, "modeIpv6", 99);
    EXPECT_EQ(ethernetConfiguration.ConvertJsonToConfiguration(json, false), nullptr);
    cJSON_Delete(json);

    json = MakeModeIpv6Json();
    cJSON_AddNumberToObject(json, "modeIpv6", static_cast<int>(STATIC));
    EXPECT_EQ(ethernetConfiguration.ConvertJsonToConfiguration(json, true), nullptr);
    cJSON_Delete(json);
}

HWTEST_F(EthernetConfigurationTest, ParserIfaceIpAndRouteIpv6MultiRouteTest001, TestSize.Level1)
{
    EthernetConfiguration ethernetConfiguration;
    sptr<InterfaceConfiguration> cfg = sptr<InterfaceConfiguration>::MakeSptr();
    ASSERT_NE(cfg, nullptr);
    cfg->ipStatic_.ipAddrList_ = {
        MakeTestAddr("2001:db8::10", INetAddr::IPV6), MakeTestAddr("2001:db8:1::20", INetAddr::IPV6)
    };
    cfg->ipStatic_.netMaskList_ = {
        MakeTestAddr("ffff:ffff:ffff:ffff::", INetAddr::IPV6),
        MakeTestAddr("ffff:ffff:ffff:ffff:ffff::", INetAddr::IPV6)
    };
    INetAddr v6Route1;
    v6Route1.address_ = "2001:db8:2::";
    INetAddr v6Route2;
    v6Route2.address_ = "2001:db8:3::";
    cfg->ipStatic_.routeList_.push_back(v6Route1);
    cfg->ipStatic_.routeList_.push_back(v6Route2);

    ethernetConfiguration.ParserIfaceIpAndRoute(cfg,
        "ffff:ffff:ffff:ffff::,ffff:ffff:ffff:ffff:ffff::");
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[0].prefixlen_, 64);
    EXPECT_EQ(cfg->ipStatic_.ipAddrList_[1].prefixlen_, 80);
    EXPECT_EQ(cfg->ipStatic_.routeList_[0].prefixlen_, 64);
    EXPECT_EQ(cfg->ipStatic_.routeList_[1].prefixlen_, 80);
}

} // namespace NetManagerStandard
} // namespace OHOS
