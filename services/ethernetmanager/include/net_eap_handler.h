/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#ifndef NET_EAP_HANDLER_H
#define NET_EAP_HANDLER_H

#include <shared_mutex>
#include <map>
#include "eap_data.h"
#include "inet_register_eap_callback.h"
#include "inet_eap_postback_callback.h"
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
#include "eth_eap_profile.h"
#include "eap_hdi_wpa_manager.h"
#endif

namespace OHOS {
namespace NetManagerStandard {
class NetEapHandler : public std::enable_shared_from_this<NetEapHandler> {
public:
    NetEapHandler();
    ~NetEapHandler();

    static NetEapHandler &GetInstance();
    int32_t RegisterCustomEapCallback(const NetType netType, const sptr<INetRegisterEapCallback> &callback);
    int32_t UnRegisterCustomEapCallback(const NetType netType, const sptr<INetRegisterEapCallback> &callback);
    int32_t NotifyWpaEapInterceptInfo(const NetType netType, const sptr<EapData> &eapData);
    int32_t RegCustomEapHandler(NetType netType, const std::string &regCmd,
        const sptr<INetEapPostbackCallback> &postBackCb);
    int32_t ReplyCustomEapData(int result, const sptr<EapData> &eapData);
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    void SetEthEapIfName(const std::string &ifName);
    int32_t StartEthEap(int32_t netId, const EthEapProfile& profile);
    int32_t LogOffEthEap(int32_t netId);
    /**
     * Rebuild the supplicant session: stop the embedded wpa (LOGOFF+TERMINATE), start it again on
     * the current netdev, re-register the EAP event callback and replay all cached EXT_AUTH_REG
     * rules. Needed after a link flap that re-created the netdev (ifindex changed): the running
     * wpa keeps its PF_PACKET socket bound to the old ifindex, so the cached session cannot recover.
     */
    int32_t RestartEthEapSession(const std::string &ifName);
    /** 是否已缓存可复用的 802.1X 参数（即会话曾成功建立且未被 LogOff 清理） */
    bool HasCachedEthEapProfile();
#endif

private:
    void SetPostbackCallback(const sptr<INetEapPostbackCallback> &postbackCallback);
    sptr<INetEapPostbackCallback> GetPostbackCallback();
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    void GetIfaceNameFromNetId(int32_t netId);
#endif
private:
    std::map<NetType, int> nTMapMsgId_;
    std::map<NetType, sptr<INetRegisterEapCallback>> regEapCallBack_;
    sptr<INetEapPostbackCallback> postbackCallback_ = nullptr;
    std::mutex callbackMutex_;
    std::mutex mutex_;
    std::shared_mutex postbackCallbackMutex_;
    std::mutex msgIdMutex_;
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    std::shared_ptr<EapHdiWpaManager> eapHdiWpaManager_;
    std::vector<std::string> ethEapRegCmdVec_;
    std::string ethEapIfName_;
    /* 最近一次成功下发的 802.1X 参数，用于链路抖动后重建 supplicant 会话（受 mutex_ 保护） */
    EthEapProfile ethEapProfile_{};
    bool hasEthEapProfile_ = false;
#endif
};
} // namespace NetManagerStandard
} // namespace OHOS
#endif // NET_EAP_HANDLER_H
