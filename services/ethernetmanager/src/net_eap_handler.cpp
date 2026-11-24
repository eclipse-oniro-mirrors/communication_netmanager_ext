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

#include "net_eap_handler.h"
#include <charconv>
#include <set>
#include <string>
#include <utility>
#include <map>

#include "netmgr_ext_log_wrapper.h"
#include "net_manager_constants.h"
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
#include "net_manager_center.h"
#endif

namespace OHOS {
namespace NetManagerStandard {

static constexpr const char* ETH_PREFIX = "eth";
static constexpr const int32_t DEFAULT_ETH_EAP_NETID = -1;
static constexpr int32_t ETH_EAP_REG_COMPOSE_SUCCESS = 768;
static constexpr int32_t ETH_EAP_REG_COMPOSE_FAILURE = 1024;

#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
static bool IsValidNumericPart(const std::string &part)
{
    // regCmd 来自企业应用的任意字符串参数：必须先校验为纯数字（并限制长度防溢出）
    // 再转换；转换用不抛异常的 std::from_chars（本部件按 -fno-exceptions 编译，
    // 无法用 try-catch 捕获 std::stoi 抛出的 invalid_argument/out_of_range）
    return part.size() <= 9 && part.find_first_not_of("0123456789") == std::string::npos;
}

static void ParseRegCmdNumericParts(const std::string &cmd, std::set<int32_t> &composeParams)
{
    size_t pos = 0;
    int32_t idx = 0;
    while (pos <= cmd.size()) {
        size_t next = cmd.find(':', pos);
        size_t end = (next == std::string::npos) ? cmd.size() : next;
        std::string part = cmd.substr(pos, end - pos);
        if (idx >= 2 && !part.empty()) {
            int32_t value = 0;
            auto [ptr, ec] = std::from_chars(part.data(), part.data() + part.size(), value);
            if (IsValidNumericPart(part) && ec == std::errc{} && ptr == part.data() + part.size()) {
                composeParams.insert(value);
            } else {
                NETMGR_EXT_LOG_E("ParseRegCmdNumericParts: skip non-numeric part: %{public}s", part.c_str());
            }
        }
        if (next == std::string::npos) {
            break;
        }
        pos = next + 1;
        ++idx;
    }
}

static std::string BuildEthEapRegCmd(const std::vector<std::string> &regCmdVec)
{
    std::set<int32_t> composeParams = {ETH_EAP_REG_COMPOSE_SUCCESS, ETH_EAP_REG_COMPOSE_FAILURE};
    for (const std::string &cmd : regCmdVec) {
        ParseRegCmdNumericParts(cmd, composeParams);
    }
    std::string mergedCmd = std::to_string(static_cast<int>(NetType::ETH0)) + ":" +
        std::to_string(composeParams.size());
    for (int32_t param : composeParams) {
        mergedCmd += ":" + std::to_string(param);
    }
    return mergedCmd;
}
#endif // defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)

NetEapHandler::NetEapHandler()
{
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    eapHdiWpaManager_ = std::make_shared<EapHdiWpaManager>();
#endif
}

NetEapHandler::~NetEapHandler()
{
#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
    if (eapHdiWpaManager_ != nullptr) {
        eapHdiWpaManager_->StopEap(ethEapIfName_);
    }
#endif
}

NetEapHandler &NetEapHandler::GetInstance()
{
    static NetEapHandler gNetEap;
    return gNetEap;
}

int32_t NetEapHandler::RegisterCustomEapCallback(const NetType netType, const sptr<INetRegisterEapCallback> &callback)
{
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("%{public}s, callback is nullptr", __func__);
        return NETMANAGER_ERR_LOCAL_PTR_NULL;
    }
    if (netType < NetType::WLAN0 || netType > NetType::ETH0) {
        NETMGR_EXT_LOG_E("NetEapHandler, RegisterCustomEapCallback invalid netType %{public}d", netType);
        return NETMANAGER_ERR_PARAMETER_ERROR;
    }
    std::unique_lock<std::mutex> lock(mutex_);
    regEapCallBack_[netType] = callback;
    lock.unlock();

    NETMGR_EXT_LOG_E("RegisterCustomEapCallback success, netType:%{public}d", static_cast<int>(netType));
#endif
    return NETMANAGER_SUCCESS;
}

int32_t NetEapHandler::UnRegisterCustomEapCallback(NetType netType, const sptr<INetRegisterEapCallback> &callback)
{
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("%{public}s, postBackCb is nullptr", __func__);
        return NETMANAGER_ERR_LOCAL_PTR_NULL;
    }
    if (netType < NetType::WLAN0 || netType > NetType::ETH0) {
        NETMGR_EXT_LOG_E("NetEapHandler, UnRegisterCustomEapCallback invalid netType %{public}d", netType);
        return NETMANAGER_ERR_PARAMETER_ERROR;
    }
    std::unique_lock<std::mutex> lock(mutex_);
    auto iter = regEapCallBack_.find(netType);
    if (iter != regEapCallBack_.end()) {
        regEapCallBack_.erase(iter);
    }
    lock.unlock();
#endif
    return NETMANAGER_SUCCESS;
}

int32_t NetEapHandler::RegCustomEapHandler(NetType netType, const std::string &regCmd,
    const sptr<INetEapPostbackCallback> &postBackCb)
{
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    if (postBackCb == nullptr) {
        NETMGR_EXT_LOG_E("%{public}s, postBackCb is nullptr", __func__);
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    SetPostbackCallback(postBackCb);
    if (netType < NetType::WLAN0 || netType > NetType::ETH0) {
        NETMGR_EXT_LOG_E("NetEapHandler, RegCustomEapHandler invalid netType %{public}d", static_cast<int>(netType));
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    if (netType == NetType::ETH0) {
        NETMGR_EXT_LOG_I("RegEapHandler eth0 %{public}s", regCmd.c_str());
        std::lock_guard<std::mutex> lock(mutex_);
        ethEapRegCmdVec_.emplace_back(regCmd);
        return EAP_ERRCODE_SUCCESS;
    }
    std::unique_lock<std::mutex> lock(mutex_);
    auto iter = regEapCallBack_.find(netType);
    if (iter == regEapCallBack_.end()) {
        NETMGR_EXT_LOG_E("RegCustomEapHandler not have callback, netType:%{public}d", static_cast<int>(netType));
        return EAP_ERRCODE_INTERNAL_ERROR;
    }

    if (iter->second == nullptr) {
        NETMGR_EXT_LOG_E("regEapCallBack ptr is nullptr, netType:%{public}d", static_cast<int>(netType));
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    iter->second->OnRegisterCustomEapCallback(regCmd);
    NETMGR_EXT_LOG_I("RegCustomEapHandler success.");
#endif
    return NETMANAGER_SUCCESS;
}

int32_t NetEapHandler::NotifyWpaEapInterceptInfo(const NetType netType, const sptr<EapData> &eapData)
{
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    NETMGR_EXT_LOG_I("NotifyWpaEapInterceptInfo netType=%{public}d", static_cast<int>(netType));
    if (eapData == nullptr) {
        NETMGR_EXT_LOG_E("%{public}s eapData is nullptr", __func__);
        return NETMANAGER_ERR_LOCAL_PTR_NULL;
    }
    if (eapData->eapBuffer.size() == 0) {
        NETMGR_EXT_LOG_E("%{public}s eapData size is 0, %{public}s", __func__, eapData->PrintLogInfo().c_str());
        return NETMANAGER_ERR_INVALID_PARAMETER;
    }
    auto postbackCb = GetPostbackCallback();
    if (postbackCb) {
        std::unique_lock<std::mutex> lock(msgIdMutex_);
        nTMapMsgId_[netType] = eapData->msgId;
        lock.unlock();
        postbackCb->OnEapSupplicantPostback(netType, eapData);
    }
#endif
    return NETMANAGER_SUCCESS;
}

int32_t NetEapHandler::ReplyCustomEapData(int result, const sptr<EapData> &eapData)
{
#ifdef NET_EXTENSIBLE_AUTHENTICATION
    std::unique_lock<std::mutex> msgIdLock(msgIdMutex_);
    auto iter = std::find_if(nTMapMsgId_.begin(), nTMapMsgId_.end(),
        [eapData](const std::pair<NetType, int>& p) { return p.second == eapData->msgId; });
    if (iter == nTMapMsgId_.end()) {
        NETMGR_EXT_LOG_E("%{public}s, don't match msgId and type, WALN0:%{public}zu, ETH0:%{public}zu", __func__,
            nTMapMsgId_.count(NetType::WLAN0), nTMapMsgId_.count(NetType::ETH0));
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    auto netType = iter->first;
    msgIdLock.unlock();
    /* ETH0 do not need check regEapCallBack_ */
    if (netType == NetType::ETH0) {
        if (eapHdiWpaManager_ == nullptr) {
            return NETMANAGER_EXT_ERR_PARAMETER_ERROR;
        }
        return eapHdiWpaManager_->ReplyCustomEapData(ethEapIfName_, result, eapData);
    }
    std::unique_lock<std::mutex> callbackLock(mutex_);
    auto &callback = regEapCallBack_[netType];
    if (callback == nullptr) {
        NETMGR_EXT_LOG_E("%{public}s, callback is nullptr", __func__);
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    callback->OnReplyCustomEapDataEvent(result, eapData);
#endif
    return NETMANAGER_SUCCESS;
}

void NetEapHandler::SetPostbackCallback(const sptr<INetEapPostbackCallback> &postbackCallback)
{
    std::unique_lock<std::shared_mutex> lock(postbackCallbackMutex_);
    postbackCallback_ = postbackCallback;
}

sptr<INetEapPostbackCallback> NetEapHandler::GetPostbackCallback()
{
    std::shared_lock<std::shared_mutex> lock(postbackCallbackMutex_);
    return postbackCallback_;
}

#if defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)
void NetEapHandler::SetEthEapIfName(const std::string &ifName)
{
    NETMGR_EXT_LOG_I("SetEthEapIfName %{public}s", ifName.c_str());
    ethEapIfName_ = ifName;
}

int32_t NetEapHandler::StartEthEap(int32_t netId, const EthEapProfile& profile)
{
    NETMGR_EXT_LOG_I("StartEthEap enter netId=%{public}d", netId);
    if (eapHdiWpaManager_ == nullptr) {
        NETMGR_EXT_LOG_E("StartEthEap eapHdiWpaManager_ null");
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    if (netId != DEFAULT_ETH_EAP_NETID) {
        GetIfaceNameFromNetId(netId);
        if (ethEapIfName_.find(ETH_PREFIX) == std::string::npos) {
            NETMGR_EXT_LOG_E("StartEthEap invalid netid %{public}d", netId);
            return EAP_ERRCODE_INVALID_NETID;
        }
    }
    int32_t ret = eapHdiWpaManager_->LoadEthernetHdiService();
    if (ret != EAP_ERRCODE_SUCCESS) {
        NETMGR_EXT_LOG_E("StartEthEap LoadEthernetHdiService ret=%{public}d", ret);
        return ret;
    }
    ret = eapHdiWpaManager_->StartEap(ethEapIfName_, profile);
    NETMGR_EXT_LOG_I("StartEthEap StartEap ret=%{public}d ifName=%{public}s", ret, ethEapIfName_.c_str());
    if (ret == EAP_ERRCODE_SUCCESS) {
        std::string mergedRegCmd;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            // 记录最近一次成功下发的参数：链路抖动导致 netdev 重建后，需要用同一份参数
            // 重建 supplicant 会话（重新写 conf / 重启 wpa / 重新注册回调）
            ethEapProfile_ = profile;
            hasEthEapProfile_ = true;
            mergedRegCmd = BuildEthEapRegCmd(ethEapRegCmdVec_);
        }
        NETMGR_EXT_LOG_I("StartEthEap merged EXT_AUTH_REG cmd: %{public}s", mergedRegCmd.c_str());
        eapHdiWpaManager_->RegisterCustomEapCallback(ethEapIfName_, mergedRegCmd);
    }
    return ret;
}

int32_t NetEapHandler::LogOffEthEap(int32_t netId)
{
    NETMGR_EXT_LOG_I("LogOffEthEap enter netId=%{public}d", netId);
    if (eapHdiWpaManager_ == nullptr) {
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    if (netId != DEFAULT_ETH_EAP_NETID) {
        GetIfaceNameFromNetId(netId);
        if (ethEapIfName_.find(ETH_PREFIX) == std::string::npos) {
            NETMGR_EXT_LOG_E("LogOffEthEap invalid netid %{public}d", netId);
            return EAP_ERRCODE_INVALID_NETID;
        }
    }
    {
        // 会话已登出：作废缓存的 802.1X 参数，避免后续链路恢复时用旧凭据重建会话
        std::lock_guard<std::mutex> lock(mutex_);
        ethEapProfile_ = EthEapProfile{};
        hasEthEapProfile_ = false;
    }
    return eapHdiWpaManager_->StopEap(ethEapIfName_);
}

int32_t NetEapHandler::RestartEthEapSession(const std::string &ifName)
{
    NETMGR_EXT_LOG_I("RestartEthEapSession enter ifName=%{public}s", ifName.c_str());
    if (eapHdiWpaManager_ == nullptr) {
        NETMGR_EXT_LOG_E("RestartEthEapSession eapHdiWpaManager_ null");
        return EAP_ERRCODE_INTERNAL_ERROR;
    }
    EthEapProfile profile{};
    std::string sessionIfName;
    std::string previousIfName;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!hasEthEapProfile_) {
            NETMGR_EXT_LOG_E("RestartEthEapSession no cached profile");
            return EAP_ERRCODE_INVALID_PROFILE;
        }
        profile = ethEapProfile_;
        sessionIfName = ethEapIfName_;
        previousIfName = ethEapIfName_;
    }
    if (!ifName.empty()) {
        sessionIfName = ifName;
        SetEthEapIfName(ifName);
    }
    if (sessionIfName.empty()) {
        NETMGR_EXT_LOG_E("RestartEthEapSession empty ifName");
        return EAP_ERRCODE_INVALID_NETID;
    }
    /* 1. 停旧会话：LOGOFF+TERMINATE 让 ethernet_host 内嵌的 wpa 线程退出，释放绑定在旧 netdev
     *    （旧 ifindex）上的 PF_PACKET 套接字。重建 netdev 后旧套接字既收不到 EAPOL 也发不出去，
     *    仅下发 REAUTHENTICATE 不会产生任何 EAP 交互。 */
    (void)eapHdiWpaManager_->StopEap(sessionIfName);
    /* 2. 重新建链：重写 conf、重启 wpa（重新解析 ifindex 并绑定新 netdev）、重新注册 EAP 事件
     *    回调，并重放已缓存的 EXT_AUTH_REG 拦截规则（wpa 重启后该注册随进程状态丢失）。 */
    int32_t ret = StartEthEap(DEFAULT_ETH_EAP_NETID, profile);
    if (ret != EAP_ERRCODE_SUCCESS && !ifName.empty() && previousIfName != ifName) {
        // 建链失败回滚网口名：避免后续 Reply/LogOff 使用未建链成功的网口
        NETMGR_EXT_LOG_W("RestartEthEapSession failed, restore ifName %{public}s", previousIfName.c_str());
        SetEthEapIfName(previousIfName);
    }
    NETMGR_EXT_LOG_I("RestartEthEapSession done ret=%{public}d ifName=%{public}s", ret, sessionIfName.c_str());
    return ret;
}

bool NetEapHandler::HasCachedEthEapProfile()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return hasEthEapProfile_;
}

void NetEapHandler::GetIfaceNameFromNetId(int32_t netId)
{
    NetLinkInfo info;
    NetManagerCenter::GetInstance().GetConnectionProperties(netId, info);
    ethEapIfName_ = info.ifaceName_;
}

#endif // defined(NET_EXTENSIBLE_AUTHENTICATION) || defined(NETMANAGER_EXT_ETHERNET_ENABLE_DISABLE)

} // namespace NetManagerStandard
} // namespace OHOS