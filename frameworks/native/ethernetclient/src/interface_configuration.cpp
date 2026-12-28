/*
 * Copyright (c) 2021-2023 Huawei Device Co., Ltd.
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

#include "interface_configuration.h"

#include "netmgr_ext_log_wrapper.h"
#include "parcel.h"
#include "refbase.h"
#include "static_configuration.h"

namespace OHOS {
namespace NetManagerStandard {
bool InterfaceConfiguration::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(static_cast<int32_t>(mode_))) {
        return false;
    }
    if (!ipStatic_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("write ipStatic_ to parcel failed");
        return false;
    }
    if (!httpProxy_.Marshalling(parcel)) {
        NETMGR_EXT_LOG_E("write httpProxy_ to parcel failed");
        return false;
    }
    if (!parcel.WriteInt32(static_cast<int32_t>(modeIpv6_))) {
        NETMGR_EXT_LOG_E("write modeIpv6_ to parcel failed");
        return false;
    }
    return true;
}

InterfaceConfiguration* InterfaceConfiguration::Unmarshalling(Parcel &parcel)
{
    std::unique_ptr<InterfaceConfiguration> ptr = std::make_unique<InterfaceConfiguration>();
    if (ptr == nullptr) {
        NETMGR_EXT_LOG_E("ptr is null");
        return nullptr;
    }
    int32_t mode = 0;
    if (!parcel.ReadInt32(mode)) {
        return nullptr;
    }
    ptr->mode_ = static_cast<IPSetMode>(mode);
    ptr->ipStatic_ = StaticConfiguration::Unmarshalling(parcel);
    if (!HttpProxy::Unmarshalling(parcel, ptr->httpProxy_)) {
        NETMGR_EXT_LOG_E("Unmarshalling HttpProxy failed.");
        return nullptr;
    }
    if (parcel.GetReadableBytes() >= sizeof(int32_t)) {
        int32_t modeIpv6 = MODE_IPV6_INHERIT;
        if (!parcel.ReadInt32(modeIpv6)) {
            return nullptr;
        }
        if (modeIpv6 < MODE_IPV6_INHERIT || modeIpv6 > static_cast<int32_t>(LAN_DHCP)) {
            modeIpv6 = MODE_IPV6_INHERIT;
        }
        ptr->modeIpv6_ = static_cast<IPSetMode>(modeIpv6);
    }
    return ptr.release();
}
} // namespace NetManagerStandard
} // namespace OHOS