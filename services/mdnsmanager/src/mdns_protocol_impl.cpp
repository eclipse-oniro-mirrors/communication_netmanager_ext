/*
 * Copyright (C) 2023 Huawei Device Co., Ltd.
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

#include "mdns_protocol_impl.h"

#include <arpa/inet.h>
#include <cstddef>
#include <iostream>
#include <random>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>

#include "mdns_manager.h"
#include "mdns_packet_parser.h"
#include "net_conn_client.h"
#include "netmgr_ext_log_wrapper.h"

#include "securec.h"

namespace OHOS {
namespace NetManagerStandard {

constexpr uint32_t DEFAULT_INTEVAL_MS = 2000;
constexpr uint32_t DEFAULT_LOST_MS = 20000;
constexpr uint32_t DEFAULT_TTL = 120;
constexpr uint16_t MDNS_FLUSH_CACHE_BIT = 0x8000;
constexpr size_t MAX_RESULTS_PER_TYPE = 1024;
constexpr uint32_t MAX_CONNECTIVITY_CHECK_PER_ROUND = 8;
constexpr size_t MDNS_MAX_CACHE_ENTRIES = 4096;
constexpr size_t MDNS_MAX_TXT_RECORD_SIZE = 8900;
constexpr size_t MDNS_MAX_RESPONSE_MESSAGE_SIZE = 9000;
constexpr size_t MDNS_MAX_RESPONSE_RECORDS = 256;
constexpr size_t MDNS_MAX_CACHE_BYTES = 8 * 1024 * 1024;
constexpr size_t MDNS_MAX_PENDING_RESOLVE = 256;
constexpr size_t MDNS_MAX_RESOLVE_CALLBACKS_PER_KEY = 64;
constexpr size_t MDNS_MAX_TASK_QUEUE_SIZE = 1024;
constexpr uint32_t MDNS_MAX_CACHE_TTL_SECONDS = 4500;
constexpr int64_t MDNS_MAX_PENDING_CACHE_MS = 30000;
constexpr size_t MDNS_MAX_PENDING_ADMIT_HOSTS = 64;
constexpr int64_t MDNS_PENDING_HOST_TTL_MS = 10000;

constexpr int PHASE_PTR = 1;
constexpr int PHASE_SRV = 2;
constexpr int PHASE_DOMAIN = 3;
static bool g_isScreenOn = true;

namespace {
bool IsSameDiscoveryCallback(const sptr<IDiscoveryCallback> &lhs, const sptr<IDiscoveryCallback> &rhs)
{
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    // LCOV_EXCL_START
    if (lhs->AsObject() == nullptr || rhs->AsObject() == nullptr) {
        return false;
    }
    // LCOV_EXCL_STOP
    return lhs->AsObject().GetRefPtr() == rhs->AsObject().GetRefPtr();
}

size_t DnsNameWireSizeEstimate(const std::string &name)
{
    return name.size() + 2;
}

size_t RDataWireSizeEstimate(const std::any &rdata)
{
    if (std::any_cast<const in_addr>(&rdata)) {
        return sizeof(in_addr);
    }
    if (std::any_cast<const in6_addr>(&rdata)) {
        return sizeof(in6_addr);
    }
    if (std::any_cast<const std::string>(&rdata)) {
        return DnsNameWireSizeEstimate(*std::any_cast<const std::string>(&rdata));
    }
    if (std::any_cast<const DNSProto::RDataSrv>(&rdata)) {
        const auto *srv = std::any_cast<const DNSProto::RDataSrv>(&rdata);
        return 6 + DnsNameWireSizeEstimate(srv->name);
    }
    if (std::any_cast<TxtRecordEncoded>(&rdata)) {
        return std::any_cast<const TxtRecordEncoded>(&rdata)->size();
    }
    return 0;
}

size_t RecordWireSizeEstimate(const DNSProto::ResourceRecord &rr)
{
    // 2(rtype)+2(rclass)+4(ttl)+2(rdlength)
    return DnsNameWireSizeEstimate(rr.name) + 10 + RDataWireSizeEstimate(rr.rdata);
}

size_t MessageWireSizeEstimate(const MDnsMessage &msg)
{
    size_t total = 12;
    for (const auto &question : msg.questions) {
        total += DnsNameWireSizeEstimate(question.name) + 4;
    }
    for (const auto &rr : msg.answers) {
        total += RecordWireSizeEstimate(rr);
    }
    for (const auto &rr : msg.authorities) {
        total += RecordWireSizeEstimate(rr);
    }
    for (const auto &rr : msg.additional) {
        total += RecordWireSizeEstimate(rr);
    }
    return total;
}

size_t CacheEntryBytes(const MDnsProtocolImpl::Result &entry)
{
    return entry.serviceName.size() + entry.serviceType.size() + entry.domain.size() + entry.addr.size() +
           entry.txt.size();
}

bool IsDiscoveryCallbackUsable(const sptr<IDiscoveryCallback> &cb)
{
    // LCOV_EXCL_START
    if (cb == nullptr || cb->AsObject() == nullptr) {
        return false;
    }
    // LCOV_EXCL_STOP
    return MDnsManager::GetInstance().IsAvailableCallback(cb);
}
} // namespace

std::string AddrToString(const std::any &addr)
{
    char buf[INET6_ADDRSTRLEN] = {0};
    if (std::any_cast<in_addr>(&addr)) {
        if (inet_ntop(AF_INET, std::any_cast<in_addr>(&addr), buf, sizeof(buf)) == nullptr) {
            return std::string{};
        }
    } else if (std::any_cast<in6_addr>(&addr)) {
        if (inet_ntop(AF_INET6, std::any_cast<in6_addr>(&addr), buf, sizeof(buf)) == nullptr) {
            return std::string{};
        }
    }
    return std::string(buf);
}

int64_t MilliSecondsSinceEpoch()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void MDnsProtocolImpl::Init()
{
    NETMGR_EXT_LOG_D("mdns_log MDnsProtocolImpl init");
    listener_.Stop();
    listener_.CloseAllSocket();

    if (config_.configAllIface) {
        listener_.OpenSocketForEachIface(config_.ipv6Support, config_.configLo);
    } else {
        listener_.OpenSocketForDefault(config_.ipv6Support);
    }
    listener_.SetReceiveHandler(
        [wp = weak_from_this()](int sock, const MDnsPayload &payload) {
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return;
            }
            // LCOV_EXCL_STOP
            return sp->ReceivePacket(sock, payload);
        });
    listener_.SetFinishedHandler(
        [wp = weak_from_this()](int sock) {
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return;
            }
            // LCOV_EXCL_STOP
            // RunTaskQueue takes a short snapshot under the protocol lock and invokes tasks without it.
            sp->RunTaskQueue(sp->criticalTaskQueue_);
            sp->RunTaskQueue(sp->taskQueue_);
        });
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        taskQueue_.clear();
        criticalTaskQueue_.clear();
        taskOnChange_.clear();
    }
    AddTask(
        [wp = weak_from_this()]() {
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return false;
            }
            // LCOV_EXCL_STOP
            return sp->Browse();
        }, false);

    SubscribeCes();
}

void MDnsProtocolImpl::SubscribeCes()
{
    int32_t COMMON_EVENT_SERVICE_ID = 3299;
    sptr<ISystemAbilityManager> samgrClient = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (samgrClient == nullptr || samgrClient->CheckSystemAbility(COMMON_EVENT_SERVICE_ID) == nullptr) {
        NETMGR_EXT_LOG_E("Subscribe:CES SA not ready, wait for the SA Added callback.");
        return;
    }
    EventFwk::MatchingSkills matchSkills;
    matchSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_ON);
    matchSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_OFF);

    EventFwk::CommonEventSubscribeInfo subcriberInfo(matchSkills);
    if (subscriber_ == nullptr) {
        subscriber_ = std::make_shared<MdnsSubscriber>(subcriberInfo);
    }
    if (!EventFwk::CommonEventManager::SubscribeCommonEvent(subscriber_)) {
        NETMGR_EXT_LOG_E("system event register fail.");
    }
}

void MDnsProtocolImpl::MdnsSubscriber::OnReceiveEvent(const EventFwk::CommonEventData &data)
{
    auto eventName = data.GetWant().GetAction();
    if (eventName == EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_ON) {
        MDnsProtocolImpl::SetScreenState(true);
    } else {
        MDnsProtocolImpl::SetScreenState(false);
    }
}

void MDnsProtocolImpl::SetScreenState(bool isOn)
{
    NETMGR_EXT_LOG_I("Mdns SetScreenState isOn[%{public}d]", isOn);
    g_isScreenOn = isOn;
}

bool MDnsProtocolImpl::Browse()
{
    if (lastRunTime != -1 && MilliSecondsSinceEpoch() - lastRunTime < DEFAULT_INTEVAL_MS) {
        return false;
    }
    lastRunTime = MilliSecondsSinceEpoch();
    struct ProbeCandidate {
        std::string key;
        std::string fullName;
        std::string serviceName;
        std::string serviceType;
        std::string probeAddr;
        int32_t probePort = -1;
        int64_t refrehTime = -1;
    };
    std::vector<ProbeCandidate> probes;
    std::vector<std::pair<std::string, Result>> lostEvents;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        PruneExpiredCacheLocked();
        for (auto &&[key, res] : browserMap_) {
            NETMGR_EXT_LOG_D("mdns_log Browse browserMap_ key[%{public}s] res.size[%{public}zu]", key.c_str(),
                res.size());
            uint32_t checkCount = 0;
            for (auto it = res.begin(); it != res.end();) {
                if (it->state == State::DEAD) {
                    std::string fullName = Decorated(it->serviceName + MDNS_DOMAIN_SPLITER_STR + it->serviceType);
                    it = res.erase(it);
                    EraseCacheEntryLocked(fullName);
                    continue;
                }
                if (!IsServiceLost(*it)) {
                    ++it;
                    continue;
                }
                if (checkCount >= MAX_CONNECTIVITY_CHECK_PER_ROUND) {
                    ++it;
                    continue;
                }
                ++checkCount;
                std::string fullName = Decorated(it->serviceName + MDNS_DOMAIN_SPLITER_STR + it->serviceType);
                std::string probeAddr;
                int32_t probePort = -1;
                auto cacheIter = cacheMap_.find(fullName);
                if (cacheIter != cacheMap_.end() && !cacheIter->second.addr.empty() &&
                    cacheIter->second.port > 0) {
                    probeAddr = cacheIter->second.addr;
                    probePort = cacheIter->second.port;
                } else if (!it->probeAddr.empty() && it->probePort > 0) {
                    // Cache entry may have been pruned/evicted while the browser result is still LIVE; keep using
                    // the last known SRV/A probe data instead of reporting a false lost event.
                    probeAddr = it->probeAddr;
                    probePort = it->probePort;
                }
                if (probeAddr.empty() || probePort <= 0) {
                    it->state = State::DEAD;
                    lostEvents.emplace_back(key, *it);
                    it = res.erase(it);
                    EraseCacheEntryLocked(fullName);
                    continue;
                }
                probes.push_back(ProbeCandidate{key, fullName, it->serviceName, it->serviceType, probeAddr, probePort,
                    it->refrehTime});
                ++it;
            }
            if (!g_isScreenOn) {
                continue;
            }
            auto callbacks = GetDiscoveryCallbacksLocked(key);
            if (!callbacks.empty() && !HasActiveDiscoveryCallbackLocked(key)) {
                continue;
            }
            MDnsPayloadParser parser;
            MDnsMessage msg{};
            msg.questions.emplace_back(DNSProto::Question{
                .name = key,
                .qtype = DNSProto::RRTYPE_PTR,
                .qclass = DNSProto::RRCLASS_IN,
            });
            listener_.MulticastAll(parser.ToBytes(msg));
        }
    }
    // Connectivity probes can block up to 1s each; never run them under the protocol lock.
    std::vector<ProbeCandidate> failedProbes;
    for (const auto &candidate : probes) {
        if (!IsConnectivity(candidate.probeAddr, candidate.probePort)) {
            failedProbes.emplace_back(candidate);
        }
    }
    if (!failedProbes.empty()) {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        for (const auto &candidate : failedProbes) {
            auto browserIter = browserMap_.find(candidate.key);
            if (browserIter == browserMap_.end()) {
                continue;
            }
            auto &res = browserIter->second;
            for (auto it = res.begin(); it != res.end(); ++it) {
                if (it->serviceName != candidate.serviceName || it->serviceType != candidate.serviceType) {
                    continue;
                }
                if (it->state != State::LIVE || it->refrehTime != candidate.refrehTime) {
                    break;
                }
                auto cacheIter = cacheMap_.find(candidate.fullName);
                if (cacheIter != cacheMap_.end() && cacheIter->second.refrehTime > candidate.refrehTime) {
                    break;
                }
                it->state = State::DEAD;
                lostEvents.emplace_back(candidate.key, *it);
                res.erase(it);
                EraseCacheEntryLocked(candidate.fullName);
                break;
            }
        }
    }
    for (const auto &event : lostEvents) {
        NotifyServiceLost(event.first, event.second);
    }
    return false;
}

int32_t MDnsProtocolImpl::ConnectControl(int32_t sockfd, sockaddr* serverAddr)
{
    uint32_t flags = static_cast<uint32_t>(fcntl(sockfd, F_GETFL, 0));
    fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
    int32_t ret = connect(sockfd, serverAddr, sizeof(sockaddr));
    if ((ret < 0) && (errno != EINPROGRESS)) {
        NETMGR_EXT_LOG_E("connect error: %{public}d", errno);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (ret == 0) {
        fcntl(sockfd, F_SETFL, flags); /* restore file status flags */
        NETMGR_EXT_LOG_I("connect success.");
        return NETMANAGER_EXT_SUCCESS;
    }

    fd_set rset;
    FD_ZERO(&rset);
    FD_SET(sockfd, &rset);
    fd_set wset = rset;
    timeval tval {1, 0};
    ret = select(sockfd + 1, &rset, &wset, NULL, &tval);
    if (ret < 0) { // select error.
        NETMGR_EXT_LOG_E("select error: %{public}d", errno);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (ret == 0) { // timeout
        NETMGR_EXT_LOG_E("connect timeout...");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (!FD_ISSET(sockfd, &rset) && !FD_ISSET(sockfd, &wset)) {
        NETMGR_EXT_LOG_E("select error: sockfd not set");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    int32_t result = NETMANAGER_EXT_ERR_INTERNAL;
    socklen_t len = sizeof(result);
    if (getsockopt(sockfd, SOL_SOCKET, SO_ERROR, &result, &len) < 0) {
        NETMGR_EXT_LOG_E("getsockopt error: %{public}d", errno);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (result != 0) { // connect failed.
        NETMGR_EXT_LOG_E("connect failed. error: %{public}d", result);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    fcntl(sockfd, F_SETFL, flags); /* restore file status flags */
    NETMGR_EXT_LOG_I("lost but connect success.");
    return NETMANAGER_EXT_SUCCESS;
}

bool MDnsProtocolImpl::IsConnectivity(const std::string &ip, int32_t port)
{
    if (ip.empty()) {
        NETMGR_EXT_LOG_E("ip is empty");
        return false;
    }

    int32_t sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        NETMGR_EXT_LOG_E("create socket error: %{public}d", errno);
        return false;
    }
    fdsan_exchange_owner_tag(sockfd, 0, NETMANAGER_EXT_FDSAN_TAG);

    struct sockaddr_in serverAddr;
    if (memset_s(&serverAddr, sizeof(serverAddr), 0, sizeof(serverAddr)) != EOK) {
        NETMGR_EXT_LOG_E("memset_s serverAddr failed!");
        fdsan_close_with_tag(sockfd, NETMANAGER_EXT_FDSAN_TAG);
        return false;
    }

    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = inet_addr(ip.c_str());
    serverAddr.sin_port = htons(port);
    if (ConnectControl(sockfd, (struct sockaddr*)&serverAddr) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_I("connect error: %{public}d", errno);
        fdsan_close_with_tag(sockfd, NETMANAGER_EXT_FDSAN_TAG);
        return false;
    }

    fdsan_close_with_tag(sockfd, NETMANAGER_EXT_FDSAN_TAG);
    return true;
}

bool MDnsProtocolImpl::IsServiceLost(const Result &result)
{
    return lastRunTime - result.refrehTime > DEFAULT_LOST_MS && result.state == State::LIVE;
}

bool MDnsProtocolImpl::ShouldKeepService(const std::string &fullName, const Result &browserResult,
    uint32_t &checkCount)
{
    std::string probeAddr;
    int32_t probePort = -1;
    auto iter = cacheMap_.find(fullName);
    if (iter != cacheMap_.end() && !iter->second.addr.empty() && iter->second.port > 0) {
        probeAddr = iter->second.addr;
        probePort = iter->second.port;
    } else if (!browserResult.probeAddr.empty() && browserResult.probePort > 0) {
        // Cache entry may have been pruned/evicted while the browser result is still LIVE; keep using
        // the last known SRV/A probe data instead of reporting a false lost event.
        probeAddr = browserResult.probeAddr;
        probePort = browserResult.probePort;
    }
    if (checkCount >= MAX_CONNECTIVITY_CHECK_PER_ROUND) {
        return true;
    }
    checkCount++;
    if (probeAddr.empty() || probePort <= 0) {
        return false;
    }
    return IsConnectivity(probeAddr, probePort);
}

void MDnsProtocolImpl::UpdateBrowserProbeSrvLocked(const std::string &instanceName, const std::string &hostDomain,
    int32_t port)
{
    std::string srvName;
    std::string srvType;
    ExtractNameAndType(instanceName, srvName, srvType);
    if (srvName.empty() || srvType.empty()) {
        return;
    }
    auto browserIter = browserMap_.find(Decorated(srvType));
    if (browserIter == browserMap_.end()) {
        return;
    }
    std::string hostAddr;
    auto hostIter = cacheMap_.find(Decorated(hostDomain));
    if (hostIter != cacheMap_.end()) {
        hostAddr = hostIter->second.addr;
    }
    for (auto &res : browserIter->second) {
        if (res.serviceName == srvName && res.serviceType == srvType) {
            if (res.probeHost != hostDomain) {
                // SRV target changed; the previous address belongs to the old host and must not be reused.
                res.probeHost = hostDomain;
                res.probeAddr.clear();
            }
            res.probePort = port;
            if (!hostAddr.empty()) {
                res.probeAddr = hostAddr;
            }
        }
    }
}

void MDnsProtocolImpl::UpdateBrowserProbeAddrLocked(const std::string &hostDomain, const std::string &addr)
{
    if (addr.empty()) {
        return;
    }
    for (auto &[serviceType, results] : browserMap_) {
        (void)serviceType;
        for (auto &res : results) {
            if (!res.probeHost.empty() && res.probeHost != hostDomain) {
                continue;
            }
            std::string fullName = Decorated(res.serviceName + MDNS_DOMAIN_SPLITER_STR + res.serviceType);
            auto cacheIter = cacheMap_.find(fullName);
            if (cacheIter != cacheMap_.end() && cacheIter->second.domain == hostDomain) {
                res.probeAddr = addr;
            }
        }
    }
}

void MDnsProtocolImpl::NotifyServiceLost(const std::string &key, const Result &result)
{
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        callbacks = GetDiscoveryCallbacksLocked(key);
    }
    if (callbacks.empty()) {
        return;
    }
    NETMGR_EXT_LOG_W("mdns_log HandleServiceLost");
    auto info = ConvertResultToInfo(result);
    for (const auto &cb : callbacks) {
        if (!IsDiscoveryCallbackUsable(cb)) {
            continue;
        }
        cb->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
    }
}

void MDnsProtocolImpl::handleOfflineService(const std::string &key, std::vector<Result> &res)
{
    std::vector<std::pair<std::string, Result>> lostEvents;
    handleOfflineService(key, res, lostEvents);
    for (const auto &event : lostEvents) {
        NotifyServiceLost(event.first, event.second);
    }
}

void MDnsProtocolImpl::handleOfflineService(const std::string &key, std::vector<Result> &res,
    std::vector<std::pair<std::string, Result>> &lostEvents)
{
    NETMGR_EXT_LOG_D("mdns_log handleOfflineService key:[%{public}s]", key.c_str());
    uint32_t checkCount = 0;
    for (auto it = res.begin(); it != res.end();) {
        if (it->state == State::DEAD) {
            std::string fullName = Decorated(it->serviceName + MDNS_DOMAIN_SPLITER_STR + it->serviceType);
            it = res.erase(it);
            EraseCacheEntryLocked(fullName);
            continue;
        }
        if (!IsServiceLost(*it)) {
            it++;
            continue;
        }
        std::string fullName = Decorated(it->serviceName + MDNS_DOMAIN_SPLITER_STR + it->serviceType);
        if (ShouldKeepService(fullName, *it, checkCount)) {
            it++;
            continue;
        }
        it->state = State::DEAD;
        lostEvents.emplace_back(key, *it);
        it = res.erase(it);
        EraseCacheEntryLocked(fullName);
    }
}

void MDnsProtocolImpl::SetConfig(const MDnsConfig &config)
{
    std::unique_lock<std::shared_mutex> lock(configMutex_);
    config_ = config;
}

MDnsConfig MDnsProtocolImpl::GetConfig()
{
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    return config_;
}

size_t MDnsProtocolImpl::GetSrvMapSize()
{
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    return srvMap_.size();
}

std::string MDnsProtocolImpl::Decorated(const std::string &name)
{
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    if (config_.topDomain == MDNS_TOP_DOMAIN_DEFAULT && !name.empty() && name.back() == MDNS_DOMAIN_SPLITER) {
        return name + config_.topDomain.substr(1);
    }
    return name + config_.topDomain;
}

int32_t MDnsProtocolImpl::Register(const Result &info)
{
    NETMGR_EXT_LOG_D("mdns_log Register");
    if (!(IsNameValid(info.serviceName) && IsTypeValid(info.serviceType) && IsPortValid(info.port))) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (info.txt.size() > MDNS_MAX_TXT_RECORD_SIZE) {
        NETMGR_EXT_LOG_E("mdns_log service txt size exceeds limit: [%{public}zu]", info.txt.size());
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::string name = Decorated(info.serviceName + MDNS_DOMAIN_SPLITER_STR + info.serviceType);
    if (!IsDomainValid(name)) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (!IsAnnouncePayloadWithinLimit(info)) {
        NETMGR_EXT_LOG_E("mdns_log service announce payload exceeds limit");
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (!listener_.Start()) {
        NETMGR_EXT_LOG_E("mdns_log listener start failed");
        return NET_MDNS_ERR_SEND;
    }
    uint64_t generation = 0;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (srvMap_.find(name) != srvMap_.end()) {
            return NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE;
        }
        generation = ++nextSrvGeneration_;
        Result stored = info;
        stored.generation = generation;
        srvMap_.emplace(name, stored);
    }
    // Network announcement runs outside the protocol lock; rollback only the entry inserted by this call.
    int32_t ret = Announce(info, false);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        auto iter = srvMap_.find(name);
        if (iter != srvMap_.end() && iter->second.generation == generation) {
            srvMap_.erase(iter);
        }
    }
    return ret;
}

int32_t MDnsProtocolImpl::UnRegister(const std::string &key)
{
    NETMGR_EXT_LOG_D("mdns_log UnRegister");
    std::string name = Decorated(key);
    Result removed;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        auto iter = srvMap_.find(name);
        if (iter == srvMap_.end()) {
            return NET_MDNS_ERR_SERVICE_INSTANCE_NOT_FOUND;
        }
        removed = iter->second;
        srvMap_.erase(iter);
    }
    // Goodbye announcement runs outside the protocol lock to avoid holding it during sendto.
    (void)Announce(removed, true);
    return NETMANAGER_EXT_SUCCESS;
}

bool MDnsProtocolImpl::DiscoveryFromCache(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log DiscoveryFromCache");
    std::string name = Decorated(serviceType);
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    if (!IsBrowserAvailable(name)) {
        return false;
    }

    if (browserMap_.find(name) == browserMap_.end()) {
        NETMGR_EXT_LOG_D("mdns_log DiscoveryFromCache browserMap_ not find name");
        return false;
    }

    for (auto &res : browserMap_[name]) {
        if (res.state == State::REMOVE || res.state == State::DEAD) {
            continue;
        }
        AddCriticalTask([cb, info = ConvertResultToInfo(res)]() {
            NETMGR_EXT_LOG_W("mdns_log DiscoveryFromCache ConvertResultToInfo HandleServiceFound");
            if (MDnsManager::GetInstance().IsAvailableCallback(cb)) {
                cb->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS);
            }
            return true;
        });
    }
    return true;
}

std::vector<sptr<IDiscoveryCallback>> MDnsProtocolImpl::GetDiscoveryCallbacksLocked(const std::string &name)
{
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    auto iter = typeCallbacks_.find(name);
    if (iter == typeCallbacks_.end()) {
        return callbacks;
    }
    for (const auto &cb : iter->second) {
        if (cb == nullptr) {
            continue;
        }
        bool exists = false;
        for (const auto &item : callbacks) {
            if (IsSameDiscoveryCallback(item, cb)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            callbacks.emplace_back(cb);
        }
    }
    return callbacks;
}

bool MDnsProtocolImpl::HasActiveDiscoveryCallbackLocked(const std::string &name)
{
    auto callbacks = GetDiscoveryCallbacksLocked(name);
    for (const auto &cb : callbacks) {
        if (MDnsManager::GetInstance().IsAvailableCallback(cb)) {
            return true;
        }
    }
    return false;
}

bool MDnsProtocolImpl::NotifyBrowserChanges(const std::string &name)
{
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    std::vector<std::pair<MDnsServiceInfo, bool>> events;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (!IsBrowserAvailable(name)) {
            return false;
        }
        callbacks = GetDiscoveryCallbacksLocked(name);
        bool hasAvailable = false;
        for (const auto &cb : callbacks) {
            if (MDnsManager::GetInstance().IsAvailableCallback(cb)) {
                hasAvailable = true;
                break;
            }
        }
        if (!hasAvailable && !callbacks.empty()) {
            return true;
        }
        for (auto &res : browserMap_[name]) {
            std::string fullName = Decorated(res.serviceName + MDNS_DOMAIN_SPLITER_STR + res.serviceType);
            NETMGR_EXT_LOG_W("mdns_log DiscoveryFromNet name:[%{public}s] fullName:[%{public}s]", name.c_str(),
                             fullName.c_str());
            if (res.state == State::REMOVE) {
                res.state = State::DEAD;
                NETMGR_EXT_LOG_D("mdns_log HandleServiceLost");
                events.emplace_back(ConvertResultToInfo(res), true);
                if (cacheMap_.find(fullName) != cacheMap_.end()) {
                    EraseCacheEntryLocked(fullName);
                }
                continue;
            }
            if (res.state != State::DEAD && (res.state == State::ADD || res.state == State::REFRESH)) {
                NETMGR_EXT_LOG_W("mdns_log HandleServiceFound");
                events.emplace_back(ConvertResultToInfo(res), false);
                res.state = State::LIVE;
            }
        }
    }
    for (const auto &cb : callbacks) {
        // LCOV_EXCL_START
        if (cb == nullptr || cb->AsObject() == nullptr) {
            continue;
        }
        // LCOV_EXCL_STOP
        if (!MDnsManager::GetInstance().IsAvailableCallback(cb)) {
            continue;
        }
        for (const auto &event : events) {
            if (event.second) {
                cb->HandleServiceLost(event.first, NETMANAGER_EXT_SUCCESS);
            } else {
                cb->HandleServiceFound(event.first, NETMANAGER_EXT_SUCCESS);
            }
        }
    }
    return false;
}

bool MDnsProtocolImpl::DiscoveryFromNet(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log DiscoveryFromNet");
    std::string name = Decorated(serviceType);
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        auto &callbacks = typeCallbacks_[name];
        bool exists = false;
        for (const auto &item : callbacks) {
            if (IsSameDiscoveryCallback(item, cb)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            callbacks.emplace_back(cb);
        }
        browserMap_.insert({name, std::vector<Result>{}});
        auto taskIter = taskOnChange_.find(name);
        if (taskIter == taskOnChange_.end() || taskIter->second.empty()) {
            // key is serviceType; one shared task fans out to all current subscribers.
            AddEvent(name, [wp = weak_from_this(), name]() {
                auto sp = wp.lock();
                // LCOV_EXCL_START
                if (sp == nullptr) {
                    return false;
                }
                // LCOV_EXCL_STOP
                return sp->NotifyBrowserChanges(name);
            });
        }
    }

    AddCriticalTask(
        [=]() {
            MDnsPayloadParser parser;
            MDnsMessage msg{};
            msg.questions.emplace_back(DNSProto::Question{
                .name = name,
                .qtype = DNSProto::RRTYPE_PTR,
                .qclass = DNSProto::RRCLASS_IN,
            });
            listener_.MulticastAll(parser.ToBytes(msg));
            return true;
        }, false);
    return true;
}

int32_t MDnsProtocolImpl::Discovery(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log Discovery");
    if (!listener_.Start()) {
        NETMGR_EXT_LOG_E("mdns_log listener start failed");
        return NET_MDNS_ERR_SEND;
    }
    DiscoveryFromCache(serviceType, cb);
    DiscoveryFromNet(serviceType, cb);
    return NETMANAGER_EXT_SUCCESS;
}

bool MDnsProtocolImpl::ResolveInstanceFromCache(const std::string &name, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log ResolveInstanceFromCache");
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    if (!IsInstanceCacheAvailable(name)) {
        NETMGR_EXT_LOG_W("mdns_log ResolveInstanceFromCache cacheMap_ has no element [%{public}s]", name.c_str());
        return false;
    }

    NETMGR_EXT_LOG_I("mdns_log rr.name : [%{public}s]", name.c_str());
    Result r = cacheMap_[name];
    if (IsDomainCacheAvailable(r.domain)) {
        r.ipv6 = cacheMap_[r.domain].ipv6;
        r.addr = cacheMap_[r.domain].addr;

        NETMGR_EXT_LOG_D("mdns_log Add Task DomainCache Available, [%{public}s]", r.domain.c_str());
        RemovePendingResolveCallback(cb);
        AddCriticalTask([cb, info = ConvertResultToInfo(r)]() {
            if (nullptr != cb) {
                cb->HandleResolveResult(info, NETMANAGER_EXT_SUCCESS);
            }
            return true;
        });
    } else {
        AddPendingResolveCallbackLocked(r.domain, cb);
        ResolveFromNet(r.domain, nullptr);
        NETMGR_EXT_LOG_D("mdns_log Add Event DomainCache UnAvailable, [%{public}s]", r.domain.c_str());
        AddEvent(r.domain, [wp = weak_from_this(), cb, r]() mutable {
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return false;
            }
            // LCOV_EXCL_STOP
            MDnsServiceInfo info;
            {
                std::lock_guard<std::recursive_mutex> guard(sp->mutex_);
                if (!sp->IsDomainCacheAvailable(r.domain)) {
                    return false;
                }
                r.ipv6 = sp->cacheMap_[r.domain].ipv6;
                r.addr = sp->cacheMap_[r.domain].addr;
                info = sp->ConvertResultToInfo(r);
                sp->RemovePendingResolveCallback(cb);
            }
            if (nullptr != cb) {
                cb->HandleResolveResult(info, NETMANAGER_EXT_SUCCESS);
            }
            return true;
        });
    }
    return true;
}

bool MDnsProtocolImpl::ResolveInstanceFromNet(const std::string &name, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log ResolveInstanceFromNet");
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (cacheMap_.find(name) == cacheMap_.end()) {
            if (!EnsurePendingResolveCapacityLocked(name) || !EnsureCacheCapacityLocked(name)) {
                return false;
            }
        }
        bool isNewEntry = cacheMap_.find(name) == cacheMap_.end();
        Result &entry = cacheMap_[name];
        if (isNewEntry || entry.state == State::DEAD || entry.state == State::REMOVE) {
            entry = Result{};
            ExtractNameAndType(name, entry.serviceName, entry.serviceType);
        }
        // Refresh pending placeholder: preserve last-known-good fields while making the entry unusable until
        // a fresh response updates ttl/refrehTime.
        entry.state = State::ADD;
        entry.ttl = 0;
        entry.refrehTime = MilliSecondsSinceEpoch();
        AddPendingResolveCallbackLocked(name, cb);
    }
    MDnsPayloadParser parser;
    MDnsMessage msg{};
    msg.questions.emplace_back(DNSProto::Question{
        .name = name,
        .qtype = DNSProto::RRTYPE_SRV,
        .qclass = DNSProto::RRCLASS_IN,
    });
    msg.questions.emplace_back(DNSProto::Question{
        .name = name,
        .qtype = DNSProto::RRTYPE_TXT,
        .qclass = DNSProto::RRCLASS_IN,
    });
    msg.header.qdcount = msg.questions.size();
    AddEvent(name,
        [wp = weak_from_this(), name, cb]() { 
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return false;
            }
            // LCOV_EXCL_STOP
            return sp->ResolveInstanceFromCache(name, cb);
        });
    ssize_t size = listener_.MulticastAll(parser.ToBytes(msg));
    return size > 0;
}

bool MDnsProtocolImpl::ResolveFromCache(const std::string &domain, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log ResolveFromCache");
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    if (!IsDomainCacheAvailable(domain)) {
        return false;
    }
    RemovePendingResolveCallback(cb);
    AddCriticalTask([cb, info = ConvertResultToInfo(cacheMap_[domain])]() {
        if (nullptr != cb) {
            cb->HandleResolveResult(info, NETMANAGER_EXT_SUCCESS);
        }
        return true;
    });
    return true;
}

bool MDnsProtocolImpl::ResolveFromNet(const std::string &domain, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log ResolveFromNet");
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (cacheMap_.find(domain) == cacheMap_.end()) {
            if (!EnsurePendingResolveCapacityLocked(domain) || !EnsureCacheCapacityLocked(domain)) {
                return false;
            }
        }
        bool isNewEntry = cacheMap_.find(domain) == cacheMap_.end();
        Result &entry = cacheMap_[domain];
        if (isNewEntry || entry.state == State::DEAD || entry.state == State::REMOVE) {
            entry = Result{};
        }
        entry.state = State::ADD;
        entry.ttl = 0;
        entry.refrehTime = MilliSecondsSinceEpoch();
        entry.domain = domain;
        AddPendingResolveCallbackLocked(domain, cb);
    }
    MDnsPayloadParser parser;
    MDnsMessage msg{};
    msg.questions.emplace_back(DNSProto::Question{
        .name = domain,
        .qtype = DNSProto::RRTYPE_A,
        .qclass = DNSProto::RRCLASS_IN,
    });
    msg.questions.emplace_back(DNSProto::Question{
        .name = domain,
        .qtype = DNSProto::RRTYPE_AAAA,
        .qclass = DNSProto::RRCLASS_IN,
    });
    // key is serviceName
    AddEvent(domain,
        [wp = weak_from_this(), cb, domain]() {
            auto sp = wp.lock();
            // LCOV_EXCL_START
            if (sp == nullptr) {
                return false;
            }
            // LCOV_EXCL_STOP
            return sp->ResolveFromCache(domain, cb);
        });
    ssize_t size = listener_.MulticastAll(parser.ToBytes(msg));
    return size > 0;
}

int32_t MDnsProtocolImpl::ResolveInstance(const std::string &instance, const sptr<IResolveCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log execute ResolveInstance");
    if (!IsInstanceValid(instance)) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    std::string name = Decorated(instance);
    if (!IsDomainValid(name)) {
        return NET_MDNS_ERR_ILLEGAL_ARGUMENT;
    }
    if (ResolveInstanceFromCache(name, cb)) {
        return NETMANAGER_EXT_SUCCESS;
    }
    return ResolveInstanceFromNet(name, cb) ? NETMANAGER_EXT_SUCCESS : NET_MDNS_ERR_SEND;
}

bool MDnsProtocolImpl::IsAnnouncePayloadWithinLimit(const Result &info)
{
    MDnsMessage response{};
    response.header.flags = DNSProto::MDNS_ANSWER_FLAGS;
    std::string name = Decorated(info.serviceName + MDNS_DOMAIN_SPLITER_STR + info.serviceType);
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = Decorated(info.serviceType),
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_PTR),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = DEFAULT_TTL,
                                                           .rdata = name});
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = name,
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_SRV),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = DEFAULT_TTL,
                                                           .rdata = DNSProto::RDataSrv{
                                                               .priority = 0,
                                                               .weight = 0,
                                                               .port = static_cast<uint16_t>(info.port),
                                                               .name = GetHostDomain(),
                                                           }});
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = name,
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_TXT),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = DEFAULT_TTL,
                                                           .rdata = info.txt});
    MDnsPayloadParser parser;
    return parser.ToBytes(response).size() <= MDNS_MAX_RESPONSE_MESSAGE_SIZE;
}

int32_t MDnsProtocolImpl::Announce(const Result &info, bool off)
{
    NETMGR_EXT_LOG_I("mdns_log Announce message");
    MDnsMessage response{};
    response.header.flags = DNSProto::MDNS_ANSWER_FLAGS;
    std::string name = Decorated(info.serviceName + MDNS_DOMAIN_SPLITER_STR + info.serviceType);
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = Decorated(info.serviceType),
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_PTR),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = off ? 0U : DEFAULT_TTL,
                                                           .rdata = name});
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = name,
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_SRV),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = off ? 0U : DEFAULT_TTL,
                                                           .rdata = DNSProto::RDataSrv{
                                                               .priority = 0,
                                                               .weight = 0,
                                                               .port = static_cast<uint16_t>(info.port),
                                                               .name = GetHostDomain(),
                                                           }});
    response.answers.emplace_back(DNSProto::ResourceRecord{.name = name,
                                                           .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_TXT),
                                                           .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                           .ttl = off ? 0U : DEFAULT_TTL,
                                                           .rdata = info.txt});
    MDnsPayloadParser parser;
    MDnsPayload payload = parser.ToBytes(response);
    if (payload.size() > MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
        NETMGR_EXT_LOG_E("mdns_log announce payload exceeds limit: [%{public}zu]", payload.size());
        return NET_MDNS_ERR_SEND;
    }
    ssize_t size = listener_.MulticastAll(payload);
    return size > 0 ? NETMANAGER_EXT_SUCCESS : NET_MDNS_ERR_SEND;
}

void MDnsProtocolImpl::ReceivePacket(int sock, const MDnsPayload &payload)
{
    if (payload.size() == 0) {
        return;
    }
    MDnsPayloadParser parser;
    MDnsMessage msg = parser.FromBytes(payload);
    if (parser.GetError() != 0) {
        NETMGR_EXT_LOG_E("parser payload failed");
        return;
    }
    if ((msg.header.flags & DNSProto::HEADER_FLAGS_QR_MASK) == 0) {
        ProcessQuestion(sock, msg);
    } else {
        ProcessAnswer(sock, msg);
    }
}

void MDnsProtocolImpl::AppendRecord(std::vector<DNSProto::ResourceRecord> &rrlist, DNSProto::RRType type,
                                    const std::string &name, const std::any &rdata)
{
    rrlist.emplace_back(DNSProto::ResourceRecord{.name = name,
                                                 .rtype = static_cast<uint16_t>(type),
                                                 .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                                 .ttl = DEFAULT_TTL,
                                                 .rdata = rdata});
}

void MDnsProtocolImpl::ProcessQuestion(int sock, const MDnsMessage &msg)
{
    const sockaddr *saddrIf = listener_.GetSockAddr(sock);
    if (saddrIf == nullptr) {
        NETMGR_EXT_LOG_W("mdns_log ProcessQuestion saddrIf is null");
        return;
    }
    if (msg.header.qdcount != msg.questions.size()) {
        NETMGR_EXT_LOG_W("mdns_log ProcessQuestion qdcount is error");
        return;
    }
    std::any anyAddr;
    DNSProto::RRType anyAddrType;
    if (saddrIf->sa_family == AF_INET6) {
        anyAddr = reinterpret_cast<const sockaddr_in6 *>(saddrIf)->sin6_addr;
        anyAddrType = DNSProto::RRTYPE_AAAA;
    } else {
        anyAddr = reinterpret_cast<const sockaddr_in *>(saddrIf)->sin_addr;
        anyAddrType = DNSProto::RRTYPE_A;
    }
    if (msg.header.qdcount == 0) {
        return;
    }
    int phase = 0;
    MDnsMessage response{};
    response.header.flags = DNSProto::MDNS_ANSWER_FLAGS;
    for (size_t i = 0; i < msg.header.qdcount; ++i) {
        ProcessQuestionRecord(anyAddr, anyAddrType, msg.questions[i], phase, response);
    }
    if (phase < PHASE_DOMAIN) {
        DNSProto::ResourceRecord hostRecord{.name = GetHostDomain(),
                                            .rtype = static_cast<uint16_t>(anyAddrType),
                                            .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                            .ttl = DEFAULT_TTL,
                                            .rdata = anyAddr};
        if (MessageWireSizeEstimate(response) + RecordWireSizeEstimate(hostRecord) <=
            MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
            response.additional.emplace_back(std::move(hostRecord));
        }
    }

    if (phase != 0 && response.answers.size() > 0) {
        MDnsPayload payload = MDnsPayloadParser().ToBytes(response);
        if (payload.size() <= MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
            listener_.Multicast(sock, payload);
        }
    }
}

void MDnsProtocolImpl::ProcessQuestionRecord(const std::any &anyAddr, const DNSProto::RRType &anyAddrType,
                                             const DNSProto::Question &qu, int &phase, MDnsMessage &response)
{
    NETMGR_EXT_LOG_D("mdns_log ProcessQuestionRecord");
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    std::string name = qu.name;
    if (name.empty()) {
        return;
    }
    if (response.answers.size() + response.additional.size() >= MDNS_MAX_RESPONSE_RECORDS) {
        return;
    }
    size_t currentSize = MessageWireSizeEstimate(response);
    if (qu.qtype == DNSProto::RRTYPE_ANY || qu.qtype == DNSProto::RRTYPE_PTR) {
        bool added = false;
        for (const auto &elem : srvMap_) {
            if (!IsTypeValid(elem.second.serviceType) || Decorated(elem.second.serviceType) != name) {
                continue;
            }
            if (response.answers.size() + response.additional.size() + 3u > MDNS_MAX_RESPONSE_RECORDS) {
                break;
            }
            DNSProto::ResourceRecord ptrRecord{.name = name,
                                               .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_PTR),
                                               .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                               .ttl = DEFAULT_TTL,
                                               .rdata = elem.first};
            DNSProto::ResourceRecord srvRecord{
                .name = elem.first,
                .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_SRV),
                .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                .ttl = DEFAULT_TTL,
                .rdata = DNSProto::RDataSrv{
                    .priority = 0,
                    .weight = 0,
                    .port = static_cast<uint16_t>(elem.second.port),
                    .name = GetHostDomain(),
                }};
            DNSProto::ResourceRecord txtRecord{.name = elem.first,
                                               .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_TXT),
                                               .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                               .ttl = DEFAULT_TTL,
                                               .rdata = elem.second.txt};
            size_t addedSize = RecordWireSizeEstimate(ptrRecord) + RecordWireSizeEstimate(srvRecord) +
                               RecordWireSizeEstimate(txtRecord);
            if (currentSize + addedSize > MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
                break;
            }
            response.answers.emplace_back(std::move(ptrRecord));
            response.additional.emplace_back(std::move(srvRecord));
            response.additional.emplace_back(std::move(txtRecord));
            currentSize += addedSize;
            added = true;
        }
        if (added) {
            phase = std::max(phase, PHASE_PTR);
        }
    }
    if (qu.qtype == DNSProto::RRTYPE_ANY || qu.qtype == DNSProto::RRTYPE_SRV) {
        auto iter = srvMap_.find(name);
        if (iter == srvMap_.end()) {
            return;
        }
        DNSProto::ResourceRecord record{
            .name = name,
            .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_SRV),
            .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
            .ttl = DEFAULT_TTL,
            .rdata = DNSProto::RDataSrv{
                .priority = 0,
                .weight = 0,
                .port = static_cast<uint16_t>(iter->second.port),
                .name = GetHostDomain(),
            }};
        if (currentSize + RecordWireSizeEstimate(record) > MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
            return;
        }
        response.answers.emplace_back(std::move(record));
        phase = std::max(phase, PHASE_SRV);
    }
    if (qu.qtype == DNSProto::RRTYPE_ANY || qu.qtype == DNSProto::RRTYPE_TXT) {
        auto iter = srvMap_.find(name);
        if (iter == srvMap_.end()) {
            return;
        }
        DNSProto::ResourceRecord record{.name = name,
                                        .rtype = static_cast<uint16_t>(DNSProto::RRTYPE_TXT),
                                        .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                        .ttl = DEFAULT_TTL,
                                        .rdata = iter->second.txt};
        if (currentSize + RecordWireSizeEstimate(record) > MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
            return;
        }
        response.answers.emplace_back(std::move(record));
        phase = std::max(phase, PHASE_SRV);
    }
    if (qu.qtype == DNSProto::RRTYPE_ANY || qu.qtype == DNSProto::RRTYPE_A || qu.qtype == DNSProto::RRTYPE_AAAA) {
        if (name != GetHostDomain() || (qu.qtype != DNSProto::RRTYPE_ANY && anyAddrType != qu.qtype)) {
            return;
        }
        DNSProto::ResourceRecord record{.name = name,
                                        .rtype = static_cast<uint16_t>(anyAddrType),
                                        .rclass = DNSProto::RRCLASS_IN | MDNS_FLUSH_CACHE_BIT,
                                        .ttl = DEFAULT_TTL,
                                        .rdata = anyAddr};
        if (currentSize + RecordWireSizeEstimate(record) > MDNS_MAX_RESPONSE_MESSAGE_SIZE) {
            return;
        }
        response.answers.emplace_back(std::move(record));
        phase = std::max(phase, PHASE_DOMAIN);
    }
}

void MDnsProtocolImpl::ProcessAnswer(int sock, const MDnsMessage &msg)
{
    const sockaddr *saddrIf = listener_.GetSockAddr(sock);
    if (saddrIf == nullptr) {
        return;
    }
    bool v6 = (saddrIf->sa_family == AF_INET6);
    std::set<std::string> changed;
    AnswerAdmissionContext admission;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        PreparePacketAdmissionLocked(msg, admission.packetPtrInstances, admission.packetSrvDomains);
        for (const auto &item : cacheMap_) {
            if (!item.second.domain.empty() && IsCacheEntryUsableLocked(item.first)) {
                admission.cachedDomains.insert(item.second.domain);
            }
        }
    }
    for (const auto &answer : msg.answers) {
        ProcessAnswerRecordInternal(v6, answer, changed, admission);
    }
    for (const auto &i : msg.additional) {
        ProcessAnswerRecordInternal(v6, i, changed, admission);
    }
    for (const auto &i : changed) {
        RunEventTasks(i);
        KillCache(i);
    }
}

void MDnsProtocolImpl::UpdatePtr(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed)
{
    const std::string *data = std::any_cast<std::string>(&rr.rdata);
    if (data == nullptr) {
        return;
    }

    std::string name = rr.name;
    if (browserMap_.find(name) == browserMap_.end()) {
        return;
    }
    auto &results = browserMap_[name];
    std::string srvName;
    std::string srvType;
    ExtractNameAndType(*data, srvName, srvType);
    if (srvName.empty() || srvType.empty()) {
        return;
    }
    auto res =
        std::find_if(results.begin(), results.end(), [&](const auto &elem) { return elem.serviceName == srvName; });
    if (res == results.end()) {
        if (results.size() >= MAX_RESULTS_PER_TYPE) {
            NETMGR_EXT_LOG_W("mdns_log UpdatePtr results reach limit:[%{public}zu], drop new instance:[%{public}s]",
                             MAX_RESULTS_PER_TYPE, srvName.c_str());
            return;
        }
        results.emplace_back(Result{
            .serviceName = srvName,
            .serviceType = srvType,
            .state = State::ADD,
        });
    }
    res = std::find_if(results.begin(), results.end(), [&](const auto &elem) { return elem.serviceName == srvName; });
    if (res->serviceName != srvName || res->state == State::DEAD) {
        res->state = State::REFRESH;
        res->serviceName = srvName;
    }
    if (rr.ttl == 0) {
        res->state = State::REMOVE;
    }
    if (res->state != State::LIVE && res->state != State::DEAD) {
        changed.emplace(name);
    }
    res->ttl = std::min(rr.ttl, MDNS_MAX_CACHE_TTL_SECONDS);
    res->refrehTime = MilliSecondsSinceEpoch();
}

void MDnsProtocolImpl::UpdateSrv(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed)
{
    const DNSProto::RDataSrv *srv = std::any_cast<DNSProto::RDataSrv>(&rr.rdata);
    if (srv == nullptr) {
        return;
    }
    std::string name = rr.name;
    if (cacheMap_.find(name) == cacheMap_.end()) {
        ExtractNameAndType(name, cacheMap_[name].serviceName, cacheMap_[name].serviceType);
        cacheMap_[name].state = State::ADD;
        cacheMap_[name].domain = srv->name;
        cacheMap_[name].port = srv->port;
    }
    Result &result = cacheMap_[name];
    if (result.domain != srv->name || result.port != srv->port || result.state == State::DEAD) {
        if (result.state != State::ADD) {
            result.state = State::REFRESH;
        }
        result.domain = srv->name;
        result.port = srv->port;
    }
    if (rr.ttl == 0) {
        result.state = State::REMOVE;
    }
    if (result.state != State::LIVE && result.state != State::DEAD) {
        changed.emplace(name);
    }
    result.ttl = std::min(rr.ttl, MDNS_MAX_CACHE_TTL_SECONDS);
    result.refrehTime = MilliSecondsSinceEpoch();
    result.hasSrv = rr.ttl > 0;
    if (rr.ttl > 0) {
        PromotePendingHostLocked(srv->name, changed);
        UpdateBrowserProbeSrvLocked(name, srv->name, srv->port);
    }
}

void MDnsProtocolImpl::UpdateTxt(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed)
{
    const TxtRecordEncoded *txt = std::any_cast<TxtRecordEncoded>(&rr.rdata);
    if (txt == nullptr) {
        return;
    }
    std::string name = rr.name;
    if (cacheMap_.find(name) == cacheMap_.end()) {
        ExtractNameAndType(name, cacheMap_[name].serviceName, cacheMap_[name].serviceType);
        cacheMap_[name].state = State::ADD;
        cacheMap_[name].txt = *txt;
    }
    Result &result = cacheMap_[name];
    if (result.txt != *txt || result.state == State::DEAD) {
        if (result.state != State::ADD) {
            result.state = State::REFRESH;
        }
        result.txt = *txt;
    }
    if (rr.ttl == 0) {
        result.state = State::REMOVE;
    }
    if (result.state != State::LIVE && result.state != State::DEAD) {
        changed.emplace(name);
    }
    result.ttl = std::min(rr.ttl, MDNS_MAX_CACHE_TTL_SECONDS);
    result.refrehTime = MilliSecondsSinceEpoch();
    result.hasTxt = rr.ttl > 0;
}

void MDnsProtocolImpl::UpdateAddr(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed)
{
    if (v6 != (rr.rtype == DNSProto::RRTYPE_AAAA)) {
        return;
    }
    const std::string addr = AddrToString(rr.rdata);
    bool v6rr = (rr.rtype == DNSProto::RRTYPE_AAAA);
    if (addr.empty()) {
        return;
    }
    std::string name = rr.name;
    if (cacheMap_.find(name) == cacheMap_.end()) {
        ExtractNameAndType(name, cacheMap_[name].serviceName, cacheMap_[name].serviceType);
        cacheMap_[name].state = State::ADD;
        cacheMap_[name].ipv6 = v6rr;
        cacheMap_[name].addr = addr;
    }
    Result &result = cacheMap_[name];
    if (result.addr != addr || result.ipv6 != v6rr || result.state == State::DEAD) {
        result.state = State::REFRESH;
        result.addr = addr;
        result.ipv6 = v6rr;
    }
    if (rr.ttl == 0) {
        result.state = State::REMOVE;
    }
    if (result.state != State::LIVE && result.state != State::DEAD) {
        changed.emplace(name);
    }
    result.ttl = std::min(rr.ttl, MDNS_MAX_CACHE_TTL_SECONDS);
    result.refrehTime = MilliSecondsSinceEpoch();
    result.hasAddr = rr.ttl > 0;
    if (rr.ttl > 0) {
        UpdateBrowserProbeAddrLocked(name, addr);
    }
}

bool MDnsProtocolImpl::IsAllowedAnswerNameLocked(const std::string &name)
{
    if (name.empty() || !IsDomainValid(name)) {
        return false;
    }
    std::shared_lock<std::shared_mutex> lock(configMutex_);
    const std::string &topDomain = config_.topDomain;
    if (topDomain.empty() || !EndsWith(name, topDomain) || name.size() <= topDomain.size()) {
        return false;
    }
    return true;
}

bool MDnsProtocolImpl::IsServiceInstanceNameLocked(const std::string &name)
{
    std::string srvName;
    std::string srvType;
    ExtractNameAndType(name, srvName, srvType);
    return !srvName.empty() && IsTypeValid(srvType) &&
        Decorated(srvName + MDNS_DOMAIN_SPLITER_STR + srvType) == name;
}

bool MDnsProtocolImpl::StorePendingHostLocked(const std::string &name, bool v6, const std::string &addr,
    uint32_t ttl)
{
    int64_t now = MilliSecondsSinceEpoch();
    for (auto iter = pendingHostRecords_.begin(); iter != pendingHostRecords_.end();) {
        if (iter->second.refrehTime + MDNS_PENDING_HOST_TTL_MS <= now) {
            iter = pendingHostRecords_.erase(iter);
        } else {
            ++iter;
        }
    }
    if (ttl == 0) {
        pendingHostRecords_.erase(name);
        return false;
    }
    auto existing = pendingHostRecords_.find(name);
    if (existing != pendingHostRecords_.end()) {
        existing->second.addr = addr;
        existing->second.ipv6 = v6;
        existing->second.ttl = std::min(ttl, MDNS_MAX_CACHE_TTL_SECONDS);
        existing->second.refrehTime = now;
        existing->second.hasAddr = true;
        return true;
    }
    if (pendingHostRecords_.size() >= MDNS_MAX_PENDING_ADMIT_HOSTS) {
        NETMGR_EXT_LOG_W("mdns_log pending host admission reached limit:[%{public}zu], drop:[%{public}s]",
            MDNS_MAX_PENDING_ADMIT_HOSTS, name.c_str());
        return false;
    }
    Result record;
    record.state = State::ADD;
    record.addr = addr;
    record.ipv6 = v6;
    record.ttl = std::min(ttl, MDNS_MAX_CACHE_TTL_SECONDS);
    record.refrehTime = now;
    record.hasAddr = true;
    ExtractNameAndType(name, record.serviceName, record.serviceType);
    pendingHostRecords_[name] = std::move(record);
    return true;
}

void MDnsProtocolImpl::PromotePendingHostLocked(const std::string &host, std::set<std::string> &changed)
{
    auto pendingIter = pendingHostRecords_.find(host);
    if (pendingIter == pendingHostRecords_.end()) {
        return;
    }
    Result pending = pendingIter->second;
    pendingHostRecords_.erase(pendingIter);
    int64_t now = MilliSecondsSinceEpoch();
    if (pending.ttl == 0 || pending.refrehTime + MDNS_PENDING_HOST_TTL_MS <= now ||
        !IsAllowedAnswerNameLocked(host)) {
        return;
    }
    std::string serviceName;
    std::string serviceType;
    ExtractNameAndType(host, serviceName, serviceType);
    if (!EnsureCacheCapacityLocked(host, serviceName.size() + serviceType.size() + pending.addr.size())) {
        return;
    }
    if (cacheMap_.find(host) == cacheMap_.end() || !IsCacheEntryUsableLocked(host)) {
        if (cacheMap_.find(host) != cacheMap_.end()) {
            EraseCacheEntryLocked(host);
        }
        Result &entry = cacheMap_[host];
        entry = Result{};
        entry.serviceName = serviceName;
        entry.serviceType = serviceType;
        entry.state = State::ADD;
    }
    Result &entry = cacheMap_[host];
    if (entry.addr != pending.addr || entry.ipv6 != pending.ipv6 || entry.state == State::DEAD) {
        if (entry.state != State::ADD) {
            entry.state = State::REFRESH;
        }
        entry.addr = pending.addr;
        entry.ipv6 = pending.ipv6;
    }
    if (entry.state != State::LIVE && entry.state != State::DEAD) {
        changed.emplace(host);
    }
    entry.ttl = pending.ttl;
    entry.refrehTime = now;
    entry.hasAddr = true;
    UpdateBrowserProbeAddrLocked(host, entry.addr);
}

bool MDnsProtocolImpl::IsActiveBrowserTypeLocked(const std::string &serviceType)
{
    return browserMap_.find(Decorated(serviceType)) != browserMap_.end();
}

bool MDnsProtocolImpl::HasAssociatedSrvLocked(const std::string &name)
{
    auto iter = cacheMap_.find(name);
    if (iter == cacheMap_.end() || !IsCacheEntryUsableLocked(name)) {
        return false;
    }
    const Result &entry = iter->second;
    if (entry.hasSrv || !entry.domain.empty() || entry.port > 0 || entry.hasTxt || !entry.txt.empty()) {
        return true;
    }
    // Resolve placeholder waiting for the first SRV/TXT answer or a generic instance entry.
    if (entry.ttl == 0 && (entry.state == State::ADD || entry.state == State::REFRESH)) {
        return true;
    }
    // An address-only cache entry is a host record, not a service instance.
    return !entry.hasAddr && entry.addr.empty();
}

bool MDnsProtocolImpl::HasAssociatedAddrLocked(const std::string &name)
{
    auto iter = cacheMap_.find(name);
    if (iter == cacheMap_.end() || !IsCacheEntryUsableLocked(name)) {
        return false;
    }
    const Result &entry = iter->second;
    if (entry.hasAddr || !entry.addr.empty()) {
        return true;
    }
    // ResolveFromNet placeholder for a domain waiting for A/AAAA.
    return entry.ttl == 0 && entry.domain == name &&
        (entry.state == State::ADD || entry.state == State::REFRESH);
}

bool MDnsProtocolImpl::IsBrowserKnownInstanceLocked(const std::string &name)
{
    std::string srvName;
    std::string srvType;
    ExtractNameAndType(name, srvName, srvType);
    if (srvName.empty() || !IsTypeValid(srvType) ||
        Decorated(srvName + MDNS_DOMAIN_SPLITER_STR + srvType) != name) {
        return false;
    }
    auto iter = browserMap_.find(Decorated(srvType));
    if (iter == browserMap_.end()) {
        return false;
    }
    for (const auto &res : iter->second) {
        if (res.serviceName == srvName && res.serviceType == srvType) {
            return true;
        }
    }
    return false;
}

void MDnsProtocolImpl::PruneExpiredCacheLocked()
{
    int64_t now = MilliSecondsSinceEpoch();
    for (auto iter = cacheMap_.begin(); iter != cacheMap_.end();) {
        const Result &entry = iter->second;
        int64_t ttlMs = static_cast<int64_t>(entry.ttl) * 1000LL;
        bool expired = entry.ttl > 0 && ttlMs <= (now - entry.refrehTime);
        bool stalePending = entry.ttl == 0 && (entry.state == State::ADD || entry.state == State::REFRESH) &&
            entry.refrehTime > 0 && (now - entry.refrehTime > MDNS_MAX_PENDING_CACHE_MS);
        if (entry.state == State::REMOVE || expired || stalePending) {
            std::string key = iter->first;
            ++iter;
            EraseCacheEntryLocked(key);
        } else {
            ++iter;
        }
    }
}

void MDnsProtocolImpl::AddPendingResolveCallbackLocked(const std::string &key, const sptr<IResolveCallback> &cb)
{
    if (key.empty() || cb == nullptr || cb->AsObject() == nullptr) {
        return;
    }
    auto &callbacks = pendingResolveCallbacks_[key];
    if (callbacks.size() >= MDNS_MAX_RESOLVE_CALLBACKS_PER_KEY) {
        return;
    }
    for (const auto &existing : callbacks) {
        if (existing != nullptr && existing->AsObject() != nullptr && existing->AsObject() == cb->AsObject()) {
            return;
        }
    }
    callbacks.emplace_back(cb);
}

void MDnsProtocolImpl::RemovePendingResolveCallback(const sptr<IResolveCallback> &cb)
{
    if (cb == nullptr || cb->AsObject() == nullptr) {
        return;
    }
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    for (auto iter = pendingResolveCallbacks_.begin(); iter != pendingResolveCallbacks_.end();) {
        auto &callbacks = iter->second;
        callbacks.erase(std::remove_if(callbacks.begin(), callbacks.end(),
            [&cb](const sptr<IResolveCallback> &item) {
                return item != nullptr && item->AsObject() != nullptr && item->AsObject() == cb->AsObject();
            }), callbacks.end());
        if (callbacks.empty()) {
            iter = pendingResolveCallbacks_.erase(iter);
        } else {
            ++iter;
        }
    }
}

void MDnsProtocolImpl::EraseCacheEntryLocked(const std::string &key)
{
    cacheMap_.erase(key);
    taskOnChange_.erase(key);
    auto pending = pendingResolveCallbacks_.find(key);
    if (pending != pendingResolveCallbacks_.end()) {
        auto callbacks = std::move(pending->second);
        pendingResolveCallbacks_.erase(pending);
        for (const auto &cb : callbacks) {
            if (cb == nullptr) {
                continue;
            }
            // The same callback may be waiting under both instance and domain keys; deliver the timeout once.
            for (auto other = pendingResolveCallbacks_.begin(); other != pendingResolveCallbacks_.end();) {
                auto &list = other->second;
                list.erase(std::remove_if(list.begin(), list.end(),
                    [&cb](const sptr<IResolveCallback> &item) { return item == cb; }), list.end());
                if (list.empty()) {
                    other = pendingResolveCallbacks_.erase(other);
                } else {
                    ++other;
                }
            }
            AddCriticalTask([cb]() {
                cb->HandleResolveResult(MDnsServiceInfo{}, NET_MDNS_ERR_TIMEOUT);
                return true;
            });
        }
    }
}

bool MDnsProtocolImpl::EnsureCacheCapacityLocked(const std::string &name, size_t entryBytes)
{
    auto existing = cacheMap_.find(name);
    if (existing != cacheMap_.end()) {
        size_t oldBytes = CacheEntryBytes(existing->second);
        if (entryBytes <= oldBytes) {
            return true;
        }
    }
    PruneExpiredCacheLocked();
    size_t totalBytes = 0;
    size_t entryCount = 0;
    for (const auto &item : cacheMap_) {
        if (item.first == name) {
            continue;
        }
        totalBytes += CacheEntryBytes(item.second);
        ++entryCount;
    }
    while (entryCount + 1 > MDNS_MAX_CACHE_ENTRIES || totalBytes + entryBytes > MDNS_MAX_CACHE_BYTES) {
        auto victim = cacheMap_.end();
        for (auto iter = cacheMap_.begin(); iter != cacheMap_.end(); ++iter) {
            if (iter->first == name) {
                continue;
            }
            if (victim == cacheMap_.end() || iter->second.refrehTime < victim->second.refrehTime) {
                victim = iter;
            }
        }
        if (victim == cacheMap_.end()) {
            NETMGR_EXT_LOG_W("mdns_log cache size reached limit:[%{public}zu], drop record:[%{public}s]",
                MDNS_MAX_CACHE_ENTRIES, name.c_str());
            return false;
        }
        totalBytes -= CacheEntryBytes(victim->second);
        --entryCount;
        std::string victimKey = victim->first;
        EraseCacheEntryLocked(victimKey);
    }
    return true;
}

bool MDnsProtocolImpl::EnsurePendingResolveCapacityLocked(const std::string &name)
{
    size_t pending = 0;
    for (const auto &item : cacheMap_) {
        if (item.first == name) {
            continue;
        }
        const Result &entry = item.second;
        if (entry.ttl == 0 && (entry.state == State::ADD || entry.state == State::REFRESH)) {
            ++pending;
        }
    }
    if (pending >= MDNS_MAX_PENDING_RESOLVE) {
        NETMGR_EXT_LOG_W("mdns_log pending resolve reached limit:[%{public}zu], drop:[%{public}s]",
            MDNS_MAX_PENDING_RESOLVE, name.c_str());
        return false;
    }
    return true;
}

void MDnsProtocolImpl::PreparePacketAdmissionLocked(const MDnsMessage &msg, std::set<std::string> &packetPtrInstances,
    std::set<std::string> &packetSrvDomains)
{
    packetPtrInstances.clear();
    packetSrvDomains.clear();
    auto collectPtr = [&](const std::vector<DNSProto::ResourceRecord> &records) {
        for (const auto &rr : records) {
            if (rr.rtype != DNSProto::RRTYPE_PTR || !IsAllowedAnswerNameLocked(rr.name) ||
                browserMap_.find(rr.name) == browserMap_.end()) {
                continue;
            }
            const std::string *data = std::any_cast<std::string>(&rr.rdata);
            if (data == nullptr) {
                continue;
            }
            std::string srvName;
            std::string srvType;
            ExtractNameAndType(*data, srvName, srvType);
            if (srvName.empty() || !IsTypeValid(srvType) || Decorated(srvType) != rr.name) {
                continue;
            }
            packetPtrInstances.insert(Decorated(srvName + MDNS_DOMAIN_SPLITER_STR + srvType));
        }
    };
    collectPtr(msg.answers);
    collectPtr(msg.additional);

    auto collectSrv = [&](const std::vector<DNSProto::ResourceRecord> &records) {
        for (const auto &rr : records) {
            if (rr.rtype != DNSProto::RRTYPE_SRV || !IsAllowedAnswerNameLocked(rr.name)) {
                continue;
            }
            std::string srvName;
            std::string srvType;
            ExtractNameAndType(rr.name, srvName, srvType);
            bool validInstance = IsServiceInstanceNameLocked(rr.name);
            bool known = validInstance &&
                (HasAssociatedSrvLocked(rr.name) ||
                 packetPtrInstances.find(rr.name) != packetPtrInstances.end() ||
                 IsBrowserKnownInstanceLocked(rr.name) || IsActiveBrowserTypeLocked(srvType));
            if (!known) {
                continue;
            }
            const DNSProto::RDataSrv *srv = std::any_cast<DNSProto::RDataSrv>(&rr.rdata);
            if (srv == nullptr || !IsAllowedAnswerNameLocked(srv->name)) {
                continue;
            }
            packetSrvDomains.insert(srv->name);
        }
    };
    collectSrv(msg.answers);
    collectSrv(msg.additional);
}

void MDnsProtocolImpl::ProcessAnswerRecordInternal(bool v6, const DNSProto::ResourceRecord &rr,
    std::set<std::string> &changed, const AnswerAdmissionContext &admission)
{
    NETMGR_EXT_LOG_D("mdns_log ProcessAnswerRecord, type=[%{public}d]", rr.rtype);
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    std::string name = rr.name;
    if (!IsAllowedAnswerNameLocked(name)) {
        return;
    }
    bool exists = IsCacheEntryUsableLocked(name);
    if (rr.rtype == DNSProto::RRTYPE_PTR) {
        if (browserMap_.find(name) == browserMap_.end()) {
            return;
        }
        const std::string *data = std::any_cast<std::string>(&rr.rdata);
        if (data == nullptr) {
            return;
        }
        std::string srvName;
        std::string srvType;
        ExtractNameAndType(*data, srvName, srvType);
        if (srvName.empty() || !IsTypeValid(srvType) || Decorated(srvType) != name) {
            return;
        }
        UpdatePtr(v6, rr, changed);
        return;
    }
    if (cacheMap_.find(name) == cacheMap_.end() && browserMap_.find(name) == browserMap_.end() &&
        srvMap_.find(name) != srvMap_.end()) {
        return;
    }
    if (rr.rtype == DNSProto::RRTYPE_SRV || rr.rtype == DNSProto::RRTYPE_TXT) {
        std::string srvName;
        std::string srvType;
        ExtractNameAndType(name, srvName, srvType);
        bool validInstance = IsServiceInstanceNameLocked(name);
        bool knownInstance = validInstance &&
            (HasAssociatedSrvLocked(name) ||
             admission.packetPtrInstances.find(name) != admission.packetPtrInstances.end() ||
             IsBrowserKnownInstanceLocked(name) || IsActiveBrowserTypeLocked(srvType));
        if (!knownInstance) {
            return;
        }
        if (rr.ttl == 0 && !exists) {
            return;
        }
        const DNSProto::RDataSrv *srv = nullptr;
        const TxtRecordEncoded *txt = nullptr;
        if (rr.rtype == DNSProto::RRTYPE_SRV) {
            srv = std::any_cast<DNSProto::RDataSrv>(&rr.rdata);
            if (srv == nullptr || !IsAllowedAnswerNameLocked(srv->name)) {
                return;
            }
        } else {
            txt = std::any_cast<TxtRecordEncoded>(&rr.rdata);
            if (txt == nullptr || txt->size() > MDNS_MAX_TXT_RECORD_SIZE) {
                return;
            }
        }
        if (!exists && cacheMap_.find(name) != cacheMap_.end()) {
            EraseCacheEntryLocked(name);
        }
        const Result *old = exists ? &cacheMap_[name] : nullptr;
        std::string serviceName;
        std::string serviceType;
        if (old != nullptr) {
            serviceName = old->serviceName;
            serviceType = old->serviceType;
        } else {
            ExtractNameAndType(name, serviceName, serviceType);
        }
        size_t entryBytes = serviceName.size() + serviceType.size();
        if (rr.rtype == DNSProto::RRTYPE_SRV) {
            entryBytes += srv->name.size();
            if (old != nullptr) {
                entryBytes += old->addr.size() + old->txt.size();
            }
        } else {
            entryBytes += txt->size();
            if (old != nullptr) {
                entryBytes += old->domain.size() + old->addr.size();
            }
        }
        if (!EnsureCacheCapacityLocked(name, entryBytes)) {
            return;
        }
        if (rr.rtype == DNSProto::RRTYPE_SRV) {
            UpdateSrv(v6, rr, changed);
            return;
        }
        UpdateTxt(v6, rr, changed);
        return;
    }
    if (rr.rtype == DNSProto::RRTYPE_A || rr.rtype == DNSProto::RRTYPE_AAAA) {
        if (v6 != (rr.rtype == DNSProto::RRTYPE_AAAA)) {
            return;
        }
        if (rr.ttl == 0 && !exists) {
            return;
        }
        std::string addr = AddrToString(rr.rdata);
        if (addr.empty()) {
            return;
        }
        bool knownHost = HasAssociatedAddrLocked(name) ||
            admission.packetSrvDomains.find(name) != admission.packetSrvDomains.end() ||
            admission.cachedDomains.find(name) != admission.cachedDomains.end() || name == GetHostDomain();
        if (!knownHost) {
            // Split-packet responder compatibility: hold unknown host addresses in a bounded, short-lived
            // pending table instead of the main cache. They only enter cacheMap_ if a later SRV associates
            // them; otherwise they expire without polluting the host cache.
            if (browserMap_.empty() || IsServiceInstanceNameLocked(name)) {
                return;
            }
            (void)StorePendingHostLocked(name, v6, addr, rr.ttl);
            return;
        }
        if (!exists && cacheMap_.find(name) != cacheMap_.end()) {
            EraseCacheEntryLocked(name);
        }
        const Result *old = exists ? &cacheMap_[name] : nullptr;
        std::string serviceName;
        std::string serviceType;
        if (old != nullptr) {
            serviceName = old->serviceName;
            serviceType = old->serviceType;
        } else {
            ExtractNameAndType(name, serviceName, serviceType);
        }
        size_t entryBytes = serviceName.size() + serviceType.size() + addr.size();
        if (old != nullptr) {
            entryBytes += old->domain.size() + old->txt.size();
        }
        if (!EnsureCacheCapacityLocked(name, entryBytes)) {
            return;
        }
        UpdateAddr(v6, rr, changed);
        return;
    }
    NETMGR_EXT_LOG_D("mdns_log Unknown packet received, type=[%{public}d]", rr.rtype);
}

void MDnsProtocolImpl::ProcessAnswerRecord(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed)
{
    AnswerAdmissionContext admission;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        for (const auto &item : cacheMap_) {
            if (!item.second.domain.empty() && IsCacheEntryUsableLocked(item.first)) {
                admission.cachedDomains.insert(item.second.domain);
            }
        }
    }
    ProcessAnswerRecordInternal(v6, rr, changed, admission);
}

std::string MDnsProtocolImpl::GetHostDomain()
{
    std::unique_lock<std::shared_mutex> lock(configMutex_);
    if (config_.hostname.empty()) {
        char buffer[MDNS_MAX_DOMAIN_LABEL];
        if (gethostname(buffer, sizeof(buffer)) == 0) {
            config_.hostname = buffer;
            static auto uid = []() {
                std::random_device rd;
                return rd();
            }();
            config_.hostname += std::to_string(uid);
        }
    }
    auto hostname = config_.hostname;
    lock.unlock();
    return Decorated(hostname);
}

void MDnsProtocolImpl::AddTask(const Task &task, bool atonce)
{
    // Keep listener start in Register/Discovery (outside protocol mutex) to avoid lock inversion with
    // listener stop/join; the queue itself is bounded so an unavailable listener cannot grow memory forever.
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (taskQueue_.size() >= MDNS_MAX_TASK_QUEUE_SIZE) {
            NETMGR_EXT_LOG_W("mdns_log taskQueue reached limit:[%{public}zu], drop task", MDNS_MAX_TASK_QUEUE_SIZE);
            return;
        }
        taskQueue_.emplace_back(task);
    }
    if (atonce) {
        listener_.TriggerRefresh();
    }
}

void MDnsProtocolImpl::AddCriticalTask(const Task &task, bool atonce)
{
    // Control-plane results (register/resolve/discovery callbacks and queries) use a separate bounded
    // queue so an inbound packet flood cannot silently drop the only result a caller is waiting for.
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (criticalTaskQueue_.size() >= MDNS_MAX_TASK_QUEUE_SIZE) {
            NETMGR_EXT_LOG_W("mdns_log criticalTaskQueue reached limit:[%{public}zu], drop task",
                MDNS_MAX_TASK_QUEUE_SIZE);
            return;
        }
        criticalTaskQueue_.emplace_back(task);
    }
    if (atonce) {
        listener_.TriggerRefresh();
    }
}

MDnsServiceInfo MDnsProtocolImpl::ConvertResultToInfo(const MDnsProtocolImpl::Result &result)
{
    MDnsServiceInfo info;
    info.name = result.serviceName;
    info.type = result.serviceType;
    if (!result.addr.empty()) {
        info.family = result.ipv6 ? MDnsServiceInfo::IPV6 : MDnsServiceInfo::IPV4;
    }
    info.addr = result.addr;
    info.port = result.port;
    info.txtRecord = result.txt;
    return info;
}

bool MDnsProtocolImpl::IsCacheAvailable(const std::string &key)
{
    constexpr int64_t ms2S = 1000LL;
    auto iter = cacheMap_.find(key);
    if (iter == cacheMap_.end()) {
        return false;
    }
    return static_cast<int64_t>(iter->second.ttl) * ms2S >
           (MilliSecondsSinceEpoch() - iter->second.refrehTime);
}

bool MDnsProtocolImpl::IsCacheEntryUsableLocked(const std::string &key)
{
    auto iter = cacheMap_.find(key);
    if (iter == cacheMap_.end()) {
        return false;
    }
    const Result &entry = iter->second;
    if (entry.state == State::REMOVE || entry.state == State::DEAD) {
        return false;
    }
    if (entry.ttl == 0) {
        return entry.state == State::ADD || entry.state == State::REFRESH;
    }
    int64_t ttlMs = static_cast<int64_t>(entry.ttl) * 1000LL;
    return ttlMs > (MilliSecondsSinceEpoch() - entry.refrehTime);
}

bool MDnsProtocolImpl::IsDomainCacheAvailable(const std::string &key)
{
    return IsCacheAvailable(key) && !cacheMap_[key].addr.empty();
}

bool MDnsProtocolImpl::IsInstanceCacheAvailable(const std::string &key)
{
    return IsCacheAvailable(key) && !cacheMap_[key].domain.empty();
}

bool MDnsProtocolImpl::IsBrowserAvailable(const std::string &key)
{
    return browserMap_.find(key) != browserMap_.end() && !browserMap_[key].empty();
}

void MDnsProtocolImpl::AddEvent(const std::string &key, const Task &task)
{
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    auto &tasks = taskOnChange_[key];
    if (tasks.size() >= MDNS_MAX_TASK_QUEUE_SIZE) {
        NETMGR_EXT_LOG_W("mdns_log event task queue reached limit:[%{public}zu], drop key:[%{public}s]",
            MDNS_MAX_TASK_QUEUE_SIZE, key.c_str());
        return;
    }
    tasks.emplace_back(task);
}

void MDnsProtocolImpl::RunTaskQueue(std::list<Task> &queue)
{
    std::list<Task> tasks;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        tasks.swap(queue);
    }
    std::list<Task> remaining;
    for (auto &func : tasks) {
        if (!func()) {
            remaining.emplace_back(std::move(func));
        }
    }
    if (!remaining.empty()) {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        queue.splice(queue.begin(), remaining);
    }
}

void MDnsProtocolImpl::RunEventTasks(const std::string &key)
{
    std::list<Task> tasks;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        auto iter = taskOnChange_.find(key);
        if (iter == taskOnChange_.end()) {
            return;
        }
        tasks.swap(iter->second);
    }
    std::list<Task> remaining;
    for (auto &func : tasks) {
        if (!func()) {
            remaining.emplace_back(std::move(func));
        }
    }
    if (remaining.empty()) {
        return;
    }
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    auto iter = taskOnChange_.find(key);
    if (iter != taskOnChange_.end()) {
        iter->second.splice(iter->second.begin(), remaining);
    }
}

void MDnsProtocolImpl::KillCache(const std::string &key)
{
    NETMGR_EXT_LOG_D("mdns_log KillCache");
    std::vector<MDnsServiceInfo> lostInfos;
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        if (IsBrowserAvailable(key) && browserMap_.find(key) != browserMap_.end()) {
            for (auto it = browserMap_[key].begin(); it != browserMap_[key].end();) {
                KillBrowseCache(key, it, &lostInfos);
            }
        }
        auto iter = cacheMap_.find(key);
        if (iter != cacheMap_.end()) {
            auto &elem = iter->second;
            if (elem.state == State::REMOVE) {
                elem.state = State::DEAD;
                EraseCacheEntryLocked(key);
            } else if ((elem.state == State::ADD || elem.state == State::REFRESH) && IsCacheAvailable(key)) {
                elem.state = State::LIVE;
            }
        }
        if (!lostInfos.empty()) {
            callbacks = GetDiscoveryCallbacksLocked(key);
        }
    }
    for (const auto &cb : callbacks) {
        if (!IsDiscoveryCallbackUsable(cb)) {
            continue;
        }
        for (const auto &info : lostInfos) {
            cb->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
        }
    }
}

void MDnsProtocolImpl::KillBrowseCache(const std::string &key, std::vector<Result>::iterator &it,
    std::vector<MDnsServiceInfo> *lostInfos)
{
    NETMGR_EXT_LOG_D("mdns_log KillBrowseCache");
    if (it->state == State::REMOVE) {
        it->state = State::DEAD;
        auto info = ConvertResultToInfo(*it);
        if (lostInfos != nullptr) {
            lostInfos->emplace_back(info);
        } else {
            for (const auto &cb : GetDiscoveryCallbacksLocked(key)) {
                // LCOV_EXCL_START
                if (cb == nullptr || cb->AsObject() == nullptr) {
                    continue;
                }
                // LCOV_EXCL_STOP
                NETMGR_EXT_LOG_D("mdns_log HandleServiceLost");
                cb->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
            }
        }
        std::string fullName = Decorated(it->serviceName + MDNS_DOMAIN_SPLITER_STR + it->serviceType);
        EraseCacheEntryLocked(fullName);
        it = browserMap_[key].erase(it);
    } else if (it->state == State::ADD || it->state == State::REFRESH) {
        it->state = State::LIVE;
        it++;
    } else {
        it++;
    }
}

int32_t MDnsProtocolImpl::StopCbMap(const std::string &serviceType)
{
    NETMGR_EXT_LOG_D("mdns_log StopCbMap");
    std::vector<sptr<IDiscoveryCallback>> callbacks;
    std::vector<MDnsServiceInfo> lostInfos;
    {
        std::lock_guard<std::recursive_mutex> guard(mutex_);
        std::string name = Decorated(serviceType);
        callbacks = GetDiscoveryCallbacksLocked(name);
        typeCallbacks_.erase(name);
        taskOnChange_.erase(name);
        auto it = browserMap_.find(name);
        if (it != browserMap_.end()) {
            for (const auto &res : it->second) {
                lostInfos.emplace_back(ConvertResultToInfo(res));
            }
            browserMap_.erase(it);
        }
    }
    if (!lostInfos.empty()) {
        NETMGR_EXT_LOG_I("mdns_log StopCbMap res size:[%{public}zu]", lostInfos.size());
        for (const auto &cb : callbacks) {
            // LCOV_EXCL_START
            if (cb == nullptr || cb->AsObject() == nullptr) {
                continue;
            }
            // LCOV_EXCL_STOP
            for (const auto &info : lostInfos) {
                NETMGR_EXT_LOG_W("mdns_log HandleServiceLost");
                cb->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
            }
        }
    }
    return NETMANAGER_SUCCESS;
}

std::vector<MDnsServiceInfo> MDnsProtocolImpl::StopCbMapSilentlyCollect(const std::string &serviceType)
{
    NETMGR_EXT_LOG_D("mdns_log StopCbMapSilentlyCollect");
    std::vector<MDnsServiceInfo> lostInfos;
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    std::string name = Decorated(serviceType);
    auto it = browserMap_.find(name);
    if (it != browserMap_.end()) {
        for (const auto &res : it->second) {
            lostInfos.emplace_back(ConvertResultToInfo(res));
        }
        browserMap_.erase(it);
    }
    typeCallbacks_.erase(name);
    taskOnChange_.erase(name);
    return lostInfos;
}

std::vector<MDnsServiceInfo> MDnsProtocolImpl::StopCbMapSilentlyCollectForCallback(const std::string &serviceType,
    const sptr<IDiscoveryCallback> &cb)
{
    NETMGR_EXT_LOG_D("mdns_log StopCbMapSilentlyCollectForCallback");
    std::vector<MDnsServiceInfo> lostInfos;
    std::lock_guard<std::recursive_mutex> guard(mutex_);
    std::string name = Decorated(serviceType);
    auto isSame = [&cb](const sptr<IDiscoveryCallback> &item) -> bool {
        return IsSameDiscoveryCallback(item, cb);
    };
    bool removed = false;
    auto iter = typeCallbacks_.find(name);
    if (iter != typeCallbacks_.end()) {
        auto &callbacks = iter->second;
        auto cbIter = std::find_if(callbacks.begin(), callbacks.end(), isSame);
        if (cbIter != callbacks.end()) {
            callbacks.erase(cbIter);
            removed = true;
        }
        if (callbacks.empty()) {
            typeCallbacks_.erase(iter);
        }
    }
    if (!removed) {
        return lostInfos;
    }
    auto browser = browserMap_.find(name);
    if (browser != browserMap_.end()) {
        for (const auto &res : browser->second) {
            if (res.state == State::LIVE || res.state == State::ADD || res.state == State::REFRESH) {
                lostInfos.emplace_back(ConvertResultToInfo(res));
            }
        }
    }
    bool hasRemaining = !GetDiscoveryCallbacksLocked(name).empty();
    if (!hasRemaining) {
        browserMap_.erase(name);
        taskOnChange_.erase(name);
        typeCallbacks_.erase(name);
    }
    return lostInfos;
}

int32_t MDnsProtocolImpl::StopCbMapSilently(const std::string &serviceType)
{
    (void)StopCbMapSilentlyCollect(serviceType);
    return NETMANAGER_SUCCESS;
}
} // namespace NetManagerStandard
} // namespace OHOS
