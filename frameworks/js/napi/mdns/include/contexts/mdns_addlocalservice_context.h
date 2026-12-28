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

#ifndef NETMANAGER_EXT_ADDLOCALSERVICE_CONTEXT_H
#define NETMANAGER_EXT_ADDLOCALSERVICE_CONTEXT_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

#include "mdns_base_context.h"
#include "mdns_callback_observer.h"
#include "mdns_service_info.h"

namespace OHOS {
namespace NetManagerStandard {

class MDnsAddLocalServiceContext final : public MDnsBaseContext {
public:
    DISALLOW_COPY_AND_MOVE(MDnsAddLocalServiceContext);
    MDnsAddLocalServiceContext() = delete;
    explicit MDnsAddLocalServiceContext(napi_env env, std::shared_ptr<EventManager>& manager);

    void ParseParams(napi_value *params, size_t paramsCount);
    sptr<IRegistrationCallback> GetObserver() const;
    void EraseRegisterCallback();
    static void EraseRegisterCallback(const std::string &key, const sptr<IRegistrationCallback> &observer);
    static void CancelRemoveRegisterCallback(const std::string &key, const sptr<IRegistrationCallback> &observer);
    static const void *GetObserverIdentity(const sptr<IRegistrationCallback> &observer);
    static std::string MakeObserverKey(const std::string &bundleName, const std::string &name,
        const std::string &type);

    static std::map<std::string, sptr<IRegistrationCallback>> registerCallbackMap_;
    static std::map<std::string, const void *> removingCallbackKeys_;
    /* single mutex protecting registerCallbackMap_/removingCallbackKeys_ shared by add/remove paths */
    static std::mutex registerCallbackMutex_;

private:
    bool CheckParamsType(napi_value *params, size_t paramsCount);
    sptr<IRegistrationCallback> regObserver_ = nullptr;
    std::string registerKey_;
    bool createdObserver_ = false;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NETMANAGER_EXT_ADDLOCALSERVICE_CONTEXT_H */
