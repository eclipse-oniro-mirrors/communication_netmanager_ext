/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>

#include "mock_netfirewall_service_stub_test.h"
#include "net_firewall_watermark.h"
#include "net_manager_constants.h"
#include "netfirewall_client.h"
#include "singleton.h"

namespace OHOS {
namespace NetManagerStandard {
using namespace testing::ext;

class NetFirewallAniWaterMarkTest : public testing::Test {
public:
    static void SetUpTestCase(void) {}

    static void TearDownTestCase(void) {}

    void SetUp(void)
    {
        // The ANI entry reaches the service through NetFirewallClient, so its proxy is replaced with
        // the stub. Mocking the in-process NetsysController wrapper would not affect this path.
        mockService_ = new (std::nothrow) MockNetFirewallServiceStub();
        ASSERT_NE(mockService_, nullptr);
        auto client = DelayedSingleton<NetFirewallClient>::GetInstance();
        ASSERT_NE(client, nullptr);
        client->netfirewallService_ = mockService_;
    }

    void TearDown(void)
    {
        auto client = DelayedSingleton<NetFirewallClient>::GetInstance();
        if (client != nullptr) {
            client->netfirewallService_ = nullptr;
        }
        mockService_ = nullptr;
    }

    sptr<MockNetFirewallServiceStub> mockService_ = nullptr;
};

HWTEST_F(NetFirewallAniWaterMarkTest, SetNetworkWaterMarkRangeTest001, TestSize.Level1)
{
    // Out of range values are rejected by the ANI entry before the client is reached.
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(-1), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(9), FIREWALL_ERR_INVALID_PARAMETER);
    EXPECT_EQ(mockService_->waterMarkMark_, -1);

    // Boundaries are accepted and forwarded unchanged.
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(NETWORK_WATER_MARK_MIN), FIREWALL_SUCCESS);
    EXPECT_EQ(mockService_->waterMarkMark_, NETWORK_WATER_MARK_MIN);
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(NETWORK_WATER_MARK_MAX), FIREWALL_SUCCESS);
    EXPECT_EQ(mockService_->waterMarkMark_, NETWORK_WATER_MARK_MAX);
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(NETWORK_WATER_MARK_DISABLED), FIREWALL_SUCCESS);
    EXPECT_EQ(mockService_->waterMarkMark_, NETWORK_WATER_MARK_DISABLED);
}

HWTEST_F(NetFirewallAniWaterMarkTest, SetNetworkWaterMarkErrorCodeTest001, TestSize.Level1)
{
    // The static binding exposes the documented error set and keeps 801 visible.
    mockService_->waterMarkRet_ = NETMANAGER_ERR_PERMISSION_DENIED;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), FIREWALL_ERR_PERMISSION_DENIED);
    mockService_->waterMarkRet_ = NETMANAGER_ERR_CAPABILITY_NOT_SUPPORTED;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), NETMANAGER_ERR_CAPABILITY_NOT_SUPPORTED);
    mockService_->waterMarkRet_ = NETMANAGER_ERR_INVALID_PARAMETER;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), FIREWALL_ERR_INVALID_PARAMETER);
    mockService_->waterMarkRet_ = NETMANAGER_ERR_INTERNAL;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), FIREWALL_ERR_INTERNAL);
    // Transport failures are folded into the documented operation failed code.
    mockService_->waterMarkRet_ = NETMANAGER_EXT_ERR_GET_PROXY_FAIL;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), FIREWALL_ERR_OPERATION_FAILED);
    mockService_->waterMarkRet_ = FIREWALL_ERR_NO_USER;
    EXPECT_EQ(NetManagerAni::SetNetworkWaterMark(3), FIREWALL_ERR_OPERATION_FAILED);
}
} // namespace NetManagerStandard
} // namespace OHOS
