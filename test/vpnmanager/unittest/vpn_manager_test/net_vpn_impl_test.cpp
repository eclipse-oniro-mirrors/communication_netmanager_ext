/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#include <iterator>
#include <memory>

#include "route.h"
#include <gtest/gtest.h>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include "net_manager_constants.h"
#include "net_vpn_impl.h"

namespace OHOS {
namespace NetManagerStandard {

namespace {
using namespace testing::ext;
}

class NetVpnImplInstance : public NetVpnImpl {
public:
    NetVpnImplInstance(sptr<VpnConfig> config, const std::string &pkg, int32_t userId, std::vector<int32_t> &activeUserIds);
    int32_t SetUp(bool isInternalChannel = false) override;
    int32_t Destroy() override;
    bool IsInternalVpn() override;
};

class VpnConnStateCbTest : public IVpnConnStateCb {
public:
    VpnConnStateCbTest() = default;
    virtual ~VpnConnStateCbTest() = default;
    void OnVpnConnStateChanged(const VpnConnectState &state, const sptr<VpnState> &vpnState) override;
};

NetVpnImplInstance::NetVpnImplInstance(sptr<VpnConfig> config, const std::string &pkg, int32_t userId, std::vector<int32_t> &activeUserIds)
    : NetVpnImpl(config, pkg, userId, activeUserIds)
{
}

int32_t NetVpnImplInstance::SetUp(bool isInternalChannel)
{
    return 0;
}

int32_t NetVpnImplInstance::Destroy()
{
    return 0;
}

bool NetVpnImplInstance::IsInternalVpn()
{
    return false;
}

void VpnConnStateCbTest::OnVpnConnStateChanged(const VpnConnectState &state, const sptr<VpnState> &vpnState) {}

class NetVpnImplTest : public testing::Test {
public:
    static inline std::unique_ptr<NetVpnImplInstance> netVpnImpl_ = nullptr;
    static void SetUpTestSuite();
};

void NetVpnImplTest::SetUpTestSuite()
{
    sptr<VpnConfig> config = new VpnConfig();
    int32_t userId = 100;
    std::vector<int32_t> activeUserIds;
    netVpnImpl_ = std::make_unique<NetVpnImplInstance>(config, "pkg", userId, activeUserIds);
}

HWTEST_F(NetVpnImplTest, SetUp, TestSize.Level1)
{
    EXPECT_EQ(netVpnImpl_->SetUp(), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, Destroy, TestSize.Level1)
{
    EXPECT_EQ(netVpnImpl_->Destroy(), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, IsVpnConnecting, TestSize.Level1)
{
    EXPECT_EQ(netVpnImpl_->IsVpnConnecting(), false);
}

HWTEST_F(NetVpnImplTest, UpdateDnsFamilyCapability001, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    ASSERT_NE(netVpnImpl_->vpnConfig_, nullptr);
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = true;
    netVpnImpl_->vpnConfig_->isAcceptIPv6_ = true;
    sptr<NetLinkInfo> linkInfo = new (std::nothrow) NetLinkInfo();
    ASSERT_NE(linkInfo, nullptr);

    INetAddr ipv4Address;
    ipv4Address.address_ = "10.0.0.2";
    INetAddr ipv6Address;
    ipv6Address.address_ = "2001:db8::2";
    linkInfo->netAddrList_ = {ipv4Address, ipv6Address};
    Route ipv4Route;
    ipv4Route.destination_.address_ = "0.0.0.0";
    Route ipv6Route;
    ipv6Route.destination_.address_ = "::";
    linkInfo->routeList_ = {ipv4Route, ipv6Route};

    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_TRUE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_TRUE(netVpnImpl_->dnsIpv6Enable_);

    auto ipv6RouteIt = std::next(linkInfo->routeList_.begin());
    ipv6RouteIt->isExcludedRoute_ = true;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_TRUE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_FALSE(netVpnImpl_->dnsIpv6Enable_);

    ipv6RouteIt->isExcludedRoute_ = false;
    linkInfo->netAddrList_.erase(linkInfo->netAddrList_.begin());
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_TRUE(netVpnImpl_->dnsIpv6Enable_);

    netVpnImpl_->vpnConfig_->isAcceptIPv6_ = false;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv6Enable_);
}

HWTEST_F(NetVpnImplTest, UpdateDnsFamilyCapabilityMissingInputs, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    ASSERT_NE(netVpnImpl_->vpnConfig_, nullptr);
    netVpnImpl_->dnsIpv4Enable_ = true;
    netVpnImpl_->dnsIpv6Enable_ = true;
    netVpnImpl_->UpdateDnsFamilyCapability(nullptr);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_FALSE(netVpnImpl_->dnsIpv6Enable_);

    sptr<NetLinkInfo> linkInfo = new (std::nothrow) NetLinkInfo();
    ASSERT_NE(linkInfo, nullptr);
    netVpnImpl_->vpnConfig_ = nullptr;
    netVpnImpl_->dnsIpv4Enable_ = true;
    netVpnImpl_->dnsIpv6Enable_ = true;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_FALSE(netVpnImpl_->dnsIpv6Enable_);
}

HWTEST_F(NetVpnImplTest, UpdateDnsFamilyCapabilityRouteAndAcceptance, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    ASSERT_NE(netVpnImpl_->vpnConfig_, nullptr);
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = true;
    netVpnImpl_->vpnConfig_->isAcceptIPv6_ = true;
    sptr<NetLinkInfo> linkInfo = new (std::nothrow) NetLinkInfo();
    ASSERT_NE(linkInfo, nullptr);
    INetAddr ipv4Address;
    ipv4Address.address_ = "10.0.0.2";
    INetAddr ipv6Address;
    ipv6Address.address_ = "2001:db8::2";
    linkInfo->netAddrList_ = {ipv4Address, ipv6Address};

    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_TRUE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_TRUE(netVpnImpl_->dnsIpv6Enable_);

    Route ipv4Route;
    ipv4Route.destination_.address_ = "0.0.0.0";
    linkInfo->routeList_ = {ipv4Route};
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_TRUE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_FALSE(netVpnImpl_->dnsIpv6Enable_);

    linkInfo->routeList_.front().isExcludedRoute_ = true;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    linkInfo->routeList_.front().isExcludedRoute_ = false;
    linkInfo->routeList_.front().rtnType_ = RTN_UNREACHABLE;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    linkInfo->routeList_.front().rtnType_ = RTN_UNICAST;
    linkInfo->routeList_.front().destination_.address_ = "not-an-ip";
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);

    linkInfo->routeList_.front().destination_.address_ = "0.0.0.0";
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = false;
    netVpnImpl_->UpdateDnsFamilyCapability(linkInfo);
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
}

HWTEST_F(NetVpnImplTest, UpdateNetLinkInfoDnsFamilyCapability, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    ASSERT_NE(netVpnImpl_->vpnConfig_, nullptr);
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = true;
    netVpnImpl_->vpnConfig_->isAcceptIPv6_ = true;
    INetAddr ipv4Address;
    ipv4Address.address_ = "10.0.0.2";
    INetAddr ipv6Address;
    ipv6Address.address_ = "2001:db8::2";
    netVpnImpl_->vpnConfig_->addresses_ = {ipv4Address, ipv6Address};

    ASSERT_TRUE(netVpnImpl_->UpdateNetLinkInfo());
    EXPECT_TRUE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_TRUE(netVpnImpl_->dnsIpv6Enable_);

    netVpnImpl_->vpnConfig_->addresses_.erase(netVpnImpl_->vpnConfig_->addresses_.begin());
    ASSERT_TRUE(netVpnImpl_->UpdateNetLinkInfo());
    EXPECT_FALSE(netVpnImpl_->dnsIpv4Enable_);
    EXPECT_TRUE(netVpnImpl_->dnsIpv6Enable_);
}

HWTEST_F(NetVpnImplTest, RegisterConnectStateChangedCb001, TestSize.Level1)
{
    std::shared_ptr<VpnConnStateCbTest> callback = nullptr;
    VpnConnectState state = VpnConnectState::VPN_CONNECTED;
    netVpnImpl_->NotifyConnectState(state);
    EXPECT_EQ(netVpnImpl_->RegisterConnectStateChangedCb(callback), NETMANAGER_EXT_ERR_INTERNAL);
}

HWTEST_F(NetVpnImplTest, RegisterConnectStateChangedCb002, TestSize.Level1)
{
    std::shared_ptr<VpnConnStateCbTest> callback = std::make_shared<VpnConnStateCbTest>();
    VpnConnectState state = VpnConnectState::VPN_CONNECTED;
    netVpnImpl_->NotifyConnectState(state);
    EXPECT_EQ(netVpnImpl_->RegisterConnectStateChangedCb(callback), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, RegisterConnectStateChangedCb003, TestSize.Level1)
{
    uint32_t preUserId = netVpnImpl_->userId_;
    netVpnImpl_->userId_ = 0;
    std::shared_ptr<VpnConnStateCbTest> callback = std::make_shared<VpnConnStateCbTest>();
    VpnConnectState state = VpnConnectState::VPN_CONNECTED;
    netVpnImpl_->NotifyConnectState(state);
    netVpnImpl_->userId_ = preUserId;
    EXPECT_EQ(netVpnImpl_->RegisterConnectStateChangedCb(callback), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, RegisterConnectStateChangedCb004, TestSize.Level1)
{
    uint32_t preUserId = netVpnImpl_->userId_;
    netVpnImpl_->userId_ = 100;
    std::shared_ptr<VpnConnStateCbTest> callback = std::make_shared<VpnConnStateCbTest>();
    VpnConnectState state = VpnConnectState::VPN_CONNECTED;
    netVpnImpl_->NotifyConnectState(state);
    netVpnImpl_->userId_ = preUserId;
    EXPECT_EQ(netVpnImpl_->RegisterConnectStateChangedCb(callback), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, RegisterNetSupplier, TestSize.Level1)
{
    auto& netConnClientIns = NetConnClient::GetInstance();
    netVpnImpl_->netSupplierId_ = 1;
    EXPECT_EQ(netVpnImpl_->RegisterNetSupplier(netConnClientIns), false);
    netVpnImpl_->netSupplierId_ = 0;
    netVpnImpl_->vpnConfig_->isMetered_ = false;
    EXPECT_EQ(netVpnImpl_->RegisterNetSupplier(netConnClientIns), false);
}

HWTEST_F(NetVpnImplTest, UpdateNetSupplierInfo, TestSize.Level1)
{
    auto& netConnClientIns = NetConnClient::GetInstance();
    netVpnImpl_->netSupplierId_ = 0;
    netVpnImpl_->UnregisterNetSupplier(netConnClientIns);
    netVpnImpl_->netSupplierId_ = 1;
    netVpnImpl_->UnregisterNetSupplier(netConnClientIns);
    netVpnImpl_->netSupplierInfo_ = nullptr;
    EXPECT_EQ(netVpnImpl_->UpdateNetSupplierInfo(netConnClientIns, true), false);
    netVpnImpl_->netSupplierId_ = 0;
    EXPECT_EQ(netVpnImpl_->UpdateNetSupplierInfo(netConnClientIns, true), false);
    netVpnImpl_->netSupplierId_ = 1;
    netVpnImpl_->netSupplierInfo_ = new (std::nothrow) NetSupplierInfo();
    EXPECT_EQ(netVpnImpl_->UpdateNetSupplierInfo(netConnClientIns, true), true);
}

HWTEST_F(NetVpnImplTest, UpdateNetLinkInfo001, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = nullptr;
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), false);
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    Route route1, toute2;
    netVpnImpl_->vpnConfig_->routes_.push_back(route1);
    netVpnImpl_->vpnConfig_->routes_.push_back(toute2);
    std::string dnsServer1 = "192.168.1.0";
    std::string dnsServer2 = "192.168.2.0";
    netVpnImpl_->vpnConfig_->dnsAddresses_.push_back(dnsServer1);
    netVpnImpl_->vpnConfig_->dnsAddresses_.push_back(dnsServer2);
    std::string domain1 = "baidu.com";
    std::string domain2 = "changhong.com";
    netVpnImpl_->vpnConfig_->searchDomains_.push_back(domain1);
    netVpnImpl_->vpnConfig_->searchDomains_.push_back(domain2);
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), true);
}

HWTEST_F(NetVpnImplTest, UpdateNetLinkInfo002, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = nullptr;
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), false);
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = true;
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), true);
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = false;
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = true;
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), true);
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = false;
    netVpnImpl_->vpnConfig_->isAcceptIPv4_ = false;
    EXPECT_EQ(netVpnImpl_->UpdateNetLinkInfo(), true);
}

HWTEST_F(NetVpnImplTest, GenerateUidRangesByAcceptedApps, TestSize.Level1)
{
    std::set<int32_t> uids = {1, 2, 3};
    std::vector<int32_t> beginUids;
    std::vector<int32_t> endUids;
    netVpnImpl_->GenerateUidRangesByAcceptedApps(uids, beginUids, endUids);
    EXPECT_EQ(beginUids.empty(), false);
}

HWTEST_F(NetVpnImplTest, GenerateUidRangesByRefusedApps, TestSize.Level1)
{
    std::set<int32_t> uids = {1, 2, 3};
    std::vector<int32_t> beginUids;
    std::vector<int32_t> endUids;
    int32_t userId = 0;
    netVpnImpl_->GenerateUidRangesByRefusedApps(userId, uids, beginUids, endUids);
    EXPECT_EQ(beginUids.empty(), false);
}

HWTEST_F(NetVpnImplTest, GetAppsUids, TestSize.Level1)
{
    std::vector<std::string> applications = {"com.baidu.searchbox", "com.quark.browser"};
    int32_t userId = 0;
    std::set<int32_t> uids = netVpnImpl_->GetAppsUids(userId, applications);
    EXPECT_EQ(uids.empty(), true);
}

HWTEST_F(NetVpnImplTest, GenerateUidRanges, TestSize.Level1)
{
    std::vector<int32_t> beginUids;
    std::vector<int32_t> endUids;
    netVpnImpl_->userId_ = AppExecFwk::Constants::INVALID_USERID;
    netVpnImpl_->vpnConfig_->acceptedApplications_ = {"com.baidu.searchbox", "com.quark.browser"};
    int32_t userId = 0;
    netVpnImpl_->vpnConfig_->refusedApplications_ = {"com.qq.reader", "com.tencent.mm"};
    int32_t result = netVpnImpl_->GenerateUidRanges(*netVpnImpl_->vpnConfig_, userId, beginUids, endUids);
    EXPECT_EQ(result, NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(NetVpnImplTest, ResumeUids001, TestSize.Level1)
{
    int32_t result = netVpnImpl_->ResumeUids();
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_INTERNAL);
}

HWTEST_F(NetVpnImplTest, ResumeUids002, TestSize.Level1)
{
    netVpnImpl_->isVpnConnecting_ = true;
    int32_t result = netVpnImpl_->ResumeUids();
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_INTERNAL);
}

HWTEST_F(NetVpnImplTest, GenerateUidRangesByRefusedApps001, TestSize.Level1)
{
    std::set<int32_t> uids = {65535};
    std::vector<int32_t> beginUids;
    std::vector<int32_t> endUids;
    int32_t userId = 0;
    netVpnImpl_->GenerateUidRangesByRefusedApps(userId, uids, beginUids, endUids);
    EXPECT_EQ(beginUids.empty(), false);
}

HWTEST_F(NetVpnImplTest, ConvertVpnIpv4Address001, TestSize.Level1)
{
    std::string result = netVpnImpl_->ConvertVpnIpv4Address(0);
    EXPECT_EQ(result, "0.0.0.0");
}

HWTEST_F(NetVpnImplTest, IsGlobalVpn001, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = nullptr;
    EXPECT_EQ(netVpnImpl_->IsGlobalVpn(), false);

    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    netVpnImpl_->vpnConfig_->acceptedApplications_.push_back("testapp1");
    netVpnImpl_->vpnConfig_->acceptedApplications_.push_back("");
    netVpnImpl_->vpnConfig_->refusedApplications_.push_back("testapp2");
    netVpnImpl_->vpnConfig_->refusedApplications_.push_back("");
    EXPECT_EQ(netVpnImpl_->IsGlobalVpn(), false);
    
    netVpnImpl_->vpnConfig_->acceptedApplications_.clear();
    netVpnImpl_->vpnConfig_->refusedApplications_.clear();
    EXPECT_EQ(netVpnImpl_->IsGlobalVpn(), true);
}

HWTEST_F(NetVpnImplTest, GetVpnIfAddr001, TestSize.Level1)
{
    INetAddr addr;
    addr.address_ = "1.2.3.4";
    netVpnImpl_->vpnConfig_ = nullptr;
    EXPECT_EQ(netVpnImpl_->GetVpnIfAddr(), "");
    
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    netVpnImpl_->vpnConfig_->addresses_.clear();
    netVpnImpl_->vpnConfig_->addresses_.push_back(addr);
    EXPECT_EQ(netVpnImpl_->GetVpnIfAddr(), "1.2.3.4");
}

HWTEST_F(NetVpnImplTest, IsAppUidInWhiteList001, TestSize.Level1)
{
    int32_t callingUid = AppExecFwk::Constants::BASE_USER_RANGE + 1;
    netVpnImpl_->SetCallingUid(callingUid);
    netVpnImpl_->SetCallingPid(1000);
    netVpnImpl_->beginUids_.clear();
    netVpnImpl_->endUids_.clear();
    netVpnImpl_->beginUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE);
    netVpnImpl_->endUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE + 100);
    netVpnImpl_->beginUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE + 200);
    netVpnImpl_->endUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE + AppExecFwk::Constants::MAX_APP_UID);
    bool ret = netVpnImpl_->IsAppUidInWhiteList(callingUid, AppExecFwk::Constants::BASE_USER_RANGE + 300);
    EXPECT_TRUE(ret);
}

HWTEST_F(NetVpnImplTest, IsAppUidInWhiteList002, TestSize.Level1)
{
    int32_t callingUid = AppExecFwk::Constants::BASE_USER_RANGE + 1;
    netVpnImpl_->SetCallingUid(callingUid);
    netVpnImpl_->SetCallingPid(1000);
    netVpnImpl_->beginUids_.clear();
    netVpnImpl_->endUids_.clear();
    netVpnImpl_->beginUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE);
    netVpnImpl_->endUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE + 100);
    bool ret = netVpnImpl_->IsAppUidInWhiteList(callingUid, AppExecFwk::Constants::BASE_USER_RANGE + 300);
    EXPECT_FALSE(ret);
}

HWTEST_F(NetVpnImplTest, IsAppUidInWhiteList003, TestSize.Level1)
{
    int32_t callingUid = AppExecFwk::Constants::BASE_USER_RANGE + 1;
    netVpnImpl_->SetCallingUid(callingUid);
    netVpnImpl_->SetCallingPid(1000);
    netVpnImpl_->beginUids_.clear();
    netVpnImpl_->endUids_.clear();
    netVpnImpl_->beginUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE);
    netVpnImpl_->endUids_.push_back(AppExecFwk::Constants::BASE_USER_RANGE + 100);
    bool ret = netVpnImpl_->IsAppUidInWhiteList(callingUid + 1, AppExecFwk::Constants::BASE_USER_RANGE + 300);
    EXPECT_FALSE(ret);
}

HWTEST_F(NetVpnImplTest, NotifyConnectState001, TestSize.Level1)
{
    sptr<VpnConfig> config = new VpnConfig();
    int32_t userId = 100;
    std::vector<int32_t> activeUserIds;
    auto netVpnImplPtr = std::make_shared<NetVpnImplInstance>(config, "pkg", userId, activeUserIds);
    std::shared_ptr<VpnConnStateCbTest> callback = std::make_shared<VpnConnStateCbTest>();
    netVpnImplPtr->RegisterConnectStateChangedCb(callback);
    VpnConnectState state = VpnConnectState::VPN_CONNECTED;
    netVpnImplPtr->isInternalChannel_ = false;
    netVpnImplPtr->vpnConfig_ = nullptr;
    netVpnImplPtr->NotifyConnectState(state);
    EXPECT_FALSE(netVpnImplPtr->isInternalChannel_);
}
HWTEST_F(NetVpnImplTest, AdjustRouteInfo001, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    Route route;
    route.iface_ = "tun0";
    route.destination_.address_ = "192.168.1.100";
    route.destination_.prefixlen_ = 24;
    netVpnImpl_->AdjustRouteInfo(route);
    EXPECT_EQ(route.iface_, "tun0");
    EXPECT_EQ(route.destination_.address_, "192.168.1.0");
    EXPECT_EQ(route.destination_.prefixlen_, 24);
}

HWTEST_F(NetVpnImplTest, AdjustRouteInfo002, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    Route route;
    route.iface_ = "tun0";
    route.destination_.address_ = "192.168.1.100";
    route.destination_.prefixlen_ = 0;
    netVpnImpl_->AdjustRouteInfo(route);
    EXPECT_EQ(route.destination_.address_, "0.0.0.0");
    EXPECT_EQ(route.destination_.prefixlen_, 0);
}

HWTEST_F(NetVpnImplTest, AdjustRouteInfo003, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    Route route;
    route.iface_ = "tun0";
    route.destination_.address_ = "192.168.1.100";
    route.destination_.prefixlen_ = 32;
    netVpnImpl_->AdjustRouteInfo(route);
    EXPECT_EQ(route.destination_.address_, "192.168.1.100");
    EXPECT_EQ(route.destination_.prefixlen_, 32);
}

HWTEST_F(NetVpnImplTest, AdjustRouteInfo004, TestSize.Level1)
{
    netVpnImpl_->vpnConfig_ = new (std::nothrow) VpnConfig();
    Route route;
    route.iface_ = "tun0";
    route.destination_.address_ = "192.168.1.100";
    route.destination_.prefixlen_ = 33;
    netVpnImpl_->AdjustRouteInfo(route);
    EXPECT_EQ(route.destination_.address_, "192.168.1.100");
    EXPECT_EQ(route.destination_.prefixlen_, 32);
}
} // namespace NetManagerStandard
} // namespace OHOS
