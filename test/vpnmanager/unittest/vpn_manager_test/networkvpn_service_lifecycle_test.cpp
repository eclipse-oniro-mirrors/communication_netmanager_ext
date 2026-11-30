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

#include "networkvpn_service_test.h"

namespace OHOS {
namespace NetManagerStandard {
using namespace testing;
using namespace testing::ext;
using namespace VpnServiceTestUtils;

HWTEST_F(NetworkVpnServiceTest, CheckVpnExtensionCallerRejectsEdmDisabled001, TestSize.Level1)
{
    auto service = std::make_shared<NetworkVpnService>();
    constexpr int32_t callerUid = 20010044;
    constexpr int32_t callerPid = 123456;
    const std::string bundleName = "testBundleName";
    AAFwk::Want want;
    want.SetElementName(bundleName, "testAbility");
    want.SetParam("systemProxyKeepalive", true);
#ifdef SUPPORT_SYSVPN
    int32_t userId = 0;
    ASSERT_EQ(AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callerUid, userId), ERR_OK);
    service->vpnExtPermissionCache_[bundleName + "_" + std::to_string(userId)] = true;
#else
    service->vpnExtPermissionCache_[bundleName] = true;
#endif
    auto getBundleName = [&bundleName](int32_t uid, std::string &name) {
        name = bundleName;
        return uid == callerUid;
    };
    NetworkVpnService::VpnExtensionStartContext caller{callerUid, callerPid, false, [] { return false; }};
    int32_t uid = -1;
    int32_t pid = -1;
    ASSERT_EQ(service->CheckVpnExtensionCaller(want, uid, pid, caller, getBundleName), NETMANAGER_EXT_SUCCESS);
    caller.isVpnDisabled = [] { return true; };
    EXPECT_EQ(service->CheckVpnExtensionCaller(want, uid, pid, caller, getBundleName),
        NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(NetworkVpnServiceTest, CheckVpnExtensionCallerRejectsUntrustedForwarder001, TestSize.Level1)
{
    auto service = std::make_shared<NetworkVpnService>();
    NetworkVpnService::VpnExtensionStartContext caller{20010044, 123456, true, [] { return false; }};
    AAFwk::Want want;
    want.SetElementName("targetBundleName", "testAbility");
    want.SetParam("systemProxyKeepalive", true);
    want.SetParam("callingUid", caller.uid + 1);
    want.SetParam("callingPid", caller.pid + 1);
    int32_t uid = -1;
    int32_t pid = -1;
    MockFunction<bool(int32_t, std::string &)> getBundleName;
    EXPECT_CALL(getBundleName, Call(caller.uid, _))
        .WillOnce(DoAll(SetArgReferee<1>(std::string("untrustedBundleName")), Return(true)));
    EXPECT_EQ(service->CheckVpnExtensionCaller(want, uid, pid, caller, getBundleName.AsStdFunction()),
        NETMANAGER_EXT_ERR_PERMISSION_DENIED);
}

HWTEST_F(NetworkVpnServiceTest, OnRemoteDiedKeepaliveListener001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    constexpr int32_t mainPid = 123456;
    constexpr int32_t childPid = 654321;
    auto service = std::make_shared<MockNetworkVpnService>();
    sptr<VpnConfig> config = new VpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<MockExtendedVpnCtl>(config, "testBundleName", 100, users);
    vpn->SetCallingUid(uid);
    vpn->SetCallingPid(childPid);
    service->vpnObj_ = vpn;
    service->currSetUpVpnPid_ = childPid;
    service->hasOpenedVpnUid_ = uid;
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    service->setVpnPidMap_[uid] = mainPid;
    sptr<IVpnEventCallback> callback = new VpnEventTestCallback();
    ASSERT_EQ(service->SyncRegisterVpnEvent(callback), NETMANAGER_EXT_SUCCESS);
    auto callbackKey = callback->AsObject().GetRefPtr();
    EXPECT_EQ(service->vpnEventCallbackOwners_.at(callbackKey).pid, IPCSkeleton::GetCallingPid());
    service->vpnEventCallbackOwners_[callbackKey] = {uid, mainPid};
    EXPECT_CALL(*vpn, Destroy()).Times(0);
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    sptr<NetworkVpnService::VpnHapObserver> observer =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", uid, true);
    AppExecFwk::ProcessData main;
    main.uid = uid;
    main.pid = mainPid;
    main.processType = AppExecFwk::ProcessType::NORMAL;
    observer->OnProcessDied(main);
    service->OnRemoteDied(callback->AsObject());
    EXPECT_EQ(service->vpnObj_, vpn);
    EXPECT_TRUE(service->vpnEventCallbacks_.empty());
    EXPECT_TRUE(service->vpnEventCallbackOwners_.empty());
    EXPECT_TRUE(service->setVpnPidMap_.empty());
}

HWTEST_F(NetworkVpnServiceTest, OnRemoteDiedKeepaliveCreator001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    constexpr int32_t childPid = 654321;
    auto service = std::make_shared<MockNetworkVpnService>();
    sptr<VpnConfig> config = new VpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<MockExtendedVpnCtl>(config, "testBundleName", 100, users);
    vpn->SetCallingUid(uid);
    vpn->SetCallingPid(childPid);
    service->vpnObj_ = vpn;
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    service->setVpnPidMap_[uid] = 123456;
    sptr<IVpnEventCallback> callback = new VpnEventTestCallback();
    ASSERT_EQ(service->SyncRegisterVpnEvent(callback), NETMANAGER_EXT_SUCCESS);
    service->vpnEventCallbackOwners_[callback->AsObject().GetRefPtr()] = {uid, childPid};
    EXPECT_CALL(*vpn, Destroy()).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    service->OnRemoteDied(callback->AsObject());
    EXPECT_EQ(service->vpnObj_, nullptr);
    EXPECT_TRUE(service->vpnEventCallbackOwners_.empty());
}

HWTEST_F(NetworkVpnServiceTest, OnRemoteDiedUnmanagedListener001, TestSize.Level1)
{
    auto service = std::make_shared<MockNetworkVpnService>();
    sptr<VpnConfig> config = new VpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<MockExtendedVpnCtl>(config, "testBundleName", 100, users);
    vpn->SetCallingPid(654321);
    service->vpnObj_ = vpn;
    sptr<IVpnEventCallback> callback = new VpnEventTestCallback();
    ASSERT_EQ(service->SyncRegisterVpnEvent(callback), NETMANAGER_EXT_SUCCESS);
    EXPECT_CALL(*vpn, Destroy()).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    service->OnRemoteDied(callback->AsObject());
    EXPECT_EQ(service->vpnObj_, nullptr);
    EXPECT_TRUE(service->vpnEventCallbackOwners_.empty());
}

HWTEST_F(NetworkVpnServiceTest, VpnHapObserverMainCreatorDied001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    sptr<VpnConfig> config = new (std::nothrow) VpnConfig();
    std::vector<int32_t> activeUserIds;
    auto service = std::make_shared<MockNetworkVpnService>();
    service->vpnObj_ = std::make_shared<ExtendedVpnCtl>(config, "", userId, activeUserIds);
    AppExecFwk::ProcessData data;
    data.pid = 123456;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    service->setVpnPidMap_[userId] = 123456;
    service->currSetUpVpnPid_ = 123456;
    service->hasOpenedVpnUid_ = userId;
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return 0;
        }));
    vpnHapObserver->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObj_ == nullptr);
    EXPECT_EQ(service->currSetUpVpnPid_, 0);
    EXPECT_EQ(service->hasOpenedVpnUid_, 0);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(stopped, std::vector<std::string>({"testBundleName/testAbility"}));
}

HWTEST_F(NetworkVpnServiceTest, VpnHapObserverKeepaliveMainCreatorDied001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    sptr<VpnConfig> config = new (std::nothrow) VpnConfig();
    std::vector<int32_t> activeUserIds;
    auto service = std::make_shared<MockNetworkVpnService>();
    service->vpnObj_ = std::make_shared<ExtendedVpnCtl>(config, "", userId, activeUserIds);
    service->vpnObj_->SetCallingUid(userId);
    AppExecFwk::ProcessData data;
    data.pid = 123456;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    service->setVpnPidMap_[userId] = 123456;
    service->currSetUpVpnPid_ = 123456;
    service->hasOpenedVpnUid_ = userId;
    UpdateKeepalive(*service, userId, true, "keepBundle", "keepAbility");
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return 0;
        }));
    vpnHapObserver->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObj_ == nullptr);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(stopped, std::vector<std::string>({"keepBundle/keepAbility"}));
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, userId, info));
}
HWTEST_F(NetworkVpnServiceTest, VpnHapObserverMainProcDiedNoStop001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    sptr<VpnConfig> config = new (std::nothrow) VpnConfig();
    std::vector<int32_t> activeUserIds;
    auto service = std::make_shared<MockNetworkVpnService>();
    AppExecFwk::ProcessData data;
    data.pid = 123456;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return 0;
        }));
    UpdateKeepalive(*service, userId, true, "testBundleName", "testAbility");
    service->vpnObj_ = std::make_shared<ExtendedVpnCtl>(config, "", userId, activeUserIds);
    service->vpnObj_->SetCallingUid(userId);
    service->vpnObj_->SetCallingPid(654321);
    service->currSetUpVpnPid_ = 654321;
    service->hasOpenedVpnUid_ = userId;
    service->setVpnPidMap_[userId] = 123456;
    vpnHapObserver->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObj_ != nullptr);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_TRUE(stopped.empty());
    service->vpnObj_ = nullptr;
    service->currSetUpVpnPid_ = 0;
    service->hasOpenedVpnUid_ = 0;
    service->setVpnPidMap_[userId] = 123456;
    vpnHapObserver->OnProcessDied(data);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(stopped, std::vector<std::string>({"testBundleName/testAbility"}));
}

HWTEST_F(NetworkVpnServiceTest, VpnHapObserverMainProcDiedBaseline001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    sptr<VpnConfig> config = new (std::nothrow) VpnConfig();
    std::vector<int32_t> activeUserIds;
    auto service = std::make_shared<MockNetworkVpnService>();
    AppExecFwk::ProcessData data;
    data.pid = 123456;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return 0;
        }));
    service->vpnObj_ = std::make_shared<ExtendedVpnCtl>(config, "", userId, activeUserIds);
    service->vpnObj_->SetCallingUid(userId);
    service->vpnObj_->SetCallingPid(654321);
    service->currSetUpVpnPid_ = 654321;
    service->hasOpenedVpnUid_ = userId;
    service->setVpnPidMap_[userId] = 123456;
    vpnHapObserver->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObj_ == nullptr);
    EXPECT_EQ(service->currSetUpVpnPid_, 0);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(stopped, std::vector<std::string>({"testBundleName/testAbility"}));
}

HWTEST_F(NetworkVpnServiceTest, VpnHapObserverExtDiedClearKeepalive001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    AppExecFwk::ProcessData data;
    data.pid = 111111;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::EXTENSION;
    data.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    auto service = std::make_shared<MockNetworkVpnService>();
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    UpdateKeepalive(*service, userId, true, "testBundleName", "testAbility");
    std::vector<int32_t> excludePids;
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _))
        .WillOnce(Invoke([&excludePids](int32_t, const std::string &, const std::string &, int32_t excludePid) {
            excludePids.push_back(excludePid);
            return false;
        }));
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    vpnHapObserver->OnProcessDied(data);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, userId, info));
    EXPECT_EQ(excludePids, std::vector<int32_t>({data.pid}));
}

HWTEST_F(NetworkVpnServiceTest, VpnHapObserverExtDiedKeepRestarted001, TestSize.Level1)
{
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    AppExecFwk::ProcessData data;
    data.pid = 111111;
    data.uid = userId;
    data.processType = AppExecFwk::ProcessType::EXTENSION;
    data.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    auto service = std::make_shared<MockNetworkVpnService>();
    sptr<NetworkVpnService::VpnHapObserver> vpnHapObserver =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", userId);
    ASSERT_NE(vpnHapObserver, nullptr);
    UpdateKeepalive(*service, userId, true, "testBundleName", "testAbility");
    service->setVpnPidMap_[userId] = 123456;
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _)).WillOnce(Return(true));
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    vpnHapObserver->OnProcessDied(data);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_TRUE(ReadKeepalive(*service, userId, info));
    EXPECT_EQ(service->setVpnPidMap_[userId], 123456);
}

HWTEST_F(NetworkVpnServiceTest, StopKeepaliveVpnExtIfIdle001, TestSize.Level1)
{
    constexpr int32_t testUid = 20010044;
    int32_t userId = AppExecFwk::Constants::DEFAULT_USERID;
    sptr<VpnConfig> config = new (std::nothrow) VpnConfig();
    std::vector<int32_t> activeUserIds;
    auto service = std::make_shared<MockNetworkVpnService>();
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return 0;
        }));
    service->StopKeepaliveVpnExtIfIdle(testUid);
    UpdateKeepalive(*service, testUid, true, "testBundleName", "testAbility");
    service->setVpnPidMap_[testUid] = 123456;
    service->StopKeepaliveVpnExtIfIdle(testUid);
    service->setVpnPidMap_.clear();
    service->vpnObj_ = std::make_shared<ExtendedVpnCtl>(config, "", userId, activeUserIds);
    service->vpnObj_->SetCallingUid(testUid);
    service->StopKeepaliveVpnExtIfIdle(testUid);
    EXPECT_TRUE(stopped.empty());
    service->vpnObj_ = nullptr;
    service->StopKeepaliveVpnExtIfIdle(testUid);
    service->StopKeepaliveVpnExtIfIdle(testUid);
    EXPECT_EQ(stopped, std::vector<std::string>({"testBundleName/testAbility"}));
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, testUid, info));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveIdleExitUnregistersObserver001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    service->setVpnPidMap_[uid] = 123456;
    sptr<NetworkVpnService::VpnHapObserver> observer =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", uid, true);
    AppExecFwk::ProcessData main;
    main.uid = uid;
    main.pid = 123456;
    main.processType = AppExecFwk::ProcessType::NORMAL;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    EXPECT_CALL(*service, UnregVpnHpObserver(_)).Times(0);
    observer->OnProcessDied(main);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    Mock::VerifyAndClearExpectations(service.get());
    AppExecFwk::ProcessData child;
    child.uid = uid;
    child.pid = 654321;
    child.processType = AppExecFwk::ProcessType::EXTENSION;
    child.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    EXPECT_CALL(*service, UnregVpnHpObserver(_)).Times(1);
    observer->OnProcessDied(child);
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveExitDuringStopUnregistersObserver001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    sptr<NetworkVpnService::VpnHapObserver> observer =
        new NetworkVpnService::VpnHapObserver(*service, "testBundleName", "testAbility", uid, true);
    AppExecFwk::ProcessData child;
    child.uid = uid;
    child.pid = 654321;
    child.processType = AppExecFwk::ProcessType::EXTENSION;
    child.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    EXPECT_CALL(*service, UnregVpnHpObserver(_)).Times(1);
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&service, &observer, &child](const std::string &, const std::string &) {
            EXPECT_TRUE(CanLockLifecycleFromOtherThread(*service));
            observer->OnProcessDied(child);
            return NETMANAGER_EXT_SUCCESS;
        }));
    service->StopKeepaliveVpnExtIfIdle(uid);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, uid, info));
    EXPECT_TRUE(service->vpnExtPendingDeaths_.empty());
    EXPECT_TRUE(service->vpnExtLifecycleOperations_.empty());
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveObserverIgnoresAnotherUid001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    constexpr int32_t otherUid = 40010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    auto observer = sptr<NetworkVpnService::VpnHapObserver>::MakeSptr(*service, "testBundleName", "testAbility",
        uid, true);
    UpdateKeepalive(*service, otherUid, true, "testBundleName", "testAbility");
    AppExecFwk::ProcessData child;
    child.bundleName = "testBundleName";
    child.uid = otherUid;
    child.pid = 654321;
    child.processType = AppExecFwk::ProcessType::EXTENSION;
    child.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _)).Times(0);
    EXPECT_CALL(*service, UnregVpnHpObserver(_)).Times(0);
    observer->OnProcessDied(child);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_TRUE(ReadKeepalive(*service, otherUid, info));

    Mock::VerifyAndClearExpectations(service.get());
    child.uid = uid;
    EXPECT_CALL(*service, UnregVpnHpObserver(_)).Times(1);
    observer->OnProcessDied(child);
}

HWTEST_F(NetworkVpnServiceTest, RestoreKeepaliveMainProcess001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _)).Times(0);
    EXPECT_EQ(service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "testAbility"),
        NETMANAGER_EXT_ERR_OPERATION_FAILED);
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    EXPECT_EQ(service->RestoreKeepaliveMainProcess(uid, 123456, "otherBundleName", "testAbility"),
        NETMANAGER_EXT_ERR_OPERATION_FAILED);
    EXPECT_EQ(service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "otherAbility"),
        NETMANAGER_EXT_ERR_OPERATION_FAILED);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    Mock::VerifyAndClearExpectations(service.get());
    std::vector<int32_t> excludePids;
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _))
        .WillOnce(Return(false))
        .WillOnce(Invoke([&excludePids](int32_t, const std::string &, const std::string &, int32_t excludePid) {
            excludePids.push_back(excludePid);
            return true;
        }));
    EXPECT_EQ(service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "testAbility"),
        NETMANAGER_EXT_ERR_OPERATION_FAILED);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(
        service->RestoreKeepaliveMainProcess(uid, 223456, "testBundleName", "testAbility"), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->setVpnPidMap_[uid], 223456);
    EXPECT_EQ(excludePids, std::vector<int32_t>({223456}));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveStopFailureRetainsRegistration001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Return(NETMANAGER_EXT_ERR_INTERNAL))
        .WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    service->StopKeepaliveVpnExtIfIdle(uid);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_TRUE(ReadKeepalive(*service, uid, info));
    service->StopKeepaliveVpnExtIfIdle(uid);
    EXPECT_FALSE(ReadKeepalive(*service, uid, info));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveAccessUnderConnectionLock001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    std::unique_lock<ffrt::shared_mutex> lock(service->netVpnMutex_);
    service->UpdateVpnExtKeepaliveLocked(uid, true, "testBundleName", "testAbility");
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_TRUE(service->GetVpnExtKeepaliveLocked(uid, info));
    EXPECT_EQ(info.bundleName, "testBundleName");
    EXPECT_EQ(info.abilityName, "testAbility");
    service->UpdateVpnExtKeepaliveLocked(uid, false, "", "");
    EXPECT_FALSE(service->GetVpnExtKeepaliveLocked(uid, info));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveStopReleasesConnectionLock001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&service](const std::string &, const std::string &) {
            bool available = CanLockConnectionFromOtherThread(*service);
            EXPECT_TRUE(available);
            EXPECT_TRUE(CanLockLifecycleFromOtherThread(*service));
            return available ? NETMANAGER_EXT_SUCCESS : NETMANAGER_EXT_ERR_INTERNAL;
        }));
    service->StopKeepaliveVpnExtIfIdle(uid);
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, uid, info));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveReconnectReleasesConnectionLock001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _))
        .WillOnce(Invoke([&service](int32_t, const std::string &, const std::string &, int32_t) {
            bool available = CanLockConnectionFromOtherThread(*service);
            EXPECT_TRUE(available);
            EXPECT_TRUE(CanLockLifecycleFromOtherThread(*service));
            return available;
        }));
    EXPECT_EQ(
        service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "testAbility"), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->setVpnPidMap_.at(uid), 123456);
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveBatchScanReleasesConnectionLock001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    UpdateKeepalive(*service, uid + 1, true, "otherBundleName", "otherAbility");
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&service, &uid](const std::string &, const std::string &) {
            bool available = CanLockConnectionFromOtherThread(*service);
            EXPECT_TRUE(available);
            if (!available) {
                return NETMANAGER_EXT_ERR_INTERNAL;
            }
            UpdateKeepalive(*service, uid + 1, false, "", "");
            return NETMANAGER_EXT_SUCCESS;
        }));
    service->StopIdleKeepaliveVpnExtensions();
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, uid, info));
    EXPECT_FALSE(ReadKeepalive(*service, uid + 1, info));
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveStopRejectsConcurrentReconnect001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    std::promise<void> stopEntered;
    std::promise<void> finishStop;
    auto allowStop = finishStop.get_future();
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopEntered, &allowStop](const std::string &, const std::string &) {
            stopEntered.set_value();
            allowStop.wait();
            return NETMANAGER_EXT_SUCCESS;
        }));
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _)).Times(0);
    std::thread stop([&service, &uid] { service->StopKeepaliveVpnExtIfIdle(uid); });
    stopEntered.get_future().wait();
    std::promise<void> reconnectEntered;
    auto reconnect = std::async(std::launch::async, [&service, &uid, &reconnectEntered] {
        reconnectEntered.set_value();
        return service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "testAbility");
    });
    reconnectEntered.get_future().wait();
    EXPECT_EQ(reconnect.wait_for(std::chrono::milliseconds(500)), std::future_status::ready);
    finishStop.set_value();
    stop.join();
    EXPECT_EQ(reconnect.get(), NETMANAGER_EXT_ERR_OPERATION_FAILED);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
}

HWTEST_F(NetworkVpnServiceTest, KeepaliveReconnectDefersPendingStop001, TestSize.Level1)
{
    constexpr int32_t uid = 20010044;
    auto service = std::make_shared<MockNetworkVpnService>();
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    std::promise<void> queryEntered;
    std::promise<void> finishQuery;
    auto allowQuery = finishQuery.get_future();
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _))
        .WillOnce(Invoke([&queryEntered, &allowQuery](int32_t, const std::string &, const std::string &, int32_t) {
            queryEntered.set_value();
            allowQuery.wait();
            return true;
        }));
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    auto reconnect = std::async(std::launch::async, [&service, &uid] {
        return service->RestoreKeepaliveMainProcess(uid, 123456, "testBundleName", "testAbility");
    });
    queryEntered.get_future().wait();
    std::promise<void> stopEntered;
    auto stop = std::async(std::launch::async, [&service, &uid, &stopEntered] {
        stopEntered.set_value();
        service->StopKeepaliveVpnExtIfIdle(uid);
    });
    stopEntered.get_future().wait();
    EXPECT_EQ(stop.wait_for(std::chrono::milliseconds(500)), std::future_status::ready);
    finishQuery.set_value();
    EXPECT_EQ(reconnect.get(), NETMANAGER_EXT_SUCCESS);
    stop.get();
    EXPECT_EQ(service->setVpnPidMap_[uid], 123456);
}

#ifdef SUPPORT_SYSVPN
HWTEST_F(NetworkVpnServiceTest, SysVpnExtensionCreatorLifecycle001, TestSize.Level1)
{
    auto service = std::make_shared<MockNetworkVpnService>();
    int32_t uid = IPCSkeleton::GetCallingUid();
    int32_t creatorPid = IPCSkeleton::GetCallingPid();
    sptr<IpsecVpnConfig> config = new IpsecVpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<MockSysVpnCtl>(config, "testBundleName", 100, users);
    std::shared_ptr<NetVpnImpl> vpnObj = vpn;
    std::string bundle = "testBundleName";
    ASSERT_EQ(
        service->InitMultiVpnInfo("testSysVpn", VpnType::IKEV2_IPSEC_PSK, bundle, 100, vpnObj), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(vpn->GetCallingUid(), uid);
    EXPECT_EQ(vpn->GetCallingPid(), creatorPid);
    vpn->multiVpnInfo_->isVpnExtCall = true;
    MultiVpnHelper::GetInstance().AddMultiVpnInfo(vpn->multiVpnInfo_);
    service->vpnObjMap_["testSysVpn"] = vpn;
    service->setVpnPidMap_[uid] = creatorPid + 1;
    UpdateKeepalive(*service, uid, true, bundle, "testAbility");
    auto observer = sptr<NetworkVpnService::VpnHapObserver>::MakeSptr(*service, bundle, "testAbility", uid);
    AppExecFwk::ProcessData data;
    data.uid = uid;
    data.pid = creatorPid + 1;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).Times(0);
    EXPECT_CALL(*vpn, Destroy()).Times(0);
    observer->OnProcessDied(data);
    EXPECT_EQ(service->vpnObjMap_.size(), 1u);
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    Mock::VerifyAndClearExpectations(vpn.get());
    EXPECT_CALL(*vpn, Destroy()).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    EXPECT_CALL(*service, IsVpnExtensionRunning(_, _, _, _)).WillOnce(Return(false));
    data.pid = creatorPid;
    data.processType = AppExecFwk::ProcessType::EXTENSION;
    data.extensionType = AppExecFwk::ExtensionAbilityType::VPN;
    observer->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObjMap_.empty());
    NetworkVpnService::VpnExtKeepaliveInfo keepalive;
    EXPECT_FALSE(ReadKeepalive(*service, uid, keepalive));
    MultiVpnHelper::GetInstance().DelMultiVpnInfo(vpn->multiVpnInfo_);
}

HWTEST_F(NetworkVpnServiceTest, SysVpnMainCreatorDiedStopsIdleExtension001, TestSize.Level1)
{
    auto service = std::make_shared<MockNetworkVpnService>();
    int32_t uid = IPCSkeleton::GetCallingUid();
    int32_t creatorPid = IPCSkeleton::GetCallingPid();
    sptr<IpsecVpnConfig> config = new IpsecVpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<MockSysVpnCtl>(config, "testBundleName", 100, users);
    std::shared_ptr<NetVpnImpl> vpnObj = vpn;
    std::string bundle = "testBundleName";
    ASSERT_EQ(service->InitMultiVpnInfo("testMainSysVpn", VpnType::IKEV2_IPSEC_PSK, bundle, 100, vpnObj),
        NETMANAGER_EXT_SUCCESS);
    vpn->multiVpnInfo_->isVpnExtCall = true;
    MultiVpnHelper::GetInstance().AddMultiVpnInfo(vpn->multiVpnInfo_);
    service->vpnObjMap_["testMainSysVpn"] = vpn;
    service->setVpnPidMap_[uid] = creatorPid;
    UpdateKeepalive(*service, uid, true, bundle, "testAbility");
    auto observer = sptr<NetworkVpnService::VpnHapObserver>::MakeSptr(*service, bundle, "testAbility", uid);
    AppExecFwk::ProcessData data;
    data.uid = uid;
    data.pid = creatorPid;
    data.processType = AppExecFwk::ProcessType::NORMAL;
    EXPECT_CALL(*vpn, Destroy()).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    std::vector<std::string> stopped;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _))
        .WillOnce(Invoke([&stopped](const std::string &bundleName, const std::string &abilityName) {
            stopped.push_back(bundleName + "/" + abilityName);
            return NETMANAGER_EXT_SUCCESS;
        }));
    observer->OnProcessDied(data);
    EXPECT_TRUE(service->vpnObjMap_.empty());
    EXPECT_TRUE(service->setVpnPidMap_.empty());
    EXPECT_EQ(stopped, std::vector<std::string>({"testBundleName/testAbility"}));
    NetworkVpnService::VpnExtKeepaliveInfo keepalive;
    EXPECT_FALSE(ReadKeepalive(*service, uid, keepalive));
    MultiVpnHelper::GetInstance().DelMultiVpnInfo(vpn->multiVpnInfo_);
}

HWTEST_F(NetworkVpnServiceTest, DestroyAllMultiVpnStopsKeepaliveExtension001, TestSize.Level1)
{
    const char *permissions[] = {"ohos.permission.MANAGE_VPN"};
    NativeTokenInfoParams tokenInfo = {};
    tokenInfo.permsNum = 1;
    tokenInfo.perms = permissions;
    tokenInfo.aplStr = "system_basic";
    tokenInfo.processName = "vpn_manager_test";
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(GetAccessTokenId(&tokenInfo));
    OHOS::Security::AccessToken::AccessTokenKit::ReloadNativeTokenInfo();
    int32_t uid = IPCSkeleton::GetCallingUid();
    auto service = std::make_shared<MockNetworkVpnService>();
    service->hasOpenedVpnUid_ = uid + 1;
    UpdateKeepalive(*service, uid, true, "testBundleName", "testAbility");
    sptr<VpnConfig> config = new VpnConfig();
    std::vector<int32_t> users;
    auto vpn = std::make_shared<ExtendedVpnCtl>(config, "testBundleName", 0, users);
    vpn->SetCallingUid(uid);
    vpn->multiVpnInfo_ = new MultiVpnInfo();
    vpn->multiVpnInfo_->callingUid = uid;
    service->vpnObjMap_["testVpn"] = vpn;
    EXPECT_CALL(*service, StopVpnExtensionAbility(_, _)).WillOnce(Return(NETMANAGER_EXT_SUCCESS));
    EXPECT_EQ(service->DestroyVpn(true), NETMANAGER_EXT_SUCCESS);
    EXPECT_TRUE(service->vpnObjMap_.empty());
    NetworkVpnService::VpnExtKeepaliveInfo info;
    EXPECT_FALSE(ReadKeepalive(*service, uid, info));
    SetSelfTokenID(originalToken);
    OHOS::Security::AccessToken::AccessTokenKit::ReloadNativeTokenInfo();
}
#endif

} // namespace NetManagerStandard
} // namespace OHOS
