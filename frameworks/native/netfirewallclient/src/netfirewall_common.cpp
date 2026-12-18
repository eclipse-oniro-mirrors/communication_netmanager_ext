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

#include <cctype>
#include <cmath>
#include <sstream>

#include "net_manager_constants.h"
#include "netmgr_ext_log_wrapper.h"
#include "refbase.h"
#include "netfirewall_common.h"

namespace OHOS {
namespace NetManagerStandard {
// Firewall policy
bool NetFirewallPolicy::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteBool(isOpen)) {
        return false;
    }
    if (!parcel.WriteInt32(static_cast<int32_t>(inAction))) {
        return false;
    }
    if (!parcel.WriteInt32(static_cast<int32_t>(outAction))) {
        return false;
    }
    return true;
}

sptr<NetFirewallPolicy> NetFirewallPolicy::Unmarshalling(Parcel &parcel)
{
    sptr<NetFirewallPolicy> ptr = new (std::nothrow) NetFirewallPolicy();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("NetFirewallPolicy ptr is null");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->isOpen)) {
        return nullptr;
    }
    int32_t inAction = 0;
    if (!parcel.ReadInt32(inAction)) {
        return nullptr;
    }
    int32_t outAction = 0;
    if (!parcel.ReadInt32(outAction)) {
        return nullptr;
    }
    if (inAction < static_cast<int32_t>(FirewallRuleAction::RULE_ALLOW) ||
        inAction > static_cast<int32_t>(FirewallRuleAction::RULE_DENY)) {
        NETMGR_EXT_LOG_E("inAction cross the border");
        return nullptr;
    }
    if (outAction < static_cast<int32_t>(FirewallRuleAction::RULE_ALLOW) ||
        outAction > static_cast<int32_t>(FirewallRuleAction::RULE_DENY)) {
        NETMGR_EXT_LOG_E("outAction cross the border");
        return nullptr;
    }
    ptr->inAction = static_cast<FirewallRuleAction>(inAction);
    ptr->outAction = static_cast<FirewallRuleAction>(outAction);
    return ptr;
}

// Pagination query input
std::string RequestParam::ToString() const
{
    std::stringstream ss;
    ss << "RequestParam:{" << NET_FIREWALL_PAGE << EQUAL << this->page << COMMA << NET_FIREWALL_PAGE_SIZE << EQUAL <<
        this->pageSize << COMMA << NET_FIREWALL_ORDER_FIELD << EQUAL << static_cast<int32_t>(this->orderField) <<
        COMMA << NET_FIREWALL_ORDER_TYPE << EQUAL << static_cast<int32_t>(this->orderType) << "}";
    return ss.str();
}

bool RequestParam::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(page)) {
        return false;
    }
    if (!parcel.WriteInt32(pageSize)) {
        return false;
    }
    if (!parcel.WriteInt32(static_cast<int32_t>(orderField))) {
        return false;
    }
    if (!parcel.WriteInt32(static_cast<int32_t>(orderType))) {
        return false;
    }
    return true;
}

sptr<RequestParam> RequestParam::Unmarshalling(Parcel &parcel)
{
    sptr<RequestParam> ptr = new (std::nothrow) RequestParam();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("RequestParam ptr is null");
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->page)) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->pageSize)) {
        return nullptr;
    }
    int32_t orderField = 0;
    if (!parcel.ReadInt32(orderField)) {
        return nullptr;
    }
    ptr->orderField = static_cast<NetFirewallOrderField>(orderField);
    int32_t orderType = 0;
    if (!parcel.ReadInt32(orderType)) {
        return nullptr;
    }
    ptr->orderType = static_cast<NetFirewallOrderType>(orderType);
    return ptr;
}

// The content of the rules page
bool FirewallRulePage::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(page)) {
        return false;
    }
    if (!parcel.WriteInt32(pageSize)) {
        return false;
    }
    if (!parcel.WriteInt32(totalPage)) {
        return false;
    }
    uint32_t size = data.size();
    if (size > MAX_PAGE_SIZE) {
        return false;
    }
    if (!parcel.WriteUint32(size)) {
        return false;
    }
    for (auto value : data) {
        if (!value.Marshalling(parcel)) {
            NETMGR_EXT_LOG_E("FirewallRulePage write Marshalling to parcel failed");
            return false;
        }
    }
    return true;
}

sptr<FirewallRulePage> FirewallRulePage::Unmarshalling(Parcel &parcel)
{
    sptr<FirewallRulePage> ptr = new (std::nothrow) FirewallRulePage();
    if (ptr == nullptr) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->page)) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->pageSize)) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->totalPage)) {
        return nullptr;
    }
    uint32_t size = 0;
    if (!parcel.ReadUint32(size)) {
        return nullptr;
    }
    if (size > MAX_PAGE_SIZE) {
        NETMGR_EXT_LOG_E("InterceptRecordPage read list size is too large");
        return nullptr;
    }
    for (uint32_t i = 0; i < size; i++) {
        auto value = NetFirewallRule::Unmarshalling(parcel);
        if (value == nullptr) {
            NETMGR_EXT_LOG_E("FirewallRulePage read Unmarshalling to parcel failed");
            return nullptr;
        }
        ptr->data.push_back(*value);
    }
    return ptr;
}

// Intercept record pagination content
bool InterceptRecordPage::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(page)) {
        return false;
    }
    if (!parcel.WriteInt32(pageSize)) {
        return false;
    }
    if (!parcel.WriteInt32(totalPage)) {
        return false;
    }
    uint32_t size = data.size();
    if (size > MAX_PAGE_SIZE) {
        return false;
    }
    if (!parcel.WriteUint32(size)) {
        return false;
    }
    for (auto value : data) {
        if (!value.Marshalling(parcel)) {
            NETMGR_EXT_LOG_E("InterceptRecordPage write Marshalling to parcel failed");
            return false;
        }
    }
    return true;
}

sptr<InterceptRecordPage> InterceptRecordPage::Unmarshalling(Parcel &parcel)
{
    sptr<InterceptRecordPage> ptr = new (std::nothrow) InterceptRecordPage();
    if (ptr == nullptr) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->page)) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->pageSize)) {
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->totalPage)) {
        return nullptr;
    }
    uint32_t size = 0;
    if (!parcel.ReadUint32(size)) {
        return nullptr;
    }
    if (size > MAX_PAGE_SIZE) {
        NETMGR_EXT_LOG_E("InterceptRecordPage read list size is too large");
        return nullptr;
    }
    for (uint32_t i = 0; i < size; i++) {
        auto value = InterceptRecord::Unmarshalling(parcel);
        if (value == nullptr) {
            NETMGR_EXT_LOG_E("InterceptRecordPage read Unmarshalling to parcel failed");
            return nullptr;
        }
        ptr->data.push_back(*value);
    }
    return ptr;
}

// Traffic redirect related structures
bool TrafficFilterIPAddress::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(family_)) {
        NETMGR_EXT_LOG_E("Write family failed");
        return false;
    }
    for (int i = 0; i < NETTRAFFICFILTER_IP_ADDRLEN; i++) {
        if (!parcel.WriteUint8(addr_[i])) {
            NETMGR_EXT_LOG_E("Write addr byte failed at index %{public}d", i);
            return false;
        }
    }
    return true;
}

sptr<TrafficFilterIPAddress> TrafficFilterIPAddress::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterIPAddress> ptr = new (std::nothrow) TrafficFilterIPAddress();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterIPAddress failed");
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->family_)) {
        NETMGR_EXT_LOG_E("Read family failed");
        return nullptr;
    }
    for (int i = 0; i < NETTRAFFICFILTER_IP_ADDRLEN; i++) {
        if (!parcel.ReadUint8(ptr->addr_[i])) {
            NETMGR_EXT_LOG_E("Read addr byte failed at index %{public}d", i);
            return nullptr;
        }
    }
    return ptr;
}

bool TrafficFilterIPCidr::Marshalling(Parcel &parcel) const
{
    if (!base_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write base IP failed");
        return false;
    }
    if (!parcel.WriteUint8(prefixLen_)) {
        NETMGR_EXT_LOG_E("Write prefixLen failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterIPCidr> TrafficFilterIPCidr::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterIPCidr> ptr = new (std::nothrow) TrafficFilterIPCidr();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterIPCidr failed");
        return nullptr;
    }
    sptr<TrafficFilterIPAddress> base = TrafficFilterIPAddress::Unmarshalling(parcel);
    if (base == nullptr) {
        return nullptr;
    }
    ptr->base_ = *base;
    if (!parcel.ReadUint8(ptr->prefixLen_)) {
        NETMGR_EXT_LOG_E("Read prefixLen failed");
        return nullptr;
    }
    if (ptr->base_.family_ == static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4) &&
        ptr->prefixLen_ > IPV4_MASK_MAX) {
        NETMGR_EXT_LOG_E("Read invalid IPv4 prefixLen");
        return nullptr;
    }
    if (ptr->base_.family_ == static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V6) &&
        ptr->prefixLen_ > IPV6_MASK_MAX) {
        NETMGR_EXT_LOG_E("Read invalid IPv6 prefixLen");
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterIPRange::Marshalling(Parcel &parcel) const
{
    if (!start_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write start IP failed");
        return false;
    }
    if (!end_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write end IP failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterIPRange> TrafficFilterIPRange::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterIPRange> ptr = new (std::nothrow) TrafficFilterIPRange();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterIPRange failed");
        return nullptr;
    }
    sptr<TrafficFilterIPAddress> start = TrafficFilterIPAddress::Unmarshalling(parcel);
    if (start == nullptr) {
        return nullptr;
    }
    ptr->start_ = *start;
    sptr<TrafficFilterIPAddress> end = TrafficFilterIPAddress::Unmarshalling(parcel);
    if (end == nullptr) {
        return nullptr;
    }
    ptr->end_ = *end;
    return ptr;
}

bool TrafficFilterIPMulti::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint32(ipCount_)) {
        NETMGR_EXT_LOG_E("Write ipCount failed");
        return false;
    }
    for (uint32_t i = 0; i < ipCount_; i++) {
        if (!ips_[i].Marshalling(parcel)) {
            NETMGR_EXT_LOG_E("Write IP at index %{public}u failed", i);
            return false;
        }
    }
    return true;
}

sptr<TrafficFilterIPMulti> TrafficFilterIPMulti::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterIPMulti> ptr = new (std::nothrow) TrafficFilterIPMulti();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterIPMulti failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->ipCount_)) {
        NETMGR_EXT_LOG_E("Read ipCount failed");
        return nullptr;
    }
    if (ptr->ipCount_ > NETTRAFFICFILTER_MAX_MULTI_IP_COUNT) {
        NETMGR_EXT_LOG_E("ipCount %{public}u exceeds MAX_MULTI_IP_COUNT", ptr->ipCount_);
        return nullptr;
    }
    for (uint32_t i = 0; i < ptr->ipCount_; i++) {
        sptr<TrafficFilterIPAddress> ip = TrafficFilterIPAddress::Unmarshalling(parcel);
        if (ip == nullptr) {
            return nullptr;
        }
        ptr->ips_[i] = *ip;
    }
    return ptr;
}

bool TrafficFilterIPMatch::Marshalling(Parcel &parcel) const
{
    if (!IsValidType()) {
        NETMGR_EXT_LOG_E("Write type failed: %{public}s", GetErrorInfo().c_str());
        return false;
    }
    if (!parcel.WriteInt32(type_)) {
        NETMGR_EXT_LOG_E("Write type failed");
        return false;
    }
    if (!parcel.WriteBool(invert_)) {
        NETMGR_EXT_LOG_E("Write invert failed");
        return false;
    }
    switch (type_) {
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY):
            break;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE):
            if (!single_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write single IP failed");
                return false;
            }
            break;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_CIDR):
            if (!cidr_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write CIDR failed");
                return false;
            }
            break;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_RANGE):
            if (!range_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write IP range failed");
                return false;
            }
            break;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI):
            if (!multi_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write IP multi failed");
                return false;
            }
            break;
        default:
            NETMGR_EXT_LOG_E("Invalid IP match type: %{public}d", type_);
            return false;
    }
    return true;
}

bool TrafficFilterIPMatch::UnmarshallingByType(Parcel &parcel)
{
    switch (type_) {
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY):
            return true;
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE): {
            sptr<TrafficFilterIPAddress> single = TrafficFilterIPAddress::Unmarshalling(parcel);
            if (single == nullptr) {
                NETMGR_EXT_LOG_E("Read single IP failed");
                return false;
            }
            single_ = *single;
            return true;
        }
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_CIDR): {
            sptr<TrafficFilterIPCidr> cidr = TrafficFilterIPCidr::Unmarshalling(parcel);
            if (cidr == nullptr) {
                NETMGR_EXT_LOG_E("Read CIDR failed");
                return false;
            }
            cidr_ = *cidr;
            return true;
        }
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_RANGE): {
            sptr<TrafficFilterIPRange> range = TrafficFilterIPRange::Unmarshalling(parcel);
            if (range == nullptr) {
                NETMGR_EXT_LOG_E("Read IP range failed");
                return false;
            }
            range_ = *range;
            return true;
        }
        case static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_MULTI): {
            sptr<TrafficFilterIPMulti> multi = TrafficFilterIPMulti::Unmarshalling(parcel);
            if (multi == nullptr) {
                NETMGR_EXT_LOG_E("Read IP multi failed");
                return false;
            }
            multi_ = *multi;
            return true;
        }
        default:
            NETMGR_EXT_LOG_E("Invalid IP match type: %{public}d", type_);
            return false;
    }
}

sptr<TrafficFilterIPMatch> TrafficFilterIPMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterIPMatch> ptr = new (std::nothrow) TrafficFilterIPMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterIPMatch failed");
        return nullptr;
    }

    if (!parcel.ReadInt32(ptr->type_)) {
        NETMGR_EXT_LOG_E("Read type failed");
        return nullptr;
    }

    if (!ptr->IsValidType()) {
        NETMGR_EXT_LOG_E("Read invalid type: %{public}d", ptr->type_);
        return nullptr;
    }

    if (!parcel.ReadBool(ptr->invert_)) {
        NETMGR_EXT_LOG_E("Read invert failed");
        return nullptr;
    }

    if (!ptr->UnmarshallingByType(parcel)) {
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterPortRange::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint16(startPort_)) {
        NETMGR_EXT_LOG_E("Write startPort failed");
        return false;
    }
    if (!parcel.WriteUint16(endPort_)) {
        NETMGR_EXT_LOG_E("Write endPort failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterPortRange> TrafficFilterPortRange::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterPortRange> ptr = new (std::nothrow) TrafficFilterPortRange();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterPortRange failed");
        return nullptr;
    }
    if (!parcel.ReadUint16(ptr->startPort_)) {
        NETMGR_EXT_LOG_E("Read startPort failed");
        return nullptr;
    }
    if (!parcel.ReadUint16(ptr->endPort_)) {
        NETMGR_EXT_LOG_E("Read endPort failed");
        return nullptr;
    }
    if (ptr->startPort_ > ptr->endPort_) {
        NETMGR_EXT_LOG_E("endPort less than startPort");
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterPortMulti::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint32(portCount_)) {
        NETMGR_EXT_LOG_E("Write portCount failed");
        return false;
    }
    for (uint32_t i = 0; i < portCount_; i++) {
        if (!parcel.WriteUint16(ports_[i])) {
            NETMGR_EXT_LOG_E("Write port at index %{public}u failed", i);
            return false;
        }
    }
    return true;
}

sptr<TrafficFilterPortMulti> TrafficFilterPortMulti::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterPortMulti> ptr = new (std::nothrow) TrafficFilterPortMulti();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterPortMulti failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->portCount_)) {
        NETMGR_EXT_LOG_E("Read portCount failed");
        return nullptr;
    }
    if (ptr->portCount_ > NETTRAFFICFILTER_MAX_MULTI_PORT_COUNT) {
        NETMGR_EXT_LOG_E("portCount %{public}u exceeds MAX_MULTI_PORT_COUNT", ptr->portCount_);
        return nullptr;
    }
    for (uint32_t i = 0; i < ptr->portCount_; i++) {
        if (!parcel.ReadUint16(ptr->ports_[i])) {
            NETMGR_EXT_LOG_E("Read port at index %{public}u failed", i);
            return nullptr;
        }
    }
    return ptr;
}

bool TrafficFilterPortMatch::Marshalling(Parcel &parcel) const
{
    if (!IsValidType()) {
        NETMGR_EXT_LOG_E("Write type failed: %{public}s", GetErrorInfo().c_str());
        return false;
    }
    if (!parcel.WriteInt32(type_)) {
        NETMGR_EXT_LOG_E("Write type failed");
        return false;
    }
    if (!parcel.WriteBool(invert_)) {
        NETMGR_EXT_LOG_E("Write invert failed");
        return false;
    }
    switch (type_) {
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY):
            break;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE):
            if (!parcel.WriteUint16(single_)) {
                NETMGR_EXT_LOG_E("Write single port failed");
                return false;
            }
            break;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_RANGE):
            if (!range_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write port range failed");
                return false;
            }
            break;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_MULTI):
            if (!multi_.Marshalling(parcel)) {
                NETMGR_EXT_LOG_E("Write port multi failed");
                return false;
            }
            break;
        default:
            NETMGR_EXT_LOG_E("Invalid port match type: %{public}d", type_);
            return false;
    }
    return true;
}

bool TrafficFilterPortMatch::UnmarshallingByType(Parcel &parcel)
{
    switch (type_) {
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY):
            return true;
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE): {
            if (!parcel.ReadUint16(single_)) {
                NETMGR_EXT_LOG_E("Read single port failed");
                return false;
            }
            return true;
        }
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_RANGE): {
            sptr<TrafficFilterPortRange> range = TrafficFilterPortRange::Unmarshalling(parcel);
            if (range == nullptr) {
                NETMGR_EXT_LOG_E("Read port range failed");
                return false;
            }
            range_ = *range;
            return true;
        }
        case static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_MULTI): {
            sptr<TrafficFilterPortMulti> multi = TrafficFilterPortMulti::Unmarshalling(parcel);
            if (multi == nullptr) {
                NETMGR_EXT_LOG_E("Read port multi failed");
                return false;
            }
            multi_ = *multi;
            return true;
        }
        default:
            NETMGR_EXT_LOG_E("Invalid port match type: %{public}d", type_);
            return false;
    }
}

sptr<TrafficFilterPortMatch> TrafficFilterPortMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterPortMatch> ptr = new (std::nothrow) TrafficFilterPortMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterPortMatch failed");
        return nullptr;
    }
    if (!parcel.ReadInt32(ptr->type_)) {
        NETMGR_EXT_LOG_E("Read type failed");
        return nullptr;
    }

    if (!ptr->IsValidType()) {
        NETMGR_EXT_LOG_E("Read invalid type: %{public}d", ptr->type_);
        return nullptr;
    }

    if (!parcel.ReadBool(ptr->invert_)) {
        NETMGR_EXT_LOG_E("Read invert failed");
        return nullptr;
    }

    if (!ptr->UnmarshallingByType(parcel)) {
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterInterfaceMatch::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteBool(enabled_)) {
        NETMGR_EXT_LOG_E("Write enabled failed");
        return false;
    }
    if (!parcel.WriteBool(invert_)) {
        NETMGR_EXT_LOG_E("Write invert failed");
        return false;
    }
    if (!parcel.WriteBool(isPrefix_)) {
        NETMGR_EXT_LOG_E("Write isPrefix failed");
        return false;
    }
    if (!parcel.WriteString(ifName_)) {
        NETMGR_EXT_LOG_E("Write ifName failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterInterfaceMatch> TrafficFilterInterfaceMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterInterfaceMatch> ptr = new (std::nothrow) TrafficFilterInterfaceMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterInterfaceMatch failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->enabled_)) {
        NETMGR_EXT_LOG_E("Read enabled failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->invert_)) {
        NETMGR_EXT_LOG_E("Read invert failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->isPrefix_)) {
        NETMGR_EXT_LOG_E("Read isPrefix failed");
        return nullptr;
    }
    if (!parcel.ReadString(ptr->ifName_)) {
        NETMGR_EXT_LOG_E("Read ifName failed");
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterRedirectRule::MarshallingUidAndProxyFields(Parcel &parcel) const
{
    if (!parcel.WriteUint32(uidStart_)) {
        NETMGR_EXT_LOG_E("Write uidStart failed");
        return false;
    }
    if (!parcel.WriteUint32(uidEnd_)) {
        NETMGR_EXT_LOG_E("Write uidEnd failed");
        return false;
    }
    if (!proxyIp_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write proxyIp failed");
        return false;
    }
    if (!parcel.WriteUint16(proxyPort_)) {
        NETMGR_EXT_LOG_E("Write proxyPort failed");
        return false;
    }
    for (size_t i = 0; i < sizeof(srcMac_); ++i) {
        if (!parcel.WriteUint8(srcMac_[i])) {
            NETMGR_EXT_LOG_E("Write srcMac failed");
            return false;
        }
    }
    if (!parcel.WriteBool(srcMacEnabled_)) {
        NETMGR_EXT_LOG_E("Write srcMacEnabled failed");
        return false;
    }
    if (!parcel.WriteUint16(tproxyLocalPort_)) {
        NETMGR_EXT_LOG_E("Write tproxyLocalPort failed");
        return false;
    }
    if (!parcel.WriteUint32(tproxyMark_)) {
        NETMGR_EXT_LOG_E("Write tproxyMark failed");
        return false;
    }
    if (!parcel.WriteUint32(tproxyTableId_)) {
        NETMGR_EXT_LOG_E("Write tproxyTableId failed");
        return false;
    }
    return true;
}

bool TrafficFilterRedirectRule::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint32(priority_)) {
        NETMGR_EXT_LOG_E("Write priority failed");
        return false;
    }
    if (!parcel.WriteInt32(hookPoint_)) {
        NETMGR_EXT_LOG_E("Write hookPoint failed");
        return false;
    }
    if (!parcel.WriteUint8(protocol_)) {
        NETMGR_EXT_LOG_E("Write protocol failed");
        return false;
    }
    if (!srcIp_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write srcIp failed");
        return false;
    }
    if (!srcPort_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write srcPort failed");
        return false;
    }
    if (!dstIp_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write dstIp failed");
        return false;
    }
    if (!dstPort_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write dstPort failed");
        return false;
    }
    if (!inInterface_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write inInterface failed");
        return false;
    }
    if (!outInterface_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("Write outInterface failed");
        return false;
    }

    if (!MarshallingUidAndProxyFields(parcel)) {
        return false;
    }
    return true;
}

bool TrafficFilterRedirectRule::UnmarshalMatchAndInterfaceFields(Parcel &parcel)
{
    sptr<TrafficFilterIPMatch> srcIp = TrafficFilterIPMatch::Unmarshalling(parcel);
    if (srcIp == nullptr) {
        NETMGR_EXT_LOG_E("Read srcIp failed");
        return false;
    }
    srcIp_ = *srcIp;

    sptr<TrafficFilterPortMatch> srcPort = TrafficFilterPortMatch::Unmarshalling(parcel);
    if (srcPort == nullptr) {
        NETMGR_EXT_LOG_E("Read srcPort failed");
        return false;
    }
    srcPort_ = *srcPort;

    sptr<TrafficFilterIPMatch> dstIp = TrafficFilterIPMatch::Unmarshalling(parcel);
    if (dstIp == nullptr) {
        NETMGR_EXT_LOG_E("Read dstIp failed");
        return false;
    }
    dstIp_ = *dstIp;

    sptr<TrafficFilterPortMatch> dstPort = TrafficFilterPortMatch::Unmarshalling(parcel);
    if (dstPort == nullptr) {
        NETMGR_EXT_LOG_E("Read dstPort failed");
        return false;
    }
    dstPort_ = *dstPort;

    sptr<TrafficFilterInterfaceMatch> inInterface = TrafficFilterInterfaceMatch::Unmarshalling(parcel);
    if (inInterface == nullptr) {
        NETMGR_EXT_LOG_E("Read inInterface failed");
        return false;
    }
    inInterface_ = *inInterface;

    sptr<TrafficFilterInterfaceMatch> outInterface = TrafficFilterInterfaceMatch::Unmarshalling(parcel);
    if (outInterface == nullptr) {
        NETMGR_EXT_LOG_E("Read outInterface failed");
        return false;
    }
    outInterface_ = *outInterface;

    return true;
}

sptr<TrafficFilterRedirectRule> TrafficFilterRedirectRule::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterRedirectRule> ptr = new (std::nothrow) TrafficFilterRedirectRule();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterRedirectRule failed");
        return nullptr;
    }

    if (!parcel.ReadUint32(ptr->priority_)) {
        NETMGR_EXT_LOG_E("Read priority failed");
        return nullptr;
    }

    if (!parcel.ReadInt32(ptr->hookPoint_)) {
        NETMGR_EXT_LOG_E("Read hookPoint failed");
        return nullptr;
    }
    if (ptr->hookPoint_ < static_cast<int32_t>(TrafficFilterHookPoint::HOOK_INPUT) ||
        ptr->hookPoint_ > static_cast<int32_t>(TrafficFilterHookPoint::HOOK_POSTROUTING)) {
        return nullptr;
    }

    if (!parcel.ReadUint8(ptr->protocol_)) {
        NETMGR_EXT_LOG_E("Read protocol failed");
        return nullptr;
    }

    if (!ptr->UnmarshalMatchAndInterfaceFields(parcel)) {
        return nullptr;
    }

    if (!ptr->UnmarshalUidAndProxyFields(parcel)) {
        return nullptr;
    }

    if (!ptr->UnmarshalSrcMacFields(parcel)) {
        return nullptr;
    }
    if (!ptr->UnmarshalTproxyFields(parcel)) {
        return nullptr;
    }

    return ptr;
}

bool TrafficFilterRedirectRule::UnmarshalUidAndProxyFields(Parcel &parcel)
{
    if (!parcel.ReadUint32(uidStart_)) {
        NETMGR_EXT_LOG_E("Read uidStart failed");
        return false;
    }
    if (!parcel.ReadUint32(uidEnd_)) {
        NETMGR_EXT_LOG_E("Read uidEnd failed");
        return false;
    }
    sptr<TrafficFilterIPAddress> proxyIp = TrafficFilterIPAddress::Unmarshalling(parcel);
    if (proxyIp == nullptr) {
        NETMGR_EXT_LOG_E("Read proxyIp failed");
        return false;
    }
    proxyIp_ = *proxyIp;
    if (!parcel.ReadUint16(proxyPort_)) {
        NETMGR_EXT_LOG_E("Read proxyPort failed");
        return false;
    }
    return true;
}

bool TrafficFilterRedirectRule::UnmarshalSrcMacFields(Parcel &parcel)
{
    /* 尾部扩展字段：旧版本报文不含 srcMac，按可读长度兼容 */
    if (parcel.GetReadableBytes() < sizeof(srcMac_) + sizeof(srcMacEnabled_)) {
        return true;
    }
    for (size_t i = 0; i < sizeof(srcMac_); ++i) {
        if (!parcel.ReadUint8(srcMac_[i])) {
            NETMGR_EXT_LOG_E("Read srcMac failed");
            return false;
        }
    }
    if (!parcel.ReadBool(srcMacEnabled_)) {
        NETMGR_EXT_LOG_E("Read srcMacEnabled failed");
        return false;
    }
    return true;
}

bool TrafficFilterRedirectRule::UnmarshalTproxyFields(Parcel &parcel)
{
    /* 尾部 tproxy 扩展字段：旧版本报文不含，按可读长度兼容（0 表示自动分配） */
    if (parcel.GetReadableBytes() <
        sizeof(tproxyLocalPort_) + sizeof(tproxyMark_) + sizeof(tproxyTableId_)) {
        return true;
    }
    if (!parcel.ReadUint16(tproxyLocalPort_)) {
        NETMGR_EXT_LOG_E("Read tproxyLocalPort failed");
        return false;
    }
    if (!parcel.ReadUint32(tproxyMark_)) {
        NETMGR_EXT_LOG_E("Read tproxyMark failed");
        return false;
    }
    if (!parcel.ReadUint32(tproxyTableId_)) {
        NETMGR_EXT_LOG_E("Read tproxyTableId failed");
        return false;
    }
    return true;
}

bool TrafficFilterConfig::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint32(size_)) {
        NETMGR_EXT_LOG_E("Write size failed");
        return false;
    }
    if (!parcel.WriteUint32(packetCopyMode_)) {
        NETMGR_EXT_LOG_E("Write packetCopyMode failed");
        return false;
    }
    if (!parcel.WriteUint32(packetCopyLen_)) {
        NETMGR_EXT_LOG_E("Write packetCopyLen failed");
        return false;
    }
    if (!parcel.WriteUint32(nfqueueMaxlen_)) {
        NETMGR_EXT_LOG_E("Write nfqueueMaxlen failed");
        return false;
    }
    if (!parcel.WriteUint32(nfqueueFlags_)) {
        NETMGR_EXT_LOG_E("Write nfqueueFlags failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterConfig> TrafficFilterConfig::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterConfig> ptr = new (std::nothrow) TrafficFilterConfig();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterConfig failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->size_)) {
        NETMGR_EXT_LOG_E("Read size failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->packetCopyMode_)) {
        NETMGR_EXT_LOG_E("Read packetCopyMode failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->packetCopyLen_)) {
        NETMGR_EXT_LOG_E("Read packetCopyLen failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->nfqueueMaxlen_)) {
        NETMGR_EXT_LOG_E("Read nfqueueMaxlen failed");
        return nullptr;
    }
    if (!parcel.ReadUint32(ptr->nfqueueFlags_)) {
        NETMGR_EXT_LOG_E("Read nfqueueFlags failed");
        return nullptr;
    }
    if (ptr->packetCopyLen_ > NETTRAFFICFILTER_MAX_PACKET_COPY_LEN) {
        NETMGR_EXT_LOG_E("Invalid packetCopyLen %{public}u", ptr->packetCopyLen_);
        return nullptr;
    }
    if (ptr->nfqueueMaxlen_ > NETTRAFFICFILTER_MAX_NFQUEUE_LEN) {
        NETMGR_EXT_LOG_E("Invalid nfqueueMaxlen %{public}u", ptr->nfqueueMaxlen_);
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterMACMatch::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteBool(enable_)) {
        NETMGR_EXT_LOG_E("Write mac enable failed");
        return false;
    }
    if (!parcel.WriteBool(invert_)) {
        NETMGR_EXT_LOG_E("Write mac invert failed");
        return false;
    }
    if (!parcel.WriteString(srcMac_)) {
        NETMGR_EXT_LOG_E("Write mac srcMac failed");
        return false;
    }
    return true;
}

constexpr uint32_t MAC_ADDRESS_STR_LEN = 17;
constexpr uint32_t MAC_GROUP_STRIDE = 3;
constexpr uint32_t MAC_SEPARATOR_OFFSET = 2;

static bool IsValidMacAddress(const std::string &mac)
{
    if (mac.size() != MAC_ADDRESS_STR_LEN) {
        return false;
    }
    for (size_t i = 0; i < mac.size(); ++i) {
        char c = mac[i];
        if (i % MAC_GROUP_STRIDE == MAC_SEPARATOR_OFFSET) {
            if (c != ':') {
                return false;
            }
        } else if (!std::isxdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return true;
}

sptr<TrafficFilterMACMatch> TrafficFilterMACMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterMACMatch> ptr = new (std::nothrow) TrafficFilterMACMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterMACMatch failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->enable_)) {
        NETMGR_EXT_LOG_E("Read mac enable failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->invert_)) {
        NETMGR_EXT_LOG_E("Read mac invert failed");
        return nullptr;
    }
    if (!parcel.ReadString(ptr->srcMac_)) {
        NETMGR_EXT_LOG_E("Read mac srcMac failed");
        return nullptr;
    }
    if (!ptr->srcMac_.empty() && !IsValidMacAddress(ptr->srcMac_)) {
        NETMGR_EXT_LOG_E("Invalid mac address %{public}s", ptr->srcMac_.c_str());
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterTCPFlagsMatch::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteBool(enable_)) {
        NETMGR_EXT_LOG_E("Write tcpflags enable failed");
        return false;
    }
    if (!parcel.WriteUint8(flagMask_)) {
        NETMGR_EXT_LOG_E("Write tcpflags flagMask failed");
        return false;
    }
    if (!parcel.WriteUint8(flagComp_)) {
        NETMGR_EXT_LOG_E("Write tcpflags flagComp failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterTCPFlagsMatch> TrafficFilterTCPFlagsMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterTCPFlagsMatch> ptr = new (std::nothrow) TrafficFilterTCPFlagsMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterTCPFlagsMatch failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->enable_)) {
        NETMGR_EXT_LOG_E("Read tcpflags enable failed");
        return nullptr;
    }
    if (!parcel.ReadUint8(ptr->flagMask_)) {
        NETMGR_EXT_LOG_E("Read tcpflags flagMask failed");
        return nullptr;
    }
    if (!parcel.ReadUint8(ptr->flagComp_)) {
        NETMGR_EXT_LOG_E("Read tcpflags flagComp failed");
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterConntrackMatch::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteBool(enable_)) {
        NETMGR_EXT_LOG_E("Write conntrack enable failed");
        return false;
    }
    if (!parcel.WriteUint8(stateMask_)) {
        NETMGR_EXT_LOG_E("Write conntrack stateMask failed");
        return false;
    }
    return true;
}

sptr<TrafficFilterConntrackMatch> TrafficFilterConntrackMatch::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterConntrackMatch> ptr = new (std::nothrow) TrafficFilterConntrackMatch();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("Create TrafficFilterConntrackMatch failed");
        return nullptr;
    }
    if (!parcel.ReadBool(ptr->enable_)) {
        NETMGR_EXT_LOG_E("Read conntrack enable failed");
        return nullptr;
    }
    if (!parcel.ReadUint8(ptr->stateMask_)) {
        NETMGR_EXT_LOG_E("Read conntrack stateMask failed");
        return nullptr;
    }
    return ptr;
}

bool TrafficFilterPacketRule::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteUint32(priority_)) {
        return false;
    }
    if (!parcel.WriteInt32(hookPoint_)) {
        return false;
    }
    if (!parcel.WriteUint8(protocol_)) {
        return false;
    }
    if (!srcIp_.Marshalling(parcel)) {
        return false;
    }
    if (!srcPort_.Marshalling(parcel)) {
        return false;
    }
    if (!dstIp_.Marshalling(parcel)) {
        return false;
    }
    if (!dstPort_.Marshalling(parcel)) {
        return false;
    }
    if (!inInterface_.Marshalling(parcel)) {
        return false;
    }
    if (!outInterface_.Marshalling(parcel)) {
        return false;
    }
    if (!parcel.WriteUint32(uidStart_)) {
        return false;
    }
    if (!parcel.WriteUint32(uidEnd_)) {
        return false;
    }
    if (!macMatch_.Marshalling(parcel)) {
        return false;
    }
    if (!tcpFlagsMatch_.Marshalling(parcel)) {
        return false;
    }
    if (!conntrackMatch_.Marshalling(parcel)) {
        return false;
    }
    return true;
}

static bool UnmarshalMatchFields(Parcel &parcel, TrafficFilterPacketRule& rule)
{
    sptr<TrafficFilterIPMatch> srcIp = TrafficFilterIPMatch::Unmarshalling(parcel);
    sptr<TrafficFilterPortMatch> srcPort = TrafficFilterPortMatch::Unmarshalling(parcel);
    sptr<TrafficFilterIPMatch> dstIp = TrafficFilterIPMatch::Unmarshalling(parcel);
    sptr<TrafficFilterPortMatch> dstPort = TrafficFilterPortMatch::Unmarshalling(parcel);
    sptr<TrafficFilterInterfaceMatch> inIf = TrafficFilterInterfaceMatch::Unmarshalling(parcel);
    sptr<TrafficFilterInterfaceMatch> outIf = TrafficFilterInterfaceMatch::Unmarshalling(parcel);
    if (!parcel.ReadUint32(rule.uidStart_) || !parcel.ReadUint32(rule.uidEnd_)) {
        NETMGR_EXT_LOG_E("UnmarshalMatchFields: failed to read uidStart or uidEnd");
        return false;
    }
    sptr<TrafficFilterMACMatch> macMatch = TrafficFilterMACMatch::Unmarshalling(parcel);
    sptr<TrafficFilterTCPFlagsMatch> tcpFlags = TrafficFilterTCPFlagsMatch::Unmarshalling(parcel);
    sptr<TrafficFilterConntrackMatch> ctMatch = TrafficFilterConntrackMatch::Unmarshalling(parcel);

    if (srcIp == nullptr || srcPort == nullptr || dstIp == nullptr || dstPort == nullptr ||
        inIf == nullptr || outIf == nullptr || macMatch == nullptr || tcpFlags == nullptr || ctMatch == nullptr) {
        NETMGR_EXT_LOG_E("UnmarshalMatchFields: one or more match objects are null");
        return false;
    }
    rule.srcIp_ = *srcIp;
    rule.srcPort_ = *srcPort;
    rule.dstIp_ = *dstIp;
    rule.dstPort_ = *dstPort;
    rule.inInterface_ = *inIf;
    rule.outInterface_ = *outIf;
    rule.macMatch_ = *macMatch;
    rule.tcpFlagsMatch_ = *tcpFlags;
    rule.conntrackMatch_ = *ctMatch;
    return true;
}

sptr<TrafficFilterPacketRule> TrafficFilterPacketRule::Unmarshalling(Parcel &parcel)
{
    sptr<TrafficFilterPacketRule> ptr = new (std::nothrow) TrafficFilterPacketRule();
    if (ptr == nullptr) {
        return nullptr;
}

    if (!parcel.ReadUint32(ptr->priority_)) {
        return nullptr;
    }

    if (!parcel.ReadInt32(ptr->hookPoint_)) {
        return nullptr;
    }
    if (ptr->hookPoint_ < static_cast<int32_t>(TrafficFilterHookPoint::HOOK_INPUT) ||
        ptr->hookPoint_ > static_cast<int32_t>(TrafficFilterHookPoint::HOOK_POSTROUTING)) {
        return nullptr;
    }

    if (!parcel.ReadUint8(ptr->protocol_)) {
        return nullptr;
    }

    if (!UnmarshalMatchFields(parcel, *ptr)) {
        return nullptr;
    }
    return ptr;
}

int32_t NormalizeWaterMarkErrorCode(int32_t errorCode)
{
    // This common source is also built with the firewall feature off. The base constants are always
    // defined and have the same values as the FIREWALL_* aliases used by the public API contract.
    switch (errorCode) {
        case NETMANAGER_SUCCESS:
        case NETMANAGER_ERR_PERMISSION_DENIED:
        case NETMANAGER_ERR_CAPABILITY_NOT_SUPPORTED:
        case NETMANAGER_ERR_INVALID_PARAMETER:
        case NETMANAGER_ERR_OPERATION_FAILED:
        case NETMANAGER_ERR_INTERNAL:
            return errorCode;
        default:
            // Transport failures such as ERR_DEAD_OBJECT or GET_PROXY_FAIL are not part of the
            // documented API contract. Keep the raw code in the log for fault location.
            NETMGR_EXT_LOG_W("NormalizeWaterMarkErrorCode undocumented errorCode=%{public}d", errorCode);
            return NETMANAGER_ERR_OPERATION_FAILED;
    }
}

bool IsValidWaterMarkValue(double rawValue)
{
    if (!std::isfinite(rawValue) || std::trunc(rawValue) != rawValue) {
        return false;
    }
    return rawValue >= NETWORK_WATER_MARK_MIN && rawValue <= NETWORK_WATER_MARK_DISABLED;
}
} // namespace NetManagerStandard
} // namespace OHOS