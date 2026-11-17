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

/**
 * @file nettrafficfilter_redirect_manager_tproxy.h
 * @brief TPROXY 内部辅助函数声明（ext SA 8300 侧）
 *
 * 实现在 nettrafficfilter_redirect_manager_tproxy.cpp，供
 * nettrafficfilter_redirect_manager.cpp 与 tproxy.cpp 共用。
 * 统一在此声明，避免各 .cpp 内手工 extern 导致签名不一致无法在编译期发现。
 */

#ifndef NETFIREWALL_MANAGER_NETTRAFFICFILTER_REDIRECT_MANAGER_TPROXY_H
#define NETFIREWALL_MANAGER_NETTRAFFICFILTER_REDIRECT_MANAGER_TPROXY_H

#include <cstdint>
#include <string>
#include <vector>

#include "net_trafficfilter_type.h"

namespace OHOS {
namespace NetManagerStandard {

/* 内部枚举族与内核 AF_* 族互转。 */
int32_t ToKernelFamily(TrafficFilterIPFamily family);
TrafficFilterIPFamily ToInternalFamily(int32_t kernelFamily);

/* UDP 双链暂停/恢复：_PRE/_OUT 链头插/删一条 -j RETURN 标记。 */
void BuildTproxyPauseReturnCommands(const std::string &chainBase, bool insert,
    std::vector<std::string> &outCmds);

/* 规则集合中是否包含 UDP 规则。 */
bool HasUdpRuleInRules(const std::vector<TrafficFilterRedirectRule>& rules);

} // namespace NetManagerStandard
} // namespace OHOS

#endif // NETFIREWALL_MANAGER_NETTRAFFICFILTER_REDIRECT_MANAGER_TPROXY_H
