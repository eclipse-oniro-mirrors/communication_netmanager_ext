/*
 * Copyright (C) 2023 Huawei Device Co., Ltd.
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

#ifndef MDNS_MANDGER_H
#define MDNS_MANDGER_H

#include <cstdint>
#include <map>
#include <string>
#include <shared_mutex>
#include <vector>

#include "parcel.h"

#include "imdns_service.h"
#include "mdns_common.h"
#include "mdns_protocol_impl.h"
#include "mdns_service_info.h"

namespace OHOS {
namespace NetManagerStandard {

class MDnsManager {
public:
    static MDnsManager &GetInstance();

    void RestartMDnsProtocolImpl();

    int32_t RegisterService(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb,
        bool notify = true);
    int32_t UnRegisterService(const sptr<IRegistrationCallback> &cb);
    void NotifyRegisterResult(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb,
        int32_t err);

    int32_t StartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb);
    int32_t StopDiscoverService(const sptr<IDiscoveryCallback> &cb);
    // Predicate and precheck of StartDiscoverService (no state mutation).
    int32_t CheckStartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb);
    // Remove a discovery registration without notifying the old callback.
    int32_t EraseDiscoverService(const sptr<IDiscoveryCallback> &cb);
    // Atomically remove a registration and collect lost results; the caller notifies after unlock.
    int32_t StopDiscoverServiceAtomic(const sptr<IDiscoveryCallback> &cb, std::vector<MDnsServiceInfo> &lostInfos);

    int32_t ResolveService(const MDnsServiceInfo &serviceInfo, const sptr<IResolveCallback> &cb);

    void GetDumpMessage(std::string &message);
    bool IsAvailableCallback(const sptr<IDiscoveryCallback> &cb);
    bool IsAvailableCallback(const sptr<IResolveCallback> &cb);
    bool IsSupportIpV6();

private:
    MDnsManager();
    ~MDnsManager() = default;

    struct CompareSmartPointer {
        bool operator()(const sptr<IRemoteBroker> &lhs, const sptr<IRemoteBroker> &rhs) const
        {
            return lhs->AsObject().GetRefPtr() < rhs->AsObject().GetRefPtr();
        }
    };
    void RestartDiscoverService();
    void RestartRegisterService();

    std::shared_ptr<MDnsProtocolImpl> impl_ = std::make_shared<MDnsProtocolImpl>();
    std::map<sptr<IRegistrationCallback>, MDnsServiceInfo, CompareSmartPointer> registerMap_;
    std::map<sptr<IDiscoveryCallback>, std::string, CompareSmartPointer> discoveryMap_;
    std::recursive_mutex registerMutex_;
    std::shared_mutex discoveryMutex_;
};

} // namespace NetManagerStandard
} // namespace OHOS

#endif