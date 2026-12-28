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
#include <unistd.h>

#include "ipc_object_stub.h"
#include "mock_netsys_capture.h"
#include "net_manager_constants.h"
#include "packet_capture_session_manager.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;

constexpr uint64_t TEST_KEY = 0x1001;
constexpr uint64_t TEST_KEY_OTHER = 0x2002;
constexpr uint32_t TEST_APP_UID = 10001;
constexpr uint32_t TEST_APP_UID_OTHER = 10002;
constexpr uint32_t TEST_CAPTURE_UID = 10000;
constexpr uint8_t TEST_PROTOCOL_TCP = 6;
constexpr uint16_t TEST_SNAPLEN = 128;
constexpr uint32_t TEST_IFINDEX = 2;
constexpr uint8_t TEST_CAPTURE_DIRECTION = 1;
constexpr int32_t INVALID_FD = -1;
constexpr int32_t NON_EMPTY_FD = 9;
constexpr int32_t NON_EMPTY_FD_ALT = 5;
constexpr int32_t TEST_UPDATE_ERROR = -7;
constexpr int32_t TEST_STOP_ERROR = -8;
constexpr int32_t TEST_DESTROY_ERROR = -9;
constexpr int32_t CALL_COUNT_TWO = 2;
constexpr int32_t CALL_COUNT_THREE = 3;
constexpr uint64_t TEST_PACKETS_CAPTURED = 12;
constexpr uint64_t TEST_BYTES_CAPTURED = 34;
constexpr uint64_t TEST_PACKETS_DROPPED = 56;

NetsysNative::CaptureSessionConfig MakeConfig()
{
    NetsysNative::CaptureSessionConfig config;
    config.size = sizeof(config);
    config.uid = TEST_CAPTURE_UID;
    config.direction = TEST_CAPTURE_DIRECTION;
    config.protocol = TEST_PROTOCOL_TCP;
    config.snaplen = TEST_SNAPLEN;
    config.ifindex = TEST_IFINDEX;
    return config;
}

class PacketCaptureSessionManagerTest : public testing::Test {
public:
    void SetUp() override
    {
        ResetMockNetsysCapture();
        token_ = new IPCObjectStub(u"relay_capture_token");
        otherToken_ = new IPCObjectStub(u"relay_capture_token_other");
    }

    void TearDown() override
    {
        ResetMockNetsysCapture();
        token_ = nullptr;
        otherToken_ = nullptr;
    }

    sptr<IRemoteObject> token_;
    sptr<IRemoteObject> otherToken_;
};

HWTEST_F(PacketCaptureSessionManagerTest, RelayCreateForwardsTokenKeyAndAppUid001, TestSize.Level1)
{
    auto &manager = PacketCaptureSessionManager::GetInstance();
    SetMockCaptureCreateOutput(true);
    int32_t ringbufFd = INVALID_FD;
    EXPECT_EQ(manager.CreateSession(MakeConfig(), token_, TEST_KEY, TEST_APP_UID, ringbufFd),
        NETMANAGER_SUCCESS);
    EXPECT_GE(ringbufFd, 0);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
    EXPECT_EQ(GetMockCaptureCreateCalls(), 1);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);
    EXPECT_EQ(GetMockCaptureLastAppUid(), TEST_APP_UID);

    // Stateless relay: the same manager instance keeps forwarding after a prior session.
    SetMockCaptureCreateOutput(true);
    EXPECT_EQ(manager.CreateSession(MakeConfig(), otherToken_, TEST_KEY_OTHER, TEST_APP_UID_OTHER, ringbufFd),
        NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureCreateCalls(), CALL_COUNT_TWO);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), otherToken_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY_OTHER);
    EXPECT_EQ(GetMockCaptureLastAppUid(), TEST_APP_UID_OTHER);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
}

HWTEST_F(PacketCaptureSessionManagerTest, RelayCreateRejectsInvalidIdentity001, TestSize.Level1)
{
    auto &manager = PacketCaptureSessionManager::GetInstance();
    int32_t ringbufFd = NON_EMPTY_FD;
    EXPECT_EQ(manager.CreateSession(MakeConfig(), nullptr, TEST_KEY, TEST_APP_UID, ringbufFd),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(manager.CreateSession(MakeConfig(), token_, 0, TEST_APP_UID, ringbufFd),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(GetMockCaptureCreateCalls(), 0);
}

HWTEST_F(PacketCaptureSessionManagerTest, RelayCreatePropagatesBaseResult001, TestSize.Level1)
{
    auto &manager = PacketCaptureSessionManager::GetInstance();
    int32_t ringbufFd = NON_EMPTY_FD_ALT;
    SetMockCaptureCreateResult(NETMANAGER_EXT_ERR_CAPTURE_SESSION_EXISTS);
    EXPECT_EQ(manager.CreateSession(MakeConfig(), token_, TEST_KEY, TEST_APP_UID, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_SESSION_EXISTS);
    SetMockCaptureCreateResult(NETMANAGER_EXT_ERR_CAPTURE_LIMIT_EXCEEDED);
    EXPECT_EQ(manager.CreateSession(MakeConfig(), token_, TEST_KEY, TEST_APP_UID, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_LIMIT_EXCEEDED);
    SetMockCaptureCreateResult(NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(manager.CreateSession(MakeConfig(), token_, TEST_KEY, TEST_APP_UID, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(GetMockCaptureCreateCalls(), CALL_COUNT_THREE);
}

HWTEST_F(PacketCaptureSessionManagerTest, RelayFiveOperationsForwardCredentials001, TestSize.Level1)
{
    auto &manager = PacketCaptureSessionManager::GetInstance();
    auto config = MakeConfig();

    SetMockCaptureUpdateResult(TEST_UPDATE_ERROR);
    EXPECT_EQ(manager.UpdateConfig(token_, TEST_KEY, config), TEST_UPDATE_ERROR);
    SetMockCaptureUpdateResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.UpdateConfig(token_, TEST_KEY, config), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureUpdateCalls(), CALL_COUNT_TWO);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);

    SetMockCaptureStartResult(NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(manager.Start(token_, TEST_KEY), NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    SetMockCaptureStartResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.Start(token_, TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureStartCalls(), CALL_COUNT_TWO);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);

    SetMockCaptureStopResult(TEST_STOP_ERROR);
    EXPECT_EQ(manager.Stop(token_, TEST_KEY), TEST_STOP_ERROR);
    SetMockCaptureStopResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.Stop(otherToken_, TEST_KEY_OTHER), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureStopCalls(), CALL_COUNT_TWO);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), otherToken_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY_OTHER);

    SetMockCaptureDestroyResult(TEST_DESTROY_ERROR);
    EXPECT_EQ(manager.DestroySession(token_, TEST_KEY), TEST_DESTROY_ERROR);
    SetMockCaptureDestroyResult(NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.DestroySession(token_, TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureDestroyCalls(), CALL_COUNT_TWO);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);
}

HWTEST_F(PacketCaptureSessionManagerTest, RelayGetStatsForwards001, TestSize.Level1)
{
    auto &manager = PacketCaptureSessionManager::GetInstance();
    SetMockCaptureStatsValue({ TEST_PACKETS_CAPTURED, TEST_BYTES_CAPTURED, TEST_PACKETS_DROPPED });
    NetsysNative::CaptureStats stats;
    EXPECT_EQ(manager.GetStats(token_, TEST_KEY, stats), NETMANAGER_SUCCESS);
    EXPECT_EQ(stats.packetsCaptured, TEST_PACKETS_CAPTURED);
    EXPECT_EQ(stats.bytesCaptured, TEST_BYTES_CAPTURED);
    EXPECT_EQ(stats.packetsDropped, TEST_PACKETS_DROPPED);
    EXPECT_EQ(GetMockCaptureStatsCalls(), 1);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);

    SetMockCaptureStatsResult(NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(manager.GetStats(token_, TEST_KEY, stats), NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(GetMockCaptureStatsCalls(), CALL_COUNT_TWO);
}
} // namespace
} // namespace NetManagerStandard
} // namespace OHOS
