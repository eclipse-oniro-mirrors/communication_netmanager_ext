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

#include <cstdint>
#include <securec.h>

#include "napi_utils.h"
#include "net_firewall_exec.h"
#include "net_firewall_rule_parse.h"
#include "net_manager_constants.h"
#include "netmanager_ext_log.h"
#include "netfirewall_client.h"
#include "singleton.h"
#include "hi_app_event_report.h"

namespace OHOS {
namespace NetManagerStandard {
namespace NetFirewallExec {
template <typename ContextT> static inline NetFirewallClient *GetNetFirewallInstance(ContextT *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    auto manager = context->GetManager();
    return (manager == nullptr) ? nullptr : reinterpret_cast<NetFirewallClient *>(manager->GetData());
}

static int32_t NormalizeFirewallChainError(int32_t result)
{
    if (result == FIREWALL_SUCCESS || result == FIREWALL_ERR_PERMISSION_DENIED ||
        result == FIREWALL_ERR_INVALID_PARAMETER || result == FIREWALL_ERR_OPERATION_FAILED ||
        result == FIREWALL_ERR_INTERNAL ||
        (result >= FIREWALL_ERR_NO_USER && result <= FIREWALL_ERR_EXCEED_MAX_BIT)) {
        return result;
    }
    if (result == FIREWALL_ERR_PARAMETER_ERROR || result == NETMANAGER_EXT_ERR_INVALID_PARAMETER ||
        result == NETMANAGER_ERR_INVALID_PARAMETER) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    if (result == NETMANAGER_EXT_ERR_OPERATION_FAILED ||
        (result >= NETMANAGER_EXT_ERR_DESCRIPTOR_MISMATCH && result <= NETMANAGER_EXT_ERR_GET_PROXY_FAIL) ||
        (result >= NETMANAGER_ERR_DESCRIPTOR_MISMATCH && result <= NETMANAGER_ERR_GET_PROXY_FAIL)) {
        return FIREWALL_ERR_OPERATION_FAILED;
    }
    return FIREWALL_ERR_INTERNAL;
}

static int32_t NormalizeAddChainRuleError(int32_t result)
{
    int32_t code = NormalizeFirewallChainError(result);
    if (code >= FIREWALL_ERR_NO_USER && code <= FIREWALL_ERR_EXCEED_MAX_BIT &&
        code != FIREWALL_ERR_EXCEED_MAX_RULE && code != FIREWALL_ERR_CHAIN_NOT_AUTHORIZED &&
        code != FIREWALL_ERR_NO_CHAIN_TRANSACTION && code != FIREWALL_ERR_EXCEED_MAX_BIT) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    return code;
}

static int32_t NormalizeCommitChainTransactionError(int32_t result)
{
    int32_t code = NormalizeFirewallChainError(result);
    if (code >= FIREWALL_ERR_NO_USER && code <= FIREWALL_ERR_EXCEED_MAX_BIT &&
        code != FIREWALL_ERR_NO_CHAIN_TRANSACTION && code != FIREWALL_ERR_EXCEED_MAX_BIT) {
        return FIREWALL_ERR_INVALID_PARAMETER;
    }
    return code;
}

bool ExecSetNetFirewallPolicy(SetNetFirewallPolicyContext *context)
{
    auto hiAppEventReport = std::make_shared<HiAppEventReport>("NetworkKit", "NetFirewallSetNetFirewallPolicy");
    if (context == nullptr || context->status_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->SetNetFirewallPolicy(context->userId_, context->status_);
    if (result != FIREWALL_SUCCESS) {
        NETMANAGER_EXT_LOGE("ExecSetIfaceConfig error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, result);
        return false;
    }
    hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, ERR_NONE);
    return true;
}

napi_value SetNetFirewallPolicyCallback(SetNetFirewallPolicyContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    return NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecGetNetFirewallPolicy(GetNetFirewallPolicyContext *context)
{
    if (context == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->GetNetFirewallPolicy(context->userId_, context->status_);
    if (result != FIREWALL_SUCCESS || context->status_ == nullptr) {
        NETMANAGER_EXT_LOGE("ExecGetIfaceConfig error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        return false;
    }
    return true;
}

napi_value GetNetFirewallPolicyCallback(GetNetFirewallPolicyContext *context)
{
    if (context == nullptr || context->status_ == nullptr) {
        return nullptr;
    }
    napi_value firewallStatus = NapiUtils::CreateObject(context->GetEnv());

    NapiUtils::SetBooleanProperty(context->GetEnv(), firewallStatus, NET_FIREWALL_IS_OPEN, context->status_->isOpen);
    NapiUtils::SetInt32Property(context->GetEnv(), firewallStatus, NET_FIREWALL_IN_ACTION,
        static_cast<int32_t>(context->status_->inAction));
    NapiUtils::SetInt32Property(context->GetEnv(), firewallStatus, NET_FIREWALL_OUT_ACTION,
        static_cast<int32_t>(context->status_->outAction));
    return firewallStatus;
}

bool ExecAddNetFirewallRule(AddNetFirewallRuleContext *context)
{
    auto hiAppEventReport = std::make_shared<HiAppEventReport>("NetworkKit", "NetFirewallAddNetFirewallRule");
    if (context == nullptr || context->rule_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->AddNetFirewallRule(context->rule_, context->reslut_);
    if (result != FIREWALL_SUCCESS) {
        NETMANAGER_EXT_LOGE("ExecAddNetFirewallRule error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, result);
        return false;
    }
    hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, ERR_NONE);
    return true;
}

napi_value AddNetFirewallRuleCallback(AddNetFirewallRuleContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    // return basic data type
    return NapiUtils::CreateInt32(context->GetEnv(), context->reslut_);
}

bool ExecUpdateNetFirewallRule(UpdateNetFirewallRuleContext *context)
{
    auto hiAppEventReport = std::make_shared<HiAppEventReport>("NetworkKit", "FirewallUpdateNetFirewallRule");
    if (context == nullptr || context->rule_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->UpdateNetFirewallRule(context->rule_);
    if (result != FIREWALL_SUCCESS) {
        NETMANAGER_EXT_LOGE("ExecUpdateNetFirewallRule error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, result);
        return false;
    }
    hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, ERR_NONE);
    return true;
}

napi_value UpdateNetFirewallRuleCallback(UpdateNetFirewallRuleContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    // return basic data type
    return NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecDeleteNetFirewallRule(DeleteNetFirewallRuleContext *context)
{
    auto hiAppEventReport = std::make_shared<HiAppEventReport>("NetworkKit", "NetFirewallremoveNetFirewallRule");
    if (context == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->DeleteNetFirewallRule(context->userId_, context->ruleId_);
    if (result != FIREWALL_SUCCESS) {
        NETMANAGER_EXT_LOGE("ExecDeleteNetFirewallRule error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, result);
        return false;
    }
    hiAppEventReport->ReportSdkEvent(RESULT_SUCCESS, ERR_NONE);
    return true;
}

napi_value DeleteNetFirewallRuleCallback(DeleteNetFirewallRuleContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    // return basic data type
    return NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecGetNetFirewallRules(GetNetFirewallRulesContext *context)
{
    if (context == nullptr || context->requestParam_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->GetNetFirewallRules(context->userId_,
        context->requestParam_, context->pageInfo_);
    if (result != FIREWALL_SUCCESS || context->pageInfo_ == nullptr) {
        NETMANAGER_EXT_LOGE("ExecGetNetFirewallRules error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        return false;
    }
    return true;
}

napi_value GetNetFirewallRulesCallback(GetNetFirewallRulesContext *context)
{
    if (context == nullptr || context->pageInfo_ == nullptr) {
        return nullptr;
    }
    napi_value pageInfo = NapiUtils::CreateObject(context->GetEnv());
    if (pageInfo == nullptr) {
        return nullptr;
    }
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE, context->pageInfo_->page);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_SIZE, context->pageInfo_->pageSize);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_TOTAL_PAGE, context->pageInfo_->totalPage);
    napi_value list = NapiUtils::CreateArray(context->GetEnv(), context->pageInfo_->data.size());
    if (list == nullptr) {
        return nullptr;
    }
    uint32_t index = 0;
    for (const auto &iface : context->pageInfo_->data) {
        napi_value rule = NapiUtils::CreateObject(context->GetEnv());
        if (rule == nullptr) {
            return nullptr;
        }
        NETMANAGER_EXT_LOGE("GetNetFirewallRulesCallback interface %{public}s", iface.interface.c_str());
        NetFirewallRuleParse::SetRuleParams(context->GetEnv(), rule, iface);
        NapiUtils::SetArrayElement(context->GetEnv(), list, index++, rule);
    }
    NapiUtils::SetNamedProperty(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_DATA, list);
    return pageInfo;
}

bool ExecGetNetFirewallChainRules(GetNetFirewallChainRulesContext *context)
{
    if (context == nullptr || context->requestParam_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->GetNetFirewallChainRules(
        context->chainId_, context->requestParam_, context->pageInfo_, context->ownerAppId_);
    if (result != FIREWALL_SUCCESS || context->pageInfo_ == nullptr) {
        NETMANAGER_EXT_LOGE("ExecGetNetFirewallChainRules error, errorCode: %{public}d", result);
        if (result == FIREWALL_SUCCESS) {
            result = FIREWALL_ERR_INTERNAL;
        }
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value GetNetFirewallChainRulesCallback(GetNetFirewallChainRulesContext *context)
{
    if (context == nullptr || context->pageInfo_ == nullptr) {
        return nullptr;
    }
    napi_value pageInfo = NapiUtils::CreateObject(context->GetEnv());
    if (pageInfo == nullptr) {
        return nullptr;
    }
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE, context->pageInfo_->page);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_SIZE, context->pageInfo_->pageSize);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_TOTAL_PAGE, context->pageInfo_->totalPage);
    napi_value list = NapiUtils::CreateArray(context->GetEnv(), context->pageInfo_->data.size());
    if (list == nullptr) {
        return nullptr;
    }
    uint32_t index = 0;
    for (const auto &iface : context->pageInfo_->data) {
        napi_value rule = NapiUtils::CreateObject(context->GetEnv());
        if (rule == nullptr) {
            return nullptr;
        }
        NetFirewallRuleParse::SetRuleParams(context->GetEnv(), rule, iface);
        NapiUtils::SetArrayElement(context->GetEnv(), list, index++, rule);
    }
    NapiUtils::SetNamedProperty(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_DATA, list);
    return pageInfo;
}

bool ExecGetNetFirewallRule(GetNetFirewallRuleContext *context)
{
    if (context == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->GetNetFirewallRule(context->userId_,
        context->ruleId_, context->rule_);
    if (result != FIREWALL_SUCCESS || context->rule_ == nullptr) {
        NETMANAGER_EXT_LOGE("ExecGetNetFirewallRule error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        return false;
    }
    return true;
}

napi_value GetNetFirewallRuleCallback(GetNetFirewallRuleContext *context)
{
    if (context == nullptr || context->rule_ == nullptr) {
        return nullptr;
    }
    napi_value rule = NapiUtils::CreateObject(context->GetEnv());
    NetFirewallRuleParse::SetRuleParams(context->GetEnv(), rule, *(context->rule_));
    return rule;
}

bool ExecGetInterceptRecords(GetInterceptRecordsContext *context)
{
    if (context == nullptr || context->requestParam_ == nullptr) {
        return false;
    }
    if (!context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->GetInterceptRecords(context->userId_,
        context->requestParam_, context->pageInfo_);
    if (result != FIREWALL_SUCCESS || context->pageInfo_ == nullptr) {
        NETMANAGER_EXT_LOGE("ExecGetNetFirewallRules error, errorCode: %{public}d", result);
        context->SetErrorCode(result);
        return false;
    }
    return true;
}

bool ExecCreateChain(CreateChainContext *context)
{
    if (context == nullptr || context->chain_ == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->CreateNetFirewallChain(context->chain_, context->chainId_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value CreateChainCallback(CreateChainContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    return NapiUtils::CreateInt32(context->GetEnv(), context->chainId_);
}

bool ExecDeleteChain(DeleteChainContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->DeleteNetFirewallChain(context->chainId_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value DeleteChainCallback(DeleteChainContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    return NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecUpdateChain(UpdateChainContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    sptr<NetFirewallChainUpdateConfig> update = sptr<NetFirewallChainUpdateConfig>::MakeSptr();
    if (update == nullptr) {
        context->SetErrorCode(FIREWALL_ERR_INTERNAL);
        return false;
    }
    *update = context->updateConfig_;
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->UpdateNetFirewallChain(context->chainId_, update);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value UpdateChainCallback(UpdateChainContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    return NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecGetChains(GetChainsContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->GetNetFirewallChains(context->chains_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value GetChainsCallback(GetChainsContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    napi_value list = NapiUtils::CreateArray(context->GetEnv(), 0);
    uint32_t index = 0;
    for (const auto &chain : context->chains_) {
        if (chain == nullptr) {
            continue;
        }
        napi_value item = NapiUtils::CreateObject(context->GetEnv());
        GetChainsContext::SetChainParams(context->GetEnv(), item, *chain);
        NapiUtils::SetArrayElement(context->GetEnv(), list, index++, item);
    }
    return list;
}

bool ExecBeginChainTransaction(ChainTransactionContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->BeginNetFirewallChainTransaction(context->chainId_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value BeginChainTransactionCallback(ChainTransactionContext *context)
{
    return context == nullptr ? nullptr : NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecAddChainRule(AddChainRuleContext *context)
{
    if (context == nullptr || context->rule_ == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result = DelayedSingleton<NetFirewallClient>::GetInstance()->AddNetFirewallChainRule(
        context->chainId_, context->rule_, context->result_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeAddChainRuleError(result));
        return false;
    }
    return true;
}

napi_value AddChainRuleCallback(AddChainRuleContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    return NapiUtils::CreateInt32(context->GetEnv(), context->result_);
}

bool ExecCommitChainTransaction(ChainTransactionContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->CommitNetFirewallChainTransaction(context->chainId_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeCommitChainTransactionError(result));
        return false;
    }
    return true;
}

napi_value CommitChainTransactionCallback(ChainTransactionContext *context)
{
    return context == nullptr ? nullptr : NapiUtils::GetUndefined(context->GetEnv());
}

bool ExecAbortChainTransaction(ChainTransactionContext *context)
{
    if (context == nullptr || !context->IsParseOK()) {
        return false;
    }
    int32_t result =
        DelayedSingleton<NetFirewallClient>::GetInstance()->AbortNetFirewallChainTransaction(context->chainId_);
    if (result != FIREWALL_SUCCESS) {
        context->SetErrorCode(NormalizeFirewallChainError(result));
        return false;
    }
    return true;
}

napi_value AbortChainTransactionCallback(ChainTransactionContext *context)
{
    return context == nullptr ? nullptr : NapiUtils::GetUndefined(context->GetEnv());
}

napi_value GetInterceptRecordCallbacks(GetInterceptRecordsContext *context)
{
    if (context == nullptr) {
        return nullptr;
    }
    napi_value pageInfo = NapiUtils::CreateObject(context->GetEnv());
    if (context->pageInfo_ == nullptr) {
        return nullptr;
    }
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE, context->pageInfo_->page);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_SIZE, context->pageInfo_->pageSize);
    NapiUtils::SetInt32Property(context->GetEnv(), pageInfo, NET_FIREWALL_TOTAL_PAGE, context->pageInfo_->totalPage);
    napi_value list = NapiUtils::CreateArray(context->GetEnv(), context->pageInfo_->data.size());

    uint32_t index = 0;
    for (const auto &iface : context->pageInfo_->data) {
        napi_value rule = NapiUtils::CreateObject(context->GetEnv());
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_TIME, iface.time);
        NapiUtils::SetStringPropertyUtf8(context->GetEnv(), rule, NET_FIREWALL_RECORD_LOCAL_IP, iface.localIp);
        NapiUtils::SetStringPropertyUtf8(context->GetEnv(), rule, NET_FIREWALL_RECORD_REMOTE_IP, iface.remoteIp);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_LOCAL_PORT, iface.localPort);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_REMOTE_PORT, iface.remotePort);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_PROTOCOL, iface.protocol);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_UID, iface.appUid);
        NapiUtils::SetStringPropertyUtf8(context->GetEnv(), rule, NET_FIREWALL_DOMAIN, iface.domain);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RECORD_RULE_ID, iface.ruleId);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_CHAIN_ID, iface.chainId);
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RULE_ACTION,
                                    static_cast<int32_t>(iface.action));
        NapiUtils::SetInt32Property(context->GetEnv(), rule, NET_FIREWALL_RULE_OWNER_APP_ID, iface.ownerAppId);

        NapiUtils::SetArrayElement(context->GetEnv(), list, index++, rule);
    }
    NapiUtils::SetNamedProperty(context->GetEnv(), pageInfo, NET_FIREWALL_PAGE_DATA, list);
    return pageInfo;
}
} // namespace NetFirewallExec
} // namespace NetManagerStandard
} // namespace OHOS