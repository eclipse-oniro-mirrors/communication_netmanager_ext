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

#include <cinttypes>

#include "cJSON.h"
#include "event_info.h"
#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"
#include "netfirewall_intercept_recorder.h"
#include "netfirewall_db_helper.h"
#include "netfirewall_rule_native_helper.h"
#include "netsys_controller.h"
#include "sg_collect_client.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr int32_t RECORD_CACHE_SIZE = 100;
constexpr int64_t RECORD_TASK_DELAY_TIME_MS = 3 * 60 * 1000;
constexpr int64_t IPC_FLUSH_INTERVAL_MS = 1000;
constexpr uint64_t STALE_EVENT_LOG_INTERVAL = 100;
constexpr int64_t FIREWALL_AUDIT_EVENT_ID = 0x03000002;
constexpr const char *FIREWALL_AUDIT_EVENT_VERSION = "1.0";

std::shared_ptr<NetFirewallInterceptRecorder> NetFirewallInterceptRecorder::instance_ = nullptr;

std::shared_ptr<NetFirewallInterceptRecorder> NetFirewallInterceptRecorder::GetInstance()
{
    static std::mutex instanceMutex;
    std::lock_guard<std::mutex> guard(instanceMutex);
    if (instance_ == nullptr) {
        instance_.reset(new NetFirewallInterceptRecorder());
    }
    return instance_;
}

NetFirewallInterceptRecorder::NetFirewallInterceptRecorder()
{
    NETMGR_EXT_LOG_I("NetFirewallInterceptRecorder");
}

NetFirewallInterceptRecorder::~NetFirewallInterceptRecorder()
{
    NETMGR_EXT_LOG_I("~NetFirewallInterceptRecorder");
}

int32_t NetFirewallInterceptRecorder::GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<InterceptRecordPage> &info, int32_t ownerAppId)
{
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("GetInterceptRecords requestParam is null");
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    if (info == nullptr) {
        NETMGR_EXT_LOG_E("GetInterceptRecords info is null");
        return FIREWALL_ERR_INTERNAL;
    }
    std::lock_guard<std::shared_mutex> locker(setRecordMutex_);
    info->pageSize = requestParam->pageSize;
    int32_t ret = NetFirewallDbHelper::GetInstance().QueryInterceptRecord(userId, requestParam, info, ownerAppId);
    if (ret < 0) {
        NETMGR_EXT_LOG_E("GetInterceptRecords error");
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallInterceptRecorder::RegisterInterceptRecordsCallback(
    const sptr<INetInterceptRecordCallback>& callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("Callback ptr is nullptr.");
        return FIREWALL_ERR_INTERNAL;
    }
    std::lock_guard<ffrt::mutex> locker(interceptRecordCallbackMutex_);
    for (auto it = interceptRecordCallbacks_.begin(); it != interceptRecordCallbacks_.end(); ++it) {
        if ((*it)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            return FIREWALL_ERR_INVALID_PARAMETER;
        }
    }
    interceptRecordCallbacks_.emplace_back(callback);
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallInterceptRecorder::UnregisterInterceptRecordsCallback(
    const sptr<INetInterceptRecordCallback> &callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("Callback ptr is nullptr.");
        return FIREWALL_ERR_INTERNAL;
    }

    std::lock_guard<ffrt::mutex> locker(interceptRecordCallbackMutex_);
    for (auto it = interceptRecordCallbacks_.begin(); it != interceptRecordCallbacks_.end(); ++it) {
        if ((*it)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            interceptRecordCallbacks_.erase(it);
            return FIREWALL_SUCCESS;
        }
    }
    return FIREWALL_SUCCESS;
}

void NetFirewallInterceptRecorder::SetCurrentUserId(int32_t userId)
{
    NETMGR_EXT_LOG_I("SetCurrentUserId userid = %{public}d", userId);
    std::lock_guard<std::shared_mutex> locker(setRecordMutex_);
    currentUserId_ = userId;
}

void NetFirewallInterceptRecorder::SetGlobalLogEnabled(bool enabled)
{
    globalLogEnabled_ = enabled;
}

void NetFirewallInterceptRecorder::SetChainLogEnabled(int32_t chainId, bool enabled)
{
    std::lock_guard<std::shared_mutex> locker(logSwitchMutex_);
    chainLogEnabled_[chainId] = enabled;
}

void NetFirewallInterceptRecorder::RemoveChainLogEnabled(int32_t chainId)
{
    std::lock_guard<std::shared_mutex> locker(logSwitchMutex_);
    chainLogEnabled_.erase(chainId);
}

uint64_t NetFirewallInterceptRecorder::GetStaleEventCount() const
{
    return staleEventCount_.load();
}

uint64_t NetFirewallInterceptRecorder::GetAcceptEventCount() const
{
    return acceptEventCount_.load();
}

bool NetFirewallInterceptRecorder::ResolveMatchedRule(sptr<InterceptRecord> &record)
{
    if (record->matchedBit < 0) {
        // MATCHED_BIT_NONE: default policy/DNS/fallback, no rule ownership.
        return true;
    }
    NetFirewallRuleBitRef ref;
    uint32_t bit = static_cast<uint32_t>(record->matchedBit);
    if (!NetFirewallRuleNativeHelper::GetInstance().GetRuleByBit(bit, ref)) {
        uint64_t count = ++staleEventCount_;
        if (count % STALE_EVENT_LOG_INTERVAL == 1) {
            NETMGR_EXT_LOG_W("ResolveMatchedRule stale event bit=%{public}u count=%{public}" PRIu64,
                bit, count);
        }
        return false;
    }
    record->ruleId = ref.ruleId;
    record->chainId = ref.chainId;
    record->ownerAppId = ref.ownerAppId;
    if (record->action == FirewallRuleAction::RULE_ALLOW) {
        acceptEventCount_++;
    }
    return true;
}

bool NetFirewallInterceptRecorder::ShouldLog(const sptr<InterceptRecord> &record)
{
    if (!globalLogEnabled_) {
        return false;
    }
    if (record->matchedBit < 0) {
        return true;
    }
    {
        std::shared_lock<std::shared_mutex> locker(logSwitchMutex_);
        auto it = chainLogEnabled_.find(record->chainId);
        if (it != chainLogEnabled_.end() && !it->second) {
            return false;
        }
    }
    return NetFirewallRuleNativeHelper::GetInstance().IsRuleLogEnabledByBit(
        static_cast<uint32_t>(record->matchedBit));
}

int32_t NetFirewallInterceptRecorder::GetRecordCacheSize()
{
    std::shared_lock<std::shared_mutex> locker(setRecordMutex_);
    return recordCache_.size();
}

void NetFirewallInterceptRecorder::PutRecordCache(sptr<InterceptRecord> record)
{
    std::lock_guard<std::shared_mutex> locker(setRecordMutex_);
    if (record != nullptr) {
        recordCache_.emplace_back(record);
    }
}

void NetFirewallInterceptRecorder::PutRecordCacheWithoutSkip(sptr<InterceptRecord> &recordWithoutSkip)
{
    std::lock_guard<std::mutex> locker(setRecordWithoutSkipMutex_);
    if (recordWithoutSkip != nullptr) {
        recordCacheWithoutSkip_.emplace_back(recordWithoutSkip);
    }
}

void NetFirewallInterceptRecorder::SyncRecordCache()
{
    std::lock_guard<std::shared_mutex> locker(setRecordMutex_);
    if (!recordCache_.empty()) {
        NetFirewallDbHelper::GetInstance().AddInterceptRecord(currentUserId_, recordCache_);
        recordCache_.clear();
    }
}

int32_t NetFirewallInterceptRecorder::RegisterInterceptCallback()
{
    NETMGR_EXT_LOG_I("RegisterInterceptCallback");
    sptr<OHOS::NetsysNative::INetFirewallCallback> callback = nullptr;
    {
        std::unique_lock<ffrt::shared_mutex> locker(callbackMutex_);
        if (callback_ == nullptr) {
            callback_ = sptr<FirewallCallback>::MakeSptr(shared_from_this());
        }
        callback = callback_;
    }
    return NetsysController::GetInstance().RegisterNetFirewallCallback(callback);
}

int32_t NetFirewallInterceptRecorder::UnRegisterInterceptCallback()
{
    NETMGR_EXT_LOG_I("UnRegisterInterceptCallback");
    sptr<OHOS::NetsysNative::INetFirewallCallback> callback = nullptr;
    {
        std::unique_lock<ffrt::shared_mutex> locker(callbackMutex_);
        callback = callback_;
        callback_ = nullptr;
    }
    if (callback == nullptr) {
        return FIREWALL_SUCCESS;
    }
    return NetsysController::GetInstance().UnRegisterNetFirewallCallback(callback);
}

bool NetFirewallInterceptRecorder::ShouldSkipNotify(sptr<InterceptRecord> &record)
{
    if (!record) {
        return true;
    }
    std::lock_guard<ffrt::mutex> locker(oldRecordMutex_);
    const auto intervalMs = static_cast<decltype(record->time)>(INTERCEPT_BUFF_INTERVAL_MS);
    if (oldRecord_ != nullptr && (record->time - oldRecord_->time) < intervalMs) {
        if (record->localIp == oldRecord_->localIp && record->remoteIp == oldRecord_->remoteIp &&
            record->localPort == oldRecord_->localPort && record->remotePort == oldRecord_->remotePort &&
            record->protocol == oldRecord_->protocol && record->appUid == oldRecord_->appUid &&
            record->ruleId == oldRecord_->ruleId && record->action == oldRecord_->action) {
            return true;
        }
    }
    oldRecord_ = record;
    return false;
}

int32_t NetFirewallInterceptRecorder::FirewallCallback::OnIntercept(sptr<InterceptRecord> &record)
{
    // LCOV_EXCL_START
    if (record == nullptr) {
        return FIREWALL_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    NETMGR_EXT_LOG_I("FirewallCallback::OnIntercept: time=%{public}lu", record->time);
    if (!recorder_) {
        return FIREWALL_ERR_INTERNAL;
    }
    if (!recorder_->ResolveMatchedRule(record)) {
        return FIREWALL_SUCCESS;
    }
    if (!recorder_->ShouldLog(record)) {
        return FIREWALL_SUCCESS;
    }
    ReportInterceptWithoutSkip(record);
    ReportInterceptAudit(record);
    if (recorder_->ShouldSkipNotify(record)) {
        return FIREWALL_SUCCESS;
    }
    recorder_->PutRecordCache(record);
    auto callback = [this]() { recorder_->SyncRecordCache(); };
    std::lock_guard<ffrt::mutex> locker(taskHandleMutex_);
    if (recordTaskHandle_ != nullptr) {
        ffrtQueue_->cancel(recordTaskHandle_);
        recordTaskHandle_ = nullptr;
    }
    if (recorder_->GetRecordCacheSize() < RECORD_CACHE_SIZE) {
        // Write every three minutes when dissatisfied
        recordTaskHandle_ =
            ffrtQueue_->submit_h(callback, ffrt::task_attr().delay(RECORD_TASK_DELAY_TIME_MS).name("OnIntercept"));
    } else {
        ffrtQueue_->submit(callback);
    }
    return FIREWALL_SUCCESS;
}

void NetFirewallInterceptRecorder::FirewallCallback::FlushRecordCacheWithoutSkip()
{
    if (!recorder_) {
        NETMGR_EXT_LOG_E("FlushRecordCacheWithoutSkip recorder is nullptr");
        return;
    }
    std::vector<sptr<InterceptRecord>> buffer;
    {
        std::lock_guard<std::mutex> lockerRecordCache(recorder_->setRecordWithoutSkipMutex_);
        buffer.swap(recorder_->recordCacheWithoutSkip_);
    }
    NETMGR_EXT_LOG_I("FlushRecordCacheWithoutSkip notify bufferSize=%{public}zu", buffer.size());
    if (buffer.empty()) {
        return;
    }
    std::lock_guard<ffrt::mutex> lockerCallback(recorder_->interceptRecordCallbackMutex_);
    for (const auto &cb : recorder_->interceptRecordCallbacks_) {
        if (!cb) {
            continue;
        }
        for (const auto &item : buffer) {
            cb->OnInterceptRecord(item);
        }
    }
}

void NetFirewallInterceptRecorder::FirewallCallback::ReportInterceptWithoutSkip(sptr<InterceptRecord> &record)
{
    if (!recorder_) {
        NETMGR_EXT_LOG_E("ReportInterceptWithoutSkip recorder is nullptr");
        return;
    }
    {
        std::lock_guard<ffrt::mutex> locker(recorder_->interceptRecordCallbackMutex_);
        if (recorder_->interceptRecordCallbacks_.empty()) {
            return;
        }
    }
    recorder_->PutRecordCacheWithoutSkip(record);
    auto flushCallback = [this]() { FlushRecordCacheWithoutSkip(); };
    {
        std::lock_guard<ffrt::mutex> locker(taskHandleMutex_);
        if (recordWithoutSkipTaskHandle_ != nullptr) {
            ffrtQueue_->cancel(recordWithoutSkipTaskHandle_);
            recordWithoutSkipTaskHandle_ = nullptr;
        }
    }

    size_t cacheSize = 0;
    {
        std::lock_guard<std::mutex> locker(recorder_->setRecordWithoutSkipMutex_);
        cacheSize = recorder_->recordCacheWithoutSkip_.size();
    }
    if (cacheSize >= RECORD_CACHE_SIZE) {
        FlushRecordCacheWithoutSkip();
    } else {
        std::lock_guard<ffrt::mutex> locker(taskHandleMutex_);
        recordWithoutSkipTaskHandle_ = ffrtQueue_->submit_h(
            flushCallback, ffrt::task_attr().delay(IPC_FLUSH_INTERVAL_MS).name("ReportInterceptWithoutSkipFlush"));
    }
    return;
}

// LCOV_EXCL_START
void NetFirewallInterceptRecorder::FirewallCallback::ReportInterceptAudit(const sptr<InterceptRecord> &record)
{
    if (!recorder_) {
        NETMGR_EXT_LOG_E("ReportInterceptAudit recorder is nullptr");
        return;
    }
    cJSON *root = cJSON_CreateObject();
    if (root == nullptr) {
        NETMGR_EXT_LOG_E("ReportInterceptAudit create fail");
        return;
    }
    cJSON_AddNumberToObject(root, "appUid", record->appUid);
    cJSON_AddStringToObject(root, "domain", record->domain.c_str());
    cJSON_AddNumberToObject(root, "happenTime", static_cast<double>(record->time));
    cJSON_AddNumberToObject(root, "ipproto", record->protocol);
    cJSON_AddStringToObject(root, "sourceIp", record->localIp.c_str());
    cJSON_AddNumberToObject(root, "sourcePort", record->localPort);
    cJSON_AddStringToObject(root, "targetIp", record->remoteIp.c_str());
    cJSON_AddNumberToObject(root, "targetPort", record->remotePort);
    cJSON_AddNumberToObject(root, "ruleId", record->ruleId);
    cJSON_AddStringToObject(root, "action", record->action == FirewallRuleAction::RULE_ALLOW ? "allow" : "deny");
    char *contentStr = cJSON_PrintUnformatted(root);
    if (contentStr == nullptr) {
        NETMGR_EXT_LOG_E("ReportInterceptAudit print fail");
        cJSON_Delete(root);
        return;
    }
    std::string content(contentStr);
    cJSON_free(contentStr);
    cJSON_Delete(root);
    auto eventInfo = std::make_shared<Security::SecurityGuard::EventInfo>(FIREWALL_AUDIT_EVENT_ID,
        FIREWALL_AUDIT_EVENT_VERSION, content);
    int32_t ret = Security::SecurityGuard::NativeDataCollectKit::ReportSecurityInfoAsync(eventInfo);
    NETMGR_EXT_LOG_I("ReportInterceptAudit %{public}s, ret %{public}d", content.c_str(), ret);
}
// LCOV_EXCL_STOP
} // namespace NetManagerStandard
} // namespace OHOS
