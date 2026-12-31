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

#include <charconv>
#include <sys/socket.h>
#include <sys/types.h>

#include "bundle_constants.h"
#include "bundle_mgr_interface.h"
#include "ipc_skeleton.h"
#include "iremote_object.h"
#include "iservice_registry.h"
#include "net_event_report.h"
#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netfirewall_db_helper.h"
#include "netfirewall_default_rule_parser.h"
#include "netfirewall_hisysevent.h"
#include "netfirewall_intercept_recorder.h"
#include "netfirewall_service.h"
#include "netmanager_base_common_utils.h"
#include "netmanager_base_permission.h"
#include "netmanager_hitrace.h"
#include "netmgr_ext_log_wrapper.h"
#include "netsys_controller.h"
#include "nettrafficfilter_nfqueue_core.h"
#include "packet_capture_session_manager.h"
#include "system_ability_definition.h"

namespace OHOS {
namespace NetManagerStandard {
constexpr int64_t QUERY_USER_ID_DELAY_TIME_MS = 300000L;
constexpr int32_t QUERY_USER_MAX_RETRY_TIMES = 100;
constexpr int64_t SET_POLICY_DELAY_TIME_MS = 500000L;

namespace {
const std::string PUSH_RESULT_SUCCESS = "Success";
const std::string PUSH_RESULT_FAILD = "Faild";
const std::string PUSH_RESULT_UNKONW = "Unkonw";

int32_t CheckChainManagementCaller()
{
    if (!NetManagerPermission::IsSystemCaller() &&
        !NetManagerPermission::CheckPermission(Permission::MANAGE_EDM_POLICY)) {
        NETMGR_EXT_LOG_E("Only system, SA or MDM callers can manage firewall chains");
        return FIREWALL_ERR_PERMISSION_DENIED;
    }
    return FIREWALL_SUCCESS;
}
} // namespace

const bool REGISTER_LOCAL_RESULT_NETFIREWALL =
    SystemAbility::MakeAndRegisterAbility(DelayedSingleton<NetFirewallService>::GetInstance().get());

std::shared_ptr<ffrt::queue> NetFirewallService::ffrtServiceHandler_;
std::shared_ptr<ffrt::queue> NetFirewallService::waterMarkHandler_;
std::once_flag NetFirewallService::waterMarkOnceFlag_;

NetFirewallService::NetFirewallService() : SystemAbility(COMM_FIREWALL_MANAGER_SYS_ABILITY_ID, true)
{
    NETMGR_EXT_LOG_I("NetFirewallService()");
}

NetFirewallService::~NetFirewallService()
{
    NETMGR_EXT_LOG_I("~NetFirewallService()");
}

void NetFirewallService::SetCurrentUserId(int32_t userId)
{
    currentUserId_ = userId;
    NetFirewallInterceptRecorder::GetInstance()->SetCurrentUserId(userId);
    // set current userid to native
    NetFirewallRuleNativeHelper::GetInstance().SetCurrentUserId(userId);
}

int32_t NetFirewallService::GetCurrentAccountId()
{
    std::vector<int32_t> accountIds;
    auto ret = AccountSA::OsAccountManager::QueryActiveOsAccountIds(accountIds);
    if (ret != ERR_OK || accountIds.empty()) {
        NETMGR_EXT_LOG_E("query active user failed errCode=%{public}d", ret);
        return FIREWALL_ERR_INTERNAL;
    }
    SetCurrentUserId(accountIds.front());
    return currentUserId_;
}

bool NetFirewallService::IsSameNetFirewallPolicy(const sptr<NetFirewallPolicy> &inPolicy,
    const sptr<NetFirewallPolicy> &outPolicy)
{
    return (inPolicy->isOpen == outPolicy->isOpen &&
        inPolicy->inAction == outPolicy->inAction &&
        inPolicy->outAction == outPolicy->outAction);
}

/**
 * Turn on or off the firewall
 *
 * @param userId User id
 * @param policy The firewall status to be set
 * @return Returns 0 success. Otherwise fail
 */
int32_t NetFirewallService::SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &policy)
{
    // LCOV_EXCL_START
    if (policy == nullptr) {
        NETMGR_EXT_LOG_E("policy is null");
        return FIREWALL_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    NETMGR_EXT_LOG_I("SetNetFirewallPolicy userId=%{public}d isOpen=%{public}d, in=%{public}d, out=%{public}d",
        userId, policy->isOpen, policy->inAction, policy->outAction);
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }

    sptr<NetFirewallPolicy> policyTemp = sptr<NetFirewallPolicy>::MakeSptr();
    NetFirewallPolicyManager::GetInstance().LoadPolicyFormPreference(userId, policyTemp);
    if (IsSameNetFirewallPolicy(policy, policyTemp)) {
        NETMGR_EXT_LOG_W("SetNetFirewallPolicy is same userId=%{public}d, ignore.", userId);
        return FIREWALL_SUCCESS;
    }

    ret = NetFirewallPolicyManager::GetInstance().SetNetFirewallPolicy(userId, policy);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }

    // save default action to bpf
    if (policy->isOpen) {
        NetsysController::GetInstance().SetFirewallDefaultAction(userId, policy->inAction, policy->outAction);
    } else {
        NetFirewallPolicyManager::GetInstance().InitNetfirewallPolicy();
    }

    // update rules
    if (policyTemp->isOpen != policy->isOpen) {
        NetFirewallRuleManager::GetInstance().OpenOrCloseNativeFirewall(
            NetFirewallPolicyManager::GetInstance().IsFirewallOpen());
    }
    return ret;
}

namespace {
// The queued task may outlive the caller's stack frame when ffrt::queue::wait does not complete
// normally, so the result must live on the heap and the flags must be atomic.
struct WaterMarkTaskResult {
    std::atomic<bool> executed { false };
    std::atomic<int32_t> ret { NETMANAGER_ERR_INTERNAL };
};
} // namespace

int32_t NetFirewallService::SetNetworkWaterMark(const int32_t mark)
{
    // mark: NETWORK_WATER_MARK_MIN..NETWORK_WATER_MARK_MAX enable the watermark,
    // NETWORK_WATER_MARK_DISABLED disables it
    if (mark < NETWORK_WATER_MARK_MIN || mark > NETWORK_WATER_MARK_DISABLED) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark invalid mark=%{public}d", mark);
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    InitWaterMarkHandler();
    auto handler = waterMarkHandler_;
    if (handler == nullptr) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark handler is null");
        return FIREWALL_ERR_OPERATION_FAILED;
    }
    auto result = std::make_shared<WaterMarkTaskResult>();
    auto task = handler->submit_h([this, mark, result]() {
        result->ret = NetsysController::GetInstance().SetNetworkWaterMark(mark);
        if (result->ret.load() == NETMANAGER_SUCCESS) {
            lastWaterMark_ = mark;
            // Watermark IPCs are serialized on this queue, so increasing the generation after a
            // successful IPC is enough to invalidate pending restores. A failed set keeps the
            // generation unchanged so an in-flight restore can still re-apply the last value.
            waterMarkGeneration_++;
        }
        // Published last: a caller that observes executed == true must also see the state above,
        // otherwise a defensive wait timeout could report success while lastWaterMark_ is still the
        // previous value and the next restore would re-apply the stale mark.
        result->executed = true;
    });
    handler->wait(task);
    if (!result->executed.load()) {
        // the queue never ran the task, so ret still holds its sentinel: report it explicitly
        // instead of letting the normal mapping hide a "task not executed" failure
        NETMGR_EXT_LOG_E("SetNetworkWaterMark task was not executed on the watermark queue");
        return FIREWALL_ERR_OPERATION_FAILED;
    }
    if (result->ret.load() != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("SetNetworkWaterMark failed, ret=%{public}d", result->ret.load());
        // single mapping point for the whole service: 801 stays visible as the docs require,
        // NETMANAGER_ERR_INTERNAL maps to FIREWALL_ERR_INTERNAL, anything else to OPERATION_FAILED
        return NormalizeWaterMarkErrorCode(result->ret.load());
    }
    NETMGR_EXT_LOG_I("SetNetworkWaterMark success, mark=%{public}d", mark);
    return FIREWALL_SUCCESS;
}

void NetFirewallService::RestoreNetworkWaterMark()
{
    int32_t mark = lastWaterMark_.load();
    if (mark < NETWORK_WATER_MARK_MIN || mark > NETWORK_WATER_MARK_DISABLED) {
        // nothing was applied before, keep the watermark untouched
        return;
    }
    InitWaterMarkHandler();
    auto handler = waterMarkHandler_;
    if (handler == nullptr) {
        NETMGR_EXT_LOG_E("RestoreNetworkWaterMark handler is null");
        return;
    }
    uint64_t generation = waterMarkGeneration_.load();
    auto task = handler->submit_h([this, generation]() { RestoreNetworkWaterMarkInner(0, generation); });
    handler->wait(task);
}

void NetFirewallService::RestoreNetworkWaterMarkInner(int32_t attempt, uint64_t generation)
{
    if (generation != waterMarkGeneration_.load()) {
        NETMGR_EXT_LOG_I("skip stale network watermark restore");
        return;
    }
    int32_t mark = lastWaterMark_.load();
    if (mark < NETWORK_WATER_MARK_MIN || mark > NETWORK_WATER_MARK_DISABLED) {
        return;
    }
    int32_t ret = NetsysController::GetInstance().SetNetworkWaterMark(mark);
    if (ret == NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_I("restore network watermark success, mark=%{public}d", mark);
        return;
    }
    NETMGR_EXT_LOG_E("restore network watermark failed, mark=%{public}d ret=%{public}d attempt=%{public}d",
        mark, ret, attempt + 1);
    if (attempt + 1 >= WATER_MARK_RESTORE_MAX_ATTEMPTS) {
        return;
    }
    // Do not put a delayed task directly on the serial watermark queue: its head-of-line wait would
    // postpone unrelated work. The global timer only re-queues one restore when the delay expires.
    ffrt::submit([this, attempt, generation]() {
        InitWaterMarkHandler();
        auto handler = waterMarkHandler_;
        if (handler == nullptr) {
            return;
        }
        handler->submit([this, attempt, generation]() {
            RestoreNetworkWaterMarkInner(attempt + 1, generation);
            }, ffrt::task_attr().name("RestoreNetworkWaterMark"));
        }, ffrt::task_attr().delay(waterMarkRestoreDelayUs_.load()).name("ScheduleNetworkWaterMarkRestore"));
}

/**
 * Query firewall status
 *
 * @param userId User id
 * @param status status of user userId
 * @return Returns 0 success. Otherwise fail
 */
int32_t NetFirewallService::GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &policy)
{
    NETMGR_EXT_LOG_I("GetNetFirewallPolicy");
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    return NetFirewallPolicyManager::GetInstance().GetNetFirewallPolicy(userId, policy);
}

int32_t NetFirewallService::AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &ruleId)
{
    if (rule == nullptr) {
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    int32_t callerAppId = IPCSkeleton::GetCallingUid();
    rule->ownerAppId = callerAppId;
    int32_t ret = NetFirewallRuleManager::GetInstance().CheckRuleChainPermission(rule, callerAppId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    return NetFirewallRuleManager::GetInstance().AddNetFirewallRule(rule, ruleId);
}

int32_t NetFirewallService::AddDefaultNetFirewallRule(int32_t userId)
{
    return NetFirewallRuleManager::GetInstance().AddDefaultNetFirewallRule(userId);
}

int32_t NetFirewallService::UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule)
{
    if (rule == nullptr) {
        return FIREWALL_ERR_PARAMETER_ERROR;
    }
    int32_t callerAppId = IPCSkeleton::GetCallingUid();
    bool isSystemOrMdm =
        NetManagerPermission::IsSystemCaller() || NetManagerPermission::CheckPermission(Permission::MANAGE_EDM_POLICY);
    return NetFirewallRuleManager::GetInstance().UpdateNetFirewallRule(rule, callerAppId, isSystemOrMdm);
}

int32_t NetFirewallService::DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId)
{
    int32_t callerAppId = IPCSkeleton::GetCallingUid();
    bool isSystemOrMdm =
        NetManagerPermission::IsSystemCaller() || NetManagerPermission::CheckPermission(Permission::MANAGE_EDM_POLICY);
    return NetFirewallRuleManager::GetInstance().DeleteNetFirewallRule(userId, ruleId, callerAppId, isSystemOrMdm);
}

int32_t NetFirewallService::GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info)
{
    return NetFirewallRuleManager::GetInstance().GetNetFirewallRules(userId, requestParam, info);
}

int32_t NetFirewallService::GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
                                                     sptr<FirewallRulePage> &info, int32_t ownerAppId)
{
    bool isSystemOrMdm =
        NetManagerPermission::IsSystemCaller() || NetManagerPermission::CheckPermission(Permission::MANAGE_EDM_POLICY);
    return NetFirewallRuleManager::GetInstance().GetNetFirewallChainRules(
        chainId, requestParam, info, ownerAppId, static_cast<int32_t>(IPCSkeleton::GetCallingUid()), isSystemOrMdm);
}

int32_t NetFirewallService::GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule)
{
    return NetFirewallRuleManager::GetInstance().GetNetFirewallRule(userId, ruleId, rule);
}

int32_t NetFirewallService::CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId)
{
    if (chain == nullptr) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    int32_t ret = CheckChainManagementCaller();
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    int32_t creatorAppId = IPCSkeleton::GetCallingUid();
    if (chain->ownerAppId == FIREWALL_OWNER_APP_ID_NONE) {
        chain->ownerAppId = creatorAppId;
    }
    return NetFirewallRuleManager::GetInstance().CreateNetFirewallChain(chain, creatorAppId, chainId);
}

int32_t NetFirewallService::DeleteNetFirewallChain(int32_t chainId)
{
    int32_t ret = CheckChainManagementCaller();
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    return NetFirewallRuleManager::GetInstance().DeleteNetFirewallChain(chainId);
}

int32_t NetFirewallService::UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain)
{
    int32_t ret = CheckChainManagementCaller();
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    return NetFirewallRuleManager::GetInstance().UpdateNetFirewallChain(chainId, chain);
}

int32_t NetFirewallService::GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    return NetFirewallRuleManager::GetInstance().GetNetFirewallChains(chains);
}

int32_t NetFirewallService::BeginNetFirewallChainTransaction(int32_t chainId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    return NetFirewallRuleManager::GetInstance().BeginChainTransaction(chainId, IPCSkeleton::GetCallingUid());
}

int32_t NetFirewallService::AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule, int32_t &ruleId)
{
    if (rule == nullptr) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    int32_t callerAppId = IPCSkeleton::GetCallingUid();
    rule->chainId = chainId;
    rule->ownerAppId = callerAppId;
    return NetFirewallRuleManager::GetInstance().AddChainRule(chainId, rule, callerAppId, ruleId);
}

int32_t NetFirewallService::CommitNetFirewallChainTransaction(int32_t chainId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    return NetFirewallRuleManager::GetInstance().CommitChainTransaction(chainId, IPCSkeleton::GetCallingUid());
}

int32_t NetFirewallService::AbortNetFirewallChainTransaction(int32_t chainId)
{
    if (chainId < 0) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    return NetFirewallRuleManager::GetInstance().AbortChainTransaction(chainId, IPCSkeleton::GetCallingUid());
}

int32_t NetFirewallService::GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<InterceptRecordPage> &info)
{
    NETMGR_EXT_LOG_I("GetInterceptRecords");
    int32_t ret = CheckUserExist(userId);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    // Cache data writing to avoid not being able to access new data
    NetFirewallInterceptRecorder::GetInstance()->SyncRecordCache();
    int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL;
    if (!NetManagerPermission::IsSystemCaller()) {
        ownerAppId = IPCSkeleton::GetCallingUid();
    }
    return NetFirewallInterceptRecorder::GetInstance()->GetInterceptRecords(userId, requestParam, info, ownerAppId);
}

int32_t NetFirewallService::RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    NETMGR_EXT_LOG_I("RegisterInterceptRecordsCallback");
    return NetFirewallInterceptRecorder::GetInstance()->RegisterInterceptRecordsCallback(callback);
}

int32_t NetFirewallService::UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    NETMGR_EXT_LOG_I("UnregisterInterceptRecordsCallback");
    return NetFirewallInterceptRecorder::GetInstance()->UnregisterInterceptRecordsCallback(callback);
}

int32_t NetFirewallService::CheckUserExist(const int32_t userId)
{
    AccountSA::OsAccountInfo accountInfo;
    if (AccountSA::OsAccountManager::QueryOsAccountById(userId, accountInfo) != ERR_OK) {
        NETMGR_EXT_LOG_E("QueryOsAccountById error, userId: %{public}d.", userId);
        return FIREWALL_ERR_NO_USER;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallService::Dump(int32_t fd, const std::vector<std::u16string> &args)
{
    std::string result;
    GetDumpMessage(result);
    NETMGR_EXT_LOG_I("NetFirewall dump fd: %{public}d, content: %{public}s", fd, result.c_str());
    int32_t ret = dprintf(fd, "%s\n", result.c_str());
    if (ret < 0) {
        NETMGR_EXT_LOG_E("dprintf failed, errno[%{public}d]", errno);
        return FIREWALL_ERR_INTERNAL;
    }
    return FIREWALL_SUCCESS;
}

void NetFirewallService::GetDumpMessage(std::string &message)
{
    message.append("NetFirewall Info:\n");
    message.append("\tServiceRunningState: " + GetServiceState() + "\n");
    message.append("\tSpendTimeMSec: " + std::to_string(serviceSpendTime_) + "ms" + "\n");
    std::map<int32_t, bool> firewallStateMap;
    GetAllUserFirewallState(firewallStateMap);
    message.append("\t");
    for (const auto &pair : firewallStateMap) {
        std::string userId = std::to_string(pair.first);
        std::string state = pair.second ? "Enable" : "Disable";
        message.append("UserId: " + userId + " " + state + ", ");
    }
    message.append("\n");
    message.append("\tLastRulePushTime: " + GetLastRulePushTime() + "\n");
    message.append("\tLastRulePushResult: " + GetLastRulePushResult() + "\n");
}

std::string NetFirewallService::GetServiceState()
{
    return (state_ == ServiceRunningState::STATE_RUNNING) ? "Running" : "Stop";
}

std::string NetFirewallService::GetLastRulePushTime()
{
    currentSetRuleSecond_ = NetFirewallRuleManager::GetInstance().GetCurrentSetRuleSecond();
    if (currentSetRuleSecond_ == 0) {
        return PUSH_RESULT_UNKONW;
    }
    return std::to_string(currentSetRuleSecond_);
}

std::string NetFirewallService::GetLastRulePushResult()
{
    lastRulePushResult_ = NetFirewallRuleManager::GetInstance().GetLastRulePushResult();
    if (lastRulePushResult_ == FIREWALL_SUCCESS) {
        return PUSH_RESULT_SUCCESS;
    }
    if (lastRulePushResult_ < 0) {
        return PUSH_RESULT_UNKONW;
    }
    return PUSH_RESULT_FAILD;
}

int32_t NetFirewallService::GetAllUserFirewallState(std::map<int32_t, bool> &firewallStateMap)
{
    std::vector<AccountSA::OsAccountInfo> osAccountInfos;
    AccountSA::OsAccountManager::QueryAllCreatedOsAccounts(osAccountInfos);
    size_t size = osAccountInfos.size();
    for (const auto &info : osAccountInfos) {
        int32_t userId = info.GetLocalId();
        firewallStateMap[userId] = NetFirewallPolicyManager::GetInstance().IsNetFirewallOpen(userId);
    }
    return FIREWALL_SUCCESS;
}

void NetFirewallService::OnStart()
{
    NETMGR_EXT_LOG_I("OnStart()");
    uint64_t startServiceTime = GetCurrentMilliseconds();
    if (state_ == ServiceRunningState::STATE_RUNNING) {
        NETMGR_EXT_LOG_I("PcfirewallService is already running.");
        return;
    }

    if (!REGISTER_LOCAL_RESULT_NETFIREWALL) {
        NETMGR_EXT_LOG_E("Register to local sa manager failed");
        return;
    }
    if (!isServicePublished_) {
        if (!Publish(DelayedSingleton<NetFirewallService>::GetInstance().get())) {
            NETMGR_EXT_LOG_E("Register to sa manager failed");
            return;
        }
        isServicePublished_ = true;
    }

    state_ = ServiceRunningState::STATE_RUNNING;

    AddSystemAbilityListener(COMM_NETSYS_NATIVE_SYS_ABILITY_ID);
    AddSystemAbilityListener(COMMON_EVENT_SERVICE_ID);
    if (OnInit() != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("Init data failed");
        return;
    }
    serviceSpendTime_ = GetCurrentMilliseconds() - startServiceTime;
}

int32_t NetFirewallService::OnInit()
{
    InitServiceHandler();
    InitQueryUserId(QUERY_USER_MAX_RETRY_TIMES);
    std::lock_guard<std::mutex> lock(saMutex_);
    SubscribeCommonEvent();
    NetFirewallInterceptRecorder::GetInstance()->RegisterInterceptCallback();
    return FIREWALL_SUCCESS;
}

void NetFirewallService::OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    NETMGR_EXT_LOG_I("OnAddSystemAbility systemAbilityId:%{public}d added!", systemAbilityId);
    bool restoreWaterMark = false;
    {
        std::lock_guard<std::mutex> lock(saMutex_);
        if (systemAbilityId == COMM_NETSYS_NATIVE_SYS_ABILITY_ID) {
            if (hasSaRemoved_) {
                NETMGR_EXT_LOG_I("native reboot, reset firewall rules.");
                NetFirewallRuleManager::GetInstance().OpenOrCloseNativeFirewall(
                    NetFirewallPolicyManager::GetInstance().IsFirewallOpen());
                NetFirewallInterceptRecorder::GetInstance()->RegisterInterceptCallback();
                hasSaRemoved_ = false;
            }
            // netsysnative re-initializes its bpf state on restart, so the watermark has to be
            // pushed again, otherwise the access control marking silently stops working
            restoreWaterMark = true;
            // After the universal service is launched, you can register for broadcast monitoring
        } else if (systemAbilityId == COMMON_EVENT_SERVICE_ID && subscriber_ == nullptr) {
            SubscribeCommonEvent();
        }
    }
    if (restoreWaterMark) {
        // kept out of saMutex_: this path calls netsysnative over IPC
        RestoreNetworkWaterMark();
    }
}

bool NetFirewallService::InitUsersOnBoot()
{
    std::vector<int32_t> userIds;
    if (AccountSA::OsAccountManager::QueryActiveOsAccountIds(userIds) != ERR_OK || userIds.empty()) {
        NETMGR_EXT_LOG_E("PcfirewallService: failed to get current userIds");
        return false;
    }
    SetCurrentUserId(userIds.front());
    NETMGR_EXT_LOG_I("PcfirewallService::get current userIds success, Current userId: %{public}d",
        currentUserId_.load());
    InitQueryNetFirewallRules();
    return true;
}

void NetFirewallService::InitQueryUserId(int32_t times)
{
    times--;
    bool ret = InitUsersOnBoot();
    if (!ret && times > 0) {
        NETMGR_EXT_LOG_I("InitQueryUserId failed");
        if (ffrtServiceHandler_ == nullptr) {
            NETMGR_EXT_LOG_E("ffrtServiceHandler_ is nullptr");
            return;
        }
        ffrtServiceHandler_->submit([this, times]() { InitQueryUserId(times); },
            ffrt::task_attr().delay(QUERY_USER_ID_DELAY_TIME_MS).name("InitQueryUserId"));
    }
}

void NetFirewallService::InitQueryNetFirewallRules()
{
    NetFirewallRuleManager::GetInstance().OpenOrCloseNativeFirewall(
        NetFirewallPolicyManager::GetInstance().IsFirewallOpen());
}

void NetFirewallService::InitServiceHandler()
{
    // ffrtServiceHandler_ is shared by every instance, so a per-instance mutex cannot protect it.
    // The function-local static mutex serializes the init for all instances and avoids reusing
    // saMutex_, which is held by unrelated OnStart/OnStop paths.
    static std::mutex serviceHandlerMutex;
    std::lock_guard<std::mutex> lock(serviceHandlerMutex);
    if (ffrtServiceHandler_ != nullptr) {
        return;
    }
    ffrtServiceHandler_ =
        std::make_shared<ffrt::queue>("NetFirewallService", ffrt::queue_attr().qos(ffrt::qos_utility));
    NETMGR_EXT_LOG_I("InitServiceHandler succeeded.");
}

void NetFirewallService::InitWaterMarkHandler()
{
    // call_once publishes the queue to every caller: after this returns, waterMarkHandler_ is never
    // written again, so the lock-free reads in Set/Restore/RestoreInner cannot race with the init.
    std::call_once(waterMarkOnceFlag_, []() {
        waterMarkHandler_ =
            std::make_shared<ffrt::queue>("NetFirewallWaterMark", ffrt::queue_attr().qos(ffrt::qos_utility));
        NETMGR_EXT_LOG_I("InitWaterMarkHandler succeeded.");
    });
}

void NetFirewallService::OnStop()
{
    if (state_ != ServiceRunningState::STATE_RUNNING) {
        return;
    }
    NetFirewallInterceptRecorder::GetInstance()->SyncRecordCache();
    {
        std::lock_guard<std::mutex> lock(saMutex_);
        if (subscriber_ != nullptr) {
            bool unSubscribeResult = OHOS::EventFwk::CommonEventManager::UnSubscribeCommonEvent(subscriber_);
            subscriber_ = nullptr;
            NETMGR_EXT_LOG_I("UnregisterSubscriber end, unSubscribeResult = %{public}d", unSubscribeResult);
        }
    }
    NetFirewallInterceptRecorder::GetInstance()->UnRegisterInterceptCallback();
    state_ = ServiceRunningState::STATE_NOT_START;
    NETMGR_EXT_LOG_I("OnStop end.");
}

void NetFirewallService::OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    std::lock_guard<std::mutex> lock(saMutex_);
    NETMGR_EXT_LOG_I("OnRemoveSystemAbility systemAbilityId:%{public}d removed!", systemAbilityId);
    if (systemAbilityId == COMM_NETSYS_NATIVE_SYS_ABILITY_ID) {
        hasSaRemoved_ = true;
    } else if (systemAbilityId == COMMON_EVENT_SERVICE_ID && subscriber_ != nullptr) {
        OHOS::EventFwk::CommonEventManager::UnSubscribeCommonEvent(subscriber_);
        subscriber_ = nullptr;
    }
}

void NetFirewallService::SubscribeCommonEvent()
{
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    // 1 means CORE_EVENT_PRIORITY
    subscribeInfo.SetPriority(1);
    subscriber_ = std::make_shared<ReceiveMessage>(subscribeInfo, shared_from_this());
    RegisterSubscribeCommonEvent();
}

void NetFirewallService::RegisterSubscribeCommonEvent()
{
    // If the universal service has not been loaded yet, registering for broadcasting will fail
    if (subscriber_ == nullptr) {
        NETMGR_EXT_LOG_E("subscriber is nullptr");
        return;
    }
    if (!EventFwk::CommonEventManager::SubscribeCommonEvent(subscriber_)) {
        NETMGR_EXT_LOG_E("SubscribeCommonEvent fail");
        subscriber_ = nullptr;
    }
}

void NetFirewallService::ReceiveMessage::OnReceiveEvent(const EventFwk::CommonEventData &eventData)
{
    const auto &action = eventData.GetWant().GetAction();
    const auto &data = eventData.GetData();
    const auto &code = eventData.GetCode();
    NETMGR_EXT_LOG_I("NetVReceiveMessage::OnReceiveEvent(), event:[%{public}s], data:[%{public}s], code:[%{public}d]",
        action.c_str(), data.c_str(), code);
    int32_t userId = code;
    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_USER_REMOVED) {
        NetFirewallRuleManager::GetInstance().DeleteNetFirewallRuleByUserId(userId);
        NetFirewallPolicyManager::GetInstance().ClearFirewallPolicy(userId);
        NetFirewallDbHelper::GetInstance().DeleteInterceptRecord(userId);
        NetFirewallRuleManager::GetInstance().DeleteUserRuleSize(userId);
        return;
    }
    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED) {
        // Old user cache cleaning
        NetFirewallInterceptRecorder::GetInstance()->SyncRecordCache();
        netfirewallService_->SetCurrentUserId(userId);
        netfirewallService_->HandleSpaceSwitched(userId);
        return;
    }
    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED) {
        if (eventData.GetWant().GetIntParam(AppExecFwk::Constants::UID, 0) <= 0) {
            NETMGR_EXT_LOG_E("error:deletedUid <= 0!,return");
            return;
        }
        uint32_t deletedUid = static_cast<uint32_t>(eventData.GetWant().GetIntParam(AppExecFwk::Constants::UID, 0));
        NETMGR_EXT_LOG_I("NetFirewallService: deletedUid %{public}d", deletedUid);
        NetFirewallRuleManager::GetInstance().DeleteNetFirewallRuleByAppId(deletedUid);
    }
}

int32_t NetFirewallService::CreateRedirector(uint32_t groupId, uint32_t priority,
    std::string& redirectorId)
{
    std::string bundleName = GetBundleName();
    NETMGR_EXT_LOG_I("CreateRedirector:groupId=%{public}u, priority=%{public}u, bundleName=%{public}s",
        groupId, priority, bundleName.c_str());

    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().CreateRedirector(
        bundleName, groupId, priority, redirectorId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("CreateRedirector failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Redirector created successfully, redirectorId: %{public}s", redirectorId.c_str());
    }
    return ret;
}

int32_t NetFirewallService::DestroyRedirector(const std::string& redirectorId)
{
    NETMGR_EXT_LOG_I("DestroyRedirector: redirectorId=%{public}s", redirectorId.c_str());
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().DestroyRedirector(redirectorId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("DestroyRedirector failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Redirector destroyed successfully");
    }
    return ret;
}

int32_t NetFirewallService::AddRedirectRule(const std::string& redirectorId,
    const sptr<TrafficFilterRedirectRule> &rule)
{
    NETMGR_EXT_LOG_I("AddRedirectRule: redirectorId=%{public}s", redirectorId.c_str());
    if (redirectorId.empty()) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed: redirectorId is empty");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed: rule is null");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    TrafficFilterRedirectRule nativeRule = *rule;
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().AddRedirectRule(redirectorId, &nativeRule);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("AddRedirectRule failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Redirect rule added successfully");
    }
    return ret;
}

int32_t NetFirewallService::ClearRedirectRule(const std::string& redirectorId)
{
    NETMGR_EXT_LOG_I("ClearRedirectRule: redirectorId=%{public}s", redirectorId.c_str());
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().ClearRedirectRule(redirectorId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("ClearRedirectRule failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Redirect rules cleared successfully");
    }
    return ret;
}

int32_t NetFirewallService::GlobalEnableTrafficFilter()
{
    NETMGR_EXT_LOG_I("GlobalEnableTrafficFilter");
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().GlobalEnableTrafficFilter();
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GlobalEnableTrafficFilter failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Traffic filter globally enabled successfully");
    }
    return ret;
}

int32_t NetFirewallService::GlobalDisableTrafficFilter()
{
    NETMGR_EXT_LOG_I("GlobalDisableTrafficFilter");
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().GlobalDisableTrafficFilter();
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GlobalDisableTrafficFilter failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Traffic filter globally disabled successfully");
    }
    return ret;
}

int32_t NetFirewallService::GetTrafficFilterGlobalStatus(bool& isEnabled)
{
    NETMGR_EXT_LOG_I("GetTrafficFilterGlobalStatus");
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().GetTrafficFilterGlobalStatus(isEnabled);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GetTrafficFilterGlobalStatus failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Got traffic filter global status: %{public}d", isEnabled);
    }
    return ret;
}

int32_t NetFirewallService::GlobalEnablePacketFilter()
{
    NETMGR_EXT_LOG_I("GlobalEnablePacketFilter");
    int32_t ret = NetTrafficFilterNFQueueCore::GetInstance().GlobalEnablePacketFilter();
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GlobalEnablePacketFilter failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Packet filter globally enabled successfully");
    }
    return ret;
}

int32_t NetFirewallService::GlobalDisablePacketFilter()
{
    NETMGR_EXT_LOG_I("GlobalDisablePacketFilter");
    int32_t ret = NetTrafficFilterNFQueueCore::GetInstance().GlobalDisablePacketFilter();
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GlobalDisablePacketFilter failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Packet filter globally disabled successfully");
    }
    return ret;
}

int32_t NetFirewallService::GetPacketFilterGlobalStatus(bool& isEnabled)
{
    NETMGR_EXT_LOG_I("GetPacketFilterGlobalStatus");
    int32_t ret = NetTrafficFilterNFQueueCore::GetInstance().GetPacketFilterGlobalStatus(isEnabled);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GetPacketFilterGlobalStatus failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("Got packet filter global status: %{public}d", isEnabled);
    }
    return ret;
}

int32_t NetFirewallService::QueryProcess(const std::string& srcIp, uint16_t srcPort,
    const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid)
{
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().QueryProcess(
        srcIp, srcPort, dstIp, dstPort, protocol, uid, pid);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("QueryProcess failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("QueryProcess success: uid=%{public}u, pid=%{public}u", uid, pid);
    }
    return ret;
}

int32_t NetFirewallService::CreatePacketController(uint32_t groupId, uint32_t priority,
    const sptr<TrafficFilterConfig>& config, std::string& packetControllerId, int32_t& fd)
{
    std::string bundleName = GetBundleName();
    if (bundleName.empty()) {
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    int32_t queueNum = NetTrafficFilterNFQueueCore::GetInstance().AllocateQueueNumber(bundleName, groupId);
    if (queueNum == -1) {
        return TRAFFICFILTER_ERROR_GROUP_ID_IN_USE;
    }
    int32_t ret = NetTrafficFilterNFQueueCore::GetInstance().CreateQueue(groupId, priority,
        queueNum, bundleName, config);
    if (ret != TRAFFICFILTER_OK) {
        return ret;
    }
    QueueInfo info = NetTrafficFilterNFQueueCore::GetInstance().GetQueueInfo(queueNum);
    packetControllerId = info.packetControllerId;
    fd = info.fd;
    return ret;
}

int32_t NetFirewallService::DestroyPacketController(const std::string& packetControllerId)
{
    std::string::size_type pos1 = packetControllerId.find(':');
    if (pos1 == std::string::npos) {
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    std::string bundleName = GetBundleName();
    std::string bundleNameInId = packetControllerId.substr(0, pos1);
    if (bundleName != bundleNameInId) {
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    std::string queueNumStr = packetControllerId.substr(pos1 + 1);
    uint16_t queueNum = 0;
    const char *strStart = queueNumStr.data();
    const char *strEnd = queueNumStr.data() + queueNumStr.size();
    auto [ptr, ec] = std::from_chars(strStart, strEnd, queueNum);
    if (ptr != strEnd || ec != std::errc() || queueNum == 0) {
        NETMGR_EXT_LOG_E("DestroyPacketController invalid queueNum");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    return NetTrafficFilterNFQueueCore::GetInstance().DestroyQueue(queueNum);
}

std::string NetFirewallService::GetBundleName()
{
    std::string bundleName;
    auto samgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (samgr == nullptr) {
        NETMGR_EXT_LOG_E("Get ability manager failed");
        return bundleName;
    }
    sptr<IRemoteObject> object = samgr->GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID);
    if (object == nullptr) {
        NETMGR_EXT_LOG_E("object is NULL.");
        return bundleName;
    }
    sptr<OHOS::AppExecFwk::IBundleMgr> bms = iface_cast<OHOS::AppExecFwk::IBundleMgr>(object);
    if (bms == nullptr) {
        NETMGR_EXT_LOG_E("bundle manager service is NULL.");
        return bundleName;
    }
    int32_t uid = IPCSkeleton::GetCallingUid();
    auto result = bms->GetNameForUid(uid, bundleName);
    if (result != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("Error GetBundleNameForUid fail");
        return bundleName;
    }
    NETMGR_EXT_LOG_I("bundle name is [%{public}s], uid = [%{public}d]", bundleName.c_str(), uid);
    return bundleName;
}

int32_t NetFirewallService::ValidateBundleOwnership(const std::string &controllerId)
{
    std::string bundleName = GetBundleName();
    if (bundleName.empty()) {
        NETMGR_EXT_LOG_E("ValidateBundleOwnership: failed to get bundle name");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    std::string::size_type pos = controllerId.find(':');
    if (pos == std::string::npos) {
        NETMGR_EXT_LOG_E("ValidateBundleOwnership: invalid controllerId");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    std::string bundleNameInId = controllerId.substr(0, pos);
    if (bundleNameInId.empty() || bundleName != bundleNameInId) {
        NETMGR_EXT_LOG_E("ValidateBundleOwnership: bundle name mismatch");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    return FIREWALL_SUCCESS;
}

NetFirewallService::SpaceType NetFirewallService::GetUserSpaceType(int32_t userId)
{
    AccountSA::DomainAccountInfo domainInfo;
    ErrCode ret = AccountSA::OsAccountManager::GetOsAccountDomainInfo(userId, domainInfo);
    if (ret == ERR_OK && !domainInfo.domain_.empty()) {
        return SpaceType::ENTERPRISE;
    } else if (ret != ERR_OK) {
        NETMGR_EXT_LOG_E("GetUserSpaceType failed, userId: %{public}d, ret: %{public}d", userId, ret);
        return SpaceType::UNKNOWN;
    } else {
        return SpaceType::PERSONAL;
    }
}

void NetFirewallService::HandleSpaceSwitched(int32_t userId)
{
    SpaceType newSpaceType = GetUserSpaceType(userId);
    if (newSpaceType == SpaceType::UNKNOWN) {
        NETMGR_EXT_LOG_E("HandleSpaceSwitched unknown space type, userId: %{public}d", userId);
        return;
    }
    std::lock_guard<std::mutex> lock(spaceTypeMutex_);
    if (currentSpaceType_ == newSpaceType) {
        return;
    }
    int32_t ret = UpdateTrafficFilterBySpaceType(newSpaceType);
    if (ret != FIREWALL_SUCCESS) {
        return;
    }
    currentSpaceType_ = newSpaceType;
}

int32_t NetFirewallService::UpdateTrafficFilterBySpaceType(SpaceType spaceType)
{
    int32_t ret = FIREWALL_SUCCESS;
    switch (spaceType) {
        case SpaceType::ENTERPRISE:
            ret = GlobalEnableTrafficFilter();
            if (ret == FIREWALL_SUCCESS) {
                ret = GlobalEnablePacketFilter();
            }
            break;
        case SpaceType::PERSONAL:
            ret = GlobalDisableTrafficFilter();
            if (ret == FIREWALL_SUCCESS) {
                ret = GlobalDisablePacketFilter();
            }
            break;
        default:
            NETMGR_EXT_LOG_E("UpdateTrafficFilterBySpaceType invalid space type");
            ret = FIREWALL_ERR_INVALID_PARAMETER;
            break;
    }
    return ret;
}

int32_t NetFirewallService::AddPacketRule(const std::string& controllerId, const sptr<TrafficFilterPacketRule>& rule)
{
    int32_t ret = ValidateBundleOwnership(controllerId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("AddPacketRule ownership validation failed, ret: %{public}d", ret);
        return ret;
    }
    ret = NetTrafficFilterPacketRuleManager::GetInstance().AddPacketRule(controllerId, rule);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("AddPacketRule failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("AddPacketRule success");
    }
    return ret;
}

int32_t NetFirewallService::ClearPacketRule(const std::string& controllerId)
{
    int32_t ret = ValidateBundleOwnership(controllerId);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("ClearPacketRule ownership validation failed, ret: %{public}d", ret);
        return ret;
    }
    int32_t queNum = 0;
    if (!NetTrafficFilterPacketRuleManager::GetInstance().ParseAndValidateControllerId(controllerId, queNum)) {
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    QueueInfo info = NetTrafficFilterNFQueueCore::GetInstance().GetQueueInfo(queNum);
    ret = NetTrafficFilterPacketRuleManager::GetInstance().ClearPacketRule(info);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("ClearPacketRule failed, ret: %{public}d", ret);
    } else {
        NETMGR_EXT_LOG_I("ClearPacketRule success");
    }
    return ret;
}

int32_t NetFirewallService::SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark)
{
    QueueInfo info = NetTrafficFilterNFQueueCore::GetInstance().GetQueueInfo(queueNum);
    if (info.nfqHandle == nullptr || info.qh == nullptr) {
        NETMGR_EXT_LOG_E("SendVerdict: invalid queue info, queueNum=%{public}d", queueNum);
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    int32_t ret = NetsysController::GetInstance().NfqPktVerdictMark(info.nfqHandle, info.qh, packetId, verdict, mark);
    return ret;
}

int32_t NetFirewallService::GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd)
{
    NETMGR_EXT_LOG_I("GetTproxyFd: redirectorId=%{public}s uid=%{public}d", redirectorId.c_str(), callingUid);
    int32_t ret = NetTrafficFilterRedirectManager::GetInstance().GetTproxyFd(redirectorId, callingUid, fd);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GetTproxyFd failed, ret: %{public}d", ret);
    }
    return ret;
}

int32_t NetFirewallService::CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
    const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd)
{
    const int32_t callingUid = IPCSkeleton::GetCallingUid();
    if (callingUid < 0) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate invalid calling uid: %{public}d", callingUid);
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    return PacketCaptureSessionManager::GetInstance().CreateSession(config, clientToken, clientSessionKey,
        static_cast<uint32_t>(callingUid), ringbufFd);
}

int32_t NetFirewallService::CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const NetsysNative::CaptureSessionConfig &config)
{
    return PacketCaptureSessionManager::GetInstance().UpdateConfig(clientToken, clientSessionKey, config);
}

int32_t NetFirewallService::CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return PacketCaptureSessionManager::GetInstance().DestroySession(clientToken, clientSessionKey);
}

int32_t NetFirewallService::CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return PacketCaptureSessionManager::GetInstance().Start(clientToken, clientSessionKey);
}

int32_t NetFirewallService::CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return PacketCaptureSessionManager::GetInstance().Stop(clientToken, clientSessionKey);
}

int32_t NetFirewallService::CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    NetsysNative::CaptureStats &stats)
{
    return PacketCaptureSessionManager::GetInstance().GetStats(clientToken, clientSessionKey, stats);
}
} // namespace NetManagerStandard
} // namespace OHOS
