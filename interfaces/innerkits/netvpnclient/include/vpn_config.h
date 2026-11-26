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

#ifndef NET_VPN_CONFIG_H
#define NET_VPN_CONFIG_H

#include <cstdint>
#include <string>
#include <vector>

#include "inet_addr.h"
#include "parcel.h"
#include "route.h"

namespace OHOS {
namespace NetManagerStandard {
enum VpnConfigUpdateField : uint32_t {
    VPN_CONFIG_UPDATE_ROUTES = 1U << 0,
    VPN_CONFIG_UPDATE_DNS_ADDRESSES = 1U << 1,
    VPN_CONFIG_UPDATE_SEARCH_DOMAINS = 1U << 2,
    VPN_CONFIG_UPDATE_MTU = 1U << 3,
    VPN_CONFIG_UPDATE_ACCEPT_IPV4 = 1U << 4,
    VPN_CONFIG_UPDATE_ACCEPT_IPV6 = 1U << 5,
    VPN_CONFIG_UPDATE_IS_INTERNAL = 1U << 6,
    VPN_CONFIG_UPDATE_IS_BLOCKING = 1U << 7,
    VPN_CONFIG_UPDATE_LOCAL_NETWORK_ROUTED = 1U << 8,
    VPN_CONFIG_UPDATE_TRUSTED_APPLICATIONS = 1U << 9,
    VPN_CONFIG_UPDATE_BLOCKED_APPLICATIONS = 1U << 10,
    VPN_CONFIG_UPDATE_ALL = (1U << 11) - 1,
};

struct VpnConfig : public Parcelable {
    std::string vpnId_;
    std::vector<INetAddr> addresses_;
    std::vector<Route> routes_;
    int32_t mtu_ = 0;
    bool isAcceptIPv4_ = true;
    bool isAcceptIPv6_ = false;
    bool isLegacy_ = false;
    bool isMetered_ = false;
    bool isBlocking_ = false;
    bool isLocalNetworkRouted_ = false;
    std::vector<std::string> dnsAddresses_;
    std::vector<std::string> searchDomains_;
    std::vector<std::string> acceptedApplications_;
    std::vector<std::string> refusedApplications_;

    bool Marshalling(Parcel &parcel) const override;
    bool MarshallingAddrRoute(Parcel &parcel) const;
    bool MarshallingVectorString(Parcel &parcel, const std::vector<std::string> &vec, uint32_t maxSize) const;

    static VpnConfig* Unmarshalling(Parcel &parcel);
    static bool UnmarshallingVpnConfig(Parcel &parcel, VpnConfig* config);
    static bool UnmarshallingAddrRoute(Parcel &parcel, VpnConfig* config);
    static bool UnmarshallingVectorString(Parcel &parcel, std::vector<std::string> &vec, uint32_t maxSize);
};

void MergeVpnConfigForUpdate(VpnConfig &target, const VpnConfig &update, uint32_t updateMask);
} // namespace NetManagerStandard
} // namespace OHOS
#endif // NET_VPN_CONFIG_H
