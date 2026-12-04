/*
 * Copyright (c) 2023-2024 Huawei Device Co., Ltd.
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

#include "networkvpn_service.h"

#include <sstream>
#include <cerrno>
#include <ctime>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#include <string>
#include <fstream>
#include <limits>
#include <thread>

#include "ipc_skeleton.h"
#include "securec.h"
#include "system_ability_definition.h"
#include "iservice_registry.h"
#include "parameters.h"

#include "ability_manager_client.h"
#include "extended_vpn_ctl.h"
#include "net_event_report.h"
#include "net_manager_center.h"
#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netmanager_base_permission.h"
#include "netmanager_base_common_utils.h"
#include "netmgr_ext_log_wrapper.h"
#include "netsys_controller.h"
#include "networkvpn_hisysevent.h"
#include "net_datashare_utils_iface.h"
#include "vpn_fd_channel.h"
#ifdef SUPPORT_SYSVPN
#include "ipsec_vpn_ctl.h"
#include "l2tp_vpn_ctl.h"
#include "open_vpn_ctl.h"
#include "virtual_vpn_ctl.h"
#include "vpn_data_bean.h"
#include "multi_vpn_helper.h"
#include "vpn_template_processor.h"
#endif // SUPPORT_SYSVPN

namespace OHOS {
namespace NetManagerStandard {
constexpr int32_t USER_ID_DIVIDOR  = 200000;
constexpr int32_t MAX_CALLBACK_COUNT = 128;
constexpr const char *NET_ACTIVATE_WORK_THREAD = "VPN_CALLBACK_WORK_THREAD";
constexpr const char* VPN_CONFIG_FILE = "/data/service/el1/public/netmanager/vpn_config.json";
constexpr const char* VPN_EXTENSION_LABEL = ":vpn";
constexpr const char* DCPC_SAHRING_VPN_ID = "dcpc_share_vpn";
constexpr const char* UNKNOWN_VPN_NAME = "UNKNOWN_VPN";
constexpr uint32_t MAX_GET_SERVICE_COUNT = 30;
constexpr uint32_t WAIT_FOR_SERVICE_TIME_S = 1;
constexpr uint32_t UID_NET_SYS_NATIVE = 1098;
static constexpr const uint8_t IP_ADDR_LEN_MAX = 64;
constexpr const char *VPNEXT_MODE_URI =
    "datashare:///com.ohos.settingsdata/entry/settingsdata/SETTINGSDATA?Proxy=true&key=vpnext_mode";

const bool REGISTER_LOCAL_RESULT_NETVPN =
    SystemAbility::MakeAndRegisterAbility(DelayedSingleton<NetworkVpnService>::GetInstance().get());

constexpr const int INVALID_CODE = -1;
const std::vector<std::string> ACCESS_PERMISSION {"ohos.permission.GET_NETWORK_INFO"};
constexpr const int32_t HIVIEW_UID = 1201;
constexpr const char *const PARAM_KEY_STATE = "state";
constexpr const char *const PARAM_KEY_VPN_TYPE = "vpnType";
constexpr const char *const COMMON_EVENT_VPN_CONNECT_STATUS_VALUE =
    "usual.event.VPN_CONNECTION_STATUS_CHANGED";

constexpr const char *const CUSTOM_EVENT_VPN_CONNECT_TRACE =
    "custom.event.VPN_CONNECT_TRACE";
constexpr const char *const PARAM_VPN_TRACE = "VPN_TRACE_INFO";
constexpr const char *const PARAM_VPN_TRACE_KEY = "VPN_TRACE_LIST";
constexpr const char* const PERMISSION_MANAGE_EDM_POLICY = "ohos.permission.MANAGE_EDM_POLICY";
constexpr const char *INNER_CHL_NAME = "inner-chl";
constexpr const char *VPN_DIALOG_BUNDLENAME = "com.huawei.hmos.vpndialog";
constexpr const char *OHOS_VPN_DIALOG_BUNDLENAME = "com.ohos.vpndialog";
constexpr const char *VPN_EXT_KEEPALIVE_PARAM = "systemProxyKeepalive";
constexpr const char *EDM_VPN_DISABLE_PARAM = "persist.edm.vpn_disable";
NetworkVpnService::NetworkVpnService() : SystemAbility(COMM_VPN_MANAGER_SYS_ABILITY_ID, true) {}
NetworkVpnService::~NetworkVpnService()
{
    RemoveALLClientDeathRecipient();
}

void NetworkVpnService::OnStart()
{
    if (state_ == STATE_RUNNING) {
        NETMGR_EXT_LOG_D("OnStart Vpn Service state is already running");
        return;
    }
    if (!Init()) {
        NETMGR_EXT_LOG_E("OnStart Vpn init failed");
        VpnHisysEvent::SendFaultEvent(VpnEventType::TYPE_UNKNOWN, VpnEventOperator::OPERATION_START_SA,
                                      VpnEventErrorType::ERROR_INTERNAL_ERROR, "Start Vpn Service failed");
        return;
    }
    state_ = STATE_RUNNING;
    NETMGR_EXT_LOG_I("OnStart vpn successful");
}

void NetworkVpnService::OnStop()
{
    state_ = STATE_STOPPED;
    isServicePublished_ = false;

    NETMGR_EXT_LOG_I("OnStop vpn successful");
}

int32_t NetworkVpnService::Dump(int32_t fd, const std::vector<std::u16string> &args)
{
    std::string result;
    GetDumpMessage(result);
    NETMGR_EXT_LOG_I("Vpn dump fd: %{public}d, content: %{public}s", fd, result.c_str());
    int32_t ret = dprintf(fd, "%s\n", result.c_str());
    if (ret < 0) {
        NETMGR_EXT_LOG_E("dprintf failed, errno[%{public}d]", errno);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    return NETMANAGER_EXT_SUCCESS;
}

// LCOV_EXCL_START
bool NetworkVpnService::Init()
{
    if (!REGISTER_LOCAL_RESULT_NETVPN) {
        NETMGR_EXT_LOG_E("Register to local sa manager failed");
        return false;
    }

    serviceIface_ = std::make_shared<NetworkVpnServiceIface>();
    NetManagerCenter::GetInstance().RegisterVpnService(serviceIface_);

    if (!isServicePublished_) {
        if (!Publish(DelayedSingleton<NetworkVpnService>::GetInstance().get())) {
            NETMGR_EXT_LOG_E("Register to sa manager failed");
            return false;
        }
        isServicePublished_ = true;
    }

    AddSystemAbilityListener(COMM_NETSYS_NATIVE_SYS_ABILITY_ID);
    AddSystemAbilityListener(COMMON_EVENT_SERVICE_ID);

    SubscribeCommonEvent();
    if (!vpnConnCallback_) {
        vpnConnCallback_ = std::make_shared<VpnConnStateCb>(*this);
    }

    RegisterFactoryResetCallback();
    return true;
}
// LCOV_EXCL_STOP

void NetworkVpnService::GetDumpMessage(std::string &message)
{
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    message.append("Net Vpn Info:\n");
    if (vpnObj_ != nullptr) {
        const auto &config = vpnObj_->GetVpnConfig();
        std::string isLegacy = (config->isLegacy_) ? "true" : "false";
        message.append("\tisLegacy: " + isLegacy + "\n");
        message.append("\tPackageName: " + vpnObj_->GetVpnPkg() + "\n");
        message.append("\tinterface: " + vpnObj_->GetInterfaceName() + "\n");
        message.append("\tstate: connected\n");
    } else {
        message.append("\tstate: disconnected\n");
    }
    message.append("\tend.\n");
}

bool NetworkVpnService::PublishEvent(const OHOS::AAFwk::Want &want, int eventCode,
    bool isOrdered, bool isSticky, const std::vector<std::string> &permissions) const
{
    OHOS::EventFwk::CommonEventData data;
    data.SetWant(want);
    if (eventCode != INVALID_CODE) {
        data.SetCode(eventCode);
    }
    OHOS::EventFwk::CommonEventPublishInfo publishInfo;
    publishInfo.SetOrdered(isOrdered);
    // sticky tag: EventFwk would keep last event for later subscriber.
    publishInfo.SetSticky(isSticky);
    if (permissions.size() > 0) {
        publishInfo.SetSubscriberPermissions(permissions);
    }
    bool publishResult = OHOS::EventFwk::CommonEventManager::PublishCommonEvent(data, publishInfo);
    return publishResult;
}

bool NetworkVpnService::PublishVpnTraceEvent(const OHOS::AAFwk::Want &want)
{
    OHOS::EventFwk::CommonEventData data;
    data.SetWant(want);
    OHOS::EventFwk::CommonEventPublishInfo publishInfo;
    publishInfo.SetSubscriberUid({HIVIEW_UID});
    return OHOS::EventFwk::CommonEventManager::PublishCommonEvent(data, publishInfo);
}

// LCOV_EXCL_START
bool NetworkVpnService::IsNeedNotify(const VpnConnectState &state, const std::string &vpnId)
{
#ifdef SUPPORT_SYSVPN
    if (state == VpnConnectState::VPN_DISCONNECTED) {
        int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
        int32_t uid = IPCSkeleton::GetCallingUid();
        if (AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId) != ERR_OK) {
            NETMGR_EXT_LOG_E("GetOsAccountLocalIdFromUid error, uid: %{public}d.", uid);
            return false;
        }
        if (vpnId != "" && vpnObj_ != nullptr && !vpnObj_->IsSystemVpn()) {
            NETMGR_EXT_LOG_E("single type vpn is connected, vpnId: %{public}s.", vpnId.c_str());
            return false;
        }
        for (const auto &[name, vpn] : vpnObjMap_) {
            if (vpn == nullptr || vpn->multiVpnInfo_ == nullptr) {
                continue;
            }
            if (vpnId == "" && vpn->multiVpnInfo_->ifName.substr(0, strlen(INNER_CHL_NAME)) != INNER_CHL_NAME &&
                vpn->multiVpnInfo_->vpnConnectState == VpnConnectState::VPN_CONNECTED) {
                NETMGR_EXT_LOG_E("multi type vpn is connected.");
                return false;
            }
            if (vpn->multiVpnInfo_->userId == userId &&
                vpn->multiVpnInfo_->vpnConnectState == VpnConnectState::VPN_CONNECTED) {
                NETMGR_EXT_LOG_I("OnVpnConnStateChanged :: other vpn is connnected");
                return false;
            }
        }
    }
#endif // SUPPORT_SYSVPN
    return true;
}
// LCOV_EXCL_STOP

void NetworkVpnService::PublishVpnConnectionStateEvent(const VpnConnectState &state, int32_t vpnType) const
{
    OHOS::AAFwk::Want want;
    want.SetAction(COMMON_EVENT_VPN_CONNECT_STATUS_VALUE);
    want.SetParam(PARAM_KEY_STATE, (state == VpnConnectState::VPN_CONNECTED) ? 1 : 0);
    want.SetParam(PARAM_KEY_VPN_TYPE, vpnType);
    if (!PublishEvent(want, INVALID_CODE, false, true, ACCESS_PERMISSION)) {
        NETMGR_EXT_LOG_I("Publish vpn connection state fail.");
    }
}

void NetworkVpnService::VpnConnStateCb::OnVpnConnStateChanged(const VpnConnectState &state,
                                                              const sptr<VpnState> &vpnState)
{
    NETMGR_EXT_LOG_I("receive new vpn connect state[%{public}d].", static_cast<uint32_t>(state));
    if (vpnService_.IsNeedNotify(state, vpnState->vpnId_)) {
        return vpnService_.OnVpnConnStateChanged(state, vpnState);
    }
    return;
}

// LCOV_EXCL_START
void NetworkVpnService::VpnConnStateCb::SendConnStateChanged(const VpnConnectState &state, int32_t vpnType,
    const std::string &vpnId)
{
    NETMGR_EXT_LOG_I("SendConnStateChanged vpn connect state[%{public}d].", static_cast<uint32_t>(state));
    if (vpnService_.IsNeedNotify(state, vpnId)) {
        NETMGR_EXT_LOG_I("PublishVpnConnectionStateEvent vpn connect vpnType[%{public}d]", vpnType);
        return vpnService_.PublishVpnConnectionStateEvent(state, vpnType);
    }
    return;
}
// LCOV_EXCL_STOP

void NetworkVpnService::VpnConnStateCb::OnMultiVpnConnStateChanged(const VpnConnectState &state,
    const std::string &vpnId)
{
#ifdef SUPPORT_SYSVPN
    NETMGR_EXT_LOG_I("receive new multi vpn connect state[%{public}d].", static_cast<uint32_t>(state));
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    // LCOV_EXCL_START
    if (AccountSA::OsAccountManager::GetForegroundOsAccountLocalId(userId) != ERR_OK) {
        NETMGR_EXT_LOG_E("GetForegroundOsAccountLocalId error");
        return;
    }
    // LCOV_EXCL_STOP
    vpnService_.OnMultiVpnConnStateChanged(state, vpnId, userId);
#endif // SUPPORT_SYSVPN
}

void NetworkVpnService::OnVpnMultiUserSetUp()
{
    NETMGR_EXT_LOG_I("user multiple execute set up.");
    std::shared_lock<ffrt::shared_mutex> lock(vpnEventCallbacksMutex_);
    std::for_each(vpnEventCallbacks_.begin(), vpnEventCallbacks_.end(),
        [](const auto &callback) { callback->OnVpnMultiUserSetUp(); });
}

// LCOV_EXCL_START
int32_t NetworkVpnService::CheckIpcPermission(const std::string &strPermission)
{
    if (!NetManagerPermission::IsSystemCaller()) {
        NETMGR_EXT_LOG_E("is not system call");
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    if (!strPermission.empty() && !NetManagerPermission::CheckPermission(strPermission)) {
        NETMGR_EXT_LOG_E("Permission denied permission: %{public}s", strPermission.c_str());
        return NETMANAGER_ERR_PERMISSION_DENIED;
    }
    return NETMANAGER_SUCCESS;
}
// LCOV_EXCL_STOP

int32_t NetworkVpnService::Prepare(bool &isExistVpn, bool &isRun, std::string &pkg)
{
    std::string vpnBundleName = GetBundleName();
    // LCOV_EXCL_START
    if (!CheckSystemCall(vpnBundleName)) {
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    // LCOV_EXCL_STOP
    if (!CheckVpnPermission(vpnBundleName)) {
        NETMGR_EXT_LOG_E("check vpn permission failed");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    isRun = false;
    isExistVpn = false;
    if (vpnObj_ != nullptr) {
        isExistVpn = true;
        isRun = vpnObj_->IsVpnConnecting();
        pkg = vpnObj_->GetVpnPkg();
    }
    NETMGR_EXT_LOG_I("NetworkVpnService Prepare successfully");
    return NETMANAGER_EXT_SUCCESS;
}

// LCOV_EXCL_START
void NetworkVpnService::ConvertStringToConfig(sptr<VpnConfig> &vpnCfg, const cJSON* const doc)
{
    cJSON *dnsAddr = cJSON_GetObjectItem(doc, "dnsAddresses");
    if (dnsAddr != nullptr && cJSON_IsArray(dnsAddr)) {
        for (int32_t i = 0; i < cJSON_GetArraySize(dnsAddr); i++) {
            cJSON *item = cJSON_GetArrayItem(dnsAddr, i);
            if (cJSON_IsString(item)) {
                std::string mem = cJSON_GetStringValue(item);
                vpnCfg->dnsAddresses_.push_back(mem);
            }
        }
    }
    cJSON *sDomain = cJSON_GetObjectItem(doc, "searchDomains");
    if (sDomain != nullptr && cJSON_IsArray(sDomain)) {
        for (int32_t i = 0; i < cJSON_GetArraySize(sDomain); i++) {
            cJSON *item = cJSON_GetArrayItem(sDomain, i);
            if (cJSON_IsString(item)) {
                std::string mem = cJSON_GetStringValue(item);
                vpnCfg->searchDomains_.push_back(mem);
            }
        }
    }
    cJSON *acceptApp = cJSON_GetObjectItem(doc, "acceptedApplications");
    if (acceptApp != nullptr && cJSON_IsArray(acceptApp)) {
        for (int32_t i = 0; i < cJSON_GetArraySize(acceptApp); i++) {
            cJSON *item = cJSON_GetArrayItem(acceptApp, i);
            if (cJSON_IsString(item)) {
                std::string mem = cJSON_GetStringValue(item);
                NETMGR_EXT_LOG_D("acceptApp = %{public}s", mem.c_str());
                vpnCfg->acceptedApplications_.push_back(mem);
            }
        }
    }
    cJSON *refusedApp = cJSON_GetObjectItem(doc, "refusedApplications");
    if (refusedApp != nullptr && cJSON_IsArray(refusedApp)) {
        for (int32_t i = 0; i < cJSON_GetArraySize(refusedApp); i++) {
            cJSON *item = cJSON_GetArrayItem(refusedApp, i);
            if (cJSON_IsString(item)) {
                std::string mem = cJSON_GetStringValue(item);
                NETMGR_EXT_LOG_D("refusedApp = %{public}s", mem.c_str());
                vpnCfg->refusedApplications_.push_back(mem);
            }
        }
    }
}
// LCOV_EXCL_STOP

void NetworkVpnService::ConvertNetAddrToConfig(INetAddr& tmp, const cJSON* const mem)
{
    cJSON *type = cJSON_GetObjectItem(mem, "type");
    if (type != nullptr && cJSON_IsNumber(type)) {
        tmp.type_ = static_cast<int32_t>(cJSON_GetNumberValue(type));
        NETMGR_EXT_LOG_D("type = %{public}d", tmp.type_);
    }
    cJSON *family = cJSON_GetObjectItem(mem, "family");
    if (family != nullptr && cJSON_IsNumber(family)) {
        tmp.family_ = static_cast<int32_t>(cJSON_GetNumberValue(family));
        NETMGR_EXT_LOG_D("family = %{public}d", tmp.family_);
    }
    cJSON *prefixlen = cJSON_GetObjectItem(mem, "prefixlen");
    if (prefixlen != nullptr && cJSON_IsNumber(prefixlen)) {
        tmp.prefixlen_ = static_cast<int32_t>(cJSON_GetNumberValue(prefixlen));
        NETMGR_EXT_LOG_D("prefixlen = %{public}d", tmp.prefixlen_);
    }
    cJSON *address = cJSON_GetObjectItem(mem, "address");
    if (address != nullptr && cJSON_IsString(address)) {
        tmp.address_ = cJSON_GetStringValue(address);
    }
    cJSON *netMask = cJSON_GetObjectItem(mem, "netMask");
    if (netMask != nullptr && cJSON_IsString(netMask)) {
        tmp.netMask_ = cJSON_GetStringValue(netMask);
        NETMGR_EXT_LOG_D("netMask = %{public}s", tmp.netMask_.c_str());
    }
    cJSON *hostName = cJSON_GetObjectItem(mem, "hostName");
    if (hostName != nullptr && cJSON_IsString(hostName)) {
        tmp.hostName_ = cJSON_GetStringValue(hostName);
    }
    cJSON *port = cJSON_GetObjectItem(mem, "port");
    if (port != nullptr && cJSON_IsNumber(port)) {
        tmp.port_ = static_cast<int32_t>(cJSON_GetNumberValue(port));
        NETMGR_EXT_LOG_D("port = %{public}d", tmp.port_);
    }
}

// LCOV_EXCL_START
void NetworkVpnService::ConvertVecAddrToConfig(sptr<VpnConfig> &vpnCfg, const cJSON* const doc)
{
    cJSON *addresses = cJSON_GetObjectItem(doc, "addresses");
    if (addresses != nullptr && cJSON_IsArray(addresses)) {
        uint32_t itemSize = cJSON_GetArraySize(addresses);
        for (uint32_t i = 0; i < itemSize; i++) {
            cJSON *item = cJSON_GetArrayItem(addresses, i);
            if (cJSON_IsObject(item)) {
                INetAddr tmp;
                ConvertNetAddrToConfig(tmp, item);
                vpnCfg->addresses_.push_back(tmp);
            }
        }
    }
}
// LCOV_EXCL_STOP

void NetworkVpnService::ConvertRouteToConfig(Route& tmp, const cJSON* const mem)
{
    cJSON *iface = cJSON_GetObjectItem(mem, "iface");
    if (iface != nullptr && cJSON_IsString(iface)) {
        tmp.iface_ = cJSON_GetStringValue(iface);
        NETMGR_EXT_LOG_D("iface = %{public}s", tmp.iface_.c_str());
    }
    cJSON *rtnType = cJSON_GetObjectItem(mem, "rtnType");
    if (rtnType != nullptr && cJSON_IsNumber(rtnType)) {
        tmp.rtnType_ = cJSON_GetNumberValue(rtnType);
        NETMGR_EXT_LOG_D("rtnType = %{public}d", tmp.rtnType_);
    }
    cJSON *mtu = cJSON_GetObjectItem(mem, "mtu");
    if (mtu != nullptr && cJSON_IsNumber(mtu)) {
        tmp.mtu_ = cJSON_GetNumberValue(mtu);
        NETMGR_EXT_LOG_D("mtu = %{public}d", tmp.mtu_);
    }
    cJSON *isHost = cJSON_GetObjectItem(mem, "isHost");
    if (isHost != nullptr && cJSON_IsBool(isHost)) {
        tmp.isHost_ = cJSON_IsTrue(isHost) ? true : false;
        NETMGR_EXT_LOG_D("isHost = %{public}d", tmp.isHost_);
    }
    cJSON *hasGateway = cJSON_GetObjectItem(mem, "hasGateway");
    if (hasGateway != nullptr && cJSON_IsBool(hasGateway)) {
        tmp.hasGateway_ = cJSON_IsTrue(hasGateway) ? true : false;
        NETMGR_EXT_LOG_D("hasGateway_ = %{public}d", tmp.hasGateway_);
    }
    cJSON *isDefaultRoute = cJSON_GetObjectItem(mem, "isDefaultRoute");
    if (isDefaultRoute != nullptr && cJSON_IsBool(isDefaultRoute)) {
        tmp.isDefaultRoute_ = cJSON_IsTrue(isDefaultRoute) ? true : false;
        NETMGR_EXT_LOG_D("isDefaultRoute_ = %{public}d", tmp.isDefaultRoute_);
    }
    cJSON *destination = cJSON_GetObjectItem(mem, "destination");
    if (destination != nullptr && cJSON_IsObject(destination)) {
        INetAddr tmpINet;
        ConvertNetAddrToConfig(tmpINet, destination);
        tmp.destination_ = tmpINet;
    }
    cJSON *gateway = cJSON_GetObjectItem(mem, "gateway");
    if (gateway != nullptr && cJSON_IsObject(gateway)) {
        INetAddr tmpINet;
        ConvertNetAddrToConfig(tmpINet, gateway);
        tmp.gateway_ = tmpINet;
    }
}

void NetworkVpnService::ConvertVecRouteToConfig(sptr<VpnConfig> &vpnCfg, const cJSON* const doc)
{
    cJSON *routes = cJSON_GetObjectItem(doc, "routes");
    if (routes != nullptr && cJSON_IsArray(routes)) {
        uint32_t itemSize = cJSON_GetArraySize(routes);
        for (uint32_t i = 0; i < itemSize; i++) {
            cJSON *item = cJSON_GetArrayItem(routes, i);
            if (cJSON_IsObject(item)) {
                Route tmp;
                ConvertRouteToConfig(tmp, item);
                vpnCfg->routes_.push_back(tmp);
            }
        }
    }
}

void NetworkVpnService::ParseJsonToConfig(sptr<VpnConfig> &vpnCfg, const std::string& jsonString)
{
    cJSON *doc = cJSON_Parse(jsonString.c_str());
    if (doc == nullptr) {
        NETMGR_EXT_LOG_E("jsonString parse failed!");
        return;
    }
    cJSON *mtu = cJSON_GetObjectItem(doc, "mtu");
    if (mtu != nullptr && cJSON_IsNumber(mtu)) {
        vpnCfg->mtu_ = cJSON_GetNumberValue(mtu);
        NETMGR_EXT_LOG_D("mtu = %{public}d", vpnCfg->mtu_);
    }
    cJSON *isAcceptIPv4 = cJSON_GetObjectItem(doc, "isAcceptIPv4");
    if (isAcceptIPv4 != nullptr && cJSON_IsBool(isAcceptIPv4)) {
        vpnCfg->isAcceptIPv4_ = cJSON_IsTrue(isAcceptIPv4);
        NETMGR_EXT_LOG_D("isAcceptIPv4 = %{public}d", vpnCfg->isAcceptIPv4_);
    }
    cJSON *isAcceptIPv6 = cJSON_GetObjectItem(doc, "isAcceptIPv6");
    if (isAcceptIPv6 != nullptr && cJSON_IsBool(isAcceptIPv6)) {
        vpnCfg->isAcceptIPv6_ = cJSON_IsTrue(isAcceptIPv6);
        NETMGR_EXT_LOG_D("isAcceptIPv6 = %{public}d", vpnCfg->isAcceptIPv6_);
    }
    cJSON *isLegacy = cJSON_GetObjectItem(doc, "isLegacy");
    if (isLegacy != nullptr && cJSON_IsBool(isLegacy)) {
        vpnCfg->isLegacy_ = cJSON_IsTrue(isLegacy);
        NETMGR_EXT_LOG_D("isLegacy = %{public}d", vpnCfg->isLegacy_);
    }
    cJSON *isMetered = cJSON_GetObjectItem(doc, "isMetered");
    if (isMetered != nullptr && cJSON_IsBool(isMetered)) {
        vpnCfg->isMetered_ = cJSON_IsTrue(isMetered);
        NETMGR_EXT_LOG_D("isMetered = %{public}d", vpnCfg->isMetered_);
    }
    cJSON *isBlocking = cJSON_GetObjectItem(doc, "isBlocking");
    if (isBlocking != nullptr && cJSON_IsBool(isBlocking)) {
        vpnCfg->isBlocking_ = cJSON_IsTrue(isBlocking);
        NETMGR_EXT_LOG_D("isBlocking = %{public}d", vpnCfg->isBlocking_);
    }
    cJSON *isLocalNetworkRouted = cJSON_GetObjectItem(doc, "isLocalNetworkRouted");
    vpnCfg->isLocalNetworkRouted_ = cJSON_IsTrue(isLocalNetworkRouted);

    ConvertStringToConfig(vpnCfg, doc);

    ConvertVecAddrToConfig(vpnCfg, doc);

    ConvertVecRouteToConfig(vpnCfg, doc);

    cJSON_Delete(doc);
}

void NetworkVpnService::RecoverVpnConfig()
{
    sptr<VpnConfig> vpnCfg = new VpnConfig();
    std::ifstream ifs(VPN_CONFIG_FILE);
    // LCOV_EXCL_START
    if (!ifs) {
        NETMGR_EXT_LOG_D("file don't exist, don't need recover");
        return;
    }
    std::string jsonString;
    std::getline(ifs, jsonString);
    ParseJsonToConfig(vpnCfg, jsonString);
    VpnConfigRawData rawdata;
    if (!rawdata.SerializeFromVpnConfig(*vpnCfg)) {
        NETMGR_EXT_LOG_I("SetUpVpn SerializeFromVpnConfig fail");
        return;
    }
    // LCOV_EXCL_STOP
    SetUpVpnInternal(rawdata, false, false, nullptr);
}

void NetworkVpnService::ConvertNetAddrToJson(const INetAddr& netAddr, cJSON* jInetAddr)
{
    cJSON_AddItemToObject(jInetAddr, "type", cJSON_CreateNumber(netAddr.type_));
    cJSON_AddItemToObject(jInetAddr, "family", cJSON_CreateNumber(netAddr.family_));
    cJSON_AddItemToObject(jInetAddr, "prefixlen", cJSON_CreateNumber(netAddr.prefixlen_));
    cJSON_AddItemToObject(jInetAddr, "address", cJSON_CreateString(netAddr.address_.c_str()));
    cJSON_AddItemToObject(jInetAddr, "netMask", cJSON_CreateString(netAddr.netMask_.c_str()));
    cJSON_AddItemToObject(jInetAddr, "hostName", cJSON_CreateString(netAddr.hostName_.c_str()));
    cJSON_AddItemToObject(jInetAddr, "port", cJSON_CreateNumber(netAddr.port_));
}

void NetworkVpnService::ConvertVecRouteToJson(const std::vector<Route>& routes, cJSON* jVecRoutes)
{
    for (const auto& mem : routes) {
        cJSON *jRoute = cJSON_CreateObject();
        cJSON_AddItemToObject(jRoute, "iface", cJSON_CreateString(mem.iface_.c_str()));
        cJSON *jDestination = cJSON_CreateObject();
        ConvertNetAddrToJson(mem.destination_, jDestination);
        cJSON_AddItemToObject(jRoute, "destination", jDestination);
        cJSON *jGateway = cJSON_CreateObject();
        ConvertNetAddrToJson(mem.gateway_, jGateway);
        cJSON_AddItemToObject(jRoute, "gateway", jGateway);
        cJSON_AddItemToObject(jRoute, "rtnType", cJSON_CreateNumber(mem.rtnType_));
        cJSON_AddItemToObject(jRoute, "mtu", cJSON_CreateNumber(mem.mtu_));
        cJSON_AddItemToObject(jRoute, "isHost", cJSON_CreateBool(mem.isHost_));
        cJSON_AddItemToObject(jRoute, "hasGateway", cJSON_CreateBool(mem.hasGateway_));
        cJSON_AddItemToObject(jRoute, "isDefaultRoute", cJSON_CreateBool(mem.isDefaultRoute_));
        cJSON_AddItemToArray(jVecRoutes, jRoute);
    }
}

void NetworkVpnService::ParseConfigToJson(const sptr<VpnConfig> &vpnCfg, std::string& jsonString)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *jVecAddrs = cJSON_CreateArray();
    for (const auto& mem : vpnCfg->addresses_) {
        cJSON *jInetAddr = cJSON_CreateObject();
        ConvertNetAddrToJson(mem, jInetAddr);
        cJSON_AddItemToArray(jVecAddrs, jInetAddr);
    }
    cJSON_AddItemToObject(root, "addresses", jVecAddrs);

    cJSON *jVecRoutes = cJSON_CreateArray();
    ConvertVecRouteToJson(vpnCfg->routes_, jVecRoutes);
    cJSON_AddItemToObject(root, "routes", jVecRoutes);

    cJSON_AddItemToObject(root, "mtu", cJSON_CreateNumber(vpnCfg->mtu_));
    cJSON_AddItemToObject(root, "isAcceptIPv4", cJSON_CreateBool(vpnCfg->isAcceptIPv4_));
    cJSON_AddItemToObject(root, "isAcceptIPv6", cJSON_CreateBool(vpnCfg->isAcceptIPv6_));
    cJSON_AddItemToObject(root, "isLegacy", cJSON_CreateBool(vpnCfg->isLegacy_));
    cJSON_AddItemToObject(root, "isMetered", cJSON_CreateBool(vpnCfg->isMetered_));
    cJSON_AddItemToObject(root, "isBlocking", cJSON_CreateBool(vpnCfg->isBlocking_));
    cJSON_AddItemToObject(root, "isLocalNetworkRouted", cJSON_CreateBool(vpnCfg->isLocalNetworkRouted_));

    cJSON *jVecDnsAddrs = cJSON_CreateArray();
    for (const auto& mem : vpnCfg->dnsAddresses_) {
        cJSON_AddItemToArray(jVecDnsAddrs, cJSON_CreateString(mem.c_str()));
    }
    cJSON_AddItemToObject(root, "dnsAddresses", jVecDnsAddrs);

    cJSON *jVecDomains = cJSON_CreateArray();
    for (const auto& mem : vpnCfg->searchDomains_) {
        cJSON_AddItemToArray(jVecDomains, cJSON_CreateString(mem.c_str()));
    }
    cJSON_AddItemToObject(root, "searchDomains", jVecDomains);

    cJSON *jVecAcceptApp = cJSON_CreateArray();
    for (const auto& mem : vpnCfg->acceptedApplications_) {
        cJSON_AddItemToArray(jVecAcceptApp, cJSON_CreateString(mem.c_str()));
    }
    cJSON_AddItemToObject(root, "acceptedApplications", jVecAcceptApp);

    cJSON *jVecRefuseApp = cJSON_CreateArray();
    for (const auto& mem : vpnCfg->refusedApplications_) {
        cJSON_AddItemToArray(jVecRefuseApp, cJSON_CreateString(mem.c_str()));
    }
    cJSON_AddItemToObject(root, "refusedApplications", jVecRefuseApp);
    char *str = cJSON_Print(root);
    // LCOV_EXCL_START
    if (str == nullptr) {
        cJSON_Delete(root);
        return;
    }
    // LCOV_EXCL_STOP
    jsonString = str;
    cJSON_Delete(root);
    cJSON_free(str);
}

// LCOV_EXCL_START
void NetworkVpnService::SaveVpnConfig(const sptr<VpnConfig> &vpnCfg)
{
    std::string jsonString;
    ParseConfigToJson(vpnCfg, jsonString);
    std::ofstream ofs(VPN_CONFIG_FILE);
    ofs << jsonString;
}
// LCOV_EXCL_STOP

bool NetworkVpnService::CheckSystemCall(const std::string &bundleName)
{
    // LCOV_EXCL_START
    if (!NetManagerPermission::IsSystemCaller()) {
        return CheckVpnExtPermission(bundleName);
    }
    // LCOV_EXCL_STOP
    return true;
}

bool NetworkVpnService::CheckVpnPermission(const std::string &bundleName)
{
    if (!NetManagerPermission::CheckPermission(Permission::MANAGE_VPN)) {
        return CheckVpnExtPermission(bundleName);
    }
    return true;
}

bool NetworkVpnService::IsDistributedModemSharingVpn()
{
#ifdef SUPPORT_SYSVPN
    return (vpnObjMap_.find(DCPC_SAHRING_VPN_ID) != vpnObjMap_.end());
#else
    return false;
#endif
}

int32_t NetworkVpnService::IsSetUpReady(const std::string &vpnId, std::string &vpnBundleName,
    int32_t &userId, std::vector<int32_t> &activeUserIds)
{
    if (OHOS::system::GetBoolParameter(EDM_VPN_DISABLE_PARAM, false)) {
        NETMGR_EXT_LOG_E("persist.edm.vpn_disable disallowed setting up vpn");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    vpnBundleName = GetBundleName();
    if (!CheckSystemCall(vpnBundleName)) {
        NETMGR_EXT_LOG_W("forbid setup, CheckSystemCall");
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    if (!CheckVpnPermission(vpnBundleName)) {
        NETMGR_EXT_LOG_W("forbid setup, CheckVpnPermission");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_W("forbid setup, CheckCurrentAccountType");
        return ret;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
#ifdef SUPPORT_SYSVPN
    if ((vpnId.empty() && vpnObj_ != nullptr) || (vpnObjMap_.find(vpnId) != vpnObjMap_.end())) {
        NETMGR_EXT_LOG_W("forbit setup, vpn exist already:%{public}s", vpnId.c_str());
        return NETWORKVPN_ERROR_VPN_EXIST;
    }
    if (vpnId.empty() && IsDistributedModemSharingVpn()) {
        NETMGR_EXT_LOG_W("forbit setup, distributed modem is sharing vpn.");
        return NETWORKVPN_ERROR_VPN_EXIST;
    }
    if (vpnObj_ != nullptr && vpnObj_->multiVpnInfo_ != nullptr && !vpnObj_->multiVpnInfo_->isVpnExtCall
        && vpnObj_->multiVpnInfo_->vpnConnectState != VpnConnectState::VPN_DISCONNECTED) {
        NETMGR_EXT_LOG_W("forbit setup, exist system vpn");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
#else
    if (vpnObj_ != nullptr) {
        NETMGR_EXT_LOG_W("%{public}s", (vpnObj_->GetUserId() == userId ?
            "vpn exist already, please execute destory first" : "vpn using by other user"));
        return NETWORKVPN_ERROR_VPN_EXIST;
    }
#endif // SUPPORT_SYSVPN
    return NETMANAGER_EXT_SUCCESS;
}

bool NetworkVpnService::CheckVpnExtPermission(const std::string &bundleName)
{
    int32_t uid = IPCSkeleton::GetCallingUid();
    return CheckVpnExtPermission(uid, bundleName);
}

#ifdef SUPPORT_SYSVPN
bool NetworkVpnService::CheckVpnHasLocalAddr(const std::shared_ptr<NetVpnImpl> &vpnObj)
{
    if (vpnObj == nullptr) {
        return false;
    }
    if (vpnObj->IsSystemVpn()) {
        sptr<SysVpnConfig> sysConfig = vpnObj->GetSysVpnConfig();
        return sysConfig != nullptr && !sysConfig->localAddresses_.empty();
    }
    return vpnObj->GetVpnConfig() != nullptr &&
           vpnObj->GetVpnConfig()->addresses_.size() > VPN_LOCAL_IP_INDEX;
}

bool NetworkVpnService::CheckMultiVpnAddrMatched(const std::shared_ptr<NetVpnImpl> &vpnObj,
    const std::string &addr)
{
    if (vpnObj == nullptr || vpnObj->GetVpnConfig() == nullptr) {
        return false;
    }
    if (vpnObj->IsSystemVpn()) {
        sptr<SysVpnConfig> sysConfig = vpnObj->GetSysVpnConfig();
        return sysConfig != nullptr && !sysConfig->localAddresses_.empty() &&
               sysConfig->localAddresses_.back().address_ == addr;
    }
    return vpnObj->GetVpnConfig()->addresses_.size() > VPN_LOCAL_IP_INDEX &&
           vpnObj->GetVpnConfig()->addresses_[VPN_LOCAL_IP_INDEX].address_ == addr;
}
#endif

bool NetworkVpnService::CheckVpnExtPermission(int32_t uid, const std::string &bundleName)
{
    int32_t ret = NETMANAGER_EXT_SUCCESS;
    std::string vpnExtMode;
    std::string key = bundleName;
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;

#ifdef SUPPORT_SYSVPN
    if (AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId) != ERR_OK) {
        NETMGR_EXT_LOG_E("CheckSystemCall GetOsAccountLocalIdFromUid error, uid: %{public}d.", uid);
        return false;
    }
    key = bundleName + "_" + std::to_string(userId);
#endif // SUPPORT_SYSVPN

    // 尝试从缓存读取
    {
        std::shared_lock<ffrt::shared_mutex> lock(vpnExtPermissionCacheMutex_);
        auto it = vpnExtPermissionCache_.find(key);
        if (it != vpnExtPermissionCache_.end()) {
            NETMGR_EXT_LOG_D("CheckVpnExtPermission cache hit, key = [%{public}s], result = [%{public}d]",
                key.c_str(), it->second);
            return it->second;
        }
    }

    // 缓存未命中，从数据库读取（新方式）
#ifdef SUPPORT_SYSVPN
    ret = NetDataShareHelperUtilsIface::Query(VPNEXT_MODE_URI, key, vpnExtMode);
    NETMGR_EXT_LOG_D("ret = [%{public}d], bundleName = [%{public}s] userId = [%{public}d]", ret, bundleName.c_str(),
        userId);
    if (ret == NETMANAGER_EXT_SUCCESS && vpnExtMode == "1") {
        std::unique_lock<ffrt::shared_mutex> lock(vpnExtPermissionCacheMutex_);
        vpnExtPermissionCache_[key] = true;
        return true;
    }
    // 新方式失败，使用旧方式
    key = bundleName;
#endif // SUPPORT_SYSVPN

    // 旧方式或非SUPPORT_SYSVPN从数据库读取
    ret = NetDataShareHelperUtilsIface::Query(VPNEXT_MODE_URI, key, vpnExtMode);
    if (ret != NETMANAGER_EXT_SUCCESS || vpnExtMode != "1") {
        NETMGR_EXT_LOG_E("query datebase fail.");
        return false;
    }
    std::unique_lock<ffrt::shared_mutex> lock(vpnExtPermissionCacheMutex_);
    vpnExtPermissionCache_[key] = true;
    return true;
}

void NetworkVpnService::HandleVpnHapObserverRegistration(const std::string& bundleName)
{
    if (!bundleName.empty()) {
        std::vector<std::string> list = {bundleName, bundleName + VPN_EXTENSION_LABEL};
        sptr<VpnHapObserver> vpnHapObserver = new VpnHapObserver(*this, bundleName, IPCSkeleton::GetCallingUid());
        Singleton<AppExecFwk::AppMgrClient>::GetInstance().RegisterApplicationStateObserver(vpnHapObserver, list);
    }
}

int32_t NetworkVpnService::ProcessVpnConfig(const VpnConfigRawData& configData, std::string& vpnBundleName,
    int32_t& userId, std::vector<int32_t>& activeUserIds, VpnConfig& config)
{
    if (!configData.ToVpnConfig(config)) {
        NETMGR_EXT_LOG_E("ProcessVpnConfig ToVpnConfig failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    int32_t ret = IsSetUpReady(config.vpnId_, vpnBundleName, userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_W("ProcessVpnConfig failed, not ready");
        return ret;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int64_t NetworkVpnService::GetCurTimestamp()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
 
VpnTrace NetworkVpnService::CreateVpnTrace(std::string &bundleName,
    uint8_t operatorType, int32_t errorCode, VpnConfig vpnConfig)
{
    VpnTrace vpnTrace;
    vpnTrace.timestamp = GetCurTimestamp();
    vpnTrace.vpnConfig = vpnConfig;
    vpnTrace.bundleName = bundleName.empty() ? UNKNOWN_VPN_NAME : bundleName;
    vpnTrace.operatorType = operatorType;
    vpnTrace.errorCode = errorCode;
    return vpnTrace;
}

// LCOV_EXCL_START
int32_t NetworkVpnService::SetUpVpn(const VpnConfigRawData& configData, bool isVpnExtCall, bool isInternalChannel,
    int &tunFd)
{
    tunFd = INVALID_TUN_FD;
    return SetUpVpnInternal(configData, isVpnExtCall, isInternalChannel, &tunFd);
}

std::shared_ptr<NetVpnImpl> NetworkVpnService::GetUpdateVpnTarget(const VpnConfig &config)
{
#ifdef SUPPORT_SYSVPN
    if (!config.vpnId_.empty()) {
        auto iter = vpnObjMap_.find(config.vpnId_);
        return iter == vpnObjMap_.end() ? nullptr : iter->second;
    }
    return vpnObj_;
#else
    return config.vpnId_.empty() ? vpnObj_ : nullptr;
#endif // SUPPORT_SYSVPN
}

int32_t NetworkVpnService::ValidateUpdateVpnTarget(const std::shared_ptr<NetVpnImpl> &target)
{
    if (target == nullptr || !target->IsVpnConnecting()) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig target VPN does not exist or is disconnected");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    if (!target->IsConfigUpdateSupported()) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig target is not a TUN VPN");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    if (!target->IsVpnExtCall() || target->GetCallingUid() != IPCSkeleton::GetCallingUid() ||
        target->GetCallingPid() != IPCSkeleton::GetCallingPid()) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig caller is not VPN creator");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::UpdateVpnConfig(const VpnConfigRawData &configData, uint32_t updateMask)
{
    VpnConfig config;
    if (!configData.ToVpnConfig(config) || (updateMask & ~VPN_CONFIG_UPDATE_ALL) != 0) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig config data or update mask is invalid");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    std::string vpnBundleName = GetBundleName();
    if (!CheckSystemCall(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL;
    }
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (OHOS::system::GetBoolParameter("persist.edm.vpn_disable", false)) {
        NETMGR_EXT_LOG_E("persist.edm.vpn_disable disallowed updating vpn");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }

    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    auto target = GetUpdateVpnTarget(config);
    int32_t ret = ValidateUpdateVpnTarget(target);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        return ret;
    }
    auto currentConfig = target->GetVpnConfig();
    if (currentConfig == nullptr) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig current configuration is null");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    auto effectiveConfig = sptr<VpnConfig>::MakeSptr(*currentConfig);
    if (effectiveConfig == nullptr) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    MergeVpnConfigForUpdate(*effectiveConfig, config, updateMask);
    return target->UpdateVpnConfig(effectiveConfig);
}

int32_t NetworkVpnService::SetUpVpnInternal(const VpnConfigRawData& configData, bool isVpnExtCall,
    bool isInternalChannel, int *tunFd)
{
    NETMGR_EXT_LOG_I("SetUpVpn in");
    std::string vpnBundleName;
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    VpnConfig config;
    std::vector<VpnTrace> vpnTraceList;
    int32_t ret = ProcessVpnConfig(configData, vpnBundleName, userId, activeUserIds, config);
    vpnTraceList.push_back(
        CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_START, VPN_CONNECT_CODE_SUCCESS, config));
    if (ret != NETMANAGER_EXT_SUCCESS) {
        vpnTraceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_ABNORMAL, ret, config));
        ReportVpnTrace(vpnTraceList);
        return ret;
    }
    std::shared_ptr<NetVpnImpl> vpnObj = std::make_shared<ExtendedVpnCtl>(
        sptr<VpnConfig>::MakeSptr(config), "", userId, activeUserIds);
    if (vpnObj == nullptr || vpnObj->RegisterConnectStateChangedCb(vpnConnCallback_) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("SetUpVpn register internal callback fail.");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    vpnObj->SetVpnExtCall(isVpnExtCall);
#ifdef SUPPORT_SYSVPN
    int32_t vpnType = 0;
    if (isInternalChannel) {
        vpnType = VpnType::INTERNAL_CHANNEL;
    }
    if (!config.vpnId_.empty() &&
        InitMultiVpnInfo(config.vpnId_, vpnType, vpnBundleName, userId, vpnObj) != NETMANAGER_EXT_SUCCESS) {
        vpnTraceList.push_back(
            CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_ABNORMAL, VPN_CONNECT_CODE_INIT_MULTI_ERROR, config));
        ReportVpnTrace(vpnTraceList);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (vpnObj->multiVpnInfo_ != nullptr) {
        vpnObj->multiVpnInfo_->isVpnExtCall = isVpnExtCall;
    }
#endif // SUPPORT_SYSVPN
    ret = vpnObj->SetUp(isInternalChannel);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        vpnTraceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_ABNORMAL, ret, config));
        ReportVpnTrace(vpnTraceList);
        NETMGR_EXT_LOG_E("SetUp failed");
        return ret;
    }
    if (tunFd != nullptr) {
        int32_t fd = FetchVpnInterfaceFd(config.vpnId_, vpnObj->GetInterfaceName());
        if (fd < 0) {
            vpnTraceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_ABNORMAL,
                NETMANAGER_EXT_ERR_INTERNAL, config));
            ReportVpnTrace(vpnTraceList);
            NETMGR_EXT_LOG_E("SetUpVpn fetch vpn interface fd failed");
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
        int32_t ipcFd = INVALID_TUN_FD;
        // dup 仅在进程 fd 耗尽（EMFILE）时失败，无法在用例中经 SetUpVpn 注入；
        // 所有权拆分与失败路径由 HoldVpnInterfaceFdOwnership/DupFail 用例直接覆盖
        // LCOV_EXCL_START
        if (HoldVpnInterfaceFd(config.vpnId_, fd, ipcFd) != NETMANAGER_EXT_SUCCESS) {
            vpnTraceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_ABNORMAL,
                NETMANAGER_EXT_ERR_INTERNAL, config));
            ReportVpnTrace(vpnTraceList);
            NETMGR_EXT_LOG_E("SetUpVpn hold vpn interface fd failed");
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
        // LCOV_EXCL_STOP
        *tunFd = ipcFd;
    }
    vpnTraceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_SETUP_VPN_SUCCESS,
        VPN_CONNECT_CODE_SUCCESS, config));
    ReportVpnTrace(vpnTraceList);
    SetUpVpnExt(vpnBundleName, vpnObj, config);
    return ret;
}
// LCOV_EXCL_STOP

// LCOV_EXCL_START
void NetworkVpnService::SetUpVpnExt(std::string &vpnBundleName,
    std::shared_ptr<NetVpnImpl> &vpnObj, VpnConfig &config)
{
    vpnObj->SetCallingUid(IPCSkeleton::GetCallingUid());
    vpnObj->SetCallingPid(IPCSkeleton::GetCallingPid());
    NETMGR_EXT_LOG_I("SetUpVpnExt creator uid: %{public}d, pid: %{public}d, vpnId: %{public}s",
        vpnObj->GetCallingUid(), vpnObj->GetCallingPid(), config.vpnId_.c_str());
    HandleVpnHapObserverRegistration(vpnBundleName);
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
#ifdef SUPPORT_SYSVPN
    if (!config.vpnId_.empty()) {
        MultiVpnHelper::GetInstance().AddMultiVpnInfo(vpnObj->multiVpnInfo_);
        vpnObjMap_.insert({config.vpnId_, vpnObj});
        connectingObj_ = vpnObj;
        return;
    }
#endif // SUPPORT_SYSVPN
    hasOpenedVpnUid_ = IPCSkeleton::GetCallingUid();
    currSetUpVpnPid_ = IPCSkeleton::GetCallingPid();
    std::lock_guard<std::mutex> autoLock(vpnNameMutex_);
    currentVpnBundleName_ = vpnBundleName;
    vpnObj_ = vpnObj;
}
// LCOV_EXCL_STOP

int32_t NetworkVpnService::FetchVpnInterfaceFd(const std::string &vpnId, const std::string &ifName)
{
    VpnFdChannel vpnFdChannel;
#ifdef SUPPORT_SYSVPN
    vpnFdChannel.SetSupportMultiVpn(!vpnId.empty());
    return vpnFdChannel.GetVpnInterfaceFd(ifName);
#else
    (void)vpnId;
    (void)ifName;
    return vpnFdChannel.GetVpnInterfaceFd();
#endif // SUPPORT_SYSVPN
}

void NetworkVpnService::StoreHeldVpnFd(const std::string &vpnId, int32_t fd)
{
    std::lock_guard<std::mutex> lock(heldVpnFdMutex_);
    auto it = heldVpnFdMap_.find(vpnId);
    if (it != heldVpnFdMap_.end()) {
        if (it->second >= 0) {
            close(it->second);
        }
        heldVpnFdMap_.erase(it);
    }
    heldVpnFdMap_[vpnId] = fd;
}

void NetworkVpnService::CloseHeldVpnFd(const std::string &vpnId)
{
    std::lock_guard<std::mutex> lock(heldVpnFdMutex_);
    auto it = heldVpnFdMap_.find(vpnId);
    if (it == heldVpnFdMap_.end()) {
        return;
    }
    if (it->second >= 0) {
        close(it->second);
    }
    heldVpnFdMap_.erase(it);
}

int32_t NetworkVpnService::HoldVpnInterfaceFd(const std::string &vpnId, int32_t fd, int32_t &ipcFd)
{
    ipcFd = INVALID_TUN_FD;
    if (fd < 0) {
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    // The IPC stub closes the out fd after writing it to the reply parcel (WriteFileDescriptor
    // dups the fd and does not transfer ownership), so the fd handed to IPC must not be the one
    // kept in heldVpnFdMap_. Store an independent dup, otherwise the held entry goes stale and
    // CloseHeldVpnFd may close an fd number reused by others.
    int32_t heldFd = dup(fd);
    if (heldFd < 0) {
        NETMGR_EXT_LOG_E("dup vpn interface fd failed, errno: %{public}d", errno);
        close(fd);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    StoreHeldVpnFd(vpnId, heldFd);
    ipcFd = fd;
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnService::CloseHeldVpnFdOfVpn(const std::shared_ptr<NetVpnImpl> &vpnObj)
{
    std::string vpnId;
    if (vpnObj != nullptr && vpnObj->GetVpnConfig() != nullptr) {
        vpnId = vpnObj->GetVpnConfig()->vpnId_;
    }
    CloseHeldVpnFd(vpnId);
}

int32_t NetworkVpnService::Protect(bool isVpnExtCall)
{
    /*
     * Only permission verification is performed and
     * the protected socket implements fwmark_service in the netsys process.
     */
    std::string vpnBundleName = GetBundleName();
    if (!CheckSystemCall(vpnBundleName)) {
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    NETMGR_EXT_LOG_I("Protect vpn tunnel successfully.");
    return NETMANAGER_EXT_SUCCESS;
}
 
std::string NetworkVpnService::SerializeAddresses(const std::vector<INetAddr>& vec)
{
    std::stringstream ss;
    ss << "\"";
    for (size_t i = 0; i < vec.size(); ++i) {
        ss << CommonUtils::ToAnonymousIp(vec[i].address_);
        if (i + 1 < vec.size()) ss << ",";
    }
    ss << "\"";
    return ss.str();
}
 
std::string NetworkVpnService::SerializeRoutes(const std::vector<Route>& vec)
{
    std::stringstream ss;
    ss << "\"";
    for (size_t i = 0; i < vec.size(); ++i) {
        ss << CommonUtils::ToAnonymousIp(vec[i].destination_.address_);
        if (i + 1 < vec.size()) ss << ",";
    }
    ss << "\"";
    return ss.str();
}
 
std::string NetworkVpnService::SerializeVpnConfig(const VpnConfig& config)
{
    std::stringstream ss;
    auto bool_str = [](bool val) { return val ? "1" : "0"; };
 
    ss << "{";
    ss << "\"vpnId\":\"" << config.vpnId_ << "\",";
    ss << "\"addresses\":" << SerializeAddresses(config.addresses_) << ",";
    ss << "\"routes\":" << SerializeRoutes(config.routes_) << ",";
    ss << "\"mtu\":" << config.mtu_ << ",";
    ss << "\"isAcceptIPv4\":" << bool_str(config.isAcceptIPv4_) << ",";
    ss << "\"isAcceptIPv6\":" << bool_str(config.isAcceptIPv6_) << ",";
    ss << "\"isLegacy\":" << bool_str(config.isLegacy_) << ",";
    ss << "\"isMetered\":" << bool_str(config.isMetered_) << ",";
    ss << "\"isBlocking\":" << bool_str(config.isBlocking_) << ",";
    ss << "\"isLocalNetworkRouted\":" << bool_str(config.isLocalNetworkRouted_) << ",";
    ss << "\"dnsAddresses\":" << CommonUtils::SerializeStringVector(config.dnsAddresses_) << ",";
    ss << "\"searchDomains\":" << CommonUtils::SerializeStringVector(config.searchDomains_) << ",";
    ss << "\"acceptedApplications\":" << CommonUtils::SerializeStringVector(config.acceptedApplications_) << ",";
    ss << "\"refusedApplications\":" << CommonUtils::SerializeStringVector(config.refusedApplications_);
    ss << "}";
    return ss.str();
}
 
std::string NetworkVpnService::ConvertVpnTracesToJsonString(const std::vector<VpnTrace>& traces)
{
    std::stringstream ss;
    ss << "{\"" << PARAM_VPN_TRACE_KEY << "\":";
    ss << "[";
    for (size_t i = 0; i < traces.size(); ++i) {
        const auto& t = traces[i];
        ss << "{";
        ss << "\"bundleName\":\"" << t.bundleName << "\",";
        ss << "\"operatorType\":" << static_cast<int>(t.operatorType) << ",";
        ss << "\"timestamp\":" << t.timestamp << ",";
        ss << "\"errorCode\":" << t.errorCode << ",";
        ss << "\"vpnConfig\":" << SerializeVpnConfig(t.vpnConfig);
        ss << "}";
        if (i + 1 < traces.size()) {
            ss << ",";
        }
    }
    ss << "]}";
    return ss.str();
}
 
void NetworkVpnService::ReportVpnTrace(std::vector<VpnTrace> &traceList)
{
    std::string traceStr = ConvertVpnTracesToJsonString(traceList);
    OHOS::AAFwk::Want want;
    want.SetAction(CUSTOM_EVENT_VPN_CONNECT_TRACE);
    want.SetParam(PARAM_VPN_TRACE, traceStr);
    PublishVpnTraceEvent(want);
}

int32_t NetworkVpnService::DestroyVpn(bool isVpnExtCall)
{
    int32_t ret = DestroyVpnInternal();
    if (ret == NETMANAGER_EXT_SUCCESS) {
        StopIdleKeepaliveVpnExtensions();
    }
    return ret;
}

int32_t NetworkVpnService::DestroyVpnInternal()
{
    NETMGR_EXT_LOG_I("DestroyVpn in");
    std::string vpnBundleName = GetBundleName();
    std::vector<VpnTrace> traceList;
    traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_START, VPN_CONNECT_CODE_SUCCESS));
    // LCOV_EXCL_START
    if (!CheckSystemCall(vpnBundleName)) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            VPN_CONNECT_CODE_SYSTEMCALL_DENIED));
        ReportVpnTrace(traceList);
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    // LCOV_EXCL_STOP
    if (!CheckVpnPermission(vpnBundleName)) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            VPN_CONNECT_CODE_PERMISSION_DENIED));
        ReportVpnTrace(traceList);
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (!NetManagerPermission::CheckPermission(PERMISSION_MANAGE_EDM_POLICY)) {
        if (hasOpenedVpnUid_ != IPCSkeleton::GetCallingUid()) {
#ifdef SUPPORT_SYSVPN
            std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
            int32_t ret = DestroyMultiVpn(IPCSkeleton::GetCallingUid());
            // LCOV_EXCL_START
            if (ret != NETMANAGER_EXT_SUCCESS) {
                traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
                    VPN_CONNECT_CODE_DESTORY_MULTI_ERROR));
                ReportVpnTrace(traceList);
            }
            // LCOV_EXCL_STOP
            return ret;
#endif // SUPPORT_SYSVPN
            NETMGR_EXT_LOG_E("not same vpn, can't destroy");
            traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
                VPN_CONNECT_CODE_NOT_SAME_ERROR));
            ReportVpnTrace(traceList);
            return NETMANAGER_EXT_ERR_OPERATION_FAILED;
        }
    }

    int32_t ret = DestroyVpnExt();
    if (NETMANAGER_EXT_SUCCESS != ret) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            ret));
        ReportVpnTrace(traceList);
        return ret;
    }
    traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_SUCCESS,
        VPN_CONNECT_CODE_SUCCESS));
    ReportVpnTrace(traceList);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::DestroyVpnExt()
{
    CloseHeldVpnFd("");
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    // LCOV_EXCL_START
    if (NETMANAGER_EXT_SUCCESS != ret) {
        return ret;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    // LCOV_EXCL_START
    if ((vpnObj_ != nullptr) && (vpnObj_->Destroy() != NETMANAGER_EXT_SUCCESS)) {
        NETMGR_EXT_LOG_E("destroy vpn is failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    vpnObj_ = nullptr;
    // remove vpn config
    remove(VPN_CONFIG_FILE);

    NETMGR_EXT_LOG_I("Destroy vpn successfully.");
    currSetUpVpnPid_ = 0;
    return NETMANAGER_EXT_SUCCESS;
}

#ifdef SUPPORT_SYSVPN
int32_t NetworkVpnService::InitMultiVpnInfo(const std::string &vpnId, int32_t vpnType,
    std::string &vpnBundleName, int32_t userId, std::shared_ptr<NetVpnImpl> &vpnObj)
{
    if (vpnObj == nullptr) {
        NETMGR_EXT_LOG_E("InitMultiVpnInfo failed vpnObj is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (MultiVpnHelper::GetInstance().CreateMultiVpnInfo(
        vpnId, vpnType, vpnObj->multiVpnInfo_) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("InitMultiVpnInfo failed create multi vpn info failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    vpnObj->multiVpnInfo_->bundleName = vpnBundleName;
    vpnObj->multiVpnInfo_->userId = userId;
    vpnObj->SetCallingUid(IPCSkeleton::GetCallingUid());
    vpnObj->SetCallingPid(IPCSkeleton::GetCallingPid());
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::DestroyVpn(const std::string &vpnId)
{
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("vpnId is empty");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    std::string vpnBundleName = GetBundleName();
    std::vector<VpnTrace> traceList;
    VpnConfig vpnConfig;
    vpnConfig.vpnId_ = vpnId;
    traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_START, VPN_CONNECT_CODE_SUCCESS, vpnConfig));
    // LCOV_EXCL_START
    if (!CheckSystemCall(vpnBundleName)) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            VPN_CONNECT_CODE_SYSTEMCALL_DENIED, vpnConfig));
        ReportVpnTrace(traceList);
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    if (!CheckVpnPermission(vpnBundleName)) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            VPN_CONNECT_CODE_PERMISSION_DENIED, vpnConfig));
        ReportVpnTrace(traceList);
        NETMGR_EXT_LOG_E("check permission failed");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    // LCOV_EXCL_STOP
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (NETMANAGER_EXT_SUCCESS != ret) {
        NETMGR_EXT_LOG_E("DestroyVpn check account type failed vpnId = %{public}s", vpnId.c_str());
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            VPN_CONNECT_CODE_ACCOUNT_ERROR, vpnConfig));
        ReportVpnTrace(traceList);
        return ret;
    }
    NETMGR_EXT_LOG_I("DestroyVpn vpnId = %{public}s", vpnId.c_str());
    ret = DestroyVpnIdExt(vpnId);
    if (NETMANAGER_EXT_SUCCESS != ret) {
        traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_ABNORMAL,
            ret, vpnConfig));
        ReportVpnTrace(traceList);
        return ret;
    }
    traceList.push_back(CreateVpnTrace(vpnBundleName, OPERATOR_DESTORY_VPN_SUCCESS,
        VPN_CONNECT_CODE_SUCCESS, vpnConfig));
    ReportVpnTrace(traceList);
    StopIdleKeepaliveVpnExtensions();
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::DestroyVpnIdExt(std::string vpnId)
{
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    auto it = vpnObjMap_.find(vpnId);
    if (it != vpnObjMap_.end()) {
        std::shared_ptr<NetVpnImpl> vpnObj = it->second;
        if (vpnObj == nullptr || vpnObj->multiVpnInfo_ == nullptr) {
            NETMGR_EXT_LOG_E("DestroyVpn vpnObj or multiVpnInfo is null, vpnId = %{public}s", vpnId.c_str());
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
        int32_t callingUid = IPCSkeleton::GetCallingUid();
        if (vpnObj->multiVpnInfo_->callingUid != callingUid) {
            NETMGR_EXT_LOG_E("DestroyVpn permission denied, caller uid %{public}d is not the creator"
                " %{public}d, vpnId = %{public}s", callingUid, vpnObj->multiVpnInfo_->callingUid, vpnId.c_str());
            return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
        }
        return DestroyMultiVpn(it->second);
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::DestroyMultiVpn(int32_t callingUid)
{
    for (auto it = vpnObjMap_.begin(); it != vpnObjMap_.end();) {
        std::shared_ptr<NetVpnImpl> vpnObj = it->second;
        if (vpnObj == nullptr || vpnObj->multiVpnInfo_ == nullptr) {
            NETMGR_EXT_LOG_E("DestroyMultiVpn failed, vpnObj invalid, calling:%{public}d", callingUid);
            it = vpnObjMap_.erase(it);
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
        if (vpnObj->multiVpnInfo_->callingUid == callingUid) {
            it = vpnObjMap_.erase(it);
            DestroyMultiVpn(vpnObj, false);
        } else {
            ++it;
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

// LCOV_EXCL_START
void NetworkVpnService::DestroyMultiVpnByUserId(int32_t userId, const std::string &bundleName)
{
    for (auto it = vpnObjMap_.begin(); it != vpnObjMap_.end();) {
        std::shared_ptr<NetVpnImpl> vpnObj = it->second;
        if (vpnObj == nullptr || vpnObj->multiVpnInfo_ == nullptr) {
            NETMGR_EXT_LOG_E("DestroyMultiVpn failed, vpnObj invalid, calling:%{public}d", userId);
            it = vpnObjMap_.erase(it);
            continue;
        }
        NETMGR_EXT_LOG_I("DestroyMultiVpnByUserId userId:%{public}d bundleName:%{public}s.",
            vpnObj->multiVpnInfo_->userId, vpnObj->multiVpnInfo_->bundleName.c_str());
        if (vpnObj->multiVpnInfo_->userId == userId && vpnObj->multiVpnInfo_->bundleName == bundleName) {
            NETMGR_EXT_LOG_E("DestroyMultiVpnByUserId del :%{public}d", vpnObj->multiVpnInfo_->userId);
            it = vpnObjMap_.erase(it);
            DestroyMultiVpn(vpnObj, false);
        } else {
            ++it;
        }
    }
    return;
}
// LCOV_EXCL_STOP

void NetworkVpnService::DestroyMultiVpnByCreator(int32_t uid, int32_t pid)
{
    if (uid < 0 || pid <= 0) {
        return;
    }
    for (auto it = vpnObjMap_.begin(); it != vpnObjMap_.end();) {
        std::shared_ptr<NetVpnImpl> vpnObj = it->second;
        if (vpnObj != nullptr && vpnObj->GetCallingUid() == uid && vpnObj->GetCallingPid() == pid) {
            NETMGR_EXT_LOG_I("DestroyMultiVpnByCreator uid:%{public}d pid:%{public}d vpnId:%{public}s",
                uid, pid, it->first.c_str());
            it = vpnObjMap_.erase(it);
            DestroyMultiVpn(vpnObj, false);
        } else {
            ++it;
        }
    }
}

void NetworkVpnService::TryDestroyInnerChannel()
{
    for (auto it = vpnObjMap_.begin(); it != vpnObjMap_.end(); ++it) {
        std::shared_ptr<NetVpnImpl> vpnObj = it->second;
        if (vpnObj != nullptr && vpnObj->GetInterfaceName().find(INNER_CHL_NAME) != std::string::npos) {
            NETMGR_EXT_LOG_I("TryDestroyInnerChannel del");
            DestroyMultiVpn(vpnObj, true);
            return;
        }
    }
    return;
}

int32_t NetworkVpnService::DestroyMultiVpn(const std::shared_ptr<NetVpnImpl> &vpnObj, bool needErase)
{
    if (vpnObj == nullptr) {
        NETMGR_EXT_LOG_E("DestroyMultiVpn failed, vpnObj null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (vpnObj->Destroy() != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("destroy vpn is failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    sptr<MultiVpnInfo> multiVpnInterface = vpnObj->multiVpnInfo_;
    if (multiVpnInterface == nullptr) {
        NETMGR_EXT_LOG_E("DestroyMultiVpn failed, multiVpnInfo_ null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    NETMGR_EXT_LOG_I("DestroyMultiVpn:%{public}s", multiVpnInterface->vpnId.c_str());
    CloseHeldVpnFd(multiVpnInterface->vpnId);
    if (MultiVpnHelper::GetInstance().DelMultiVpnInfo(multiVpnInterface)
        != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("DestroyMultiVpn DelMultiVpnInfo failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (needErase) {
        vpnObjMap_.erase(multiVpnInterface->vpnId);
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::IsNotExistVpn(bool isVpnExtCall)
{
    TryDestroyInnerChannel();
    if (!isVpnExtCall && vpnObj_ != nullptr) {
        NETMGR_EXT_LOG_I("SetUpSysVpn failed, single vpn exist already.");
        return NETWORKVPN_ERROR_VPN_EXIST;
    }
    if (!isVpnExtCall && vpnObjMap_.size() > 0) {
        NETMGR_EXT_LOG_I("SetUpSysVpn failed, vpn exist already.");
        return NETWORKVPN_ERROR_VPN_EXIST;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::SetUpSysVpn(const sptr<SysVpnConfig> &config, bool isVpnExtCall)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("config is null.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    std::string vpnBundleName;
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = IsSetUpReady(config->vpnId_, vpnBundleName, userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_W("SetUpVpn failed, not ready");
        return ret;
    }
    RefreshSysVpnRemoteAddr(config, isVpnExtCall);
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    ret = IsNotExistVpn(isVpnExtCall);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        return ret;
    }
    std::shared_ptr<NetVpnImpl> vpnObj = CreateSysVpnCtl(config, userId, activeUserIds, isVpnExtCall);
    if (!vpnConnCallback_) {
        vpnConnCallback_ = std::make_shared<VpnConnStateCb>(*this);
    }
    if (vpnObj == nullptr || vpnObj->RegisterConnectStateChangedCb(vpnConnCallback_) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("SetUpSysVpn register internal callback failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (InitMultiVpnInfo(config->vpnId_, config->vpnType_, vpnBundleName, userId, vpnObj) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("SetUpSysVpn failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    vpnObj->multiVpnInfo_->isVpnExtCall = isVpnExtCall;
    if (config->vpnType_ != VpnType::OPENVPN && config->vpnType_ != VpnType::VIRTUAL_VPN) {
        VpnTemplateProcessor vpnTemplateProcessor;
        if (vpnTemplateProcessor.BuildConfig(vpnObj, vpnObjMap_) != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("vpnTemplateProcessor BuildConfig failed");
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
    }
    NETMGR_EXT_LOG_I("SystemVpn SetUp");
    ret = vpnObj->SetUp();
    if (ret == NETMANAGER_EXT_SUCCESS && !isVpnExtCall) {
        hasOpenedVpnUid_ = IPCSkeleton::GetCallingUid();
        vpnObj_ = vpnObj;
    }
    if (ret == NETMANAGER_EXT_SUCCESS && isVpnExtCall) {
        HandleVpnHapObserverRegistration(vpnBundleName);
    }
    connectingObj_ = vpnObj;
    return ret;
}

std::shared_ptr<NetVpnImpl> NetworkVpnService::CreateSysVpnCtl(
    const sptr<SysVpnConfig> &config, int32_t userId, std::vector<int32_t> &activeUserIds, bool isVpnExtCall)
{
    sptr<VpnDataBean> vpnBean = nullptr;
    int32_t type = 0;
    if (isVpnExtCall) {
        type = config->vpnType_;
    } else {
        vpnBean = sptr<VpnDataBean>::MakeSptr();
        int32_t result = QueryVpnData(config, vpnBean);
        if (result != NETMANAGER_EXT_SUCCESS) {
            return nullptr;
        }
        type = vpnBean->vpnType_;
    }
    switch (type) {
        case VpnType::IKEV2_IPSEC_MSCHAPv2:
        case VpnType::IKEV2_IPSEC_PSK:
        case VpnType::IKEV2_IPSEC_RSA:
        case VpnType::IPSEC_XAUTH_PSK:
        case VpnType::IPSEC_XAUTH_RSA:
        case VpnType::IPSEC_HYBRID_RSA:
            return CreateIpsecVpnCtlWithType(config, userId, activeUserIds, isVpnExtCall, vpnBean);
        case VpnType::L2TP:
        case VpnType::L2TP_IPSEC_PSK:
        case VpnType::L2TP_IPSEC_RSA:
            return CreateL2tpVpnCtlWithType(config, userId, activeUserIds, isVpnExtCall, vpnBean);
        case VpnType::OPENVPN:
            if (isVpnExtCall) {
                return CreateOpenvpnCtl(config, userId, activeUserIds);
            } else {
                return CreateOpenvpnCtl(VpnDataBean::ConvertVpnBeanToOpenvpnConfig(vpnBean), userId, activeUserIds);
            }
        case VpnType::VIRTUAL_VPN:
            if (isVpnExtCall) {
                return CreateVirtualCtl(config, userId, activeUserIds);
            }
            return nullptr;
        default:
            NETMGR_EXT_LOG_E("vpn type is invalid, %{public}d", type);
            return nullptr;
    }
}

std::shared_ptr<IpsecVpnCtl> NetworkVpnService::CreateL2tpCtl(const sptr<SysVpnConfig> &config, int32_t userId,
    std::vector<int32_t> &activeUserIds)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("CreateL2tpCtl failed, config is error");
        return nullptr;
    }
    L2tpVpnConfig *vpnConfig = static_cast<L2tpVpnConfig *>(config.GetRefPtr());
    if (vpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateL2tpCtl, vpnConfig is error");
        return nullptr;
    }
    sptr<L2tpVpnConfig> l2tpVpnConfig = sptr<L2tpVpnConfig>::MakeSptr(*vpnConfig);
    if (l2tpVpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateL2tpCtl failed, l2tpVpnConfig is error");
        vpnConfig = nullptr;
        return nullptr;
    }
    std::shared_ptr<IpsecVpnCtl> sysVpnCtl = std::make_shared<L2tpVpnCtl>(l2tpVpnConfig, "", userId, activeUserIds);
    if (sysVpnCtl != nullptr) {
        sysVpnCtl->l2tpVpnConfig_ = l2tpVpnConfig;
    }
    vpnConfig = nullptr;
    return sysVpnCtl;
}

int32_t NetworkVpnService::QueryVpnData(const sptr<SysVpnConfig> config, sptr<VpnDataBean> &vpnBean)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("QueryVpnData failed, param is null");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    if (vpnBean == nullptr) {
        NETMGR_EXT_LOG_E("vpnBean is nullptr");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    int32_t result = VpnDatabaseHelper::GetInstance().QueryVpnData(vpnBean, config->vpnId_);
    if (result != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("query vpn data failed");
    }
    return result;
}

std::shared_ptr<NetVpnImpl> NetworkVpnService::CreateOpenvpnCtl(const sptr<SysVpnConfig> &config,
    int32_t userId, std::vector<int32_t> &activeUserIds)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("CreateOpenvpnCtl failed, config is error");
        return nullptr;
    }
    OpenvpnConfig *vpnConfig = static_cast<OpenvpnConfig *>(config.GetRefPtr());
    if (vpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateOpenvpnCtl, vpnConfig is error");
        return nullptr;
    }
    sptr<OpenvpnConfig> openVpnConfig = sptr<OpenvpnConfig>::MakeSptr(*vpnConfig);
    if (openVpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateOpenvpnCtl failed, openVpnConfig is error");
        vpnConfig = nullptr;
        return nullptr;
    }
    std::shared_ptr<OpenvpnCtl> openVpnCtl =
        std::make_shared<OpenvpnCtl>(openVpnConfig, "", userId, activeUserIds);
    if (openVpnCtl != nullptr) {
        openVpnCtl->openvpnConfig_ = openVpnConfig;
    }
    vpnConfig = nullptr;
    return openVpnCtl;
}

std::shared_ptr<NetVpnImpl> NetworkVpnService::CreateVirtualCtl(const sptr<SysVpnConfig> &config, int32_t userId,
    std::vector<int32_t> &activeUserIds)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("CreateVirtualCtl failed, config is error");
        return nullptr;
    }

    std::shared_ptr<VirtualVpnCtl> virtualVpnCtl =
        std::make_shared<VirtualVpnCtl>(config, "", userId, activeUserIds);
    return virtualVpnCtl;
}

void NetworkVpnService::RemoteAddrParseToConfigAddr(const sptr<SysVpnConfig> &config)
{
    if (config == nullptr || !config->remoteAddresses_.size()) {
        NETMGR_EXT_LOG_E("Parse failed, config is error");
        return;
    }

    INetAddr iNetAddr;
    in_addr addr;
    if (inet_pton(AF_INET, config->remoteAddresses_[0].c_str(), &addr)) {
        iNetAddr.address_ = config->remoteAddresses_[0];
    } else {
        AddrInfo hints;
        std::vector<AddrInfo> ipAddrs;
        NetsysController::GetInstance().GetAddrInfo(config->remoteAddresses_[0], "", hints, 0, ipAddrs);
        for (const auto &ipAddr : ipAddrs) {
            if (ipAddr.aiFamily == AF_INET) {
                char ipstr[IP_ADDR_LEN_MAX] = { 0 };
                const struct sockaddr_in *s = &(ipAddr.aiAddr.sin);
                (void)inet_ntop(AF_INET, &(s->sin_addr), ipstr, sizeof(ipstr));
                iNetAddr.address_ = ipstr;
                break;
            }
        }
    }
    config->addresses_.emplace_back(iNetAddr);
    NETMGR_EXT_LOG_I("RemoteAddrParseToConfigAddr size %{public}d", static_cast<int32_t>(config->addresses_.size()));
}

std::shared_ptr<IpsecVpnCtl> NetworkVpnService::CreateIpsecVpnCtl(const sptr<SysVpnConfig> &config,
    int32_t userId, std::vector<int32_t> &activeUserIds)
{
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("CreateIpsecVpnCtl failed, config is error");
        return nullptr;
    }
    IpsecVpnConfig *vpnConfig = static_cast<IpsecVpnConfig *>(config.GetRefPtr());
    if (vpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateIpsecVpnCtl, vpnConfig is error");
        return nullptr;
    }
    sptr<IpsecVpnConfig> ipsecVpnConfig = sptr<IpsecVpnConfig>::MakeSptr(*vpnConfig);
    if (ipsecVpnConfig == nullptr) {
        NETMGR_EXT_LOG_E("CreateIpsecVpnCtl failed, ipsecVpnConfig is error");
        vpnConfig = nullptr;
        return nullptr;
    }
    std::shared_ptr<IpsecVpnCtl> sysVpnCtl = std::make_shared<IpsecVpnCtl>(ipsecVpnConfig, "", userId, activeUserIds);
    if (sysVpnCtl != nullptr) {
        sysVpnCtl->ipsecVpnConfig_ = ipsecVpnConfig;
    }
    vpnConfig = nullptr;
    return sysVpnCtl;
}

void NetworkVpnService::TryParseSysRemoteAddr(sptr<VpnDataBean> &vpnBean)
{
    if (vpnBean == nullptr || vpnBean->remoteAddr_.empty()) {
        return;
    }
    AddrInfo hints;
    std::vector<AddrInfo> ipAddrs;
    NetsysController::GetInstance().GetAddrInfo(vpnBean->remoteAddr_, "", hints, 0, ipAddrs);
    if (!ipAddrs.empty() && ipAddrs[0].aiFamily == AF_INET) {
        char ipstr[IP_ADDR_LEN_MAX] = { 0 };
        struct sockaddr_in *s = &ipAddrs[0].aiAddr.sin;
        (void)inet_ntop(AF_INET, &(s->sin_addr), ipstr, sizeof(ipstr));
        vpnBean->vpnAddress_ = ipstr;
    }
    NETMGR_EXT_LOG_I("ParseSysRemoteAddr len %{public}d", static_cast<int32_t>(vpnBean->vpnAddress_.length()));
}

void NetworkVpnService::RefreshSysVpnRemoteAddr(const sptr<SysVpnConfig> &config, bool isVpnExtCall)
{
    if (config == nullptr || isVpnExtCall || config->vpnId_.empty()) {
        return;
    }
    sptr<VpnDataBean> vpnBean = sptr<VpnDataBean>::MakeSptr();
    if (vpnBean == nullptr || QueryVpnData(config, vpnBean) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("RefreshSysVpnRemoteAddr query vpn data failed");
        return;
    }
    // LCOV_EXCL_START
    if (vpnBean->remoteAddr_.empty()) {
        return;
    }
    std::string oldAddr = vpnBean->vpnAddress_;
    TryParseSysRemoteAddr(vpnBean);
    if (vpnBean->vpnAddress_.empty() || vpnBean->vpnAddress_ == oldAddr) {
        NETMGR_EXT_LOG_I("RefreshSysVpnRemoteAddr keep old addr, parse len %{public}d",
            static_cast<int32_t>(vpnBean->vpnAddress_.length()));
        return;
    }
    NETMGR_EXT_LOG_I("RefreshSysVpnRemoteAddr addr changed, update db");
    int32_t ret = VpnDatabaseHelper::GetInstance().UpdateVpnAddress(config->vpnId_, vpnBean->vpnAddress_);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("RefreshSysVpnRemoteAddr update db failed, ret %{public}d", ret);
    }
    // LCOV_EXCL_STOP
}

std::shared_ptr<IpsecVpnCtl> NetworkVpnService::CreateIpsecVpnCtlWithType(const sptr<SysVpnConfig> &config,
    int32_t userId, std::vector<int32_t> &activeUserIds, bool isVpnExtCall, sptr<VpnDataBean> &vpnBean)
{
    if (isVpnExtCall) {
        RemoteAddrParseToConfigAddr(config);
        return CreateIpsecVpnCtl(config, userId, activeUserIds);
    } else {
        return CreateIpsecVpnCtl(VpnDataBean::ConvertVpnBeanToIpsecVpnConfig(vpnBean), userId,
            activeUserIds);
    }
}

std::shared_ptr<IpsecVpnCtl> NetworkVpnService::CreateL2tpVpnCtlWithType(const sptr<SysVpnConfig> &config,
    int32_t userId, std::vector<int32_t> &activeUserIds, bool isVpnExtCall, sptr<VpnDataBean> &vpnBean)
{
    if (isVpnExtCall) {
        RemoteAddrParseToConfigAddr(config);
        return CreateL2tpCtl(config, userId, activeUserIds);
    } else {
        return CreateL2tpCtl(VpnDataBean::ConvertVpnBeanToL2tpVpnConfig(vpnBean), userId, activeUserIds);
    }
}

int32_t NetworkVpnService::AddSysVpnConfig(const sptr<SysVpnConfig> &config)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS)
        return checkPermission;
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("config is null");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed!");
        return ret;
    }

    NETMGR_EXT_LOG_I("AddSysVpnConfig id=%{public}s type=%{public}d",
        config->vpnId_.c_str(), config->vpnType_);
    config->userId_ = userId;

    sptr<VpnDataBean> vpnBean = VpnDataBean::ConvertSysVpnConfigToVpnBean(config);
    if (vpnBean == nullptr) {
        NETMGR_EXT_LOG_E("vpnBean is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    TryParseSysRemoteAddr(vpnBean);
    return VpnDatabaseHelper::GetInstance().InsertOrUpdateData(vpnBean);
}

int32_t NetworkVpnService::DeleteSysVpnConfig(const std::string &vpnId)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS)
        return checkPermission;
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("vpnId is empty");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed");
        return ret;
    }
    NETMGR_EXT_LOG_I("DeleteSysVpnConfig id=%{public}s", vpnId.c_str());
    return VpnDatabaseHelper::GetInstance().DeleteVpnData(vpnId);
}

// LCOV_EXCL_START
int32_t NetworkVpnService::GetConnectedVpnAppInfo(std::vector<std::string> &bundleNameList)
{
    std::string vpnBundleName = GetBundleName();
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed");
        return ret;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    for (const auto &entry : vpnObjMap_) {
        std::shared_ptr<NetVpnImpl> vpnObj = entry.second;
        if (vpnObj == nullptr || vpnObj->multiVpnInfo_ == nullptr) {
            NETMGR_EXT_LOG_E("GetConnectedVpnAppInfo failed, vpnObj invalid");
            continue;
        }
        if (userId == vpnObj->multiVpnInfo_->userId) {
            std::string name = vpnObj->multiVpnInfo_->bundleName;
            if (std::find(bundleNameList.begin(), bundleNameList.end(), name) == bundleNameList.end()) {
                bundleNameList.push_back(name);
            }
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}
// LCOV_EXCL_STOP

int32_t NetworkVpnService::GetSysVpnConfigList(std::vector<sptr<SysVpnConfig>> &vpnList)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS)
        return checkPermission;
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed");
        return ret;
    }
    NETMGR_EXT_LOG_I("SystemVpn GetSysVpnConfigList");
    return VpnDatabaseHelper::GetInstance().QueryAllData(vpnList, userId);
}

int32_t NetworkVpnService::GetSysVpnConfig(sptr<SysVpnConfig> &config, const std::string &vpnId)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS)
        return checkPermission;
    if (vpnId.empty()) {
        NETMGR_EXT_LOG_E("vpnId is empty");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed!");
        return ret;
    }

    NETMGR_EXT_LOG_I("GetSysVpnConfig id=%{public}s", vpnId.c_str());
    sptr<VpnDataBean> vpnBean = new (std::nothrow) VpnDataBean();
    if (vpnBean == nullptr) {
        NETMGR_EXT_LOG_E("vpnBean is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    int32_t result = VpnDatabaseHelper::GetInstance().QueryVpnData(vpnBean, vpnId);
    if (result != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("QueryVpnData failed, result = %{public}d", result);
        return result;
    }
    config = VpnDataBean::ConvertVpnBeanToSysVpnConfig(vpnBean);
    if (config == nullptr) {
        NETMGR_EXT_LOG_E("ConvertVpnBeanToSysVpnConfig failed, vpnId=%{public}s", vpnId.c_str());
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::GetConnectedSysVpnConfig(sptr<SysVpnConfig> &config)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS)
        return checkPermission;
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    std::vector<int32_t> activeUserIds;
    int32_t ret = CheckCurrentAccountType(userId, activeUserIds);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("CheckCurrentAccountType failed!");
        return ret;
    }

    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    if (vpnObj_ == nullptr) {
        NETMGR_EXT_LOG_I("GetConnectedSysVpnConfig is null. maybe not setup yet");
        return NETMANAGER_EXT_SUCCESS;
    }
    NETMGR_EXT_LOG_I("SystemVpn GetConnectedSysVpnConfig");
    return vpnObj_->GetConnectedSysVpnConfig(config);
}

// LCOV_EXCL_START
int32_t NetworkVpnService::NotifyConnectStage(const std::string &stage, const int32_t result)
{
    int32_t ret = NotifyConnectStageInternal(stage, result);
    if (ret == NETMANAGER_EXT_SUCCESS &&
        (stage.find(DISCONNECT_TAG) != std::string::npos || result != NETMANAGER_EXT_SUCCESS)) {
        StopIdleKeepaliveVpnExtensions();
    }
    return ret;
}

int32_t NetworkVpnService::NotifyConnectStageInternal(const std::string &stage, int32_t result)
{
    uint32_t callingUid = static_cast<uint32_t>(IPCSkeleton::GetCallingUid());
    if (!IsSelfCall() && (callingUid != UID_NET_SYS_NATIVE)) {
        NETMGR_EXT_LOG_E("NotifyConnectStage failed, invalid callingUid");
        return NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL;
    }

    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    if (stage.find(DISCONNECT_TAG) != std::string::npos) {
        NETMGR_EXT_LOG_I("service disconnect");
        if (vpnObj_ != nullptr && CheckVpnHasLocalAddr(vpnObj_) && vpnObj_->Destroy() == NETMANAGER_EXT_SUCCESS) {
            CloseHeldVpnFdOfVpn(vpnObj_);
            vpnObj_ = nullptr;
            NETMGR_EXT_LOG_I("destroy vpn is ok");
            return NETMANAGER_EXT_SUCCESS;
        }
        std::string addr;
        MultiVpnHelper::GetInstance().GetDisconnectAddr(stage, addr);
        for (auto vpnObjTemp : vpnObjMap_) {
            if (vpnObjTemp.second == nullptr || vpnObjTemp.second->GetVpnConfig() == nullptr) {
                continue;
            }
            if (CheckMultiVpnAddrMatched(vpnObjTemp.second, addr)) {
                return DestroyMultiVpn(vpnObjTemp.second);
            }
        }
    }
    if (connectingObj_ == nullptr || connectingObj_->multiVpnInfo_ == nullptr) {
        NETMGR_EXT_LOG_E("NotifyConnectStage failed, connectingObj_ is null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (connectingObj_->multiVpnInfo_->isVpnExtCall && MultiVpnHelper::GetInstance().IsConnectedStage(stage)) {
        MultiVpnHelper::GetInstance().AddMultiVpnInfo(connectingObj_->multiVpnInfo_);
        vpnObjMap_.insert({connectingObj_->multiVpnInfo_->vpnId, connectingObj_});
    }
    connectingObj_->NotifyConnectStage(stage, result);
    if (connectingObj_ == vpnObj_ && result != NETMANAGER_EXT_SUCCESS) {
        vpnObj_ = nullptr;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::GetSysVpnCertUri(const int32_t certType, std::string &certUri)
{
    uint32_t callingUid = static_cast<uint32_t>(IPCSkeleton::GetCallingUid());
    if (callingUid != UID_NET_SYS_NATIVE) {
        NETMGR_EXT_LOG_E("GetSysVpnCertUri failed, invalid callingUid");
        return NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);

    if (connectingObj_ == nullptr) {
        NETMGR_EXT_LOG_E("GetSysVpnCertUri failed, connectingObj_ is null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    return connectingObj_->GetSysVpnCertUri(certType, certUri);
}
// LCOV_EXCL_STOP

int32_t NetworkVpnService::RegisterMultiVpnEvent(const sptr<IVpnEventCallback> &callback)
{
    std::string vpnBundleName = GetBundleName();
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t ret = SyncRegisterMultiVpnEvent(callback, vpnBundleName);
    return ret;
}

int32_t NetworkVpnService::UnregisterMultiVpnEvent(const sptr<IVpnEventCallback> &callback)
{
    std::string vpnBundleName = GetBundleName();
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t ret = SyncUnregisterMultiVpnEvent(callback);
    return ret;
}

int32_t NetworkVpnService::RemoteUnregisterMultiVpnEvent(const sptr<IVpnEventCallback> &callback,
    sptr<MultiVpnEventCallback> &callbackInfo)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("RemoteUnregisterMultiVpnEvent callback is null");
        return -1;
    }
    std::string vpnBundleName = GetBundleName();
    NETMGR_EXT_LOG_I("RemoteUnregisterMultiVpnEvent vpnBundleName %{public}s.", vpnBundleName.c_str());
    // LCOV_EXCL_START
    if (!CheckVpnPermission(vpnBundleName) && !CheckSystemCall(vpnBundleName)) {
        return -1;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(multiVpnEventCallbacksMutex_);
    for (auto iter = multiVpnEventCallbacks_.begin(); iter != multiVpnEventCallbacks_.end(); ++iter) {
        if (((*iter)->callback)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            callbackInfo = *iter;
            RemoveClientDeathRecipient(callback);
            multiVpnEventCallbacks_.erase(iter);
            NETMGR_EXT_LOG_I("Unregister multi vpn event successfully.");
            return 0;
        }
    }
    NETMGR_EXT_LOG_E("Unregister multi vpn event callback is does not exist.");
    return -1;
}

// LCOV_EXCL_START
int32_t NetworkVpnService::GetVpnCertData(const int32_t certType, std::vector<int8_t> &certData)
{
    uint32_t callingUid = static_cast<uint32_t>(IPCSkeleton::GetCallingUid());
    if (callingUid != UID_NET_SYS_NATIVE) {
        NETMGR_EXT_LOG_E("GetSysVpnCertUri failed, invalid callingUid");
        return NETMANAGER_EXT_ERR_NOT_SYSTEM_CALL;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);

    if (connectingObj_ == nullptr) {
        NETMGR_EXT_LOG_E("GetVpnCertData failed, connectingObj_ is null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    return connectingObj_->GetVpnCertData(certType, certData);
}
// LCOV_EXCL_STOP
#endif // SUPPORT_SYSVPN

int32_t NetworkVpnService::RegisterVpnEvent(const sptr<IVpnEventCallback> &callback)
{
    std::string vpnBundleName = GetBundleName();
    if (!CheckVpnPermission(vpnBundleName)) {
        NETMGR_EXT_LOG_E("permission check failed.");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t ret = SyncRegisterVpnEvent(callback);
    return ret;
}

int32_t NetworkVpnService::UnregisterVpnEvent(const sptr<IVpnEventCallback> &callback)
{
    std::string vpnBundleName = GetBundleName();
    if (!CheckVpnPermission(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    int32_t ret = SyncUnregisterVpnEvent(callback);
    return ret;
}

int32_t NetworkVpnService::RemoteUnregisterVpnEvent(const sptr<IVpnEventCallback> &callback)
{
    std::string vpnBundleName = GetBundleName();
    NETMGR_EXT_LOG_I("RemoteUnregisterVpnEvent vpnBundleName %{public}s.", vpnBundleName.c_str());
    // LCOV_EXCL_START
    if (!CheckVpnPermission(vpnBundleName) && !CheckSystemCall(vpnBundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    // LCOV_EXCL_STOP
    int32_t ret = SyncUnregisterVpnEvent(callback);
    return ret;
}

bool NetworkVpnService::IsSelfCall()
{
    int32_t callingPid = IPCSkeleton::GetCallingPid();
    int32_t myPid = getpid();

    if (callingPid < 0) {
        return false;
    }

    return callingPid == myPid;
}

int32_t NetworkVpnService::CreateVpnConnection(bool isVpnExtCall)
{
    /*
     * Only permission verification is performed
     */
    NETMGR_EXT_LOG_I("CreateVpnConnection successfully.");
    return NETMANAGER_EXT_SUCCESS;
}

// LCOV_EXCL_START
int32_t NetworkVpnService::CheckCurrentAccountType(int32_t &userId, std::vector<int32_t> &activeUserIds)
{
    int32_t uid = IPCSkeleton::GetCallingUid();
    int32_t userId_Max = 99;
    if (AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId) != ERR_OK) {
        NETMGR_EXT_LOG_E("GetOsAccountLocalIdFromUid error, uid: %{public}d.", uid);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (AccountSA::OsAccountManager::QueryActiveOsAccountIds(activeUserIds) != ERR_OK) {
        NETMGR_EXT_LOG_E("QueryActiveOsAccountIds error.");
    }

    if (userId >= 0 && userId <= userId_Max) {
        return NETMANAGER_EXT_SUCCESS;
    }

    auto itr = std::find_if(activeUserIds.begin(), activeUserIds.end(),
                            [userId](const int32_t &elem) { return (elem == userId) ? true : false; });
    if (itr == activeUserIds.end()) {
        NETMGR_EXT_LOG_E("userId: %{public}d is not active user. activeUserIds.size: %{public}zd", userId,
                         activeUserIds.size());
        return NETWORKVPN_ERROR_REFUSE_CREATE_VPN;
    }

    activeUserIds.clear();

    AccountSA::OsAccountType accountType;
    if (AccountSA::OsAccountManager::GetOsAccountType(userId, accountType) != ERR_OK) {
        NETMGR_EXT_LOG_E("GetOsAccountType error, userId: %{public}d.", userId);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (accountType == AccountSA::OsAccountType::GUEST) {
        NETMGR_EXT_LOG_E("The guest user cannot execute the VPN interface.");
        return NETWORKVPN_ERROR_REFUSE_CREATE_VPN;
    }
    return NETMANAGER_EXT_SUCCESS;
}

#ifdef SUPPORT_SYSVPN
int32_t NetworkVpnService::SyncRegisterMultiVpnEvent(const sptr<IVpnEventCallback> callback,
    const std::string &vpnBundleName)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null.");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(multiVpnEventCallbacksMutex_);
    for (auto iterCb = multiVpnEventCallbacks_.begin(); iterCb != multiVpnEventCallbacks_.end(); iterCb++) {
        if (((*iterCb)->callback)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            NETMGR_EXT_LOG_E("Register multi vpn event callback failed, callback already exists");
            return NETMANAGER_ERR_SYSTEM_INTERNAL;
        }
    }
    if (multiVpnEventCallbacks_.size() >= MAX_CALLBACK_COUNT) {
        NETMGR_EXT_LOG_E("callback above max count, return error.");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    if (!AddClientDeathRecipient(callback)) {
        NETMGR_EXT_LOG_E("add death recipient failed.");
        return NETMANAGER_ERR_SYSTEM_INTERNAL;
    }
    int32_t uid = IPCSkeleton::GetCallingUid();
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    // LCOV_EXCL_START
    if (AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId) != ERR_OK) {
        NETMGR_EXT_LOG_E("GetOsAccountLocalIdFromUid error, uid: %{public}d.", uid);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    sptr<MultiVpnEventCallback> multiVpnEventCallback = sptr<MultiVpnEventCallback>::MakeSptr();
    multiVpnEventCallback->userId = userId;
    multiVpnEventCallback->callingUid = uid;
    multiVpnEventCallback->callingPid = IPCSkeleton::GetCallingPid();
    multiVpnEventCallback->bundleName = vpnBundleName;
    multiVpnEventCallback->callback = callback;
    multiVpnEventCallbacks_.push_back(multiVpnEventCallback);
    NETMGR_EXT_LOG_I("SyncRegisterMultiVpnEvent userId:%{public}d bundleName:%{public}s.",
        userId, vpnBundleName.c_str());
    NETMGR_EXT_LOG_I("Register multi vpn event callback successfully");
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::SyncUnregisterMultiVpnEvent(const sptr<IVpnEventCallback> callback)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null.");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(multiVpnEventCallbacksMutex_);
    for (auto iter = multiVpnEventCallbacks_.begin(); iter != multiVpnEventCallbacks_.end(); ++iter) {
        if (((*iter)->callback)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            RemoveClientDeathRecipient(callback);
            multiVpnEventCallbacks_.erase(iter);
            NETMGR_EXT_LOG_I("Unregister multi vpn event successfully.");
            return NETMANAGER_EXT_SUCCESS;
        }
    }
    NETMGR_EXT_LOG_E("Unregister multi vpn event callback is does not exist.");
    return NETMANAGER_ERR_SYSTEM_INTERNAL;
}

#endif // SUPPORT_SYSVPN

int32_t NetworkVpnService::SyncRegisterVpnEvent(const sptr<IVpnEventCallback> callback)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null.");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(vpnEventCallbacksMutex_);
    for (auto iterCb = vpnEventCallbacks_.begin(); iterCb != vpnEventCallbacks_.end(); iterCb++) {
        if ((*iterCb)->AsObject().GetRefPtr() == callback->AsObject().GetRefPtr()) {
            NETMGR_EXT_LOG_E("Register vpn event callback failed, callback already exists");
            return NETMANAGER_EXT_ERR_OPERATION_FAILED;
        }
    }

    if (vpnEventCallbacks_.size() >= MAX_CALLBACK_COUNT) {
        NETMGR_EXT_LOG_E("callback above max count, return error.");
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    // LCOV_EXCL_START
    if (!IsSelfCall() && !NetManagerPermission::IsSystemCaller() && !AddClientDeathRecipient(callback)) {
        NETMGR_EXT_LOG_E("add death recipient failed.");
        return NETMANAGER_EXT_ERR_OPERATION_FAILED;
    }
    // LCOV_EXCL_STOP
    vpnEventCallbacks_.push_back(callback);
    vpnEventCallbackOwners_[callback->AsObject().GetRefPtr()] = {
        IPCSkeleton::GetCallingUid(), IPCSkeleton::GetCallingPid()};
    NETMGR_EXT_LOG_I("Register vpn event callback successfully");
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::SyncUnregisterVpnEvent(const sptr<IVpnEventCallback> callback)
{
    // LCOV_EXCL_START
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("callback is null.");
        return NETMANAGER_ERR_PARAMETER_INVALID;
    }
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(vpnEventCallbacksMutex_);
    for (auto iter = vpnEventCallbacks_.begin(); iter != vpnEventCallbacks_.end(); ++iter) {
        if (callback->AsObject().GetRefPtr() == (*iter)->AsObject().GetRefPtr()) {
            RemoveClientDeathRecipient(callback);
            vpnEventCallbackOwners_.erase(callback->AsObject().GetRefPtr());
            vpnEventCallbacks_.erase(iter);
            NETMGR_EXT_LOG_I("Unregister vpn event successfully.");
            return NETMANAGER_EXT_SUCCESS;
        }
    }
    NETMGR_EXT_LOG_E("Unregister vpn event callback is does not exist.");
    return NETMANAGER_EXT_ERR_OPERATION_FAILED;
}

void NetworkVpnService::NotifyAllowConnectVpnBundleNameChanged(
    std::set<std::string> &&allowConnectVpnBundleName,
    std::set<std::string> &&allowVpnStartWithoutCheckPermissions)
{
    std::unique_lock<std::shared_mutex> lock(allowConnectVpnBundleNameMutex_);
    allowConnectVpnBundleName_ = std::move(allowConnectVpnBundleName);
    allowVpnStartWithoutCheckPermissions_ = std::move(allowVpnStartWithoutCheckPermissions);
}

int32_t NetworkVpnService::StopVpnExtensionAbility(const std::string &bundleName, const std::string &abilityName)
{
    AAFwk::Want want;
    AppExecFwk::ElementName elem;
    elem.SetBundleName(bundleName);
    elem.SetAbilityName(abilityName);
    want.SetElement(elem);

    auto abilityManager = OHOS::AAFwk::AbilityManagerClient::GetInstance();
    // LCOV_EXCL_START
    if (abilityManager == nullptr) {
        NETMGR_EXT_LOG_E("AbilityManagerClient is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    ErrCode err = abilityManager->StopExtensionAbility(
        want, nullptr, AAFwk::DEFAULT_INVAL_VALUE, AppExecFwk::ExtensionAbilityType::VPN);
    return err;
}

void NetworkVpnService::OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    NETMGR_EXT_LOG_D("NetworkVpnService::OnAddSystemAbility systemAbilityId[%{public}d]", systemAbilityId);
    if (systemAbilityId == COMM_NETSYS_NATIVE_SYS_ABILITY_ID) {
        if (hasSARemoved_) {
            OnNetSysRestart();
            hasSARemoved_ = false;
        }
    // LCOV_EXCL_START
    } else if (systemAbilityId == COMMON_EVENT_SERVICE_ID && !registeredCommonEvent_) {
        SubscribeCommonEvent();
    }
    // LCOV_EXCL_STOP
}

void NetworkVpnService::OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId)
{
    NETMGR_EXT_LOG_D("NetworkVpnService::OnRemoveSystemAbility systemAbilityId[%{public}d]", systemAbilityId);
    if (systemAbilityId == COMM_NETSYS_NATIVE_SYS_ABILITY_ID) {
        hasSARemoved_ = true;
    } else if (systemAbilityId == COMMON_EVENT_SERVICE_ID) {
        registeredCommonEvent_ = false;
    }
}

void NetworkVpnService::OnNetSysRestart()
{
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    NETMGR_EXT_LOG_I("NetworkVpnService::OnNetSysRestart");
    if (vpnObj_ != nullptr) {
        vpnObj_->ResumeUids();
    }
}

int32_t NetworkVpnService::FactoryResetVpn()
{
    NETMGR_EXT_LOG_I("factory reset Vpn enter.");

    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnService::RegisterFactoryResetCallback()
{
    std::thread t([this]() {
        uint32_t count = 0;
        while (NetConnClient::GetInstance().SystemReady() != NETMANAGER_SUCCESS && count < MAX_GET_SERVICE_COUNT) {
            std::this_thread::sleep_for(std::chrono::seconds(WAIT_FOR_SERVICE_TIME_S));
            count++;
        }
        NETMGR_EXT_LOG_W("NetConnClient Get SystemReady count: %{public}u", count);
        if (count > MAX_GET_SERVICE_COUNT) {
            NETMGR_EXT_LOG_E("Connect netconn service fail.");
        } else {
            netFactoryResetCallback_ = (std::make_unique<FactoryResetCallBack>(*this)).release();
            if (netFactoryResetCallback_ != nullptr) {
                int ret = NetConnClient::GetInstance().RegisterNetFactoryResetCallback(netFactoryResetCallback_);
                if (ret != NETMANAGER_SUCCESS) {
                    NETMGR_EXT_LOG_E("RegisterNetFactoryResetCallback ret: %{public}d.", ret);
                }
            } else {
                NETMGR_EXT_LOG_E("netFactoryResetCallback_ is null.");
            }
        }
    });
    std::string threadName = "vpnRegisterFactoryResetCallback";
    pthread_setname_np(t.native_handle(), threadName.c_str());
    t.detach();
}

int32_t NetworkVpnService::SetAlwaysOnVpn(std::string &pkg, bool &enable)
{
    int32_t ret = NetDataShareHelperUtilsIface::Update(ALWAYS_ON_VPN_URI, KEY_ALWAYS_ON_VPN, (enable ? pkg:""));
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("SetAlwaysOnVpn fail: %{public}d", ret);
        return NETMANAGER_ERR_INTERNAL;
    }
    NETMGR_EXT_LOG_I("SetAlwaysOnVpn success: %{public}s", pkg.c_str());

    StartAlwaysOnVpn();

    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::GetAlwaysOnVpn(std::string &pkg)
{
    std::string value = "";
    int32_t ret = NetDataShareHelperUtilsIface::Query(ALWAYS_ON_VPN_URI, KEY_ALWAYS_ON_VPN, value);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("GetAlwaysOnVpn fail: %{public}d", ret);
        return NETMANAGER_ERR_INTERNAL;
    }
    pkg = value;
    NETMGR_EXT_LOG_I("GetAlwaysOnVpn success: %{public}s", pkg.c_str());
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnService::StartAlwaysOnVpn()
{
    //first, according the uerId, query local vpn config, if exist apply
    //the config as VPN, if the local VPN is null, query the local kept
    //package if exist will call up the target app to provide the VPN
    std::string alwaysOnBundleName = "";
    int32_t ret = GetAlwaysOnVpn(alwaysOnBundleName);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("StartAlwaysOnVpn fail: %{public}d", ret);
        return;
    }

    if (alwaysOnBundleName != "") {
        std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
        if (vpnObj_ != nullptr) {
            std::string pkg = vpnObj_->GetVpnPkg();
            lock.unlock();
            if (pkg != alwaysOnBundleName) {
                NETMGR_EXT_LOG_W("vpn [ %{public}s] exist, destroy vpn first", pkg.c_str());
                DestroyVpn();
            }
        } else {
            lock.unlock();
        }
        // recover vpn config
        RecoverVpnConfig();
    }
}

void NetworkVpnService::SubscribeCommonEvent()
{
    std::lock_guard<std::mutex> autoLock(cesMutex_);
    if (subscriber_ == nullptr) {
        EventFwk::MatchingSkills matchingSkills;
        matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_UNLOCKED);
        matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_POWER_SAVE_MODE_CHANGED);
        matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED);
        EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
        // 1 means CORE_EVENT_PRIORITY
        subscribeInfo.SetPriority(1);
        subscriber_ = std::make_shared<ReceiveMessage>(subscribeInfo, shared_from_this());
    }
    bool ret = EventFwk::CommonEventManager::SubscribeCommonEvent(subscriber_);
    // LCOV_EXCL_START
    if (!ret) {
        NETMGR_EXT_LOG_E("SubscribeCommonEvent fail: %{public}d", ret);
        registeredCommonEvent_ = false;
    } else {
        registeredCommonEvent_ = true;
    }
    // LCOV_EXCL_STOP
}

// LCOV_EXCL_START
void NetworkVpnService::ReceiveMessage::OnReceiveEvent(const EventFwk::CommonEventData &eventData)
{
    auto vpnService = vpnService_.lock();
    if (vpnService == nullptr) {
        NETMGR_EXT_LOG_E("vpnService_ null");
        return;
    }
    const auto &action = eventData.GetWant().GetAction();
    const auto &data = eventData.GetData();
    const auto &code = eventData.GetCode();
    NETMGR_EXT_LOG_I("NetVReceiveMessage::OnReceiveEvent(), event:[%{public}s], data:[%{public}s], code:[%{public}d]",
        action.c_str(), data.c_str(), code);
    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_POWER_SAVE_MODE_CHANGED) {
        bool isPowerSave = (code == SAVE_MODE || code == LOWPOWER_MODE);
        if (isPowerSave) {
            vpnService->StartAlwaysOnVpn();
        }
        return;
    }

    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_USER_UNLOCKED) {
        vpnService->StartAlwaysOnVpn();
    }

    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED) {
        std::string bundleName = eventData.GetWant().GetElement().GetBundleName();
        NETMGR_EXT_LOG_D("COMMON_EVENT_PACKAGE_REMOVED, BundleName %{public}s", bundleName.c_str());
#ifdef SUPPORT_SYSVPN
        int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
        if (AccountSA::OsAccountManager::GetForegroundOsAccountLocalId(userId) != ERR_OK) {
            NETMGR_EXT_LOG_E("GetForegroundOsAccountLocalId error");
            return;
        }
        std::string key = bundleName + "_" + std::to_string(userId);
        NetDataShareHelperUtilsIface::Delete(VPNEXT_MODE_URI, key);
        NetDataShareHelperUtilsIface::Delete(VPNEXT_MODE_URI, bundleName);
        // 删除缓存（使用同一把锁保护两次删除操作，避免AA锁）
        std::unique_lock<ffrt::shared_mutex> lock(vpnService->vpnExtPermissionCacheMutex_);
        vpnService->vpnExtPermissionCache_.erase(key);
        vpnService->vpnExtPermissionCache_.erase(bundleName);
#else
        NetDataShareHelperUtilsIface::Delete(VPNEXT_MODE_URI, bundleName);
        // 删除缓存
        std::unique_lock<ffrt::shared_mutex> lock(vpnService->vpnExtPermissionCacheMutex_);
        vpnService->vpnExtPermissionCache_.erase(bundleName);
#endif // SUPPORT_SYSVPN
    }
}
// LCOV_EXCL_STOP

int32_t NetworkVpnService::RegisterBundleName(
    const std::string &bundleName, const std::string &abilityName, int32_t uid, bool keepalive)
{
    if (bundleName.empty() || abilityName.empty()) {
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    std::vector<std::string> list = {bundleName, bundleName + VPN_EXTENSION_LABEL};
    sptr<VpnHapObserver> vpnHapObserver = new VpnHapObserver(*this, bundleName, abilityName, uid, keepalive);
    auto regRet =
        Singleton<AppExecFwk::AppMgrClient>::GetInstance().RegisterApplicationStateObserver(vpnHapObserver, list);
    NETMGR_EXT_LOG_I("RegisterBundleName RegisterApplicationStateObserver ret = %{public}d", regRet);

    currentVpnBundleName_ = bundleName;
    std::lock_guard<std::mutex> autoLock(vpnNameMutex_);
    currentVpnAbilityName_.emplace(abilityName);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::GetAppNameByUid(int32_t uid, std::string &appName, std::string &bundleName)
{
    auto samgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (samgr == nullptr) {
        NETMGR_EXT_LOG_E("Get ability manager failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto object = samgr->GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID);
    if (object == nullptr) {
        NETMGR_EXT_LOG_E("object is NULL.");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto bms = iface_cast<OHOS::AppExecFwk::IBundleMgr>(object);
    if (bms == nullptr) {
        NETMGR_EXT_LOG_E("bundle manager service is NULL.");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto result = bms->GetNameForUid(uid, bundleName);
    if (result != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("Error GetBundleNameForUid fail");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_START
    auto bundleResourceProxy = bms->GetBundleResourceProxy();
    if (bundleResourceProxy == nullptr) {
        NETMGR_EXT_LOG_E("Error get bundleResourceProxy fail");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    AppExecFwk::BundleResourceInfo bundleResourceInfo;
    auto errCode = bundleResourceProxy->GetBundleResourceInfo(
        bundleName, static_cast<uint32_t>(OHOS::AppExecFwk::ResourceFlag::GET_RESOURCE_INFO_ALL), bundleResourceInfo);
    if (errCode != ERR_OK) {
        NETMGR_EXT_LOG_E("Error call GetBundleResourceInfo fail %{public}d", static_cast<int>(errCode));
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    NETMGR_EXT_LOG_I("GetAppNameByUid bundleResourceInfo.label %{public}s", bundleResourceInfo.label.c_str());
    appName = bundleResourceInfo.label;
    return NETMANAGER_EXT_SUCCESS;
}

bool NetworkVpnService::IsWantBundleNameValid(const AAFwk::Want &want, int32_t uid)
{
    // Check if want is started from the same bundle name
    std::string callingAppName;
    std::string callingBundleName;
    // LCOV_EXCL_START
    if (GetAppNameByUid(uid, callingAppName, callingBundleName) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("GetAppNameByUid failed");
        return false;
    }
    // LCOV_EXCL_STOP
    std::string wantBundleName = want.GetElement().GetBundleName();
    return callingBundleName == wantBundleName;
}

int32_t NetworkVpnService::GetSelfAppName(std::string &selfAppName, std::string &selfBundleName)
{
    int32_t uid = IPCSkeleton::GetCallingUid();
    return GetAppNameByUid(uid, selfAppName, selfBundleName);
}

int32_t NetworkVpnService::CheckVpnExtensionCaller(const AAFwk::Want &want, int32_t &uid, int32_t &pid)
{
    const VpnExtensionStartContext caller = {
        IPCSkeleton::GetCallingUid(),
        IPCSkeleton::GetCallingPid(),
        NetManagerPermission::IsSystemCaller(),
        [] { return OHOS::system::GetBoolParameter(EDM_VPN_DISABLE_PARAM, false); },
    };
    return CheckVpnExtensionCaller(want, uid, pid, caller, [this](int32_t appUid, std::string &bundleName) {
        std::string appName;
        return GetAppNameByUid(appUid, appName, bundleName) == NETMANAGER_EXT_SUCCESS;
    });
}

int32_t NetworkVpnService::CheckVpnExtensionCaller(const AAFwk::Want &want, int32_t &uid, int32_t &pid,
    const VpnExtensionStartContext &caller, const std::function<bool(int32_t, std::string &)> &getBundleName)
{
    const bool keepalive = want.GetBoolParam(VPN_EXT_KEEPALIVE_PARAM, false);
    uid = caller.uid;
    pid = caller.pid;
    // check if uid is vpnDialog
    if (caller.isSystemCaller) {
        uid = want.GetIntParam("callingUid", -1);
        pid = want.GetIntParam("callingPid", -1);
    }
    if (uid == -1 || pid == -1) {
        NETMGR_EXT_LOG_E("Failed to get caller uid or pid");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (keepalive && (uid != caller.uid || pid != caller.pid)) {
        std::string callerBundleName;
        if (!getBundleName(caller.uid, callerBundleName) ||
            (callerBundleName != VPN_DIALOG_BUNDLENAME && callerBundleName != OHOS_VPN_DIALOG_BUNDLENAME)) {
            return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
        }
    }
    std::string bundleName;
    if (!getBundleName(uid, bundleName) || bundleName != want.GetElement().GetBundleName()) {
        NETMGR_EXT_LOG_I("StartVpnExtensionAbility not allowed to start ability with different bundle name");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (!CheckVpnExtPermission(caller.uid, bundleName)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (keepalive && caller.isVpnDisabled()) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetworkVpnService::StartVpnExtensionAbility(const AAFwk::Want &want)
{
    auto abilityManager = OHOS::AAFwk::AbilityManagerClient::GetInstance();
    // LCOV_EXCL_START
    if (abilityManager == nullptr) {
        NETMGR_EXT_LOG_E("AbilityManagerClient is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    int32_t uid = -1;
    int32_t pid = -1;
    int32_t result = CheckVpnExtensionCaller(want, uid, pid);
    if (result != NETMANAGER_EXT_SUCCESS) {
        return result;
    }
    auto vpnBundleName = want.GetElement().GetBundleName();
    auto vpnAbilityName = want.GetElement().GetAbilityName();
    VpnExtLifecycleGuard lifecycle(*this, uid);
    if (!lifecycle) {
        return NETMANAGER_EXT_ERR_OPERATION_FAILED;
    }
    bool keepalive = want.GetBoolParam(VPN_EXT_KEEPALIVE_PARAM, false);
    std::shared_lock<std::shared_mutex> allowConnectVpnBundleNameLock(allowConnectVpnBundleNameMutex_);
    if (keepalive || allowConnectVpnBundleName_.find(vpnBundleName) != allowConnectVpnBundleName_.end()) {
        auto abilityConnection =
            sptr<VpnAbilityConnect>::MakeSptr(shared_from_this(), vpnBundleName, vpnAbilityName, uid);
        auto ret = abilityManager->ConnectAbilityWithExtensionType(
            want, abilityConnection, nullptr, AAFwk::DEFAULT_INVAL_VALUE, AppExecFwk::ExtensionAbilityType::VPN);
        if (ret != ERR_OK) {
            NETMGR_EXT_LOG_E("ConnectAbilityWithExtensionType failed");
            return NETMANAGER_EXT_ERR_INTERNAL;
        }
    }
    allowConnectVpnBundleNameLock.unlock();
    // LCOV_EXCL_STOP
    std::unique_lock<ffrt::shared_mutex> lock(vpnPidMapMutex_);
    setVpnPidMap_[uid] = pid;
    lock.unlock();
    NETMGR_EXT_LOG_I("SetSelfVpnPid uid: %{public}d, pid: %{public}d", uid, pid);
    auto err = abilityManager->StartExtensionAbility(
        want, nullptr, AAFwk::DEFAULT_INVAL_VALUE, AppExecFwk::ExtensionAbilityType::VPN);
    NETMANAGER_EXT_LOGI("execute StartVpnExtensionAbility result: %{public}d", err);
    if (err == 0) {
        int32_t rst = RegisterBundleName(vpnBundleName, vpnAbilityName, uid, keepalive);
        NETMANAGER_EXT_LOGI("VPN RegisterBundleName result = %{public}d", rst);
        std::unique_lock<ffrt::shared_mutex> vpnLock(netVpnMutex_);
        UpdateVpnExtKeepaliveLocked(uid, keepalive, vpnBundleName, vpnAbilityName);
    }
    return err;
}

int32_t NetworkVpnService::ConnectToVpnExtension(const AAFwk::Want &want)
{
    int32_t uid = IPCSkeleton::GetCallingUid();
    int32_t pid = IPCSkeleton::GetCallingPid();
    std::string bundleName = want.GetElement().GetBundleName();
    if (!IsWantBundleNameValid(want, uid) || !CheckVpnExtPermission(bundleName)) {
        NETMGR_EXT_LOG_E("ConnectToVpnExtension permission denied, uid: %{public}d", uid);
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (OHOS::system::GetBoolParameter(EDM_VPN_DISABLE_PARAM, false)) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    return RestoreKeepaliveMainProcess(uid, pid, bundleName, want.GetElement().GetAbilityName());
}

bool NetworkVpnService::IsVpnExtensionRunning(int32_t uid, const std::string &bundleName,
    const std::string &abilityName, int32_t excludePid)
{
    auto abilityManager = AAFwk::AbilityManagerClient::GetInstance();
    std::vector<AAFwk::ExtensionRunningInfo> infos;
    if (abilityManager == nullptr ||
        abilityManager->GetExtensionRunningInfos(std::numeric_limits<int>::max(), infos) != ERR_OK) {
        return false;
    }
    return std::any_of(infos.begin(), infos.end(), [uid, excludePid, &bundleName, &abilityName](const auto &info) {
        return info.uid == uid && info.pid != excludePid && info.type == AppExecFwk::ExtensionAbilityType::VPN &&
            info.extension.GetBundleName() == bundleName && info.extension.GetAbilityName() == abilityName;
    });
}

int32_t NetworkVpnService::RestoreKeepaliveMainProcess(int32_t uid, int32_t pid, const std::string &bundleName,
    const std::string &abilityName)
{
    VpnExtLifecycleGuard lifecycle(*this, uid);
    if (!lifecycle) {
        return NETMANAGER_EXT_ERR_OPERATION_FAILED;
    }
    VpnExtKeepaliveInfo info;
    if (!GetVpnExtKeepaliveInfo(uid, info) || info.bundleName != bundleName || info.abilityName != abilityName ||
        !IsVpnExtensionRunning(uid, bundleName, abilityName, pid)) {
        NETMGR_EXT_LOG_E("RestoreKeepaliveMainProcess no keepalive vpn extension, uid: %{public}d", uid);
        return NETMANAGER_EXT_ERR_OPERATION_FAILED;
    }
    std::unique_lock<ffrt::shared_mutex> lock(vpnPidMapMutex_);
    setVpnPidMap_[uid] = pid;
    lock.unlock();
    NETMGR_EXT_LOG_I("RestoreKeepaliveMainProcess uid: %{public}d, pid: %{public}d", uid, pid);
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnService::UpdateVpnExtKeepaliveLocked(int32_t uid, bool keepalive, const std::string &bundleName,
    const std::string &abilityName)
{
    if (keepalive) {
        vpnExtKeepaliveMap_[uid] = {bundleName, abilityName};
    } else if (vpnExtKeepaliveMap_.erase(uid) == 0) {
        return;
    }
    NETMGR_EXT_LOG_I("UpdateVpnExtKeepalive uid: %{public}d, keepalive: %{public}d", uid, keepalive);
}

bool NetworkVpnService::GetVpnExtKeepaliveLocked(int32_t uid, VpnExtKeepaliveInfo &info)
{
    auto it = vpnExtKeepaliveMap_.find(uid);
    if (it == vpnExtKeepaliveMap_.end()) {
        return false;
    }
    info = it->second;
    return true;
}

bool NetworkVpnService::GetVpnExtKeepaliveInfo(int32_t uid, VpnExtKeepaliveInfo &info, bool requireIdle)
{
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    return GetVpnExtKeepaliveLocked(uid, info) && (!requireIdle || NeedStopKeepaliveVpnExtLocked(uid));
}

bool NetworkVpnService::NeedStopKeepaliveVpnExtLocked(int32_t uid)
{
    {
        std::shared_lock<ffrt::shared_mutex> pidLock(vpnPidMapMutex_);
        if (setVpnPidMap_.find(uid) != setVpnPidMap_.end()) {
            return false;
        }
    }
    if (vpnObj_ != nullptr && vpnObj_->GetCallingUid() == uid) {
        return false;
    }
#ifdef SUPPORT_SYSVPN
    for (const auto &entry : vpnObjMap_) {
        const auto &vpnObj = entry.second;
        if (vpnObj != nullptr && (vpnObj->GetCallingUid() == uid ||
            (vpnObj->multiVpnInfo_ != nullptr && vpnObj->multiVpnInfo_->callingUid == uid))) {
            return false;
        }
    }
#endif // SUPPORT_SYSVPN
    return true;
}

void NetworkVpnService::StopKeepaliveVpnExtIfIdle(int32_t uid)
{
    VpnExtLifecycleGuard lifecycle(*this, uid, true);
    if (!lifecycle) {
        return;
    }
    VpnExtKeepaliveInfo info;
    if (!GetVpnExtKeepaliveInfo(uid, info, true)) {
        return;
    }
    int32_t ret = StopVpnExtensionAbility(info.bundleName, info.abilityName);
    if (ret == NETMANAGER_EXT_SUCCESS) {
        std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
        UpdateVpnExtKeepaliveLocked(uid, false, "", "");
    }
    NETMGR_EXT_LOG_I("stop idle keepalive vpn extension, uid: %{public}d, ret: %{public}d", uid, ret);
}

void NetworkVpnService::ClearDiedVpnExtKeepalive(int32_t uid, int32_t pid)
{
    VpnExtLifecycleGuard lifecycle(*this, uid, false, pid);
    if (!lifecycle) {
        return;
    }
    VpnExtKeepaliveInfo info;
    if (!GetVpnExtKeepaliveInfo(uid, info)) {
        return;
    }
    if (IsVpnExtensionRunning(uid, info.bundleName, info.abilityName, pid)) {
        NETMGR_EXT_LOG_I("keepalive vpn extension restarted, keep record, uid: %{public}d", uid);
        return;
    }
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    UpdateVpnExtKeepaliveLocked(uid, false, "", "");
}

bool NetworkVpnService::BeginVpnExtLifecycleOperation(int32_t uid, bool checkIdle, int32_t diedPid)
{
    std::lock_guard<std::mutex> lock(vpnExtLifecycleMutex_);
    if (vpnExtLifecycleOperations_.insert(uid).second) {
        return true;
    }
    // Defer cleanup to avoid blocking callbacks on an in-flight ability manager request.
    if (checkIdle) {
        vpnExtPendingIdleChecks_.insert(uid);
    }
    if (diedPid > 0) {
        vpnExtPendingDeaths_[uid].insert(diedPid);
    }
    return false;
}

void NetworkVpnService::EndVpnExtLifecycleOperation(int32_t uid)
{
    std::set<int32_t> diedPids;
    bool checkIdle = false;
    {
        std::lock_guard<std::mutex> lock(vpnExtLifecycleMutex_);
        vpnExtLifecycleOperations_.erase(uid);
        checkIdle = vpnExtPendingIdleChecks_.erase(uid) != 0;
        auto it = vpnExtPendingDeaths_.find(uid);
        if (it != vpnExtPendingDeaths_.end()) {
            diedPids = std::move(it->second);
            vpnExtPendingDeaths_.erase(it);
        }
    }
    for (int32_t pid : diedPids) {
        ClearDiedVpnExtKeepalive(uid, pid);
    }
    if (checkIdle) {
        StopKeepaliveVpnExtIfIdle(uid);
    }
}

void NetworkVpnService::StopIdleKeepaliveVpnExtensions()
{
    std::vector<int32_t> uids;
    {
        std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
        for (const auto &[uid, info] : vpnExtKeepaliveMap_) {
            uids.push_back(uid);
        }
    }
    for (int32_t uid : uids) {
        StopKeepaliveVpnExtIfIdle(uid);
    }
}

int32_t NetworkVpnService::StopVpnExtensionAbility(const AAFwk::Want &want)
{
    auto abilityManager = OHOS::AAFwk::AbilityManagerClient::GetInstance();
    // LCOV_EXCL_START
    if (abilityManager == nullptr) {
        NETMGR_EXT_LOG_E("AbilityManagerClient is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP

    int32_t uid = IPCSkeleton::GetCallingUid();
    if (!IsWantBundleNameValid(want, uid)) {
        NETMGR_EXT_LOG_I("StopVpnExtensionAbility not allowed to stop ability with different bundle name");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }
    if (!CheckVpnExtPermission(want.GetElement().GetBundleName())) {
        NETMGR_EXT_LOG_E("StopVpnExtensionAbility permission check failed");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }

    ErrCode err = abilityManager->StopExtensionAbility(
        want, nullptr, INVALID_CODE, AppExecFwk::ExtensionAbilityType::VPN);
    return err;
}

// LCOV_EXCL_START
bool NetworkVpnService::IsVpnApplication(int32_t uid)
{
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
#ifdef SUPPORT_SYSVPN
    for (const auto &vpnObjItem : vpnObjMap_) {
        if (!vpnObjItem.second) {
            continue;
        }
        if (uid == vpnObjItem.second->GetCallingUid()) {
            return true;
        }
    }
#endif // SUPPORT_SYSVPN

    if ((vpnObj_ != nullptr) && (vpnObj_->GetCallingUid() == uid)) {
        return true;
    }
    return false;
}

bool NetworkVpnService::IsAppUidInWhiteList(int32_t callingUid, int32_t appUid)
{
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);

#ifdef SUPPORT_SYSVPN
    for (const auto &vpnObjItem : vpnObjMap_) {
        if (!vpnObjItem.second) {
            continue;
        }
        if (vpnObjItem.second->IsAppUidInWhiteList(callingUid, appUid)) {
            return true;
        }
    }
#endif // SUPPORT_SYSVPN

    if (vpnObj_ != nullptr) {
        return vpnObj_->IsAppUidInWhiteList(callingUid, appUid);
    }
    return false;
}

std::string NetworkVpnService::GetBundleName()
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

    AppExecFwk::BundleInfo bundleInfo;
    auto res = bms->GetBundleInfoV9(
        bundleName,
        static_cast<int32_t>(
            static_cast<uint32_t>(AppExecFwk::GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_HAP_MODULE) |
            static_cast<uint32_t>(AppExecFwk::GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_EXTENSION_ABILITY)),
        bundleInfo, uid / USER_ID_DIVIDOR);
    if (res != 0) {
        NETMGR_EXT_LOG_E("Error GetBundleInfoV9 %{public}d", res);
    }
    std::lock_guard<std::mutex> autoLock(vpnNameMutex_);
    for (const auto &hap : bundleInfo.hapModuleInfos) {
        for (const auto &ext : hap.extensionInfos) {
            if (ext.type == AppExecFwk::ExtensionAbilityType::VPN) {
                currentVpnAbilityName_.emplace(ext.name);
            }
        }
    }

    return bundleName;
}

void NetworkVpnService::VpnHapObserver::OnExtensionStateChanged(const AppExecFwk::AbilityStateData &abilityStateData)
{
    NETMGR_EXT_LOG_I("VPN HAP is OnExtensionStateChanged");
}

void NetworkVpnService::VpnHapObserver::OnProcessCreated(const AppExecFwk::ProcessData &processData)
{
    NETMGR_EXT_LOG_I("VPN HAP is OnProcessCreated");
}

void NetworkVpnService::VpnHapObserver::OnProcessStateChanged(const AppExecFwk::ProcessData &processData)
{
    NETMGR_EXT_LOG_I("VPN HAP is OnProcessStateChanged");
}
// LCOV_EXCL_STOP

bool NetworkVpnService::IsCurrentVpnPid(int32_t uid, int32_t pid, bool &isMainProc,
    AppExecFwk::ProcessType processType, AppExecFwk::ExtensionAbilityType extensionType)
{
    std::shared_lock<ffrt::shared_mutex> lock(vpnPidMapMutex_);
    auto it = setVpnPidMap_.find(uid);
    if (it != setVpnPidMap_.end() && it->second == pid) {
        isMainProc = true;
        return true;
    }
    // LCOV_EXCL_START
    if (pid == currSetUpVpnPid_) {
        return true;
    }
    if (uid == hasOpenedVpnUid_ && hasOpenedVpnUid_ != 0) {
        if (it != setVpnPidMap_.end()) {
            NETMGR_EXT_LOG_I("IsCurrentVpnPid skip uid fallback, vpn pid record exists, pid: %{public}d, "
                "recordedPid: %{public}d", pid, it->second);
            return false;
        }
        if (extensionType == AppExecFwk::ExtensionAbilityType::VPN) {
            NETMGR_EXT_LOG_I("IsCurrentVpnPid skip vpn extension process, pid: %{public}d", pid);
            return false;
        }
        if (processType != AppExecFwk::ProcessType::NORMAL) {
            NETMGR_EXT_LOG_I("IsCurrentVpnPid skip non-main process, pid: %{public}d, processType: %{public}d",
                pid, static_cast<int32_t>(processType));
            return false;
        }
        isMainProc = true;
        return true;
    }
    // LCOV_EXCL_STOP
    return false;
}

void NetworkVpnService::UnregVpnHpObserver(const sptr<NetworkVpnService::VpnHapObserver> &vpnHapObserver)
{
    auto unRegRet =
        Singleton<AppExecFwk::AppMgrClient>::GetInstance().UnregisterApplicationStateObserver(vpnHapObserver);
    NETMGR_EXT_LOG_I("UnregisterApplicationStateObserver ret = %{public}d", unRegRet);
}

std::set<std::string> NetworkVpnService::GetCurrentVpnAbilityName()
{
    std::lock_guard<std::mutex> autoLock(vpnNameMutex_);
    return currentVpnAbilityName_;
}

bool NetworkVpnService::IsVpnCreatorLocked(int32_t uid, int32_t pid)
{
    if (uid < 0 || pid <= 0) {
        return false;
    }
    if (pid == currSetUpVpnPid_) {
        return true;
    }
#ifdef SUPPORT_SYSVPN
    for (const auto &entry : vpnObjMap_) {
        if (entry.second != nullptr && entry.second->GetCallingUid() == uid && entry.second->GetCallingPid() == pid) {
            return true;
        }
    }
#endif // SUPPORT_SYSVPN
    return false;
}

void NetworkVpnService::ClearCurrentVpnUserInfo(int32_t uid, int32_t pid, bool fromSetupVpn)
{
    std::lock_guard<std::mutex> autoLock(vpnNameMutex_);
    currentVpnBundleName_ = "";
    currentVpnAbilityName_.clear();
    std::unique_lock<ffrt::shared_mutex> lock(vpnPidMapMutex_);
    NETMGR_EXT_LOG_I("ClearCurrentVpnUserInfo clear %{public}d, pid %{public}d, fromSetupVpn %{public}d",
        uid, pid, fromSetupVpn);
    auto it = setVpnPidMap_.find(uid);
    if (fromSetupVpn && it != setVpnPidMap_.end() && it->second == pid) {
        setVpnPidMap_.erase(it);
    }
}

void NetworkVpnService::VpnHapObserver::OnProcessDied(const AppExecFwk::ProcessData &processData)
{
    if (processData.uid != uid_) {
        return;
    }
    NETMGR_EXT_LOG_I("vpn OnProcessDied %{public}d, %{public}d, processType: %{public}d, extType: %{public}d",
        processData.uid, processData.pid, static_cast<int32_t>(processData.processType),
        static_cast<int32_t>(processData.extensionType));
    bool isVpnExt = processData.extensionType == AppExecFwk::ExtensionAbilityType::VPN;
    if (isVpnExt) {
        vpnService_.ClearDiedVpnExtKeepalive(processData.uid, processData.pid);
    }
    std::unique_lock<ffrt::shared_mutex> lock(vpnService_.netVpnMutex_);
    bool isMainProc = false;
    bool isCurrentVpnPid = vpnService_.IsCurrentVpnPid(processData.uid, processData.pid, isMainProc,
        processData.processType, processData.extensionType);
    bool isVpnCreator = vpnService_.IsVpnCreatorLocked(processData.uid, processData.pid);
    VpnExtKeepaliveInfo keepaliveInfo;
    bool hasKeepalive = vpnService_.GetVpnExtKeepaliveLocked(processData.uid, keepaliveInfo);
    if (hasKeepalive) {
        needsKeepaliveExitCleanup_ = true;
    }
    if (!isCurrentVpnPid && !isVpnCreator) {
        NETMGR_EXT_LOG_I("OnProcessDied not vpn uid and pid");
        // An idle managed extension has no creator PID after its main process exits.
        bool unregister = isVpnExt && needsKeepaliveExitCleanup_ &&
            (!hasKeepalive || vpnService_.NeedStopKeepaliveVpnExtLocked(processData.uid));
        lock.unlock();
        if (unregister) {
            vpnService_.UnregVpnHpObserver(this);
        }
        return;
    }
    bool isKeepalive = !isVpnExt && hasKeepalive;
    if (!isVpnCreator && isKeepalive) {
        lock.unlock();
        OnMainProcessDied(processData);
        return;
    }
    NETMGR_EXT_LOG_I("OnProcessDied destroy vpn, pid:%{public}d keepalive:%{public}d", processData.pid, isKeepalive);
    DestroyVpnOnProcessDied(processData, isMainProc, isKeepalive);
    vpnService_.UnregVpnHpObserver(this);
    // at present, any observer without abilityname is created by setUpVpn()
    vpnService_.ClearCurrentVpnUserInfo(processData.uid, processData.pid, isMainProc);
    lock.unlock();
    vpnService_.StopKeepaliveVpnExtIfIdle(processData.uid);
}

void NetworkVpnService::VpnHapObserver::DestroyVpnOnProcessDied(const AppExecFwk::ProcessData &processData,
    bool isMainProc, bool isKeepalive)
{
    std::vector<VpnTrace> vpnTraceList;
    vpnTraceList.push_back(vpnService_.CreateVpnTrace(bundleName_,
        OPERATOR_DESTORY_VPN_START, VPN_CONNECT_CODE_SUCCESS));
    if (processData.pid == vpnService_.currSetUpVpnPid_ ||
        (!isKeepalive && processData.uid == vpnService_.hasOpenedVpnUid_)) {
        vpnService_.CloseHeldVpnFdOfVpn(vpnService_.vpnObj_);
        if ((vpnService_.vpnObj_ != nullptr) && (vpnService_.vpnObj_->Destroy() != NETMANAGER_EXT_SUCCESS)) {
            NETMGR_EXT_LOG_E("destroy vpn failed");
        }
        vpnService_.vpnObj_ = nullptr;
        vpnService_.currSetUpVpnPid_ = 0;
        vpnService_.hasOpenedVpnUid_ = 0;
    } else if (isMainProc && !isKeepalive) {
#ifdef SUPPORT_SYSVPN
        NETMGR_EXT_LOG_E("destroy multivpn");
        vpnService_.DestroyMultiVpn(processData.uid);
#endif // SUPPORT_SYSVPN
    }
#ifdef SUPPORT_SYSVPN
    vpnService_.DestroyMultiVpnByCreator(processData.uid, processData.pid);
#endif // SUPPORT_SYSVPN
    if (isMainProc && !isKeepalive) {
        StopVpnExtOnMainDied();
    }
    vpnTraceList.push_back(vpnService_.CreateVpnTrace(bundleName_,
        OPERATOR_DESTORY_VPN_SUCCESS, VPN_CONNECT_CODE_SUCCESS));
    vpnService_.ReportVpnTrace(vpnTraceList);
}

void NetworkVpnService::VpnHapObserver::StopVpnExtOnMainDied()
{
    std::set<std::string> extensionAbilityName;
    if (hasAbilityName_) {
        extensionAbilityName.emplace(abilityName_);
    } else {
        extensionAbilityName = vpnService_.GetCurrentVpnAbilityName();
    }
    for (const auto &name : extensionAbilityName) {
        auto res = vpnService_.StopVpnExtensionAbility(bundleName_, name);
        NETMGR_EXT_LOG_I("VPN HAP is OnProcessDied StopExtensionAbility res= %{public}d", res);
    }
}

void NetworkVpnService::VpnHapObserver::OnMainProcessDied(const AppExecFwk::ProcessData &processData)
{
    NETMGR_EXT_LOG_I("OnProcessDied main process died, uid: %{public}d, pid: %{public}d",
        processData.uid, processData.pid);
    {
        std::unique_lock<ffrt::shared_mutex> pidLock(vpnService_.vpnPidMapMutex_);
        auto it = vpnService_.setVpnPidMap_.find(processData.uid);
        if (it != vpnService_.setVpnPidMap_.end() && it->second == processData.pid) {
            vpnService_.setVpnPidMap_.erase(it);
        }
    }
    std::vector<VpnTrace> vpnTraceList;
    vpnTraceList.push_back(vpnService_.CreateVpnTrace(bundleName_,
        OPERATOR_PROCESS_DIE_VPN_START, VPN_CONNECT_CODE_SUCCESS));
    vpnService_.ReportVpnTrace(vpnTraceList);
    vpnService_.StopKeepaliveVpnExtIfIdle(processData.uid);
}

// LCOV_EXCL_START
void NetworkVpnService::OnRemoteDied(const wptr<IRemoteObject> &remoteObject)
{
    OnRemoteDiedInternal(remoteObject);
    StopIdleKeepaliveVpnExtensions();
}

void NetworkVpnService::OnRemoteDiedInternal(const wptr<IRemoteObject> &remoteObject)
{
    NETMGR_EXT_LOG_I("vpn OnRemoteDied");
    sptr<IRemoteObject> diedRemoted = remoteObject.promote();
    if (diedRemoted == nullptr) {
        NETMGR_EXT_LOG_E("diedRemoted is null");
        return;
    }
    sptr<IVpnEventCallback> callback = iface_cast<IVpnEventCallback>(diedRemoted);
    std::string bundleName = GetBundleName();
    std::vector<VpnTrace> vpnTraceList;
    vpnTraceList.push_back(CreateVpnTrace(bundleName, OPERATOR_REMOTE_DIE_DESTORY_VPN_START, VPN_CONNECT_CODE_SUCCESS));
#ifdef SUPPORT_SYSVPN
    if (HandleMultiVpnRemoteDied(callback, vpnTraceList)) {
        return;
    }
#endif // SUPPORT_SYSVPN
    VpnEventCallbackOwner owner = GetVpnEventCallbackOwner(diedRemoted);
    int32_t ret = RemoteUnregisterVpnEvent(callback);
#ifdef SUPPORT_SYSVPN
    {
        std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
        if (vpnObj_ != nullptr && vpnObj_->IsSystemVpn()) {
            NETMGR_EXT_LOG_W("system vpn client died");
            return;
        }
    }
#endif // SUPPORT_SYSVPN
    if (ret == NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_I("destroy vpn is VpnEvent");
        std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
        VpnExtKeepaliveInfo info;
        if (vpnObj_ != nullptr && owner.pid > 0 && GetVpnExtKeepaliveLocked(vpnObj_->GetCallingUid(), info) &&
            (owner.uid != vpnObj_->GetCallingUid() || owner.pid != vpnObj_->GetCallingPid())) {
            NETMGR_EXT_LOG_I("keep managed vpn when an event listener exits, pid: %{public}d", owner.pid);
            return;
        }
        CloseHeldVpnFdOfVpn(vpnObj_);
        if (vpnObj_ != nullptr && vpnObj_->Destroy() != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("destroy vpn is failed");
            return;
        }
        vpnObj_ = nullptr;
        vpnTraceList.push_back(CreateVpnTrace(bundleName, OPERATOR_DESTORY_VPN_SUCCESS, VPN_CONNECT_CODE_SUCCESS));
        ReportVpnTrace(vpnTraceList);
    }
}

NetworkVpnService::VpnEventCallbackOwner NetworkVpnService::GetVpnEventCallbackOwner(
    const sptr<IRemoteObject> &remoteObject)
{
    std::shared_lock<ffrt::shared_mutex> callbackLock(vpnEventCallbacksMutex_);
    auto it = vpnEventCallbackOwners_.find(remoteObject.GetRefPtr());
    if (it != vpnEventCallbackOwners_.end()) {
        return it->second;
    }
    return {-1, -1};
}

#ifdef SUPPORT_SYSVPN
bool NetworkVpnService::HandleMultiVpnRemoteDied(
    const sptr<IVpnEventCallback> &callback, std::vector<VpnTrace> &vpnTraceList)
{
    sptr<MultiVpnEventCallback> callbackInfo;
    if (RemoteUnregisterMultiVpnEvent(callback, callbackInfo) != NETMANAGER_EXT_SUCCESS || callbackInfo == nullptr) {
        return false;
    }
    std::string bundleName = callbackInfo->bundleName;
    NETMGR_EXT_LOG_I("RemoteUnregisterMultiVpnEvent userId:%{public}d bundleName:%{public}s.", callbackInfo->userId,
        bundleName.c_str());
    std::unique_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    VpnExtKeepaliveInfo info;
    if (GetVpnExtKeepaliveLocked(callbackInfo->callingUid, info)) {
        // Preserve connections owned by surviving processes.
        DestroyMultiVpnByCreator(callbackInfo->callingUid, callbackInfo->callingPid);
    } else {
        DestroyMultiVpnByUserId(callbackInfo->userId, bundleName);
    }
    vpnTraceList.push_back(CreateVpnTrace(bundleName, OPERATOR_DESTORY_VPN_SUCCESS, VPN_CONNECT_CODE_SUCCESS));
    ReportVpnTrace(vpnTraceList);
    return true;
}
#endif // SUPPORT_SYSVPN
// LCOV_EXCL_STOP

bool NetworkVpnService::AddClientDeathRecipient(const sptr<IVpnEventCallback> &callback)
{
    NETMGR_EXT_LOG_I("vpn AddClientDeathRecipient");
    if (deathRecipient_ == nullptr) {
        deathRecipient_ = new (std::nothrow) VpnAppDeathRecipient(shared_from_this());
    }
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("deathRecipient is null");
        return false;
    }
    if (callback == nullptr || callback->AsObject() == nullptr) {
        NETMGR_EXT_LOG_E("AddClientDeathRecipient callback or AsObject is null");
        return false;
    }
    if (!callback->AsObject()->AddDeathRecipient(deathRecipient_)) {
        NETMGR_EXT_LOG_E("AddClientDeathRecipient failed");
        return false;
    }
    return true;
}

void NetworkVpnService::RemoveClientDeathRecipient(const sptr<IVpnEventCallback> &callback)
{
    NETMGR_EXT_LOG_I("vpn RemoveClientDeathRecipient");
    if (deathRecipient_ == nullptr) {
        NETMGR_EXT_LOG_E("vpn deathRecipient_ is null");
        return;
    }
    callback->AsObject()->RemoveDeathRecipient(deathRecipient_);
}

void NetworkVpnService::RemoveALLClientDeathRecipient()
{
    std::unique_lock<ffrt::shared_mutex> lock(vpnEventCallbacksMutex_);
    if (deathRecipient_ != nullptr) {
        for (auto &item : vpnEventCallbacks_) {
            if (item != nullptr && item->AsObject() != nullptr) {
                item->AsObject()->RemoveDeathRecipient(deathRecipient_);
            }
        }
    }
    vpnEventCallbackOwners_.clear();
    vpnEventCallbacks_.clear();
    deathRecipient_ = nullptr;
}

void NetworkVpnService::OnVpnConnStateChanged(const VpnConnectState &state, const sptr<VpnState> &vpnState)
{
    std::vector<sptr<IVpnEventCallback>> callbacks;
    {
        std::shared_lock<ffrt::shared_mutex> lock(vpnEventCallbacksMutex_);
        callbacks = vpnEventCallbacks_;
    }
    std::string bundleName = GetBundleName();

    std::for_each(callbacks.begin(), callbacks.end(),
        [&state, &vpnState, &bundleName](const auto &callback) {
            sptr<VpnState> vpnStateBak(vpnState);
            vpnStateBak->vpnPacketName_ = bundleName;

            bool isConnected = (VpnConnectState::VPN_CONNECTED == state) ? true : false;
            callback->OnVpnStateChanged(isConnected, vpnStateBak);
        });
}

int32_t NetworkVpnService::RequestVpnPermission(int32_t uid, const std::string& bundleName,
    const std::string& abilityName, bool &isAuthorized)
{
    isAuthorized = false;
    // LCOV_EXCL_START
    if (!NetManagerPermission::IsSystemCaller()) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }

    std::string actualBundleName;
    std::string appName;
    if (GetAppNameByUid(uid, appName, actualBundleName) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("RequestVpnPermission: GetAppNameByUid failed for uid=%{public}d", uid);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    // LCOV_EXCL_STOP
    bool isPermissionAuthorized = false;
    if (bundleName == actualBundleName) {
        // LCOV_EXCL_START
        isPermissionAuthorized = CheckVpnExtPermission(uid, bundleName);
        // LCOV_EXCL_STOP
    }
    return ProcessVpnPermissionRequest(uid, bundleName, abilityName, appName, actualBundleName,
                                       isPermissionAuthorized, isAuthorized);
}

int32_t NetworkVpnService::ProcessVpnPermissionRequest(int32_t uid, const std::string& bundleName,
    const std::string& abilityName, const std::string& appName, const std::string& actualBundleName,
    bool isPermissionAuthorized, bool &isAuthorized)
{
    isAuthorized = false;
    if (bundleName != actualBundleName) {
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }

    if (isPermissionAuthorized) {
        NETMGR_EXT_LOG_D("VPN permission already authorized for bundleName: %{public}s", bundleName.c_str());
        isAuthorized = true;
        return NETMANAGER_EXT_SUCCESS;
    }
    NETMGR_EXT_LOG_I("VPN permission not authorized, show VPN dialog for bundleName: %{public}s", bundleName.c_str());
    bool isPermissionCheckDefaultOpen =
        (system::GetParameter("persist.vpn.isPermissionCheckDefaultOpen", "true") == "true");
    isAuthorized = !isPermissionCheckDefaultOpen;
    std::shared_lock<std::shared_mutex> lock(allowConnectVpnBundleNameMutex_);
    if (allowVpnStartWithoutCheckPermissions_.find(bundleName) == allowVpnStartWithoutCheckPermissions_.end()) {
        return NETMANAGER_EXT_SUCCESS;
    }
    lock.unlock();
    isAuthorized = true;
    ffrt::submit([wp = weak_from_this(), bundleName, abilityName, appName, uid] {
        // LCOV_EXCL_START
        auto sp = wp.lock();
        if (sp == nullptr) {
            return;
        }
        bool showDialogResult = sp->ShowVpnDialog(bundleName, abilityName, appName, uid);
        if (!showDialogResult) {
            NETMGR_EXT_LOG_E("Failed to show VPN dialog for bundleName: %{public}s", bundleName.c_str());
            sp->StopVpnExtensionAbility(bundleName, abilityName);
        }
        // LCOV_EXCL_STOP
    });
    return NETMANAGER_EXT_SUCCESS;
}

bool NetworkVpnService::ShowVpnDialog(const std::string &bundleName, const std::string &abilityName,
    const std::string &appName, int32_t uid)
{
    NETMGR_EXT_LOG_D("ShowVpnDialog enter, bundleName: %{public}s, abilityName: %{public}s, appName: %{public}s",
                     bundleName.c_str(), abilityName.c_str(), appName.c_str());

    auto abmc = AAFwk::AbilityManagerClient::GetInstance();
    // LCOV_EXCL_START
    if (abmc == nullptr) {
        NETMGR_EXT_LOG_E("GetInstance failed");
        return false;
    }

    AAFwk::Want want;
    want.SetElementName(VPN_DIALOG_BUNDLENAME, "VpnServiceExtAbility");
    want.SetParam("bundleName", bundleName);
    want.SetParam("abilityName", abilityName + "_ext");
    want.SetParam("appName", appName);

    auto vpnAbilityConn_ = sptr<VpnAbilityConnect>::MakeSptr(shared_from_this(), bundleName, abilityName, uid);
    auto ret = abmc->ConnectAbility(want, vpnAbilityConn_, -1);
    if (ret != 0) {
        NETMGR_EXT_LOG_E("ConnectAbility failed %{public}d", ret);
        return false;
    }
    // LCOV_EXCL_STOP
    NETMGR_EXT_LOG_I("ShowVpnDialog: waiting for user authorization");
    return true;
}

#ifdef SUPPORT_SYSVPN
void NetworkVpnService::OnMultiVpnConnStateChanged(const VpnConnectState &state, const std::string &vpnId,
    int32_t userId)
{
    std::shared_lock<ffrt::shared_mutex> lock(multiVpnEventCallbacksMutex_);
    std::for_each(multiVpnEventCallbacks_.begin(), multiVpnEventCallbacks_.end(),
        [&state, userId, vpnId](const auto &callback) {
            if (callback->userId == userId) {
                bool isConnected = (VpnConnectState::VPN_CONNECTED == state) ? true : false;
                callback->callback->OnMultiVpnStateChanged(isConnected, callback->bundleName, vpnId);
            }
        });
}

int32_t NetworkVpnService::GetVpnConfigToAnco(std::vector<std::string>& dnsAddresses)
{
    // LCOV_EXCL_START
    if (!NetManagerPermission::IsSystemCaller()) {
        return NETMANAGER_ERR_NOT_SYSTEM_CALL;
    }
    // LCOV_EXCL_STOP
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    if (vpnObj_ == nullptr || vpnObj_->GetVpnConfig() == nullptr) {
        NETMGR_EXT_LOG_E("GetVpnConfigToAnco failed, vpnObj_ is null");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    if (vpnObj_->GetVpnConfig()->acceptedApplications_.size() > 0) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    dnsAddresses = vpnObj_->GetVpnConfig()->dnsAddresses_;
    return NETMANAGER_EXT_SUCCESS;
}
#endif

#ifdef ENABLE_VPN_FOR_USER0
int32_t NetworkVpnService::UpdateVpnPermission(const std::string &value)
{
    if (!NetManagerPermission::CheckPermission(Permission::ENTERPRISE_VPN)) {
        NETMGR_EXT_LOG_E("UpdateVpnPermission permission denied");
        return NETMANAGER_EXT_ERR_PERMISSION_DENIED;
    }

    if (value != "0" && value != "1") {
        NETMGR_EXT_LOG_E("UpdateVpnPermission invalid value: %{public}s", value.c_str());
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }

    int32_t uid = IPCSkeleton::GetCallingUid();
    std::string actualBundleName;
    std::string appName;
    if (GetAppNameByUid(uid, appName, actualBundleName) != NETMANAGER_EXT_SUCCESS || actualBundleName.empty()) {
        NETMGR_EXT_LOG_E("UpdateVpnPermission: GetAppNameByUid failed or empty bundleName for uid=%{public}d", uid);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    std::string serverKey = actualBundleName;
#ifdef SUPPORT_SYSVPN
    int32_t userId = AppExecFwk::Constants::UNSPECIFIED_USERID;
    if (AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId) == ERR_OK) {
        serverKey = actualBundleName + "_" + std::to_string(userId);
    }
#endif

    int32_t ret = NETMANAGER_EXT_SUCCESS;
    std::string currentValue;
    if (NetDataShareHelperUtilsIface::Query(VPNEXT_MODE_URI, serverKey, currentValue) == NETMANAGER_EXT_SUCCESS
        && currentValue == value) {
        NETMGR_EXT_LOG_I("UpdateVpnPermission value unchanged, skip write, key=%{public}s", serverKey.c_str());
    } else {
        ret = NetDataShareHelperUtilsIface::Update(VPNEXT_MODE_URI, serverKey, value);
        if (ret != NETMANAGER_EXT_SUCCESS) {
            NETMGR_EXT_LOG_E("Update ENTERPRISE_VPN permission failed, key=%{public}s, ret=%{public}d",
                serverKey.c_str(), ret);
            return ret;
        }
        NETMGR_EXT_LOG_I("Update ENTERPRISE_VPN permission success, key=%{public}s", serverKey.c_str());
    }
    {
        std::unique_lock<ffrt::shared_mutex> lock(vpnExtPermissionCacheMutex_);
        if (value == "1") {
            vpnExtPermissionCache_[serverKey] = true;
            vpnExtPermissionCache_[actualBundleName] = true;
        } else {
            vpnExtPermissionCache_.erase(serverKey);
            vpnExtPermissionCache_.erase(actualBundleName);
        }
    }

    return ret;
}
#endif

int32_t NetworkVpnService::GetConnectedVpnConfigList(int32_t userId, std::vector<sptr<VpnConfig>> &vpnConfigList)
{
    int32_t checkPermission = CheckIpcPermission(std::string(Permission::MANAGE_VPN));
    if (checkPermission != NETMANAGER_SUCCESS) {
        return checkPermission;
    }
    if (userId < 0) {
        NETMGR_EXT_LOG_E("GetConnectedVpnConfigList userId invalid: %{public}d", userId);
        return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
    }
    std::shared_lock<ffrt::shared_mutex> lock(netVpnMutex_);
    vpnConfigList.clear();
    if (vpnObj_ != nullptr) {
        sptr<VpnConfig> config = vpnObj_->GetVpnConfig();
        // IsVpnConnecting() gates the legacy branch the same way vpnConnectState gates the
        // multi-instance branch below: both are set in NetVpnImpl::SetUp() when the connected
        // notification fires, before the vpn object is published under netVpnMutex_.
        if (config != nullptr && vpnObj_->GetUserId() == userId && vpnObj_->IsVpnConnecting()) {
            vpnConfigList.push_back(config);
        }
    }
#ifdef SUPPORT_SYSVPN
    for (const auto &entry : vpnObjMap_) {
        std::shared_ptr<NetVpnImpl> vpnObj = entry.second;
        if (vpnObj == nullptr || vpnObj->multiVpnInfo_ == nullptr) {
            NETMGR_EXT_LOG_D("GetConnectedVpnConfigList skip vpnId:%{public}s, vpnObj invalid", entry.first.c_str());
            continue;
        }
        if (vpnObj->multiVpnInfo_->vpnConnectState != VpnConnectState::VPN_CONNECTED) {
            NETMGR_EXT_LOG_D("GetConnectedVpnConfigList skip vpnId:%{public}s state:%{public}d not connected",
                entry.first.c_str(), static_cast<int32_t>(vpnObj->multiVpnInfo_->vpnConnectState));
            continue;
        }
        if (vpnObj->multiVpnInfo_->userId != userId) {
            continue;
        }
        sptr<VpnConfig> config = vpnObj->GetVpnConfig();
        if (config == nullptr) {
            NETMGR_EXT_LOG_E("GetConnectedVpnConfigList failed, config invalid");
            continue;
        }
        vpnConfigList.push_back(config);
    }
#endif // SUPPORT_SYSVPN
    NETMGR_EXT_LOG_I("GetConnectedVpnConfigList userId:%{public}d size:%{public}zu", userId, vpnConfigList.size());
    return NETMANAGER_EXT_SUCCESS;
}

void NetworkVpnService::VpnAbilityConnect::OnAbilityDisconnectDone(const AppExecFwk::ElementName &element,
    int32_t resultCode)
{
    NETMANAGER_EXT_LOGI("disconnect done");
    if (element.GetBundleName() != std::string(VPN_DIALOG_BUNDLENAME)) {
        return;
    }
    auto service = service_.lock();
    if (service == nullptr) {
        return;
    }
    // LCOV_EXCL_START
    if (!service->CheckVpnExtPermission(uid_, bundleName_)) {
        service->StopVpnExtensionAbility(bundleName_, abilityName_);
    }
    // LCOV_EXCL_STOP
}

} // namespace NetManagerStandard
} // namespace OHOS

