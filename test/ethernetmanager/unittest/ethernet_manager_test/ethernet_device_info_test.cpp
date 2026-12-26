/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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
#include "ethernet_device_info.h"
#include "ethernet_iface_config.h"
#include "interface_configuration.h"

#include "netmgr_ext_log_wrapper.h"
#include "parcel.h"
#include "refbase.h"
 
#ifdef GTEST_API_
#define private public
#define protected public
#endif
 
namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;
}
 
class EthernetDeviceInfoTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};
 
void EthernetDeviceInfoTest::SetUpTestCase() {};
 
void EthernetDeviceInfoTest::TearDownTestCase() {};
 
void EthernetDeviceInfoTest::SetUp() {};
 
void EthernetDeviceInfoTest::TearDown() {};
 
HWTEST_F(EthernetDeviceInfoTest, MarshallingTest001, TestSize.Level1)
{
    EthernetDeviceInfo devInfo;
    Parcel parcel;
    EXPECT_TRUE(devInfo.Marshalling(parcel));
}
 
HWTEST_F(EthernetDeviceInfoTest, UnmarshallingTest001, TestSize.Level1)
{
    EthernetDeviceInfo devInfo;
    Parcel parcel;
    std::string testStr = "test";
    int32_t testInt32 = 0;
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteInt32(testInt32);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteInt32(testInt32);
    parcel.WriteString(testStr);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteInt32(testInt32);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteInt32(testInt32);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    EXPECT_EQ(devInfo.Unmarshalling(parcel), nullptr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteInt32(testInt32);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    parcel.WriteString(testStr);
    EXPECT_NE(devInfo.Unmarshalling(parcel), nullptr);
}

HWTEST_F(EthernetDeviceInfoTest, EthernetIfaceConfigParcelTest001, TestSize.Level1)
{
    EthernetIfaceConfig config;
    EXPECT_EQ(config.ipv4Info_.dhcpServerIP_.address_, "");
    EXPECT_EQ(config.ipv4Info_.dhcpServerIP_.family_, INetAddr::IPV4);
    EXPECT_EQ(config.ipv4Info_.dhcpServerIP_.port_, 0);
    EXPECT_EQ(config.ipv4Info_.leaseDuration_, 0);

    config.iface_ = "eth0";
    config.ipv4Info_.mode_ = STATIC;
    INetAddr ipv4;
    ipv4.address_ = "192.168.1.10";
    ipv4.type_ = INetAddr::IPV4;
    ipv4.family_ = INetAddr::IPV4;
    ipv4.prefixlen_ = 24;
    ipv4.netMask_ = "255.255.255.0";
    config.ipv4Info_.ipAddrList_.push_back(ipv4);
    config.ipv4Info_.netMaskList_.push_back(ipv4);
    config.ipv4Info_.dhcpServerIP_.address_ = "192.168.1.1";
    config.ipv4Info_.dhcpServerIP_.type_ = INetAddr::IPV4;
    config.ipv4Info_.dhcpServerIP_.family_ = INetAddr::IPV4;
    config.ipv4Info_.leaseDuration_ = 3600;
    config.ipv6Info_.mode_ = DHCP;
    INetAddr dhcpV6;
    dhcpV6.address_ = "2001:4860:4860::1";
    dhcpV6.type_ = INetAddr::IPV6;
    dhcpV6.family_ = INetAddr::IPV6;
    config.ipv6Info_.dhcpServerIP_ = dhcpV6;
    config.ipv6Info_.leaseDuration_ = -1;

    Parcel parcel;
    ASSERT_TRUE(config.Marshalling(parcel));
    sptr<EthernetIfaceConfig> result = EthernetIfaceConfig::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->iface_, "eth0");
    EXPECT_EQ(result->ipv4Info_.mode_, STATIC);
    ASSERT_EQ(result->ipv4Info_.ipAddrList_.size(), static_cast<size_t>(1));
    EXPECT_EQ(result->ipv4Info_.ipAddrList_.front().address_, "192.168.1.10");
    EXPECT_EQ(result->ipv4Info_.dhcpServerIP_.address_, "192.168.1.1");
    EXPECT_EQ(result->ipv4Info_.leaseDuration_, 3600);
    EXPECT_EQ(result->ipv6Info_.mode_, DHCP);
    EXPECT_EQ(result->ipv6Info_.dhcpServerIP_.address_, "2001:4860:4860::1");
    EXPECT_EQ(result->ipv6Info_.dhcpServerIP_.family_, INetAddr::IPV6);
    EXPECT_EQ(result->ipv6Info_.leaseDuration_, -1);
}

HWTEST_F(EthernetDeviceInfoTest, InterfaceConfigurationLegacyParcelTest001, TestSize.Level1)
{
    InterfaceConfiguration oldData;
    oldData.mode_ = STATIC;
    Parcel oldParcel;
    ASSERT_TRUE(oldParcel.WriteInt32(static_cast<int32_t>(STATIC)));
    ASSERT_TRUE(oldData.ipStatic_.Marshalling(oldParcel));
    ASSERT_TRUE(oldData.httpProxy_.Marshalling(oldParcel));
    sptr<InterfaceConfiguration> oldResult = InterfaceConfiguration::Unmarshalling(oldParcel);
    ASSERT_NE(oldResult, nullptr);
    EXPECT_EQ(oldResult->mode_, STATIC);
    EXPECT_EQ(oldResult->modeIpv6_, MODE_IPV6_INHERIT);

    InterfaceConfiguration newData;
    newData.mode_ = DHCP;
    newData.modeIpv6_ = STATIC;
    Parcel newParcel;
    ASSERT_TRUE(newData.Marshalling(newParcel));
    sptr<InterfaceConfiguration> newResult = InterfaceConfiguration::Unmarshalling(newParcel);
    ASSERT_NE(newResult, nullptr);
    EXPECT_EQ(newResult->mode_, DHCP);
    EXPECT_EQ(newResult->modeIpv6_, STATIC);
}

HWTEST_F(EthernetDeviceInfoTest, EthernetIfaceConfigParcelAbnormalTest001, TestSize.Level1)
{
    Parcel invalidMode;
    ASSERT_TRUE(invalidMode.WriteString("eth0"));
    ASSERT_TRUE(invalidMode.WriteInt32(static_cast<int32_t>(LAN_DHCP) + 1));
    for (int i = 0; i < 4; ++i) {
        ASSERT_TRUE(invalidMode.WriteUint32(0));
    }
    INetAddr dhcpServer;
    dhcpServer.address_ = "192.168.1.1";
    dhcpServer.type_ = INetAddr::IPV4;
    dhcpServer.family_ = INetAddr::IPV4;
    ASSERT_TRUE(dhcpServer.Marshalling(invalidMode));
    ASSERT_TRUE(invalidMode.WriteInt32(0));
    EXPECT_EQ(EthernetIfaceConfig::Unmarshalling(invalidMode), nullptr);

    Parcel overLimit;
    ASSERT_TRUE(overLimit.WriteString("eth0"));
    ASSERT_TRUE(overLimit.WriteInt32(static_cast<int32_t>(STATIC)));
    ASSERT_TRUE(overLimit.WriteUint32(9));
    EXPECT_EQ(EthernetIfaceConfig::Unmarshalling(overLimit), nullptr);

    Parcel empty;
    EXPECT_EQ(EthernetIfaceConfig::Unmarshalling(empty), nullptr);
    Parcel truncated;
    ASSERT_TRUE(truncated.WriteString("eth0"));
    EXPECT_EQ(EthernetIfaceConfig::Unmarshalling(truncated), nullptr);

    EthernetIfaceConfig config;
    config.iface_ = "eth0";
    config.ipv4Info_.mode_ = STATIC;
    for (int i = 0; i < 9; ++i) {
        INetAddr addr;
        addr.address_ = "10.0.0." + std::to_string(i + 1);
        addr.type_ = INetAddr::IPV4;
        addr.family_ = INetAddr::IPV4;
        config.ipv4Info_.ipAddrList_.push_back(addr);
    }
    for (int i = 0; i < 11; ++i) {
        INetAddr dns;
        dns.address_ = "8.8.8." + std::to_string(i + 1);
        dns.type_ = INetAddr::IPV4;
        dns.family_ = INetAddr::IPV4;
        config.ipv4Info_.dnsServers_.push_back(dns);
    }
    Parcel truncateWrite;
    ASSERT_TRUE(config.Marshalling(truncateWrite));
    sptr<EthernetIfaceConfig> result = EthernetIfaceConfig::Unmarshalling(truncateWrite);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->ipv4Info_.ipAddrList_.size(), static_cast<size_t>(8));
    EXPECT_EQ(result->ipv4Info_.dnsServers_.size(), static_cast<size_t>(10));
}
}
}
