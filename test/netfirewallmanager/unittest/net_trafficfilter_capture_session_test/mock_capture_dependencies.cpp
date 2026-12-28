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

#include <pthread.h>

#include <cerrno>
#include <cstdint>
#include <string>

#include "capture_session_test_utils.h"
#include "net_trafficfilter_adapter.h"
#include "netfirewall_client.h"
#include "ring_buffer_reader.h"

namespace OHOS {
namespace NetManagerStandard {
NetFirewallClient &NetFirewallClient::GetInstance()
{
    static NetFirewallClient *instance = new NetFirewallClient();
    return *instance;
}

int32_t NetFirewallClient::CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
    uint64_t clientSessionKey, int32_t &ringbufFd)
{
    return TrafficFilter::Test::FakeClientCreate(config, clientSessionKey, ringbufFd);
}

int32_t NetFirewallClient::CaptureConfigUpdate(uint64_t clientSessionKey,
    const NetsysNative::CaptureSessionConfig &config)
{
    return TrafficFilter::Test::FakeClientUpdate(clientSessionKey, config);
}

int32_t NetFirewallClient::CaptureSessionDestroy(uint64_t clientSessionKey)
{
    return TrafficFilter::Test::FakeClientDestroy(clientSessionKey);
}

int32_t NetFirewallClient::CaptureStart(uint64_t clientSessionKey)
{
    return TrafficFilter::Test::FakeClientStart(clientSessionKey);
}

int32_t NetFirewallClient::CaptureStop(uint64_t clientSessionKey)
{
    return TrafficFilter::Test::FakeClientStop(clientSessionKey);
}

int32_t NetFirewallClient::CaptureGetStats(uint64_t clientSessionKey, NetsysNative::CaptureStats &stats)
{
    (void)clientSessionKey;
    stats = {};
    return 0;
}

namespace TrafficFilter {
RingBufferReader::~RingBufferReader() = default;

int32_t RingBufferReader::Open(int fd)
{
    return Test::FakeReaderOpen(fd);
}

void RingBufferReader::Close()
{
    Test::FakeReaderClose();
}

bool RingBufferReader::IsOpen() const
{
    return Test::FakeReaderIsOpen();
}

int32_t RingBufferReader::Wait(int timeoutMs)
{
    return Test::FakeReaderWait(timeoutMs);
}

void RingBufferReader::Interrupt()
{
    Test::FakeReaderInterrupt();
}

int32_t RingBufferReader::Consume(const RecordVisitor &visitor)
{
    return Test::FakeReaderConsume(visitor);
}

int32_t RingBufferReader::DiscardPendingRecords()
{
    return Test::FakeReaderDiscardPendingRecords();
}

uint64_t RingBufferReader::MalformedRecords() const
{
    return Test::FakeReaderMalformedRecords();
}

uint64_t RingBufferReader::GappedRecords() const
{
    return Test::FakeReaderGappedRecords();
}
} // namespace TrafficFilter

RedirectorAdapterManager &RedirectorAdapterManager::GetInstance()
{
    static RedirectorAdapterManager instance;
    return instance;
}

int32_t RedirectorAdapterManager::CreateRedirector(uint32_t group_id, uint32_t priority,
    OH_TrafficFilter_Redirector **redirector)
{
    (void)group_id;
    (void)priority;
    if (redirector != nullptr) {
        *redirector = nullptr;
    }
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t RedirectorAdapterManager::DestroyRedirector(OH_TrafficFilter_Redirector *redirector)
{
    (void)redirector;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t RedirectorAdapterManager::AddRedirectRule(OH_TrafficFilter_Redirector *redirector,
    const OH_TrafficFilter_RedirectRule *rule)
{
    (void)redirector;
    (void)rule;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t RedirectorAdapterManager::ClearRedirectRule(OH_TrafficFilter_Redirector *redirector)
{
    (void)redirector;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t RedirectorAdapterManager::GetTproxyFd(OH_TrafficFilter_Redirector *redirector, int32_t *fd)
{
    (void)redirector;
    (void)fd;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t RedirectorAdapterManager::QueryProcess(const OH_TrafficFilter_ConnectionInfo *connectionInfo,
    OH_TrafficFilter_ProcessInfo *processInfo)
{
    (void)connectionInfo;
    (void)processInfo;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

PacketControllerAdapterManager &PacketControllerAdapterManager::GetInstance()
{
    static PacketControllerAdapterManager instance;
    return instance;
}

int32_t PacketControllerAdapterManager::CreatePacketController(uint32_t groupId, uint32_t priority,
    const OH_TrafficFilter_Config *config, OH_TrafficFilter_PacketController **controller)
{
    (void)groupId;
    (void)priority;
    (void)config;
    if (controller != nullptr) {
        *controller = nullptr;
    }
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t PacketControllerAdapterManager::DestroyPacketController(OH_TrafficFilter_PacketController *controller)
{
    (void)controller;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t PacketControllerAdapterManager::AddPacketRule(OH_TrafficFilter_PacketController *controller,
    const OH_TrafficFilter_FilterRule *rule)
{
    (void)controller;
    (void)rule;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t PacketControllerAdapterManager::ClearPacketRule(OH_TrafficFilter_PacketController *controller)
{
    (void)controller;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t PacketControllerAdapterManager::RegisterPacketCallback(OH_TrafficFilter_PacketController *controller,
    OH_TrafficFilter_PacketCallback callback, void *userData)
{
    (void)controller;
    (void)callback;
    (void)userData;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}

int32_t PacketControllerAdapterManager::UnregisterPacketCallback(OH_TrafficFilter_PacketController *controller)
{
    (void)controller;
    return OH_TRAFFICFILTER_ERROR_INVALID_PARAM;
}
} // namespace NetManagerStandard
} // namespace OHOS

extern "C" uint64_t WrapGetSelfTokenID() asm("__wrap__ZN4OHOS11IPCSkeleton14GetSelfTokenIDEv");
extern "C" int WrapVerifyAccessToken(uint32_t tokenId, const std::string &permissionName)
    asm("__wrap__ZN4OHOS8Security11AccessToken14AccessTokenKit17VerifyAccessTokenEjRKNSt3__h12"
        "basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEE");
extern "C" int RealPthreadCreate(pthread_t *thread, const pthread_attr_t *attr,
    void *(*startRoutine)(void *), void *arg) asm("__real_pthread_create");
extern "C" int WrapPthreadCreate(pthread_t *thread, const pthread_attr_t *attr,
    void *(*startRoutine)(void *), void *arg) asm("__wrap_pthread_create");

extern "C" uint64_t WrapGetSelfTokenID()
{
    return OHOS::NetManagerStandard::TrafficFilter::Test::ReadFakeSelfTokenId();
}

extern "C" int WrapVerifyAccessToken(uint32_t tokenId, const std::string &permissionName)
{
    return OHOS::NetManagerStandard::TrafficFilter::Test::VerifyFakeAccessToken(tokenId, permissionName);
}

extern "C" int WrapPthreadCreate(pthread_t *thread, const pthread_attr_t *attr,
    void *(*startRoutine)(void *), void *arg)
{
    if (OHOS::NetManagerStandard::TrafficFilter::Test::MaybeFailPthreadCreate() != 0) {
        return EAGAIN;
    }
    const int ret = RealPthreadCreate(thread, attr, startRoutine, arg);
    if (ret == 0) {
        OHOS::NetManagerStandard::TrafficFilter::Test::RunPthreadCreatePostHook();
    }
    return ret;
}
