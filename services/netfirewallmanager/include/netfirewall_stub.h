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

#ifndef NET_FIREWALL_STUB_H
#define NET_FIREWALL_STUB_H

#include <map>

#include "i_netfirewall_service.h"
#include "iremote_stub.h"
#include "net_manager_constants.h"
#include "netmanager_ext_log.h"
#include "refbase.h"

namespace OHOS {
namespace NetManagerStandard {
class NetFirewallStub : public IRemoteStub<INetFirewallService> {
    using NetFirewallServiceFunc = int32_t (NetFirewallStub::*)(MessageParcel &, MessageParcel &);
    struct ServicePermissionAndFunc {
        std::string strPermission;
        NetFirewallServiceFunc serviceFunc;
    };

public:
    NetFirewallStub();
    
    ~NetFirewallStub() = default;

    int32_t OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override;

private:
    void InitGlobalFilterFuncMap();

    void InitGlobalChainFuncMap();

    int32_t OnSetNetFirewallPolicy(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetNetFirewallPolicy(MessageParcel &data, MessageParcel &reply);

    int32_t OnAddNetFirewallRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnUpdateNetFirewallRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnDeleteNetFirewallRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetNetFirewallRules(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetNetFirewallRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnCreateNetFirewallChain(MessageParcel &data, MessageParcel &reply);

    int32_t OnDeleteNetFirewallChain(MessageParcel &data, MessageParcel &reply);

    int32_t OnUpdateNetFirewallChain(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetNetFirewallChains(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetNetFirewallChainRules(MessageParcel &data, MessageParcel &reply);

    int32_t OnBeginNetFirewallChainTransaction(MessageParcel &data, MessageParcel &reply);

    int32_t OnAddNetFirewallChainRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnCommitNetFirewallChainTransaction(MessageParcel &data, MessageParcel &reply);

    int32_t OnAbortNetFirewallChainTransaction(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetInterceptRecords(MessageParcel &data, MessageParcel &reply);

    int32_t OnRegisterInterceptRecordsCallback(MessageParcel &data, MessageParcel &reply);

    int32_t OnUnregisterInterceptRecordsCallback(MessageParcel &data, MessageParcel &reply);

    int32_t OnCreateRedirector(MessageParcel &data, MessageParcel &reply);

    int32_t OnDestroyRedirector(MessageParcel &data, MessageParcel &reply);

    int32_t OnAddRedirectRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnClearRedirectRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnGlobalEnableTrafficFilter(MessageParcel &data, MessageParcel &reply);

    int32_t OnGlobalDisableTrafficFilter(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetTrafficFilterGlobalStatus(MessageParcel &data, MessageParcel &reply);

    int32_t OnGlobalEnablePacketFilter(MessageParcel &data, MessageParcel &reply);

    int32_t OnGlobalDisablePacketFilter(MessageParcel &data, MessageParcel &reply);

    int32_t OnGetPacketFilterGlobalStatus(MessageParcel &data, MessageParcel &reply);

    int32_t OnQueryProcess(MessageParcel &data, MessageParcel &reply);

    int32_t OnCreatePacketController(MessageParcel &data, MessageParcel &reply);

    int32_t OnDestroyPacketController(MessageParcel &data, MessageParcel &reply);

    int32_t CheckFirewallPermission(std::string &strPermission);

    int32_t OnAddPacketRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnClearPacketRule(MessageParcel &data, MessageParcel &reply);

    int32_t OnSendVerdict(MessageParcel &data, MessageParcel &reply);

    int32_t OnSetNetworkWaterMark(MessageParcel &data, MessageParcel &reply);
    int32_t OnGetTproxyFd(MessageParcel &data, MessageParcel &reply);

    void InitPacketCaptureFuncMap();

    int32_t OnCaptureSessionCreate(MessageParcel &data, MessageParcel &reply);

    int32_t OnCaptureSessionDestroy(MessageParcel &data, MessageParcel &reply);

    int32_t OnCaptureStart(MessageParcel &data, MessageParcel &reply);

    int32_t OnCaptureStop(MessageParcel &data, MessageParcel &reply);

    int32_t OnCaptureGetStats(MessageParcel &data, MessageParcel &reply);

    int32_t OnCaptureConfigUpdate(MessageParcel &data, MessageParcel &reply);

private:
    std::map<uint32_t, ServicePermissionAndFunc> memberFuncMap_;
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif /* NET_FIREWALL_STUB_H */
