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

#include <fcntl.h>
#include <unistd.h>

#include "netfirewall_proxy.h"
#include "iremote_object.h"
#include "message_option.h"
#include "message_parcel.h"
#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {

int32_t NetFirewallProxy::SetNetFirewallPolicy(const int32_t userId, const sptr<NetFirewallPolicy> &status)
{
    NETMGR_EXT_LOG_I("SetNetFirewallPolicy");
    // LCOV_EXCL_START
    if (status == nullptr) {
        NETMGR_EXT_LOG_E("status is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    if (!status->Marshalling(data)) {
        NETMGR_EXT_LOG_E("proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(SET_NET_FIREWALL_STATUS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GetNetFirewallPolicy(const int32_t userId, sptr<NetFirewallPolicy> &status)
{
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_NET_FIREWALL_STATUS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GetNetFirewallPolicy proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    status = NetFirewallPolicy::Unmarshalling(reply);
    if (status == nullptr) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::AddNetFirewallRule(const sptr<NetFirewallRule> &rule, int32_t &result)
{
    NETMGR_EXT_LOG_I("AddNetFirewallRule");
    // LCOV_EXCL_START
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("rule is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!rule->Marshalling(data)) {
        NETMGR_EXT_LOG_E("AddNetFirewallRule proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(ADD_NET_FIREWALL_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    result = reply.ReadInt32();
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::UpdateNetFirewallRule(const sptr<NetFirewallRule> &rule)
{
    NETMGR_EXT_LOG_I("UpdateNetFirewallRule");
    // LCOV_EXCL_START
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("rule is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("UpdateNetFirewallRule WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!rule->Marshalling(data)) {
        NETMGR_EXT_LOG_E("UpdateNetFirewallRule proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(UPDATE_NET_FIREWALL_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::DeleteNetFirewallRule(const int32_t userId, const int32_t ruleId)
{
    NETMGR_EXT_LOG_I("DeleteNetFirewallRule");
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    data.WriteInt32(ruleId);
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(DELETE_NET_FIREWALL_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GetNetFirewallRules(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info)
{
    // LCOV_EXCL_START
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("requestParam is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    if (!requestParam->Marshalling(data)) {
        NETMGR_EXT_LOG_E("GetNetFirewallRules proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_ALL_NET_FIREWALL_RULES), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    info = FirewallRulePage::Unmarshalling(reply);
    if (info == nullptr) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::GetNetFirewallRule(const int32_t userId, const int32_t ruleId, sptr<NetFirewallRule> &rule)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("GetNetFirewallRule WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    data.WriteInt32(ruleId);
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("GetNetFirewallRule Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_NET_FIREWALL_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    rule = NetFirewallRule::Unmarshalling(reply);
    if (rule == nullptr) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::CreateNetFirewallChain(const sptr<NetFirewallChainConfig> &chain, int32_t &chainId)
{
    if (chain == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!chain->Marshalling(data)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(CREATE_NET_FIREWALL_CHAIN), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (!reply.ReadInt32(chainId)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::DeleteNetFirewallChain(int32_t chainId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteInt32(chainId)) {
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(DELETE_NET_FIREWALL_CHAIN), data, reply, option);
    return ret;
}

int32_t NetFirewallProxy::UpdateNetFirewallChain(int32_t chainId, const sptr<NetFirewallChainUpdateConfig> &chain)
{
    if (chain == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteInt32(chainId) || !chain->Marshalling(data)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(UPDATE_NET_FIREWALL_CHAIN), data, reply, option);
    return ret;
}

int32_t NetFirewallProxy::GetNetFirewallChains(std::vector<sptr<NetFirewallChainInfo>> &chains)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_NET_FIREWALL_CHAINS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    uint32_t size = 0;
    if (!reply.ReadUint32(size)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    if (size > static_cast<uint32_t>(FIREWALL_CHAIN_MAX)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    chains.clear();
    chains.reserve(size);
    for (uint32_t i = 0; i < size; i++) {
        sptr<NetFirewallChainInfo> chain = NetFirewallChainInfo::Unmarshalling(reply);
        if (chain == nullptr) {
            return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
        }
        chains.emplace_back(chain);
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::GetNetFirewallChainRules(int32_t chainId, const sptr<RequestParam> &requestParam,
    sptr<FirewallRulePage> &info, int32_t ownerAppId)
{
    // LCOV_EXCL_START
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("requestParam is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteInt32(chainId) || !data.WriteInt32(ownerAppId)) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!requestParam->Marshalling(data)) {
        NETMGR_EXT_LOG_E("GetNetFirewallChainRules proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_NET_FIREWALL_CHAIN_RULES), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    info = FirewallRulePage::Unmarshalling(reply);
    if (info == nullptr) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::BeginNetFirewallChainTransaction(int32_t chainId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteInt32(chainId)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    return remote->SendRequest(static_cast<uint32_t>(BEGIN_NET_FIREWALL_CHAIN_TRANSACTION),
        data, reply, option);
}

int32_t NetFirewallProxy::AddNetFirewallChainRule(int32_t chainId, const sptr<NetFirewallRule> &rule,
    int32_t &ruleId)
{
    if (rule == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteInt32(chainId) ||
        !rule->Marshalling(data)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(ADD_NET_FIREWALL_CHAIN_RULE),
        data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        return ret;
    }
    if (!reply.ReadInt32(ruleId)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::CommitNetFirewallChainTransaction(int32_t chainId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteInt32(chainId)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    return remote->SendRequest(static_cast<uint32_t>(COMMIT_NET_FIREWALL_CHAIN_TRANSACTION),
        data, reply, option);
}

int32_t NetFirewallProxy::AbortNetFirewallChainTransaction(int32_t chainId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteInt32(chainId)) {
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    return remote->SendRequest(static_cast<uint32_t>(ABORT_NET_FIREWALL_CHAIN_TRANSACTION),
        data, reply, option);
}

int32_t NetFirewallProxy::GetInterceptRecords(const int32_t userId, const sptr<RequestParam> &requestParam,
    sptr<InterceptRecordPage> &info)
{
    // LCOV_EXCL_START
    if (requestParam == nullptr) {
        NETMGR_EXT_LOG_E("requestParam is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    // LCOV_EXCL_STOP
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("GetInterceptRecords WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    data.WriteInt32(userId);
    if (!requestParam->Marshalling(data)) {
        NETMGR_EXT_LOG_E("GetInterceptRecords proxy Marshalling failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_ALL_INTERCEPT_RECORDS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    info = InterceptRecordPage::Unmarshalling(reply);
    if (info == nullptr) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::RegisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("The parameter of callback is nullptr");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }

    MessageParcel data;
    // LCOV_EXCL_START
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("RegisterInterceptRecordsCallback WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    // LCOV_EXCL_STOP
    if (!data.WriteRemoteObject(callback->AsObject())) {
        NETMGR_EXT_LOG_E("RegisterInterceptRecordsCallback WriteRemoteObject failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }

    //LCOV_EXCL_START
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    // LCOV_EXCL_STOP
    MessageParcel reply;
    MessageOption option;
    int32_t ret =
        remote->SendRequest(static_cast<uint32_t>(REGISTER_INTERCEPT_RECORDS_CALLBACK), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadInt32(ret)) {
        return NETMANAGER_ERR_READ_REPLY_FAIL;
    }
    return ret;
}

int32_t NetFirewallProxy::UnregisterInterceptRecordsCallback(const sptr<INetInterceptRecordCallback> &callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("The parameter of callback is nullptr");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }

    // LCOV_EXCL_START
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("UnregisterInterceptRecordsCallback WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    // LCOV_EXCL_STOP
    if (!data.WriteRemoteObject(callback->AsObject())) {
        NETMGR_EXT_LOG_E("UnregisterInterceptRecordsCallback WriteRemoteObject failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }

    sptr<IRemoteObject> remote = Remote();
    // LCOV_EXCL_START
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    // LCOV_EXCL_STOP
    MessageParcel reply;
    MessageOption option;
    int32_t ret =
        remote->SendRequest(static_cast<uint32_t>(UNREGISTER_INTERCEPT_RECORDS_CALLBACK), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadInt32(ret)) {
        return NETMANAGER_ERR_READ_REPLY_FAIL;
    }
    return ret;
}

int32_t NetFirewallProxy::CreateRedirector(uint32_t groupId, uint32_t priority,
    std::string& redirectorId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteUint32(groupId)) {
        NETMGR_EXT_LOG_E("WriteUint32 groupId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint32(priority)) {
        NETMGR_EXT_LOG_E("WriteUint32 priority failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(CREATE_REDIRECTOR), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadString(redirectorId)) {
        NETMGR_EXT_LOG_E("ReadString redirectorId failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::DestroyRedirector(const std::string& redirectorId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(redirectorId)) {
        NETMGR_EXT_LOG_E("WriteString redirectorId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(DESTROY_REDIRECTOR), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::AddRedirectRule(const std::string& redirectorId,
    const sptr<TrafficFilterRedirectRule> &rule)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("rule is null");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(redirectorId)) {
        NETMGR_EXT_LOG_E("WriteString redirectorId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!rule->Marshalling(data)) {
        NETMGR_EXT_LOG_E("proxy Marshalling rule failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(ADD_REDIRECT_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::ClearRedirectRule(const std::string& redirectorId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(redirectorId)) {
        NETMGR_EXT_LOG_E("WriteString redirectorId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(CLEAR_REDIRECT_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GlobalEnableTrafficFilter()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GLOBAL_ENABLE_TRAFFIC_FILTER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GlobalDisableTrafficFilter()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GLOBAL_DISABLE_TRAFFIC_FILTER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GetTrafficFilterGlobalStatus(bool& isEnabled)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_TRAFFIC_FILTER_GLOBAL_STATUS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadBool(isEnabled)) {
        NETMGR_EXT_LOG_E("ReadBool failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::GlobalEnablePacketFilter()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GLOBAL_ENABLE_PACKET_FILTER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GlobalDisablePacketFilter()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GLOBAL_DISABLE_PACKET_FILTER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GetPacketFilterGlobalStatus(bool& isEnabled)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_PACKET_FILTER_GLOBAL_STATUS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadBool(isEnabled)) {
        NETMGR_EXT_LOG_E("ReadBool failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::QueryProcess(const std::string& srcIp, uint16_t srcPort,
    const std::string& dstIp, uint16_t dstPort, uint8_t protocol, uint32_t& uid, uint32_t& pid)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(srcIp)) {
        NETMGR_EXT_LOG_E("WriteString srcIp failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint16(srcPort)) {
        NETMGR_EXT_LOG_E("WriteUint16 srcPort failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteString(dstIp)) {
        NETMGR_EXT_LOG_E("WriteString dstIp failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint16(dstPort)) {
        NETMGR_EXT_LOG_E("WriteUint16 dstPort failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint8(protocol)) {
        NETMGR_EXT_LOG_E("WriteUint8 protocol failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(QUERY_PROCESS), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadUint32(uid)) {
        NETMGR_EXT_LOG_E("ReadUint32 uid failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    if (!reply.ReadUint32(pid)) {
        NETMGR_EXT_LOG_E("ReadUint32 pid failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::CreatePacketController(uint32_t groupId,
    uint32_t priority,
    const sptr<TrafficFilterConfig>& config,
    std::string& packetControllerId, int32_t& fd)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteUint32(groupId)) {
        NETMGR_EXT_LOG_E("WriteUint32 groupId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint32(priority)) {
        NETMGR_EXT_LOG_E("WriteUint32 priority failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    bool isConfigNull = (config == nullptr);
    if (!data.WriteBool(isConfigNull)) {
        NETMGR_EXT_LOG_E("WriteBool configNull failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!isConfigNull && !config->Marshalling(data)) {
        NETMGR_EXT_LOG_E("proxy Marshalling rule failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(CREATE_PACKET_CONTROLLER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    if (!reply.ReadString(packetControllerId)) {
        NETMGR_EXT_LOG_E("ReadString packetControllerId failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    fd = reply.ReadFileDescriptor();
    if (-1 == fd) {
        NETMGR_EXT_LOG_E("ReadFileDescriptor fd failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return ret;
}

int32_t NetFirewallProxy::DestroyPacketController(const std::string& packetControllerId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("DestroyPacketController: WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(packetControllerId)) {
        NETMGR_EXT_LOG_E("DestroyPacketController: WriteString packetControllerId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }

    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("DestroyPacketController: Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }

    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(DESTROY_PACKET_CONTROLLER), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::AddPacketRule(const std::string& controllerId, const sptr<TrafficFilterPacketRule>& rule)
{
    if (rule == nullptr) {
        NETMGR_EXT_LOG_E("rule is null");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    if (!data.WriteString(controllerId)) {
        NETMGR_EXT_LOG_E("WriteString controllerId failed");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    if (!rule->Marshalling(data)) {
        NETMGR_EXT_LOG_E("proxy Marshalling rule failed");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(ADD_PACKET_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::ClearPacketRule(const std::string& controllerId)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    if (!data.WriteString(controllerId)) {
        NETMGR_EXT_LOG_E("WriteString controllerId failed");
        return TRAFFICFILTER_ERROR_INVALID_PARAM;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return TRAFFICFILTER_ERROR_NOT_FOUND;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(CLEAR_PACKET_RULE), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::SendVerdict(int32_t queueNum, uint32_t packetId, uint32_t verdict, uint32_t mark)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteInt32(queueNum)) {
        NETMGR_EXT_LOG_E("WriteInt32 queueNum failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint32(packetId)) {
        NETMGR_EXT_LOG_E("WriteUint32 packetId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint32(verdict)) {
        NETMGR_EXT_LOG_E("WriteUint32 verdict failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteUint32(mark)) {
        NETMGR_EXT_LOG_E("WriteUint32 mark failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(SEND_VERDICT), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    return ret;
}

int32_t NetFirewallProxy::SetNetworkWaterMark(const int32_t mark)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteInt32(mark)) {
        NETMGR_EXT_LOG_E("WriteInt32 mark failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(SET_NETWORK_WATER_MARK), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("proxy SendRequest failed, error code: [%{public}d]", ret);
    }
    return ret;
}

int32_t NetFirewallProxy::GetTproxyFd(const std::string& redirectorId, int32_t callingUid, int32_t& fd)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor())) {
        NETMGR_EXT_LOG_E("GetTproxyFd: WriteInterfaceToken failed");
        return NETMANAGER_EXT_ERR_WRITE_DESCRIPTOR_TOKEN_FAIL;
    }
    if (!data.WriteString(redirectorId)) {
        NETMGR_EXT_LOG_E("GetTproxyFd: WriteString redirectorId failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    if (!data.WriteInt32(callingUid)) {
        NETMGR_EXT_LOG_E("GetTproxyFd: WriteInt32 callingUid failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        NETMGR_EXT_LOG_E("GetTproxyFd: Remote is null");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    int32_t ret = remote->SendRequest(static_cast<uint32_t>(GET_TPROXY_FD), data, reply, option);
    if (ret != FIREWALL_SUCCESS) {
        NETMGR_EXT_LOG_E("GetTproxyFd: proxy SendRequest failed, error code: [%{public}d]", ret);
        return ret;
    }
    int32_t result = FIREWALL_SUCCESS;
    if (!reply.ReadInt32(result)) {
        NETMGR_EXT_LOG_E("GetTproxyFd: ReadInt32 result failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    if (result != FIREWALL_SUCCESS) {
        return result;
    }
    fd = reply.ReadFileDescriptor();
    if (fd < 0) {
        NETMGR_EXT_LOG_E("GetTproxyFd: ReadFileDescriptor failed");
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return FIREWALL_SUCCESS;
}

int32_t NetFirewallProxy::CaptureSessionCreate(const NetsysNative::CaptureSessionConfig &config,
    const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey, int32_t &ringbufFd)
{
    ringbufFd = -1;
    if (clientToken == nullptr || clientSessionKey == 0) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate invalid client identity");
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    if (Remote() == nullptr) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate remote is nullptr");
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !NetsysNative::Marshalling(data, config) ||
        !data.WriteRemoteObject(clientToken.GetRefPtr()) || !data.WriteUint64(clientSessionKey)) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate write data failed");
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    int32_t ret = Remote()->SendRequest(static_cast<uint32_t>(CREATE_CAPTURE_SESSION), data, reply, option);
    if (ret != ERR_NONE) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate SendRequest failed, ret: %{public}d", ret);
        return ret;
    }
    int32_t result = NETMANAGER_EXT_ERR_INTERNAL;
    if (!reply.ReadInt32(result)) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate read result failed");
        (void)CaptureSessionDestroy(clientToken, clientSessionKey);
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    if (result != NETMANAGER_SUCCESS) {
        return result;
    }
    return ReceiveRingbufFd(reply, clientToken, clientSessionKey, ringbufFd);
}

int32_t NetFirewallProxy::ReceiveRingbufFd(MessageParcel &reply, const sptr<IRemoteObject> &clientToken,
    uint64_t clientSessionKey, int32_t &ringbufFd)
{
    const int32_t receivedFd = reply.ReadFileDescriptor();
    if (receivedFd < 0) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate read fd failed");
        (void)CaptureSessionDestroy(clientToken, clientSessionKey);
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    // The parcel owns its copy; keep a private CLOEXEC dup so the caller can mmap
    // it later without leaking the descriptor into an exec'd child process.
    const int32_t localFd = fcntl(receivedFd, F_DUPFD_CLOEXEC, 0);
    close(receivedFd);
    if (localFd < 0) {
        NETMGR_EXT_LOG_E("CaptureSessionCreate dup fd failed");
        (void)CaptureSessionDestroy(clientToken, clientSessionKey);
        return NETMANAGER_EXT_ERR_CAPTURE_RESOURCE;
    }
    ringbufFd = localFd;
    return NETMANAGER_SUCCESS;
}

int32_t NetFirewallProxy::CaptureConfigUpdate(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    const NetsysNative::CaptureSessionConfig &config)
{
    if (Remote() == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    if (clientToken == nullptr || clientSessionKey == 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    MessageParcel data;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteRemoteObject(clientToken.GetRefPtr()) ||
        !data.WriteUint64(clientSessionKey) || !NetsysNative::Marshalling(data, config)) {
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    MessageParcel reply;
    MessageOption option;
    const int32_t ret = Remote()->SendRequest(static_cast<uint32_t>(UPDATE_CAPTURE_CONFIG), data, reply, option);
    if (ret != ERR_NONE) {
        return ret;
    }
    int32_t result = NETMANAGER_EXT_ERR_INTERNAL;
    return reply.ReadInt32(result) ? result : NETMANAGER_EXT_ERR_READ_DATA_FAIL;
}

int32_t NetFirewallProxy::CaptureSessionDestroy(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return SendCaptureTokenKeyRequest(static_cast<uint32_t>(DESTROY_CAPTURE_SESSION), clientToken, clientSessionKey);
}

int32_t NetFirewallProxy::CaptureStart(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return SendCaptureTokenKeyRequest(static_cast<uint32_t>(START_CAPTURE), clientToken, clientSessionKey);
}

int32_t NetFirewallProxy::CaptureStop(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey)
{
    return SendCaptureTokenKeyRequest(static_cast<uint32_t>(STOP_CAPTURE), clientToken, clientSessionKey);
}

int32_t NetFirewallProxy::CaptureGetStats(const sptr<IRemoteObject> &clientToken, uint64_t clientSessionKey,
    NetsysNative::CaptureStats &stats)
{
    stats = {};
    if (Remote() == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    if (clientToken == nullptr || clientSessionKey == 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteRemoteObject(clientToken.GetRefPtr()) ||
        !data.WriteUint64(clientSessionKey)) {
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    int32_t ret = Remote()->SendRequest(static_cast<uint32_t>(GET_CAPTURE_STATS), data, reply, option);
    if (ret != ERR_NONE) {
        return ret;
    }
    int32_t result = NETMANAGER_EXT_ERR_INTERNAL;
    if (!reply.ReadInt32(result)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    if (result != NETMANAGER_SUCCESS) {
        return result;
    }
    if (!NetsysNative::Unmarshalling(reply, stats)) {
        return NETMANAGER_EXT_ERR_READ_DATA_FAIL;
    }
    return NETMANAGER_SUCCESS;
}

int32_t NetFirewallProxy::SendCaptureTokenKeyRequest(uint32_t code, const sptr<IRemoteObject> &clientToken,
    uint64_t clientSessionKey)
{
    if (Remote() == nullptr) {
        return NETMANAGER_EXT_ERR_IPC_CONNECT_STUB_FAIL;
    }
    if (clientToken == nullptr || clientSessionKey == 0) {
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    if (!data.WriteInterfaceToken(GetDescriptor()) || !data.WriteRemoteObject(clientToken.GetRefPtr()) ||
        !data.WriteUint64(clientSessionKey)) {
        return NETMANAGER_EXT_ERR_WRITE_DATA_FAIL;
    }
    const int32_t ret = Remote()->SendRequest(code, data, reply, option);
    if (ret != ERR_NONE) {
        return ret;
    }
    int32_t result = NETMANAGER_EXT_ERR_INTERNAL;
    return reply.ReadInt32(result) ? result : NETMANAGER_EXT_ERR_READ_DATA_FAIL;
}
} // namespace NetManagerStandard
} // namespace OHOS