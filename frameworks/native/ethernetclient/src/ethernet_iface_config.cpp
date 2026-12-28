/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "ethernet_iface_config.h"

#include <algorithm>
#include <memory>

#include "netmgr_ext_log_wrapper.h"

namespace OHOS {
namespace NetManagerStandard {
bool IpInfo::WriteNetAddrList(Parcel &parcel, const std::vector<INetAddr> &list, uint32_t maxSize)
{
    uint32_t size = static_cast<uint32_t>(std::min(maxSize, static_cast<uint32_t>(list.size())));
    if (!parcel.WriteUint32(size)) {
        return false;
    }
    for (uint32_t i = 0; i < size; ++i) {
        if (!list[i].Marshalling(parcel)) {
            return false;
        }
    }
    return true;
}

bool IpInfo::ReadNetAddrList(Parcel &parcel, std::vector<INetAddr> &list, uint32_t maxSize)
{
    uint32_t size = 0;
    if (!parcel.ReadUint32(size)) {
        return false;
    }
    if (size > maxSize) {
        NETMGR_EXT_LOG_E("ReadNetAddrList size[%{public}u] exceeds max[%{public}u]", size, maxSize);
        return false;
    }
    list.clear();
    for (uint32_t i = 0; i < size; ++i) {
        INetAddr addr;
        if (!ReadOneNetAddr(parcel, addr)) {
            return false;
        }
        list.push_back(addr);
    }
    return true;
}

bool IpInfo::ReadOneNetAddr(Parcel &parcel, INetAddr &addr)
{
    sptr<INetAddr> ptr = INetAddr::Unmarshalling(parcel);
    if (ptr == nullptr) {
        return false;
    }
    addr = *ptr;
    return true;
}

bool IpInfo::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(static_cast<int32_t>(mode_)) ||
        !WriteNetAddrList(parcel, ipAddrList_, MAX_ADDR_SIZE) ||
        !WriteNetAddrList(parcel, gatewayList_, MAX_ADDR_SIZE) ||
        !WriteNetAddrList(parcel, netMaskList_, MAX_ADDR_SIZE) ||
        !WriteNetAddrList(parcel, dnsServers_, MAX_DNS_SIZE) ||
        !dhcpServerIP_.Marshalling(parcel) ||
        !parcel.WriteInt32(leaseDuration_)) {
        NETMGR_EXT_LOG_E("IpInfo marshalling failed");
        return false;
    }
    return true;
}

bool IpInfo::Unmarshalling(Parcel &parcel, IpInfo &info)
{
    int32_t mode = 0;
    if (!parcel.ReadInt32(mode) ||
        !ReadNetAddrList(parcel, info.ipAddrList_, MAX_ADDR_SIZE) ||
        !ReadNetAddrList(parcel, info.gatewayList_, MAX_ADDR_SIZE) ||
        !ReadNetAddrList(parcel, info.netMaskList_, MAX_ADDR_SIZE) ||
        !ReadNetAddrList(parcel, info.dnsServers_, MAX_DNS_SIZE) ||
        !ReadOneNetAddr(parcel, info.dhcpServerIP_) ||
        !parcel.ReadInt32(info.leaseDuration_)) {
        NETMGR_EXT_LOG_E("IpInfo unmarshalling failed");
        return false;
    }
    if (mode < static_cast<int32_t>(STATIC) || mode > static_cast<int32_t>(LAN_DHCP)) {
        NETMGR_EXT_LOG_E("Invalid IPSetMode in parcel: %{public}d", mode);
        return false;
    }
    info.mode_ = static_cast<IPSetMode>(mode);
    return true;
}

bool EthernetIfaceConfig::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteString(iface_) ||
        !ipv4Info_.Marshalling(parcel) ||
        !ipv6Info_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("EthernetIfaceConfig marshalling failed");
        return false;
    }
    return true;
}

EthernetIfaceConfig *EthernetIfaceConfig::Unmarshalling(Parcel &parcel)
{
    std::unique_ptr<EthernetIfaceConfig> ptr = std::make_unique<EthernetIfaceConfig>();
    if (ptr == nullptr) {
        return nullptr;
    }
    if (!parcel.ReadString(ptr->iface_) ||
        !IpInfo::Unmarshalling(parcel, ptr->ipv4Info_) ||
        !IpInfo::Unmarshalling(parcel, ptr->ipv6Info_)) {
        return nullptr;
    }
    return ptr.release();
}
} // namespace NetManagerStandard
} // namespace OHOS
