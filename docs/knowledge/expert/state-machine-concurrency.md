# netmanager_ext 状态机与并发约束（state-machine-concurrency）

> 组件 `@ohos.netmanager_ext` | subsystem `communication` | 失效案例背景见 [historical-failures.md](historical-failures.md)
> ext 的崩溃大户不在协议栈而在**共享状态机的并发**与**SA 崩溃恢复**：本文是动这些区域前的强制读。

## 1. 并发域总图（谁在碰共享状态）

```
IPC Binder 线程（各 SA 请求）
事件回调线程（WiFi/蓝牙/USB 状态回调、DHCP 回调）
SA 恢复路径（OnAddSystemAbility / OnRemoveSystemAbility）
             │
             ▼
  NetworkShareService ─► NetworkShareTracker（请求方位图）
        │                       │
        ▼                       ▼
  主状态机（NAT/转发） ─► 子状态机（WIFI/USB/BT × 每下游口一实例）
        │                       │
        ▼                       ▼
  upstreammonitor ◄── 上游网络事件（netconn 回调经 base 代理）
```

⚠️ 任一竖列都可能在多线程同时进入；写成员前必须先回答"这条路径有几个并发入口"。

## 2. 主/子状态机模式（share 域核心）

- 两层职责：主状态机管 NAT/内核转发级开关（`EnableNat:280`/`:290`、`IpEnableForwarding:363`、`DisableNat:399`/`:401`）；子状态机按 `SharingIfaceType` 各自驱动（WIFI 复用 `wifi_hotspot.h:35`、热点模式 `:518`、DHCP `:954`/`:977`；USB=RNDIS；BT=PAN）。
- **对称规则**：`EnableNat`/`DisableNat`、`IpEnableForwarding`/关闭转发必须严格成对；只开不关＝泄漏残留内核规则（对照 `main_statemachine.cpp` 现有对称写法）。
- **幂等规则**：状态切换回调可能重入（热点快速开/关、USB 反复插拔），状态迁移必须幂等——同一事件连续到达两次不得二次起守护/二次改 NAT。
- `FAKE_DOWNSTREAM_IFACENAME`（`networkshare_main_statemachine.cpp:31`）：无真实下行口时的占位名，恢复逻辑依赖它判断"曾经的下游"；⚠️ 禁止把它当真实网卡名下发内核。
- crash 恢复（5842ca2）：恢复路径重建共享前必须核对"crash 前是否已自动关闭"，禁止盲按残留状态重开热点。

## 3. tracker 位图模式（TOP1 UAF 的答案）

- ❌ 教训（2dd7ac1）：容器 `clientRequestsVector_` 并发读写 → UAF。
- ✅ 现状：`networkshare_tracker.cpp` 用 `netshareRequester_`/`clientRequestsBitMask_` 位图 + atomic 访问。
- 规则：tracker 成员**只允许 atomic/锁保护访问**；新增请求方类型先扩位图位，禁止再引入无保护容器。

## 4. 锁纪律（ABBA 防线）

- ❌ 教训（30cd0bb）：`ethernet_management.cpp` 两把锁交叉获取 → 死锁。
- 规则：
  1. 单对象优先单锁；跨对象操作按**固定全局锁序**（建议：service 层锁 → management 锁 → 设备状态锁）。
  2. 锁内动作只做内存操作；⛔ 禁止锁内调 IPC/等待回调（易升级为分布式死锁）。
  3. 新增锁时必须在本文登记锁序，评审按 §1 并发入口核对。
  4. mDNS service 锁序（DTS2026120144433 + review 第三轮）：协议注册/注销由独立 `registerProtocolMutex_` 串行，禁止持 `registerOpMutex_` 调 Manager/协议/Announce；`registerOpMutex_ -> serviceRemoteMutex_` 仅做短内存临界区；`registerOpMutex_` 只保护 owner/deathRecipient/inFlight/unloading 状态，`UnloadSystemAbility` 等 IPC 必须在释放 service 锁与 protocol 锁之后调用；~~`OnIdle` 与显式卸载统一 `TryUnloadIfIdle`：在 `lifecycleMutex_` 内检查 `activeOps_`（显式路径允许当前操作自身）并先置 `unloading_` 再统一复核 discovery/register 回调与 owner 表，任一非空则回滚；Register/UnRegister/Start/Stop/Resolve 统一 `TryEnterOperation/LeaveOperation`~~ 已废弃：已回退 `TryEnterOperation/activeOps_/unloading_/unloadChecking_` 生命周期门禁；当前 `OnIdle` 与清理后的显式卸载均直接调用 `IsIdleForUnload()` 依次检查 `remoteCallback_`/`discoveryOwners_`/`registerOwners_`/`serviceRemoteCallback_` 四张表，全空才卸载；per-UID 配额常量统一放 `mdns_common.h`，服务端是唯一强制点，NAPI 不再维护独立的 64 本地表上限；Discovery 失败时 `MDnsManager::StartDiscoverService` 按 cb+serviceType 回滚 `discoveryMap_`；Resolve 成功结果入队前立即摘除 pending，避免入队窗口淘汰触发 TIMEOUT 双回调；`MDnsProtocolImpl::Register/UnRegister` 的 Announce/sendto 在协议锁外执行，Register 回滚按 generation 校验只删本次插入；`MDnsManager::RegisterService` 在 `registerMutex_` 内完成查重/协议注册/入表，结果回调走 `criticalTaskQueue_`。
  5. mDNS 协议锁序（DTS2026120360989）：`MDnsManager::discoveryMutex_` 不得在持锁期间调用协议层（先拷贝再释放锁）；协议层 `MDnsProtocolImpl::mutex_` 内可见 `IsAvailableCallback` 取 `discoveryMutex_`，故有效嵌套仅 `discoverOpMutex_ -> discoveryMutex_` / `discoverOpMutex_ -> protocol mutex_` 与 `protocol mutex_ -> discoveryMutex_`，禁止出现 `discoveryMutex_ -> protocol mutex_`。
  6. mDNS listener 控制管道纪律（MDnsClientFuzzTest 卡死）：`MDnsSocketListener::ctrlPair_` 必须 `O_NONBLOCK`，`TriggerRefresh()` 禁止阻塞写（满管道 = 刷新已 pending 直接返回）；`MDnsProtocolImpl::Register` 入口必须先 `listener_.Start()`，保证非法/重复注册的回调结果任务有人消费，避免无 listener 时 taskQueue 与控制管道累积阻塞。构造/`InitFdFlags` 失败必须关闭 fd 并置 -1，`Start/Run` 对非法 fd 直接返回，析构关闭 ctrlPair；`RECV_BUFFER` 与响应上限对齐并检查 `MSG_TRUNC`。
  7. mDNS Client 订阅/回放锁序（Start/Stop 与 replay 竞态修复）：`DiscoveryRegistry::mutex` 只保护内存 entry；Start/Stop 的 IPC 必须在锁外执行，通过 `STARTING/ACTIVE/STOPPING` 状态 + `registry.cv` 等待串行，禁止持锁做 IPC；resume 记录必须在 `STARTING -> ACTIVE + notify_all` 之前写入，避免 Stop 清 resume 后被 Start 写回复活；dispatcher 的内部锁序仅为 `stateMutex_ -> DiscoveryRegistry::mutex`，事件/回放入队后由单线程队列 drain，`stateMutex_` 内不得调用任何回调（回调重入 Stop 时服务端可能同步回发 lost）；队列 drain 每条事件前必须校验 callback 仍在 registry（Stop 返回后不再回调）；dispatcher `eventQueue_` 上限 256（满时同服务同类型合并并更新为最新 serviceInfo/淘汰旧数据事件）；dispatcher 维护 `knownServices_` 当前 live 快照（上限 256，仅成功的 FOUND/LOST 事件在入队时更新/删除，超限淘汰最旧，不随队列 coalesce/drop 丢失）；新订阅者在 `stateMutex_ -> DiscoveryRegistry::mutex` 下原子完成“注册 + 快照捕获 + replay 入队”，仅向新回调按发现顺序补发当前 live found（不补发 lost、不重复通知旧回调），replay 事件走同一有序队列且不驱逐其他回调的待投递事件；~~新订阅者不接收历史 found 回放（保持 HEAD NAPI 语义）~~ 已废弃：2026-12-25 起按新语义补发当前 live 服务；`MDnsDiscoveryObserver` 用 STOPPED/STARTING/RUNNING 状态机 + startGeneration/token，在 STARTING 窗口缓存 found/lost（上限 256），仅成功且拥有当前 session 的 Start flush pending，失败/重复/过期 session 只投递 start 错误；未监听 serviceStart 也必须 flush pending；dispatcher 查表必须校验 `entry.dispatcher == this` 且非 STOPPING，Stop 清旧队列；事件合并仅允许队尾相邻同类，保持 FOUND/LOST 相对顺序。
  8. mDNS 协议回调纪律（入站缓存修复）：`MDnsProtocolImpl::RunTaskQueue`/`RunEventTasks` 仅在锁内交换任务列表，释放 `mutex_` 后执行任务；`NotifyBrowserChanges`/`NotifyServiceLost`/`KillCache` 回调均在协议锁外执行并逐回调校验 `IsAvailableCallback`；`NotifyBrowserChanges` 先处理 REMOVE 再处理 ADD/REFRESH/缓存缺失，避免过期清理后 goodbye 误发 found；`StopCbMapSilentlyCollectForCallback` 未实际移除 callback 或结果非 LIVE/ADD/REFRESH 时不返回 lost；缓存准入 `exists` 仅认可非 REMOVE/DEAD、非过期且 TTL=0 时处于 ADD/REFRESH 的有效条目；Resolve 重置 pending 必须清空旧 ttl/addr/domain/port/txt 且 ttl=0，禁止续命过期数据；TTL 上限 4500s、A/AAAA 准入使用每包缓存 domain 集合；缓存 8MB 字节预算对已有条目更新按 delta 校验，统一 `EraseCacheEntryLocked` 清理 `taskOnChange_`；缓存 prune/evict 不清 browser LIVE 状态，NotifyBrowserChanges 仅在 ADD/REFRESH 报 found，browser Result 内部保留最近 probeHost/probeAddr/probePort（不进入 ConvertResultToInfo）供 cache 缺失时连通性保活，SRV host 变更时清空旧 probeAddr；待解析 pending resolve 回调登记在 `pendingResolveCallbacks_`，缓存淘汰/清理时投递一次 TIMEOUT 错误并清掉其他 key 的同一回调；Resolve 占位独立上限 256；listener `Start()` 失败时 Register/Discovery 返回错误；`taskQueue_`（数据面）/`criticalTaskQueue_`（控制面结果与查询）/事件队列各有 1024 上限，控制面任务不被入站包队列满静默丢弃；入站准入按记录类型绑定：SRV/TXT 仅接受合法实例名并支持同包/跨包 PTR/SRV/TXT 顺序；A/AAAA 的未知 host 不再直接进 cacheMap_，仅进入有界 64 条/10s 的 `pendingHostRecords_`，后续 SRV 关联时 Promote，否则过期丢弃；host-only 条目不能注入 SRV/TXT；`Browse()` 协议锁内只快照离线候选，锁外执行 IsConnectivity，回锁按 refrehTime 复核后再判 lost；Register 失败通知剔除 TXT 后入 critical queue。
  9. mDNS NAPI 事件顺序：`MDnsDiscoveryObserver` 在 `EmitStartDiscover()` 之前缓存 found/lost（上限 256），`EmitStartDiscover` 先投递 `discoveryStart` 再 flush pending found/lost，避免服务端同步结果导致 serviceFound 早于 discoveryStart；`EmitStopDiscover` 仅在终态（成功/CALLBACK_NOT_FOUND）切 STOPPED 并清缓存，Stop 失败保持 RUNNING；NAPI observer key 保留 `bundleName` 长度前缀隔离；~~本地表上限 64~~ 已废弃（配额服务端唯一强制）；~~observer 通过单一 uv work + 内部 FIFO 队列严格按序派发 start→pending→found/lost→stop（`MDnsDiscoveryInstance` 保存 napi_env）~~ 已废弃：已回退为直接 `EventManager::EmitByUv` 派发，事件顺序依赖其提交顺序，`MDnsDiscoveryInstance` 不再保存 napi_env。
- VPN 侧同形案例：`setVpnPidMap_` 竞态（4e24608，`networkvpn_service.cpp`）——map 类成员并发写必须持锁。

## 5. SA 崩溃恢复序（TOP4 类规范）

三个历史案例给出固定的恢复检查单：

| 环节 | 规范 | 案例 |
|---|---|---|
| service 恢复 | 重建状态前核对 crash 前语义（自动关闭的不得重开） | 5842ca2 |
| 子进程资源 | service 恢复入口先清残留守护子进程再接受新请求 | 4f6fff0 |
| client 侧重订阅 | `OnAddSystemAbility` 必须重新 `SubscribeSystemAbility` 恢复订阅链 | 124a016（`networkvpn_client.cpp:167`） |

- 规则：新增任何 SA 事件订阅，必须同时写 `OnAddSystemAbility` 恢复分支（样板：`networkvpn_client.cpp:153/:162/:167`；ethernet 侧 `ethernet_service.cpp:86` 等 SA 1151 就绪再 `InitManagement:102`）。
- ⚠️ 恢复路径测试必须在 crash 注入后验证状态Checksum，禁止只跑正常路径。

## 6. 回调生命周期规则

- ⚠️ 教训（ec54b35）：`networkshare_upstreammonitor.cpp` 4 处补判空（:115/:178/:187/:196）——**回调入口全部先判空再用**，上游对象可能在回调排队期间被销毁。
- IPC 回调注册/注销（`IVpnEventCallback` 等 IDL 回调）必须成对；注销后再回调＝UAF 前兆，参照 tracker 位图管理请求方。
- 多语言侧回调（JS/Native client）经 base 仓事件机制回 JS 线程，ext 不自建线程直调回调。

## 7. 自检清单（改状态机/共享成员前逐条打勾）

1. 找出该成员的全部并发入口（IPC/事件回调/恢复路径）？——对照 §1
2. 访问是否 atomic 或持锁？锁序是否登记于 §4？
3. 状态迁移是否幂等？开/关动作是否对称？
4. 是否触碰恢复路径？crash 注入用例是否已列？
5. 回调入口是否全部判空？注册/注销是否成对？
6. 红区文件（`networkshare_tracker.cpp` 1755 行、`networkvpn_service.cpp` 2960 行、`ethernet_management.cpp` 1131 行）改动是否已绑定 [../verify/build-and-test.md](../verify/build-and-test.md) 对应测试？

## 关联知识

- 案例台账：[historical-failures.md](historical-failures.md)
- 权限与身份校验顺序：[permission-security-constraints.md](permission-security-constraints.md)
- 验证循环：[../verify/verification-loop.md](../verify/verification-loop.md)

## 适用场景

- 改动 `networkshare_*`、`networkvpn_*`、`ethernet_management`、`mdns_protocol_impl` 中任何共享成员；
- 新增状态、新增事件回调、新增 SA 订阅；
- crash 恢复路径重构评审。
