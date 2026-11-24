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

#ifndef NETWORKVPN_SERVICE_TEST_H
#define NETWORKVPN_SERVICE_TEST_H

#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <future>
#include <thread>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#include <securec.h>

#include "accesstoken_kit.h"
#include "ipc_skeleton.h"
#ifdef SUPPORT_SYSVPN
#include "multi_vpn_helper.h"
#endif
#ifdef GTEST_API_
#define private public
#define protected public
#endif
#include "extended_vpn_ctl.h"
#include "nativetoken_kit.h"
#include "token_setproc.h"
#include "parameters.h"

#include "net_manager_constants.h"
#include "net_datashare_utils_iface.h"
#include "networkvpn_service.h"
#include "protect_context_ext.h"
#include "vpn_event_callback_stub.h"
#include "vpn_fd_channel.h"
#include "system_ability_definition.h"
#include "ipc_skeleton.h"

namespace OHOS {
namespace NetManagerStandard {
namespace VpnServiceTestUtils {
constexpr const char *NET_ACTIVATE_WORK_THREAD = "VPN_CALLBACK_WORK_THREAD";
constexpr const char *VPNEXT_MODE_URI =
    "datashare:///com.ohos.settingsdata/entry/settingsdata/SETTINGSDATA?Proxy=true&key=vpnext_mode";
inline std::string GetUser0VpnExtPermissionKey(const std::string &bundleName)
{
#ifdef SUPPORT_SYSVPN
    return bundleName + "_0";
#else
    return bundleName;
#endif
}
class VpnEventTestCallback : public VpnEventCallbackStub {
public:
    int32_t OnVpnStateChanged(bool isConnected, const sptr<VpnState> &vpnState) override
    {
        return 0;
    };
    int32_t OnMultiVpnStateChanged(bool isConnected, const std::string &bundleName, const std::string &vpnId) override
    {
        return 0;
    };
    int32_t OnVpnMultiUserSetUp() override
    {
        return 0;
    };
};

class MockNetworkVpnService : public NetworkVpnService {
public:
    MOCK_METHOD(
        int32_t, StopVpnExtensionAbility, (const std::string &bundleName, const std::string &abilityName), (override));
    MOCK_METHOD(bool, IsVpnExtensionRunning,
        (int32_t uid, const std::string &bundleName, const std::string &abilityName, int32_t excludePid), (override));
    MOCK_METHOD(bool, ShowVpnDialog,
        (const std::string &bundleName, const std::string &abilityName, const std::string &appName, int32_t uid),
        (override));
    MOCK_METHOD(void, UnregVpnHpObserver, (const sptr<NetworkVpnService::VpnHapObserver> &observer), (override));
};

class UnsupportedUpdateVpn : public ExtendedVpnCtl {
public:
    using ExtendedVpnCtl::ExtendedVpnCtl;
    bool IsConfigUpdateSupported() const override { return false; }
};

inline void RestoreToken(uint64_t tokenId)
{
    SetSelfTokenID(tokenId);
    OHOS::Security::AccessToken::AccessTokenKit::ReloadNativeTokenInfo();
}

class MockExtendedVpnCtl : public ExtendedVpnCtl {
public:
    using ExtendedVpnCtl::ExtendedVpnCtl;
    MOCK_METHOD(int32_t, Destroy, (), (override));
};

#ifdef SUPPORT_SYSVPN
class MockSysVpnCtl : public IpsecVpnCtl {
public:
    using IpsecVpnCtl::IpsecVpnCtl;
    MOCK_METHOD(int32_t, Destroy, (), (override));
};
#endif
} // namespace VpnServiceTestUtils

class NetworkVpnServiceTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    static inline auto instance_ = DelayedSingleton<NetworkVpnService>::GetInstance();
    static inline sptr<IVpnEventCallback> eventCallback_ = nullptr;

    static void UpdateKeepalive(NetworkVpnService &service, int32_t uid, bool keepalive, const std::string &bundleName,
        const std::string &abilityName)
    {
        std::unique_lock<ffrt::shared_mutex> lock(service.netVpnMutex_);
        service.UpdateVpnExtKeepaliveLocked(uid, keepalive, bundleName, abilityName);
    }

    static bool ReadKeepalive(NetworkVpnService &service, int32_t uid, NetworkVpnService::VpnExtKeepaliveInfo &info)
    {
        std::shared_lock<ffrt::shared_mutex> lock(service.netVpnMutex_);
        return service.GetVpnExtKeepaliveLocked(uid, info);
    }

    static bool CanLockConnectionFromOtherThread(NetworkVpnService &service)
    {
        bool available = false;
        std::thread probe([&service, &available] {
            available = service.netVpnMutex_.try_lock();
            if (available) {
                service.netVpnMutex_.unlock();
            }
        });
        probe.join();
        return available;
    }

    static bool CanLockLifecycleFromOtherThread(NetworkVpnService &service)
    {
        bool available = false;
        std::thread probe([&service, &available] {
            available = service.vpnExtLifecycleMutex_.try_lock();
            if (available) {
                service.vpnExtLifecycleMutex_.unlock();
            }
        });
        probe.join();
        return available;
    }
};

} // namespace NetManagerStandard
} // namespace OHOS

#endif // NETWORKVPN_SERVICE_TEST_H
