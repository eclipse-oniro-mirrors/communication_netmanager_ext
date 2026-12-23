/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#ifndef NET_FIREWALL_INTERCEPT_RECORDER_H
#define NET_FIREWALL_INTERCEPT_RECORDER_H

#include <atomic>
#include <map>
#include <shared_mutex>
#include <string>

#include "ffrt.h"
#include "i_net_intercept_record_callback.h"
#include "netfirewall_common.h"
#include "netfirewall_callback_stub.h"

namespace OHOS {
namespace NetManagerStandard {
class NetFirewallInterceptRecorder : public std::enable_shared_from_this<NetFirewallInterceptRecorder> {
public:
    // Firewall interception log callback
    class FirewallCallback : public OHOS::NetsysNative::NetFirewallCallbackStub {
    public:
        FirewallCallback(std::shared_ptr<NetFirewallInterceptRecorder> recorder) : recorder_(recorder)
        {
            ffrtQueue_ =
                std::make_shared<ffrt::queue>("FirewallCallbackQueue", ffrt::queue_attr().qos(ffrt::qos_utility));
        }

        ~FirewallCallback()
        {
            ffrtQueue_.reset();
            ffrtQueue_ = nullptr;
        }
        virtual int32_t OnIntercept(sptr<InterceptRecord> &record) override;

    private:
        void ReportInterceptWithoutSkip(sptr<InterceptRecord> &record);
        void FlushRecordCacheWithoutSkip();
        void ReportInterceptAudit(const sptr<InterceptRecord> &record);
        std::shared_ptr<NetFirewallInterceptRecorder> recorder_ = nullptr;
        ffrt::mutex taskHandleMutex_;
        ffrt::task_handle recordWithoutSkipTaskHandle_;
        ffrt::task_handle recordTaskHandle_;
        std::shared_ptr<ffrt::queue> ffrtQueue_;
    };

public:
    static std::shared_ptr<NetFirewallInterceptRecorder> GetInstance();
    NetFirewallInterceptRecorder();
    ~NetFirewallInterceptRecorder();

    /**
     * Set current forground user Id
     *
     * @param userId User id
     */
    void SetCurrentUserId(int32_t userId);

    /**
     * Get all interception records
     *
     * @param userId User ID
     * @param requestParam Paging in parameter information
     * @param info Paging data information
     * @return Returns 0 success. Otherwise fail
     */
    int32_t GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info, int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Set the global log switch. Default-policy events are also gated by this switch.
     *
     * @param enabled Global log switch
     */
    void SetGlobalLogEnabled(bool enabled);

    /**
     * Set the log switch of a chain. Missing entries default to enabled.
     *
     * @param chainId Chain ID
     * @param enabled Chain log switch
     */
    void SetChainLogEnabled(int32_t chainId, bool enabled);
    void RemoveChainLogEnabled(int32_t chainId);

    /**
     * Get the number of stale events dropped by reverse lookup.
     *
     * @return Stale event count
     */
    uint64_t GetStaleEventCount() const;

    /**
     * Get the number of ACCEPT events observed.
     *
     * @return ACCEPT event count
     */
    uint64_t GetAcceptEventCount() const;

    /**
     * sync interception records and insert to db
     */
    void SyncRecordCache();

    /**
     * add interception records in cache
     *
     * @param reocrd record object
     */
    void PutRecordCache(sptr<InterceptRecord> reocrd);

    /**
     * get interception records size in cache
     *
     * @return Returns reocrds size
     */
    int32_t GetRecordCacheSize();

    /**
     * Register callback for recevie intercept event
     *
     * @param callback implement of INetFirewallCallback
     * @return 0 if success or -1 if an error occurred
     */
    int32_t RegisterInterceptCallback();

    /**
     * Unregister callback for recevie intercept event
     *
     * @param callback register callback for recevie intercept event
     * @return 0 if success or -1 if an error occurred
     */
    int32_t UnRegisterInterceptCallback();

    /**
     * add interception recordWithoutSkip in cache
     *
     * @param recordWithoutSkip record object
     */
    void PutRecordCacheWithoutSkip(sptr<InterceptRecord> &recordWithoutSkip);

    /**
     * Register to receive callbacks for intercept event
     *
     * @param callback implement of INetFirewallCallback
     * @return 0 if success or -1 if an error occurred
     */
    int32_t RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback);

    /**
     * Unregister to receive callbacks for intercept event
     *
     * @param callback register callback for recevie intercept event
     * @return 0 if success or -1 if an error occurred
     */
    int32_t UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback);

    /**
     * Determine if the notification for an intercept record should be skipped.
     *
     * @param record The intercept record to be evaluated.
     * @return True if the notification should be skipped, false otherwise.
     */
    bool ShouldSkipNotify(sptr<InterceptRecord> &record);

private:
    bool ResolveMatchedRule(sptr<InterceptRecord> &record);
    bool ShouldLog(const sptr<InterceptRecord> &record);

    std::shared_mutex setRecordMutex_;
    std::mutex setRecordWithoutSkipMutex_;
    ffrt::shared_mutex callbackMutex_;
    ffrt::mutex interceptRecordCallbackMutex_;
    ffrt::mutex oldRecordMutex_;
    std::atomic<int32_t> currentUserId_ = 0;
    std::atomic<bool> globalLogEnabled_ = true;
    std::shared_mutex logSwitchMutex_;
    std::map<int32_t, bool> chainLogEnabled_;
    std::atomic<uint64_t> staleEventCount_ = 0;
    std::atomic<uint64_t> acceptEventCount_ = 0;
    std::vector<sptr<InterceptRecord>> recordCache_;
    std::vector<sptr<InterceptRecord>> recordCacheWithoutSkip_;
    std::vector<sptr<INetInterceptRecordCallback>> interceptRecordCallbacks_;
    sptr<OHOS::NetsysNative::INetFirewallCallback> callback_ = nullptr;
    sptr<InterceptRecord> oldRecord_ = nullptr;
    static std::shared_ptr<NetFirewallInterceptRecorder> instance_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_INTERCEPT_RECORDER_H */
