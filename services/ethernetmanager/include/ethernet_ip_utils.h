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

#ifndef ETHERNET_IP_UTILS_H
#define ETHERNET_IP_UTILS_H

#include <arpa/inet.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "inet_addr.h"
#include "interface_configuration.h"
#include "netmanager_base_common_utils.h"
#include "static_configuration.h"

namespace OHOS {
namespace NetManagerStandard {
class EthernetIpUtils {
public:
    static constexpr uint8_t DHCP_FAMILY_V4 = 1u << 0;
    static constexpr uint8_t DHCP_FAMILY_V6 = 1u << 1;
    static constexpr uint8_t DHCP_FAMILY_ALL = DHCP_FAMILY_V4 | DHCP_FAMILY_V6;
    static constexpr int32_t IPV4_MAX_PREFIX_LEN = 32;
    static constexpr int32_t IPV6_MAX_PREFIX_LEN = 128;
    static constexpr const char *ANY_IPV4_ADDR = "0.0.0.0";
    static constexpr const char *ANY_IPV6_ADDR = "::";

    struct ModePair {
        IPSetMode v4;
        IPSetMode v6;
    };

    static bool IsValidFamilyMode(IPSetMode mode)
    {
        return mode == STATIC || mode == DHCP || mode == LAN_STATIC || mode == LAN_DHCP;
    }

    static bool IsValidWanMode(IPSetMode mode)
    {
        return mode == STATIC || mode == DHCP;
    }

    static bool IsValidLanMode(IPSetMode mode)
    {
        return mode == LAN_STATIC || mode == LAN_DHCP;
    }

    static ModePair ResolveModePair(IPSetMode v4Mode, int32_t rawV6)
    {
        IPSetMode v4 = v4Mode;
        IPSetMode v6 = v4;
        if (rawV6 != MODE_IPV6_INHERIT && IsValidFamilyMode(static_cast<IPSetMode>(rawV6))) {
            v6 = static_cast<IPSetMode>(rawV6);
        }
        return {v4, v6};
    }

    static ModePair ResolveModePair(const sptr<InterfaceConfiguration> &cfg)
    {
        if (cfg == nullptr) {
            return {STATIC, STATIC};
        }
        return ResolveModePair(cfg->mode_, static_cast<int32_t>(cfg->modeIpv6_));
    }

    static bool ValidateModePair(const ModePair &pair)
    {
        if (!IsValidFamilyMode(pair.v4) || !IsValidFamilyMode(pair.v6)) {
            return false;
        }
        if (IsValidWanMode(pair.v4)) {
            return IsValidWanMode(pair.v6);
        }
        return IsValidLanMode(pair.v6) && pair.v4 == pair.v6;
    }

    static bool ResolveAndValidateModePair(const sptr<InterfaceConfiguration> &cfg, ModePair &pair)
    {
        if (cfg == nullptr || !IsValidFamilyMode(cfg->mode_)) {
            return false;
        }
        int32_t rawV6 = static_cast<int32_t>(cfg->modeIpv6_);
        if (rawV6 != MODE_IPV6_INHERIT && !IsValidFamilyMode(static_cast<IPSetMode>(rawV6))) {
            return false;
        }
        pair = ResolveModePair(cfg);
        return ValidateModePair(pair);
    }

    static bool IsUsableNextHopAddr(const INetAddr &nextHop)
    {
        return !nextHop.address_.empty() && nextHop.address_ != ANY_IPV4_ADDR &&
               nextHop.address_ != ANY_IPV6_ADDR;
    }

    static bool IsFamilyStatic(IPSetMode mode)
    {
        return mode == STATIC || mode == LAN_STATIC;
    }

    static bool IsFamilyDhcp(IPSetMode mode)
    {
        return mode == DHCP || mode == LAN_DHCP;
    }

    static bool HasStaticFamily(const ModePair &pair)
    {
        return IsFamilyStatic(pair.v4) || IsFamilyStatic(pair.v6);
    }

    static uint8_t GetDesiredDhcpMask(const ModePair &pair)
    {
        uint8_t mask = 0;
        if (IsFamilyDhcp(pair.v4)) {
            mask |= DHCP_FAMILY_V4;
        }
        if (IsFamilyDhcp(pair.v6)) {
            mask |= DHCP_FAMILY_V6;
        }
        return mask;
    }

    static IPSetMode GetFamilyMode(const ModePair &pair, int family)
    {
        return family == AF_INET6 ? pair.v6 : pair.v4;
    }

    static bool IsOldEdmBlocked(IPSetMode origin, IPSetMode input)
    {
        return origin == STATIC && (input == DHCP || input == STATIC);
    }

    static bool IsSameFamilyAddress(const std::string &addr, int family, bool allowAnyAddr)
    {
        if (addr == ANY_IPV4_ADDR && family == AF_INET && allowAnyAddr) {
            return true;
        }
        if (addr == ANY_IPV6_ADDR && family == AF_INET6 && allowAnyAddr) {
            return true;
        }
        return CommonUtils::GetAddrFamily(addr) == family && CommonUtils::IsValidAddress(addr);
    }

    static bool AppendAddrByFamily(const std::vector<INetAddr> &src, std::vector<INetAddr> &dst4,
        std::vector<INetAddr> &dst6, bool allowAnyAddr)
    {
        for (const auto &addr : src) {
            if (addr.address_.empty()) {
                continue;
            }
            int family = CommonUtils::GetAddrFamily(addr.address_);
            if (family != AF_INET && family != AF_INET6) {
                return false;
            }
            if (!IsSameFamilyAddress(addr.address_, family, allowAnyAddr)) {
                return false;
            }
            if (family == AF_INET) {
                dst4.push_back(addr);
            } else {
                dst6.push_back(addr);
            }
        }
        return true;
    }

    static bool SplitStaticByFamily(const StaticConfiguration &src, StaticConfiguration &v4,
        StaticConfiguration &v6)
    {
        v4 = StaticConfiguration();
        v6 = StaticConfiguration();
        bool ret = AppendAddrByFamily(src.ipAddrList_, v4.ipAddrList_, v6.ipAddrList_, false) &&
                   AppendAddrByFamily(src.routeList_, v4.routeList_, v6.routeList_, true) &&
                   AppendAddrByFamily(src.gatewayList_, v4.gatewayList_, v6.gatewayList_, true) &&
                   AppendAddrByFamily(src.netMaskList_, v4.netMaskList_, v6.netMaskList_, false) &&
                   AppendAddrByFamily(src.dnsServers_, v4.dnsServers_, v6.dnsServers_, false);
        v4.domain_ = src.domain_;
        v6.domain_ = src.domain_;
        return ret;
    }

    static bool PairMaskByFamily(StaticConfiguration &cfg, int family, bool strict)
    {
        std::vector<INetAddr *> addrs;
        for (auto &addr : cfg.ipAddrList_) {
            if (CommonUtils::GetAddrFamily(addr.address_) == family) {
                addrs.push_back(&addr);
            }
        }
        std::vector<const INetAddr *> masks;
        for (const auto &mask : cfg.netMaskList_) {
            if (CommonUtils::GetAddrFamily(mask.address_) == family) {
                masks.push_back(&mask);
            }
        }
        if (strict && masks.size() != addrs.size()) {
            return false;
        }
        size_t count = std::min(addrs.size(), masks.size());
        for (size_t i = 0; i < count; ++i) {
            const std::string &mask = masks[i]->address_;
            int32_t prefix = (family == AF_INET6) ? CommonUtils::Ipv6PrefixLen(mask) :
                CommonUtils::Ipv4PrefixLen(mask);
            int32_t maxPrefix = (family == AF_INET6) ? IPV6_MAX_PREFIX_LEN : IPV4_MAX_PREFIX_LEN;
            if (prefix < 0 || prefix > maxPrefix) {
                return false;
            }
            addrs[i]->netMask_ = mask;
            addrs[i]->prefixlen_ = static_cast<uint8_t>(prefix);
        }
        return true;
    }

    static StaticConfiguration MergeStaticFamily(const ModePair &pair, const StaticConfiguration &v4,
        const StaticConfiguration &v6)
    {
        StaticConfiguration out;
        if (IsFamilyStatic(pair.v4)) {
            out.ipAddrList_.insert(out.ipAddrList_.end(), v4.ipAddrList_.begin(), v4.ipAddrList_.end());
            out.routeList_.insert(out.routeList_.end(), v4.routeList_.begin(), v4.routeList_.end());
            out.gatewayList_.insert(out.gatewayList_.end(), v4.gatewayList_.begin(), v4.gatewayList_.end());
            out.netMaskList_.insert(out.netMaskList_.end(), v4.netMaskList_.begin(), v4.netMaskList_.end());
            out.dnsServers_.insert(out.dnsServers_.end(), v4.dnsServers_.begin(), v4.dnsServers_.end());
        }
        if (IsFamilyStatic(pair.v6)) {
            out.ipAddrList_.insert(out.ipAddrList_.end(), v6.ipAddrList_.begin(), v6.ipAddrList_.end());
            out.routeList_.insert(out.routeList_.end(), v6.routeList_.begin(), v6.routeList_.end());
            out.gatewayList_.insert(out.gatewayList_.end(), v6.gatewayList_.begin(), v6.gatewayList_.end());
            out.netMaskList_.insert(out.netMaskList_.end(), v6.netMaskList_.begin(), v6.netMaskList_.end());
            out.dnsServers_.insert(out.dnsServers_.end(), v6.dnsServers_.begin(), v6.dnsServers_.end());
        }
        out.domain_ = IsFamilyStatic(pair.v4) ? v4.domain_ : v6.domain_;
        return out;
    }

    static bool NormalizeStaticConfiguration(const StaticConfiguration &src, const ModePair &pair,
        StaticConfiguration &out, bool strictMask = true)
    {
        StaticConfiguration v4;
        StaticConfiguration v6;
        if (!SplitStaticByFamily(src, v4, v6)) {
            return false;
        }
        if (IsFamilyStatic(pair.v4) && !PairMaskByFamily(v4, AF_INET, strictMask)) {
            return false;
        }
        if (IsFamilyStatic(pair.v6) && !PairMaskByFamily(v6, AF_INET6, strictMask)) {
            return false;
        }
        if (pair.v4 == STATIC && pair.v6 == DHCP && v4.ipAddrList_.empty()) {
            return false;
        }
        if (pair.v4 == DHCP && pair.v6 == STATIC && v6.ipAddrList_.empty()) {
            return false;
        }
        out = MergeStaticFamily(pair, v4, v6);
        out.domain_ = src.domain_;
        return true;
    }

    static StaticConfiguration FilterStaticByFamily(const StaticConfiguration &src, int family)
    {
        StaticConfiguration out;
        auto filter = [family](const std::vector<INetAddr> &list, std::vector<INetAddr> &dst) {
            for (const auto &addr : list) {
                if (CommonUtils::GetAddrFamily(addr.address_) == family) {
                    dst.push_back(addr);
                }
            }
        };
        filter(src.ipAddrList_, out.ipAddrList_);
        filter(src.routeList_, out.routeList_);
        filter(src.gatewayList_, out.gatewayList_);
        filter(src.netMaskList_, out.netMaskList_);
        filter(src.dnsServers_, out.dnsServers_);
        out.domain_ = src.domain_;
        return out;
    }

    static void AppendStaticConfiguration(StaticConfiguration &dst, const StaticConfiguration &src)
    {
        dst.ipAddrList_.insert(dst.ipAddrList_.end(), src.ipAddrList_.begin(), src.ipAddrList_.end());
        dst.routeList_.insert(dst.routeList_.end(), src.routeList_.begin(), src.routeList_.end());
        dst.gatewayList_.insert(dst.gatewayList_.end(), src.gatewayList_.begin(), src.gatewayList_.end());
        dst.netMaskList_.insert(dst.netMaskList_.end(), src.netMaskList_.begin(), src.netMaskList_.end());
        dst.dnsServers_.insert(dst.dnsServers_.end(), src.dnsServers_.begin(), src.dnsServers_.end());
    }
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // ETHERNET_IP_UTILS_H
