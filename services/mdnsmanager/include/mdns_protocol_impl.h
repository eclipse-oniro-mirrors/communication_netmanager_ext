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

#ifndef MDNS_MANAGER_H
#define MDNS_MANAGER_H

#include <any>
#include <list>
#include <set>
#include <string>
#include <vector>
#include <shared_mutex>

#include "imdns_service.h"
#include "mdns_common.h"
#include "mdns_packet_parser.h"
#include "mdns_socket_listener.h"
#include "common_event_subscriber.h"
#include "common_event_support.h"
#include "common_event_manager.h"
#include "iservice_registry.h"

namespace OHOS {
namespace NetManagerStandard {

struct MDnsConfig {
    bool ipv6Support = false;
    int configAllIface = true;
    int configLo = true;
    std::string topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string hostname;
};

class MDnsProtocolImpl : public std::enable_shared_from_this<MDnsProtocolImpl> {
public:
    MDnsProtocolImpl() = default;
    ~MDnsProtocolImpl() = default;

    struct Result;
    using TxtRecord = std::map<std::string, std::vector<uint8_t>>;
    using Task = std::function<bool()>;

    enum class State {
        DEAD,
        ADD,
        LIVE,
        REFRESH,
        REMOVE,
    };

    struct Result {
        std::string serviceName;
        std::string serviceType;
        std::string domain;
        int port = -1;
        bool ipv6 = false;
        std::string addr;
        TxtRecordEncoded txt;
        State state = State::DEAD;
        uint32_t ttl = 0;
        int64_t refrehTime = -1;
        int32_t err = NETMANAGER_EXT_SUCCESS;
        // Internal connectivity probe data retained for active browsers when cacheMap_ is pruned/evicted.
        std::string probeHost;
        std::string probeAddr;
        int32_t probePort = -1;
        uint64_t generation = 0;
        bool hasSrv = false;
        bool hasAddr = false;
        bool hasTxt = false;
    };

    struct AnswerAdmissionContext {
        std::set<std::string> packetPtrInstances;
        std::set<std::string> packetSrvDomains;
        std::set<std::string> cachedDomains;
    };

    static void SetScreenState(bool isOn);
    void SetConfig(const MDnsConfig &config);
    bool Browse();
    MDnsConfig GetConfig();
    size_t GetSrvMapSize();

    int32_t Register(const Result &info);
    int32_t Discovery(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb);
    int32_t ResolveInstance(const std::string &instance, const sptr<IResolveCallback> &cb);

    int32_t UnRegister(const std::string &key);
    int32_t StopCbMap(const std::string &key);
    // Like StopCbMap but does NOT notify the old callback with HandleServiceLost (used on overwrite).
    int32_t StopCbMapSilently(const std::string &key);
    // Same cleanup as StopCbMapSilently but returns the browse results to notify outside any lock.
    std::vector<MDnsServiceInfo> StopCbMapSilentlyCollect(const std::string &key);
    // Stop only one subscriber of serviceType; keep shared browse state while other subscribers remain.
    std::vector<MDnsServiceInfo> StopCbMapSilentlyCollectForCallback(const std::string &serviceType,
        const sptr<IDiscoveryCallback> &cb);

    void AddTask(const Task &task, bool atonce = true);
    void AddCriticalTask(const Task &task, bool atonce = true);
    void AddEvent(const std::string &key, const Task &task);

    void Init();
    bool IsAnnouncePayloadWithinLimit(const Result &info);
    int32_t Announce(const Result &info, bool off);
    void ReceivePacket(int sock, const MDnsPayload &payload);
    void RunTaskQueue(std::list<Task> &queue);
    void RunEventTasks(const std::string &key);
    void ProcessQuestion(int sock, const MDnsMessage &msg);
    void ProcessQuestionRecord(const std::any &anyAddr, const DNSProto::RRType &anyAddrType,
                               const DNSProto::Question &qu, int &phase, MDnsMessage &response);
    void ProcessAnswer(int sock, const MDnsMessage &msg);
    void ProcessAnswerRecord(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed);
    bool IsAllowedAnswerNameLocked(const std::string &name);
    bool IsServiceInstanceNameLocked(const std::string &name);
    bool StorePendingHostLocked(const std::string &name, bool v6, const std::string &addr, uint32_t ttl);
    void PromotePendingHostLocked(const std::string &host, std::set<std::string> &changed);
    bool IsActiveBrowserTypeLocked(const std::string &serviceType);
    bool HasAssociatedSrvLocked(const std::string &name);
    bool HasAssociatedAddrLocked(const std::string &name);
    bool IsBrowserKnownInstanceLocked(const std::string &name);
    void PruneExpiredCacheLocked();
    bool EnsureCacheCapacityLocked(const std::string &name, size_t entryBytes = 0);
    void EraseCacheEntryLocked(const std::string &key);
    bool EnsurePendingResolveCapacityLocked(const std::string &name);
    void PreparePacketAdmissionLocked(const MDnsMessage &msg, std::set<std::string> &packetPtrInstances,
        std::set<std::string> &packetSrvDomains);
    void ProcessAnswerRecordInternal(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed,
        const AnswerAdmissionContext &admission);
    void UpdatePtr(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed);
    void UpdateSrv(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed);
    void UpdateTxt(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed);
    void UpdateAddr(bool v6, const DNSProto::ResourceRecord &rr, std::set<std::string> &changed);
    void AppendRecord(std::vector<DNSProto::ResourceRecord> &rrlist, DNSProto::RRType type, const std::string &name,
                      const std::any &rdata);

    bool ResolveInstanceFromCache(const std::string &name, const sptr<IResolveCallback> &cb);
    bool ResolveInstanceFromNet(const std::string &name, const sptr<IResolveCallback> &cb);
    bool ResolveFromCache(const std::string &domain, const sptr<IResolveCallback> &cb);
    bool ResolveFromNet(const std::string &domain, const sptr<IResolveCallback> &cb);
    bool DiscoveryFromCache(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb);
    bool DiscoveryFromNet(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb);
    bool IsCacheAvailable(const std::string &key);
    bool IsCacheEntryUsableLocked(const std::string &key);
    bool IsDomainCacheAvailable(const std::string &key);
    bool IsInstanceCacheAvailable(const std::string &key);
    bool IsBrowserAvailable(const std::string &key);
    void KillCache(const std::string &key);
    MDnsServiceInfo ConvertResultToInfo(const Result &result);

    std::string Decorated(const std::string &name);
    std::string Dotted(const std::string &name) const;
    std::string UnDotted(const std::string &name) const;
    std::string GetHostDomain();

private:
    class MdnsSubscriber : public OHOS::EventFwk::CommonEventSubscriber {
    public:
        explicit MdnsSubscriber(const EventFwk::CommonEventSubscribeInfo &subscribeInfo)
            : OHOS::EventFwk::CommonEventSubscriber(subscribeInfo) {};
        virtual void OnReceiveEvent(const EventFwk::CommonEventData &eventData) override;
    };
    void SubscribeCes();
    void handleOfflineService(const std::string &key, std::vector<Result> &res);
    void handleOfflineService(const std::string &key, std::vector<Result> &res,
        std::vector<std::pair<std::string, Result>> &lostEvents);
    bool IsServiceLost(const Result &result);
    bool ShouldKeepService(const std::string &fullName, const Result &browserResult, uint32_t &checkCount);
    void AddPendingResolveCallbackLocked(const std::string &key, const sptr<IResolveCallback> &cb);
    void RemovePendingResolveCallback(const sptr<IResolveCallback> &cb);
    void UpdateBrowserProbeSrvLocked(const std::string &instanceName, const std::string &hostDomain, int32_t port);
    void UpdateBrowserProbeAddrLocked(const std::string &hostDomain, const std::string &addr);
    void NotifyServiceLost(const std::string &key, const Result &result);
    void KillBrowseCache(const std::string &key, std::vector<Result>::iterator &it,
        std::vector<MDnsServiceInfo> *lostInfos = nullptr);
    bool NotifyBrowserChanges(const std::string &name);
    std::vector<sptr<IDiscoveryCallback>> GetDiscoveryCallbacksLocked(const std::string &name);
    bool HasActiveDiscoveryCallbackLocked(const std::string &name);

    int32_t ConnectControl(int32_t sockfd, sockaddr* serverAddr);
    bool IsConnectivity(const std::string &ip, int32_t port);

public:
    std::map<std::string, Result> srvMap_;

private:
    uint64_t nextSrvGeneration_ = 0;
    int64_t lastRunTime = {-1};
    std::shared_mutex configMutex_;
    MDnsConfig config_;
    MDnsSocketListener listener_;
    std::map<std::string, std::vector<Result>> browserMap_;
    std::map<std::string, Result> cacheMap_;
    std::recursive_mutex mutex_;
    std::list<Task> taskQueue_;
    std::list<Task> criticalTaskQueue_;
    std::map<std::string, std::list<Task>> taskOnChange_;
    std::map<std::string, std::vector<sptr<IResolveCallback>>> pendingResolveCallbacks_;
    std::map<std::string, Result> pendingHostRecords_;
    std::map<std::string, std::vector<sptr<IDiscoveryCallback>>> typeCallbacks_;
    std::shared_ptr<MdnsSubscriber> subscriber_ = nullptr;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif
