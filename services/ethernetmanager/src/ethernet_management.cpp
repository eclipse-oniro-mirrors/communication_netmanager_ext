/*
 * Copyright (c) 2022-2024 Huawei Device Co., Ltd.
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

#include "ethernet_management.h"

#include <algorithm>
#include <cstdint>
#include <fcntl.h>
#include <fstream>
#include <regex>
#include <thread>
#include <pthread.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <vector>

#include "net_manager_constants.h"
#include "netmanager_base_common_utils.h"
#include "netmgr_ext_log_wrapper.h"
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
#include "cJSON.h"
#include "event_info.h"
#include "ipc_skeleton.h"
#include "sg_collect_client.h"
#endif
#include "netsys_controller.h"
#include "parameters.h"
#include "securec.h"
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
#include "eth_eap_auto_auth_controller.h"
#include "net_eap_handler.h"
#endif

namespace OHOS {
namespace NetManagerStandard {
constexpr const char IFACE_MATCH[] = "(eth|usb)\\d";
constexpr const char *IFACE_LINK_UP = "up";
constexpr const char *IFACE_RUNNING = "running";
constexpr const char *SYS_CLASS_NET_PATH = "/sys/class/net/";
static constexpr const char *MDIO_BUS_DEV_INFO_PATH = "/sys/bus/mdio_bus/devices/bf800000.xge-0:01/dev_info";
static constexpr const char *PCI_IDS_FILE_PATH = "/vendor/etc/pci/pci.ids";
static constexpr const char *PCI_ID_PREFIX = "0x";
constexpr const char *ITEM_DEVICE = "/device";
static constexpr const char *ITEM_VENDOR = "/vendor";
static constexpr const char *ITEM_PCI = "pci";
constexpr const char *ITEM_USB = "usb";
constexpr const char *ITEM_DEVICE_NAME = "/product";
constexpr const char *ITEM_SUPPLIER_ID = "/idVendor";
constexpr const char *ITEM_SUPPLIER_NAME = "/manufacturer";
constexpr const char *ITEM_MAXIMUM_RATE = "/speed";
constexpr const char *ITEM_UNIT_MBS = " Mb/s";
static constexpr const char *ITEM_COMMA = ",";
static constexpr uint32_t INDEX_ZERO = 0;
static constexpr const uint32_t PCI_ID_LEN = 4;
constexpr int SLEEP_TIME_S = 2;
constexpr uint32_t INDEX_ONE = 1;
static constexpr uint32_t PCI_IDPREFIX_LEN = 2;
constexpr uint32_t INDEX_TWO = 2;
constexpr uint32_t INDEX_THREE = 3;
constexpr uint32_t INDEX_FOUR = 4;
constexpr uint32_t INDEX_FIVE = 5;
constexpr uint32_t BUFFER_SIZE = 64;
constexpr const char *SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE = "persist.edm.set_ethernet_ip_disable";
constexpr const char *DEFAULT_IPV6_MAX_ADDRESS = "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff";
constexpr int32_t DHCP_IPV6_ENABLE = 1;
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
constexpr int64_t SECURITY_GUARD_EVENT_ID = 0x3600000A;
constexpr const char *SECURITY_GUARD_EVENT_VERSION = "1.0";
constexpr int32_t UID_TRANSFORM_DIVISOR = 200000;
#endif
const std::regex IFACE_MATCH_PATTERM(IFACE_MATCH);
int32_t EthernetManagement::EhternetDhcpNotifyCallback::OnDhcpSuccess(EthernetDhcpCallback::DhcpResult &dhcpResult)
{
    auto sp = ethernetManagement_.lock();
    if (sp != nullptr) {
        sp->UpdateDevInterfaceLinkInfo(dhcpResult);
    }
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceAddressUpdated(const std::string &,
                                                                                 const std::string &, int, int)
{
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceAddressRemoved(const std::string &,
                                                                                 const std::string &, int, int)
{
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceAdded(const std::string &iface)
{
    auto sp = ethernetManagement_.lock();
    if (sp == nullptr) {
        return 0;
    }

    if (std::regex_search(iface, IFACE_MATCH_PATTERM)) {
        sp->DevInterfaceAdd(iface);
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
        if (!sp->IsEthernetEnabled()) {
            NETMGR_EXT_LOG_I("Ethernet disabled, ignore interface add: %{public}s", iface.c_str());
            if (NetsysController::GetInstance().SetInterfaceDown(iface) != ERR_NONE) {
                NETMGR_EXT_LOG_E("Iface[%{public}s] set down fail!", iface.c_str());
            }
            return 0;
        }
#endif
        // adminDown 标记由回调链 netconn 侧 OnInterfaceAdded 清除（同一 Added 事件在
        // NetsysNativeClient 单线程串行分发，netconn 先于本侧；依赖 SA1151 先于 1157 启动）。
        // 此处仍见标记即视为禁用态，skip。
        int32_t ret = NetsysController::GetInstance().SetInterfaceUp(iface);
        if (ret == NETMANAGER_ERR_INTERFACE_ADMIN_DOWN) {
            NETMGR_EXT_LOG_I("Iface[%{public}s] is admin down, skip set up", iface.c_str());
        } else if (ret != ERR_NONE) {
            NETMGR_EXT_LOG_E("Iface[%{public}s] added set up fail!", iface.c_str());
        }
    }
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceRemoved(const std::string &iface)
{
    auto sp = ethernetManagement_.lock();
    if (sp == nullptr) {
        return 0;
    }

    if (std::regex_search(iface, IFACE_MATCH_PATTERM)) {
        sp->DevInterfaceRemove(iface);
        if (NetsysController::GetInstance().SetInterfaceDown(iface) != ERR_NONE) {
            NETMGR_EXT_LOG_E("Iface[%{public}s] added set down fail!", iface.c_str());
        }
    }
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceChanged(const std::string &, bool)
{
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnInterfaceLinkStateChanged(const std::string &ifName, bool up)
{
    auto sp = ethernetManagement_.lock();
    if (sp == nullptr) {
        return 0;
    }
    auto startTime = std::chrono::steady_clock::now();
    if (std::regex_search(ifName, IFACE_MATCH_PATTERM)) {
        sp->UpdateInterfaceState(ifName, up);
    }
    auto endTime = std::chrono::steady_clock::now();
    auto durationNs = std::chrono::duration_cast<std::chrono::nanoseconds>(endTime - startTime);
    NETMGR_EXT_LOG_I("OnInterfaceLinkStateChanged iface[%{public}s] up[%{public}d], cost=%{public}lld",
        ifName.c_str(), up, durationNs.count());
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnRouteChanged(bool, const std::string &, const std::string &,
                                                                      const std::string &)
{
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnDhcpSuccess(NetsysControllerCallback::DhcpResult &dhcpResult)
{
    return 0;
}

int32_t EthernetManagement::DevInterfaceStateCallback::OnBandwidthReachedLimit(const std::string &limitName,
                                                                               const std::string &iface)
{
    return 0;
}

EthernetManagement::EthernetManagement()
{
    ethDhcpController_ = std::make_unique<EthernetDhcpController>();
    ethConfiguration_ = std::make_unique<EthernetConfiguration>();
    ethConfiguration_->ReadSystemConfiguration(devCaps_, devCfgs_);
    ethLanManageMent_ = std::make_unique<EthernetLanManagement>();
}

EthernetManagement::~EthernetManagement() = default;

void EthernetManagement::UpdateInterfaceState(const std::string &dev, bool up)
{
    NETMGR_EXT_LOG_D("EthernetManagement UpdateInterfaceState dev[%{public}s] up[%{public}d]", dev.c_str(), up);
    sptr<DevInterfaceState> devState = nullptr;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto fit = devs_.find(dev);
    if (fit == devs_.end()) {
        return;
    }
    devState = fit->second;
    lock.unlock();
    if (devState == nullptr) {
        NETMGR_EXT_LOG_E("devState is nullptr");
        return;
    }
    devState->SetLinkUp(up);
    sptr<InterfaceConfiguration> ifCfg = devState->GetIfcfg();
    auto pair = EthernetIpUtils::ResolveModePair(ifCfg);
    NETMGR_EXT_LOG_D("EthernetManagement UpdateInterfaceState desiredMask[%{public}u] runningMask[%{public}u]",
        EthernetIpUtils::GetDesiredDhcpMask(pair), devState->GetDhcpRunningMask());
    if (up) {
        UpdateInterfaceUp(dev, devState, ifCfg, pair);
    } else {
        UpdateInterfaceDown(dev, devState, devState->IsLanIface());
    }
}

void EthernetManagement::UpdateInterfaceUp(const std::string &dev, sptr<DevInterfaceState> devState,
    const sptr<InterfaceConfiguration> &ifCfg, const EthernetIpUtils::ModePair &pair)
{
    uint8_t desiredMask = EthernetIpUtils::GetDesiredDhcpMask(pair);
    if (devState->IsLanIface()) {
        if (desiredMask != 0) {
            ReconcileDhcp(dev, devState, pair);
        } else {
            devState->UpdateLanLinkInfo();
            ethLanManageMent_->UpdateLanLinkInfo(devState);
        }
        return;
    }
    devState->RemoteUpdateNetSupplierInfo();
    bool hasStaticFamily = EthernetIpUtils::HasStaticFamily(pair);
    if (hasStaticFamily && ifCfg != nullptr) {
        StaticConfiguration merged;
        {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            merged = BuildMergedStaticConfigLocked(dev, ifCfg);
            devState->UpdateLinkInfo(merged);
        }
        devState->RemoteUpdateNetLinkInfo();
    }
    uint8_t runningBefore = devState->GetDhcpRunningMask();
    if (desiredMask != 0) {
        ReconcileDhcp(dev, devState, pair);
        if (!hasStaticFamily && runningBefore != 0 && runningBefore == desiredMask) {
            devState->RemoteUpdateNetLinkInfo();
        }
    }
}

void EthernetManagement::UpdateInterfaceDown(const std::string &dev, sptr<DevInterfaceState> devState, bool isLan)
{
    uint8_t runningMask = devState->GetDhcpRunningMask();
    if (runningMask != 0) {
        StopDhcpClientFamilies(dev, devState, runningMask);
    }
    if (isLan) {
        ethLanManageMent_->ReleaseLanNetLink(devState);
    } else {
        devState->RemoteUpdateNetSupplierInfo();
    }
    {
        std::unique_lock<std::shared_mutex> lock2(mutex_);
        netLinkConfigs_.erase(dev);
        configsV4_.erase(dev);
        configsV6_.erase(dev);
        ClearLeaseMetaLocked(dev);
    }
    devState->ClearLinkInfo();
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    devState->SetIpConnectFlag(false);
#endif
}

#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
void EthernetManagement::ForceRestartDhcp(const std::string &dev)
{
    if (dev.empty()) {
        return;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = devs_.find(dev);
    if (it == devs_.end() || it->second == nullptr) {
        return;
    }
    auto state = it->second;
    lock.unlock();
    auto ifCfg = state->GetIfcfg();
    auto pair = EthernetIpUtils::ResolveModePair(ifCfg);
    uint8_t desiredMask = EthernetIpUtils::GetDesiredDhcpMask(pair);
    NETMGR_EXT_LOG_I("DHCP restart triggered: IP connected=%{public}d", state->GetIpConnectFlag());
    if (desiredMask == 0 || state->GetIpConnectFlag()) {
        return;
    }
    NETMGR_EXT_LOG_I("start StopDhcpClient and StartDhcpClient desiredMask[%{public}u]", desiredMask);
    StopDhcpClientFamilies(dev, state, desiredMask);
    StartDhcpClientFamilies(dev, state, desiredMask);

    return;
}
#endif // defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)

int32_t EthernetManagement::GetMacAddress(std::vector<MacAddressInfo> &macAddrList)
{
    std::vector<std::string> ifaceLists = NetsysController::GetInstance().InterfaceGetList();
    if (ifaceLists.empty()) {
        NETMGR_EXT_LOG_E("EthernetManagement iface list is empty");
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    for (const auto &iface : ifaceLists) {
        if (std::regex_search(iface, IFACE_MATCH_PATTERM)) {
            MacAddressInfo macAddressInfo;
            auto spMacAddr = GetMacAddr(iface);
            if (spMacAddr.empty()) {
                NETMGR_EXT_LOG_E("The iface[%{public}s] device does not find MAC address", iface.c_str());
                continue;
            }
            macAddressInfo.iface_ = iface;
            macAddressInfo.macAddress_ = spMacAddr;
            macAddrList.push_back(macAddressInfo);
        }
    }
    if (macAddrList.size() == 0) {
        NETMGR_EXT_LOG_E("EthernetManagement mac address list is empty");
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    return NETMANAGER_EXT_SUCCESS;
}

std::string EthernetManagement::GetMacAddr(const std::string &iface)
{
    NETMGR_EXT_LOG_D("GetMacAddr when iface is [%{public}s]", iface.c_str());
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        NETMGR_EXT_LOG_E("create unix SOCK_STREAM socket error: %{public}d", errno);
        return "";
    }
    fdsan_exchange_owner_tag(fd, 0, NETMANAGER_EXT_FDSAN_TAG);
    std::string macAddr;
    struct ifreq ifr = {};
    strncpy_s(ifr.ifr_name, IFNAMSIZ, iface.c_str(), iface.length());

    if (ioctl(fd, SIOCGIFHWADDR, &ifr) != -1) {
        macAddr = HwAddrToStr(ifr.ifr_hwaddr.sa_data);
    }
    fdsan_close_with_tag(fd, NETMANAGER_EXT_FDSAN_TAG);
    return macAddr;
}

std::string EthernetManagement::HwAddrToStr(char *hwaddr)
{
    char buf[BUFFER_SIZE] = {'\0'};
    if (hwaddr == nullptr) {
        NETMGR_EXT_LOG_E("hwaddr is nullptr");
        return "";
    }
    errno_t result =
        sprintf_s(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", hwaddr[0], hwaddr[INDEX_ONE],
            hwaddr[INDEX_TWO], hwaddr[INDEX_THREE], hwaddr[INDEX_FOUR],
            hwaddr[INDEX_FIVE]);
    if (result < 0) {
        NETMGR_EXT_LOG_E("[hwAddrToStr] result error : [%{public}d]", result);
        return "";
    }
    return std::string(buf);
}

int32_t EthernetManagement::UpdateDevInterfaceCfg(const std::string &iface, sptr<InterfaceConfiguration> cfg)
{
    if (cfg == nullptr) {
        NETMGR_EXT_LOG_E("cfg is nullptr");
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    sptr<DevInterfaceState> devState = nullptr;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto fit = devs_.find(iface);
    if (fit == devs_.end() || fit->second == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device or device information does not exist", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    devState = fit->second;
    lock.unlock();
    if (!devState->GetLinkUp()) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device is unlink", iface.c_str());
        return ETHERNET_ERR_DEVICE_NOT_LINK;
    }
    sptr<InterfaceConfiguration> devIfcfg = devState->GetIfcfg();
    if (devIfcfg == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device ifcfg is nullptr", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    EthernetIpUtils::ModePair oldPair = EthernetIpUtils::ResolveModePair(devIfcfg);
    EthernetIpUtils::ModePair newPair{STATIC, STATIC};
    if (!EthernetIpUtils::ResolveAndValidateModePair(cfg, newPair)) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device invalid mode configuration", iface.c_str());
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    if (!ModeInputCheck(oldPair, newPair)) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device can not exchange between WAN and LAN", iface.c_str());
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    if (!CanModifyCheck(oldPair, newPair)) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device is not allowed to update", iface.c_str());
        return NETMANAGER_ERR_PERMISSION_DENIED;
    }
    sptr<InterfaceConfiguration> normalized = nullptr;
    int32_t ret = NormalizeUserCfg(iface, cfg, newPair, normalized);
    if (ret != NETMANAGER_EXT_SUCCESS) {
        return ret;
    }
    if (!ethConfiguration_->WriteUserConfiguration(iface, normalized)) {
        NETMGR_EXT_LOG_E("EthernetManagement write user configurations error!");
        return ETHERNET_ERR_USER_CONIFGURATION_WRITE_FAIL;
    }
    return ApplyDevInterfaceCfg(iface, devState, normalized, oldPair, newPair);
}

int32_t EthernetManagement::NormalizeUserCfg(const std::string &iface, const sptr<InterfaceConfiguration> &cfg,
    const EthernetIpUtils::ModePair &newPair, sptr<InterfaceConfiguration> &normalized)
{
    normalized = sptr<InterfaceConfiguration>::MakeSptr();
    if (normalized == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    normalized->mode_ = newPair.v4;
    normalized->modeIpv6_ = newPair.v6;
    normalized->httpProxy_ = cfg->httpProxy_;
    if (!EthernetIpUtils::NormalizeStaticConfiguration(cfg->ipStatic_, newPair, normalized->ipStatic_)) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device invalid static configuration", iface.c_str());
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    return NETMANAGER_EXT_SUCCESS;
}

bool EthernetManagement::CanModifyCheck(IPSetMode origin, IPSetMode input)
{
    if (input < STATIC || input > LAN_DHCP) {
        NETMGR_EXT_LOG_E("Invalid IPSetMode: %{public}d", static_cast<int32_t>(input));
        return false;
    }
    std::string param(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE);
    bool isSetEthernetIpDisabled = OHOS::system::GetBoolParameter(param, false);
    NETMGR_EXT_LOG_D("Set ethernet ip is disabled: %{public}d, origin mode: %{public}d, input mode: %{public}d",
        isSetEthernetIpDisabled, origin, input);
    if (isSetEthernetIpDisabled && origin == STATIC && (input == DHCP || input == STATIC)) {
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
        ReportSetEthIpIntercept();
#endif
        return false;
    }
    return true;
}

bool EthernetManagement::CanModifyCheck(const EthernetIpUtils::ModePair &origin,
    const EthernetIpUtils::ModePair &input)
{
    if (!EthernetIpUtils::IsValidFamilyMode(input.v4) || !EthernetIpUtils::IsValidFamilyMode(input.v6)) {
        NETMGR_EXT_LOG_E("Invalid family mode");
        return false;
    }
    std::string param(SYS_PARAM_PERSIST_EDM_SET_ETHERNET_IP_DISABLE);
    bool isSetEthernetIpDisabled = OHOS::system::GetBoolParameter(param, false);
    bool blocked = EthernetIpUtils::IsOldEdmBlocked(origin.v4, input.v4) ||
                   EthernetIpUtils::IsOldEdmBlocked(origin.v6, input.v6);
    NETMGR_EXT_LOG_D("Set ethernet ip is disabled: %{public}d, origin v4: %{public}d v6: %{public}d, "
        "input v4: %{public}d v6: %{public}d",
        isSetEthernetIpDisabled, origin.v4, origin.v6, input.v4, input.v6);
    if (isSetEthernetIpDisabled && blocked) {
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
        ReportSetEthIpIntercept();
#endif
        return false;
    }
    return true;
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
// LCOV_EXCL_START
void EthernetManagement::ReportSetEthIpIntercept()
{
    int32_t callingUid = IPCSkeleton::GetCallingUid();
    int32_t userId = callingUid / UID_TRANSFORM_DIVISOR;
    uint64_t happenTime = CommonUtils::GetCurrentMilliSecond();
 
    cJSON *root = cJSON_CreateObject();
    if (root == nullptr) {
        NETMGR_EXT_LOG_E("ReportSetEthIpIntercept create fail");
        return;
    }
    cJSON_AddNumberToObject(root, "userId", userId);
    cJSON_AddNumberToObject(root, "happenTime", static_cast<double>(happenTime));
    cJSON_AddStringToObject(root, "appUid", std::to_string(callingUid).c_str());
    char *contentStr = cJSON_PrintUnformatted(root);
    if (contentStr == nullptr) {
        NETMGR_EXT_LOG_E("ReportSetEthIpIntercept print fail");
        cJSON_Delete(root);
        return;
    }
    std::string content(contentStr);
    cJSON_free(contentStr);
    cJSON_Delete(root);
 
    auto eventInfo = std::make_shared<Security::SecurityGuard::EventInfo>(SECURITY_GUARD_EVENT_ID,
        SECURITY_GUARD_EVENT_VERSION, content);
    int32_t ret = Security::SecurityGuard::NativeDataCollectKit::ReportSecurityInfoAsync(eventInfo);
    NETMGR_EXT_LOG_I("ReportSetEthIpIntercept %{public}s, ret %{public}d", content.c_str(), ret);
}
// LCOV_EXCL_STOP
#endif

void EthernetManagement::ProcessChangeMode(
    const std::string &iface, sptr<DevInterfaceState> devState, sptr<InterfaceConfiguration> cfg)
{
    if (cfg->mode_ == DHCP || cfg->mode_ == LAN_DHCP) {
        StartDhcpClient(iface, devState);
    } else {
        StopDhcpClient(iface, devState);
        std::unique_lock<std::shared_mutex> lock(mutex_);
        netLinkConfigs_.erase(iface);
        configsV4_.erase(iface);
        configsV6_.erase(iface);
    }
}

int32_t EthernetManagement::UpdateDevInterfaceLinkInfo(EthernetDhcpCallback::DhcpResult &dhcpResult)
{
    NETMGR_EXT_LOG_D("EthernetManagement::UpdateDevInterfaceLinkInfo");
    sptr<DevInterfaceState> devState = nullptr;
    StaticConfiguration merged;
    bool shouldApply = false;
    bool isLan = false;
    {
        std::unique_lock<std::shared_mutex> locker(mutex_);
        int32_t ret = UpdateDhcpStateLocked(dhcpResult, devState, merged, shouldApply);
        if (ret != NETMANAGER_EXT_SUCCESS || !shouldApply) {
            return ret;
        }
        isLan = devState->IsLanIface();
        if (isLan) {
            ethLanManageMent_->GetOldLinkInfo(devState);
            devState->UpdateLanLinkInfo(merged);
        } else {
            devState->UpdateLinkInfo(merged);
        }
    }

    if (isLan) {
        ethLanManageMent_->UpdateLanLinkInfo(devState);
    } else {
        devState->RemoteUpdateNetLinkInfo();
    }
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    NETMGR_EXT_LOG_D("ipConnectFlag is set true.");
    devState->SetIpConnectFlag(true);
#endif
    return NETMANAGER_EXT_SUCCESS;
}

int32_t EthernetManagement::UpdateDhcpStateLocked(EthernetDhcpCallback::DhcpResult &dhcpResult,
    sptr<DevInterfaceState> &devState, StaticConfiguration &merged, bool &shouldApply)
{
    auto fit = devs_.find(dhcpResult.iface);
    if (fit == devs_.end() || fit->second == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device or device information does not exist",
            dhcpResult.iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    devState = fit->second;
    if (!devState->GetLinkUp()) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] The device is not turned on", dhcpResult.iface.c_str());
        return ETHERNET_ERR_DEVICE_NOT_LINK;
    }
    if (dhcpResult.ipAddr.empty()) {
        NETMGR_EXT_LOG_E("DhcpResult ip addr is empty");
        return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
    }
    int family = CommonUtils::GetAddrFamily(dhcpResult.ipAddr);
    if (family != AF_INET && family != AF_INET6) {
        NETMGR_EXT_LOG_E("DhcpResult ip addr family invalid");
        return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
    }
    sptr<InterfaceConfiguration> ifCfg = devState->GetIfcfg();
    if (ifCfg == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device ifcfg is nullptr", dhcpResult.iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    auto pair = EthernetIpUtils::ResolveModePair(ifCfg);
    if (!EthernetIpUtils::IsFamilyDhcp(EthernetIpUtils::GetFamilyMode(pair, family))) {
        NETMGR_EXT_LOG_I("The iface[%{public}s] family[%{public}d] mode is static, ignore dhcp result",
            dhcpResult.iface.c_str(), family);
        return NETMANAGER_EXT_SUCCESS;
    }
    uint64_t generation = devState->GetConfigGeneration();
    StaticConfiguration tempConfig;
    if (UpdataEthernetConfig(dhcpResult, tempConfig) != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("EthernetManagement dhcp updata to configurations error!");
        return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
    }
    if (generation != devState->GetConfigGeneration()) {
        NETMGR_EXT_LOG_W("Config generation changed, drop stale dhcp result iface[%{public}s]",
            dhcpResult.iface.c_str());
        return NETMANAGER_EXT_SUCCESS;
    }
    UpdateLeaseMetaLocked(dhcpResult.iface, family, dhcpResult, generation);
    merged = BuildMergedStaticConfigLocked(dhcpResult.iface, ifCfg);
    shouldApply = true;
    return NETMANAGER_EXT_SUCCESS;
}

bool EthernetManagement::StartDhcpClientFamilies(const std::string &dev, sptr<DevInterfaceState> &devState,
    uint8_t startMask)
{
    if (devState == nullptr || startMask == 0) {
        return true;
    }
    if (ethDhcpController_ == nullptr) {
        NETMGR_EXT_LOG_E("ethDhcpController_ is nullptr");
        return false;
    }
    bool enableV4 = (startMask & EthernetIpUtils::DHCP_FAMILY_V4) != 0;
    bool enableV6 = (startMask & EthernetIpUtils::DHCP_FAMILY_V6) != 0;
    if (!ethDhcpController_->StartClient(dev, enableV4, enableV6)) {
        NETMGR_EXT_LOG_E("Start dhcp client failed iface[%{public}s] mask[%{public}u]", dev.c_str(), startMask);
        return false;
    }
    devState->SetDhcpRunningBits(startMask);
    return true;
}

void EthernetManagement::StopDhcpClientFamilies(const std::string &dev, sptr<DevInterfaceState> &devState,
    uint8_t stopMask)
{
    if (devState == nullptr || stopMask == 0) {
        return;
    }
    bool stopV4 = (stopMask & EthernetIpUtils::DHCP_FAMILY_V4) != 0;
    bool stopV6 = (stopMask & EthernetIpUtils::DHCP_FAMILY_V6) != 0;
    if (ethDhcpController_ != nullptr) {
        ethDhcpController_->StopClient(dev, stopV4, stopV6);
    }
    devState->ClearDhcpRunningBits(stopMask);
    {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        netLinkConfigs_.erase(dev);
        if (stopV4) {
            configsV4_.erase(dev);
            ClearLeaseMetaLocked(dev, AF_INET);
        }
        if (stopV6) {
            configsV6_.erase(dev);
            ClearLeaseMetaLocked(dev, AF_INET6);
        }
    }
}

void EthernetManagement::ReconcileDhcp(const std::string &iface, sptr<DevInterfaceState> devState,
    const EthernetIpUtils::ModePair &pair)
{
    if (devState == nullptr || !devState->GetLinkUp()) {
        return;
    }
    uint8_t desiredMask = EthernetIpUtils::GetDesiredDhcpMask(pair);
    uint8_t runningMask = devState->GetDhcpRunningMask();
    uint8_t toStart = desiredMask & static_cast<uint8_t>(~runningMask);
    uint8_t toStop = runningMask & static_cast<uint8_t>(~desiredMask);
    if (toStop != 0) {
        bool stopV4 = (toStop & EthernetIpUtils::DHCP_FAMILY_V4) != 0;
        bool stopV6 = (toStop & EthernetIpUtils::DHCP_FAMILY_V6) != 0;
        bool needRestartV4 = stopV6 && !stopV4 && EthernetIpUtils::IsFamilyDhcp(pair.v4) &&
            (runningMask & EthernetIpUtils::DHCP_FAMILY_V4) != 0;
        uint8_t stopMask = toStop;
        if (needRestartV4) {
            stopMask |= EthernetIpUtils::DHCP_FAMILY_V4;
        }
        StopDhcpClientFamilies(iface, devState, stopMask);
        if (stopV6) {
            if (EthernetIpUtils::IsFamilyStatic(pair.v6)) {
                NetsysController::GetInstance().SetEnableIpv6(iface, DHCP_IPV6_ENABLE, true);
            }
            if (needRestartV4) {
                NETMGR_EXT_LOG_I("ReconcileDhcp stop v6, restart v4 iface[%{public}s]", iface.c_str());
                toStart |= EthernetIpUtils::DHCP_FAMILY_V4;
            }
        }
    }
    if (toStart != 0) {
        if (!StartDhcpClientFamilies(iface, devState, toStart)) {
            NETMGR_EXT_LOG_E("ReconcileDhcp start dhcp failed iface[%{public}s] mask[%{public}u]",
                iface.c_str(), toStart);
        }
    }
}

StaticConfiguration EthernetManagement::BuildMergedStaticConfigLocked(const std::string &iface,
    const sptr<InterfaceConfiguration> &cfg) const
{
    StaticConfiguration out;
    if (cfg == nullptr) {
        return out;
    }
    auto pair = EthernetIpUtils::ResolveModePair(cfg);
    AppendMergedFamilyStaticLocked(iface, AF_INET, pair.v4, cfg->ipStatic_, out);
    AppendMergedFamilyStaticLocked(iface, AF_INET6, pair.v6, cfg->ipStatic_, out);
    out.domain_ = cfg->ipStatic_.domain_;
    return out;
}

void EthernetManagement::AppendMergedFamilyStaticLocked(const std::string &iface, int family, IPSetMode mode,
    const StaticConfiguration &stored, StaticConfiguration &out) const
{
    if (EthernetIpUtils::IsFamilyStatic(mode)) {
        EthernetIpUtils::AppendStaticConfiguration(out,
            EthernetIpUtils::FilterStaticByFamily(stored, family));
        return;
    }
    if (!EthernetIpUtils::IsFamilyDhcp(mode)) {
        return;
    }
    const auto &dynamicConfigs = (family == AF_INET6) ? configsV6_ : configsV4_;
    auto fit = dynamicConfigs.find(iface);
    if (fit != dynamicConfigs.end()) {
        EthernetIpUtils::AppendStaticConfiguration(out,
            EthernetIpUtils::FilterStaticByFamily(fit->second, family));
    }
}

size_t EthernetManagement::GetLeaseIndex(int family)
{
    return (family == AF_INET6) ? LEASE_INDEX_V6 : LEASE_INDEX_V4;
}

void EthernetManagement::RefreshLeaseGenerationLocked(const std::string &iface, int family, uint64_t generation)
{
    auto fit = dhcpLeases_.find(iface);
    if (fit == dhcpLeases_.end()) {
        return;
    }
    auto &meta = fit->second[GetLeaseIndex(family)];
    if (meta.valid) {
        meta.generation = generation;
    }
}

void EthernetManagement::RefreshUnchangedDhcpLease(const std::string &iface, uint8_t runningBefore,
    const EthernetIpUtils::ModePair &oldPair, const EthernetIpUtils::ModePair &newPair, uint64_t generation)
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (oldPair.v4 == newPair.v4 && EthernetIpUtils::IsFamilyDhcp(newPair.v4) &&
        (runningBefore & EthernetIpUtils::DHCP_FAMILY_V4) != 0) {
        RefreshLeaseGenerationLocked(iface, AF_INET, generation);
    }
    if (oldPair.v6 == newPair.v6 && EthernetIpUtils::IsFamilyDhcp(newPair.v6) &&
        (runningBefore & EthernetIpUtils::DHCP_FAMILY_V6) != 0) {
        RefreshLeaseGenerationLocked(iface, AF_INET6, generation);
    }
}

int32_t EthernetManagement::ApplyDevInterfaceCfg(const std::string &iface, sptr<DevInterfaceState> devState,
    sptr<InterfaceConfiguration> cfg, const EthernetIpUtils::ModePair &oldPair,
    const EthernetIpUtils::ModePair &newPair)
{
    if (devState == nullptr || cfg == nullptr) {
        return NETMANAGER_EXT_ERR_LOCAL_PTR_NULL;
    }
    bool isLan = cfg->mode_ == LAN_STATIC || cfg->mode_ == LAN_DHCP;
    bool v4Changed = oldPair.v4 != newPair.v4;
    bool v6Changed = oldPair.v6 != newPair.v6;
    if (isLan) {
        ethLanManageMent_->GetOldLinkInfo(devState);
    }
    uint8_t runningBefore = devState->GetDhcpRunningMask();
    {
        std::unique_lock<std::shared_mutex> lockCache(mutex_);
        ResetDhcpCacheLocked(iface, v4Changed, v6Changed);
        if (isLan) {
            devState->SetLancfg(cfg, false);
        } else {
            devState->SetIfcfg(cfg, false);
            StaticConfiguration merged = BuildMergedStaticConfigLocked(iface, cfg);
            devState->UpdateLinkInfo(merged);
        }
    }
    ReconcileDhcp(iface, devState, newPair);
    RefreshUnchangedDhcpLease(iface, runningBefore, oldPair, newPair, devState->GetConfigGeneration());
    if (isLan) {
        devState->UpdateLanLinkInfo();
        ethLanManageMent_->UpdateLanLinkInfo(devState);
    } else {
        devState->RemoteUpdateNetLinkInfo();
    }
    {
        std::unique_lock<std::shared_mutex> lock2(mutex_);
        devCfgs_[iface] = cfg;
    }
    return NETMANAGER_EXT_SUCCESS;
}

void EthernetManagement::ResetDhcpCacheLocked(const std::string &iface, bool v4Changed, bool v6Changed)
{
    if (v4Changed) {
        configsV4_.erase(iface);
        ClearLeaseMetaLocked(iface, AF_INET);
    }
    if (v6Changed) {
        configsV6_.erase(iface);
        ClearLeaseMetaLocked(iface, AF_INET6);
    }
    netLinkConfigs_.erase(iface);
}

void EthernetManagement::UpdateLeaseMetaLocked(const std::string &iface, int family,
    const EthernetDhcpCallback::DhcpResult &dhcpResult, uint64_t generation)
{
    auto &meta = dhcpLeases_[iface][GetLeaseIndex(family)];
    meta.serverIP = dhcpResult.dhcpServerIP;
    if (dhcpResult.leaseDuration == LEASE_INFINITE_RAW) {
        meta.leaseDuration = LEASE_DURATION_INFINITE;
    } else if (dhcpResult.leaseDuration > static_cast<uint32_t>(INT32_MAX)) {
        NETMGR_EXT_LOG_W("Lease duration exceeds int32 max, truncate: %{public}u", dhcpResult.leaseDuration);
        meta.leaseDuration = INT32_MAX;
    } else {
        meta.leaseDuration = static_cast<int32_t>(dhcpResult.leaseDuration);
    }
    meta.generation = generation;
    meta.valid = true;
}

void EthernetManagement::ClearLeaseMetaLocked(const std::string &iface, int family)
{
    if (family == AF_UNSPEC) {
        dhcpLeases_.erase(iface);
        return;
    }
    auto fit = dhcpLeases_.find(iface);
    if (fit != dhcpLeases_.end()) {
        fit->second[GetLeaseIndex(family)] = DhcpLeaseMeta();
    }
}

void EthernetManagement::GetLeaseSnapshotLocked(const std::string &iface, int family, uint64_t generation,
    DhcpLeaseMeta &meta, bool &valid) const
{
    valid = false;
    auto fit = dhcpLeases_.find(iface);
    if (fit == dhcpLeases_.end()) {
        return;
    }
    const auto &item = fit->second[GetLeaseIndex(family)];
    if (item.valid && item.generation == generation) {
        meta = item;
        valid = true;
    }
}

void EthernetManagement::SetAddrMeta(INetAddr &addr, int family)
{
    addr.family_ = (family == AF_INET6) ? INetAddr::IpType::IPV6 : INetAddr::IpType::IPV4;
    addr.type_ = addr.family_;
}

void EthernetManagement::AppendUsableGateway(IpInfo &info, int family, const INetAddr &gateway)
{
    if (CommonUtils::GetAddrFamily(gateway.address_) != family ||
        !EthernetIpUtils::IsUsableNextHopAddr(gateway)) {
        return;
    }
    auto it = std::find_if(info.gatewayList_.begin(), info.gatewayList_.end(),
        [&gateway](const INetAddr &item) { return item.address_ == gateway.address_; });
    if (it != info.gatewayList_.end()) {
        return;
    }
    INetAddr item = gateway;
    SetAddrMeta(item, family);
    info.gatewayList_.push_back(item);
}

void EthernetManagement::FillLeaseMeta(IpInfo &info, int family, const DhcpLeaseMeta *lease)
{
    info.leaseDuration_ = 0;
    if (lease == nullptr || !lease->valid) {
        return;
    }
    info.leaseDuration_ = lease->leaseDuration;
    if (!lease->serverIP.empty() && lease->serverIP != "*" &&
        CommonUtils::GetAddrFamily(lease->serverIP) == family) {
        INetAddr server;
        server.address_ = lease->serverIP;
        SetAddrMeta(server, family);
        info.dhcpServerIP_ = server;
    }
}

void EthernetManagement::FillStaticIpInfo(IpInfo &info, int family, const StaticConfiguration &stored)
{
    info.leaseDuration_ = 0;
    if (!EthernetIpUtils::IsFamilyStatic(info.mode_)) {
        return;
    }
    StaticConfiguration familyCfg = EthernetIpUtils::FilterStaticByFamily(stored, family);
    for (auto addr : familyCfg.ipAddrList_) {
        SetAddrMeta(addr, family);
        info.ipAddrList_.push_back(addr);
    }
    bool hasMask = !familyCfg.netMaskList_.empty();
    if (!hasMask) {
        hasMask = std::any_of(familyCfg.ipAddrList_.begin(), familyCfg.ipAddrList_.end(),
            [](const INetAddr &addr) { return !addr.netMask_.empty(); });
    }
    if (hasMask) {
        for (size_t i = 0; i < familyCfg.ipAddrList_.size(); ++i) {
            INetAddr mask;
            if (!familyCfg.ipAddrList_[i].netMask_.empty()) {
                mask.address_ = familyCfg.ipAddrList_[i].netMask_;
            } else if (i < familyCfg.netMaskList_.size()) {
                mask.address_ = familyCfg.netMaskList_[i].address_;
            }
            if (mask.address_.empty()) {
                continue;
            }
            SetAddrMeta(mask, family);
            info.netMaskList_.push_back(mask);
        }
        if (info.netMaskList_.size() != info.ipAddrList_.size()) {
            info.netMaskList_.clear();
        }
    }
    for (const auto &gateway : familyCfg.gatewayList_) {
        AppendUsableGateway(info, family, gateway);
    }
    for (auto dns : familyCfg.dnsServers_) {
        if (dns.address_.empty() || CommonUtils::GetAddrFamily(dns.address_) != family) {
            continue;
        }
        SetAddrMeta(dns, family);
        info.dnsServers_.push_back(dns);
    }
}

void EthernetManagement::FillRuntimeIpInfo(IpInfo &info, int family, const NetLinkInfo &linkInfo,
    const DhcpLeaseMeta *lease)
{
    for (const auto &addr : linkInfo.netAddrList_) {
        if (CommonUtils::GetAddrFamily(addr.address_) != family) {
            continue;
        }
        INetAddr item = addr;
        SetAddrMeta(item, family);
        info.ipAddrList_.push_back(item);
        INetAddr mask;
        mask.address_ = addr.netMask_.empty()
            ? ((family == AF_INET6) ? CommonUtils::GetIpv6Prefix(DEFAULT_IPV6_MAX_ADDRESS, addr.prefixlen_)
                                    : CommonUtils::GetMaskByLength(addr.prefixlen_))
            : addr.netMask_;
        if (!mask.address_.empty()) {
            SetAddrMeta(mask, family);
            info.netMaskList_.push_back(mask);
        }
    }
    for (const auto &route : linkInfo.routeList_) {
        AppendUsableGateway(info, family, route.gateway_);
    }
    for (auto dns : linkInfo.dnsList_) {
        if (dns.address_.empty() || CommonUtils::GetAddrFamily(dns.address_) != family) {
            continue;
        }
        SetAddrMeta(dns, family);
        info.dnsServers_.push_back(dns);
    }
    FillLeaseMeta(info, family, lease);
}

void EthernetManagement::FillFamilyIpInfo(const std::string &iface, const IfaceConfigSnapshot &snapshot,
    int family, IpInfo &info)
{
    info.mode_ = EthernetIpUtils::GetFamilyMode(snapshot.pair, family);
    if (!snapshot.linkUp || EthernetIpUtils::IsFamilyStatic(info.mode_)) {
        FillStaticIpInfo(info, family, snapshot.ifCfg->ipStatic_);
        return;
    }
    DhcpLeaseMeta lease;
    bool hasLease = false;
    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        GetLeaseSnapshotLocked(iface, family, snapshot.generation, lease, hasLease);
    }
    FillRuntimeIpInfo(info, family, snapshot.linkInfo, hasLease ? &lease : nullptr);
}

int32_t EthernetManagement::UpdataEthernetConfig(EthernetDhcpCallback::DhcpResult &dhcpResult,
    StaticConfiguration &config)
{
    if (dhcpResult.ipAddr.empty()) {
        NETMGR_EXT_LOG_E("DhcpResult ip addr is empty");
        return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
    }
    if (CommonUtils::GetAddrFamily(dhcpResult.ipAddr) == AF_INET) {
        ClearEthernetConfig(configsV4_[dhcpResult.iface]);
        if (!ethConfiguration_->ConvertToConfiguration(dhcpResult, configsV4_[dhcpResult.iface])) {
            NETMGR_EXT_LOG_E("UpdataEthernetConfig dhcp convert to configurations v4 error!");
            return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
        }
    } else if (CommonUtils::GetAddrFamily(dhcpResult.ipAddr) == AF_INET6) {
        ClearEthernetConfig(configsV6_[dhcpResult.iface]);
        if (!ethConfiguration_->ConvertToConfiguration(dhcpResult, configsV6_[dhcpResult.iface])) {
            NETMGR_EXT_LOG_E("UpdataEthernetConfig dhcp convert to configurations v6 error!");
            return ETHERNET_ERR_CONVERT_CONFIGURATINO_FAIL;
        }
    }
    ClearEthernetConfig(config);
    MergeEthernetConfig(config, configsV4_[dhcpResult.iface], configsV6_[dhcpResult.iface]);
    return NETMANAGER_EXT_SUCCESS;
}

void EthernetManagement::ClearEthernetConfig(StaticConfiguration &config)
{
    config.ipAddrList_.clear();
    config.routeList_.clear();
    config.gatewayList_.clear();
    config.netMaskList_.clear();
    config.dnsServers_.clear();
    config.domain_.clear();
}

void EthernetManagement::MergeEthernetConfig(StaticConfiguration &config, StaticConfiguration &configV4,
    StaticConfiguration &configV6)
{
    config.ipAddrList_.insert(config.ipAddrList_.end(), configV4.ipAddrList_.begin(), configV4.ipAddrList_.end());
    config.ipAddrList_.insert(config.ipAddrList_.end(), configV6.ipAddrList_.begin(), configV6.ipAddrList_.end());
    config.routeList_.insert(config.routeList_.end(), configV4.routeList_.begin(), configV4.routeList_.end());
    config.routeList_.insert(config.routeList_.end(), configV6.routeList_.begin(), configV6.routeList_.end());
    config.gatewayList_.insert(config.gatewayList_.end(), configV4.gatewayList_.begin(), configV4.gatewayList_.end());
    config.gatewayList_.insert(config.gatewayList_.end(), configV6.gatewayList_.begin(), configV6.gatewayList_.end());
    config.netMaskList_.insert(config.netMaskList_.end(), configV4.netMaskList_.begin(), configV4.netMaskList_.end());
    config.netMaskList_.insert(config.netMaskList_.end(), configV6.netMaskList_.begin(), configV6.netMaskList_.end());
    config.dnsServers_.insert(config.dnsServers_.end(), configV4.dnsServers_.begin(), configV4.dnsServers_.end());
    config.dnsServers_.insert(config.dnsServers_.end(), configV6.dnsServers_.begin(), configV6.dnsServers_.end());
}

int32_t EthernetManagement::GetDevInterfaceCfg(const std::string &iface, sptr<InterfaceConfiguration> &ifaceConfig)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto fit = devs_.find(iface);
    if (fit == devs_.end() || fit->second == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device does not exist", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    if (!fit->second->GetLinkUp()) {
        sptr<InterfaceConfiguration> ifcfg = fit->second->GetIfcfg();
        if (ifcfg == nullptr) {
            NETMGR_EXT_LOG_E("The iface[%{public}s] device ifcfg is nullptr", iface.c_str());
            return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
        }
        ifaceConfig = ifcfg;
        return NETMANAGER_EXT_SUCCESS;
    }
    NetLinkInfo netLinkInfo;
    if (!fit->second->GetLinkInfo(netLinkInfo)) {
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    sptr<InterfaceConfiguration> devIfcfg = fit->second->GetIfcfg();
    if (devIfcfg == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device ifcfg is nullptr", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    auto temp = ethConfiguration_->MakeInterfaceConfiguration(devIfcfg, netLinkInfo);
    if (temp == nullptr) {
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    ifaceConfig = temp;
    return NETMANAGER_EXT_SUCCESS;
}

int32_t EthernetManagement::GetDevEthernetIfaceConfig(const std::string &iface,
    sptr<EthernetIfaceConfig> &ifaceConfig)
{
    IfaceConfigSnapshot snapshot;
    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto fit = devs_.find(iface);
        if (fit == devs_.end() || fit->second == nullptr) {
            NETMGR_EXT_LOG_E("The iface[%{public}s] device does not exist", iface.c_str());
            return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
        }
        const auto &devState = fit->second;
        snapshot.ifCfg = devState->GetIfcfg();
        if (snapshot.ifCfg == nullptr) {
            NETMGR_EXT_LOG_E("The iface[%{public}s] device ifcfg is nullptr", iface.c_str());
            return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
        }
        snapshot.linkUp = devState->GetLinkUp();
        snapshot.generation = devState->GetConfigGeneration();
        if (snapshot.linkUp && !devState->GetLinkInfo(snapshot.linkInfo)) {
            snapshot.linkInfo = NetLinkInfo();
        }
    }
    snapshot.pair = EthernetIpUtils::ResolveModePair(snapshot.ifCfg);
    sptr<EthernetIfaceConfig> out = sptr<EthernetIfaceConfig>::MakeSptr();
    if (out == nullptr) {
        return NETMANAGER_EXT_ERR_INTERNAL;
    }
    out->iface_ = iface;
    FillFamilyIpInfo(iface, snapshot, AF_INET, out->ipv4Info_);
    FillFamilyIpInfo(iface, snapshot, AF_INET6, out->ipv6Info_);
    ifaceConfig = out;
    return NETMANAGER_EXT_SUCCESS;
}

int32_t EthernetManagement::IsIfaceActive(const std::string &iface, int32_t &activeStatus)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto fit = devs_.find(iface);
    if (fit == devs_.end() || fit->second == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device does not exist", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    activeStatus = static_cast<int32_t>(fit->second->GetLinkUp());
    return NETMANAGER_EXT_SUCCESS;
}

int32_t EthernetManagement::GetAllActiveIfaces(std::vector<std::string> &activeIfaces)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    for (auto it = devs_.begin(); it != devs_.end(); ++it) {
        if (it->second == nullptr) {
            continue;
        }
        if (it->second->GetLinkUp()) {
            activeIfaces.push_back(it->first);
        }
    }
    return NETMANAGER_EXT_SUCCESS;
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
int32_t EthernetManagement::GetEthLinkState(bool &linkUp)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    linkUp = false;
    bool hasDevice = false;
    for (const auto &dev : devs_) {
        if (dev.second == nullptr) {
            continue;
        }
        hasDevice = true;
        if (dev.second->GetLinkUp()) {
            linkUp = true;
            break;
        }
    }
    if (!hasDevice) {
        NETMGR_EXT_LOG_E("No ethernet device found when querying link state");
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    return NETMANAGER_EXT_SUCCESS;
}
#endif

#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
int32_t EthernetManagement::GetIfaceSupplierId(const std::string &iface, uint32_t &supplierId)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto dev = devs_.find(iface);
    if (dev == devs_.end() || dev->second == nullptr) {
        NETMGR_EXT_LOG_E("The iface[%{public}s] device does not exist", iface.c_str());
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }

    supplierId = dev->second->GetSupplierId();
    NETMGR_EXT_LOG_I("get supplier id is %{public}u\n", supplierId);
    return NETMANAGER_EXT_SUCCESS;
}
#endif // FEATURE_GET_IFACE_SUPPLIER_ID

int32_t EthernetManagement::ResetFactory()
{
    if (!ethConfiguration_->ClearAllUserConfiguration()) {
        NETMGR_EXT_LOG_E("Failed to ResetFactory!");
        return ETHERNET_ERR_USER_CONIFGURATION_CLEAR_FAIL;
    }
    NETMGR_EXT_LOG_I("Success to ResetFactory!");
    return NETMANAGER_EXT_SUCCESS;
}

void EthernetManagement::Init()
{
    static const unsigned int SLEEP_TIME = 4;
    std::this_thread::sleep_for(std::chrono::seconds(SLEEP_TIME));

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    InitEthernetEnabledState();
#endif
    RegisterCallbacks();
    if (!InitDeviceInterfaces()) {
        return;
    }

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    if (!ethernetEnabled_) {
        NETMGR_EXT_LOG_I("Ethernet is disabled, setting all interfaces down");
        DisableAllInterfaces();
        return;
    }
#endif

    StartDeviceUpThread();
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
void EthernetManagement::InitEthernetEnabledState()
{
    std::string value;
    int32_t ret = NetDataShareHelperUtilsIface::Query(ETHERNET_ENABLED_URI, KEY_ETHERNET_ENABLED, value);
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (ret == NETMANAGER_EXT_SUCCESS) {
        ethernetEnabled_ = (value == "1" || value == "true");
        NETMGR_EXT_LOG_I("EthernetManagement Init: ethernet enabled state = %{public}d", ethernetEnabled_);
    } else {
        NETMGR_EXT_LOG_W("Failed to query settingsdata, using default enabled state");
        ethernetEnabled_ = true;
    }
}
#endif

void EthernetManagement::RegisterCallbacks()
{
    if (ethDevInterfaceStateCallback_ == nullptr) {
        ethDevInterfaceStateCallback_ =
            sptr<DevInterfaceStateCallback>::MakeSptr(std::weak_ptr<EthernetManagement>(shared_from_this()));
    }
    ethDhcpNotifyCallback_ =
        sptr<EhternetDhcpNotifyCallback>::MakeSptr(std::weak_ptr<EthernetManagement>(shared_from_this()));
    if (ethDhcpController_ != nullptr) {
        ethDhcpController_->RegisterDhcpCallback(ethDhcpNotifyCallback_);
    }
    NetsysController::GetInstance().RegisterCallback(ethDevInterfaceStateCallback_);
}

bool EthernetManagement::InitDeviceInterfaces()
{
    std::regex re(IFACE_MATCH);
    std::vector<std::string> ifaces = NetsysController::GetInstance().InterfaceGetList();
    if (ifaces.empty()) {
        NETMGR_EXT_LOG_E("EthernetManagement link list is empty");
        return false;
    }
    NETMGR_EXT_LOG_D("EthernetManagement devs size[%{public}zd]", ifaces.size());
    if (!ethConfiguration_->ReadUserConfiguration(devCfgs_)) {
        NETMGR_EXT_LOG_E("EthernetManagement read user configurations error!");
        return false;
    }
    for (const auto &devName : ifaces) {
        NETMGR_EXT_LOG_D("EthernetManagement devName[%{public}s]", devName.c_str());
        if (!std::regex_search(devName, IFACE_MATCH_PATTERM)) {
            continue;
        }
        DevInterfaceAdd(devName);
    }
    return true;
}

void EthernetManagement::StartDeviceUpThread()
{
    std::weak_ptr<EthernetManagement> wp = shared_from_this();
    std::thread t([wp]() {
        auto sp = wp.lock();
        if (sp != nullptr) {
            sp->StartSetDevUpThd();
        }
    });
    pthread_setname_np(t.native_handle(), "SetDevUpThd");
    t.detach();
}

void EthernetManagement::StartSetDevUpThd()
{
    NETMGR_EXT_LOG_D("EthernetManagement StartSetDevUpThd in.");
    std::map<std::string, sptr<DevInterfaceState>> tempDevMap;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    tempDevMap = devs_;
    lock.unlock();

    for (auto &dev : tempDevMap) {
        std::string devName = dev.first;
        if (IsIfaceLinkUp(devName)) {
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
            // 开机兜底：服务启动前网线已插入，链路已 up，SetInterfaceUp 被跳过，
            // 不会产生 netsys link up 事件——在此补记录网口名并触发自动认证
            NetEapHandler::GetInstance().SetEthEapIfName(devName);
            EthEapAutoAuthController::GetInstance().OnBootCompleted();
#endif
            continue;
        }
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
        EthEapAutoAuthController::GetInstance().OnLinkDown(devName);
#endif
        while (true) {
            // adminDown 标记清除依赖回调链 netconn 侧（串行分发先于本侧，SA1151 先于 1157 启动）；
            // 此处仍见标记即视为禁用态，停止重试。
            int32_t ret = NetsysController::GetInstance().SetInterfaceUp(devName);
            if (ret == NETMANAGER_ERR_INTERFACE_ADMIN_DOWN) {
                NETMGR_EXT_LOG_I("Iface[%{public}s] is admin down, stop retry set up", devName.c_str());
                break;
            }
            if (ret != ERR_NONE) {
                sleep(SLEEP_TIME_S);
                continue;
            }
            break;
        }
    }
}

bool EthernetManagement::IsIfaceLinkUp(const std::string &iface)
{
    OHOS::nmd::InterfaceConfigurationParcel config;
    config.ifName = iface;
    if (NetsysController::GetInstance().GetInterfaceConfig(config) != ERR_NONE) {
        return false;
    }
    if (std::find(config.flags.begin(), config.flags.end(), IFACE_LINK_UP) == config.flags.end() ||
        std::find(config.flags.begin(), config.flags.end(), IFACE_RUNNING) == config.flags.end()) {
        return false;
    }
    UpdateInterfaceState(iface, true);
    return true;
}

void EthernetManagement::StartDhcpClient(const std::string &dev, sptr<DevInterfaceState> &devState)
{
    NETMGR_EXT_LOG_D("EthernetManagement StartDhcpClient[%{public}s]", dev.c_str());
    ethDhcpController_->StartClient(dev, true);
    devState->SetDhcpReqState(true);
}

void EthernetManagement::StopDhcpClient(const std::string &dev, sptr<DevInterfaceState> &devState)
{
    NETMGR_EXT_LOG_D("EthernetManagement StopDhcpClient[%{public}s]", dev.c_str());
    ethDhcpController_->StopClient(dev, true);
    devState->SetDhcpReqState(false);
}

void EthernetManagement::DevInterfaceAdd(const std::string &devName)
{
    NETMGR_EXT_LOG_D("Interface name:[%{public}s] add.", devName.c_str());
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto fitDev = devs_.find(devName);
    if (fitDev != devs_.end()) {
        NETMGR_EXT_LOG_E("Interface name:[%{public}s] has added.", devName.c_str());
        return;
    }
    sptr<DevInterfaceState> devState = new (std::nothrow) DevInterfaceState();
    if (devState == nullptr) {
        NETMGR_EXT_LOG_E("devState is nullptr");
        return;
    }
    ethConfiguration_->ReadSystemConfiguration(devCaps_, devCfgs_);
    devs_.insert(std::make_pair(devName, devState));
    devState->SetDevName(devName);
    auto fitCfg = devCfgs_.find(devName);
    if (fitCfg != devCfgs_.end()) {
        if (fitCfg->second->mode_ == LAN_STATIC || fitCfg->second->mode_ == LAN_DHCP) {
            NETMGR_EXT_LOG_D("Lan Interface name:[%{public}s] add, mode [%{public}d]",
                             devName.c_str(), fitCfg->second->mode_);
            devState->SetLancfg(fitCfg->second);
            ethLanManageMent_->UpdateLanLinkInfo(devState);
            return;
        }
        devState->RemoteRegisterNetSupplier();
        devState->SetIfcfg(fitCfg->second);
    } else {
        sptr<InterfaceConfiguration> ifCfg = sptr<InterfaceConfiguration>::MakeSptr();
        ifCfg->mode_ = DHCP;
        ifCfg->modeIpv6_ = DHCP;
        devState->RemoteRegisterNetSupplier();
        devState->SetIfcfg(ifCfg);
    }
    auto fitCap = devCaps_.find(devName);
    if (fitCap != devCaps_.end()) {
        devState->SetNetCaps(fitCap->second);
    }
}

void EthernetManagement::DevInterfaceRemove(const std::string &devName)
{
    NETMGR_EXT_LOG_D("Interface name:[%{public}s] remove.", devName.c_str());
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto fitDev = devs_.find(devName);
    if (fitDev != devs_.end()) {
        if (fitDev->second != nullptr) {
            fitDev->second->RemoteUnregisterNetSupplier();
        }
        devs_.erase(fitDev);
    }
    netLinkConfigs_.erase(devName);
    configsV4_.erase(devName);
    configsV6_.erase(devName);
    ClearLeaseMetaLocked(devName);
}

void EthernetManagement::GetDumpInfo(std::string &info)
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    std::for_each(devs_.begin(), devs_.end(), [&info](const auto &dev) {
        if (dev.second != nullptr) {
            dev.second->GetDumpInfo(info);
        }
    });
}

bool EthernetManagement::ModeInputCheck(IPSetMode origin, IPSetMode input)
{
    if (origin == STATIC || origin == DHCP) {
        if (input == LAN_STATIC || input == LAN_DHCP) {
            return false;
        }
    } else if (origin == LAN_STATIC || origin == LAN_DHCP) {
        if (input == STATIC || input == DHCP) {
            return false;
        }
    }
    return true;
}

bool EthernetManagement::ModeInputCheck(const EthernetIpUtils::ModePair &origin,
    const EthernetIpUtils::ModePair &input)
{
    return ModeInputCheck(origin.v4, input.v4) && ModeInputCheck(origin.v6, input.v6);
}

bool EthernetManagement::GetSysNodeValue(const std::string &nodePath, std::string &nodeVal)
{
    std::ifstream infile;
    std::string strLine;
    std::error_code ec;

    std::filesystem::path filePath(nodePath);
    if (!std::filesystem::exists(filePath)) {
        NETMGR_EXT_LOG_E("GetSysNodeValue nodePath not exist");
        return false;
    }
    auto truePath = std::filesystem::canonical(filePath, ec);
    if (ec) {
        NETMGR_EXT_LOG_E("GetSysNodeValue canonical failed:%{public}s", ec.message().c_str());
        return false;
    }
    std::string truePathStr = truePath.string();
    infile.open(truePathStr);
    if (!infile.is_open()) {
        NETMGR_EXT_LOG_E("GetSysNodeValue open failed");
        return false;
    }
    while (getline(infile, strLine)) {
        nodeVal.append(strLine);
    }
    infile.close();
    return true;
}

void EthernetManagement::GetUsbEthDeviceInfo(const std::string &iface, std::string &nodePath,
    std::vector<EthernetDeviceInfo> &deviceInfoList)
{
    size_t pos = nodePath.find_last_of('/');
    if (pos != std::string::npos) {
        nodePath.erase(pos);
    }
    EthernetDeviceInfo tempDeviceInfo;
    tempDeviceInfo.ifaceName_ = iface;
    tempDeviceInfo.connectionMode_ = EXTERNAL;
    bool ret = true;
    ret &= GetSysNodeValue(nodePath + ITEM_DEVICE_NAME, tempDeviceInfo.deviceName_);
    ret &= GetSysNodeValue(nodePath + ITEM_SUPPLIER_NAME, tempDeviceInfo.supplierName_);
    ret &= GetSysNodeValue(nodePath + ITEM_SUPPLIER_ID, tempDeviceInfo.supplierId_);
    ret &= GetSysNodeValue(nodePath + ITEM_MAXIMUM_RATE, tempDeviceInfo.maximumRate_);
    tempDeviceInfo.productName_ = tempDeviceInfo.deviceName_;
    tempDeviceInfo.maximumRate_ += ITEM_UNIT_MBS;
    if (ret) {
        deviceInfoList.push_back(tempDeviceInfo);
    }
}

void EthernetManagement::PciIdsGetName(std::string &name, std::string &line, size_t idLen)
{
    name = line.substr(idLen);
    size_t start = name.find_first_not_of(" \t");
    if (start != std::string::npos) {
        name = name.substr(start);
    }
}

bool EthernetManagement::QueryPciIdsFile(const std::string &vendorHex, const std::string &deviceHex,
    std::string &supplierName, std::string &deviceName)
{
    std::ifstream infile(PCI_IDS_FILE_PATH);
    if (!infile.is_open()) {
        return false;
    }
    // LCOV_EXCL_START
    std::string line;
    bool vendorFound = false;
    while (getline(infile, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (line[0] != '\t') {
            if (vendorFound) {
                break;
            }
            size_t idEnd = line.find_first_of(" \t");
            if (idEnd == std::string::npos || idEnd == 0) {
                continue;
            }
            std::string curVendor = line.substr(0, idEnd);
            if (curVendor > vendorHex) {
                break;
            }
            if (curVendor == vendorHex) {
                PciIdsGetName(supplierName, line, idEnd);
                vendorFound = true;
            }
        } else if (vendorFound && line.size() > 1 && line[0] == '\t' && line[1] != '\t') {
            std::string devLine = line.substr(1);
            size_t idEnd = devLine.find_first_of(" \t");
            if (idEnd == std::string::npos || idEnd == 0) {
                continue;
            }
            std::string curDevice = devLine.substr(0, idEnd);
            if (curDevice > deviceHex) {
                break;
            }
            if (curDevice == deviceHex) {
                PciIdsGetName(deviceName, devLine, idEnd);
                infile.close();
                return true;
            }
        }
    }
    // LCOV_EXCL_STOP
    infile.close();
    return false;
}

void EthernetManagement::GetPciEthDeviceInfo(const std::string &iface, std::string nodePath,
    std::vector<EthernetDeviceInfo> &deviceInfoList)
{
    std::string value;
    if (!GetSysNodeValue(nodePath, value)) {
        return;
    }
    auto valVec = CommonUtils::Split(value, ITEM_COMMA);
    if (valVec.size() != INDEX_FOUR) {
        return;
    }
    EthernetDeviceInfo tempDeviceInfo;
    tempDeviceInfo.ifaceName_ = iface;
    tempDeviceInfo.connectionMode_ = BUILT_IN;
    tempDeviceInfo.deviceName_ = valVec[INDEX_ZERO];
    tempDeviceInfo.supplierId_ = valVec[INDEX_ONE];
    tempDeviceInfo.supplierName_ = valVec[INDEX_TWO];
    tempDeviceInfo.maximumRate_ = valVec[INDEX_THREE] + ITEM_UNIT_MBS;
    tempDeviceInfo.productName_ = tempDeviceInfo.deviceName_;
    for (const auto &devInfo : deviceInfoList) {
        if (devInfo.supplierId_ == tempDeviceInfo.supplierId_) {
            return;
        }
    }
    deviceInfoList.push_back(tempDeviceInfo);
}

void EthernetManagement::GetPciEthDeviceInfoExt(const std::string &iface, const std::string &nodePath,
    std::vector<EthernetDeviceInfo> &deviceInfoList)
{
    std::string devPath = nodePath + ITEM_DEVICE;
    EthernetDeviceInfo tempDeviceInfo;
    bool ret = GetSysNodeValue(devPath + ITEM_VENDOR, tempDeviceInfo.supplierId_);
    std::string devId;
    ret &= GetSysNodeValue(devPath + ITEM_DEVICE, devId);
    if (tempDeviceInfo.supplierId_.size() > PCI_IDPREFIX_LEN &&
        tempDeviceInfo.supplierId_.substr(0, PCI_IDPREFIX_LEN) == PCI_ID_PREFIX) {
        tempDeviceInfo.supplierId_ =
            tempDeviceInfo.supplierId_.substr(PCI_IDPREFIX_LEN, PCI_ID_LEN);
    }
    if (devId.size() > PCI_IDPREFIX_LEN && devId.substr(0, PCI_IDPREFIX_LEN) == PCI_ID_PREFIX) {
        devId = devId.substr(PCI_IDPREFIX_LEN, PCI_ID_LEN);
    }
    for (const auto &devInfo : deviceInfoList) {
        if (devInfo.supplierId_ == tempDeviceInfo.supplierId_) {
            return;
        }
    }
    if (!QueryPciIdsFile(tempDeviceInfo.supplierId_, devId,
        tempDeviceInfo.supplierName_, tempDeviceInfo.deviceName_)) {
        NETMGR_EXT_LOG_D("GetPciEthDeviceInfoExt device not in ids file");
        return;
    }
    ret &= GetSysNodeValue(nodePath + ITEM_MAXIMUM_RATE, tempDeviceInfo.maximumRate_);
    tempDeviceInfo.ifaceName_ = iface;
    tempDeviceInfo.connectionMode_ = BUILT_IN;
    tempDeviceInfo.maximumRate_ += ITEM_UNIT_MBS;
    tempDeviceInfo.productName_ = tempDeviceInfo.deviceName_;
    if (ret) {
        deviceInfoList.push_back(tempDeviceInfo);
    }
}

int32_t EthernetManagement::GetDeviceInformation(std::vector<EthernetDeviceInfo> &deviceInfoList)
{
    deviceInfoList.clear();
    std::vector<std::string> ifaces;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    for (auto it = devs_.begin(); it != devs_.end(); ++it) {
        ifaces.emplace_back(it->first);
    }
    lock.unlock();
    for (std::string &iface : ifaces) {
        std::string netDevicePath = SYS_CLASS_NET_PATH + iface + ITEM_DEVICE;
        std::filesystem::path filePath(netDevicePath);
        auto truePath = std::filesystem::canonical(filePath);
        if (!std::filesystem::exists(truePath)) {
            NETMGR_EXT_LOG_E("GetDeviceInformation truePath %{public}s not exist", truePath.string().c_str());
            continue;
        }
        std::string netDevNodePath = truePath.string();
        if (netDevNodePath.find(ITEM_USB) != std::string::npos) {
            GetUsbEthDeviceInfo(iface, netDevNodePath, deviceInfoList);
        } else {
            GetPciEthDeviceInfo(iface, MDIO_BUS_DEV_INFO_PATH, deviceInfoList);
            if (netDevNodePath.find(ITEM_PCI) != std::string::npos) {
                GetPciEthDeviceInfoExt(iface, SYS_CLASS_NET_PATH + iface, deviceInfoList);
            }
        }
    }
    if (deviceInfoList.size() == 0) {
        NETMGR_EXT_LOG_E("GetDeviceInformation list empty");
        return ETHERNET_ERR_DEVICE_INFORMATION_NOT_EXIST;
    }
    return NETMANAGER_EXT_SUCCESS;
}

#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
int32_t EthernetManagement::EnableEthernet()
{
    NETMGR_EXT_LOG_I("EnableEthernet start");
    {
        std::unique_lock<std::shared_mutex> lock(mutex_);

        if (ethernetEnabled_) {
            NETMGR_EXT_LOG_W("Ethernet is already enabled");
            return NETMANAGER_EXT_SUCCESS;
        }

        ethernetEnabled_ = true;
    }

    int32_t ret = NetDataShareHelperUtilsIface::Update(ETHERNET_ENABLED_URI, KEY_ETHERNET_ENABLED, "1");
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("Failed to update settingsdata: %{public}d", ret);
    }

    EnableAllInterfaces();
    ReinitializeNetwork();

    NETMGR_EXT_LOG_I("EnableEthernet success");
    return NETMANAGER_EXT_SUCCESS;
}

int32_t EthernetManagement::DisableEthernet()
{
    NETMGR_EXT_LOG_I("DisableEthernet start");
    {
        std::unique_lock<std::shared_mutex> lock(mutex_);

        if (!ethernetEnabled_) {
            NETMGR_EXT_LOG_W("Ethernet is already disabled");
            return NETMANAGER_EXT_SUCCESS;
        }

        ethernetEnabled_ = false;
    }

    CleanupNetworkState();

    int32_t ret = NetDataShareHelperUtilsIface::Update(ETHERNET_ENABLED_URI, KEY_ETHERNET_ENABLED, "0");
    if (ret != NETMANAGER_EXT_SUCCESS) {
        NETMGR_EXT_LOG_E("Failed to update settingsdata: %{public}d", ret);
    }

    DisableAllInterfaces();

    NETMGR_EXT_LOG_I("DisableEthernet success");
    return NETMANAGER_EXT_SUCCESS;
}

bool EthernetManagement::IsEthernetEnabled()
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return ethernetEnabled_;
}

void EthernetManagement::EnableAllInterfaces()
{
    NETMGR_EXT_LOG_I("EnableAllInterfaces start");
    std::vector<std::string> devNames;
    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        for (auto &[devName, devState] : devs_) {
            (void)devState;
            devNames.push_back(devName);
        }
    }
    for (const auto &devName : devNames) {
        // adminDown 标记清除依赖回调链 netconn 侧（串行分发先于本侧，SA1151 先于 1157 启动）；
        // 此处仍见标记即视为禁用态，skip。
        int32_t ret = NetsysController::GetInstance().SetInterfaceUp(devName);
        if (ret == NETMANAGER_ERR_INTERFACE_ADMIN_DOWN) {
            NETMGR_EXT_LOG_I("Iface[%{public}s] is admin down, skip set up", devName.c_str());
        } else if (ret != ERR_NONE) {
            NETMGR_EXT_LOG_E("Failed to set interface up: %{public}s", devName.c_str());
        }
    }
}

void EthernetManagement::DisableAllInterfaces()
{
    NETMGR_EXT_LOG_I("DisableAllInterfaces start");
    std::vector<std::string> devNames;
    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        for (auto &[devName, devState] : devs_) {
            (void)devState;
            devNames.push_back(devName);
        }
    }
    for (const auto &devName : devNames) {
        if (NetsysController::GetInstance().SetInterfaceDown(devName) != ERR_NONE) {
            NETMGR_EXT_LOG_E("Failed to set interface down: %{public}s", devName.c_str());
        }
    }
}

void EthernetManagement::ReinitializeNetwork()
{
    NETMGR_EXT_LOG_I("ReinitializeNetwork start");
    std::map<std::string, sptr<DevInterfaceState>> tempDevMap;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    tempDevMap = devs_;
    lock.unlock();

    for (auto &[devName, devState] : tempDevMap) {
        if (devState == nullptr) {
            continue;
        }
        if (IsIfaceLinkUp(devName)) {
            UpdateInterfaceState(devName, true);
        }
    }
}

void EthernetManagement::CleanupNetworkState()
{
    NETMGR_EXT_LOG_I("CleanupNetworkState start");
    std::unique_lock<std::shared_mutex> lock(mutex_);
    for (auto &[devName, devState] : devs_) {
        if (devState == nullptr) {
            continue;
        }
        StopDhcpClient(devName, devState);
        if (devState->IsLanIface()) {
            ethLanManageMent_->ReleaseLanNetLink(devState);
        } else {
            devState->RemoteUpdateNetSupplierInfo();
        }
    }

    netLinkConfigs_.clear();
    configsV4_.clear();
    configsV6_.clear();
    dhcpLeases_.clear();
}
#endif
} // namespace NetManagerStandard
} // namespace OHOS
