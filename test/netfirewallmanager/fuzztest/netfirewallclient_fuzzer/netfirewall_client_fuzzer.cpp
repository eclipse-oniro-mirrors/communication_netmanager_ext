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

#include "netfirewall_client_fuzzer.h"

#include "http_proxy.h"
#include "inet_addr.h"
#include "ipc_object_stub.h"
#include "net_manager_constants.h"
#include "netmanager_ext_test_security.h"
#include "netmgr_ext_log_wrapper.h"
#include "packet_capture_parcel.h"
#include "refbase.h"
#include "singleton.h"
#include "netfirewall_client.h"
#include "netfirewall_proxy.h"
#include "netfirewall_service.h"
#include "netfirewall_database.h"
#include "netfirewall_db_helper.h"
#include "net_firewall_param_check.h"
#include "net_firewall_rule_parse.h"
#include "i_netfirewall_service.h"
#include "mock_i_net_intercept_record_callback_test.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
const uint8_t *g_baseFuzzData = nullptr;
size_t g_baseFuzzSize = 0;
size_t g_baseFuzzPos;
constexpr size_t IFACE_LEN = 5;
constexpr int32_t OLD_VERSION = 1;
constexpr uint8_t IFACE_NAME_BOUNDARY_EXTRA = 2;
constexpr uint32_t PACKET_COPY_MODE_COUNT = 3;
constexpr int32_t INVALID_INTERFACE_INDEX = -1;
}

template <class T> T GetData()
{
    T object {};
    size_t objectSize = sizeof(object);
    if (g_baseFuzzData == nullptr || objectSize > g_baseFuzzSize - g_baseFuzzPos) {
        return object;
    }
    errno_t ret = memcpy_s(&object, objectSize, g_baseFuzzData + g_baseFuzzPos, objectSize);
    if (ret != EOK) {
        return {};
    }
    g_baseFuzzPos += objectSize;
    return object;
}

std::string GetStringFromData(int strlen)
{
    char cstr[strlen];
    cstr[strlen - 1] = '\0';
    for (int i = 0; i < strlen - 1; i++) {
        cstr[i] = GetData<char>();
    }
    std::string str(cstr);
    return str;
}

bool WriteInterfaceToken(MessageParcel &data)
{
    if (!data.WriteInterfaceToken(NetFirewallStub::GetDescriptor())) {
        return false;
    }
    return true;
}

bool IsDataAndWriteVaild(const uint8_t *data, size_t size, MessageParcel &parcel)
{
    if ((data == nullptr) || (size == 0)) {
        return false;
    }

    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    std::string iface = GetStringFromData(IFACE_LEN);
    WriteInterfaceToken(parcel);
    if (!parcel.WriteString(iface)) {
        return false;
    }

    return true;
}

int32_t OnRemoteRequest(uint32_t code, MessageParcel &data)
{
    MessageParcel reply;
    MessageOption option;
    return DelayedSingleton<NetFirewallService>::GetInstance()->OnRemoteRequest(code, data, reply, option);
}

void SetNetFirewallPolicyTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!IsDataAndWriteVaild(data, size, parcel)) {
        return;
    }
    auto status = std::make_unique<NetFirewallPolicy>();
    if (!status->Marshalling(parcel)) {
        return;
    }
    int32_t userId = GetData<int32_t>();
    parcel.WriteInt32(userId);
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::SET_NET_FIREWALL_STATUS), parcel);
}

void RegisterInterceptRecordsCallbackTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!IsDataAndWriteVaild(data, size, parcel)) {
        return;
    }
    auto status = std::make_unique<NetFirewallPolicy>();
    if (!status->Marshalling(parcel)) {
        return;
    }
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    if (callback == nullptr) {
        return;
    }
    parcel.WriteRemoteObject(callback->AsObject());
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::REGISTER_INTERCEPT_RECORDS_CALLBACK), parcel);
}

void UnregisterInterceptRecordsCallbackTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!IsDataAndWriteVaild(data, size, parcel)) {
        return;
    }
    auto status = std::make_unique<NetFirewallPolicy>();
    if (!status->Marshalling(parcel)) {
        return;
    }
    sptr<INetInterceptRecordCallback> callback = new (std::nothrow) MockINetInterceptRecordCallbackTest();
    if (callback == nullptr) {
        return;
    }
    parcel.WriteRemoteObject(callback->AsObject());
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::UNREGISTER_INTERCEPT_RECORDS_CALLBACK), parcel);
}

void CreateRedirectorTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    uint32_t groupId = GetData<uint32_t>();
    uint32_t priority = GetData<uint32_t>();
    parcel.WriteUint32(groupId);
    parcel.WriteUint32(priority);
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::CREATE_REDIRECTOR), parcel);
}

void DestroyRedirectorTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    std::string redirectorId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(redirectorId)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::DESTROY_REDIRECTOR), parcel);
}

void AddRedirectRuleTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    std::string redirectorId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(redirectorId)) {
        return;
    }
    auto rule = std::make_unique<TrafficFilterRedirectRule>();
    if (!rule->Marshalling(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::ADD_REDIRECT_RULE), parcel);
}

void ClearRedirectRuleTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    std::string redirectorId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(redirectorId)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::CLEAR_REDIRECT_RULE), parcel);
}

void GlobalEnableTrafficFilterTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GLOBAL_ENABLE_TRAFFIC_FILTER), parcel);
}

void GlobalDisableTrafficFilterTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GLOBAL_DISABLE_TRAFFIC_FILTER), parcel);
}

void GetTrafficFilterGlobalStatusTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GET_TRAFFIC_FILTER_GLOBAL_STATUS), parcel);
}

void GlobalEnablePacketFilterTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GLOBAL_ENABLE_PACKET_FILTER), parcel);
}

void GlobalDisablePacketFilterTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GLOBAL_DISABLE_PACKET_FILTER), parcel);
}

void GetPacketFilterGlobalStatusTest(const uint8_t *data, size_t size)
{
    (void)size;
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::GET_PACKET_FILTER_GLOBAL_STATUS), parcel);
}

void QueryProcessTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    std::string srcIp = GetStringFromData(IFACE_LEN);
    uint16_t srcPort = GetData<uint16_t>();
    std::string dstIp = GetStringFromData(IFACE_LEN);
    uint16_t dstPort = GetData<uint16_t>();
    uint8_t protocol = GetData<uint8_t>();

    if (!parcel.WriteString(srcIp)) {
        return;
    }
    if (!parcel.WriteUint16(srcPort)) {
        return;
    }
    if (!parcel.WriteString(dstIp)) {
        return;
    }
    if (!parcel.WriteUint16(dstPort)) {
        return;
    }
    if (!parcel.WriteUint8(protocol)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::QUERY_PROCESS), parcel);
}

void CreatePacketControllerTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    uint32_t groupId = GetData<uint32_t>();
    uint32_t priority = GetData<uint32_t>();
    sptr<TrafficFilterConfig> config = new (std::nothrow) TrafficFilterConfig();
    if (config == nullptr) {
        return;
    }
    config->size_ = sizeof(TrafficFilterConfig);
    config->packetCopyMode_ = GetData<uint32_t>() % PACKET_COPY_MODE_COUNT;
    config->packetCopyLen_ = GetData<uint32_t>();
    config->nfqueueMaxlen_ = GetData<uint32_t>();
    config->nfqueueFlags_ = GetData<uint32_t>();

    if (!parcel.WriteUint32(groupId)) {
        return;
    }
    if (!parcel.WriteUint32(priority)) {
        return;
    }
    if (!parcel.WriteBool(false)) {
        return;
    }
    if (!config->Marshalling(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::CREATE_PACKET_CONTROLLER), parcel);
}

void DestroyPacketControllerTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    std::string packetControllerId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(packetControllerId)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::DESTROY_PACKET_CONTROLLER), parcel);
}

void SendVerdictTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    int32_t queueNum = GetData<int32_t>();
    uint32_t packetId = GetData<uint32_t>();
    int32_t verdict = GetData<int32_t>();
    int32_t mark = GetData<int32_t>();

    if (!parcel.WriteInt32(queueNum)) {
        return;
    }
    if (!parcel.WriteUint32(packetId)) {
        return;
    }
    if (!parcel.WriteInt32(verdict)) {
        return;
    }
    if (!parcel.WriteInt32(mark)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::SEND_VERDICT), parcel);
}

void CheckRuleStringParam001FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckRuleStringParam(env, object);
}

void CheckRuleStringParam002FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckRuleStringParam(env, object);
}

void CheckInterfaceName001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName002FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName003FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName004FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    NetFirewallParamCheck::CheckInterfaceName("");
}

void CheckInterfaceName005FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName006FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName007FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + IFACE_NAME_BOUNDARY_EXTRA) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterfaceName008FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string iface = GetStringFromData(strLen);
    NetFirewallParamCheck::CheckInterfaceName(iface);
}

void CheckInterface001FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckInterface(env, object);
}

void CheckInterface002FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckInterface(env, object);
}

void CheckInterface003FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckInterface(env, object);
}

void CheckInterface004FuzzTest(const uint8_t *data, size_t size)
{
    (void)data;
    (void)size;
    napi_env env = nullptr;
    napi_value object = nullptr;
    NetFirewallParamCheck::CheckInterface(env, object);
}

void ParseInterface001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    napi_env env = nullptr;
    napi_value value = nullptr;
    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string interfaceName = GetStringFromData(strLen);
    NetFirewallRuleParse::ParseInterface(env, value, interfaceName);
}

void ParseInterface002FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    napi_env env = nullptr;
    napi_value value = nullptr;
    uint8_t strLen = GetData<uint8_t>();
    strLen = strLen % (MAX_INTERFACE_NAME_LEN + 1) + 1;
    std::string interfaceName = GetStringFromData(strLen);
    NetFirewallRuleParse::ParseInterface(env, value, interfaceName);
}

void GetParamRuleInfoFormResultSetInterface001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    std::string columnName = GetStringFromData(IFACE_LEN);
    int32_t index = GetData<int32_t>();
    NetFirewallRuleInfo table;
    table.interfaceIndex = INVALID_INTERFACE_INDEX;
    NetFirewallDbHelper::GetInstance().GetParamRuleInfoFormResultSet(columnName, index, table);
}

void GetParamRuleInfoFormResultSetNonInterface001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    std::string columnName = GetStringFromData(IFACE_LEN);
    int32_t index = GetData<int32_t>();
    NetFirewallRuleInfo table;
    table.interfaceIndex = INVALID_INTERFACE_INDEX;
    NetFirewallDbHelper::GetInstance().GetParamRuleInfoFormResultSet(columnName, index, table);
}

void GetResultSetTableInfoRuleInfo001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    if (dbCallBack == nullptr) {
        return;
    }
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    if (store_ == nullptr) {
        return;
    }
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    if (onCreateRet != FIREWALL_OK) {
        return;
    }

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM firewallRule"), std::vector<std::string>{});
    if (resultSet == nullptr) {
        return;
    }

    NetFirewallRuleInfo table;
    NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
}

void GetResultSetTableInfoRuleInfo002FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    if (dbCallBack == nullptr) {
        return;
    }
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    if (store_ == nullptr) {
        return;
    }
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    if (onCreateRet != FIREWALL_OK) {
        return;
    }

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM firewallRule"), std::vector<std::string>{});
    if (resultSet == nullptr) {
        return;
    }
    resultSet->Close();

    NetFirewallRuleInfo table;
    NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
}

void GetResultSetTableInfoInterceptRecord001FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    if (dbCallBack == nullptr) {
        return;
    }
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    if (store_ == nullptr) {
        return;
    }
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    if (onCreateRet != FIREWALL_OK) {
        return;
    }

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM interceptRecord"), std::vector<std::string>{});
    if (resultSet == nullptr) {
        return;
    }

    NetInterceptRecordInfo table;
    NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
}

void GetResultSetTableInfoInterceptRecord002FuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    auto dbCallBack = new (std::nothrow) NetFirewallDataBaseCallBack();
    if (dbCallBack == nullptr) {
        return;
    }
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    std::shared_ptr<OHOS::NativeRdb::RdbStore> store_ =
        OHOS::NativeRdb::RdbHelper::GetRdbStore(config, OLD_VERSION, sqliteOpenHelperCallback, errCode);
    if (store_ == nullptr) {
        return;
    }
    int32_t onCreateRet = dbCallBack->OnCreate(*(store_));
    if (onCreateRet != FIREWALL_OK) {
        return;
    }

    auto resultSet = store_->QuerySql(std::string("SELECT * FROM interceptRecord"), std::vector<std::string>{});
    if (resultSet == nullptr) {
        return;
    }
    resultSet->Close();

    NetInterceptRecordInfo table;
    NetFirewallDbHelper::GetInstance().GetResultSetTableInfo(resultSet, table);
}

void AddPacketRuleTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }

    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    std::string controllerId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(controllerId)) {
        return;
    }
    auto rule = std::make_unique<TrafficFilterPacketRule>();
    if (!rule->Marshalling(parcel)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::ADD_PACKET_RULE), parcel);
}

void ClearPacketRuleTest(const uint8_t *data, size_t size)
{
    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }

    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    std::string controllerId = GetStringFromData(IFACE_LEN);
    if (!parcel.WriteString(controllerId)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::CLEAR_PACKET_RULE), parcel);
}

void FillCaptureConfigFuzzData(NetsysNative::CaptureSessionConfig &config)
{
    config.size = GetData<uint32_t>();
    config.uid = GetData<uint32_t>();
    config.direction = GetData<uint8_t>();
    config.protocol = GetData<uint8_t>();
    config.snaplen = GetData<uint16_t>();
    config.pcapHeader = GetData<uint8_t>();
    config.srcIp = GetData<NetsysNative::CaptureIpAddress>();
    config.dstIp = GetData<NetsysNative::CaptureIpAddress>();
    config.srcPortStart = GetData<uint16_t>();
    config.srcPortEnd = GetData<uint16_t>();
    config.dstPortStart = GetData<uint16_t>();
    config.dstPortEnd = GetData<uint16_t>();
    config.ifindex = GetData<uint32_t>();
}

void CaptureSessionCreateFuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    NetsysNative::CaptureSessionConfig config;
    FillCaptureConfigFuzzData(config);
    if (!NetsysNative::Marshalling(parcel, config)) {
        return;
    }
    if ((data[0] & 1) == 0) {
        parcel.WriteRemoteObject(new (std::nothrow) IPCObjectStub(u"fuzz_capture_token"));
    }
    uint64_t clientSessionKey = GetData<uint64_t>();
    if (!parcel.WriteUint64(clientSessionKey)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::CREATE_CAPTURE_SESSION), parcel);
}

void CaptureTokenKeyRequestFuzzTest(uint32_t code, const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    if ((data[0] & 1) == 0) {
        parcel.WriteRemoteObject(new (std::nothrow) IPCObjectStub(u"fuzz_capture_token"));
    }
    uint64_t clientSessionKey = GetData<uint64_t>();
    if (!parcel.WriteUint64(clientSessionKey)) {
        return;
    }
    OnRemoteRequest(code, parcel);
}

void CaptureConfigUpdateFuzzTest(const uint8_t *data, size_t size)
{
    if ((data == nullptr) || (size == 0)) {
        return;
    }
    g_baseFuzzData = data;
    g_baseFuzzSize = size;
    g_baseFuzzPos = 0;

    MessageParcel parcel;
    if (!WriteInterfaceToken(parcel)) {
        return;
    }
    if ((data[0] & 1) == 0) {
        parcel.WriteRemoteObject(new (std::nothrow) IPCObjectStub(u"fuzz_capture_token"));
    }
    uint64_t clientSessionKey = GetData<uint64_t>();
    if (!parcel.WriteUint64(clientSessionKey)) {
        return;
    }
    NetsysNative::CaptureSessionConfig config;
    FillCaptureConfigFuzzData(config);
    if (!NetsysNative::Marshalling(parcel, config)) {
        return;
    }
    OnRemoteRequest(static_cast<uint32_t>(INetFirewallService::UPDATE_CAPTURE_CONFIG), parcel);
}

void CaptureSessionDestroyFuzzTest(const uint8_t *data, size_t size)
{
    CaptureTokenKeyRequestFuzzTest(static_cast<uint32_t>(INetFirewallService::DESTROY_CAPTURE_SESSION), data, size);
}

void CaptureStartFuzzTest(const uint8_t *data, size_t size)
{
    CaptureTokenKeyRequestFuzzTest(static_cast<uint32_t>(INetFirewallService::START_CAPTURE), data, size);
}

void CaptureStopFuzzTest(const uint8_t *data, size_t size)
{
    CaptureTokenKeyRequestFuzzTest(static_cast<uint32_t>(INetFirewallService::STOP_CAPTURE), data, size);
}

void CaptureGetStatsFuzzTest(const uint8_t *data, size_t size)
{
    CaptureTokenKeyRequestFuzzTest(static_cast<uint32_t>(INetFirewallService::GET_CAPTURE_STATS), data, size);
}
} // namespace NetManagerStandard
} // namespace OHOS

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::NetManagerStandard::SetNetFirewallPolicyTest(data, size);
    OHOS::NetManagerStandard::RegisterInterceptRecordsCallbackTest(data, size);
    OHOS::NetManagerStandard::UnregisterInterceptRecordsCallbackTest(data, size);
    OHOS::NetManagerStandard::CreateRedirectorTest(data, size);
    OHOS::NetManagerStandard::DestroyRedirectorTest(data, size);
    OHOS::NetManagerStandard::AddRedirectRuleTest(data, size);
    OHOS::NetManagerStandard::ClearRedirectRuleTest(data, size);
    OHOS::NetManagerStandard::GlobalEnableTrafficFilterTest(data, size);
    OHOS::NetManagerStandard::GlobalDisableTrafficFilterTest(data, size);
    OHOS::NetManagerStandard::GetTrafficFilterGlobalStatusTest(data, size);
    OHOS::NetManagerStandard::GlobalEnablePacketFilterTest(data, size);
    OHOS::NetManagerStandard::GlobalDisablePacketFilterTest(data, size);
    OHOS::NetManagerStandard::GetPacketFilterGlobalStatusTest(data, size);
    OHOS::NetManagerStandard::QueryProcessTest(data, size);
    OHOS::NetManagerStandard::CreatePacketControllerTest(data, size);
    OHOS::NetManagerStandard::DestroyPacketControllerTest(data, size);
    OHOS::NetManagerStandard::SendVerdictTest(data, size);
    OHOS::NetManagerStandard::CheckRuleStringParam001FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckRuleStringParam002FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName001FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName002FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName003FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName004FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName005FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName006FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName007FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterfaceName008FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterface001FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterface002FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterface003FuzzTest(data, size);
    OHOS::NetManagerStandard::CheckInterface004FuzzTest(data, size);
    OHOS::NetManagerStandard::ParseInterface001FuzzTest(data, size);
    OHOS::NetManagerStandard::ParseInterface002FuzzTest(data, size);
    OHOS::NetManagerStandard::GetParamRuleInfoFormResultSetInterface001FuzzTest(data, size);
    OHOS::NetManagerStandard::GetParamRuleInfoFormResultSetNonInterface001FuzzTest(data, size);
    OHOS::NetManagerStandard::GetResultSetTableInfoRuleInfo001FuzzTest(data, size);
    OHOS::NetManagerStandard::GetResultSetTableInfoRuleInfo002FuzzTest(data, size);
    OHOS::NetManagerStandard::GetResultSetTableInfoInterceptRecord001FuzzTest(data, size);
    OHOS::NetManagerStandard::GetResultSetTableInfoInterceptRecord002FuzzTest(data, size);
    OHOS::NetManagerStandard::AddPacketRuleTest(data, size);
    OHOS::NetManagerStandard::ClearPacketRuleTest(data, size);
    OHOS::NetManagerStandard::CaptureSessionCreateFuzzTest(data, size);
    OHOS::NetManagerStandard::CaptureConfigUpdateFuzzTest(data, size);
    OHOS::NetManagerStandard::CaptureSessionDestroyFuzzTest(data, size);
    OHOS::NetManagerStandard::CaptureStartFuzzTest(data, size);
    OHOS::NetManagerStandard::CaptureStopFuzzTest(data, size);
    OHOS::NetManagerStandard::CaptureGetStatsFuzzTest(data, size);
    return 0;
}
