/*
 * Copyright (c) 2021-2024 Huawei Device Co., Ltd.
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

#ifndef ETHERNET_MANAGEMENT_H
#define ETHERNET_MANAGEMENT_H

#include <array>
#include <map>
#include <shared_mutex>

#include "dev_interface_state.h"
#include "ethernet_configuration.h"
#include "ethernet_device_info.h"
#include "ethernet_dhcp_controller.h"
#include "ethernet_iface_config.h"
#include "ethernet_ip_utils.h"
#include "iservice_registry.h"
#include "mac_address_info.h"
#include "netsys_controller_callback.h"
#include "system_ability_definition.h"
#include "ethernet_lan_management.h"
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
#include "net_datashare_utils_iface.h"
#endif

namespace OHOS {
namespace NetManagerStandard {
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
namespace {
constexpr const char *ETHERNET_ENABLED_URI =
    "datashare:///com.ohos.settingsdata/entry/settingsdata/SETTINGSDATA?"
    "Proxy=true&key=settings.netmanager.ethernet_enabled";
constexpr const char *KEY_ETHERNET_ENABLED = "settings.netmanager.ethernet_enabled";
}
#endif
class EthernetManagement : public std::enable_shared_from_this<EthernetManagement> {
public:
    EthernetManagement();
    ~EthernetManagement();
    void Init();
    int32_t UpdateDevInterfaceLinkInfo(EthernetDhcpCallback::DhcpResult &dhcpResult);
    void UpdateInterfaceState(const std::string &dev, bool up);
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    void ForceRestartDhcp(const std::string &dev);
#endif
    int32_t GetMacAddress(std::vector<MacAddressInfo> &macAddrList);
    int32_t UpdateDevInterfaceCfg(const std::string &iface, sptr<InterfaceConfiguration> cfg);
    int32_t GetDevInterfaceCfg(const std::string &iface, sptr<InterfaceConfiguration> &ifaceConfig);
    int32_t GetDevEthernetIfaceConfig(const std::string &iface, sptr<EthernetIfaceConfig> &ifaceConfig);
    int32_t IsIfaceActive(const std::string &iface, int32_t &activeStatus);
    int32_t GetAllActiveIfaces(std::vector<std::string> &activeIfaces);
#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
    int32_t GetIfaceSupplierId(const std::string &iface, uint32_t &supplierId);
#endif // FEATURE_GET_IFACE_SUPPLIER_ID
    int32_t ResetFactory();
    void GetDumpInfo(std::string &info);
    void DevInterfaceAdd(const std::string &devName);
    void DevInterfaceRemove(const std::string &devName);
    int32_t GetDeviceInformation(std::vector<EthernetDeviceInfo> &deviceInfoList);
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    int32_t EnableEthernet();
    int32_t DisableEthernet();
    bool IsEthernetEnabled();
    int32_t GetEthLinkState(bool &linkUp);
#endif

private:
    class EhternetDhcpNotifyCallback : public EthernetDhcpCallback {
    public:
        EhternetDhcpNotifyCallback(std::weak_ptr<EthernetManagement> ethernetManagement)
            : ethernetManagement_(ethernetManagement) {}
        int32_t OnDhcpSuccess(EthernetDhcpCallback::DhcpResult &dhcpResult) override;

    private:
        std::weak_ptr<EthernetManagement> ethernetManagement_;
    };

private:
    class DevInterfaceStateCallback : public NetsysControllerCallback {
    public:
        DevInterfaceStateCallback(std::weak_ptr<EthernetManagement> ethernetManagement)
            : ethernetManagement_(ethernetManagement) {}
        ~DevInterfaceStateCallback() = default;
        int32_t OnInterfaceAddressUpdated(const std::string &, const std::string &, int, int) override;
        int32_t OnInterfaceAddressRemoved(const std::string &, const std::string &, int, int) override;
        int32_t OnInterfaceAdded(const std::string &iface) override;
        int32_t OnInterfaceRemoved(const std::string &iface) override;
        int32_t OnInterfaceChanged(const std::string &, bool) override;
        int32_t OnInterfaceLinkStateChanged(const std::string &ifName, bool up) override;
        int32_t OnRouteChanged(bool, const std::string &, const std::string &, const std::string &) override;
        int32_t OnDhcpSuccess(NetsysControllerCallback::DhcpResult &dhcpResult) override;
        int32_t OnBandwidthReachedLimit(const std::string &limitName, const std::string &iface) override;

    private:
        std::weak_ptr<EthernetManagement> ethernetManagement_;
    };

private:
    struct IfaceConfigSnapshot {
        sptr<InterfaceConfiguration> ifCfg;
        EthernetIpUtils::ModePair pair{STATIC, STATIC};
        NetLinkInfo linkInfo;
        bool linkUp = false;
        uint64_t generation = 0;
    };

    struct DhcpLeaseMeta {
        std::string serverIP;
        int32_t leaseDuration = 0;
        uint64_t generation = 0;
        bool valid = false;
    };

    static constexpr uint32_t LEASE_INFINITE_RAW = 0xFFFFFFFFu;
    static constexpr int32_t LEASE_DURATION_INFINITE = -1;
    static constexpr size_t LEASE_FAMILY_COUNT = 2;
    static constexpr size_t LEASE_INDEX_V4 = 0;
    static constexpr size_t LEASE_INDEX_V6 = 1;
    static void SetAddrMeta(INetAddr &addr, int family);
    static void AppendUsableGateway(IpInfo &info, int family, const INetAddr &gateway);
    static void FillLeaseMeta(IpInfo &info, int family, const DhcpLeaseMeta *lease);
    static void FillStaticIpInfo(IpInfo &info, int family, const StaticConfiguration &stored);
    static void FillRuntimeIpInfo(IpInfo &info, int family, const NetLinkInfo &linkInfo,
        const DhcpLeaseMeta *lease);
    static size_t GetLeaseIndex(int family);
    void FillFamilyIpInfo(const std::string &iface, const IfaceConfigSnapshot &snapshot, int family, IpInfo &info);

    std::string GetMacAddr(const std::string &iface);
    std::string HwAddrToStr(char *hwaddr);
    void UpdateInterfaceUp(const std::string &dev, sptr<DevInterfaceState> devState,
        const sptr<InterfaceConfiguration> &ifCfg, const EthernetIpUtils::ModePair &pair);
    void UpdateInterfaceDown(const std::string &dev, sptr<DevInterfaceState> devState, bool isLan);
    int32_t UpdateDhcpStateLocked(EthernetDhcpCallback::DhcpResult &dhcpResult,
        sptr<DevInterfaceState> &devState, StaticConfiguration &merged, bool &shouldApply);
    int32_t NormalizeUserCfg(const std::string &iface, const sptr<InterfaceConfiguration> &cfg,
        const EthernetIpUtils::ModePair &newPair, sptr<InterfaceConfiguration> &normalized);
    void StartDhcpClient(const std::string &dev, sptr<DevInterfaceState> &devState);
    void StopDhcpClient(const std::string &dev, sptr<DevInterfaceState> &devState);
    bool StartDhcpClientFamilies(const std::string &dev, sptr<DevInterfaceState> &devState, uint8_t startMask);
    void StopDhcpClientFamilies(const std::string &dev, sptr<DevInterfaceState> &devState, uint8_t stopMask);
    void ReconcileDhcp(const std::string &iface, sptr<DevInterfaceState> devState,
        const EthernetIpUtils::ModePair &pair);
    int32_t ApplyDevInterfaceCfg(const std::string &iface, sptr<DevInterfaceState> devState,
        sptr<InterfaceConfiguration> cfg, const EthernetIpUtils::ModePair &oldPair,
        const EthernetIpUtils::ModePair &newPair);
    StaticConfiguration BuildMergedStaticConfigLocked(const std::string &iface,
        const sptr<InterfaceConfiguration> &cfg) const;
    void AppendMergedFamilyStaticLocked(const std::string &iface, int family, IPSetMode mode,
        const StaticConfiguration &stored, StaticConfiguration &out) const;
    void RefreshUnchangedDhcpLease(const std::string &iface, uint8_t runningBefore,
        const EthernetIpUtils::ModePair &oldPair, const EthernetIpUtils::ModePair &newPair, uint64_t generation);
    void UpdateLeaseMetaLocked(const std::string &iface, int family,
        const EthernetDhcpCallback::DhcpResult &dhcpResult, uint64_t generation);
    void RefreshLeaseGenerationLocked(const std::string &iface, int family, uint64_t generation);
    void ClearLeaseMetaLocked(const std::string &iface, int family = AF_UNSPEC);
    void ResetDhcpCacheLocked(const std::string &iface, bool v4Changed, bool v6Changed);
    void GetLeaseSnapshotLocked(const std::string &iface, int family, uint64_t generation,
        DhcpLeaseMeta &meta, bool &valid) const;
    void StartSetDevUpThd();
    bool IsIfaceLinkUp(const std::string &iface);
    bool ModeInputCheck(IPSetMode origin, IPSetMode input);
    bool ModeInputCheck(const EthernetIpUtils::ModePair &origin, const EthernetIpUtils::ModePair &input);
    bool GetSysNodeValue(const std::string &nodePath, std::string &nodeVal);
    void PciIdsGetName(std::string &name, std::string &line, size_t idLen);
    bool QueryPciIdsFile(const std::string &vendorHex, const std::string &deviceHex,
        std::string &supplierName, std::string &deviceName);
    void GetPciEthDeviceInfo(const std::string &iface, std::string nodePath,
        std::vector<EthernetDeviceInfo> &deviceInfoList);
    void GetPciEthDeviceInfoExt(const std::string &iface, const std::string &nodePath,
        std::vector<EthernetDeviceInfo> &deviceInfoList);
    void GetUsbEthDeviceInfo(const std::string &iface, std::string &nodePath,
        std::vector<EthernetDeviceInfo> &deviceInfoList);
    bool CanModifyCheck(IPSetMode origin, IPSetMode input);
    bool CanModifyCheck(const EthernetIpUtils::ModePair &origin, const EthernetIpUtils::ModePair &input);
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    void ReportSetEthIpIntercept();
#endif
    void ProcessChangeMode(
        const std::string &iface, sptr<DevInterfaceState> devState, sptr<InterfaceConfiguration> cfg);
    int32_t UpdataEthernetConfig(EthernetDhcpCallback::DhcpResult &dhcpResult, StaticConfiguration &config);
    void ClearEthernetConfig(StaticConfiguration &config);
    void MergeEthernetConfig(StaticConfiguration &config, StaticConfiguration &configV4,
        StaticConfiguration &configV6);
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    void EnableAllInterfaces();
    void DisableAllInterfaces();
    void ReinitializeNetwork();
    void CleanupNetworkState();
    void InitEthernetEnabledState();
#endif
    void RegisterCallbacks();
    bool InitDeviceInterfaces();
    void StartDeviceUpThread();

private:
    std::map<std::string, std::set<NetCap>> devCaps_;
    std::map<std::string, sptr<InterfaceConfiguration>> devCfgs_;
    std::map<std::string, sptr<DevInterfaceState>> devs_;
    std::unique_ptr<EthernetConfiguration> ethConfiguration_ = nullptr;
    std::unique_ptr<EthernetDhcpController> ethDhcpController_ = nullptr;
    sptr<EhternetDhcpNotifyCallback> ethDhcpNotifyCallback_ = nullptr;
    sptr<NetsysControllerCallback> ethDevInterfaceStateCallback_ = nullptr;
    std::map<std::string, StaticConfiguration> netLinkConfigs_;
    std::unique_ptr<EthernetLanManagement> ethLanManageMent_ = nullptr;
    std::shared_mutex mutex_;
    std::map<std::string, StaticConfiguration> configsV4_;
    std::map<std::string, StaticConfiguration> configsV6_;
    /* key: iface, value: [0]=IPv4, [1]=IPv6; protected by mutex_ */
    std::map<std::string, std::array<DhcpLeaseMeta, LEASE_FAMILY_COUNT>> dhcpLeases_;
#ifdef NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE
    bool ethernetEnabled_ = true;
#endif
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // ETHERNET_MANAGEMENT_H
