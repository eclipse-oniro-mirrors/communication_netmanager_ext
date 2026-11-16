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

#include "errorcode_convertor.h"
#include "net_event_report.h"
#include "net_manager_constants.h"
#include "netfirewall_hisysevent.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
constexpr const char *NET_FIREWALL_CONF_FAULT = "NET_FIREWALL_CONF_FAULT";
constexpr const char *NET_FIREWALL_REQ_FAULT = "NET_FIREWALL_REQ_FAULT";
constexpr const char *NET_FIREWALL_LOG_REQ_FAULT = "NET_FIREWALL_LOG_REQ_FAULT";
constexpr const char *NET_FIREWALL_INIT_FAULT = "NET_FIREWALL_INIT_FAULT";
constexpr const char *NET_FIREWALL_CONF_BEHAVIOR = "NET_FIREWALL_CONF_BEHAVIOR";
constexpr const char *NET_FIREWALL_REQ_BEHAVIOR = "NET_FIREWALL_REQ_BEHAVIOR";
constexpr const char *NET_FIREWALL_LOG_REQ_BEHAVIOR = "NET_FIREWALL_LOG_REQ_BEHAVIOR";
constexpr const char *NET_TPROXY_SOCKET_OPEN = "NET_TPROXY_SOCKET_OPEN";
constexpr const char *NET_TPROXY_SOCKET_CLOSE = "NET_TPROXY_SOCKET_CLOSE";
constexpr const char *NET_TPROXY_RULE_ADD = "NET_TPROXY_RULE_ADD";
constexpr const char *NET_TPROXY_RULE_CLEAR = "NET_TPROXY_RULE_CLEAR";

constexpr const char *EVENT_KEY_FIREWALL_USER_ID = "userId";
constexpr const char *EVENT_KEY_FIREWALL_ERROR_TYPE = "errorType";
constexpr const char *EVENT_KEY_FIREWALL_ERROR_MSG = "errorMsg";
constexpr const char *EVENT_KEY_TPROXY_REDIRECTOR_ID = "redirectorId";
constexpr const char *EVENT_KEY_TPROXY_UID = "uid";
constexpr const char *EVENT_KEY_TPROXY_MARK = "mark";
constexpr const char *EVENT_KEY_TPROXY_PORT = "port";
constexpr const char *EVENT_KEY_TPROXY_FAMILY = "family";
}

NetFirewallHisysEvent &NetFirewallHisysEvent::GetInstance()
{
    static NetFirewallHisysEvent instance;
    return instance;
}

void NetFirewallHisysEvent::SendFirewallConfigReport(int32_t userId, int32_t &errorCode)
{
    NetFirewallHisysEvent instance = GetInstance();
    if (errorCode == FIREWALL_SUCCESS) {
        instance.SendNetFirewallRuleBehavior(userId, NET_FIREWALL_CONF_BEHAVIOR);
    } else {
        NetFirewallEvent eventInfo;
        eventInfo.userId = userId;
        eventInfo.errorType = errorCode;
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
        instance.SendNetFirewallRuleFault(eventInfo, NET_FIREWALL_CONF_FAULT);
    }
}

void NetFirewallHisysEvent::SendFirewallRequestReport(const int32_t userId, int32_t &errorCode)
{
    NetFirewallHisysEvent instance = GetInstance();
    if (errorCode == FIREWALL_SUCCESS) {
        instance.SendNetFirewallRuleBehavior(userId, NET_FIREWALL_REQ_BEHAVIOR);
    } else {
        NetFirewallEvent eventInfo;
        eventInfo.userId = userId;
        eventInfo.errorType = errorCode;
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
        instance.SendNetFirewallRuleFault(eventInfo, NET_FIREWALL_REQ_FAULT);
    }
}

void NetFirewallHisysEvent::SendRecordRequestReport(const int32_t userId, int32_t &errorCode)
{
    NetFirewallHisysEvent instance = GetInstance();
    if (errorCode == FIREWALL_SUCCESS) {
        instance.SendNetFirewallBehavior(userId, NET_FIREWALL_LOG_REQ_BEHAVIOR);
    } else {
        NetFirewallEvent eventInfo;
        eventInfo.userId = userId;
        eventInfo.errorType = errorCode;
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
        instance.SendNetFirewallFault(eventInfo, NET_FIREWALL_LOG_REQ_FAULT);
    }
}

void NetFirewallHisysEvent::SendInitDefaultRequestReport(const int32_t userId, int32_t &errorCode)
{
    NetFirewallEvent eventInfo;
    eventInfo.userId = userId;
    eventInfo.errorType = errorCode;
    NetBaseErrorCodeConvertor convertor;
    eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
    GetInstance().SendNetFirewallFault(eventInfo, NET_FIREWALL_INIT_FAULT);
}

void NetFirewallHisysEvent::SendNetFirewallRuleFault(const NetFirewallEvent &event, const std::string &eventName)
{
    HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, eventName, HiSysEvent::EventType::FAULT,
        EVENT_KEY_FIREWALL_USER_ID, event.userId, EVENT_KEY_FIREWALL_ERROR_TYPE, event.errorType,
        EVENT_KEY_FIREWALL_ERROR_MSG, event.errorMsg);
}

void NetFirewallHisysEvent::SendNetFirewallRuleBehavior(const int32_t userId, const std::string &eventName)
{
    HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, eventName, HiSysEvent::EventType::BEHAVIOR,
        EVENT_KEY_FIREWALL_USER_ID, userId);
}

void NetFirewallHisysEvent::SendNetFirewallFault(const NetFirewallEvent &event, const std::string &eventName)
{
    HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, eventName, HiSysEvent::EventType::FAULT,
        EVENT_KEY_FIREWALL_USER_ID, event.userId, EVENT_KEY_FIREWALL_ERROR_TYPE, event.errorType,
        EVENT_KEY_FIREWALL_ERROR_MSG, event.errorMsg);
}

void NetFirewallHisysEvent::SendNetFirewallBehavior(const int32_t userId, const std::string &eventName)
{
    HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, eventName, HiSysEvent::EventType::BEHAVIOR,
        EVENT_KEY_FIREWALL_USER_ID, userId);
}

void NetFirewallHisysEvent::SendTproxySocketOpenReport(const std::string &redirectorId, int32_t uid,
    uint32_t mark, uint16_t port, uint8_t family, int32_t errorCode)
{
    NetFirewallEvent eventInfo;
    eventInfo.redirectorId = redirectorId;
    eventInfo.uid = uid;
    eventInfo.mark = mark;
    eventInfo.port = port;
    eventInfo.family = family;
    eventInfo.errorType = errorCode;
    if (errorCode != FIREWALL_SUCCESS) {
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
    }
    GetInstance().SendTproxyEvent(eventInfo, NET_TPROXY_SOCKET_OPEN, errorCode != FIREWALL_SUCCESS);
}

void NetFirewallHisysEvent::SendTproxySocketCloseReport(const std::string &redirectorId, int32_t uid,
    uint32_t mark, int32_t errorCode)
{
    NetFirewallEvent eventInfo;
    eventInfo.redirectorId = redirectorId;
    eventInfo.uid = uid;
    eventInfo.mark = mark;
    eventInfo.errorType = errorCode;
    if (errorCode != FIREWALL_SUCCESS) {
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
    }
    GetInstance().SendTproxyEvent(eventInfo, NET_TPROXY_SOCKET_CLOSE, errorCode != FIREWALL_SUCCESS);
}

void NetFirewallHisysEvent::SendTproxyRuleAddReport(const std::string &redirectorId, int32_t uid,
    uint8_t family, int32_t errorCode)
{
    NetFirewallEvent eventInfo;
    eventInfo.redirectorId = redirectorId;
    eventInfo.uid = uid;
    eventInfo.family = family;
    eventInfo.errorType = errorCode;
    if (errorCode != FIREWALL_SUCCESS) {
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
    }
    GetInstance().SendTproxyEvent(eventInfo, NET_TPROXY_RULE_ADD, errorCode != FIREWALL_SUCCESS);
}

void NetFirewallHisysEvent::SendTproxyRuleClearReport(const std::string &redirectorId, int32_t uid,
    int32_t errorCode)
{
    NetFirewallEvent eventInfo;
    eventInfo.redirectorId = redirectorId;
    eventInfo.uid = uid;
    eventInfo.errorType = errorCode;
    if (errorCode != FIREWALL_SUCCESS) {
        NetBaseErrorCodeConvertor convertor;
        eventInfo.errorMsg = convertor.ConvertErrorCode(errorCode);
    }
    GetInstance().SendTproxyEvent(eventInfo, NET_TPROXY_RULE_CLEAR, errorCode != FIREWALL_SUCCESS);
}

void NetFirewallHisysEvent::SendTproxyEvent(const NetFirewallEvent &event, const std::string &eventName,
    bool isFault)
{
    HiSysEventWrite(HiSysEvent::Domain::NETMANAGER_STANDARD, eventName,
        isFault ? HiSysEvent::EventType::FAULT : HiSysEvent::EventType::BEHAVIOR,
        EVENT_KEY_TPROXY_REDIRECTOR_ID, event.redirectorId,
        EVENT_KEY_TPROXY_UID, event.uid,
        EVENT_KEY_TPROXY_MARK, static_cast<int32_t>(event.mark),
        EVENT_KEY_TPROXY_PORT, static_cast<int32_t>(event.port),
        EVENT_KEY_TPROXY_FAMILY, static_cast<int32_t>(event.family),
        EVENT_KEY_FIREWALL_ERROR_TYPE, event.errorType,
        EVENT_KEY_FIREWALL_ERROR_MSG, event.errorMsg);
}
} // namespace NetManagerStandard
} // namespace OHOS