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

#ifndef ETHERNET_IFACE_CONFIG_H
#define ETHERNET_IFACE_CONFIG_H

#include <cstdint>
#include <string>
#include <vector>

#include <sys/socket.h>

#include "inet_addr.h"
#include "interface_configuration.h"
#include "parcel.h"

namespace OHOS {
namespace NetManagerStandard {
struct IpInfo : public Parcelable {
    IpInfo()
    {
        dhcpServerIP_.type_ = INetAddr::IpType::IPV4;
        dhcpServerIP_.family_ = INetAddr::IpType::IPV4;
        dhcpServerIP_.port_ = 0;
    }

    IPSetMode mode_ = STATIC;
    std::vector<INetAddr> ipAddrList_;
    std::vector<INetAddr> gatewayList_;
    std::vector<INetAddr> netMaskList_;
    std::vector<INetAddr> dnsServers_;
    INetAddr dhcpServerIP_;
    int32_t leaseDuration_ = 0;

    bool Marshalling(Parcel &parcel) const override;
    static bool Unmarshalling(Parcel &parcel, IpInfo &info);

private:
    static constexpr uint32_t MAX_ADDR_SIZE = 8;
    static constexpr uint32_t MAX_DNS_SIZE = 10;
    static bool WriteNetAddrList(Parcel &parcel, const std::vector<INetAddr> &list, uint32_t maxSize);
    static bool ReadNetAddrList(Parcel &parcel, std::vector<INetAddr> &list, uint32_t maxSize);
    static bool ReadOneNetAddr(Parcel &parcel, INetAddr &addr);
};

struct EthernetIfaceConfig : public Parcelable {
    std::string iface_;
    IpInfo ipv4Info_;
    IpInfo ipv6Info_;

    bool Marshalling(Parcel &parcel) const override;
    static EthernetIfaceConfig *Unmarshalling(Parcel &parcel);
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // ETHERNET_IFACE_CONFIG_H
