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

#ifndef VPN_UPDATE_CONTEXT_EXT_H
#define VPN_UPDATE_CONTEXT_EXT_H

#include "setup_context_ext.h"

namespace OHOS {
namespace NetManagerStandard {
class UpdateContext : public SetUpContext {
public:
    UpdateContext() = delete;
    UpdateContext(napi_env env, std::shared_ptr<EventManager> &manager);
    void ParseParams(napi_value *params, size_t paramsCount);

    uint32_t updateMask_ = 0;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // VPN_UPDATE_CONTEXT_EXT_H
