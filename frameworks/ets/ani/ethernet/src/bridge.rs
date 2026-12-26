// Copyright (C) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

use ani_rs;

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.IPSetMode")]
#[repr(i32)]
#[derive(Debug, Clone)]
pub enum IPSetMode {
    Static = 0,
    Dhcp = 1,
    LanStatic = 2,
    LanDhcp = 3,
}

impl From<i32> for IPSetMode {
    fn from(value: i32) -> Self {
        match value {
            0 => Self::Static,
            1 => Self::Dhcp,
            2 => Self::LanStatic,
            3 => Self::LanDhcp,
            _ => Self::Static,
        }
    }
}

impl From<IPSetMode> for i32 {
    fn from(value: IPSetMode) -> Self {
        value as i32
    }
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.DeviceConnectionType")]
#[repr(i32)]
#[derive(Debug, Clone)]
pub enum DeviceConnectionType {
    BuildIn = 0,
    External = 1,
}

impl From<i32> for DeviceConnectionType {
    fn from(value: i32) -> Self {
        match value {
            0 => Self::BuildIn,
            1 => Self::External,
            _ => Self::BuildIn,
        }
    }
}

impl From<DeviceConnectionType> for i32 {
    fn from(value: DeviceConnectionType) -> Self {
        value as i32
    }
}


#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.HttpProxyInner")]
#[derive(Clone, Default)]
pub struct HttpProxy {
    pub host: String,
    pub port: i32,
    pub exclusion_list: Vec<String>,
    pub username: Option<String>,
    pub password: Option<String>,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.MacAddressInfoInner")]
#[derive(Clone)]
pub struct MacAddressInfo {
    pub iface: String,
    pub mac_address: String,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.InterfaceStateInfoInner")]
#[derive(Clone)]
pub struct InterfaceStateInfo {
    pub iface: String,
    pub active: bool,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.NetAddressInner")]
#[derive(Clone, Default)]
pub struct NetAddress {
    pub address: String,
    pub family: Option<i32>,
    pub port: Option<i32>,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.IpInfoInner")]
#[derive(Clone)]
pub struct IpInfo {
    pub mode: IPSetMode,
    pub ip_addresses: Vec<NetAddress>,
    pub gateway: Vec<NetAddress>,
    pub net_mask: Vec<NetAddress>,
    pub dns_servers: Vec<NetAddress>,
    pub dhcp_server_i_p: NetAddress,
    pub lease_duration: i32,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.EthernetIfaceConfigInner")]
#[derive(Clone)]
pub struct EthernetIfaceConfig {
    pub iface: String,
    pub ipv4_info: IpInfo,
    pub ipv6_info: IpInfo,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.InterfaceConfigurationInner")]
#[derive(Clone)]
pub struct InterfaceConfiguration {
    pub mode: IPSetMode,
    pub ip_addr: String,
    pub route: String,
    pub gateway: String,
    pub net_mask: String,
    pub dns_servers: String,
    pub http_proxy: Option<HttpProxy>,
    pub mode_ipv6: Option<IPSetMode>,
}

#[ani_rs::ani(path = "@ohos.net.ethernet.ethernet.EthernetDeviceInfosInner")]
#[derive(Clone)]
pub struct EthernetDeviceInfos {
    pub iface_name: String,
    pub device_name: String,
    pub connection_mode: DeviceConnectionType,
    pub supplier_name: String,
    pub supplier_id: String,
    pub product_name: String,
    pub maximum_rate: String,
}