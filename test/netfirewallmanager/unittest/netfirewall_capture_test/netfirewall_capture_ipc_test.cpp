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

#include <cerrno>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <ipc_skeleton.h>
#include <unistd.h>

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include "ipc_object_stub.h"
#include "mock_netfirewall_service_stub_test.h"
#include "mock_netsys_capture.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "netfirewall_client.h"
#include "netfirewall_proxy.h"
#include "netfirewall_service.h"
#include "netfirewall_stub.h"
#include "packet_capture_parcel.h"
#include "packet_capture_session_manager.h"
#include "system_ability_definition.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;

constexpr uint64_t TEST_KEY = 0x123456789ULL;
constexpr uint64_t TEST_KEY_OTHER = 0x987654321ULL;
constexpr uint32_t TEST_CAPTURE_UID = 2000;
constexpr uint8_t TEST_PROTOCOL_TCP = 6;
constexpr uint16_t TEST_SNAPLEN = 128;
constexpr uint32_t TEST_IFINDEX = 3;
constexpr int32_t INVALID_FD = -1;
constexpr int32_t INVALID_RESULT = -1;
constexpr int32_t NON_EMPTY_FD = 9;
constexpr int32_t PREEXISTING_FD = 8;
constexpr uint16_t TEST_SNAPLEN_256 = 256;
constexpr uint16_t TEST_SNAPLEN_512 = 512;
constexpr uint16_t TEST_SNAPLEN_640 = 640;
constexpr uint16_t TEST_SNAPLEN_777 = 777;
constexpr uint16_t TEST_SNAPLEN_900 = 900;
constexpr int32_t TEST_ERROR_SEND_CREATE = -11;
constexpr int32_t TEST_ERROR_SEND_UPDATE = -12;
constexpr int32_t TEST_ERROR_SEND_TOKEN_KEY = -13;
constexpr int32_t TEST_ERROR_SEND_STATS = -14;
constexpr int32_t TEST_ERROR_GENERIC_3 = -3;
constexpr int32_t TEST_ERROR_GENERIC_5 = -5;
constexpr int32_t TEST_ERROR_GENERIC_6 = -6;
constexpr int32_t TEST_ERROR_CREATE = -7;
constexpr int32_t TEST_ERROR_UPDATE = -8;
constexpr int32_t TEST_ERROR_DESTROY = -9;
constexpr int32_t TEST_ERROR_UPDATE_CLIENT = -2;
constexpr int32_t TEST_ERROR_STOP_CLIENT = -4;
constexpr int32_t TEST_ERROR_DESTROY_SCRIPTED = -22;
constexpr int32_t EXPECTED_CALLS_TWO = 2;
constexpr int32_t EXPECTED_CALLS_THREE = 3;
constexpr int32_t EXPECTED_CALLS_FOUR = 4;
constexpr uint64_t DEFAULT_STATS_PACKETS = 1;
constexpr uint64_t DEFAULT_STATS_BYTES = 2;
constexpr uint64_t DEFAULT_STATS_DROPPED = 3;
constexpr uint64_t PROXY_STATS_PACKETS = 11;
constexpr uint64_t PROXY_STATS_BYTES = 222;
constexpr uint64_t PROXY_STATS_DROPPED = 3;
constexpr uint64_t CLIENT_STATS_PACKETS = 4;
constexpr uint64_t CLIENT_STATS_BYTES = 5;
constexpr uint64_t CLIENT_STATS_DROPPED = 6;
constexpr uint64_t STUB_STATS_PACKETS = 7;
constexpr uint64_t STUB_STATS_BYTES = 8;
constexpr uint64_t STUB_STATS_DROPPED = 9;
constexpr uint64_t STUB_HANDLER_STATS_PACKETS = 15;
constexpr uint64_t STUB_HANDLER_STATS_BYTES = 25;
constexpr uint64_t STUB_HANDLER_STATS_DROPPED = 35;
constexpr uint64_t SERVICE_STATS_PACKETS = 21;
constexpr uint64_t SERVICE_STATS_BYTES = 42;
constexpr uint64_t STUB_RESET_STATS_PACKETS = 99;

NetsysNative::CaptureSessionConfig MakeCaptureConfig()
{
    NetsysNative::CaptureSessionConfig config;
    config.size = sizeof(config);
    config.uid = TEST_CAPTURE_UID;
    config.direction = 1;
    config.protocol = TEST_PROTOCOL_TCP;
    config.snaplen = TEST_SNAPLEN;
    config.ifindex = TEST_IFINDEX;
    return config;
}

class CaptureMockRemote : public IRemoteObject {
public:
    CaptureMockRemote() : IRemoteObject(u"capture_mock_remote") {}
    ~CaptureMockRemote() override = default;

    int32_t GetObjectRefCount() override
    {
        return 1;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        (void)option;
        std::lock_guard<std::mutex> lock(mutex_);
        lastCode = code;
        ++sendCalls;
        data.ReadInterfaceToken();
        switch (code) {
            case static_cast<uint32_t>(INetFirewallService::CREATE_CAPTURE_SESSION):
                return HandleCreateRequest(data, reply);
            case static_cast<uint32_t>(INetFirewallService::UPDATE_CAPTURE_CONFIG):
                lastToken = data.ReadRemoteObject();
                data.ReadUint64(lastKey);
                NetsysNative::Unmarshalling(data, lastConfig);
                return WriteGenericResult(reply);
            case static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION):
            case static_cast<uint32_t>(INetFirewallService::START_CAPTURE):
            case static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE):
                return HandleLifecycleRequest(code, data, reply);
            case static_cast<uint32_t>(INetFirewallService::GET_CAPTURE_STATS):
                return HandleStatsRequest(data, reply);
            default:
                break;
        }
        WriteGenericResult(reply);
        return sendRet;
    }

    int32_t HandleCreateRequest(MessageParcel &data, MessageParcel &reply)
    {
        NetsysNative::Unmarshalling(data, lastConfig);
        lastToken = data.ReadRemoteObject();
        data.ReadUint64(lastKey);
        if (sendRet != ERR_NONE) {
            return sendRet;
        }
        if (!writeResult) {
            return ERR_NONE;
        }
        reply.WriteInt32(result);
        if (result == NETMANAGER_SUCCESS && writeFd && sourceFd >= 0) {
            reply.WriteFileDescriptor(sourceFd);
        }
        return sendRet;
    }

    int32_t HandleLifecycleRequest(uint32_t code, MessageParcel &data, MessageParcel &reply)
    {
        lastToken = data.ReadRemoteObject();
        data.ReadUint64(lastKey);
        if (code != static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION)) {
            return WriteGenericResult(reply);
        }
        ++destroyRequestCount;
        if (sendRet != ERR_NONE) {
            return sendRet;
        }
        if (!writeResult) {
            return ERR_NONE;
        }
        if (destroyHasScriptedResult) {
            reply.WriteInt32(destroyResult);
        } else {
            reply.WriteInt32(result);
        }
        return sendRet;
    }

    int32_t HandleStatsRequest(MessageParcel &data, MessageParcel &reply)
    {
        lastToken = data.ReadRemoteObject();
        data.ReadUint64(lastKey);
        if (sendRet != ERR_NONE) {
            return sendRet;
        }
        if (!writeResult) {
            return ERR_NONE;
        }
        reply.WriteInt32(result);
        if (result == NETMANAGER_SUCCESS) {
            if (writeStats) {
                NetsysNative::Marshalling(reply, statsValue);
            }
        }
        return sendRet;
    }

    bool IsProxyObject() const override
    {
        return true;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool IsObjectDead() const override
    {
        return false;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        (void)parcel;
        return true;
    }

    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        (void)fd;
        (void)args;
        return 0;
    }

    void Reset()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sendCalls = 0;
        destroyRequestCount = 0;
        lastCode = 0;
        lastKey = 0;
        lastConfig = {};
        lastToken = nullptr;
        sendRet = ERR_NONE;
        result = NETMANAGER_SUCCESS;
        writeResult = true;
        writeFd = true;
        sourceFd = INVALID_FD;
        destroyHasScriptedResult = false;
        destroyResult = NETMANAGER_SUCCESS;
        writeStats = true;
        statsValue = { DEFAULT_STATS_PACKETS, DEFAULT_STATS_BYTES, DEFAULT_STATS_DROPPED };
    }

    int32_t WriteGenericResult(MessageParcel &reply)
    {
        if (sendRet != ERR_NONE) {
            return sendRet;
        }
        if (!writeResult) {
            return ERR_NONE;
        }
        reply.WriteInt32(result);
        return sendRet;
    }

    std::mutex mutex_;
    int sendCalls = 0;
    int destroyRequestCount = 0;
    uint32_t lastCode = 0;
    uint64_t lastKey = 0;
    NetsysNative::CaptureSessionConfig lastConfig {};
    sptr<IRemoteObject> lastToken = nullptr;
    int32_t sendRet = ERR_NONE;
    int32_t result = NETMANAGER_SUCCESS;
    bool writeResult = true;
    bool writeFd = true;
    int32_t sourceFd = INVALID_FD;
    bool destroyHasScriptedResult = false;
    int32_t destroyResult = NETMANAGER_SUCCESS;
    bool writeStats = true;
    NetsysNative::CaptureStats statsValue { DEFAULT_STATS_PACKETS, DEFAULT_STATS_BYTES, DEFAULT_STATS_DROPPED };
};

class CaptureProxyTest : public testing::Test {
public:
    void SetUp() override
    {
        remote_ = new CaptureMockRemote();
        remote_->Reset();
        sourceFd_ = open("/dev/null", O_RDONLY);
        ASSERT_GE(sourceFd_, 0);
        token_ = new IPCObjectStub(u"proxy_token");
    }

    void TearDown() override
    {
        remote_->Reset();
        if (sourceFd_ >= 0) {
            close(sourceFd_);
            sourceFd_ = INVALID_FD;
        }
    }

    sptr<CaptureMockRemote> remote_;
    sptr<IRemoteObject> token_;
    int32_t sourceFd_ = INVALID_FD;
};

HWTEST_F(CaptureProxyTest, ProxyCreateInvalidAndNullRemote001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    int32_t ringbufFd = NON_EMPTY_FD;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), nullptr, TEST_KEY, ringbufFd),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, 0, ringbufFd),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(remote_->sendCalls, 0);

    sptr<NetFirewallProxy> nullProxy = new (std::nothrow) NetFirewallProxy(nullptr);
    ASSERT_NE(nullProxy, nullptr);
    EXPECT_EQ(nullProxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(nullProxy->CaptureConfigUpdate(token_, TEST_KEY, MakeCaptureConfig()),
        NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(nullProxy->CaptureSessionDestroy(token_, TEST_KEY), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(nullProxy->CaptureStart(token_, TEST_KEY), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    EXPECT_EQ(nullProxy->CaptureStop(token_, TEST_KEY), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
    NetsysNative::CaptureStats stats;
    EXPECT_EQ(nullProxy->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL);
}

HWTEST_F(CaptureProxyTest, ProxyCreateSuccess001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    remote_->sourceFd = sourceFd_;
    auto config = MakeCaptureConfig();
    config.snaplen = TEST_SNAPLEN_256;
    int32_t ringbufFd = INVALID_FD;
    EXPECT_EQ(proxy->CaptureSessionCreate(config, token_, TEST_KEY, ringbufFd),
        NETMANAGER_SUCCESS);
    EXPECT_GE(ringbufFd, 0);
    EXPECT_EQ(remote_->lastCode, static_cast<uint32_t>(INetFirewallService::CREATE_CAPTURE_SESSION));
    EXPECT_EQ(remote_->lastKey, TEST_KEY);
    EXPECT_EQ(remote_->lastToken.GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(remote_->lastConfig.snaplen, TEST_SNAPLEN_256);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
}

HWTEST_F(CaptureProxyTest, ProxyCreateFailureBranches001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    remote_->sourceFd = sourceFd_;
    int32_t ringbufFd = INVALID_FD;

    remote_->sendRet = TEST_ERROR_SEND_CREATE;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        TEST_ERROR_SEND_CREATE);
    remote_->sendRet = ERR_NONE;

    remote_->writeResult = false;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    EXPECT_EQ(remote_->destroyRequestCount, 1);
    remote_->writeResult = true;

    remote_->result = TEST_ERROR_GENERIC_5;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        TEST_ERROR_GENERIC_5);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(remote_->destroyRequestCount, 1);
}

HWTEST_F(CaptureProxyTest, ProxyCreateFdFailureRollsBackSession001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    remote_->sourceFd = sourceFd_;
    remote_->writeFd = false;

    int32_t ringbufFd = PREEXISTING_FD;
    remote_->destroyHasScriptedResult = true;
    remote_->destroyResult = NETMANAGER_SUCCESS;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(remote_->destroyRequestCount, 1);
    EXPECT_EQ(remote_->lastCode, static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION));
    EXPECT_EQ(remote_->lastKey, TEST_KEY);
    EXPECT_EQ(remote_->lastToken.GetRefPtr(), token_.GetRefPtr());

    ringbufFd = PREEXISTING_FD;
    remote_->destroyResult = NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(remote_->destroyRequestCount, EXPECTED_CALLS_TWO);

    ringbufFd = PREEXISTING_FD;
    remote_->destroyResult = TEST_ERROR_DESTROY_SCRIPTED;
    EXPECT_EQ(proxy->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_EXT_ERR_CAPTURE_RESOURCE);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(remote_->destroyRequestCount, EXPECTED_CALLS_THREE);
}

HWTEST_F(CaptureProxyTest, ProxyConfigUpdateBranches001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    auto config = MakeCaptureConfig();
    config.snaplen = TEST_SNAPLEN_512;
    EXPECT_EQ(proxy->CaptureConfigUpdate(nullptr, TEST_KEY, config), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(proxy->CaptureConfigUpdate(token_, 0, config), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(remote_->sendCalls, 0);
    EXPECT_EQ(proxy->CaptureConfigUpdate(token_, TEST_KEY, config), NETMANAGER_SUCCESS);
    EXPECT_EQ(remote_->lastCode, static_cast<uint32_t>(INetFirewallService::UPDATE_CAPTURE_CONFIG));
    EXPECT_EQ(remote_->lastKey, TEST_KEY);
    EXPECT_EQ(remote_->lastToken.GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(remote_->lastConfig.snaplen, TEST_SNAPLEN_512);

    remote_->result = NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    EXPECT_EQ(proxy->CaptureConfigUpdate(token_, TEST_KEY, config), NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    remote_->result = NETMANAGER_SUCCESS;

    remote_->writeResult = false;
    EXPECT_EQ(proxy->CaptureConfigUpdate(token_, TEST_KEY, config), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->writeResult = true;

    remote_->sendRet = TEST_ERROR_SEND_UPDATE;
    EXPECT_EQ(proxy->CaptureConfigUpdate(token_, TEST_KEY, config), TEST_ERROR_SEND_UPDATE);
    remote_->sendRet = ERR_NONE;
}

HWTEST_F(CaptureProxyTest, ProxyTokenKeyRequestBranches001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    using TokenKeyMethod = int32_t (INetFirewallService::*)(const sptr<IRemoteObject> &, uint64_t);
    const std::vector<std::pair<uint32_t, TokenKeyMethod>> methods = {
        { static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION),
            &INetFirewallService::CaptureSessionDestroy },
        { static_cast<uint32_t>(INetFirewallService::START_CAPTURE), &INetFirewallService::CaptureStart },
        { static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE), &INetFirewallService::CaptureStop },
    };
    for (const auto &item : methods) {
        const int32_t sendCallsBefore = remote_->sendCalls;
        EXPECT_EQ((proxy.get()->*item.second)(nullptr, TEST_KEY), NETMANAGER_ERR_INVALID_PARAMETER);
        EXPECT_EQ((proxy.get()->*item.second)(token_, 0), NETMANAGER_ERR_INVALID_PARAMETER);
        EXPECT_EQ(remote_->sendCalls, sendCallsBefore);
        EXPECT_EQ((proxy.get()->*item.second)(token_, TEST_KEY), NETMANAGER_SUCCESS);
        EXPECT_EQ(remote_->lastCode, item.first);
        EXPECT_EQ(remote_->lastKey, TEST_KEY);
        EXPECT_EQ(remote_->lastToken.GetRefPtr(), token_.GetRefPtr());

        remote_->result = TEST_ERROR_GENERIC_3;
        EXPECT_EQ((proxy.get()->*item.second)(token_, TEST_KEY), TEST_ERROR_GENERIC_3);
        remote_->result = NETMANAGER_SUCCESS;

        remote_->writeResult = false;
        EXPECT_EQ((proxy.get()->*item.second)(token_, TEST_KEY), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
        remote_->writeResult = true;

        remote_->sendRet = TEST_ERROR_SEND_TOKEN_KEY;
        EXPECT_EQ((proxy.get()->*item.second)(token_, TEST_KEY), TEST_ERROR_SEND_TOKEN_KEY);
        remote_->sendRet = ERR_NONE;
    }
}

HWTEST_F(CaptureProxyTest, ProxyGetStatsBranches001, TestSize.Level1)
{
    auto proxy = std::make_shared<NetFirewallProxy>(remote_);
    remote_->statsValue = { PROXY_STATS_PACKETS, PROXY_STATS_BYTES, PROXY_STATS_DROPPED };
    NetsysNative::CaptureStats stats;
    const int32_t sendCallsBefore = remote_->sendCalls;
    EXPECT_EQ(proxy->CaptureGetStats(nullptr, TEST_KEY, stats), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(proxy->CaptureGetStats(token_, 0, stats), NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(remote_->sendCalls, sendCallsBefore);
    EXPECT_EQ(proxy->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_SUCCESS);
    EXPECT_EQ(stats.packetsCaptured, PROXY_STATS_PACKETS);
    EXPECT_EQ(stats.bytesCaptured, PROXY_STATS_BYTES);
    EXPECT_EQ(stats.packetsDropped, PROXY_STATS_DROPPED);
    EXPECT_EQ(remote_->lastCode, static_cast<uint32_t>(INetFirewallService::GET_CAPTURE_STATS));
    EXPECT_EQ(remote_->lastKey, TEST_KEY);
    EXPECT_EQ(remote_->lastToken.GetRefPtr(), token_.GetRefPtr());

    remote_->result = NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    stats.packetsCaptured = STUB_RESET_STATS_PACKETS;
    EXPECT_EQ(proxy->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);
    EXPECT_EQ(stats.packetsCaptured, 0u);

    remote_->result = NETMANAGER_SUCCESS;
    remote_->writeStats = false;
    EXPECT_EQ(proxy->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->writeStats = true;

    remote_->writeResult = false;
    EXPECT_EQ(proxy->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_EXT_ERR_READ_DATA_FAIL);
    remote_->writeResult = true;

    remote_->sendRet = TEST_ERROR_SEND_STATS;
    EXPECT_EQ(proxy->CaptureGetStats(token_, TEST_KEY, stats), TEST_ERROR_SEND_STATS);
    remote_->sendRet = ERR_NONE;
}

class FakeClientCaptureProxy : public NetFirewallProxy {
public:
    explicit FakeClientCaptureProxy(const sptr<IRemoteObject> &impl) : NetFirewallProxy(impl) {}

    int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) override
    {
        (void)config;
        ++createCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        lastOpenFd = createOpenFd ? open("/dev/null", O_RDONLY) : INVALID_FD;
        ringbufFd = lastOpenFd;
        return createRet;
    }

    int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) override
    {
        ++updateCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        lastConfig = config;
        return updateRet;
    }

    int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++destroyCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return destroyRet;
    }

    int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++startCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return startRet;
    }

    int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++stopCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return stopRet;
    }

    int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) override
    {
        ++statsCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        stats = statsValue;
        return statsRet;
    }

    int createCalls = 0;
    int updateCalls = 0;
    int destroyCalls = 0;
    int startCalls = 0;
    int stopCalls = 0;
    int statsCalls = 0;
    int32_t createRet = NETMANAGER_SUCCESS;
    int32_t updateRet = NETMANAGER_SUCCESS;
    int32_t destroyRet = NETMANAGER_SUCCESS;
    int32_t startRet = NETMANAGER_SUCCESS;
    int32_t stopRet = NETMANAGER_SUCCESS;
    int32_t statsRet = NETMANAGER_SUCCESS;
    bool createOpenFd = true;
    int32_t lastOpenFd = INVALID_FD;
    uint64_t lastKey = 0;
    NetsysNative::CaptureSessionConfig lastConfig {};
    NetsysNative::CaptureStats statsValue { CLIENT_STATS_PACKETS, CLIENT_STATS_BYTES, CLIENT_STATS_DROPPED };
    sptr<IRemoteObject> lastToken = nullptr;
};

class CaptureClientTest : public testing::Test {
public:
    void SetUp() override
    {
        remote_ = new CaptureMockRemote();
        remote_->Reset();
        service_ = new FakeClientCaptureProxy(remote_);
        client_ = std::make_shared<NetFirewallClient>();
        client_->netfirewallService_ = service_;
    }

    void TearDown() override
    {
        client_->netfirewallService_ = nullptr;
        client_->captureClientToken_ = nullptr;
    }

    sptr<CaptureMockRemote> remote_;
    sptr<FakeClientCaptureProxy> service_;
    std::shared_ptr<NetFirewallClient> client_;
};

HWTEST_F(CaptureClientTest, ClientCaptureCreateSuccessAndToken001, TestSize.Level1)
{
    auto config = MakeCaptureConfig();
    int32_t ringbufFd = INVALID_FD;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY, ringbufFd), NETMANAGER_SUCCESS);
    EXPECT_GE(ringbufFd, 0);
    EXPECT_EQ(service_->createCalls, 1);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_NE(service_->lastToken, nullptr);
    auto token = client_->captureClientToken_;
    EXPECT_NE(token, nullptr);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
    ringbufFd = INVALID_FD;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY_OTHER, ringbufFd), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), token.GetRefPtr());
    EXPECT_EQ(client_->GetCaptureClientToken().GetRefPtr(), token.GetRefPtr());
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
}

HWTEST_F(CaptureClientTest, ClientCaptureCreateInvalidResults001, TestSize.Level1)
{
    auto config = MakeCaptureConfig();
    int32_t ringbufFd = INVALID_FD;

    service_->createOpenFd = false;
    service_->destroyRet = NETMANAGER_SUCCESS;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY, ringbufFd), NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(service_->destroyCalls, 1);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), client_->captureClientToken_.GetRefPtr());

    service_->destroyRet = NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY, ringbufFd), NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(service_->destroyCalls, EXPECTED_CALLS_TWO);

    service_->destroyRet = TEST_ERROR_DESTROY;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY, ringbufFd), NETMANAGER_ERR_INTERNAL);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(service_->destroyCalls, EXPECTED_CALLS_THREE);

    service_->createOpenFd = true;
    service_->createRet = TEST_ERROR_CREATE;
    EXPECT_EQ(client_->CaptureSessionCreate(config, TEST_KEY, ringbufFd), TEST_ERROR_CREATE);
    EXPECT_EQ(ringbufFd, INVALID_FD);
    EXPECT_EQ(service_->destroyCalls, EXPECTED_CALLS_FOUR);
    EXPECT_GE(service_->lastOpenFd, 0);
    errno = 0;
    EXPECT_EQ(fcntl(service_->lastOpenFd, F_GETFD), -1);
    EXPECT_EQ(errno, EBADF);
}

HWTEST_F(CaptureClientTest, ClientCaptureForwardingBindsProcessToken001, TestSize.Level1)
{
    auto config = MakeCaptureConfig();
    config.snaplen = TEST_SNAPLEN_777;
    auto boundToken = client_->GetCaptureClientToken();
    ASSERT_NE(boundToken, nullptr);

    // The facade binds its singleton process token for every follow-up operation.
    EXPECT_EQ(client_->CaptureConfigUpdate(TEST_KEY, config), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->updateCalls, 1);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), boundToken.GetRefPtr());
    EXPECT_EQ(service_->lastConfig.snaplen, TEST_SNAPLEN_777);
    service_->updateRet = TEST_ERROR_UPDATE_CLIENT;
    EXPECT_EQ(client_->CaptureConfigUpdate(TEST_KEY, config), TEST_ERROR_UPDATE_CLIENT);
    service_->updateRet = NETMANAGER_SUCCESS;

    EXPECT_EQ(client_->CaptureStart(TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->startCalls, 1);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), boundToken.GetRefPtr());
    service_->startRet = TEST_ERROR_GENERIC_3;
    EXPECT_EQ(client_->CaptureStart(TEST_KEY), TEST_ERROR_GENERIC_3);
    service_->startRet = NETMANAGER_SUCCESS;

    EXPECT_EQ(client_->CaptureStop(TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->stopCalls, 1);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), boundToken.GetRefPtr());
    service_->stopRet = TEST_ERROR_STOP_CLIENT;
    EXPECT_EQ(client_->CaptureStop(TEST_KEY), TEST_ERROR_STOP_CLIENT);
    service_->stopRet = NETMANAGER_SUCCESS;

    EXPECT_EQ(client_->CaptureSessionDestroy(TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->destroyCalls, 1);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), boundToken.GetRefPtr());
    service_->destroyRet = TEST_ERROR_GENERIC_5;
    EXPECT_EQ(client_->CaptureSessionDestroy(TEST_KEY), TEST_ERROR_GENERIC_5);
    service_->destroyRet = NETMANAGER_SUCCESS;

    NetsysNative::CaptureStats stats;
    EXPECT_EQ(client_->CaptureGetStats(TEST_KEY, stats), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->statsCalls, 1);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), boundToken.GetRefPtr());
    EXPECT_EQ(stats.packetsCaptured, CLIENT_STATS_PACKETS);
    service_->statsRet = TEST_ERROR_GENERIC_6;
    EXPECT_EQ(client_->CaptureGetStats(TEST_KEY, stats), TEST_ERROR_GENERIC_6);
    service_->statsRet = NETMANAGER_SUCCESS;
}

class CaptureStubService : public MockNetFirewallServiceStub {
public:
    int32_t CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
        const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd) override
    {
        ++createCalls;
        lastConfig = config;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        ringbufFd = (createRet == NETMANAGER_SUCCESS && createUseFd) ? open("/dev/null", O_RDONLY) : INVALID_FD;
        return createRet;
    }

    int32_t CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        const NetsysNative::CaptureSessionConfig &config) override
    {
        ++updateCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        lastConfig = config;
        return updateRet;
    }

    int32_t CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++destroyCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return destroyRet;
    }

    int32_t CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++startCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return startRet;
    }

    int32_t CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey) override
    {
        ++stopCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        return stopRet;
    }

    int32_t CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
        NetsysNative::CaptureStats &stats) override
    {
        ++statsCalls;
        lastToken = clientToken;
        lastKey = clientSessionKey;
        stats = statsValue;
        return statsRet;
    }

    int createCalls = 0;
    int updateCalls = 0;
    int destroyCalls = 0;
    int startCalls = 0;
    int stopCalls = 0;
    int statsCalls = 0;
    int32_t createRet = NETMANAGER_SUCCESS;
    int32_t updateRet = NETMANAGER_SUCCESS;
    int32_t destroyRet = NETMANAGER_SUCCESS;
    int32_t startRet = NETMANAGER_SUCCESS;
    int32_t stopRet = NETMANAGER_SUCCESS;
    int32_t statsRet = NETMANAGER_SUCCESS;
    bool createUseFd = true;
    uint64_t lastKey = 0;
    NetsysNative::CaptureSessionConfig lastConfig {};
    NetsysNative::CaptureStats statsValue { STUB_STATS_PACKETS, STUB_STATS_BYTES, STUB_STATS_DROPPED };
    sptr<IRemoteObject> lastToken = nullptr;
};

class CaptureStubTest : public testing::Test {
public:
    void SetUp() override
    {
        service_ = new CaptureStubService();
        token_ = new IPCObjectStub(u"stub_capture_token");
    }

    void TearDown() override
    {
        service_ = nullptr;
        token_ = nullptr;
    }

    // OnRemoteRequest 会先消费 InterfaceToken，handler 本身不再读；直调 handler 的用例
    // 必须构造不带 token 的报文（默认 false），否则首字段被当成 config/token 解析，
    // 返回 ERR_FLATTEN_OBJECT。
    bool WriteCreateData(MessageParcel &data, const sptr<IRemoteObject> &token, uint64_t key,
        bool writeInterfaceToken = false)
    {
        return (!writeInterfaceToken || data.WriteInterfaceToken(NetFirewallStub::GetDescriptor())) &&
               NetsysNative::Marshalling(data, MakeCaptureConfig()) &&
               data.WriteRemoteObject(token.GetRefPtr()) &&
               data.WriteUint64(key);
    }

    bool WriteTokenKeyData(MessageParcel &data, const sptr<IRemoteObject> &token, uint64_t key,
        bool writeInterfaceToken = false)
    {
        return (!writeInterfaceToken || data.WriteInterfaceToken(NetFirewallStub::GetDescriptor())) &&
               data.WriteRemoteObject(token.GetRefPtr()) &&
               data.WriteUint64(key);
    }

    void ExpectCreateDispatch(MessageOption &option)
    {
        MessageParcel createData;
        ASSERT_TRUE(WriteCreateData(createData, token_, TEST_KEY, true));
        MessageParcel createReply;
        EXPECT_EQ(service_->OnRemoteRequest(
            static_cast<uint32_t>(INetFirewallService::CREATE_CAPTURE_SESSION), createData, createReply, option),
            NETMANAGER_SUCCESS);
        int32_t result = INVALID_RESULT;
        ASSERT_TRUE(createReply.ReadInt32(result));
        EXPECT_EQ(result, NETMANAGER_SUCCESS);
        int32_t fd = createReply.ReadFileDescriptor();
        EXPECT_GE(fd, 0);
        if (fd >= 0) {
            close(fd);
        }
    }

    void ExpectTokenKeyCodeDispatches(MessageOption &option)
    {
        const uint32_t keyCodes[] = {
            static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION),
            static_cast<uint32_t>(INetFirewallService::START_CAPTURE),
            static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE),
            static_cast<uint32_t>(INetFirewallService::UPDATE_CAPTURE_CONFIG),
        };
        for (uint32_t code : keyCodes) {
            MessageParcel data;
            ASSERT_TRUE(WriteTokenKeyData(data, token_, TEST_KEY, true));
            if (code == static_cast<uint32_t>(INetFirewallService::UPDATE_CAPTURE_CONFIG)) {
                ASSERT_TRUE(NetsysNative::Marshalling(data, MakeCaptureConfig()));
            }
            MessageParcel localReply;
            EXPECT_EQ(service_->OnRemoteRequest(code, data, localReply, option), NETMANAGER_SUCCESS);
            int32_t result = INVALID_RESULT;
            ASSERT_TRUE(localReply.ReadInt32(result));
            EXPECT_EQ(result, NETMANAGER_SUCCESS);
            EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
        }
        EXPECT_EQ(service_->destroyCalls, 1);
        EXPECT_EQ(service_->startCalls, 1);
        EXPECT_EQ(service_->stopCalls, 1);
        EXPECT_EQ(service_->updateCalls, 1);
    }

    void ExpectStatsDispatch(MessageOption &option)
    {
        MessageParcel statsData;
        ASSERT_TRUE(WriteTokenKeyData(statsData, token_, TEST_KEY, true));
        MessageParcel statsReply;
        EXPECT_EQ(service_->OnRemoteRequest(
            static_cast<uint32_t>(INetFirewallService::GET_CAPTURE_STATS), statsData, statsReply, option),
            NETMANAGER_SUCCESS);
        int32_t result = INVALID_RESULT;
        ASSERT_TRUE(statsReply.ReadInt32(result));
        EXPECT_EQ(result, NETMANAGER_SUCCESS);
        NetsysNative::CaptureStats stats;
        ASSERT_TRUE(NetsysNative::Unmarshalling(statsReply, stats));
        EXPECT_EQ(service_->statsCalls, 1);
        EXPECT_EQ(service_->createCalls, 1);
        EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
    }

    sptr<CaptureStubService> service_;
    sptr<IRemoteObject> token_;
};

HWTEST_F(CaptureStubTest, StubCreateHandlerBranches001, TestSize.Level1)
{
    MessageParcel empty;
    MessageParcel reply;
    EXPECT_EQ(service_->OnCaptureSessionCreate(empty, reply), ERR_FLATTEN_OBJECT);

    MessageParcel noToken;
    NetsysNative::Marshalling(noToken, MakeCaptureConfig());
    EXPECT_EQ(service_->OnCaptureSessionCreate(noToken, reply), ERR_FLATTEN_OBJECT);

    MessageParcel zeroKey;
    ASSERT_TRUE(NetsysNative::Marshalling(zeroKey, MakeCaptureConfig()));
    ASSERT_TRUE(zeroKey.WriteRemoteObject(token_.GetRefPtr()));
    ASSERT_TRUE(zeroKey.WriteUint64(0));
    EXPECT_EQ(service_->OnCaptureSessionCreate(zeroKey, reply), ERR_FLATTEN_OBJECT);

    service_->createRet = TEST_ERROR_GENERIC_5;
    MessageParcel failedData;
    ASSERT_TRUE(WriteCreateData(failedData, token_, TEST_KEY));
    MessageParcel failedReply;
    EXPECT_EQ(service_->OnCaptureSessionCreate(failedData, failedReply), NETMANAGER_SUCCESS);
    int32_t result = 1;
    ASSERT_TRUE(failedReply.ReadInt32(result));
    EXPECT_EQ(result, TEST_ERROR_GENERIC_5);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());

    service_->createRet = NETMANAGER_SUCCESS;
    MessageParcel successData;
    ASSERT_TRUE(WriteCreateData(successData, token_, TEST_KEY));
    MessageParcel successReply;
    EXPECT_EQ(service_->OnCaptureSessionCreate(successData, successReply), NETMANAGER_SUCCESS);
    ASSERT_TRUE(successReply.ReadInt32(result));
    EXPECT_EQ(result, NETMANAGER_SUCCESS);
    int32_t fd = successReply.ReadFileDescriptor();
    EXPECT_GE(fd, 0);
    if (fd >= 0) {
        close(fd);
    }
}

HWTEST_F(CaptureStubTest, StubCreateHandlerWriteFdFailureRollbacks001, TestSize.Level1)
{
    service_->createUseFd = false;
    MessageParcel data;
    ASSERT_TRUE(WriteCreateData(data, token_, TEST_KEY));
    MessageParcel reply;
    EXPECT_EQ(service_->OnCaptureSessionCreate(data, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->destroyCalls, 1);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
}

HWTEST_F(CaptureStubTest, StubTokenKeyHandlersBranches001, TestSize.Level1)
{
    MessageParcel empty;
    MessageParcel reply;
    EXPECT_EQ(service_->OnCaptureSessionDestroy(empty, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStart(empty, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStop(empty, reply), ERR_FLATTEN_OBJECT);

    MessageParcel keyOnly;
    ASSERT_TRUE(keyOnly.WriteUint64(TEST_KEY));
    EXPECT_EQ(service_->OnCaptureSessionDestroy(keyOnly, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStart(keyOnly, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStop(keyOnly, reply), ERR_FLATTEN_OBJECT);

    MessageParcel tokenOnly;
    ASSERT_TRUE(tokenOnly.WriteRemoteObject(token_.GetRefPtr()));
    EXPECT_EQ(service_->OnCaptureSessionDestroy(tokenOnly, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStart(tokenOnly, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStop(tokenOnly, reply), ERR_FLATTEN_OBJECT);

    MessageParcel zeroKey;
    ASSERT_TRUE(zeroKey.WriteRemoteObject(token_.GetRefPtr()));
    ASSERT_TRUE(zeroKey.WriteUint64(0));
    EXPECT_EQ(service_->OnCaptureSessionDestroy(zeroKey, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStart(zeroKey, reply), ERR_FLATTEN_OBJECT);
    EXPECT_EQ(service_->OnCaptureStop(zeroKey, reply), ERR_FLATTEN_OBJECT);
}

HWTEST_F(CaptureStubTest, StubTokenKeyHandlersForward001, TestSize.Level1)
{
    auto runKeyHandler = [this](uint32_t code, int32_t serviceRet) {
        service_->destroyRet = code == static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION)
            ? serviceRet : NETMANAGER_SUCCESS;
        service_->startRet = code == static_cast<uint32_t>(INetFirewallService::START_CAPTURE)
            ? serviceRet : NETMANAGER_SUCCESS;
        service_->stopRet = code == static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE)
            ? serviceRet : NETMANAGER_SUCCESS;
        MessageParcel data;
        ASSERT_TRUE(WriteTokenKeyData(data, token_, TEST_KEY));
        MessageParcel localReply;
        int32_t handlerRet = NETMANAGER_EXT_ERR_INTERNAL;
        if (code == static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION)) {
            handlerRet = service_->OnCaptureSessionDestroy(data, localReply);
        } else if (code == static_cast<uint32_t>(INetFirewallService::START_CAPTURE)) {
            handlerRet = service_->OnCaptureStart(data, localReply);
        } else {
            handlerRet = service_->OnCaptureStop(data, localReply);
        }
        EXPECT_EQ(handlerRet, NETMANAGER_SUCCESS);
        int32_t result = 1;
        ASSERT_TRUE(localReply.ReadInt32(result));
        EXPECT_EQ(result, serviceRet);
        EXPECT_EQ(service_->lastKey, TEST_KEY);
        EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
    };

    const uint32_t codes[] = {
        static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION),
        static_cast<uint32_t>(INetFirewallService::START_CAPTURE),
        static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE),
    };
    for (uint32_t code : codes) {
        runKeyHandler(code, NETMANAGER_SUCCESS);
        runKeyHandler(code, TEST_ERROR_GENERIC_6);
    }
    EXPECT_EQ(service_->destroyCalls, EXPECTED_CALLS_TWO);
    EXPECT_EQ(service_->startCalls, EXPECTED_CALLS_TWO);
    EXPECT_EQ(service_->stopCalls, EXPECTED_CALLS_TWO);
}

HWTEST_F(CaptureStubTest, StubUpdateHandlerBranches001, TestSize.Level1)
{
    MessageParcel empty;
    MessageParcel reply;
    EXPECT_EQ(service_->OnCaptureConfigUpdate(empty, reply), ERR_FLATTEN_OBJECT);

    MessageParcel keyOnly;
    ASSERT_TRUE(keyOnly.WriteUint64(TEST_KEY));
    EXPECT_EQ(service_->OnCaptureConfigUpdate(keyOnly, reply), ERR_FLATTEN_OBJECT);

    MessageParcel tokenOnly;
    ASSERT_TRUE(tokenOnly.WriteRemoteObject(token_.GetRefPtr()));
    ASSERT_TRUE(NetsysNative::Marshalling(tokenOnly, MakeCaptureConfig()));
    EXPECT_EQ(service_->OnCaptureConfigUpdate(tokenOnly, reply), ERR_FLATTEN_OBJECT);

    MessageParcel zeroKey;
    ASSERT_TRUE(zeroKey.WriteRemoteObject(token_.GetRefPtr()));
    ASSERT_TRUE(zeroKey.WriteUint64(0));
    ASSERT_TRUE(NetsysNative::Marshalling(zeroKey, MakeCaptureConfig()));
    EXPECT_EQ(service_->OnCaptureConfigUpdate(zeroKey, reply), ERR_FLATTEN_OBJECT);

    service_->updateRet = TEST_ERROR_UPDATE;
    MessageParcel failData;
    ASSERT_TRUE(WriteTokenKeyData(failData, token_, TEST_KEY));
    ASSERT_TRUE(NetsysNative::Marshalling(failData, MakeCaptureConfig()));
    MessageParcel failReply;
    EXPECT_EQ(service_->OnCaptureConfigUpdate(failData, failReply), NETMANAGER_SUCCESS);
    int32_t result = 1;
    ASSERT_TRUE(failReply.ReadInt32(result));
    EXPECT_EQ(result, TEST_ERROR_UPDATE);

    service_->updateRet = NETMANAGER_SUCCESS;
    MessageParcel data;
    auto config = MakeCaptureConfig();
    config.snaplen = TEST_SNAPLEN_900;
    ASSERT_TRUE(WriteTokenKeyData(data, token_, TEST_KEY_OTHER));
    ASSERT_TRUE(NetsysNative::Marshalling(data, config));
    MessageParcel successReply;
    EXPECT_EQ(service_->OnCaptureConfigUpdate(data, successReply), NETMANAGER_SUCCESS);
    ASSERT_TRUE(successReply.ReadInt32(result));
    EXPECT_EQ(result, NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->lastKey, TEST_KEY_OTHER);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(service_->lastConfig.snaplen, TEST_SNAPLEN_900);
}

HWTEST_F(CaptureStubTest, StubGetStatsHandlerBranches001, TestSize.Level1)
{
    MessageParcel empty;
    MessageParcel reply;
    EXPECT_EQ(service_->OnCaptureGetStats(empty, reply), ERR_FLATTEN_OBJECT);

    MessageParcel tokenOnly;
    ASSERT_TRUE(tokenOnly.WriteRemoteObject(token_.GetRefPtr()));
    EXPECT_EQ(service_->OnCaptureGetStats(tokenOnly, reply), ERR_FLATTEN_OBJECT);

    MessageParcel zeroKey;
    ASSERT_TRUE(zeroKey.WriteRemoteObject(token_.GetRefPtr()));
    ASSERT_TRUE(zeroKey.WriteUint64(0));
    EXPECT_EQ(service_->OnCaptureGetStats(zeroKey, reply), ERR_FLATTEN_OBJECT);

    service_->statsRet = NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND;
    MessageParcel failData;
    ASSERT_TRUE(WriteTokenKeyData(failData, token_, TEST_KEY));
    MessageParcel failReply;
    EXPECT_EQ(service_->OnCaptureGetStats(failData, failReply), NETMANAGER_SUCCESS);
    int32_t result = 1;
    ASSERT_TRUE(failReply.ReadInt32(result));
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_CAPTURE_NOT_FOUND);

    service_->statsRet = NETMANAGER_SUCCESS;
    service_->statsValue = { STUB_HANDLER_STATS_PACKETS, STUB_HANDLER_STATS_BYTES,
        STUB_HANDLER_STATS_DROPPED };
    MessageParcel data;
    ASSERT_TRUE(WriteTokenKeyData(data, token_, TEST_KEY));
    MessageParcel successReply;
    EXPECT_EQ(service_->OnCaptureGetStats(data, successReply), NETMANAGER_SUCCESS);
    ASSERT_TRUE(successReply.ReadInt32(result));
    EXPECT_EQ(result, NETMANAGER_SUCCESS);
    NetsysNative::CaptureStats stats;
    ASSERT_TRUE(NetsysNative::Unmarshalling(successReply, stats));
    EXPECT_EQ(stats.packetsCaptured, STUB_HANDLER_STATS_PACKETS);
    EXPECT_EQ(stats.bytesCaptured, STUB_HANDLER_STATS_BYTES);
    EXPECT_EQ(stats.packetsDropped, STUB_HANDLER_STATS_DROPPED);
    EXPECT_EQ(service_->lastKey, TEST_KEY);
    EXPECT_EQ(service_->lastToken.GetRefPtr(), token_.GetRefPtr());
}

HWTEST_F(CaptureStubTest, StubOnRemoteRequestDispatchesCaptureCommands001, TestSize.Level1)
{
    NetManagerExtAccessToken accessToken;
    MessageOption option;
    ExpectCreateDispatch(option);
    ExpectTokenKeyCodeDispatches(option);
    ExpectStatsDispatch(option);
}

class ServiceCaptureToken : public IRemoteObject {
public:
    ServiceCaptureToken() : IRemoteObject(u"service_capture_token") {}
    ~ServiceCaptureToken() override = default;

    int32_t GetObjectRefCount() override
    {
        return 1;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        (void)code;
        (void)data;
        (void)reply;
        (void)option;
        return 0;
    }

    bool IsProxyObject() const override
    {
        return false;
    }

    bool IsObjectDead() const override
    {
        return false;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        ++addCalls;
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        ++removeCalls;
        return true;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        (void)parcel;
        return true;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        (void)fd;
        (void)args;
        return 0;
    }

    int addCalls = 0;
    int removeCalls = 0;
};

class CaptureServiceTest : public testing::Test {
public:
    void SetUp() override
    {
        ResetMockNetsysCapture();
        service_ = DelayedSingleton<NetFirewallService>::GetInstance();
        token_ = new ServiceCaptureToken();
    }

    void TearDown() override
    {
        SetMockCaptureDestroyResult(NETMANAGER_SUCCESS);
        SetMockCaptureCreateOutput(true);
        SetMockCaptureCreateResult(NETMANAGER_SUCCESS);
        ResetMockNetsysCapture();
        token_ = nullptr;
    }

    std::shared_ptr<NetFirewallService> service_;
    sptr<ServiceCaptureToken> token_;
};

HWTEST_F(CaptureServiceTest, ServiceCaptureCreateRejectsNegativeCallingUid001, TestSize.Level1)
{
    SetMockCallingUid(-1);
    int32_t ringbufFd = NON_EMPTY_FD;
    EXPECT_EQ(service_->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_ERR_INVALID_PARAMETER);
    EXPECT_EQ(ringbufFd, NON_EMPTY_FD);
    EXPECT_EQ(GetMockCaptureCreateCalls(), 0);
    EXPECT_EQ(GetMockCaptureLastToken(), nullptr);
    EXPECT_EQ(GetMockCaptureLastKey(), 0u);
}

HWTEST_F(CaptureServiceTest, ServiceCaptureForwarding001, TestSize.Level1)
{
    SetMockCaptureCreateOutput(true);
    int32_t ringbufFd = INVALID_FD;
    EXPECT_EQ(service_->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_SUCCESS);
    EXPECT_GE(ringbufFd, 0);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }
    // Create passes the caller uid through to base; the five follow-ups carry only (token, key).
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureLastKey(), TEST_KEY);
    EXPECT_EQ(GetMockCaptureLastAppUid(), static_cast<uint32_t>(IPCSkeleton::GetCallingUid()));

    auto config = MakeCaptureConfig();
    config.snaplen = TEST_SNAPLEN_640;
    EXPECT_EQ(service_->CaptureConfigUpdate(token_, TEST_KEY, config), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(service_->CaptureStart(token_, TEST_KEY), NETMANAGER_SUCCESS);
    SetMockCaptureStatsValue({ SERVICE_STATS_PACKETS, SERVICE_STATS_BYTES, 1 });
    NetsysNative::CaptureStats stats;
    EXPECT_EQ(service_->CaptureGetStats(token_, TEST_KEY, stats), NETMANAGER_SUCCESS);
    EXPECT_EQ(stats.packetsCaptured, SERVICE_STATS_PACKETS);
    EXPECT_EQ(service_->CaptureStop(token_, TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(service_->CaptureSessionDestroy(token_, TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
    EXPECT_EQ(GetMockCaptureCreateCalls(), 1);
    EXPECT_EQ(GetMockCaptureUpdateCalls(), 1);
    EXPECT_EQ(GetMockCaptureStartCalls(), 1);
    EXPECT_EQ(GetMockCaptureStopCalls(), 1);
    EXPECT_EQ(GetMockCaptureStatsCalls(), 1);
    EXPECT_EQ(GetMockCaptureDestroyCalls(), 1);
}

HWTEST_F(CaptureServiceTest, ServiceLifecycleKeepsCaptureSessions001, TestSize.Level1)
{
    SetMockCaptureCreateOutput(true);
    int32_t ringbufFd = INVALID_FD;
    EXPECT_EQ(service_->CaptureSessionCreate(MakeCaptureConfig(), token_, TEST_KEY, ringbufFd),
        NETMANAGER_SUCCESS);
    if (ringbufFd >= 0) {
        close(ringbufFd);
    }

    service_->OnRemoveSystemAbility(COMM_NETSYS_NATIVE_SYS_ABILITY_ID, "dev");
    EXPECT_TRUE(service_->hasSaRemoved_);
    EXPECT_EQ(GetMockCaptureDestroyCalls(), 0);

    service_->state_ = NetFirewallService::ServiceRunningState::STATE_RUNNING;
    service_->OnStop();
    EXPECT_EQ(service_->state_, NetFirewallService::ServiceRunningState::STATE_NOT_START);
    EXPECT_EQ(GetMockCaptureDestroyCalls(), 0);
    EXPECT_EQ(token_->removeCalls, 0);

    EXPECT_EQ(service_->CaptureStart(token_, TEST_KEY), NETMANAGER_SUCCESS);
    EXPECT_EQ(GetMockCaptureStartCalls(), 1);
    EXPECT_EQ(GetMockCaptureLastToken().GetRefPtr(), token_.GetRefPtr());
}
} // namespace
} // namespace NetManagerStandard
} // namespace OHOS
