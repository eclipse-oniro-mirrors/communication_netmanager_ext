# netmanager_ext 历史高危修复台账（historical-failures）

> 组件 `@ohos.netmanager_ext` | subsystem `communication` | 崩溃/竞态任务先读本文，再看 [state-machine-concurrency.md](state-machine-concurrency.md)
> 每个条目＝真实 git hash + 现象/根因/修复落点/验证要点。**同区域再改动时必须复跑对应验证，禁止只改代码不复验。**

## 1. 失效模式 TOP 排行（ext 特化）

| 排名 | 失效模式 | 历史案例 | 热点文件 |
|---|---|---|---|
| TOP1 | 并发/竞态/UAF/ABBA 死锁 | 2dd7ac1、30cd0bb、4e24608 | `networkshare_tracker.cpp`、`ethernet_management.cpp`、`networkvpn_service.cpp` |
| TOP2 | 空指针/判空缺失 | f5cc878、ec54b35 | `router_advertisement_daemon.cpp`、`networkshare_upstreammonitor.cpp` |
| TOP3 | 内存泄漏（异常分支/报文解析） | 51e8b7d、23c57cd | `mdns_packet_parser.cpp`、ethernetclient/mdnsclient Parcel 4 文件 |
| TOP4 | SA/进程崩溃恢复状态错误 | 5842ca2、4f6fff0、124a016 | `networkshare_service.cpp`、`networkvpn_service.cpp`、`networkvpn_client.cpp` |
| TOP5 | 调用方身份校验顺序 | VPN EDM 区（`networkvpn_service.cpp:1068-1069`） | `networkvpn_service.cpp` |

## 2. 台账（按 hash）

### 2dd7ac1 — tracker 回调集合 UAF → atomic 位图
- ❌ 现象：共享客户端注册/注销并发时攻击 `clientRequestsVector_` 容器，UAF 崩溃。
- 根因：容器非线程安全，多回调线程并发读写。
- ✅ 修复落点：`networkshare_tracker.cpp`，容器改 `clientRequestsBitMask_` 位图 + atomic 访问。
- 验证要点：并发注册/注销回调压测必须通过；后续动 tracker 任何成员先想线程域。

### f5cc878 — RA 守护 mac 空指针
- ❌ 现象：网络共享偶现 crash，mac 地址空指针。
- 根因：RA 守护在 mac 未就绪窗口即被使用。
- ✅ 修复落点：`services/networksharemanager/include/router_advertisement_daemon.h` + `src/router_advertisement_daemon.cpp`（判空后再用）。
- 验证要点：共享开启瞬间读写 mac 的时序用例。

### 30cd0bb — 以太网配置 ABBA 死锁
- ❌ 现象：配置线程互锁，`ethernet_management.cpp` 两把锁交叉获取。
- 根因：锁序不一致（A→B 与 B→A 并存）。
- ✅ 修复落点：`services/ethernetmanager/src/ethernet_management.cpp`（1131 行红区）统一锁序。
- 验证要点：并发 set 配置（IP 模式/使能）压测不得卡死。

### 4e24608 — `setVpnPidMap_` 并发写竞态
- ❌ 现象：VPN 开关并发时 pid 映射表写坏。
- ✅ 修复落点：`networkvpn_service.cpp` 加锁/原子化。
- 验证要点：VPN 连续开关与多调用方并发用例。

### 51e8b7d — mDNS UDP �畸形报文注入内存泄漏
- ❌ 现象：构造畸形 UDP 报文可注入导致泄漏。
- 根因：解析器未先校验长度即拷贝。
- ✅ 修复落点：`services/mdnsmanager/src/protocol/mdns_packet_parser.cpp`（先校验后拷贝），**并配套新增 unittest**（`mdns_protocol_test`）。
- 验证要点：`mdns_protocol_test` + 畸形报文 fuzz 通过；同类解析改动照抄"先校验后拷贝"。

### 4f6fff0 — VPN 崩溃后子进程未清理
- ❌ 现象：service 崩溃后遗留 VPN 守护子进程。
- ✅ 修复落点：`networkvpn_service.cpp` 子进程清理路径。
- 验证要点：kill service 后验证无残留子进程、再次建链正常。

### 5842ca2 — crash 恢复后已关闭热点被重新打开
- ❌ 现象：进程 crash 恢复后，无连接（原本自动关闭）的热点又被打开。
- 根因：恢复路径按残留状态重建共享，未判断自动关闭语义。
- ✅ 修复落点：`networkshare_service.cpp` + `networkshare_tracker.cpp` 恢复分支。
- 验证要点：crash 恢复后共享状态与预期一致；与 TOP4 组合看 [state-machine-concurrency.md](state-machine-concurrency.md)。

### ec54b35 — upstream 回调空指针
- ❌ 现象：上行回调崩在 null 检查缺失。
- ✅ 修复落点：`networkshare_upstreammonitor.cpp` 共 4 处判空（:115/:178/:187/:196）。
- 验证要点：上游网络快速切换/断开时共享不崩。

### 23c57cd — IPC 序列化异常分支内存泄漏
- ❌ 现象：Parcel 异常分支泄漏。
- ✅ 修复落点：`frameworks/native/ethernetclient/src/{configuration_parcel_ipc,interface_configuration,mac_address_info}.cpp`、`frameworks/native/mdnsclient/src/mdns_service_info.cpp`。
- 验证要点：异常报文/坏 Parcel 输入下无泄漏；写 `Marshalling`/`Unmarshalling` 时每个提前 return 分支都要释放。

### 124a016 — VPN client SA 重启后失联
- ❌ 现象：service SA 重启后 client 不再收事件。
- 根因：client 未按 `OnAddSystemAbility` 重新订阅。
- ✅ 修复落点：`frameworks/native/netvpnclient/src/networkvpn_client.cpp`（`SubscribeSystemAbility:153`/`OnAddSystemAbility:167`）。
- 验证要点：重启 SA 后回调仍然可达。

### DTS2026121027981 — mDNS discovery 回调无上限注册 + GC 不注销（CWE-400）
- ❌ 现象：反复 `createDiscoveryService` + `startSearchingMDNS` 并 GC JS 对象，服务端 `discoveryMap_`/`remoteCallback_`/`taskOnChange_` 无上限累积，`remoteCallback_` 非空使 `MDnsService::OnIdle` 拒绝卸载；绕过 client 直连 IPC 亦可刷注册。
- 根因：JS finalizer 只删本地实例不调 `StopDiscoverService`；服务端无条件靠调用方 cb 计数；失败注册也入 `remoteCallback_`。
- ✅ 修复落点：`services/mdnsmanager/src/mdns_service.cpp`（按 (uid,serviceType) 覆盖 + uid 级 type 配额 `MDNS_MAX_DISCOVERY_TYPES_PER_UID=64` + 失败注册不滞留 + `RemoveClientDeathRecipientNoUnload`）、`mdns_manager.cpp`（`EraseDiscoverService`）、`mdns_protocol_impl.cpp`（`StopCbMapSilently`）；`frameworks/native/mdnsclient/src/mdns_client.cpp`（进程内按 type 统一代理 + 本地扇出 + 2204003/2204002 语义本地保持）；`frameworks/js/napi/mdns/src/mdns_module.cpp`（finalizer 补 `StopDiscoverService`）。
- 验证要点：`mdns_manager_test` 新增 `DiscoveryOverwriteByUidTest`/`DiscoveryTypeLimitByUidTest`/`DiscoveryInvalidTypeNoTrackTest`/`StartDiscoverDuplicateTest001`、`mdns_protocol_test` 新增 `StopCbMapSilentlyTest001`；安全约束：上限执行点必须在服务端（client/NAPI 可被直连 IPC 绕过），超限采用静默覆盖/截断以避免新增错误码的兼容性问题。

### DTS2026120144433 — mDNS register 失败仍保留 RemoteObject + 无上限（CWE-400）
- ❌ 现象：`addLocalService` 注册失败仍无条件 `AddServiceDeathRecipient`，`serviceRemoteCallback_` 无容量上限；伪造 `context.appInfo.name` 或换服务名/重复失败注册可持续累积 mdnsmanager 远端回调、阻止 `OnIdle` 卸载；同一回调重复调用还会在 `IPCObjectProxy::recipients_` 重复累积。
- 根因：`MDnsService::RegisterService` 不判断 Manager 返回值即挂 deathRecipient；register 路径缺少 discover 已有的 per-UID 配额与归属表；`MDnsProtocolImpl::Register` 在 `Announce` 失败后未回滚 `srvMap_`；napi `registerCallbackMap_` 以可伪造的 `context.appInfo.name` 为 key 且失败不清理。
- ✅ 修复落点：`services/mdnsmanager/src/mdns_service.cpp`（新增 `registerOwners_`/`registerOpMutex_` + `MDNS_MAX_REGISTER_SERVICES_PER_UID=64`；超限返回既有 `NET_MDNS_ERR_UNKNOWN` 并回发异步结果与事件，不静默成功；Manager 延迟结果通知，成功后才挂 deathRecipient，挂接失败回滚 Manager；`AddServiceDeathRecipient` 先查重再挂；`UnRegisterService` 仅在成功/终态未找到时清理 owner+deathRecipient，避免失败提前卸载）、`services/mdnsmanager/src/mdns_manager.cpp`（Register 回调结果统一通知，重复回调不同服务也回发 `HandleRegisterResult`；UnRegister 对缺失实例同步清理 registerMap）、`services/mdnsmanager/src/mdns_protocol_impl.cpp`（`Announce` 失败持锁回滚 `srvMap_`）、`frameworks/js/napi/mdns/src/contexts/{mdns_addlocalservice_context,mdns_removelocalservice_context}.cpp`（key 改为服务标识；~~上限 64、超限报错~~ 已废弃：NAPI 本地 64 上限已删除，改由服务端 per-UID 配额唯一强制；remove 成功后再删本地 observer，失败保留）、`frameworks/native/mdnsclient/src/mdns_client_resume.cpp`（resume 表上限 64）。
- 验证要点：`mdns_manager_test` 新增 `RegisterInvalidServiceNoRetainTest`/`RegisterDuplicateNoRetainTest`/`RegisterDeathRecipientDedupTest`/`RegisterOverLimitByUidTest`/`UnRegisterEraseOwnerTest`/`UnRegisterMissingInstanceConsistencyTest`/`RegisterAnnounceFailRollbackTest`；注册失败/超限/重复 callback 均验证 `HandleRegisterResult` 回执次数与错误码；锁序登记见 [state-machine-concurrency.md](state-machine-concurrency.md) §4；不新增错误码/维测事件。

### DTS2026120360935/0936/0938 — mDNS 注册失败残留与观察者 key 非单射（RPT-000505/506/508）
- ❌ 现象：`Announce` 失败后 `srvMap_` 留下不可删除记录；napi observer key 不含 port 且用分隔符拼接可碰撞，同一回调重复注册另一服务时 `registerMap_.emplace` 静默丢弃第二身份。
- 根因：`MDnsProtocolImpl::Register` 插入后未回滚；`MDnsManager::RegisterService` 未按回调校验已绑定的服务身份；napi add/remove 各自拼接非单射 key，失败不清理新建 observer。
- ✅ 修复落点：`mdns_protocol_impl.cpp`（Register 持协议锁完成插入/Announce/失败回滚 `srvMap_`，消除按 name 误删并发竞态）、`mdns_manager.cpp`（registerMutex_ 保护 + 同回调不同服务返回既有 `NET_MDNS_ERR_CALLBACK_DUPLICATED` 并回发 `HandleRegisterResult`，同服务保持原重复实例错误，成功挂接 deathRecipient 后才投递最终结果）、`mdns_addlocalservice_context.{h,cpp}`/`mdns_removelocalservice_context.cpp`（长度前缀 `MakeObserverKey` add/remove 共用；~~本地表上限 64~~ 已废弃：NAPI 本地 64 上限已删除，配额统一在 `mdns_common.h` 由服务端 per-UID 强制；remove IPC 成功后再清理 observer、失败保留）。
- 验证要点：`mdns_manager_test` 新增 `RegisterAnnounceFailRollbackTest`/`ManagerReuseCallbackDifferentServiceRejectedTest`/`ManagerReuseCallbackSameServiceKeepErrorTest`；不新增错误码/维测事件。

### DTS2026120360989 — mDNS 发现按 serviceType 共享状态互清（RPT-000572）
- ❌ 现象：两个客户端发现同一 serviceType，任一 `StopDiscoverService` 会清除共享的浏览数据与事件任务，另一客户端丢失后续 found/lost 通知。
- 根因：`nameCbMap_` 每 type 只存单回调、`taskOnChange_`/`browserMap_` 生命周期与单回调绑定。
- ✅ 修复落点：`mdns_protocol_impl.{h,cpp}`（`typeCallbacks_` 收敛为唯一多订阅者集合与共享 `NotifyBrowserChanges`，按回调移除 `StopCbMapSilentlyCollectForCallback`，删除旧 `nameCbMap_` 双轨（`StopCbMap` 保留为整 type 清理入口））、`mdns_manager.cpp`（Stop/Erase 按回调清理，仅最后订阅者离开才清 type 状态；Restart 按 type 去重后重订阅）。
- 验证要点：`mdns_manager_test` 新增 `MultiSubscriberDiscoveryIsolationTest`；不改变公开发现 API。

### DTS2026120360990 — mDNS 入站响应任意记录名扩张 cacheMap_（RPT-000573）
- ❌ 现象：未认证同链路 mDNS response 的 SRV/TXT/A/AAAA 记录名可任意创建 `cacheMap_` 持久条目，无总量上限。
- 根因：`ProcessAnswerRecord` 仅做反向排除，`Update*` 直接 `cacheMap_[name]` 默认插入，且缺少 TTL 过期清扫与响应记录准入。
- ✅ 修复落点：`mdns_protocol_impl.{h,cpp}`（`ProcessAnswer` 先收集报文内 PTR 实例/SRV host 域用于顺序无关准入；`ProcessAnswerRecordInternal` 按 `config.topDomain`、活跃 browser/待解析/已注册 host 作用域、TXT 单条上限、TTL=0 防护与 `MDNS_MAX_CACHE_ENTRIES=4096` 控制增长；`IsCacheEntryUsableLocked` 排除 REMOVE/DEAD/TTL=0 僵尸/过期条目，`KillCache` 必清 REMOVE，`Browse` 周期清理过期及超时 pending 占位，Resolve 路径纳入容量上限；`StopCbMapSilentlyCollectForCallback` 未实际移除时不返回 lost 数据，NotifyServiceLost/KillCache 通知移出协议锁）。
- 验证要点：`mdns_manager_test` 新增 `ProcessAnswerRecordAdmissionTest`/`CacheAdmissionHygieneTest`/`AnswerRecordAdmissionBranchCoverageTest`；容量上限静默丢弃不新增错误码。

### DTS2026120360992 — mDNS 空 QNAME 全匹配放大响应（RPT-000574）
- ❌ 现象：空 QNAME 经 `EndsWith(elem.first, name)` 匹配 `srvMap_` 全部服务，按 `qdcount*|srvMap_|` 放大响应构造与序列化。
- 根因：解析器未拒绝空 QNAME，`ProcessQuestionRecord` 用后缀匹配替代精确 serviceType 匹配，且响应无记录数/字节上限。
- ✅ 修复落点：`mdns_packet_parser.cpp`（拒绝空 QNAME；parser 每 section 256 上限为 HEAD 既有，本轮不改其值）、`mdns_protocol_impl.cpp`（`qdcount==0` 返回、空名防护、PTR/ANY 按 `Decorated(Result.serviceType)` 精确匹配、响应总记录上限对齐 parser 的 256 与 mDNS 报文 9000 字节上限，使用无压缩 wire-size 估算避免每条记录整体 `ToBytes()` 的 O(n²) 构造，仅成功追加记录才推进 phase）、`mdns_socket_listener.cpp`（`RECV_BUFFER` 提升到 9000 与发送上限对齐，复用接收缓冲，`recvmsg` 检查 `MSG_TRUNC` 丢截断包）。
- 验证要点：`mdns_manager_test` 新增 `EmptyQNameRejectedTest`/`ProcessQuestionExactMatchTest`/`QuestionLimitBranchCoverageTest`；正常同类型多服务应答按字节/记录上限截断不超发。

### MDnsClientFuzzTest 卡死 — 控制管道阻塞写导致 AddTask 永久阻塞
- ❌ 现象：`MDnsClientFuzzTest` 运行一段时间后停留在 `MDnsManager::RegisterService -> MDnsProtocolImpl::AddTask`，长时间无进展（slow unit 记录 600s，进程无 listener 线程）。
- 根因：`MDnsSocketListener` 的 `ctrlPair_` 用阻塞 `SOCK_STREAM` socketpair 创建，`TriggerRefresh()` 直接阻塞 `write(1B)`；`Register` 在校验前不启动 listener，非法注册仍经 Manager `AddTask(..., atonce=true)` 写入刷新字节，listener 未启动无人消费，socket 发送缓冲写满后主线程永久阻塞（AddTask 末尾尾调用写管道，栈上表现为停在 AddTask）。
- ✅ 修复落点：`mdns_socket_listener.cpp`（`ctrlPair_` 两端置 `O_NONBLOCK`，创建/`InitFdFlags` 失败关闭并置 -1；`Start/Run` 检查非法 fd 不再 `FD_SET(-1)`，析构关闭 ctrlPair fd；`TriggerRefresh` 非阻塞写，满管道表示已有 pending 刷新直接返回，绝不阻塞调用方）、`mdns_protocol_impl.cpp`（`Register` 入口先 `listener_.Start()`，保证非法/重复注册的回调结果任务也能被 listener 消费，避免队列无界累积）。
- 验证要点：`mdns_manager_test` 新增 `TriggerRefreshWhenListenerStoppedTest`（listener 停止时高频写刷新不再阻塞）；`mdns_manager_test`+`mdns_protocol_test` 全过；`MDnsClientFuzzTest` 完整 300s 运行正常退出。

### mDNS Start/Stop 发现竞态泄漏与合并订阅不回放缓存（NetworkManagerMdnsTest OnServiceFound0100 超时）
- ❌ 现象：`testTelephonyNetManagerOnServiceFound0100` 等 `serviceFound` 70s 超时；前序 `StopSearchingMDNS0100` 同步连调 `startSearchingMDNS(); stopSearchingMDNS();` 后，mdnsmanager 侧 `browserMap_` 残留且每 2s 空轮询。
- 根因：`MDnsClient::StartDiscoverService` 在 IPC 返回后才插入 `DiscoveryRegistry.entries`，`StopDiscoverService` 不取同一 per-type 锁，抢先查 registry 返回 `2204002 CALLBACK_NOT_FOUND` 导致服务端发现会话泄漏；后续同 serviceType 的 `StartDiscoverService` 命中本地已有 entry 直接返回，不触发服务端 `DiscoveryFromCache`，已处于 LIVE 的发现结果也不会再推动 `HandleServiceFound`，新回调永久收不到事件。
- ✅ 修复落点：`frameworks/native/mdnsclient/src/mdns_client.cpp`（Start 先占位 `STARTING` entry，IPC 失败回滚；Stop 命中 `STARTING/STOPPING` 通过 registry cv 等待，IPC 全程不持 registry/dispatcher 锁，移除 dead restore 分支；`MDnsDiscoveryDispatcher` 缓存 found/lost 状态，事件与 replay 入队后单线程 drain，锁内只改状态/快照回调，调用 callback 前校验仍注册以支持回调内 Stop 中断；SA 死亡清空 foundServices_ 缓存避免旧服务回放）。
- 验证要点：`mdns_manager_test` 新增 `StartStopDiscoverRaceTest001`（阻塞 mock IPC 重现 Start/Stop 竞态）、`StartDiscoverReplayFoundTest001`（同类型第二订阅者收到既有 found，后续 lost 同步）与 `StartDiscoverReplayReentrantStopTest`（replay 回调内 Stop 中断后续回放）；XTS `NetworkManagerMdnsTest` 全量复跑。

### mDNS 合并发现订阅不补发当前服务（静态 XTS OnServiceFound 偶发超时）
- ❌ 现象：静态 XTS `testTelephonyNetManagerOnServiceFound_static_0100` 单独跑可通过、与前面用例连续跑时偶发 70s 超时；`testTelephonyNetManagerOnServiceLost_static_0100` 必现超时。
- 根因：2026-12-21 引入共享 discovery dispatcher 后，同进程同 serviceType 新回调仅挂到现有 dispatcher，只收未来事件；前序用例遗留 active discovery 且服务已 discovered 时，新回调在 FOUND 之后才加入，错过事件且服务端不重放。另静态用例自身存在历史时序问题（2026-10-26 引入）：`OnServiceLost_static_0100` 先 200ms stop 再 3s remove，导致发现已停止后收不到 lost；该用例属非兼容性用例修改范围，XTS 用例保持不修改。
- ✅ 修复落点：`frameworks/native/mdnsclient/src/mdns_client.cpp`（`MDnsDiscoveryDispatcher` 新增 `knownServices_` 快照上限 256，FOUND/LOST 成功事件入队时更新/删除；`AddCallback` 在 `stateMutex_ -> registry.mutex` 下原子注册并捕获快照，向新回调补发当前 live found，不补发 lost；replay 走有序 `eventQueue_` 且溢出时优先保留、不驱逐旧回调数据事件）；XTS 用例未修改，仅修复产品侧订阅补发行为。
- 验证要点：`mdns_manager_test` 154/154（新增 `StartDiscoverReplayLatestPayloadTest`/`StartDiscoverReplayReentrantAttachTest`/`StartDiscoverReplayQueuedLostBeforeAttachTest`/`StartDiscoverReplayPartialStopTest`，更新 `StartDiscoverReplayFoundTest001`）；`mdns_protocol_test` 7/7；`MDnsClientFuzzTest` 1/1；静态 XTS `ActsNetworkMgrMdnsStaticTest;ActsNetworkMgrMdnsNoNetStaticTest` 连续两轮 `OnServiceFound_static_0100` 通过（`OnServiceLost_static_0100` 仍因静态用例自身先 stop 后 remove 时序失败）；动态 XTS `ActsNetworkMgrMdnsTest;ActsNetworkMgrMdnsNoNetTest` 123/123。

### mDNS review 第二轮 — 锁内 IPC/回调死锁与队列/缓存资源放大修复
- ❌ 现象：client Stop 持 typeMutex 做 IPC 且 replay 持 eventMutex，遇到服务端 Stop 同步 lost 回调形成 ABBA/重入死锁；协议 `ProcessAnswer`/listener finished 持协议锁执行 `RunTaskQueue`，回调仍可能在协议锁内同步 IPC；失败/超限注册结果入无界 taskQueue 且 capture 完整 TXT；缓存无 TTL clamp/满容量不淘汰且 A 记录逐条线性扫 cacheMap，响应构造逐条 `ToBytes` O(n²)。
- 根因：网络回调路径存在“锁顺序依赖 + 锁内外部调用”，资源上限只限单条/单容器条数未限队列、总字节、TTL，admission 循环重复全表扫描。
- ✅ 修复落点：`frameworks/native/mdnsclient/src/mdns_client.cpp`（registry 仅内存锁 + 状态机/cv 串行，IPC 锁外；dispatcher 队列 drain 且回调不持 stateMutex_；回调内 Stop 安全）；`services/mdnsmanager/src/mdns_protocol_impl.cpp`（`RunTaskQueue`/`RunEventTasks` 锁内 swap、锁外执行；NotifyBrowserChanges 先 REMOVE 后 found；NotifyServiceLost/KillCache 校验 callback 可用；TTL clamp 4500s、4096 条/8MB LRU 淘汰、Resolve pending 独立上限 256 且超时清 taskOnChange_、按包缓存 domain 集合替代逐条 O(N) 扫描；响应 wire-size 估算避免逐条 ToBytes；Register 限制 TXT/Announce 大小；taskQueue/event 任务上限 1024）；`mdns_socket_listener.cpp`（Start 返回失败、复用 9000 接收缓冲）；`mdns_service.cpp`（UnRegister 同一 registerOpMutex_ 内清理 deathRecipient，Unload 仍锁外）。
- 验证要点：`mdns_manager_test` 覆盖 `CacheTtlClampAndPendingResolveLimitTest`/`TaskQueueAndListenerFailureBoundTest` + 既有 140 UT；`MDnsClientFuzzTest` 300s + CFI 回归；锁序登记见 [state-machine-concurrency.md](state-machine-concurrency.md) §4。

### mDNS review 第三轮 — 过期缓存续命/队列上限/resume 竞态/NAPI 事件顺序修复
- ❌ 现象：过期缓存被 Resolve 刷 `refrehTime` 后旧地址/端口/TXT 复活；client dispatcher 事件队列无上限；Start 写 resume 晚于 ACTIVE 导致 Stop 后记录复活；已有缓存条目更新大 TXT 绕过 8MB 且淘汰泄漏 `taskOnChange_`；第二订阅者回放 found 可能早于 `discoveryStart` 到达 NAPI。
- ✅ 修复落点：`mdns_protocol_impl.cpp`（Resolve pending 重置为 `Result{}` 并 `ttl=0`；已有条目按 delta 校验字节预算；`EraseCacheEntryLocked` 同步清 `taskOnChange_`；过期/不可用旧条目在入站更新前清理）、`mdns_client.cpp`（resume 在 `STARTING -> ACTIVE` 前写入；`eventQueue_` 256 上限 + 同服务同类型合并/淘汰旧数据事件；移除第二订阅者历史 found 回放以对齐 HEAD NAPI 语义）、`mdns_service.cpp`（新增 `registerProtocolMutex_`，协议 Register/UnRegister 在 owner 锁外执行；`registerInFlight_`/`unloading_`/`unloadCv_` 闭合卸载竞态，Unload 仍在所有锁外；删除死代码 `RemoveServiceDeathRecipient`）、`mdns_manager.cpp`（`registerMutex_` 覆盖查重/协议注册/入表，结果回调走 `criticalTaskQueue_`）、`mdns_protocol_impl.{h,cpp}`（新增 `criticalTaskQueue_` 承载控制面结果/查询，避免数据面队列满丢弃回调；`AddEvent`/缓存淘汰同步清 `taskOnChange_`）、`mdns_addlocalservice_context.cpp`（observer key 恢复 `bundleName` 长度前缀隔离）、`mdns_callback_observer.{h,cpp}`（NAPI observer 在 `EmitStartDiscover` 前缓存 found/lost，先投递 start 再 flush pending）。
- 验证要点：`mdns_manager_test` 新增 `ExpiredResolveDoesNotReturnStaleDataTest`/`ExistingCacheEntryTxtBudgetTest`，`StartStopDiscoverRaceTest001` 断言 resume 清理；全量 142/142 UT + `MDnsClientFuzzTest` 300s 回归。

### mDNS review 第四轮 — NAPI 事件丢失/缓存浏览器脱节/卸载竞态/锁区间修复
- ❌ 现象：未注册 `serviceStart` 监听时启动窗口缓存的 found/lost 被丢弃；Stop 后迟到事件误缓存；缓存 prune/evict 后 browser LIVE 结果重复 found 或误报 lost；client 事件队列满合并保留旧 payload；OnIdle 与 Register/UnRegister 存在卸载 TOCTOU 且 `unloadCv_` 无超时；Register 持协议锁执行 Announce。
- ✅ 修复落点：`mdns_callback_observer.{h,cpp}`（STOPPED/STARTING/RUNNING 状态机 + `BeginStartDiscover`，无 serviceStart 监听仍 flush pending，Stop 失败保持 RUNNING）、`mdns_exec.cpp`（IPC 前置 STARTING）、`mdns_protocol_impl.{h,cpp}`（browser probeAddr/probePort 不暴露 NAPI，cache 缺失走 probe 连通性；NotifyBrowserChanges 仅 ADD/REFRESH 报 found；Register/UnRegister Announce 移出协议锁，Register 按 generation 回滚）、`mdns_client.cpp`（队列合并更新最新 serviceInfo）、`mdns_service.{h,cpp}`（`lifecycleMutex_` + `activeOps_`/`unloading_` + 1s 有界等待；OnIdle 原子置 unloading 再复核回调表；Register/UnRegister/Start/Stop/Resolve 统一进出计数）、单测新增 `BrowserCacheEvictionConsistencyTest`/`DiscoveryEventQueueCoalesceLatestPayloadTest`。
- 验证要点：`mdns_manager_test` + `mdns_protocol_test` 144/144 UT、`MDnsClientFuzzTest` 300s 回归。

### mDNS review 第五轮 — Start 失败 flush/事件合并乱序/卸载统一/分包准入/64 口径修复
- ❌ 现象：observer Start 失败仍 flush pending，重复/并发 Start 丢事件；client 队列跨事件合并导致 FOUND/LOST 倒序；旧 dispatcher 事件可串入新会话；显式 UnRegister/Stop 卸载未检查 activeOps 与其他回调表；分包/乱序响应被准入丢弃；Pending resolve 被 cache 淘汰无回调；probe host 切换保留旧地址；NAPI add/remove 同 key 复用待删除 observer；注册失败通知复制整份大 TXT；NAPI 本地 64 上限与 service per-UID 口径不一致。
- ✅ 修复落点：`mdns_callback_observer.{h,cpp}` + `mdns_exec.cpp`（startGeneration/token，仅成功 owned session flush，失败清 pending）；`mdns_client.cpp`（仅队尾相邻合并、dispatcher 身份/状态校验、Stop 清队列）；`mdns_service.{h,cpp}`（`TryUnloadIfIdle` 统一 OnIdle/UnRegister/Stop，checks 全部回调/归属表与 activeOps）；`mdns_protocol_impl.{h,cpp}`（按记录类型/实例名校验准入并放宽分包/乱序；`probeHost` 切换清旧 probeAddr；`pendingResolveCallbacks_` 淘汰时补 TIMEOUT 错误；`MaybePruneExpiredCacheLocked` 限频）；`mdns_manager.cpp`（错误通知剔除 TXT）；`mdns_addlocalservice_context.*`/`mdns_removelocalservice_context.*`/`mdns_exec.cpp`（remove-pending key 集合，add 不复用待删 observer，失败清 pending）；`mdns_common.h` 集中 per-UID 配额常量并删除 NAPI 本地 64 上限。
- 验证要点：新增 `SplitPacketAndTypeAdmissionTest`/`PendingResolveEvictionNotifiesErrorTest`，并扩展缓存 probe/队列 payload 用例；144+ UT 与 Fuzz 回归。

### mDNS review 第六轮 — Discovery 回滚/Resolve 双回调/pending-remove 身份/有序 uv 派发/分包待定 host/锁外探测/卸载窗口
- ❌ 现象：`MDnsManager::StartDiscoverService` 在 `listener_.Start()` 失败后未回滚 `discoveryMap_`，留下幽灵回调；Resolve 成功任务入队后才摘 pending，窗口内 cache 淘汰会再投递 TIMEOUT；`removingCallbackKeys_` 以裸 key 清除，交错 add/remove 会误清后一次删除标记；NAPI `EmitByUv` 多 work 完成不保证 FIFO；任意活跃 browse 会放行所有 `.local` A/AAAA 直接进缓存；`Browse()` 持协议锁做最长 8×1s 阻塞 connect；OnIdle 卸载窗口新请求等待 1s 后报 UNKNOWN；Register 先启动 listener 再校验非法参数。
- ✅ 修复落点：`mdns_manager.cpp`（Discovery 失败按 cb+serviceType 回滚 discoveryMap）；`mdns_protocol_impl.{h,cpp}`（成功结果入队前立即 RemovePendingResolveCallback；A/AAAA 未知 host 进有界 64 条/10s `pendingHostRecords_`，仅后续 SRV 关联时 Promote 到 cacheMap_，否则过期丢弃；`Browse()` 锁内快照候选、锁外 IsConnectivity、回锁按 refrehTime 复核；`IsServiceInstanceNameLocked` 复用；Register 先校验参数再 Start listener）；`mdns_addlocalservice_context.{h,cpp}` / `mdns_removelocalservice_context.cpp` / `mdns_exec.cpp`（removingCallbackKeys_ 存 observer 身份指针，仅匹配身份才清标记/删 map）；`mdns_callback_observer.{h,cpp}` + `mdns_instances.{h,cpp}` + `mdns_module.cpp`（~~MDnsDiscoveryInstance 保存 napi_env，observer 用单一 uv work + 内部 FIFO 队列按序派发 start/pending/found/lost/stop，uv 调度失败清理上下文~~ 已废弃：后续按评审意见回退为直接 `EventManager::EmitByUv`，保留 startGeneration/token 与 pending 状态机，移除 EnqueueDispatchEvent/uv 派发队列与 napi_env 传递）；`mdns_service.{h,cpp}`（~~TryEnterOperation 仅等待短检查窗口并取消本地 unloading gate，显式卸载前复核 unloading/activeOps~~ 已废弃：已回退整套 TryEnterOperation/activeOps_/unloading_/unloadChecking_ 门禁，改为 IsIdleForUnload 检查四张表；StopDiscoverService 入口校验 callback 保留）；NAPI 本地 64 上限删除后的文档口径修正。
- 契约说明：Stop 时 client 过滤 lost 与 HEAD 行为等效（HEAD 在 IPC 前已移除 registry entry），不按 review 误判改回；mDNS 精确 PTR/ANY 匹配与 64 per-UID 配额为安全策略兼容例外；IPv6 方案文档不在本批实现。
- 验证要点：新增 `ManagerDiscoveryListenerFailureRollbackTest`/`ResolveSuccessEvictionNoDoubleCallbackTest`/`PendingHostAdmissionBoundsAndTypeIsolationTest`/`RegisterInvalidArgumentBeforeListenerStartTest` 并更新分包准入断言；151 UT + Fuzz 回归。

### mDNS review 第七轮 — 刷新保留 last-known-good/TXT 报文预算/卸载死分支清理
- ❌ 现象：`ResolveInstanceFromNet`/`ResolveFromNet` 直接 `entry = Result{}` 清空旧字段，部分应答/刷新场景丢失 domain/port/addr/txt 并可能等到超时；`Register` 仅校验 TXT<=8900 但 Announce PTR+SRV+TXT 超 9000 时才返回 `NET_MDNS_ERR_SEND`；`TryEnterOperation` 恒返回 true 且注释宣称可取消 SAMgr 卸载；uv 派发失败后事件滞留；Remove context 解析后未执行时 removing marker 残留。
- ✅ 修复落点：`mdns_protocol_impl.{h,cpp}`（刷新仅清 DEAD/REMOVE，LIVE/REFRESH 保留字段并置 ttl=0/state=ADD 保证未刷新前不可用；新增 `IsAnnouncePayloadWithinLimit` 在 Register 提前按真实 Announce 序列化大小返回 ILLEGAL_ARGUMENT）；`mdns_service.{h,cpp}`（TryEnterOperation 改 void、清理死分支与误导注释，卸载窗口保持历史兼容行为不新增错误）；`mdns_callback_observer.cpp`（uv 失败清派发队列）；`mdns_removelocalservice_context.{h,cpp}`（析构按 observer 身份兜底取消 marker）。
- 范围说明：P0-1 Stop lost 非 HEAD 回归不改回；IPv6 方案文档忽略，family/连通性为 HEAD 既有不混入；性能热点优化按要求不做。
- 验证要点：`ResolveRefreshPreservesLastKnownFieldsTest`/`RegisterTxtPayloadBoundaryTest` 并更新过期刷新用例；153 UT + Fuzz 回归。

## 3. 沉淀规则（红线）

- ⛔ 禁止删除/注释失败测试让构建变绿；新修复**必须**带上可复现用例（51e8b7d 是样板）。
- ⛔ 红区文件改动（`networkvpn_service.cpp` 2960 行、`networkshare_tracker.cpp` 1755 行、`ethernet_management.cpp` 1131 行）必须绑定 §2 对应验证再合入。
- ⚠️ 回退某修复前先回读本表对应条目，确认不会复现原始缺陷；回退后必须把失效模式回写本表（参照 netstack 25bd2e61 案例格式：hash + 现象 + 根因 + 教训，**只增不删**）。
- ⚠️ 崩溃恢复类改动（TOP4）必须在 crash 注入场景下验证，禁止只跑正常路径。

## 关联知识

- 并发模式细则：[state-machine-concurrency.md](state-machine-concurrency.md)
- 验证命令与测试实名：[../verify/build-and-test.md](../verify/build-and-test.md)
- 现象快查入口：[../routing/task-routing.md](../routing/task-routing.md) §2

## 适用场景

- 排查崩溃/竞态/泄漏前，先查本表是否已有同形案例；
- 评审红区文件 MR 时按 §1 排行核对风险；
- 回退或重构历史修复区时，用作回归清单。
