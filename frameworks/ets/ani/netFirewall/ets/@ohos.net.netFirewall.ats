/*
* Copyright (C) 2026 Huawei Device Co., Ltd.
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

import { BusinessError }  from '@ohos.base';

export default namespace netFirewall {
  loadLibrary("netFirewall_ani")

  /**
   * Sets or disables the network watermark.
   *
   * @permission ohos.permission.MANAGE_NET_FIREWALL
   * @param { int } mark - Watermark value. Values 0 to 7 enable the watermark; 8 disables it.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 801 - Capability not supported.
   * @throws { BusinessError } 2100001 - Invalid parameter value.
   * @throws { BusinessError } 2100002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2100003 - System internal error.
   * @syscap SystemCapability.Communication.NetManager.NetFirewall
   * @stagemodelonly
   * @since 26.1.0
   */
  export native function setNetworkWaterMark(mark: int): void;

  export native function setNetFirewallPolicySync(userId: int, policy: NetFirewallPolicy): void;

  export function setNetFirewallPolicy(userId: int, policy: NetFirewallPolicy): Promise<void> {
    return new Promise<void>((resolve, reject) => {
        taskpool.execute((): void => {
            return setNetFirewallPolicySync(userId, policy);
        }).then(() => {
            resolve(undefined);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function getNetFirewallPolicySync(userId: int): NetFirewallPolicy;

  export function getNetFirewallPolicy(userId: int): Promise<NetFirewallPolicy> {
    return new Promise<NetFirewallPolicy>((resolve, reject) => {
        taskpool.execute((): NetFirewallPolicy => {
            return getNetFirewallPolicySync(userId);
        }).then((content: Any) => {
            resolve(content as NetFirewallPolicy);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function addNetFirewallRuleSync(rule: NetFirewallRule): int;

  export function addNetFirewallRule(rule: NetFirewallRule): Promise<int> {
    return new Promise<int>((resolve, reject) => {
        taskpool.execute((): int => {
            return addNetFirewallRuleSync(rule);
        }).then((content: Any) => {
            resolve(content as int);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function updateNetFirewallRuleSync(rule: NetFirewallRule): void;

  export function updateNetFirewallRule(rule: NetFirewallRule): Promise<void> {
    return new Promise<void>((resolve, reject) => {
        taskpool.execute((): void => {
            return updateNetFirewallRuleSync(rule);
        }).then(() => {
            resolve(undefined);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function removeNetFirewallRuleSync(userId: int, ruleId: int): void;

  export function removeNetFirewallRule(userId: int, ruleId: int): Promise<void> {
    return new Promise<void>((resolve, reject) => {
        taskpool.execute((): void => {
            return removeNetFirewallRuleSync(userId, ruleId);
        }).then(() => {
            resolve(undefined);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function getNetFirewallRulesSync(userId: int, requestParam: RequestParam): FirewallRulePage;

  export function getNetFirewallRules(userId: int, requestParam: RequestParam): Promise<FirewallRulePage> {
    return new Promise<FirewallRulePage>((resolve, reject) => {
        taskpool.execute((): FirewallRulePage => {
            return getNetFirewallRulesSync(userId, requestParam);
        }).then((content: Any) => {
            resolve(content as FirewallRulePage);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function getNetFirewallRuleSync(userId: int, ruleId: int): NetFirewallRule;

  export function getNetFirewallRule(userId: int, ruleId: int): Promise<NetFirewallRule> {
    return new Promise<NetFirewallRule>((resolve, reject) => {
        taskpool.execute((): NetFirewallRule => {
            return getNetFirewallRuleSync(userId, ruleId);
        }).then((content: Any) => {
            resolve(content as NetFirewallRule);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export native function getInterceptedRecordsSync(userId: int, requestParam: RequestParam): InterceptedRecordPage;

  export function getInterceptedRecords(userId: int, requestParam: RequestParam): Promise<InterceptedRecordPage> {
    return new Promise<InterceptedRecordPage>((resolve, reject) => {
        taskpool.execute((): InterceptedRecordPage => {
            return getInterceptedRecordsSync(userId, requestParam);
        }).then((content: Any) => {
            resolve(content as InterceptedRecordPage);
        }, (err: Error): void => {
            reject(err as BusinessError);
        });
    });
  }

  export enum NetFirewallRuleDirection {
    RULE_IN = 1,
    RULE_OUT = 2
  }

  export enum FirewallRuleAction {
    RULE_ALLOW = 0,
    RULE_DENY = 1
  }

  export enum NetFirewallRuleType {
    RULE_IP = 1,
    RULE_DOMAIN = 2,
    RULE_DNS = 3
  }

  export enum NetFirewallOrderField {
    ORDER_BY_RULE_NAME = 1,
    ORDER_BY_RECORD_TIME = 100
  }

  export enum NetFirewallOrderType {
    ORDER_ASC = 1,
    ORDER_DESC = 100
  }

  export interface NetFirewallPolicy {
    isOpen: boolean;
    inAction: FirewallRuleAction;
    outAction: FirewallRuleAction;
  }

  export class NetFirewallPolicyInner implements NetFirewallPolicy {
    isOpen: boolean;
    inAction: FirewallRuleAction;
    outAction: FirewallRuleAction;
  }

  export interface NetFirewallIpParams {
    type: int;
    family?: int;
    address?: string;
    mask?: int;
    startIp?: string;
    endIp?: string;
  }

  export class NetFirewallIpParamsInner implements NetFirewallIpParams {
    type: int;
    family?: int;
    address?: string;
    mask?: int;
    startIp?: string;
    endIp?: string;
  }

  export interface NetFirewallPortParams {
    startPort: int;
    endPort: int;
  }

  export class NetFirewallPortParamsInner implements NetFirewallPortParams {
    startPort: int;
    endPort: int;
  }

  export interface NetFirewallDomainParams {
    isWildcard: boolean;
    domain: string;
  }

  export class NetFirewallDomainParamsInner implements NetFirewallDomainParams {
    isWildcard: boolean;
    domain: string;
  }

  export interface NetFirewallDnsParams {
    primaryDns: string;
    standbyDns?: string;
  }

  export class NetFirewallDnsParamsInner implements NetFirewallDnsParams {
    primaryDns: string;
    standbyDns?: string;
  }

  export interface NetFirewallRule {
    userId: int;
    name: string;
    direction: NetFirewallRuleDirection;
    action: FirewallRuleAction;
    type: NetFirewallRuleType;
    isEnabled: boolean;
    id?: int;
    description?: string;
    appUid?: int;
    localIps?: Array<NetFirewallIpParams>;
    remoteIps?: Array<NetFirewallIpParams>;
    protocol?: int;
    localPorts?: Array<NetFirewallPortParams>;
    remotePorts?: Array<NetFirewallPortParams>;
    domains?: Array<NetFirewallDomainParams>;
    dns?: NetFirewallDnsParams;
    iface?: string;
  }

  export class NetFirewallRuleInner implements NetFirewallRule {
    userId: int;
    name: string;
    direction: NetFirewallRuleDirection;
    action: FirewallRuleAction;
    type: NetFirewallRuleType;
    isEnabled: boolean;
    id?: int;
    description?: string;
    appUid?: int;
    localIps?: Array<NetFirewallIpParams>;
    remoteIps?: Array<NetFirewallIpParams>;
    protocol?: int;
    localPorts?: Array<NetFirewallPortParams>;
    remotePorts?: Array<NetFirewallPortParams>;
    domains?: Array<NetFirewallDomainParams>;
    dns?: NetFirewallDnsParams;
    iface?: string;
  }

  export interface InterceptedRecord {
    time: long;
    localIp?: string;
    remoteIp?: string;
    localPort?: int;
    remotePort?: int;
    protocol?: int;
    appUid?: int;
    domain?: string;
  }

  export class InterceptedRecordInner implements InterceptedRecord {
    time: long;
    localIp?: string;
    remoteIp?: string;
    localPort?: int;
    remotePort?: int;
    protocol?: int;
    appUid?: int;
    domain?: string;
  }

  export interface RequestParam {
    page: int;
    pageSize: int;
    orderField: NetFirewallOrderField;
    orderType: NetFirewallOrderType;
  }

  export class RequestParamInner implements RequestParam {
    page: int;
    pageSize: int;
    orderField: NetFirewallOrderField;
    orderType: NetFirewallOrderType;
  }

  export interface FirewallRulePage {
    page: int;
    pageSize: int;
    totalPage: int;
    data: Array<NetFirewallRule>;
  }

  export class FirewallRulePageInner implements FirewallRulePage {
    page: int;
    pageSize: int;
    totalPage: int;
    data: Array<NetFirewallRule>;
  }

  export interface InterceptedRecordPage {
    page: int;
    pageSize: int;
    totalPage: int;
    data: Array<InterceptedRecord>;
  }

  export class InterceptedRecordPageInner implements InterceptedRecordPage {
    page: int;
    pageSize: int;
    totalPage: int;
    data: Array<InterceptedRecord>;
  }
}
