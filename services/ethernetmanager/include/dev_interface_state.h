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

#ifndef DEV_INTERFACE_STATE_H
#define DEV_INTERFACE_STATE_H

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <set>
#include <string>
#include <vector>
#include <shared_mutex>

#include "http_proxy.h"
#include "mac_address_info.h"
#include "ethernet_ip_utils.h"
#include "interface_configuration.h"
#include "net_all_capabilities.h"
#include "net_link_info.h"
#include "net_specifier.h"
#include "net_supplier_info.h"
#include "refbase.h"
#include <atomic>

namespace OHOS {
namespace NetManagerStandard {
class DevInterfaceState : public virtual RefBase {
public:
    DevInterfaceState();
    ~DevInterfaceState() = default;
    void SetDevName(const std::string &devName);
    void SetNetCaps(const std::set<NetCap> &netCaps);
    void SetLinkUp(bool up);
    void SetlinkInfo(sptr<NetLinkInfo> &linkInfo);
    void ClearLinkInfo();
    void SetIfcfg(sptr<InterfaceConfiguration> &ifCfg, bool updateLink = true);
    void SetLancfg(sptr<InterfaceConfiguration> &ifCfg, bool updateLink = true);
    void SetDhcpReqState(bool dhcpReqState);
    uint8_t GetDhcpRunningMask() const;
    void SetDhcpRunningMask(uint8_t mask);
    void SetDhcpRunningBits(uint8_t bits);
    void ClearDhcpRunningBits(uint8_t bits);
    uint64_t GetConfigGeneration() const;
    void UpdateNetHttpProxy(const HttpProxy &httpProxy);
    void UpdateLinkInfo(const StaticConfiguration &config);
    std::string GetDevName() const;
    const std::set<NetCap> &GetNetCaps() const;
    std::set<NetCap> GetNetCaps();
    bool GetLinkUp() const;
    bool GetLinkInfo(NetLinkInfo &linkInfo);
    sptr<InterfaceConfiguration> GetIfcfg() const;
    IPSetMode GetIPSetMode() const;
    bool GetDhcpReqState() const;
    bool IsLanIface();
    void UpdateLanLinkInfo();
    void UpdateLanLinkInfo(const StaticConfiguration &config);
    void RemoteRegisterNetSupplier();
    void RemoteUnregisterNetSupplier();
    void RemoteUpdateNetLinkInfo();
    void RemoteUpdateNetSupplierInfo();
#ifdef FEATURE_GET_IFACE_SUPPLIER_ID
    uint32_t GetSupplierId() const;
#endif // FEATURE_GET_IFACE_SUPPLIER_ID

    void GetDumpInfo(std::string &info);
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    bool GetIpConnectFlag();
    void SetIpConnectFlag(bool state);
#endif

private:
    enum ConnLinkState { REGISTERED, UNREGISTERED, LINK_AVAILABLE, LINK_UNAVAILABLE };
    void UpdateLinkInfo();
    void UpdateSupplierAvailable();
    void CreateLocalRoute(const std::string &iface, const std::vector<INetAddr> &ipAddrList,
                          const std::vector<INetAddr> &netMaskList);
    std::string GetIpv4Prefix(const std::string &ipv4Addr, const std::vector<INetAddr> &netMaskList);
    void GetTargetNetAddrWithSameFamily(const std::string &bySrcAddr, const std::vector<INetAddr> &fromAddrList,
                                        INetAddr &targetNetAddr);
    void GetRoutePrefixlen(const std::string &bySrcAddr, const std::vector<INetAddr> &fromAddrList,
                           INetAddr &targetNetAddr);
    uint8_t GetIpType(const std::string& ipAddr);
    void CreateDefaultRoute(const std::vector<INetAddr> &gatewayList, bool hasIpv4Addr, bool hasIpv6Addr);
    void CreateDefaultRouteFromConfig(const StaticConfiguration &config, const EthernetIpUtils::ModePair &pair);
    void FillDnsList();

private:
    ConnLinkState connLinkState_ = UNREGISTERED;
    uint32_t netSupplier_ = 0;
    std::string devName_;
    std::atomic<bool> linkUp_{false};
    std::atomic<uint8_t> dhcpRunningMask_{0};
    std::atomic<uint64_t> configGeneration_{0};
    std::shared_mutex linkInfoMutex_;
    sptr<NetLinkInfo> linkInfo_ = nullptr;
    sptr<NetSupplierInfo> netSupplierInfo_ = nullptr;
    sptr<InterfaceConfiguration> ifCfg_ = nullptr;
    sptr<MacAddressInfo> macAddrInfo_ = nullptr;
    std::set<NetCap> netCaps_;
    NetBearType bearerType_ = BEARER_ETHERNET;
    mutable std::shared_mutex ifCfgMutex_;
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    bool ipConnectFlag_ = false;
#endif
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // DEV_INTERFACE_STATE_H
