-/*
 * Copyright (C) 2022-2024 Huawei Device Co., Ltd.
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

import { AsyncCallback, Callback } from "./@ohos.base";
import { connection } from "./@ohos.net.connection";

/**
 * Provides interfaces to manage ethernet.
 * @namespace ethernet
 * @syscap SystemCapability.Communication.NetManager.Ethernet
 * @since 9
 * @since 26.1.0 static
 */
declare namespace ethernet {
  type HttpProxy = connection.HttpProxy;

  /**
   * Defines network address information.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @since 26.1.0 dynamic&static
   */
  type NetAddress = connection.NetAddress;

  /**
   * Get the specified network interface information.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface Indicates the network interface name.
   * @param { AsyncCallback<InterfaceConfiguration> } callback - the callback of getIfaceConfig.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9 dynamic
   * @since 26.0.1 static
   */
  function getIfaceConfig(iface: string, callback: AsyncCallback<InterfaceConfiguration>): void;

  /**
   * Get the specified network interface information.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface Indicates the network interface name.
   * @returns { Promise<InterfaceConfiguration> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9 dynamic
   * @since 26.0.1 static
   */
  function getIfaceConfig(iface: string): Promise<InterfaceConfiguration>;

  /**
   * Set the specified network interface parameters.
   * @permission ohos.permission.CONNECTIVITY_INTERNAL
   * @param { string } iface Indicates the network interface name of the network parameter.
   * @param { InterfaceConfiguration } ic Indicates the ic. See {@link InterfaceConfiguration}.
   * @param { AsyncCallback<void> } callback - the callback of setIfaceConfig.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201004 - Invalid Ethernet profile.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @throws { BusinessError } 2201006 - Ethernet device not connected.
   * @throws { BusinessError } 2201007 - Ethernet failed to write user configuration information.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function setIfaceConfig(iface: string, ic: InterfaceConfiguration, callback: AsyncCallback<void>): void;

  /**
   * Set the specified network interface parameters.
   * @permission ohos.permission.CONNECTIVITY_INTERNAL
   * @param { string } iface Indicates the network interface name of the network parameter.
   * @param { InterfaceConfiguration } ic Indicates the ic. See {@link InterfaceConfiguration}.
   * @returns { Promise<void> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201004 - Invalid Ethernet profile.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @throws { BusinessError } 2201006 - Ethernet device not connected.
   * @throws { BusinessError } 2201007 - Ethernet failed to write user configuration information.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function setIfaceConfig(iface: string, ic: InterfaceConfiguration): Promise<void>;

  /**
   * Check whether the specified network is active.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface Indicates the network interface name.
   * @param { AsyncCallback<number> } callback - the callback of isIfaceActive.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function isIfaceActive(iface: string, callback: AsyncCallback<number>): void;

  /**
   * Check whether the specified network is active.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface Indicates the network interface name.
   * @returns { Promise<number> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function isIfaceActive(iface: string): Promise<number>;

  /**
   * Gets the names of all active network interfaces.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { AsyncCallback<Array<string>> } callback - the callback of getAllActiveIfaces.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function getAllActiveIfaces(callback: AsyncCallback<Array<string>>): void;

  /**
   * Gets the names of all active network interfaces.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @returns { Promise<Array<string>> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 9
   */
  function getAllActiveIfaces(): Promise<Array<string>>;

  /**
   * Register a callback for the ethernet interface active state change.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { 'interfaceStateChange' } type Indicates Event name.
   * @param { Callback<{ iface: string, active: boolean }> } callback including iface Indicates the ethernet interface,
   * and active Indicates whether the interface is active.
   * @throws { BusinessError } 201 Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.[since 10 - 26.1.0]
   * @throws { BusinessError } 401 Parameter error.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi [since 10 - 26.1.0] Hide this for inner system use.
   * @publicapi [since 26.2.0]
   * @since 10
   */
  function on(type: 'interfaceStateChange', callback: Callback<{ iface: string, active: boolean }>): void;

  /**
   * Unregister a callback from the ethernet interface active state change.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { 'interfaceStateChange' } type Indicates Event name.
   * @param { Callback<{ iface: string, active: boolean }> } callback including iface Indicates the ethernet interface,
   * and active Indicates whether the interface is active.
   * @throws { BusinessError } 201 Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.[since 10 - 26.1.0]
   * @throws { BusinessError } 401 Parameter error.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi [since 10 - 26.1.0] Hide this for inner system use.
   * @publicapi [since 26.2.0]
   * @since 10
   */
  function off(type: 'interfaceStateChange', callback?: Callback<{ iface: string, active: boolean }>): void;

  /**
   * Get the ethernet mac address list.
   * @permission ohos.permission.GET_ETHERNET_LOCAL_MAC
   * @returns { Promise<Array<MacAddressInfo>> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 2200002 - Operation failed. Cannot connect to service.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @since 14
   */
  function getMacAddress(): Promise<Array<MacAddressInfo>>;

  /**
   * Get the ethernet mac address list.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @returns { Promise<Array<EthernetDeviceInfos>> } the promise returned by the function.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 202 - Non-system applications use system APIs.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 20
   */
  function getEthernetDeviceInfos(): Promise<Array<EthernetDeviceInfos>>;

  /**
   * Defines the network configuration for the Ethernet connection.
   * @interface InterfaceConfiguration
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi [since 9 - 26.0.1]
   * @publicapi [since 26.1.0]
   * @since 9 dynamic
   * @since 26.0.1 static
   */
  export interface InterfaceConfiguration {
    /**
     * @type {IPSetMode}
     * See {@link IPSetMode}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    mode: IPSetMode;
    /**
     * Ethernet connection static configuration IP information.
     * The address value range is 0-255.0-255.0-255.0-255.0-255
     * (DHCP mode does not need to be configured)
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    ipAddr: string;

    /**
     * Ethernet connection static configuration route information.
     * The address value range is 0-255.0-255.0-255.0-255.0-255
     * (DHCP mode does not need to be configured)
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    route: string;

    /**
     * Ethernet connection static configuration gateway information.
     * The address value range is 0-255.0-255.0-255.0-255.0-255
     * (DHCP mode does not need to be configured)
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    gateway: string;

    /**
     * Ethernet connection static configuration netMask information.
     * The address value range is 0-255.0-255.0-255.0-255.0-255
     * (DHCP mode does not need to be configured)
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    netMask: string;

    /**
     * The Ethernet connection is configured with the dns service address.
     * The address value range is 0-255.0-255.0-255.0-255.0-255
     * (DHCP mode does not need to be configured, Multiple addresses are separated by ",")
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    dnsServers: string;

    /**
     * Indicates the HttpProxy settings, Default does not use HttpProxy.
     * @type {?HttpProxy}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 10 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 10 dynamic
     * @since 26.0.1 static
     */
    httpProxy?: HttpProxy;

    /**
     * IPv6 configuration mode. Inherits the mode field when not set.
     * @type {?IPSetMode}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 26.1.0 dynamic&static
     */
    modeIpv6?: IPSetMode;
  }

  /**
   * Defines the configuration mode of the Ethernet connection.
   * @enum {number}
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi [since 9 - 26.0.1]
   * @publicapi [since 26.1.0]
   * @since 9 dynamic
   * @since 26.0.1 static
   */
  export enum IPSetMode {
    /**
     * Static configuration.
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    STATIC = 0,

    /**
     * Dynamic configuration.
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi [since 9 - 26.0.1]
     * @publicapi [since 26.1.0]
     * @since 9 dynamic
     * @since 26.0.1 static
     */
    DHCP = 1
  }

  /**
   * Defines the mac address info of the Ethernet.
   * @interface MacAddressInfo
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @since 14
   */
  export interface MacAddressInfo {
    /**
     * Ethernet interface name.
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 14
     */
    iface: string;
    /**
     * Ethernet specific mac address.
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 14
     */
    macAddress: string;
  }

  /**
   * Defines the device information of the Ethernet.
   * @interface EthernetDeviceInfos
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 20
   */
  export interface EthernetDeviceInfos {
    /**
     * Ethernet interface name.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    ifaceName: string;
 
    /**
     * Ethernet device name.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    deviceName: string;
 
    /**
     * Device connection mode.
     * @type { DeviceConnectionType }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    connectionMode: DeviceConnectionType;
 
    /**
     * Supplier name of device.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    supplierName: string;
 
    /**
     * Supplier id of device.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    supplierId: string;
 
    /**
     * Product name of device.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    productName: string;
 
    /**
     * Maximum Rate of device.
     * @type { string }
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    maximumRate: string;
  }
 
  /**
   * Defines the Device Connection Mode of the Ethernet.
   * @enum {number}
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @systemapi Hide this for inner system use.
   * @since 20
   */
  export enum DeviceConnectionType {
    /**
     * Ethernet in built-in mode.
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    BUILT_IN = 0,
 
    /**
     * Ethernet in external mode. For example, an ethernet connection via USB.
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @systemapi Hide this for inner system use.
     * @since 20
     */
    EXTERNAL = 1
  }

  /**
   * Defines the IP configuration of a single address family (IPv4 or IPv6).
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @since 26.1.0 dynamic&static
   */
  export interface IpInfo {
    /**
     * Configuration mode of the current address family.
     * @type {IPSetMode}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    mode: IPSetMode;

    /**
     * IP address list.
     * @type {Array<NetAddress>}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    ipAddresses: Array<NetAddress>;

    /**
     * Gateway address list.
     * @type {Array<NetAddress>}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    gateway: Array<NetAddress>;

    /**
     * Subnet mask list.
     * @type {Array<NetAddress>}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    netMask: Array<NetAddress>;

    /**
     * DNS server address list.
     * @type {Array<NetAddress>}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    dnsServers: Array<NetAddress>;

    /**
     * DHCP server address.
     * @type {NetAddress}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    dhcpServerIP: NetAddress;

    /**
     * DHCP lease duration, in seconds.
     * @type {number}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    leaseDuration: int;
  }

  /**
   * Defines Ethernet interface configuration information.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @since 26.1.0 dynamic&static
   */
  export interface EthernetIfaceConfig {
    /**
     * Ethernet interface name.
     * @type {string}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    iface: string;

    /**
     * IPv4 configuration information.
     * @type {IpInfo}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    ipv4Info: IpInfo;

    /**
     * IPv6 configuration information.
     * @type {IpInfo}
     * @syscap SystemCapability.Communication.NetManager.Ethernet
     * @since 26.1.0 dynamic&static
     */
    ipv6Info: IpInfo;
  }

  /**
   * Obtains the IPv4/IPv6 configuration of the specified Ethernet interface.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface - Ethernet NIC name.
   * @param { AsyncCallback<EthernetIfaceConfig> } callback - Callback used to return the result.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Failed to connect to the service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @stagemodelonly
   * @since 26.1.0 dynamic&static
   */
  function getEthernetIfaceConfig(iface: string, callback: AsyncCallback<EthernetIfaceConfig>): void;

  /**
   * Obtains the IPv4/IPv6 configuration of the specified Ethernet interface.
   * @permission ohos.permission.GET_NETWORK_INFO
   * @param { string } iface - Ethernet NIC name.
   * @returns { Promise<EthernetIfaceConfig> } Promise used to return the result.
   * @throws { BusinessError } 201 - Permission denied.
   * @throws { BusinessError } 401 - Parameter error.
   * @throws { BusinessError } 2200001 - Invalid parameter value.
   * @throws { BusinessError } 2200002 - Failed to connect to the service.
   * @throws { BusinessError } 2200003 - System internal error.
   * @throws { BusinessError } 2201005 - Device information does not exist.
   * @syscap SystemCapability.Communication.NetManager.Ethernet
   * @stagemodelonly
   * @since 26.1.0 dynamic&static
   */
  function getEthernetIfaceConfig(iface: string): Promise<EthernetIfaceConfig>;
}

export default ethernet;
