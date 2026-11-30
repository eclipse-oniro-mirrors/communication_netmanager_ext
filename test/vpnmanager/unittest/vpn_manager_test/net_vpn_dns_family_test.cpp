/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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
#include <gmock/gmock.h>
#include <functional>
#include <iterator>

#ifdef GTEST_API_
#define private public
#define protected public
#endif
#include "net_vpn_impl.h"
#include "net_manager_center.h"
#include "net_manager_constants.h"
#include "netsys_controller.h"
#include "mock_i_network_conn_service.h"
#include "mock_i_net_conn_base_service.h"

namespace OHOS::NetManagerStandard {
namespace {
using namespace testing;
using namespace testing::ext;
constexpr uint16_t TEST_NET_ID = 60125;
constexpr uint32_t TEST_SUPPLIER_ID = 60125;
constexpr int32_t TEST_IPV4_PREFIX_LENGTH = 24;
constexpr int32_t TEST_IPV6_PREFIX_LENGTH = 64;
constexpr int32_t TEST_VPN_MTU = 1500;

class DnsFamilyControllerMock {
public:
    MOCK_METHOD(int32_t, SetDns, (uint16_t netId, bool ipv4, bool ipv6));
    MOCK_METHOD(int32_t, AddUids, (int32_t netId, const std::vector<int32_t> &begin,
        const std::vector<int32_t> &end, uint32_t priority));
    MOCK_METHOD(int32_t, DelUids, (int32_t netId, const std::vector<int32_t> &begin,
        const std::vector<int32_t> &end, uint32_t priority));
};

// Enabled only for this fixture, never for unrelated VPN tests.
DnsFamilyControllerMock *g_dnsControllerMock = nullptr;

class DnsFamilyVpn : public NetVpnImpl {
public:
    using NetVpnImpl::NetVpnImpl;
    bool IsInternalVpn() override { return false; }
    int32_t SetUp(bool internal = false) override { return NetVpnImpl::SetUp(internal); }
    int32_t Destroy() override { return NetVpnImpl::Destroy(); }
};

#ifdef SUPPORT_SYSVPN
class SystemAddressVpn : public DnsFamilyVpn {
public:
    SystemAddressVpn(const sptr<SysVpnConfig> &config, const std::string &pkg, int32_t userId,
        std::vector<int32_t> &activeUserIds)
        : DnsFamilyVpn(config, pkg, userId, activeUserIds), sysConfig_(config) {}

    bool IsSystemVpn() override { return true; }
    sptr<SysVpnConfig> GetSysVpnConfig() override { return sysConfig_; }

private:
    sptr<SysVpnConfig> sysConfig_;
};
#endif
} // namespace

// Linker wrapping keeps fault injection entirely in the test executable. The
// production SetUp and UpdateDnsFamilyCapability implementations are unchanged.
extern "C" int32_t RealSetDns(NetsysController *, uint16_t, bool, bool)
    __asm__("__real__ZN4OHOS18NetManagerStandard16NetsysController29SetNetworkDnsFamilyCapabilityEtbb");
extern "C" int32_t WrapSetDns(NetsysController *, uint16_t, bool, bool)
    __asm__("__wrap__ZN4OHOS18NetManagerStandard16NetsysController29SetNetworkDnsFamilyCapabilityEtbb");
extern "C" int32_t RealAddUids(NetsysController *, int32_t, const std::vector<int32_t> &,
    const std::vector<int32_t> &, uint32_t)
    __asm__("__real__ZN4OHOS18NetManagerStandard16NetsysController14NetworkAddUidsEi"
            "RKNSt3__h6vectorIiNS2_9allocatorIiEEEES8_j");
extern "C" int32_t WrapAddUids(NetsysController *, int32_t, const std::vector<int32_t> &,
    const std::vector<int32_t> &, uint32_t)
    __asm__("__wrap__ZN4OHOS18NetManagerStandard16NetsysController14NetworkAddUidsEi"
            "RKNSt3__h6vectorIiNS2_9allocatorIiEEEES8_j");
extern "C" int32_t RealDelUids(NetsysController *, int32_t, const std::vector<int32_t> &,
    const std::vector<int32_t> &, uint32_t)
    __asm__("__real__ZN4OHOS18NetManagerStandard16NetsysController14NetworkDelUidsEi"
            "RKNSt3__h6vectorIiNS2_9allocatorIiEEEES8_j");
extern "C" int32_t WrapDelUids(NetsysController *, int32_t, const std::vector<int32_t> &,
    const std::vector<int32_t> &, uint32_t)
    __asm__("__wrap__ZN4OHOS18NetManagerStandard16NetsysController14NetworkDelUidsEi"
            "RKNSt3__h6vectorIiNS2_9allocatorIiEEEES8_j");

int32_t WrapSetDns(NetsysController *controller, uint16_t netId, bool ipv4, bool ipv6)
{
    if (g_dnsControllerMock != nullptr) {
        return g_dnsControllerMock->SetDns(netId, ipv4, ipv6);
    }
    return RealSetDns(controller, netId, ipv4, ipv6);
}

int32_t WrapAddUids(NetsysController *controller, int32_t netId, const std::vector<int32_t> &begin,
    const std::vector<int32_t> &end, uint32_t priority)
{
    if (g_dnsControllerMock != nullptr) {
        return g_dnsControllerMock->AddUids(netId, begin, end, priority);
    }
    return RealAddUids(controller, netId, begin, end, priority);
}

int32_t WrapDelUids(NetsysController *controller, int32_t netId, const std::vector<int32_t> &begin,
    const std::vector<int32_t> &end, uint32_t priority)
{
    if (g_dnsControllerMock != nullptr) {
        return g_dnsControllerMock->DelUids(netId, begin, end, priority);
    }
    return RealDelUids(controller, netId, begin, end, priority);
}

class NetVpnDnsFamilyTest : public testing::Test {
public:
    void SetUp() override
    {
        config = new VpnConfig();
        config->isAcceptIPv4_ = true;
        config->isAcceptIPv6_ = true;
        vpn = std::make_unique<DnsFamilyVpn>(config, "dns-family-test", 0, activeUsers);
        savedConn = NetConnClient::GetInstance().NetConnService_;
        savedBase = NetManagerCenter::GetInstance().connService_;
        conn = new StrictMock<MockINetConnService>();
        base = new StrictMock<MockNetConnBaseService>();
        NetConnClient::GetInstance().NetConnService_ = conn;
        NetManagerCenter::GetInstance().connService_ = base;
        g_dnsControllerMock = &controller;
    }

    void TearDown() override
    {
        g_dnsControllerMock = nullptr;
        NetConnClient::GetInstance().NetConnService_ = savedConn;
        NetManagerCenter::GetInstance().connService_ = savedBase;
    }

    sptr<NetLinkInfo> MakeLink(bool address4, bool address6, bool route4, bool route6)
    {
        sptr<NetLinkInfo> link = new NetLinkInfo();
        for (const auto &address : {address4 ? "10.0.0.2" : "invalid-v4", address6 ? "2001:db8::2" : "invalid-v6"}) {
            INetAddr item;
            item.address_ = address;
            link->netAddrList_.push_back(item);
        }
        for (const auto &destination : {route4 ? "0.0.0.0" : "invalid-v4", route6 ? "::" : "invalid-v6"}) {
            Route route;
            route.destination_.address_ = destination;
            route.rtnType_ = RTN_UNICAST;
            link->routeList_.push_back(route);
        }
        return link;
    }

    sptr<VpnConfig> MakeValidIpv4Config(const std::string &address = "10.0.0.2")
    {
        sptr<VpnConfig> result = new VpnConfig();
        result->isAcceptIPv4_ = true;
        result->isAcceptIPv6_ = false;
        result->mtu_ = TEST_VPN_MTU;
        INetAddr item;
        item.address_ = address;
        item.prefixlen_ = TEST_IPV4_PREFIX_LENGTH;
        item.family_ = INetAddr::IpType::IPV4;
        item.type_ = INetAddr::IpType::IPV4;
        result->addresses_.push_back(item);
        return result;
    }

    sptr<VpnConfig> MakeValidIpv6Config(const sptr<VpnConfig> &oldConfig)
    {
        sptr<VpnConfig> update = new VpnConfig(*oldConfig);
        update->isAcceptIPv4_ = false;
        update->isAcceptIPv6_ = true;
        update->addresses_.clear();
        INetAddr address;
        address.address_ = "2001:db8::2";
        address.prefixlen_ = TEST_IPV6_PREFIX_LENGTH;
        address.family_ = INetAddr::IpType::IPV6;
        address.type_ = INetAddr::IpType::IPV6;
        update->addresses_.push_back(address);
        return update;
    }

    std::unique_ptr<DnsFamilyVpn> MakeUpdateTarget(const sptr<VpnConfig> &oldConfig,
        int32_t userId = 100, uint32_t priority = 53)
    {
        auto target = std::make_unique<DnsFamilyVpn>(oldConfig, "update-branch-test", userId, activeUsers);
        target->isVpnConnecting_ = true;
        target->netId_ = TEST_NET_ID;
        target->netSupplierId_ = TEST_SUPPLIER_ID;
        target->priorityId_ = priority;
        EXPECT_EQ(target->BuildUidRanges(*oldConfig, target->beginUids_, target->endUids_), NETMANAGER_SUCCESS);
        return target;
    }

    void ExpectSetUpPrerequisites()
    {
        constexpr size_t supplierIdOutputIndex = 3;
        constexpr size_t networkIdsOutputIndex = 1;
        EXPECT_CALL(*conn, RegisterNetSupplier(BEARER_VPN, _, _, _))
            .WillOnce(DoAll(SetArgReferee<supplierIdOutputIndex>(TEST_SUPPLIER_ID),
                Return(NETMANAGER_SUCCESS)));
        EXPECT_CALL(*conn, UpdateNetSupplierInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));
        EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));
        EXPECT_CALL(*conn, GetNetIdByIdentifier(_, _))
            .WillOnce(DoAll(SetArgReferee<networkIdsOutputIndex>(std::list<int32_t>{TEST_NET_ID}),
                Return(NETMANAGER_SUCCESS)));
    }

    std::vector<int32_t> activeUsers;
    sptr<VpnConfig> config;
    std::unique_ptr<DnsFamilyVpn> vpn;
    StrictMock<DnsFamilyControllerMock> controller;
    sptr<StrictMock<MockINetConnService>> conn;
    sptr<StrictMock<MockNetConnBaseService>> base;
    sptr<INetConnService> savedConn;
    sptr<NetConnBaseService> savedBase;
};

HWTEST_F(NetVpnDnsFamilyTest, AcceptanceAddressRouteMatrix, TestSize.Level1)
{
    // All 64 combinations: acceptance, usable address and usable route for each family.
    for (uint32_t bits = 0; bits < 64; ++bits) {
        SCOPED_TRACE(bits);
        config->isAcceptIPv4_ = (bits & 1) != 0;
        config->isAcceptIPv6_ = (bits & 2) != 0;
        auto link = MakeLink(bits & 4, bits & 8, bits & 16, bits & 32);
        vpn->dnsIpv4Enable_ = true;
        vpn->dnsIpv6Enable_ = true;
        vpn->UpdateDnsFamilyCapability(link);
        EXPECT_EQ(vpn->dnsIpv4Enable_, (bits & 21) == 21);
        EXPECT_EQ(vpn->dnsIpv6Enable_, (bits & 42) == 42);
    }
}

HWTEST_F(NetVpnDnsFamilyTest, InitialIpv4CapabilityEnabled, TestSize.Level1)
{
    EXPECT_TRUE(vpn->dnsIpv4Enable_);
    EXPECT_FALSE(vpn->dnsIpv6Enable_);
}

HWTEST_F(NetVpnDnsFamilyTest, EmptyRoutesUseDefaultProxy, TestSize.Level1)
{
    for (uint32_t bits = 0; bits < 16; ++bits) {
        SCOPED_TRACE(bits);
        config->isAcceptIPv4_ = (bits & 1) != 0;
        config->isAcceptIPv6_ = (bits & 2) != 0;
        auto link = MakeLink(bits & 4, bits & 8, false, false);
        link->routeList_.clear();
        vpn->UpdateDnsFamilyCapability(link);
        EXPECT_EQ(vpn->dnsIpv4Enable_, (bits & 5) == 5);
        EXPECT_EQ(vpn->dnsIpv6Enable_, (bits & 10) == 10);
    }
}

HWTEST_F(NetVpnDnsFamilyTest, ExcludedAndNonUnicastRoutes, TestSize.Level1)
{
    for (bool excluded : {false, true}) {
        for (int32_t type : {RTN_UNICAST, RTN_UNREACHABLE, RTN_THROW}) {
            SCOPED_TRACE(type);
            SCOPED_TRACE(excluded);
            auto link = MakeLink(true, true, true, true);
            for (auto &route : link->routeList_) {
                route.isExcludedRoute_ = excluded;
                route.rtnType_ = type;
            }
            vpn->UpdateDnsFamilyCapability(link);
            EXPECT_EQ(vpn->dnsIpv4Enable_, !excluded && type == RTN_UNICAST);
            EXPECT_EQ(vpn->dnsIpv6Enable_, !excluded && type == RTN_UNICAST);
        }
    }
}

HWTEST_F(NetVpnDnsFamilyTest, MissingInputsClearPreviousCapability, TestSize.Level1)
{
    auto link = MakeLink(true, true, true, true);
    vpn->UpdateDnsFamilyCapability(link);
    ASSERT_TRUE(vpn->dnsIpv4Enable_);
    ASSERT_TRUE(vpn->dnsIpv6Enable_);
    vpn->UpdateDnsFamilyCapability(nullptr);
    EXPECT_FALSE(vpn->dnsIpv4Enable_);
    EXPECT_FALSE(vpn->dnsIpv6Enable_);
    vpn->UpdateDnsFamilyCapability(link);
    vpn->vpnConfig_ = nullptr;
    vpn->UpdateDnsFamilyCapability(link);
    EXPECT_FALSE(vpn->dnsIpv4Enable_);
    EXPECT_FALSE(vpn->dnsIpv6Enable_);
    vpn->vpnConfig_ = config;
    vpn->UpdateDnsFamilyCapability(new NetLinkInfo());
    EXPECT_FALSE(vpn->dnsIpv4Enable_);
    EXPECT_FALSE(vpn->dnsIpv6Enable_);
}

HWTEST_F(NetVpnDnsFamilyTest, SetUpDnsFailureContinuesUidInstallation, TestSize.Level1)
{
    auto link = MakeLink(true, true, true, true);
    config->addresses_.assign(link->netAddrList_.begin(), link->netAddrList_.end());
    ExpectSetUpPrerequisites();
    InSequence sequence;
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, true)).WillOnce(Return(-ENOENT));
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_EQ(vpn->SetUp(), NETMANAGER_EXT_SUCCESS);
    EXPECT_TRUE(vpn->IsVpnConnecting());
}

HWTEST_F(NetVpnDnsFamilyTest, SetUpDnsFailureDoesNotIgnoreUidFailure, TestSize.Level1)
{
    auto link = MakeLink(true, true, true, true);
    config->addresses_.assign(link->netAddrList_.begin(), link->netAddrList_.end());
    ExpectSetUpPrerequisites();
    InSequence sequence;
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, true)).WillOnce(Return(-ENOENT));
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, _)).WillOnce(Return(-EINVAL));
    EXPECT_EQ(vpn->SetUp(), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_FALSE(vpn->IsVpnConnecting());
}

HWTEST_F(NetVpnDnsFamilyTest, SetUpDnsSuccessPrecedesUidInstallation, TestSize.Level1)
{
    auto link = MakeLink(true, true, true, true);
    config->addresses_.assign(link->netAddrList_.begin(), link->netAddrList_.end());
    ExpectSetUpPrerequisites();
    InSequence sequence;
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, true)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_EQ(vpn->SetUp(), NETMANAGER_EXT_SUCCESS);
    EXPECT_TRUE(vpn->IsVpnConnecting());
}

HWTEST_F(NetVpnDnsFamilyTest, SetUpIpv4OnlyDoesNotEnableAaaa, TestSize.Level1)
{
    auto link = MakeLink(true, false, true, false);
    config->addresses_.assign(link->netAddrList_.begin(), link->netAddrList_.end());
    ExpectSetUpPrerequisites();
    InSequence sequence;
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_EQ(vpn->SetUp(), NETMANAGER_EXT_SUCCESS);
    EXPECT_FALSE(vpn->dnsIpv6Enable_);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigSuccessKeepsIdentityAndCommitsConfig, TestSize.Level1)
{
    constexpr int32_t userId = 100;
    constexpr uint32_t priority = 23;
    std::vector<int32_t> users;
    sptr<VpnConfig> oldConfig = new VpnConfig();
    oldConfig->isAcceptIPv4_ = true;
    oldConfig->mtu_ = 1500;
    INetAddr oldAddress;
    oldAddress.address_ = "10.0.0.2";
    oldAddress.prefixlen_ = 24;
    oldConfig->addresses_.push_back(oldAddress);
    auto target = std::make_unique<DnsFamilyVpn>(oldConfig, "update-test", userId, users);
    target->isVpnConnecting_ = true;
    target->netId_ = TEST_NET_ID;
    target->netSupplierId_ = TEST_SUPPLIER_ID;
    target->priorityId_ = priority;
    ASSERT_EQ(target->BuildUidRanges(*oldConfig, target->beginUids_, target->endUids_), NETMANAGER_SUCCESS);

    sptr<VpnConfig> newConfig = new VpnConfig(*oldConfig);
    newConfig->addresses_.front().address_ = "10.0.0.3";
    newConfig->dnsAddresses_ = {"1.1.1.1"};
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID,
        Truly([](const sptr<NetLinkInfo> &link) {
            return link != nullptr && !link->netAddrList_.empty() &&
                link->netAddrList_.front().address_ == "10.0.0.3" &&
                !link->dnsList_.empty() && link->dnsList_.front().family_ == INetAddr::IPV4;
        }))).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(NETMANAGER_SUCCESS));

    EXPECT_EQ(target->UpdateVpnConfig(newConfig), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(target->vpnConfig_, newConfig);
    EXPECT_EQ(target->netId_, TEST_NET_ID);
    EXPECT_EQ(target->netSupplierId_, TEST_SUPPLIER_ID);
    EXPECT_EQ(target->priorityId_, priority);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigReplacesOverlappingUidRangeRules, TestSize.Level1)
{
    constexpr int32_t userId = 100;
    constexpr uint32_t priority = 29;
    constexpr int32_t rangeStart = userId * AppExecFwk::Constants::BASE_USER_RANGE;
    constexpr int32_t rangeEnd = rangeStart + AppExecFwk::Constants::MAX_APP_UID;
    constexpr int32_t oldRangeEnd = rangeStart + 100;
    std::vector<int32_t> users;
    sptr<VpnConfig> oldConfig = new VpnConfig();
    oldConfig->isAcceptIPv4_ = true;
    oldConfig->mtu_ = 1500;
    INetAddr address;
    address.address_ = "10.0.0.2";
    address.prefixlen_ = 24;
    oldConfig->addresses_.push_back(address);
    auto target = std::make_unique<DnsFamilyVpn>(oldConfig, "uid-rule-update-test", userId, users);
    target->isVpnConnecting_ = true;
    target->netId_ = TEST_NET_ID;
    target->netSupplierId_ = TEST_SUPPLIER_ID;
    target->priorityId_ = priority;
    target->beginUids_ = {rangeStart};
    target->endUids_ = {oldRangeEnd};

    sptr<VpnConfig> newConfig = new VpnConfig(*oldConfig);
    InSequence sequence;
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, ElementsAre(rangeStart), ElementsAre(rangeEnd), priority))
        .WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, DelUids(TEST_NET_ID, ElementsAre(rangeStart), ElementsAre(oldRangeEnd), priority))
        .WillOnce(Return(NETMANAGER_SUCCESS));

    EXPECT_EQ(target->UpdateVpnConfig(newConfig), NETMANAGER_EXT_SUCCESS);
    EXPECT_THAT(target->beginUids_, ElementsAre(rangeStart));
    EXPECT_THAT(target->endUids_, ElementsAre(rangeEnd));
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigAddUidFailureRollsBackOnlyAttemptedStep, TestSize.Level1)
{
    constexpr int32_t userId = 100;
    constexpr uint32_t priority = 37;
    std::vector<int32_t> users;
    sptr<VpnConfig> oldConfig = new VpnConfig();
    oldConfig->isAcceptIPv4_ = true;
    oldConfig->mtu_ = 1500;
    INetAddr address;
    address.address_ = "10.0.0.2";
    address.prefixlen_ = 24;
    oldConfig->addresses_.push_back(address);
    auto target = std::make_unique<DnsFamilyVpn>(oldConfig, "rollback-test", userId, users);
    target->isVpnConnecting_ = true;
    target->netId_ = TEST_NET_ID;
    target->netSupplierId_ = TEST_SUPPLIER_ID;
    target->priorityId_ = priority;
    target->beginUids_.clear();
    target->endUids_.clear();

    sptr<VpnConfig> newConfig = new VpnConfig(*oldConfig);
    InSequence sequence;
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(-EINVAL));
    EXPECT_CALL(controller, DelUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(NETMANAGER_SUCCESS));

    EXPECT_EQ(target->UpdateVpnConfig(newConfig), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_EQ(target->vpnConfig_, oldConfig);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigAddUidFailureReportsRollbackCleanupFailure, TestSize.Level1)
{
    constexpr uint32_t priority = 39;
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig, 100, priority);
    target->beginUids_.clear();
    target->endUids_.clear();
    sptr<VpnConfig> update = new VpnConfig(*oldConfig);

    InSequence sequence;
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(-EINVAL));
    EXPECT_CALL(controller, DelUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(-EIO));

    EXPECT_EQ(target->UpdateVpnConfig(update), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_EQ(target->vpnConfig_, oldConfig);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigDeleteUidFailureRestoresExternalState, TestSize.Level1)
{
    constexpr int32_t userId = 100;
    constexpr uint32_t priority = 41;
    std::vector<int32_t> users;
    sptr<VpnConfig> oldConfig = new VpnConfig();
    oldConfig->isAcceptIPv4_ = true;
    oldConfig->mtu_ = 1500;
    INetAddr address;
    address.address_ = "10.0.0.2";
    address.prefixlen_ = 24;
    oldConfig->addresses_.push_back(address);
    auto target = std::make_unique<DnsFamilyVpn>(oldConfig, "delete-rollback-test", userId, users);
    target->isVpnConnecting_ = true;
    target->netId_ = TEST_NET_ID;
    target->netSupplierId_ = TEST_SUPPLIER_ID;
    target->priorityId_ = priority;
    ASSERT_EQ(target->BuildUidRanges(*oldConfig, target->beginUids_, target->endUids_), NETMANAGER_SUCCESS);

    sptr<VpnConfig> newConfig = new VpnConfig(*oldConfig);
    newConfig->acceptedApplications_ = {"not.installed.application"};
    InSequence sequence;
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, DelUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(-EINVAL));
    EXPECT_CALL(controller, AddUids(TEST_NET_ID, _, _, priority)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));

    EXPECT_EQ(target->UpdateVpnConfig(newConfig), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_EQ(target->vpnConfig_, oldConfig);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigRejectsInvalidStateAndImmutableFields, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);
    EXPECT_EQ(target->UpdateVpnConfig(nullptr), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
    target->isVpnConnecting_ = false;
    EXPECT_EQ(target->UpdateVpnConfig(new VpnConfig(*oldConfig)), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
    target->isVpnConnecting_ = true;

    std::vector<std::function<void(VpnConfig &)>> invalidMutations = {
        [](VpnConfig &value) { value.addresses_.clear(); },
        [](VpnConfig &value) { value.isAcceptIPv4_ = false; },
        [](VpnConfig &value) { value.mtu_ = 575; },
        [](VpnConfig &value) { value.mtu_ = 1501; },
        [](VpnConfig &value) { value.vpnId_ = "another-vpn"; },
        [](VpnConfig &value) { value.isLegacy_ = !value.isLegacy_; },
        [](VpnConfig &value) { value.isMetered_ = !value.isMetered_; },
        [](VpnConfig &value) { value.isBlocking_ = !value.isBlocking_; },
        [](VpnConfig &value) { value.isLocalNetworkRouted_ = !value.isLocalNetworkRouted_; },
        [](VpnConfig &value) {
            value.acceptedApplications_ = {"trusted.app"};
            value.refusedApplications_ = {"blocked.app"};
        },
    };
    for (const auto &mutate : invalidMutations) {
        sptr<VpnConfig> update = new VpnConfig(*oldConfig);
        mutate(*update);
        EXPECT_EQ(target->UpdateVpnConfig(update), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
    }
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigRejectsInvalidAddressRouteDnsAndNames, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);
    std::vector<std::function<void(VpnConfig &)>> invalidMutations = {
        [](VpnConfig &value) { value.addresses_[0].address_ = "invalid-address"; },
        [](VpnConfig &value) { value.addresses_[0].prefixlen_ = 0; },
        [](VpnConfig &value) { value.addresses_[0].prefixlen_ = 33; },
        [](VpnConfig &value) { value.addresses_[0].family_ = INetAddr::IpType::IPV6; },
        [](VpnConfig &value) {
            Route route;
            route.destination_.address_ = "invalid-route";
            value.routes_ = {route};
        },
        [](VpnConfig &value) {
            Route route;
            route.destination_.address_ = "0.0.0.0";
            route.destination_.prefixlen_ = 0;
            route.iface_ = "another-iface";
            value.routes_ = {route};
        },
        [](VpnConfig &value) {
            Route route;
            route.destination_.address_ = "0.0.0.0";
            route.destination_.prefixlen_ = 33;
            value.routes_ = {route};
        },
        [](VpnConfig &value) {
            Route route;
            route.destination_.address_ = "0.0.0.0";
            route.gateway_.address_ = "invalid-gateway";
            value.routes_ = {route};
        },
        [](VpnConfig &value) { value.dnsAddresses_ = {"invalid-dns"}; },
        [](VpnConfig &value) { value.dnsAddresses_ = {"2001:4860:4860::8888"}; },
        [](VpnConfig &value) { value.searchDomains_ = {""}; },
        [](VpnConfig &value) { value.searchDomains_ = {"example .com"}; },
        [](VpnConfig &value) { value.acceptedApplications_ = {"bad app"}; },
        [](VpnConfig &value) { value.refusedApplications_ = {""}; },
    };
    for (const auto &mutate : invalidMutations) {
        sptr<VpnConfig> update = new VpnConfig(*oldConfig);
        mutate(*update);
        EXPECT_EQ(target->UpdateVpnConfig(update), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
    }
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigValidatesIpv6AddressBranches, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);

    auto invalidIpv6Prefix = MakeValidIpv6Config(oldConfig);
    invalidIpv6Prefix->addresses_.front().prefixlen_ = 129;
    EXPECT_EQ(target->UpdateVpnConfig(invalidIpv6Prefix), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto missingIpv4Address = MakeValidIpv6Config(oldConfig);
    missingIpv4Address->isAcceptIPv4_ = true;
    EXPECT_EQ(target->UpdateVpnConfig(missingIpv4Address), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto missingIpv6Address = sptr<VpnConfig>::MakeSptr(*oldConfig);
    missingIpv6Address->isAcceptIPv6_ = true;
    EXPECT_EQ(target->UpdateVpnConfig(missingIpv6Address), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigValidatesIpv4RouteAndGatewayBranches, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);

    auto validIpv4Route = sptr<VpnConfig>::MakeSptr(*oldConfig);
    Route ipv4Route;
    ipv4Route.destination_.address_ = "0.0.0.0";
    ipv4Route.destination_.prefixlen_ = 0;
    validIpv4Route->routes_ = {ipv4Route};
    validIpv4Route->searchDomains_ = {"invalid domain"};
    EXPECT_EQ(target->UpdateVpnConfig(validIpv4Route), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto validIpv4Gateway = sptr<VpnConfig>::MakeSptr(*validIpv4Route);
    validIpv4Gateway->routes_.front().gateway_.address_ = "10.0.0.1";
    EXPECT_EQ(target->UpdateVpnConfig(validIpv4Gateway), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigValidatesIpv6RouteAndGatewayBranches, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);

    auto validIpv6Gateway = MakeValidIpv6Config(oldConfig);
    Route ipv6Route;
    ipv6Route.destination_.address_ = "::";
    ipv6Route.destination_.prefixlen_ = 0;
    ipv6Route.destination_.family_ = INetAddr::IpType::IPV6;
    ipv6Route.gateway_.address_ = "fe80::1";
    ipv6Route.gateway_.family_ = INetAddr::IpType::IPV6;
    validIpv6Gateway->routes_ = {ipv6Route};
    validIpv6Gateway->searchDomains_ = {"invalid domain"};
    EXPECT_EQ(target->UpdateVpnConfig(validIpv6Gateway), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto invalidIpv6RoutePrefix = MakeValidIpv6Config(oldConfig);
    ipv6Route.destination_.prefixlen_ = 129;
    invalidIpv6RoutePrefix->routes_ = {ipv6Route};
    EXPECT_EQ(target->UpdateVpnConfig(invalidIpv6RoutePrefix), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto mismatchedIpv6RouteFamily = MakeValidIpv6Config(oldConfig);
    ipv6Route.destination_.prefixlen_ = TEST_IPV6_PREFIX_LENGTH;
    ipv6Route.destination_.family_ = INetAddr::IpType::IPV4;
    mismatchedIpv6RouteFamily->routes_ = {ipv6Route};
    EXPECT_EQ(target->UpdateVpnConfig(mismatchedIpv6RouteFamily), NETMANAGER_EXT_ERR_INVALID_PARAMETER);

    auto mismatchedIpv6GatewayFamily = MakeValidIpv6Config(oldConfig);
    ipv6Route.destination_.family_ = INetAddr::IpType::IPV6;
    ipv6Route.gateway_.family_ = INetAddr::IpType::IPV4;
    mismatchedIpv6GatewayFamily->routes_ = {ipv6Route};
    EXPECT_EQ(target->UpdateVpnConfig(mismatchedIpv6GatewayFamily), NETMANAGER_EXT_ERR_INVALID_PARAMETER);
}

HWTEST_F(NetVpnDnsFamilyTest, BuildNetLinkInfoCarriesDynamicUpdateFields, TestSize.Level1)
{
    auto value = MakeValidIpv4Config();
    value->isAcceptIPv6_ = true;
    INetAddr ipv6;
    ipv6.address_ = "2001:db8::2";
    ipv6.prefixlen_ = TEST_IPV6_PREFIX_LENGTH;
    ipv6.family_ = INetAddr::IpType::IPV6;
    ipv6.type_ = INetAddr::IpType::IPV6;
    value->addresses_.push_back(ipv6);
    Route ipv4Route;
    ipv4Route.destination_.address_ = "0.0.0.0";
    ipv4Route.destination_.prefixlen_ = 0;
    ipv4Route.rtnType_ = RTN_UNICAST;
    Route ipv6Route;
    ipv6Route.destination_.address_ = "2001:db8:1::";
    ipv6Route.destination_.prefixlen_ = TEST_IPV6_PREFIX_LENGTH;
    ipv6Route.destination_.family_ = INetAddr::IpType::IPV6;
    ipv6Route.rtnType_ = RTN_UNICAST;
    ipv6Route.isExcludedRoute_ = true;
    value->routes_ = {ipv4Route, ipv6Route};
    value->dnsAddresses_ = {"1.1.1.1", "2001:4860:4860::8888"};
    value->searchDomains_ = {"example.com", "corp.example"};
    value->mtu_ = 1400;
    auto target = MakeUpdateTarget(value);
    sptr<NetLinkInfo> link;
    bool ipv4Enabled = false;
    bool ipv6Enabled = true;

    ASSERT_EQ(target->BuildNetLinkInfo(*value, link, ipv4Enabled, ipv6Enabled, false, true),
        NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(link, nullptr);
    EXPECT_EQ(link->netAddrList_.size(), 2u);
    EXPECT_EQ(link->routeList_.size(), 2u);
    EXPECT_TRUE(std::next(link->routeList_.begin())->isExcludedRoute_);
    EXPECT_EQ(link->dnsList_.size(), 2u);
    EXPECT_EQ(link->dnsList_.front().family_, INetAddr::IpType::IPV4);
    EXPECT_EQ(link->dnsList_.back().family_, INetAddr::IpType::IPV6);
    EXPECT_EQ(link->domain_, "example.com corp.example");
    EXPECT_EQ(link->mtu_, 1400);
    EXPECT_TRUE(ipv4Enabled);
    EXPECT_FALSE(ipv6Enabled);
}

HWTEST_F(NetVpnDnsFamilyTest, BuildNetLinkInfoDefaultRoutesAndInvalidDns, TestSize.Level1)
{
    auto value = MakeValidIpv4Config();
    value->isAcceptIPv6_ = true;
    INetAddr ipv6;
    ipv6.address_ = "2001:db8::2";
    ipv6.prefixlen_ = TEST_IPV6_PREFIX_LENGTH;
    value->addresses_.push_back(ipv6);
    auto target = MakeUpdateTarget(value);
    sptr<NetLinkInfo> link;
    bool ipv4Enabled = false;
    bool ipv6Enabled = false;
    ASSERT_EQ(target->BuildNetLinkInfo(*value, link, ipv4Enabled, ipv6Enabled, false, true),
        NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(link->routeList_.size(), 2u);
    EXPECT_TRUE(ipv4Enabled);
    EXPECT_TRUE(ipv6Enabled);

    value->dnsAddresses_ = {"bad-dns"};
    EXPECT_EQ(target->BuildNetLinkInfo(*value, link, ipv4Enabled, ipv6Enabled, false, true),
        NETMANAGER_EXT_ERR_INVALID_PARAMETER);
    EXPECT_EQ(target->BuildNetLinkInfo(*value, link, ipv4Enabled, ipv6Enabled, false, false),
        NETMANAGER_EXT_SUCCESS);
}

#ifdef SUPPORT_SYSVPN
HWTEST_F(NetVpnDnsFamilyTest, BuildNetLinkInfoPreservesSystemVpnLocalAddresses, TestSize.Level1)
{
    sptr<SysVpnConfig> systemConfig = new SysVpnConfig();
    systemConfig->isAcceptIPv4_ = true;
    systemConfig->mtu_ = 1500;
    INetAddr publicAddress;
    publicAddress.address_ = "10.0.0.2";
    publicAddress.prefixlen_ = 24;
    systemConfig->addresses_.push_back(publicAddress);
    INetAddr effectiveAddress;
    effectiveAddress.address_ = "192.0.2.2";
    effectiveAddress.prefixlen_ = 24;
    systemConfig->localAddresses_.push_back(effectiveAddress);
    SystemAddressVpn target(systemConfig, "system-address-test", 0, activeUsers);
    sptr<NetLinkInfo> link;
    bool ipv4Enabled = false;
    bool ipv6Enabled = false;

    ASSERT_EQ(target.BuildNetLinkInfo(*systemConfig, link, ipv4Enabled, ipv6Enabled), NETMANAGER_EXT_SUCCESS);
    ASSERT_NE(link, nullptr);
    ASSERT_EQ(link->netAddrList_.size(), 1u);
    EXPECT_EQ(link->netAddrList_.front().address_, effectiveAddress.address_);
}
#endif

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigLinkFailureRollsBackLinkOnly, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);
    sptr<VpnConfig> update = new VpnConfig(*oldConfig);
    update->addresses_[0].address_ = "10.0.0.3";
    InSequence sequence;
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID,
        Truly([](const sptr<NetLinkInfo> &link) { return link->netAddrList_.front().address_ == "10.0.0.3"; })))
        .WillOnce(Return(-EIO));
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID,
        Truly([](const sptr<NetLinkInfo> &link) { return link->netAddrList_.front().address_ == "10.0.0.2"; })))
        .WillOnce(Return(NETMANAGER_SUCCESS));

    EXPECT_EQ(target->UpdateVpnConfig(update), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_EQ(target->vpnConfig_, oldConfig);
}

HWTEST_F(NetVpnDnsFamilyTest, UpdateVpnConfigDnsFailureAttemptsAllRelevantRollback, TestSize.Level1)
{
    auto oldConfig = MakeValidIpv4Config();
    auto target = MakeUpdateTarget(oldConfig);
    sptr<VpnConfig> update = new VpnConfig(*oldConfig);
    update->addresses_[0].address_ = "10.0.0.3";
    InSequence sequence;
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(NETMANAGER_SUCCESS));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(-EIO));
    EXPECT_CALL(controller, SetDns(TEST_NET_ID, true, false)).WillOnce(Return(-EIO));
    EXPECT_CALL(*base, UpdateNetLinkInfo(TEST_SUPPLIER_ID, _)).WillOnce(Return(-EIO));

    EXPECT_EQ(target->UpdateVpnConfig(update), NETMANAGER_EXT_ERR_INTERNAL);
    EXPECT_EQ(target->vpnConfig_, oldConfig);
}
} // namespace OHOS::NetManagerStandard
