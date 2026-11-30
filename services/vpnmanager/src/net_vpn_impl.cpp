/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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

#include "net_vpn_impl.h"

#include <algorithm>
#include <cctype>
#include <list>

#include "bundle_mgr_client.h"
#include "ipc_skeleton.h"
#include "iservice_registry.h"
#include "os_account_manager.h"
#include "system_ability_definition.h"

#include "net_conn_client.h"
#include "net_manager_center.h"
#include "net_manager_constants.h"
#include "net_manager_ext_constants.h"
#include "netmanager_base_common_utils.h"
#include "netmgr_ext_log_wrapper.h"
#include "netsys_controller.h"
#ifdef SUPPORT_SYSVPN
#include "sysvpn_config.h"
#include "multi_vpn_helper.h"
#endif // SUPPORT_SYSVPN

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr int32_t INVALID_UID = -1;
constexpr int32_t IPV4_NET_MASK_MAX_LENGTH = 32;
constexpr int32_t IPV6_NET_MASK_MAX_LENGTH = 128;
constexpr int32_t VPN_MTU_MIN = 576;
constexpr int32_t VPN_MTU_MAX = 1500;
constexpr const char *IPV4_DEFAULT_ROUTE_ADDR = "0.0.0.0";
constexpr const char *IPV6_DEFAULT_ROUTE_ADDR = "fe80::";
constexpr int32_t BITS_24 = 24;
constexpr int32_t BITS_16 = 16;
constexpr int32_t BITS_8 = 8;
constexpr const char *IPADDR_DELIMITER = ".";
constexpr const char *PPP_CARD_NAME = "ppp-vpn";
constexpr const char *XFRM_CARD_NAME = "xfrm-vpn";
constexpr const char *MULTI_TUN_CARD_NAME = "multitun-vpn";
constexpr const char *INNER_CHL_NAME = "inner-chl";

using UidRange = std::pair<int32_t, int32_t>;

std::vector<UidRange> NormalizeUidRangeRules(const std::vector<int32_t> &beginUids,
    const std::vector<int32_t> &endUids)
{
    std::vector<UidRange> ranges;
    for (size_t i = 0; i < std::min(beginUids.size(), endUids.size()); ++i) {
        if (beginUids[i] <= endUids[i]) {
            ranges.emplace_back(beginUids[i], endUids[i]);
        }
    }
    std::sort(ranges.begin(), ranges.end());
    ranges.erase(std::unique(ranges.begin(), ranges.end()), ranges.end());
    return ranges;
}

void SubtractUidRangeRules(const std::vector<int32_t> &sourceBegin, const std::vector<int32_t> &sourceEnd,
    const std::vector<UidRange> &excluded, std::vector<int32_t> &resultBegin, std::vector<int32_t> &resultEnd)
{
    auto source = NormalizeUidRangeRules(sourceBegin, sourceEnd);
    for (const auto &range : source) {
        if (!std::binary_search(excluded.begin(), excluded.end(), range)) {
            resultBegin.emplace_back(range.first);
            resultEnd.emplace_back(range.second);
        }
    }
}

bool HasWhitespace(const std::string &value)
{
    return std::any_of(value.begin(), value.end(),
        [](unsigned char ch) { return std::isspace(ch) != 0; });
}

bool IsAddressFamilyConsistent(const INetAddr &address, bool isIpv4)
{
    auto expectedFamily = isIpv4 ? INetAddr::IpType::IPV4 : INetAddr::IpType::IPV6;
    return (address.family_ == INetAddr::IpType::UNKNOWN || address.family_ == expectedFamily) &&
        (address.type_ == INetAddr::IpType::UNKNOWN || address.type_ == expectedFamily);
}

bool IsAddressValidForUpdate(const INetAddr &address, const VpnConfig &config)
{
    bool isIpv4 = CommonUtils::IsValidIPV4(address.address_);
    bool isIpv6 = CommonUtils::IsValidIPV6(address.address_);
    if ((!isIpv4 && !isIpv6) || address.prefixlen_ == 0 ||
        !IsAddressFamilyConsistent(address, isIpv4)) {
        return false;
    }
    if (isIpv4) {
        return config.isAcceptIPv4_ && address.prefixlen_ <= IPV4_NET_MASK_MAX_LENGTH;
    }
    return config.isAcceptIPv6_ && address.prefixlen_ <= IPV6_NET_MASK_MAX_LENGTH;
}

bool IsRouteValidForUpdate(const Route &route, const VpnConfig &config, const std::string &ifName)
{
    bool isIpv4 = CommonUtils::IsValidIPV4(route.destination_.address_);
    bool isIpv6 = CommonUtils::IsValidIPV6(route.destination_.address_);
    if ((!isIpv4 && !isIpv6) || !IsAddressFamilyConsistent(route.destination_, isIpv4) ||
        (!route.iface_.empty() && route.iface_ != ifName)) {
        return false;
    }
    if ((isIpv4 && (!config.isAcceptIPv4_ || route.destination_.prefixlen_ > IPV4_NET_MASK_MAX_LENGTH)) ||
        (isIpv6 && (!config.isAcceptIPv6_ || route.destination_.prefixlen_ > IPV6_NET_MASK_MAX_LENGTH))) {
        return false;
    }
    if (route.gateway_.address_.empty()) {
        return true;
    }
    bool gatewayValid = isIpv4 ? CommonUtils::IsValidIPV4(route.gateway_.address_)
                               : CommonUtils::IsValidIPV6(route.gateway_.address_);
    return gatewayValid && IsAddressFamilyConsistent(route.gateway_, isIpv4);
}

bool AreImmutableFieldsValid(const VpnConfig &oldConfig, const VpnConfig &newConfig)
{
    return newConfig.vpnId_ == oldConfig.vpnId_ && newConfig.isLegacy_ == oldConfig.isLegacy_ &&
        newConfig.isMetered_ == oldConfig.isMetered_ && newConfig.isBlocking_ == oldConfig.isBlocking_ &&
        newConfig.isLocalNetworkRouted_ == oldConfig.isLocalNetworkRouted_;
}

bool AreUpdateAddressesValid(const VpnConfig &config)
{
    bool hasIpv4Address = false;
    bool hasIpv6Address = false;
    for (const auto &address : config.addresses_) {
        if (!IsAddressValidForUpdate(address, config)) {
            return false;
        }
        hasIpv4Address = hasIpv4Address || CommonUtils::IsValidIPV4(address.address_);
        hasIpv6Address = hasIpv6Address || CommonUtils::IsValidIPV6(address.address_);
    }
    return (!config.isAcceptIPv4_ || hasIpv4Address) && (!config.isAcceptIPv6_ || hasIpv6Address);
}

bool AreUpdateDnsAddressesValid(const VpnConfig &config)
{
    return std::all_of(config.dnsAddresses_.begin(), config.dnsAddresses_.end(), [&config](const std::string &dns) {
        bool isIpv4 = CommonUtils::IsValidIPV4(dns);
        bool isIpv6 = CommonUtils::IsValidIPV6(dns);
        return (isIpv4 && config.isAcceptIPv4_) || (isIpv6 && config.isAcceptIPv6_);
    });
}

bool AreUpdateNamesValid(const VpnConfig &config)
{
    auto invalidString = [](const std::string &value) {
        return value.empty() || HasWhitespace(value);
    };
    return std::none_of(config.searchDomains_.begin(), config.searchDomains_.end(), invalidString) &&
        std::none_of(config.acceptedApplications_.begin(), config.acceptedApplications_.end(), invalidString) &&
        std::none_of(config.refusedApplications_.begin(), config.refusedApplications_.end(), invalidString);
}

bool IsUpdateConfigValid(const VpnConfig &oldConfig, const VpnConfig &newConfig, const std::string &ifName)
{
    if (newConfig.addresses_.empty() || (!newConfig.isAcceptIPv4_ && !newConfig.isAcceptIPv6_) ||
        newConfig.mtu_ < VPN_MTU_MIN || newConfig.mtu_ > VPN_MTU_MAX ||
        !AreImmutableFieldsValid(oldConfig, newConfig) ||
        (!newConfig.acceptedApplications_.empty() && !newConfig.refusedApplications_.empty())) {
        return false;
    }
    if (!AreUpdateAddressesValid(newConfig) || !AreUpdateDnsAddressesValid(newConfig) ||
        !AreUpdateNamesValid(newConfig)) {
        return false;
    }
    return std::none_of(newConfig.routes_.begin(), newConfig.routes_.end(),
        [&newConfig, &ifName](const Route &route) {
            return !IsRouteValidForUpdate(route, newConfig, ifName);
        });
}
} // namespace

NetVpnImpl::NetVpnImpl(sptr<VpnConfig> config, const std::string &pkg, int32_t userId, std::vector<int32_t> &activeUserIds)
    : vpnConfig_(config), pkgName_(pkg), userId_(userId), activeUserIds_(activeUserIds)
{
    netSupplierInfo_ = new (std::nothrow) NetSupplierInfo();
    if (netSupplierInfo_ == nullptr) {
        NETMGR_EXT_LOG_E("NetSupplierInfo new failed");
    }
#ifdef SUPPORT_SYSVPN
    if (netSupplierInfo_ != nullptr) {
        netSupplierInfo_->uid_ = IPCSkeleton::GetCallingUid();
    }
#endif // SUPPORT_SYSVPN
}

int32_t NetVpnImpl::RegisterConnectStateChangedCb(std::shared_ptr<IVpnConnStateCb> callback)
{
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("Register vpn connect callback is null.");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    connChangedCb_ = callback;
    return NETMANAGER_EXT_SUCCESS;
}

void NetVpnImpl::NotifyConnectState(const VpnConnectState &state)
{
    if (isInternalChannel_) {
        return;
    }
    if (connChangedCb_ == nullptr) {
        NETMGR_EXT_LOG_E("NotifyConnectState connect callback is null.");
        return;
    }
    std::string vpnId = "";
#ifdef SUPPORT_SYSVPN
    vpnId = (multiVpnInfo_ != nullptr) ? multiVpnInfo_->vpnId : "";
    if (multiVpnInfo_ != nullptr) {
        multiVpnInfo_->vpnConnectState = state;
        connChangedCb_->OnMultiVpnConnStateChanged(state, vpnId);
    }
#endif // SUPPORT_SYSVPN
    if (vpnConfig_ == nullptr) {
        NETMGR_EXT_LOG_E("NotifyConnectState vpnConfig_ is null.");
        return;
    }
    sptr<VpnState> vpnState = sptr<VpnState>::MakeSptr(GetInterfaceName(), GetVpnIfAddr(), vpnId,
                                                       IsGlobalVpn(), vpnConfig_->routes_,
                                                       vpnConfig_->dnsAddresses_);
    connChangedCb_->OnVpnConnStateChanged(state, vpnState);
    if (userId_ == 0) {
        return;
    }
    connChangedCb_->SendConnStateChanged(state, 0, vpnId);
}

bool NetVpnImpl::IsGlobalVpn()
{
    int32_t validAcceptedApps = 0;
    int32_t validRefusedApps = 0;

    if (vpnConfig_ == nullptr) {
        return false;
    }

    for (auto &e : vpnConfig_->acceptedApplications_) {
        if (!e.empty()) {
            ++validAcceptedApps;
        }
    }

    for (auto &e : vpnConfig_->refusedApplications_) {
        if (!e.empty()) {
            ++validRefusedApps;
        }
    }

    NETMGR_EXT_LOG_I("IsGlobalVpn: refused = %{public}d accepted = %{public}d routed = %{public}d",
                     validRefusedApps, validAcceptedApps, static_cast<int>(vpnConfig_->routes_.size()));

    return (validAcceptedApps == 0) &&
           (validRefusedApps == 0);
}

std::string NetVpnImpl::GetVpnIfAddr()
{
    std::string ifAddr = "";
#ifdef SUPPORT_SYSVPN
// LCOV_EXCL_START
    if (IsSystemVpn()) {
        sptr<SysVpnConfig> sysVpnConfig = GetSysVpnConfig();
        if (sysVpnConfig != nullptr && !sysVpnConfig->localAddresses_.empty()) {
            ifAddr = sysVpnConfig->localAddresses_.back().address_;
        }
// LCOV_EXCL_STOP
    } else
#endif
    if (vpnConfig_ != nullptr && !vpnConfig_->addresses_.empty()) {
        ifAddr = vpnConfig_->addresses_.back().address_;
    }

    return ifAddr;
}

void NetVpnImpl::SetNetSupplierInfoIdent(const std::string &ident)
{
    if (netSupplierInfo_ == nullptr) {
        NETMGR_EXT_LOG_E("SetNetSupplierInfoIdent netSupplierInfo_ is nullptr");
        return;
    }
    netSupplierInfo_->ident_ = ident;
}

void NetVpnImpl::AddUidRange(int32_t start, int32_t end)
{
    beginUids_.push_back(start);
    endUids_.push_back(end);
}

int32_t NetVpnImpl::NetworkAddUids()
{
    return NetsysController::GetInstance().NetworkAddUids(netId_,
        beginUids_, endUids_, 0);
}

int32_t NetVpnImpl::NetworkDelUids()
{
    return NetsysController::GetInstance().NetworkDelUids(netId_,
        beginUids_, endUids_, 0);
}

int32_t NetVpnImpl::UpdateVpnConfig(const sptr<VpnConfig> &config)
{
    if (config == nullptr || vpnConfig_ == nullptr || !isVpnConnecting_) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig invalid vpn state or config");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    if (!IsUpdateConfigValid(*vpnConfig_, *config, GetInterfaceName())) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig configuration validation failed");
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }

    VpnConfigUpdateContext context;
    int32_t result = PrepareVpnConfigUpdate(*config, context);
    if (result != NETMANAGER_EXT_SUCCESS) {
        return result;
    }
    VpnConfigUpdateAttempts attempts;
    result = ApplyVpnConfigUpdate(context, attempts);
    if (result != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig failed, start rollback, error:%{public}d", result);
        RollbackVpnConfigUpdate(context, attempts);
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    CommitVpnConfigUpdate(config, context);
    NETMGR_EXT_LOG_I("UpdateVpnConfig success, address:%{public}zu route:%{public}zu dns:%{public}zu",
        config->addresses_.size(), config->routes_.size(), config->dnsAddresses_.size());
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::PrepareVpnConfigUpdate(const VpnConfig &config, VpnConfigUpdateContext &context)
{
    if (BuildNetLinkInfo(*vpnConfig_, context.oldLinkInfo, context.oldDnsIpv4, context.oldDnsIpv6, true, false) !=
        NETMANAGER_EXT_SUCCESS ||
        BuildNetLinkInfo(config, context.newLinkInfo, context.newDnsIpv4, context.newDnsIpv6, false, true) !=
        NETMANAGER_EXT_SUCCESS) {
        return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
    }
    if (BuildUidRanges(config, context.newBeginUids, context.newEndUids) != NETMANAGER_EXT_SUCCESS) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    auto oldUidRanges = NormalizeUidRangeRules(beginUids_, endUids_);
    auto newUidRanges = NormalizeUidRangeRules(context.newBeginUids, context.newEndUids);
    SubtractUidRangeRules(context.newBeginUids, context.newEndUids, oldUidRanges,
        context.newOnlyBegin, context.newOnlyEnd);
    SubtractUidRangeRules(beginUids_, endUids_, newUidRanges, context.oldOnlyBegin, context.oldOnlyEnd);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::ApplyVpnConfigUpdate(const VpnConfigUpdateContext &context,
    VpnConfigUpdateAttempts &attempts)
{
    auto &netsys = NetsysController::GetInstance();
    int32_t result = NETMANAGER_SUCCESS;
    if (!context.newOnlyBegin.empty()) {
        attempts.addNewUids = true;
        result = netsys.NetworkAddUids(netId_, context.newOnlyBegin, context.newOnlyEnd, priorityId_);
    }
    if (result == NETMANAGER_SUCCESS) {
        attempts.updateLinkInfo = true;
        result = NetManagerCenter::GetInstance().UpdateNetLinkInfo(netSupplierId_, context.newLinkInfo);
    }
    if (result == NETMANAGER_SUCCESS) {
        attempts.updateDnsFamily = true;
        result = netsys.SetNetworkDnsFamilyCapability(
            static_cast<uint16_t>(netId_), context.newDnsIpv4, context.newDnsIpv6);
    }
    if (result == NETMANAGER_SUCCESS && !context.oldOnlyBegin.empty()) {
        attempts.deleteOldUids = true;
        result = netsys.NetworkDelUids(netId_, context.oldOnlyBegin, context.oldOnlyEnd, priorityId_);
    }
    return result;
}

void NetVpnImpl::RollbackVpnConfigUpdate(const VpnConfigUpdateContext &context,
    const VpnConfigUpdateAttempts &attempts)
{
    auto &netsys = NetsysController::GetInstance();
    if (attempts.deleteOldUids && netsys.NetworkAddUids(
        netId_, context.oldOnlyBegin, context.oldOnlyEnd, priorityId_) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig rollback old UID ranges failed");
    }
    if (attempts.updateDnsFamily && netsys.SetNetworkDnsFamilyCapability(
        static_cast<uint16_t>(netId_), context.oldDnsIpv4, context.oldDnsIpv6) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig rollback DNS family capability failed");
    }
    if (attempts.updateLinkInfo && NetManagerCenter::GetInstance().UpdateNetLinkInfo(
        netSupplierId_, context.oldLinkInfo) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig rollback NetLinkInfo failed");
    }
    if (attempts.addNewUids && netsys.NetworkDelUids(
        netId_, context.newOnlyBegin, context.newOnlyEnd, priorityId_) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("UpdateVpnConfig rollback new UID ranges failed");
    }
}

void NetVpnImpl::CommitVpnConfigUpdate(const sptr<VpnConfig> &config, VpnConfigUpdateContext &context)
{
    vpnConfig_ = config;
    beginUids_ = std::move(context.newBeginUids);
    endUids_ = std::move(context.newEndUids);
    dnsIpv4Enable_ = context.newDnsIpv4;
    dnsIpv6Enable_ = context.newDnsIpv6;
}

uint32_t NetVpnImpl::GetNetSupplierId() const
{
    return netSupplierId_;
}

uint32_t NetVpnImpl::GetVpnInterffaceToId(const std::string &ifName)
{
    if (ifName.find(XFRM_CARD_NAME) != std::string::npos) {
        return CommonUtils::StrToUint(ifName.substr(strlen(XFRM_CARD_NAME)));
    } else if (ifName.find(PPP_CARD_NAME) != std::string::npos) {
        return CommonUtils::StrToUint(ifName.substr(strlen(PPP_CARD_NAME)));
    } else if (ifName.find(MULTI_TUN_CARD_NAME) != std::string::npos) {
        return CommonUtils::StrToUint(ifName.substr(strlen(MULTI_TUN_CARD_NAME)));
    } else if (ifName.find(INNER_CHL_NAME) != std::string::npos) {
        return CommonUtils::StrToUint(ifName.substr(strlen(INNER_CHL_NAME)));
    }
    return 0;
}

int32_t NetVpnImpl::SetNetId(const std::string &ident,
                             const VpnEventType &legacy, NetConnClient &netConnClientIns)
{
    std::list<int32_t> netIdList;
    netConnClientIns.GetNetIdByIdentifier(ident, netIdList);
    if (netIdList.size() == 0) {
        NETMGR_EXT_LOG_E("get netId failed, netId list size is 0");
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_INTERNAL_ERROR, "get Net id failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    netId_ = *(netIdList.begin());
    NETMGR_EXT_LOG_I("vpn network netid: %{public}d", netId_);
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::SetUp(bool isInternalChannel)
{
    if (vpnConfig_ == nullptr) {
        NETMGR_EXT_LOG_E("VpnConnect vpnConfig_ is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    NETMGR_EXT_LOG_I("SetUp interface name:%{public}s", GetInterfaceName().c_str());
    VpnEventType legacy = IsInternalVpn() ? VpnEventType::TYPE_LEGACY : VpnEventType::TYPE_EXTENDED;

    auto &netConnClientIns = NetConnClient::GetInstance();
    if (!RegisterNetSupplier(netConnClientIns, isInternalChannel)) {
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_REG_NET_SUPPLIER_ERROR,
                                                 "register Supplier failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (!UpdateNetSupplierInfo(netConnClientIns, true)) {
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_UPDATE_SUPPLIER_INFO_ERROR,
                                                 "update Supplier info failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (!UpdateNetLinkInfo()) {
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_UPDATE_NETLINK_INFO_ERROR,
                                                 "update link info failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (SetNetId(GetInterfaceName(), legacy, netConnClientIns) != NETMANAGER_EXT_SUCCESS) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (NetsysController::GetInstance().SetNetworkDnsFamilyCapability(
        static_cast<uint16_t>(netId_), dnsIpv4Enable_, dnsIpv6Enable_) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("vpn set DNS family capability failed, continue VPN setup");
    }

    isInternalChannel_ = isInternalChannel;
    priorityId_ = GetVpnInterffaceToId(GetInterfaceName());

    SetAllUidRanges();
    if (NetsysController::GetInstance().NetworkAddUids(netId_, beginUids_,
        endUids_, priorityId_) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("vpn set whitelist rule error");
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_SET_APP_UID_RULE_ERROR,
                                                 "set app uid rule failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
#ifdef SUPPORT_SYSVPN
    ProcessUpRules(true);
    if (!IsSystemVpn()) {
        NotifyConnectState(VpnConnectState::VPN_CONNECTED);
    }
#else
    NotifyConnectState(VpnConnectState::VPN_CONNECTED);
#endif
    isVpnConnecting_ = true;
    return NETMANAGER_EXT_SUCCESS;
}

void NetVpnImpl::SetAllUidRanges()
{
    beginUids_.clear();
    endUids_.clear();
    if (vpnConfig_ != nullptr) {
        BuildUidRanges(*vpnConfig_, beginUids_, endUids_);
    }
}

int32_t NetVpnImpl::ResumeUids()
{
    if (!isVpnConnecting_) {
        NETMGR_EXT_LOG_I("unecessary to resume uids");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    if (NetsysController::GetInstance().NetworkAddUids(netId_, beginUids_, endUids_, priorityId_)) {
        NETMGR_EXT_LOG_E("vpn set whitelist rule error");
        VpnEventType legacy = IsInternalVpn() ? VpnEventType::TYPE_LEGACY : VpnEventType::TYPE_EXTENDED;
        VpnHisysEvent::SendFaultEventConnSetting(legacy, VpnEventErrorType::ERROR_SET_APP_UID_RULE_ERROR,
            "set app uid rule failed");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }

    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::Destroy()
{
#ifdef SUPPORT_SYSVPN
    ProcessUpRules(false);
#endif // SUPPORT_SYSVPN
    VpnEventType legacy = IsInternalVpn() ? VpnEventType::TYPE_LEGACY : VpnEventType::TYPE_EXTENDED;
    if (NetsysController::GetInstance().NetworkDelUids(netId_, beginUids_, endUids_, priorityId_)) {
        NETMGR_EXT_LOG_W("vpn remove whitelist rule error");
        VpnHisysEvent::SendFaultEventConnDestroy(legacy, VpnEventErrorType::ERROR_SET_APP_UID_RULE_ERROR,
                                                 "remove app uid rule failed");
    }

    auto &netConnClientIns = NetConnClient::GetInstance();
    DelNetLinkInfo(netConnClientIns);
    UpdateNetSupplierInfo(netConnClientIns, false);
    UnregisterNetSupplier(netConnClientIns);
#ifdef SUPPORT_SYSVPN
    if (!IsSystemVpn()) {
        NotifyConnectState(VpnConnectState::VPN_DISCONNECTED);
    }
#else
    NotifyConnectState(VpnConnectState::VPN_DISCONNECTED);
#endif
    isVpnConnecting_ = false;
    return NETMANAGER_EXT_SUCCESS;
}

#ifdef SUPPORT_SYSVPN
int32_t NetVpnImpl::GetVpnCertData(const int32_t certType, std::vector<int8_t> &certData)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::GetConnectedSysVpnConfig(sptr<SysVpnConfig> &vpnConfig)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::NotifyConnectStage(const std::string &stage, const int32_t &result)
{
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::GetSysVpnCertUri(const int32_t certType, std::string &certUri)
{
    return NETMANAGER_EXT_SUCCESS;
}

bool NetVpnImpl::IsSystemVpn()
{
    return false;
}

sptr<SysVpnConfig> NetVpnImpl::GetSysVpnConfig()
{
    return nullptr;
}

void NetVpnImpl::ProcessUpRules(bool isUp)
{
    if (vpnConfig_ != nullptr && !vpnConfig_->addresses_.empty()) {
        std::vector<std::string> extMessages;
        INetAddr netAddr = vpnConfig_->addresses_.front();
        extMessages.emplace_back(netAddr.address_);
        NetsysController::GetInstance().UpdateVpnRules(netId_, extMessages, isUp);
    }
}
#endif // SUPPORT_SYSVPN

bool NetVpnImpl::RegisterNetSupplier(NetConnClient &netConnClientIns, bool isInternalChannel)
{
    if (netSupplierId_) {
        NETMGR_EXT_LOG_E("NetSupplier [%{public}d] has been registered ", netSupplierId_);
        return false;
    }
    std::set<NetCap> netCap;
    netCap.insert(NET_CAPABILITY_INTERNET);
    if (isInternalChannel) {
        netCap.insert(NET_CAPABILITY_INTERNAL_CHANNEL);
    }
    if (vpnConfig_->isMetered_ == false) {
        netCap.insert(NET_CAPABILITY_NOT_METERED);
    }
    if (netConnClientIns.RegisterNetSupplier(BEARER_VPN, GetInterfaceName(), netCap,
        netSupplierId_) != NETMANAGER_SUCCESS) {
        NETMGR_EXT_LOG_E("vpn netManager RegisterNetSupplier error.");
        return false;
    }
    NETMGR_EXT_LOG_I("vpn RegisterNetSupplier netSupplierId_[%{public}d]", netSupplierId_);
    return true;
}

void NetVpnImpl::UnregisterNetSupplier(NetConnClient &netConnClientIns)
{
    if (!netSupplierId_) {
        NETMGR_EXT_LOG_E("NetSupplier [%{public}d] has been unregistered ", netSupplierId_);
        return;
    }
    if (!netConnClientIns.UnregisterNetSupplier(netSupplierId_)) {
        netSupplierId_ = 0;
    }
}

bool NetVpnImpl::UpdateNetSupplierInfo(NetConnClient &netConnClientIns, bool isAvailable)
{
    if (!netSupplierId_) {
        NETMGR_EXT_LOG_E("vpn UpdateNetSupplierInfo error, netSupplierId is zero");
        return false;
    }
    if (netSupplierInfo_ == nullptr) {
        NETMGR_EXT_LOG_E("vpn UpdateNetSupplierInfo netSupplierInfo_ is nullptr");
        return false;
    }
    netSupplierInfo_->isAvailable_ = isAvailable;
    netConnClientIns.UpdateNetSupplierInfo(netSupplierId_, netSupplierInfo_);
    return true;
}

void NetVpnImpl::UpdateAddress(sptr<NetLinkInfo>& linkInfo)
{
#ifdef SUPPORT_SYSVPN
// LCOV_EXCL_START
    if (IsSystemVpn()) {
        sptr<SysVpnConfig> sysVpnConfig = GetSysVpnConfig();
        if (sysVpnConfig != nullptr && !sysVpnConfig->localAddresses_.empty()) {
            linkInfo->netAddrList_.assign(sysVpnConfig->localAddresses_.begin(),
                sysVpnConfig->localAddresses_.end());
        }
// LCOV_EXCL_STOP
    } else {
#endif
        linkInfo->netAddrList_.assign(vpnConfig_->addresses_.begin(), vpnConfig_->addresses_.end());
#ifdef SUPPORT_SYSVPN
    }
#endif
}
bool NetVpnImpl::UpdateNetLinkInfo()
{
    if (vpnConfig_ == nullptr) {
        NETMGR_EXT_LOG_E("vpnConfig_ is nullptr");
        return false;
    }
    sptr<NetLinkInfo> linkInfo;
    bool dnsIpv4Enable = false;
    bool dnsIpv6Enable = false;
    if (BuildNetLinkInfo(*vpnConfig_, linkInfo, dnsIpv4Enable, dnsIpv6Enable) != NETMANAGER_EXT_SUCCESS) {
        return false;
    }
    NetManagerCenter::GetInstance().UpdateNetLinkInfo(netSupplierId_, linkInfo);
    dnsIpv4Enable_ = dnsIpv4Enable;
    dnsIpv6Enable_ = dnsIpv6Enable;
    return true;
}

int32_t NetVpnImpl::BuildNetLinkInfo(const VpnConfig &config, sptr<NetLinkInfo> &linkInfo,
    bool &dnsIpv4Enable, bool &dnsIpv6Enable, bool useEffectiveAddresses, bool strictDnsValidation)
{
    linkInfo = new (std::nothrow) NetLinkInfo();
    if (linkInfo == nullptr) {
        NETMGR_EXT_LOG_E("linkInfo is nullptr");
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    linkInfo->ifaceName_ = GetInterfaceName();
    linkInfo->isLocalNetworkRouted_ = config.isLocalNetworkRouted_;
    BuildNetLinkAddresses(config, linkInfo, useEffectiveAddresses);
    BuildNetLinkRoutes(config, linkInfo);
    CalculateDnsFamilyCapability(config, linkInfo, dnsIpv4Enable, dnsIpv6Enable);
    int32_t result = BuildNetLinkDns(config, linkInfo, strictDnsValidation);
    if (result != NETMANAGER_EXT_SUCCESS) {
        return result;
    }
    BuildNetLinkDomains(config, linkInfo);
    linkInfo->mtu_ = config.mtu_;
    return NETMANAGER_EXT_SUCCESS;
}

void NetVpnImpl::BuildNetLinkAddresses(const VpnConfig &config, sptr<NetLinkInfo> &linkInfo,
    bool useEffectiveAddresses)
{
    if (useEffectiveAddresses) {
        // Preserve the established setup path. System VPN subclasses obtain
        // their effective addresses from SysVpnConfig::localAddresses_.
        UpdateAddress(linkInfo);
    } else {
        linkInfo->netAddrList_.assign(config.addresses_.begin(), config.addresses_.end());
    }
}

void NetVpnImpl::BuildNetLinkRoutes(const VpnConfig &config, const sptr<NetLinkInfo> &linkInfo)
{
    if (config.routes_.empty()) {
        if (config.isAcceptIPv4_) {
            Route ipv4DefaultRoute;
            SetIpv4DefaultRoute(ipv4DefaultRoute);
            linkInfo->routeList_.emplace_back(ipv4DefaultRoute);
        }
        if (config.isAcceptIPv6_) {
            Route ipv6DefaultRoute;
            SetIpv6DefaultRoute(ipv6DefaultRoute);
            linkInfo->routeList_.emplace_back(ipv6DefaultRoute);
        }
    } else {
        linkInfo->routeList_.assign(config.routes_.begin(), config.routes_.end());
        for (auto &route : linkInfo->routeList_) {
            AdjustRouteInfo(route, config.isAcceptIPv6_);
        }
    }
}

void NetVpnImpl::CalculateDnsFamilyCapability(const VpnConfig &config, const sptr<NetLinkInfo> &linkInfo,
    bool &dnsIpv4Enable, bool &dnsIpv6Enable) const
{
    bool hasIpv4Address = std::any_of(linkInfo->netAddrList_.begin(), linkInfo->netAddrList_.end(),
        [](const INetAddr &address) { return CommonUtils::IsValidIPV4(address.address_); });
    bool hasIpv6Address = std::any_of(linkInfo->netAddrList_.begin(), linkInfo->netAddrList_.end(),
        [](const INetAddr &address) { return CommonUtils::IsValidIPV6(address.address_); });
    bool hasIpv4Route = std::any_of(linkInfo->routeList_.begin(), linkInfo->routeList_.end(),
        [](const Route &route) {
            return !route.isExcludedRoute_ && route.rtnType_ == RTN_UNICAST &&
                CommonUtils::IsValidIPV4(route.destination_.address_);
        });
    bool hasIpv6Route = std::any_of(linkInfo->routeList_.begin(), linkInfo->routeList_.end(),
        [](const Route &route) {
            return !route.isExcludedRoute_ && route.rtnType_ == RTN_UNICAST &&
                CommonUtils::IsValidIPV6(route.destination_.address_);
        });
    dnsIpv4Enable = config.isAcceptIPv4_ && hasIpv4Address && hasIpv4Route;
    dnsIpv6Enable = config.isAcceptIPv6_ && hasIpv6Address && hasIpv6Route;
}

int32_t NetVpnImpl::BuildNetLinkDns(const VpnConfig &config, const sptr<NetLinkInfo> &linkInfo,
    bool strictDnsValidation) const
{
    for (const auto &dnsServer : config.dnsAddresses_) {
        INetAddr dns;
        if (!strictDnsValidation) {
            dns.type_ = config.isAcceptIPv4_ ? INetAddr::IpType::IPV4 : INetAddr::IpType::IPV6;
            dns.family_ = dns.type_;
        } else if (CommonUtils::IsValidIPV4(dnsServer)) {
            dns.type_ = INetAddr::IpType::IPV4;
            dns.family_ = INetAddr::IpType::IPV4;
        } else if (CommonUtils::IsValidIPV6(dnsServer)) {
            dns.type_ = INetAddr::IpType::IPV6;
            dns.family_ = INetAddr::IpType::IPV6;
        } else {
            NETMGR_EXT_LOG_E("invalid DNS server");
            return NETMANAGER_EXT_ERR_INVALID_PARAMETER;
        }
        dns.address_ = dnsServer;
        linkInfo->dnsList_.emplace_back(dns);
        linkInfo->isUserDefinedDnsServer_ = true;
    }
    return NETMANAGER_EXT_SUCCESS;
}

void NetVpnImpl::BuildNetLinkDomains(const VpnConfig &config, const sptr<NetLinkInfo> &linkInfo) const
{
    for (const auto &domain : config.searchDomains_) {
        if (!domain.empty()) {
            if (!linkInfo->domain_.empty()) {
                linkInfo->domain_.append(" ");
            }
            linkInfo->domain_.append(domain);
        }
    }
}

void NetVpnImpl::UpdateDnsFamilyCapability(const sptr<NetLinkInfo> &linkInfo)
{
    if (linkInfo == nullptr || vpnConfig_ == nullptr) {
        dnsIpv4Enable_ = false;
        dnsIpv6Enable_ = false;
        return;
    }
    bool hasIpv4Address = std::any_of(linkInfo->netAddrList_.begin(), linkInfo->netAddrList_.end(),
        [](const INetAddr &address) { return CommonUtils::IsValidIPV4(address.address_); });
    bool hasIpv6Address = std::any_of(linkInfo->netAddrList_.begin(), linkInfo->netAddrList_.end(),
        [](const INetAddr &address) { return CommonUtils::IsValidIPV6(address.address_); });
    bool hasIpv4Route = linkInfo->routeList_.empty() ||
        std::any_of(linkInfo->routeList_.begin(), linkInfo->routeList_.end(),
            [](const Route &route) {
                return !route.isExcludedRoute_ && route.rtnType_ == RTN_UNICAST &&
                    CommonUtils::IsValidIPV4(route.destination_.address_);
            });
    bool hasIpv6Route = linkInfo->routeList_.empty() ||
        std::any_of(linkInfo->routeList_.begin(), linkInfo->routeList_.end(),
            [](const Route &route) {
                return !route.isExcludedRoute_ && route.rtnType_ == RTN_UNICAST &&
                    CommonUtils::IsValidIPV6(route.destination_.address_);
            });
    dnsIpv4Enable_ = vpnConfig_->isAcceptIPv4_ && hasIpv4Address && hasIpv4Route;
    dnsIpv6Enable_ = vpnConfig_->isAcceptIPv6_ && hasIpv6Address && hasIpv6Route;
    NETMGR_EXT_LOG_I("VPN DNS family capability: ipv4[%{public}d], ipv6[%{public}d]",
        dnsIpv4Enable_, dnsIpv6Enable_);
}

void NetVpnImpl::SetIpv4DefaultRoute(Route &ipv4DefaultRoute) const
{
    ipv4DefaultRoute.iface_ = GetInterfaceName();
    ipv4DefaultRoute.destination_.type_ = INetAddr::IPV4;
    ipv4DefaultRoute.destination_.address_ = IPV4_DEFAULT_ROUTE_ADDR;
    ipv4DefaultRoute.destination_.prefixlen_ = CommonUtils::GetMaskLength(IPV4_DEFAULT_ROUTE_ADDR);
    ipv4DefaultRoute.gateway_.address_ = IPV4_DEFAULT_ROUTE_ADDR;
}

void NetVpnImpl::SetIpv6DefaultRoute(Route &ipv6DefaultRoute) const
{
    ipv6DefaultRoute.iface_ = GetInterfaceName();
    ipv6DefaultRoute.destination_.type_ = INetAddr::IPV6;
    ipv6DefaultRoute.destination_.address_ = IPV6_DEFAULT_ROUTE_ADDR;
    ipv6DefaultRoute.destination_.prefixlen_ = CommonUtils::Ipv6PrefixLen(IPV6_DEFAULT_ROUTE_ADDR);
    ipv6DefaultRoute.gateway_.address_ = IPV6_DEFAULT_ROUTE_ADDR;
}

void NetVpnImpl::DelNetLinkInfo(NetConnClient &netConnClientIns)
{
    for (auto &route : vpnConfig_->routes_) {
        AdjustRouteInfo(route);
        std::string destAddress = route.destination_.address_ + "/" + std::to_string(route.destination_.prefixlen_);
        NetsysController::GetInstance().NetworkRemoveRoute(
            netId_, route.iface_, destAddress, route.gateway_.address_, route.isExcludedRoute_);
    }
}

void NetVpnImpl::AdjustRouteInfo(Route &route)
{
    AdjustRouteInfo(route, vpnConfig_ != nullptr && vpnConfig_->isAcceptIPv6_);
}

void NetVpnImpl::AdjustRouteInfo(Route &route, bool acceptIpv6) const
{
    if (route.iface_.empty()) {
        route.iface_ = GetInterfaceName();
    }
    if (acceptIpv6 && route.destination_.family_ == INetAddr::IpType::IPV6) {
        route.destination_.address_ = CommonUtils::GetIpv6Prefix(route.destination_.address_,
            route.destination_.prefixlen_);
    } else {
        route.destination_.prefixlen_ = route.destination_.prefixlen_ < IPV4_NET_MASK_MAX_LENGTH ?
                                        route.destination_.prefixlen_ : IPV4_NET_MASK_MAX_LENGTH;
        /* prefixlen_ == 0 means a default route (0.0.0.0/0); shifting by 32 would be undefined behavior */
        uint32_t maskUint = (route.destination_.prefixlen_ == 0) ? 0
            : (0xFFFFFFFF << (IPV4_NET_MASK_MAX_LENGTH - route.destination_.prefixlen_));
        uint32_t ipAddrUint = CommonUtils::ConvertIpv4Address(route.destination_.address_);
        uint32_t subNetAddress = ipAddrUint & maskUint;
        route.destination_.address_ = ConvertVpnIpv4Address(subNetAddress);
    }
}

void NetVpnImpl::GenerateUidRangesByAcceptedApps(const std::set<int32_t> &uids, std::vector<int32_t> &beginUids,
                                                 std::vector<int32_t> &endUids)
{
    int32_t start = INVALID_UID;
    int32_t stop = INVALID_UID;
    for (int32_t uid : uids) {
        if (start == INVALID_UID) {
            start = uid;
        } else if (uid != stop + 1) {
            beginUids.push_back(start);
            endUids.push_back(stop);
            start = uid;
        }
        stop = uid;
    }
    if (start != INVALID_UID) {
        beginUids.push_back(start);
        endUids.push_back(stop);
    }
}

void NetVpnImpl::GenerateUidRangesByRefusedApps(int32_t userId, const std::set<int32_t> &uids, std::vector<int32_t> &beginUids,
                                                std::vector<int32_t> &endUids)
{
    int32_t start = userId * AppExecFwk::Constants::BASE_USER_RANGE;
    int32_t stop = userId * AppExecFwk::Constants::BASE_USER_RANGE + AppExecFwk::Constants::MAX_APP_UID;
    for (int32_t uid : uids) {
        if (uid == start) {
            start++;
        } else {
            beginUids.push_back(start);
            endUids.push_back(uid - 1);
            start = uid + 1;
        }
    }
    if (start <= stop) {
        beginUids.push_back(start);
        endUids.push_back(stop);
    }
}

std::set<int32_t> NetVpnImpl::GetAppsUids(int32_t userId, const std::vector<std::string> &applications)
{
    std::set<int32_t> uids;
    auto systemAbilityManager = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityManager == nullptr) {
        NETMGR_EXT_LOG_E("systemAbilityManager is null.");
        return uids;
    }
    auto bundleMgrSa = systemAbilityManager->GetSystemAbility(OHOS::BUNDLE_MGR_SERVICE_SYS_ABILITY_ID);
    if (bundleMgrSa == nullptr) {
        NETMGR_EXT_LOG_E("bundleMgrSa is null.");
        return uids;
    }
    auto bundleMgr = iface_cast<AppExecFwk::IBundleMgr>(bundleMgrSa);
    if (bundleMgr == nullptr) {
        NETMGR_EXT_LOG_E("iface_cast is null.");
        return uids;
    }

    NETMGR_EXT_LOG_I("userId: %{public}d.", userId);
    AppExecFwk::ApplicationFlag flags = AppExecFwk::ApplicationFlag::GET_BASIC_APPLICATION_INFO;
    for (auto app : applications) {
        AppExecFwk::ApplicationInfo appInfo;
        if (bundleMgr->GetApplicationInfo(app, flags, userId, appInfo)) {
            NETMGR_EXT_LOG_I("app: %{public}s success, uid=%{public}d.", app.c_str(), appInfo.uid);
            uids.insert(appInfo.uid);
        } else {
            NETMGR_EXT_LOG_E("app: %{public}s error.", app.c_str());
        }
    }
    NETMGR_EXT_LOG_I("uids.size: %{public}zd.", uids.size());
    return uids;
}

int32_t NetVpnImpl::GenerateUidRanges(const VpnConfig &config, int32_t userId,
    std::vector<int32_t> &beginUids, std::vector<int32_t> &endUids)
{
    NETMGR_EXT_LOG_I("GenerateUidRanges userId:%{public}d.", userId);
    if (userId == AppExecFwk::Constants::INVALID_USERID) {
        userId = AppExecFwk::Constants::START_USERID;
    }
    if (!config.acceptedApplications_.empty()) {
        std::set<int32_t> uids = GetAppsUids(userId, config.acceptedApplications_);
        GenerateUidRangesByAcceptedApps(uids, beginUids, endUids);
    } else if (!config.refusedApplications_.empty()) {
        std::set<int32_t> uids = GetAppsUids(userId, config.refusedApplications_);
        GenerateUidRangesByRefusedApps(userId, uids, beginUids, endUids);
    } else {
        int32_t start = userId * AppExecFwk::Constants::BASE_USER_RANGE;
        int32_t stop = userId * AppExecFwk::Constants::BASE_USER_RANGE + AppExecFwk::Constants::MAX_APP_UID;
        beginUids.push_back(start);
        endUids.push_back(stop);
        NETMGR_EXT_LOG_I("GenerateUidRanges default all app, uid range: %{public}d -- %{public}d.", start, stop);
    }
    return NETMANAGER_EXT_SUCCESS;
}

int32_t NetVpnImpl::BuildUidRanges(const VpnConfig &config, std::vector<int32_t> &beginUids,
    std::vector<int32_t> &endUids)
{
    beginUids.clear();
    endUids.clear();
    if (userId_ != 0) {
        GenerateUidRanges(config, userId_, beginUids, endUids);
    }
    for (auto userId : activeUserIds_) {
        GenerateUidRanges(config, userId, beginUids, endUids);
    }
#ifdef ENABLE_VPN_FOR_USER0
    GenerateUidRanges(config, 0, beginUids, endUids);
    GenerateUidRanges(config, 1, beginUids, endUids);
#endif
    return NETMANAGER_EXT_SUCCESS;
}

std::string NetVpnImpl::ConvertVpnIpv4Address(uint32_t addressIpv4) const
{
    std::ostringstream stream;
    stream << ((addressIpv4 >> BITS_24) & 0xFF) << IPADDR_DELIMITER << ((addressIpv4 >> BITS_16) & 0xFF)
           << IPADDR_DELIMITER << ((addressIpv4 >> BITS_8) & 0xFF) << IPADDR_DELIMITER << (addressIpv4 & 0xFF);
    return stream.str();
}

void NetVpnImpl::SetCallingUid(int32_t uid)
{
    uid_ = uid;
}

void NetVpnImpl::SetCallingPid(int32_t pid)
{
    pid_ = pid;
}

bool NetVpnImpl::IsAppUidInWhiteList(int32_t callingUid, int32_t appUid)
{
    if (callingUid != uid_) {
        return false;
    }
    auto size = beginUids_.size();
    for (size_t i = 0; i < size; ++i) {
        if (appUid >= beginUids_[i] && appUid <= endUids_[i]) {
            return true;
        }
    }
    return false;
}
} // namespace NetManagerStandard
} // namespace OHOS
