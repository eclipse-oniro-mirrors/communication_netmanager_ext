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
 * @file nettrafficfilter_tproxy_test.cpp
 * @brief UDP TPROXY 单元测试（设计说明书 §7.1 六组用例的 L1 落地）
 *
 * 用例组对应（设计说明书 §7.1）：
 *   ① golden 命令断言  → NetTrafficFilterTproxyBuilderTest
 *   ② 分配器           → TproxyResourceAllocatorTest（并发申请/释放/耗尽/复用）
 *   ③ 生命周期对称性   → NetTrafficFilterTproxyManagerTest（Pause/Resume/Release 零残留）
 *   ④ 安全注入         → NetTrafficFilterTproxyBuilderTest（受控格式化）+
 *                        NetTrafficFilterTproxyManagerTest（ValidateInterfaceMatch）
 *   ⑤ 校验链           → NetTrafficFilterTproxyManagerTest（UDP 放行/TCP 路径不变）
 *   ⑥ ABI 兼容         → TproxyRuleAbiTest（IPC 旧报文截断解析，扩展段默认 0）
 *
 * 覆盖率：netfirewallmanager_test 挂 resource:coverage_flags，
 * 开启 netmanager_ext_feature_coverage=true 后产出 gcda，用 gcovr/lcov 统计。
 *
 * 测试环境口径：iptables/ip/TproxySocketOpen 等 IPC 依赖设备 netsys 服务，
 * 全链路用例对返回值按环境做容忍断言（本仓既有风格）；
 * 资源生命周期与位图状态断言（零残留/复用）不依赖 IPC，任何环境确定成立。
 */

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>
#include <securec.h>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "net_manager_constants.h"
#include "net_trafficfilter_type.h"
#include "netfirewall_common.h"
#include "nettrafficfilter_iptables_command_builder.h"
#include "nettrafficfilter_redirect_manager.h"
#include "nettrafficfilter_tproxy_resource_allocator.h"
#include "netsys_controller.h"

namespace OHOS {
namespace NetManagerStandard {
namespace {
using namespace testing::ext;

constexpr uint32_t TEST_GROUP_ID = 1001;
constexpr uint32_t TEST_PRIORITY = 100;
constexpr int32_t TEST_PID = 1000;
constexpr int32_t TEST_UID = 1000;
constexpr int32_t OTHER_UID = 2000;
constexpr uint32_t TEST_UID_START = 1000;
constexpr uint32_t TEST_UID_END = 1050;
constexpr uint32_t SINGLE_UID = 2000;
constexpr uint16_t TEST_TPROXY_PORT = 61001;
constexpr uint32_t TEST_MARK = 0x200000;         // 档位 0：(0+1)<<21
constexpr uint32_t TEST_MARK_SECOND = 0x400000;  // 档位 1：(1+1)<<21
constexpr uint32_t TEST_MARK_LAST = 0x1FE00000;  // 档位 254：(254+1)<<21
constexpr uint32_t TEST_TPROXY_ID = 12345;        // builder golden 用例的 tproxyId
constexpr uint16_t TEST_RULE_SRC_PORT = 5000;     // builder golden 用例的源端口
constexpr uint16_t TEST_RULE_DST_PORT = 53;       // builder golden 用例的目的端口（DNS）
constexpr uint32_t TEST_TABLE_ID = 900;          // 档位 0
constexpr uint32_t TEST_TABLE_ID_SECOND = 950;
constexpr uint32_t TEST_TABLE_ID_LAST = 1155;    // 档位 255
constexpr uint32_t MARK_MAX_COUNT = 255;
constexpr uint32_t TABLE_ID_MAX_COUNT = 256;
constexpr int32_t TEST_REAL_FD = -2;             // 占位：真实 fd 由测试内 socket() 取得
const std::string TEST_BUNDLE = "com.example.tproxy";
const std::string TEST_CHAIN_BASE = "TR_1000_GRP_1001";  // GenerateChainName(1000, 1001)

/* allocator 位图字长（markBitmap_=(255+31)/32、tableIdBitmap_=256/32，均 8 word） */
constexpr size_t BITMAP_WORDS = 8;

/** UDP 最小合法规则（PREROUTING、无 UID/无 MAC/无接口、tproxy 三项 0=自动） */
TrafficFilterRedirectRule CreateUdpTestRule(uint32_t priority = TEST_PRIORITY, bool output = false)
{
    TrafficFilterRedirectRule rule;
    rule.priority_ = priority;
    rule.hookPoint_ = static_cast<int32_t>(output ? TrafficFilterHookPoint::HOOK_OUTPUT
                                           : TrafficFilterHookPoint::HOOK_PREROUTING);
    rule.protocol_ = NETTRAFFICFILTER_PROTO_UDP;
    rule.srcIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule.dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_ANY);
    rule.srcPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule.dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_ANY);
    rule.uidStart_ = UINT32_MAX;
    rule.uidEnd_ = UINT32_MAX;
    // UDP 规则必须显式声明族（全 ANY 时由 proxyIp_.family_ 承载），否则 Add 会被拒绝。
    rule.proxyIp_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    return rule;
}

/** 五元组齐全的 UDP PREROUTING 规则（golden 用例） */
TrafficFilterRedirectRule CreateUdpFullRule()
{
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.srcIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE);
    rule.srcIp_.single_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "10.0.0.1", rule.srcIp_.single_.addr_);
    rule.dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE);
    rule.dstIp_.single_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "8.8.8.8", rule.dstIp_.single_.addr_);
    rule.srcPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE);
    rule.srcPort_.single_ = TEST_RULE_SRC_PORT;
    rule.dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE);
    rule.dstPort_.single_ = TEST_RULE_DST_PORT;
    return rule;
}

/** builder golden 用例的 TproxyResource */
TproxyResource CreateTestResource()
{
    TproxyResource res;
    res.tproxyId = TEST_TPROXY_ID;
    res.tproxyFd = TEST_REAL_FD;
    res.proxyPort = TEST_TPROXY_PORT;
    res.family = AF_INET;
    res.tproxyMark = TEST_MARK;
    res.tableId = TEST_TABLE_ID;
    res.valid = true;
    return res;
}

void SetInterfaceEnabled(TrafficFilterInterfaceMatch &ifMatch, const std::string &name)
{
    ifMatch.enabled_ = true;
    ifMatch.ifName_ = name;
}
} // namespace

/* ============================================================
 * 用例组②：分配器 —— 并发申请/释放/耗尽/复用/指定值/回滚
 * 位图快照逐用例恢复，避免污染同二进制内其他套件的分配器状态。
 * ============================================================ */
class TproxyResourceAllocatorTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}

    void SetUp() override
    {
        auto &alloc = TproxyResourceAllocator::GetInstance();
        ASSERT_EQ(memcpy_s(markSnapshot_, sizeof(markSnapshot_), alloc.markBitmap_,
            sizeof(alloc.markBitmap_)), EOK);
        ASSERT_EQ(memcpy_s(tableSnapshot_, sizeof(tableSnapshot_), alloc.tableIdBitmap_,
            sizeof(alloc.tableIdBitmap_)), EOK);
    }

    void TearDown() override
    {
        auto &alloc = TproxyResourceAllocator::GetInstance();
        ASSERT_EQ(memcpy_s(alloc.markBitmap_, sizeof(alloc.markBitmap_), markSnapshot_,
            sizeof(alloc.markBitmap_)), EOK);
        ASSERT_EQ(memcpy_s(alloc.tableIdBitmap_, sizeof(alloc.tableIdBitmap_), tableSnapshot_,
            sizeof(alloc.tableIdBitmap_)), EOK);
    }

    uint32_t markSnapshot_[BITMAP_WORDS] = {0};
    uint32_t tableSnapshot_[BITMAP_WORDS] = {0};
};

HWTEST_F(TproxyResourceAllocatorTest, AcquireAuto001, TestSize.Level1)
{
    TproxyResourceRes res;
    EXPECT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET));
    EXPECT_EQ(res.mark, TEST_MARK);
    EXPECT_EQ(res.tableId, TEST_TABLE_ID);
    EXPECT_GT(res.localPort, 0);
    EXPECT_LE(res.localPort, UINT16_MAX);
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireAutoV6001, TestSize.Level1)
{
    TproxyResourceRes res;
    EXPECT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET6));
    EXPECT_EQ(res.mark, TEST_MARK);
    EXPECT_EQ(res.tableId, TEST_TABLE_ID);
    EXPECT_GT(res.localPort, 0);
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireSpecified002, TestSize.Level1)
{
    TproxyResourceRes res;
    EXPECT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, TEST_MARK_SECOND,
        TEST_TABLE_ID_SECOND, TEST_TPROXY_PORT));
    EXPECT_EQ(res.mark, TEST_MARK_SECOND);
    EXPECT_EQ(res.tableId, TEST_TABLE_ID_SECOND);
    EXPECT_EQ(res.localPort, TEST_TPROXY_PORT);  // 指定端口直接采用，不换号
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireSpecifiedInvalidMark003, TestSize.Level1)
{
    TproxyResourceRes res;
    // bit29 越段 / 低位置位 / 越段+低位复合，均拒绝
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, 0x20000000, 0, 0));
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, 0x200001, 0, 0));
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, 0x20000001, 0, 0));
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireSpecifiedInvalidTableId004, TestSize.Level1)
{
    TproxyResourceRes res;
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, TEST_MARK, 899, 0));
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, TEST_MARK, 1156, 0));
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, TEST_MARK, 32766, 0));
    // tableId 失败须回滚已分配的 mark（位图回到快照态）
    auto &alloc = TproxyResourceAllocator::GetInstance();
    EXPECT_EQ(std::memcmp(alloc.markBitmap_, markSnapshot_, sizeof(alloc.markBitmap_)), 0);
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireSpecifiedConflict005, TestSize.Level1)
{
    TproxyResourceRes first;
    ASSERT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(first, AF_INET));
    EXPECT_EQ(first.mark, TEST_MARK);
    TproxyResourceRes second;
    // 同段已占用：指定申请被拒
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(second, AF_INET, TEST_MARK, 0, 0));
    EXPECT_FALSE(TproxyResourceAllocator::GetInstance().Acquire(second, AF_INET, 0, TEST_TABLE_ID, 0));
}

HWTEST_F(TproxyResourceAllocatorTest, AcquireRollback007, TestSize.Level1)
{
    auto &alloc = TproxyResourceAllocator::GetInstance();
    // 耗尽 tableId：逐档占满 256 档
    for (uint32_t i = 0; i < TABLE_ID_MAX_COUNT; i++) {
        EXPECT_NE(alloc.AcquireTableIdLocked(), 0U);
    }
    EXPECT_EQ(alloc.AcquireTableIdLocked(), 0U);  // 耗尽返回 0
    TproxyResourceRes res;
    EXPECT_FALSE(alloc.Acquire(res, AF_INET, TEST_MARK_SECOND, 0, TEST_TPROXY_PORT));
    // 回滚：mark 位图中档位 1 已清零
    EXPECT_EQ(std::memcmp(alloc.markBitmap_, markSnapshot_, sizeof(alloc.markBitmap_)), 0);
}

HWTEST_F(TproxyResourceAllocatorTest, Exhaustion008, TestSize.Level1)
{
    auto &alloc = TproxyResourceAllocator::GetInstance();
    for (uint32_t i = 0; i < MARK_MAX_COUNT; i++) {
        EXPECT_NE(alloc.AcquireMarkLocked(), 0U);
    }
    EXPECT_EQ(alloc.AcquireMarkLocked(), 0U);
    TproxyResourceRes res;
    EXPECT_FALSE(alloc.Acquire(res, AF_INET));  // mark 耗尽整体失败
}

HWTEST_F(TproxyResourceAllocatorTest, ReleaseAndReuse009, TestSize.Level1)
{
    TproxyResourceRes first;
    ASSERT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(first, AF_INET));
    TproxyResourceAllocator::GetInstance().Release(first);
    TproxyResourceRes second;
    EXPECT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(second, AF_INET));
    // 复用：释放后同档位再次可用
    EXPECT_EQ(second.mark, first.mark);
    EXPECT_EQ(second.tableId, first.tableId);
}

HWTEST_F(TproxyResourceAllocatorTest, ReleaseIdempotent010, TestSize.Level1)
{
    TproxyResourceRes invalid;
    invalid.mark = 0x20000000;    // 掩码外：忽略
    invalid.tableId = 899;        // 段外：忽略
    TproxyResourceAllocator::GetInstance().Release(invalid);
    invalid.mark = 0;
    invalid.tableId = 0;
    TproxyResourceAllocator::GetInstance().Release(invalid);  // 全 0：忽略
    auto &alloc = TproxyResourceAllocator::GetInstance();
    EXPECT_EQ(std::memcmp(alloc.markBitmap_, markSnapshot_, sizeof(alloc.markBitmap_)), 0);
    EXPECT_EQ(std::memcmp(alloc.tableIdBitmap_, tableSnapshot_, sizeof(alloc.tableIdBitmap_)), 0);
}

HWTEST_F(TproxyResourceAllocatorTest, ProbeFreePort011, TestSize.Level1)
{
    uint16_t v4Port = TproxyResourceAllocator::GetInstance().ProbeFreePort(AF_INET);
    EXPECT_GT(v4Port, 0);
    EXPECT_LE(v4Port, UINT16_MAX);
}

HWTEST_F(TproxyResourceAllocatorTest, ProbeFreePort012, TestSize.Level1)
{
    uint16_t v6Port = TproxyResourceAllocator::GetInstance().ProbeFreePort(AF_INET6);
    EXPECT_GT(v6Port, 0);
    EXPECT_LE(v6Port, UINT16_MAX);
}

HWTEST_F(TproxyResourceAllocatorTest, IsPreferredMarkValid013, TestSize.Level1)
{
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredMarkValid(0));            // 0=自动分配
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredMarkValid(TEST_MARK));
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredMarkValid(TEST_MARK_LAST));
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredMarkValid(0x20000000));  // bit29 越段
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredMarkValid(0x40000000));  // bit30 越段
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredMarkValid(0x200001));    // 低位置位
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredMarkValid(0x100000));    // 低位段
}

HWTEST_F(TproxyResourceAllocatorTest, IsPreferredTableIdValid014, TestSize.Level1)
{
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredTableIdValid(0));         // 0=自动分配
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredTableIdValid(TEST_TABLE_ID));
    EXPECT_TRUE(TproxyResourceAllocator::IsPreferredTableIdValid(TEST_TABLE_ID_LAST));
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredTableIdValid(899));
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredTableIdValid(1156));
    EXPECT_FALSE(TproxyResourceAllocator::IsPreferredTableIdValid(32766));
}

HWTEST_F(TproxyResourceAllocatorTest, Concurrency015, TestSize.Level1)
{
    constexpr int32_t threadNum = 8;
    constexpr int32_t acquirePerThread = 16;
    std::vector<std::vector<TproxyResourceRes>> results(threadNum);
    auto worker = [&results](int32_t idx) {
        for (int32_t i = 0; i < acquirePerThread; i++) {
            TproxyResourceRes res;
            if (TproxyResourceAllocator::GetInstance().Acquire(res, AF_INET, 0, 0,
                static_cast<uint16_t>(61000 + i))) {
                results[idx].push_back(res);
            }
        }
    };
    std::vector<std::thread> threads;
    for (int32_t i = 0; i < threadNum; i++) {
        threads.emplace_back(worker, i);
    }
    for (auto &t : threads) {
        t.join();
    }
    std::set<uint32_t> marks;
    std::set<uint32_t> tables;
    size_t total = 0;
    for (const auto &list : results) {
        for (const auto &res : list) {
            marks.insert(res.mark);
            tables.insert(res.tableId);
            total++;
        }
    }
    // 并发无重复分配（位图互斥）；总量受 255 档上限约束
    EXPECT_EQ(marks.size(), total);
    EXPECT_EQ(tables.size(), total);
    EXPECT_LE(total, MARK_MAX_COUNT);
    // 全量释放后可复用首档位（零残留）
    for (const auto &list : results) {
        for (const auto &res : list) {
            TproxyResourceAllocator::GetInstance().Release(res);
        }
    }
    TproxyResourceRes probe;
    EXPECT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(probe, AF_INET));
    EXPECT_EQ(probe.mark, TEST_MARK);
    EXPECT_EQ(probe.tableId, TEST_TABLE_ID);
}

/* ============================================================
 * 用例组①+④：golden 命令断言 + 受控格式化（安全注入）
 * ============================================================ */
class NetTrafficFilterTproxyBuilderTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown() {}
};

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyRuleCommandsPre001, TestSize.Level1)
{
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    SetInterfaceEnabled(rule.inInterface_, "eth0");
    rule.srcMacEnabled_ = true;
    rule.srcMac_[0] = 0x00;
    rule.srcMac_[1] = 0x11;
    rule.srcMac_[2] = 0x22;
    rule.srcMac_[3] = 0x33;
    rule.srcMac_[4] = 0x44;
    rule.srcMac_[5] = 0x55;
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(rule, res, TEST_CHAIN_BASE,
        static_cast<uint32_t>(TEST_UID), cmds);
    // PREROUTING：仅 _PRE 外部规则；含 "! -i lo"、mark 守卫与 TPROXY 动作
    ASSERT_EQ(cmds.size(), 1U);
    EXPECT_EQ(cmds[0],
        "-t mangle -A TR_1000_GRP_1001_PRE -p udp"
        " -s 10.0.0.1 -d 8.8.8.8"
        " -m udp --sport 5000 -m udp --dport 53"
        " ! -i lo"
        "  -i eth0"
        " -m mac --mac-source 00:11:22:33:44:55"
        " -m mark --mark 0/0x1fe00000"
        " -j TPROXY --on-port 61001 --tproxy-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyRuleCommandsPre002, TestSize.Level1)
{
    // 最小规则：全 ANY、无接口/无 MAC；只有 "! -i lo" + mark 守卫 + TPROXY
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(rule, res, TEST_CHAIN_BASE,
        static_cast<uint32_t>(TEST_UID), cmds);
    ASSERT_EQ(cmds.size(), 1U);
    EXPECT_EQ(cmds[0],
        "-t mangle -A TR_1000_GRP_1001_PRE -p udp"
        " ! -i lo"
        " -m mark --mark 0/0x1fe00000"
        " -j TPROXY --on-port 61001 --tproxy-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyRuleCommandsOut001, TestSize.Level1)
{
    TrafficFilterRedirectRule rule = CreateUdpTestRule(TEST_PRIORITY, true);
    rule.dstIp_.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE);
    rule.dstIp_.single_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "8.8.8.8", rule.dstIp_.single_.addr_);
    rule.dstPort_.type_ = static_cast<int32_t>(TrafficFilterPortMatchType::PORT_MATCH_SINGLE);
    rule.dstPort_.single_ = TEST_RULE_DST_PORT;
    SetInterfaceEnabled(rule.outInterface_, "wlan0");
    rule.uidStart_ = TEST_UID_START;
    rule.uidEnd_ = TEST_UID_END;
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(rule, res, TEST_CHAIN_BASE,
        static_cast<uint32_t>(TEST_UID), cmds);
    // OUTPUT：仅 _OUT 打标规则；正向 UID（范围）+ mark 守卫 + owner 排除 + MARK
    ASSERT_EQ(cmds.size(), 1U);
    EXPECT_EQ(cmds[0],
        "-t mangle -A TR_1000_GRP_1001_OUT -p udp"
        " -d 8.8.8.8"
        " -m udp --dport 53"
        "  -o wlan0"
        " -m owner --uid-owner 1000-1050"
        " -m mark --mark 0/0x1fe00000"
        " -m owner ! --uid-owner 1000"
        " -j MARK --set-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyRuleCommandsOut002, TestSize.Level1)
{
    // 单 UID 正向匹配
    TrafficFilterRedirectRule rule = CreateUdpTestRule(TEST_PRIORITY, true);
    rule.uidStart_ = SINGLE_UID;
    rule.uidEnd_ = SINGLE_UID;
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(rule, res, TEST_CHAIN_BASE,
        static_cast<uint32_t>(TEST_UID), cmds);
    ASSERT_EQ(cmds.size(), 1U);
    EXPECT_EQ(cmds[0],
        "-t mangle -A TR_1000_GRP_1001_OUT -p udp"
        " -m owner --uid-owner 2000"
        " -m mark --mark 0/0x1fe00000"
        " -m owner ! --uid-owner 1000"
        " -j MARK --set-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyRuleCommandsOut003, TestSize.Level1)
{
    // 未设置 UID（UINT32_MAX）：无正向 owner 匹配，owner 排除仍在
    TrafficFilterRedirectRule rule = CreateUdpTestRule(TEST_PRIORITY, true);
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyRuleCommands(rule, res, TEST_CHAIN_BASE,
        static_cast<uint32_t>(TEST_UID), cmds);
    ASSERT_EQ(cmds.size(), 1U);
    EXPECT_EQ(cmds[0],
        "-t mangle -A TR_1000_GRP_1001_OUT -p udp"
        " -m mark --mark 0/0x1fe00000"
        " -m owner ! --uid-owner 1000"
        " -j MARK --set-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyChainCreate001, TestSize.Level1)
{
    TproxyResource res = CreateTestResource();
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainCreateCommands(TEST_CHAIN_BASE, res,
        cmds);
    ASSERT_EQ(cmds.size(), 3U);
    EXPECT_EQ(cmds[0], "-t mangle -N TR_1000_GRP_1001_PRE");
    EXPECT_EQ(cmds[1], "-t mangle -N TR_1000_GRP_1001_OUT");
    EXPECT_EQ(cmds[2],
        "-t mangle -A TR_1000_GRP_1001_PRE -i lo -p udp"
        " -m mark --mark 0x200000/0x1fe00000"
        " -j TPROXY --on-port 61001 --tproxy-mark 0x200000/0x1fe00000");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyJumpCommands001, TestSize.Level1)
{
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyJumpCommands(TEST_CHAIN_BASE, 3, cmds);
    ASSERT_EQ(cmds.size(), 2U);
    EXPECT_EQ(cmds[0], "-t mangle -I PREROUTING 3 -j TR_1000_GRP_1001_PRE");
    EXPECT_EQ(cmds[1], "-t mangle -I OUTPUT 3 -j TR_1000_GRP_1001_OUT");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, BuildTproxyChainDelete001, TestSize.Level1)
{
    // 清理命令 = 摘挂 → 清空 → 删链（_PRE/_OUT 对称，供生命周期对称性用例对照）
    std::vector<std::string> cmds;
    NetTrafficFilterIptablesCommandBuilder::BuildTproxyChainDeleteCommands(TEST_CHAIN_BASE, cmds);
    ASSERT_EQ(cmds.size(), 6U);
    EXPECT_EQ(cmds[0], "-t mangle -D PREROUTING -j TR_1000_GRP_1001_PRE");
    EXPECT_EQ(cmds[1], "-t mangle -D OUTPUT -j TR_1000_GRP_1001_OUT");
    EXPECT_EQ(cmds[2], "-t mangle -F TR_1000_GRP_1001_PRE");
    EXPECT_EQ(cmds[3], "-t mangle -F TR_1000_GRP_1001_OUT");
    EXPECT_EQ(cmds[4], "-t mangle -X TR_1000_GRP_1001_PRE");
    EXPECT_EQ(cmds[5], "-t mangle -X TR_1000_GRP_1001_OUT");
}

HWTEST_F(NetTrafficFilterTproxyBuilderTest, FormatSafe001, TestSize.Level1)
{
    // 受控格式化字段不透传原文：IP 走 inet_ntop、MAC 走 snprintf %02x
    TrafficFilterIPMatch ipMatch;
    ipMatch.type_ = static_cast<int32_t>(TrafficFilterIPMatchType::IP_MATCH_SINGLE);
    ipMatch.single_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "8.8.8.8", ipMatch.single_.addr_);
    EXPECT_EQ(NetTrafficFilterIptablesCommandBuilder::FormatIPMatch(ipMatch, false), " -d 8.8.8.8");

    const uint8_t srcMac[6] = {0xAA, 0x0B, 0xC2, 0x33, 0xD4, 0x5E};
    EXPECT_EQ(NetTrafficFilterIptablesCommandBuilder::FormatMacMatch(srcMac),
        "-m mac --mac-source aa:0b:c2:33:d4:5e");
}

/* ============================================================
 * 用例组③④⑤：校验链 + 资源生命周期 + Pause/Resume 零残留
 * ============================================================ */
class NetTrafficFilterTproxyManagerTest : public testing::Test {
public:
    static void SetUpTestCase()
    {
        instance_ = &NetTrafficFilterRedirectManager::GetInstance();
    }

    static void TearDownTestCase()
    {
        instance_ = nullptr;
    }

    void SetUp()
    {
        instance_->recoveryPending_ = false;
    }
    void TearDown() {}

    static NetTrafficFilterRedirectManager *instance_;
};

NetTrafficFilterRedirectManager *NetTrafficFilterTproxyManagerTest::instance_ = nullptr;

HWTEST_F(NetTrafficFilterTproxyManagerTest, Sa8300Recovery001, TestSize.Level1)
{
    instance_->recoveryPending_ = false;
    EXPECT_EQ(instance_->EnsureSa8300TproxyRecovery(), TRAFFICFILTER_OK);

    instance_->recoveryPending_ = true;
    int32_t ret = instance_->EnsureSa8300TproxyRecovery();
    if (ret == TRAFFICFILTER_OK) {
        EXPECT_FALSE(instance_->recoveryPending_);
    } else {
        EXPECT_EQ(ret, OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
        EXPECT_TRUE(instance_->recoveryPending_);
    }
    instance_->recoveryPending_ = false;
}

/* ---------- 用例组⑤：UDP 校验链（设计：UDP 放行、TCP 路径不变） ---------- */

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp001, TestSize.Level1)
{
    // PREROUTING 最小规则：放行
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp002, TestSize.Level1)
{
    // OUTPUT + UID：放行
    TrafficFilterRedirectRule rule = CreateUdpTestRule(TEST_PRIORITY, true);
    rule.uidStart_ = TEST_UID_START;
    rule.uidEnd_ = TEST_UID_END;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp003, TestSize.Level1)
{
    // 非 OUTPUT/PREROUTING：拒绝
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.hookPoint_ = static_cast<int32_t>(TrafficFilterHookPoint::HOOK_INPUT);
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
    rule.hookPoint_ = 99;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp004, TestSize.Level1)
{
    // UID 匹配仅 OUTPUT：PREROUTING 拒绝
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.uidStart_ = TEST_UID_START;
    rule.uidEnd_ = TEST_UID_END;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp005, TestSize.Level1)
{
    // srcMac 仅 PREROUTING：OUTPUT 拒绝
    TrafficFilterRedirectRule rule = CreateUdpTestRule(TEST_PRIORITY, true);
    rule.srcMacEnabled_ = true;
    rule.srcMac_[0] = 0x00;
    rule.srcMac_[1] = 0x11;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp006, TestSize.Level1)
{
    // PREROUTING + srcMac 全零：拒绝
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.srcMacEnabled_ = true;  // srcMac_ 缺省全零
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp007, TestSize.Level1)
{
    // PREROUTING + 合法 srcMac：放行
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.srcMacEnabled_ = true;
    rule.srcMac_[0] = 0x00;
    rule.srcMac_[1] = 0x11;
    rule.srcMac_[2] = 0x22;
    rule.srcMac_[3] = 0x33;
    rule.srcMac_[4] = 0x44;
    rule.srcMac_[5] = 0x55;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp008, TestSize.Level1)
{
    // 接口方向约束：入接口仅 PREROUTING、出接口仅 OUTPUT
    TrafficFilterRedirectRule output = CreateUdpTestRule(TEST_PRIORITY, true);
    SetInterfaceEnabled(output.inInterface_, "eth0");
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(output));
    TrafficFilterRedirectRule pre = CreateUdpTestRule();
    SetInterfaceEnabled(pre.outInterface_, "wlan0");
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(pre));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp009, TestSize.Level1)
{
    // tproxyMark 非 0 时必须落在 bit21-28 段（udp.md §5.2）
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.tproxyMark_ = 0x20000000;  // bit29 越段
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
    rule.tproxyMark_ = 0x200001;    // 低位置位
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
    rule.tproxyMark_ = TEST_MARK;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateUdp010, TestSize.Level1)
{
    // tproxyTableId 非 0 时必须落在 900-1155（udp.md §5.2）
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.tproxyTableId_ = 899;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
    rule.tproxyTableId_ = 1156;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
    rule.tproxyTableId_ = TEST_TABLE_ID;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateUdpRuleConstraints(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateRuleForAddUdp001, TestSize.Level1)
{
    // UDP 规则 proxyIp/proxyPort 不必填（TPROXY 不改包）
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.proxyPort_ = 0;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateRuleForAdd(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateRuleForAddTcp002, TestSize.Level1)
{
    // TCP 路径不变：proxyPort 必填
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.protocol_ = NETTRAFFICFILTER_PROTO_TCP;
    rule.proxyIp_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "127.0.0.1", rule.proxyIp_.addr_);
    rule.proxyPort_ = 0;
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateRuleForAdd(rule));
    rule.proxyPort_ = TEST_TPROXY_PORT;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateRuleForAdd(rule));
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ValidateIfaceSafety001, TestSize.Level1)
{
    // 安全注入：接口名经 CheckIfaceName 校验，特殊字符拒绝
    TrafficFilterInterfaceMatch ifMatch;
    ifMatch.enabled_ = true;
    ifMatch.ifName_ = "eth0";
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));
    ifMatch.ifName_ = "eth0;rm -rf /";
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));
    ifMatch.ifName_ = "eth0\n";
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));
    ifMatch.ifName_ = "eth0 \"x\"";
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));
    ifMatch.ifName_.clear();
    EXPECT_FALSE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));
    ifMatch.enabled_ = false;
    EXPECT_TRUE(NetTrafficFilterRedirectManager::ValidateInterfaceMatch(ifMatch));  // 未启用放行
}

/* ---------- 资源生命周期（设计：Ensure/GetTproxyFd/Release/零残留） ---------- */

HWTEST_F(NetTrafficFilterTproxyManagerTest, EnsureTproxyResource001, TestSize.Level1)
{
    // 未知 redirector：NOT_FOUND
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    EXPECT_EQ(instance_->EnsureTproxyResource("no-such-redirector", TrafficFilterIPFamily::IP_FAMILY_V4,
        rule), TRAFFICFILTER_ERROR_NOT_FOUND);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, EnsureTproxyResource002, TestSize.Level1)
{
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    // 幂等：资源已就绪（注入 valid 态，不触发 IPC）
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.family = AF_INET;
    res.tproxyMark = TEST_MARK;
    res.tableId = TEST_TABLE_ID;
    res.proxyPort = TEST_TPROXY_PORT;
    res.backendGeneration = NetsysController::GetInstance().GetTproxyBackendGeneration();
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    EXPECT_EQ(instance_->EnsureTproxyResource(redirectorId, TrafficFilterIPFamily::IP_FAMILY_V4, rule),
        TRAFFICFILTER_OK);
    // 族一致性：v6 规则对 v4 资源拒绝（分族另建 redirector）
    EXPECT_EQ(instance_->EnsureTproxyResource(redirectorId, TrafficFilterIPFamily::IP_FAMILY_V6, rule),
        TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_TRUE(redirector->GetTproxyResource().valid);  // 状态未被污染
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, EnsureTproxyResource003, TestSize.Level1)
{
    // 全链路：依赖设备 netsys 服务；本环境无 netsys 时走 TproxySocketOpen 失败路径。
    // 断言容忍 OK / TPROXY_ERROR（本仓既有风格）。
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    int32_t ret = instance_->EnsureTproxyResource(redirectorId, TrafficFilterIPFamily::IP_FAMILY_V4,
        rule);
    EXPECT_TRUE(ret == TRAFFICFILTER_OK || ret == OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    // 无论成败，资源已回滚：释放后无残留
    instance_->ReleaseTproxyResource(redirectorId);
    TproxyResourceRes probe;
    ASSERT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(probe, AF_INET));
    EXPECT_EQ(probe.mark, TEST_MARK);
    EXPECT_EQ(probe.tableId, TEST_TABLE_ID);
    TproxyResourceAllocator::GetInstance().Release(probe);
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, EnsureTproxyResource004, TestSize.Level1)
{
    // mark 位图耗尽 → Acquire 失败 → TPROXY_ERROR（无需 IPC，确定路径）
    auto &alloc = TproxyResourceAllocator::GetInstance();
    uint32_t snapshot[BITMAP_WORDS];
    ASSERT_EQ(memcpy_s(snapshot, sizeof(snapshot), alloc.markBitmap_,
        sizeof(alloc.markBitmap_)), EOK);
    for (uint32_t i = 0; i < MARK_MAX_COUNT; i++) {
        (void)alloc.AcquireMarkLocked();
    }
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    EXPECT_EQ(instance_->EnsureTproxyResource(redirectorId, TrafficFilterIPFamily::IP_FAMILY_V4, rule),
        OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    EXPECT_FALSE(redirector->GetTproxyResource().valid);
    instance_->DestroyRedirector(redirectorId);
    ASSERT_EQ(memcpy_s(alloc.markBitmap_, sizeof(alloc.markBitmap_), snapshot,
        sizeof(alloc.markBitmap_)), EOK);  // 恢复位图
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, GetTproxyFd001, TestSize.Level1)
{
    int32_t outFd = -1;
    EXPECT_EQ(instance_->GetTproxyFd("no-such-redirector", TEST_UID, outFd),
        TRAFFICFILTER_ERROR_NOT_FOUND);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, GetTproxyFd002, TestSize.Level1)
{
    // 归属校验：非属主 uid 取 fd 被拒（防 A 应用取走 B 应用的 fd）
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    redirector->SetCallingInfo(TEST_UID, TEST_PID);
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.tproxyFd = socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_GE(res.tproxyFd, 0);
    int32_t outFd = -1;
    EXPECT_EQ(instance_->GetTproxyFd(redirectorId, OTHER_UID, outFd),
        TRAFFICFILTER_ERROR_PERMISSION_DENIED);
    close(res.tproxyFd);
    res.tproxyFd = -1;
    res.valid = false;
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, GetTproxyFd003, TestSize.Level1)
{
    // 资源未就绪（未加 UDP 规则）：TPROXY_ERROR
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    redirector->SetCallingInfo(TEST_UID, TEST_PID);
    int32_t outFd = -1;
    EXPECT_EQ(instance_->GetTproxyFd(redirectorId, TEST_UID, outFd),
        OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, GetTproxyFd004, TestSize.Level1)
{
    // 就绪：dup 缓存 fd 给调用方（SA 持原件）
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    redirector->SetCallingInfo(TEST_UID, TEST_PID);
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.tproxyFd = socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_GE(res.tproxyFd, 0);
    res.backendGeneration = NetsysController::GetInstance().GetTproxyBackendGeneration();
    int32_t outFd = -1;
    EXPECT_EQ(instance_->GetTproxyFd(redirectorId, TEST_UID, outFd), TRAFFICFILTER_OK);
    EXPECT_GT(outFd, 0);
    EXPECT_NE(outFd, res.tproxyFd);
    close(outFd);
    close(res.tproxyFd);
    res.tproxyFd = -1;
    res.valid = false;
    instance_->DestroyRedirector(redirectorId);
}

/* 构造一个“旧代次”资源，用于注入 SA 1158 恢复失败场景。 */
static std::shared_ptr<NetTrafficFilterRedirectorContext> SetupStaleTproxyRedirector(
    NetTrafficFilterRedirectManager *manager, const std::string &redirectorId)
{
    auto redirector = std::make_shared<NetTrafficFilterRedirectorContext>(
        redirectorId, TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY);
    redirector->SetCallingInfo(TEST_UID, TEST_PID);
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.tproxyId = TEST_TPROXY_ID;
    res.tproxyFd = socket(AF_INET, SOCK_DGRAM, 0);
    res.family = AF_INET;
    res.tproxyMark = TEST_MARK;
    res.tableId = TEST_TABLE_ID;
    res.proxyPort = 0;
    res.backendGeneration = NetsysController::GetInstance().GetTproxyBackendGeneration() + 1;
    std::lock_guard<std::mutex> lock(manager->mutex_);
    manager->redirectors_[redirectorId] = redirector;
    return redirector;
}

static void TeardownStaleTproxyRedirector(NetTrafficFilterRedirectManager *manager,
    const std::string &redirectorId,
    const std::shared_ptr<NetTrafficFilterRedirectorContext> &redirector)
{
    auto &res = redirector->GetTproxyResource();
    if (res.tproxyFd >= 0) {
        close(res.tproxyFd);
        res.tproxyFd = -1;
    }
    std::lock_guard<std::mutex> lock(manager->mutex_);
    manager->redirectors_.erase(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, Sa1158RecoveryGetFdFail001, TestSize.Level1)
{
    if (NetsysController::GetInstance().GetTproxyBackendGeneration() != 0) {
        GTEST_SKIP() << "requires netsys service unavailable environment";
    }
    const std::string redirectorId = "sa1158-getfd-fail-ut";
    auto redirector = SetupStaleTproxyRedirector(instance_, redirectorId);

    int32_t outFd = -1;
    EXPECT_EQ(instance_->GetTproxyFd(redirectorId, TEST_UID, outFd),
        OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    EXPECT_EQ(outFd, -1);
    EXPECT_TRUE(redirector->GetTproxyResource().recoveryNeeded);

    TeardownStaleTproxyRedirector(instance_, redirectorId, redirector);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, Sa1158RecoveryAddRuleFail001, TestSize.Level1)
{
    if (NetsysController::GetInstance().GetTproxyBackendGeneration() != 0) {
        GTEST_SKIP() << "requires netsys service unavailable environment";
    }
    const std::string redirectorId = "sa1158-addrule-fail-ut";
    auto redirector = SetupStaleTproxyRedirector(instance_, redirectorId);

    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    EXPECT_EQ(instance_->AddRedirectRule(redirectorId, &rule), OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    EXPECT_FALSE(redirector->HasRules());

    TeardownStaleTproxyRedirector(instance_, redirectorId, redirector);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ReleaseTproxyResource001, TestSize.Level1)
{
    // 未知 redirector：幂等 OK
    EXPECT_EQ(instance_->ReleaseTproxyResource("no-such-redirector"), TRAFFICFILTER_OK);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ReleaseTproxyResource002, TestSize.Level1)
{
    // 资源未就绪：幂等 OK
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    EXPECT_EQ(instance_->ReleaseTproxyResource(redirectorId), TRAFFICFILTER_OK);
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, ReleaseTproxyResource003, TestSize.Level1)
{
    // 注入就绪资源 → 释放：iptables/ip/TproxySocketClose IPC 失败被容忍，
    // 位图回收与 fd 关闭确定完成（零残留）
    auto &alloc = TproxyResourceAllocator::GetInstance();
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    TproxyResourceRes allocated;
    ASSERT_TRUE(alloc.Acquire(allocated, AF_INET));
    int32_t fd = socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_GE(fd, 0);
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.tproxyId = TEST_TPROXY_ID;
    res.tproxyFd = fd;
    res.proxyPort = allocated.localPort;
    res.family = AF_INET;
    res.tproxyMark = allocated.mark;
    res.tableId = allocated.tableId;
    EXPECT_EQ(instance_->ReleaseTproxyResource(redirectorId), TRAFFICFILTER_OK);
    EXPECT_FALSE(redirector->GetTproxyResource().valid);   // 内存态复位
    EXPECT_EQ(redirector->GetTproxyResource().tproxyId, -1);
    EXPECT_EQ(redirector->GetTproxyResource().tproxyFd, -1);
    EXPECT_EQ(redirector->GetTproxyResource().backendGeneration, 0u);
    EXPECT_FALSE(redirector->GetTproxyResource().recoveryNeeded);
    EXPECT_TRUE(fcntl(fd, F_GETFD) < 0 && errno == EBADF); // 缓存 fd 已 close
    TproxyResourceRes probe;
    ASSERT_TRUE(alloc.Acquire(probe, AF_INET));            // 位图已回收（复用首档位）
    EXPECT_EQ(probe.mark, TEST_MARK);
    EXPECT_EQ(probe.tableId, TEST_TABLE_ID);
    alloc.Release(probe);
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, AppendRulesAtomic001, TestSize.Level1)
{
    // 空命令：ExecuteIptablesCommand 直接失败，回滚栈为空
    std::vector<std::string> cmds = {""};
    EXPECT_EQ(instance_->AppendRulesAtomic(cmds, TrafficFilterIPFamily::IP_FAMILY_V4),
        OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, AppendRulesAtomic002, TestSize.Level1)
{
    // 首条成功、次条失败 → 按回滚栈逆序撤销后整体失败。
    // 首条用建链命令（设备 iptables 可成功；无 netsys 环境首条即失败），
    // 次条用不存在的链（两种环境均必败），断言整体失败（回滚路径在设备上覆盖）。
    std::vector<std::string> cmds = {
        "-t mangle -N TR_UT_ROLLBACK_CHAIN",
        "-t mangle -A TR_UT_NONEXIST_CHAIN -p udp -j ACCEPT",
    };
    EXPECT_EQ(instance_->AppendRulesAtomic(cmds, TrafficFilterIPFamily::IP_FAMILY_V4),
        OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, PolicyRouting001, TestSize.Level1)
{
    // 策略路由两件套：v4/v6 命令拼装 + 失败回滚；返回值依赖环境（设备 OK / 无 netsys FAIL）
    int32_t retV4 = instance_->SetPolicyRouting(TEST_MARK, TEST_TABLE_ID, AF_INET);
    EXPECT_TRUE(retV4 == TRAFFICFILTER_OK || retV4 == OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    int32_t retV6 = instance_->SetPolicyRouting(TEST_MARK, TEST_TABLE_ID, AF_INET6);
    EXPECT_TRUE(retV6 == TRAFFICFILTER_OK || retV6 == OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    // 清理与配置对称（幂等：重复清理仍只报告失败/成功，不崩溃）
    (void)instance_->CleanupPolicyRouting(TEST_MARK, TEST_TABLE_ID, AF_INET);
    (void)instance_->CleanupPolicyRouting(TEST_MARK, TEST_TABLE_ID, AF_INET6);
}

/* ---------- 用例组③：生命周期对称性（Pause/Resume/Clear/Destroy） ---------- */

HWTEST_F(NetTrafficFilterTproxyManagerTest, PauseResume001, TestSize.Level1)
{
    // Pause：置暂停标记 + 双链头插 RETURN（IPC 失败被容忍）；Resume：摘标记
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    // 上下文级注规则（不走 iptables），使 redirector 进入可暂停集合
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    ASSERT_EQ(redirector->AddRuleWithPriority(rule), TRAFFICFILTER_OK);
    EXPECT_FALSE(redirector->IsPaused());
    EXPECT_EQ(instance_->PauseAllRedirectors(), TRAFFICFILTER_OK);
    EXPECT_TRUE(redirector->IsPaused());
    EXPECT_TRUE(redirector->HasRules());  // 规则未被 Pause 清除
    // 无 UDP 资源时恢复走内存标记；nat 接应重建失败仅影响返回值（已知项）
    int32_t resumeRet = instance_->ResumeAllRedirectors();
    EXPECT_TRUE(resumeRet == TRAFFICFILTER_OK || resumeRet == -1);
    EXPECT_FALSE(redirector->IsPaused());
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, PauseResume002, TestSize.Level1)
{
    // 有 UDP 资源时：Pause 对双链头插 RETURN（BuildTproxyPauseReturnCommands 覆盖）
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    ASSERT_EQ(redirector->AddRuleWithPriority(rule), TRAFFICFILTER_OK);
    auto &res = redirector->GetTproxyResource();
    res.valid = true;
    res.family = AF_INET;
    res.tproxyMark = TEST_MARK;
    res.tableId = TEST_TABLE_ID;
    res.proxyPort = TEST_TPROXY_PORT;
    EXPECT_EQ(instance_->PauseAllRedirectors(), TRAFFICFILTER_OK);
    EXPECT_TRUE(redirector->IsPaused());
    int32_t resumeRet = instance_->ResumeAllRedirectors();
    EXPECT_TRUE(resumeRet == TRAFFICFILTER_OK || resumeRet == -1);
    EXPECT_FALSE(redirector->IsPaused());
    instance_->DestroyRedirector(redirectorId);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, LifecycleFull001, TestSize.Level1)
{
    // 全生命周期：Create → Add(UDP) → Pause → Resume → Destroy，终态零残留。
    // Add 返回值依赖设备 netsys；成败两态下终态断言一致。
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    ASSERT_FALSE(redirectorId.empty());
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    int32_t addRet = instance_->AddRedirectRule(redirectorId, &rule);
    EXPECT_TRUE(addRet == TRAFFICFILTER_OK || addRet == OH_TRAFFICFILTER_ERROR_TPROXY_ERROR);
    EXPECT_EQ(instance_->PauseAllRedirectors(), TRAFFICFILTER_OK);
    int32_t resumeRet = instance_->ResumeAllRedirectors();
    EXPECT_TRUE(resumeRet == TRAFFICFILTER_OK || resumeRet == -1);
    EXPECT_EQ(instance_->DestroyRedirector(redirectorId), TRAFFICFILTER_OK);
    EXPECT_EQ(instance_->redirectors_.count(redirectorId), 0U);
    // 零残留：mark/tableId 位图回到可分配首档位（localPort 由内核自然释放）
    TproxyResourceRes probe;
    ASSERT_TRUE(TproxyResourceAllocator::GetInstance().Acquire(probe, AF_INET));
    EXPECT_EQ(probe.mark, TEST_MARK);
    EXPECT_EQ(probe.tableId, TEST_TABLE_ID);
    TproxyResourceAllocator::GetInstance().Release(probe);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, UdpFamilyUnspecRejected001, TestSize.Level1)
{
    // 全 ANY 且未声明族的 UDP 规则必须显式拒绝，避免静默按 IPv4 只拦一半。
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.proxyIp_.family_ = 0;
    TrafficFilterIPFamily udpFamily = TrafficFilterIPFamily::IP_FAMILY_UNSPEC;
    EXPECT_EQ(instance_->EnsureUdpTproxyBeforeAdd("test_redirector", rule, udpFamily),
        TRAFFICFILTER_ERROR_INVALID_PARAM);
    EXPECT_EQ(udpFamily, TrafficFilterIPFamily::IP_FAMILY_UNSPEC);
}

HWTEST_F(NetTrafficFilterTproxyManagerTest, LifecycleTcp002, TestSize.Level1)
{
    // TCP 路径不变：nat DNAT 机制与 UDP TPROXY 并行，互不影响
    std::string redirectorId;
    ASSERT_EQ(instance_->CreateRedirector(TEST_BUNDLE, TEST_GROUP_ID, TEST_PRIORITY, redirectorId),
        TRAFFICFILTER_OK);
    TrafficFilterRedirectRule rule = CreateUdpTestRule();
    rule.protocol_ = NETTRAFFICFILTER_PROTO_TCP;
    rule.proxyIp_.family_ = static_cast<int32_t>(TrafficFilterIPFamily::IP_FAMILY_V4);
    inet_pton(AF_INET, "127.0.0.1", rule.proxyIp_.addr_);
    rule.proxyPort_ = TEST_TPROXY_PORT;
    int32_t addRet = instance_->AddRedirectRule(redirectorId, &rule);
    EXPECT_TRUE(addRet == TRAFFICFILTER_OK || addRet == OH_TRAFFICFILTER_ERROR_TPROXY_ERROR ||
        addRet == -1);
    auto redirector = instance_->redirectors_[redirectorId];
    ASSERT_NE(redirector, nullptr);
    // TCP 规则不触发 TPROXY 资源（nat DNAT 不需要 mark/tableId/透明 socket）
    EXPECT_FALSE(redirector->GetTproxyResource().valid);
    EXPECT_EQ(instance_->DestroyRedirector(redirectorId), TRAFFICFILTER_OK);
}

/* ============================================================
 * 用例组⑥：ABI 兼容 —— IPC 旧报文（无扩展段）解析行为不变
 * 旧写方报文 = 完整报文截去尾部扩展段字节；解析须成功且扩展段为默认 0。
 * ============================================================ */
class TproxyRuleAbiTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown() {}
};

HWTEST_F(TproxyRuleAbiTest, MarshallingAndUnmarshalling001, TestSize.Level1)
{
    // 新写方全量往返：扩展段三字段值保持
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    rule.uidStart_ = TEST_UID_START;
    rule.uidEnd_ = TEST_UID_END;
    rule.tproxyLocalPort_ = TEST_TPROXY_PORT;
    rule.tproxyMark_ = TEST_MARK;
    rule.tproxyTableId_ = TEST_TABLE_ID_SECOND;
    Parcel parcel;
    EXPECT_TRUE(rule.Marshalling(parcel));
    sptr<TrafficFilterRedirectRule> result = TrafficFilterRedirectRule::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->priority_, rule.priority_);
    EXPECT_EQ(result->hookPoint_, rule.hookPoint_);
    EXPECT_EQ(result->protocol_, rule.protocol_);
    EXPECT_EQ(result->dstPort_.single_, rule.dstPort_.single_);
    EXPECT_EQ(result->uidStart_, rule.uidStart_);
    EXPECT_EQ(result->uidEnd_, rule.uidEnd_);
    EXPECT_EQ(result->tproxyLocalPort_, TEST_TPROXY_PORT);
    EXPECT_EQ(result->tproxyMark_, TEST_MARK);
    EXPECT_EQ(result->tproxyTableId_, TEST_TABLE_ID_SECOND);
}

HWTEST_F(TproxyRuleAbiTest, OldParcel001, TestSize.Level1)
{
    // 旧写方（§5.2 扩展前）：报文尾部无三字段 → 解析成功且扩展段为 0
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    rule.uidStart_ = TEST_UID_START;
    rule.uidEnd_ = TEST_UID_END;
    Parcel parcel;
    ASSERT_TRUE(rule.Marshalling(parcel));
    const size_t fullSize = parcel.GetDataSize();
    Parcel oldParcel;
    ASSERT_TRUE(oldParcel.WriteBuffer(reinterpret_cast<const void *>(parcel.GetData()),
        fullSize - sizeof(rule.tproxyLocalPort_) - sizeof(rule.tproxyMark_) -
        sizeof(rule.tproxyTableId_)));
    sptr<TrafficFilterRedirectRule> result = TrafficFilterRedirectRule::Unmarshalling(oldParcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->priority_, rule.priority_);
    EXPECT_EQ(result->protocol_, rule.protocol_);
    EXPECT_EQ(result->dstPort_.single_, rule.dstPort_.single_);
    EXPECT_EQ(result->uidStart_, rule.uidStart_);
    EXPECT_EQ(result->tproxyLocalPort_, 0U);  // 旧报文默认值：SA 自动分配语义
    EXPECT_EQ(result->tproxyMark_, 0U);
    EXPECT_EQ(result->tproxyTableId_, 0U);
}

HWTEST_F(TproxyRuleAbiTest, OldParcel002, TestSize.Level1)
{
    // 扩展段截断不齐（差 1 字节）：守卫可读字节数不足，扩展段整体跳过，旧字段不受损
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    Parcel parcel;
    ASSERT_TRUE(rule.Marshalling(parcel));
    const size_t fullSize = parcel.GetDataSize();
    Parcel oldParcel;
    ASSERT_TRUE(oldParcel.WriteBuffer(reinterpret_cast<const void *>(parcel.GetData()),
        fullSize - sizeof(rule.tproxyLocalPort_) - sizeof(rule.tproxyMark_) -
        sizeof(rule.tproxyTableId_) - 1));
    sptr<TrafficFilterRedirectRule> result = TrafficFilterRedirectRule::Unmarshalling(oldParcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->tproxyLocalPort_, 0U);
    EXPECT_EQ(result->tproxyMark_, 0U);
    EXPECT_EQ(result->tproxyTableId_, 0U);
    EXPECT_EQ(result->priority_, rule.priority_);
}

HWTEST_F(TproxyRuleAbiTest, OldParcel003, TestSize.Level1)
{
    // 更旧写方（srcMac 段之前）：srcMac 段与扩展段一并跳过，字段走默认值
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    rule.srcMacEnabled_ = true;
    rule.srcMac_[0] = 0x00;
    rule.srcMac_[1] = 0x11;
    Parcel parcel;
    ASSERT_TRUE(rule.Marshalling(parcel));
    const size_t fullSize = parcel.GetDataSize();
    Parcel oldParcel;
    ASSERT_TRUE(oldParcel.WriteBuffer(reinterpret_cast<const void *>(parcel.GetData()),
        fullSize - sizeof(rule.srcMac_) - sizeof(bool) - sizeof(rule.tproxyLocalPort_) -
        sizeof(rule.tproxyMark_) - sizeof(rule.tproxyTableId_)));
    sptr<TrafficFilterRedirectRule> result = TrafficFilterRedirectRule::Unmarshalling(oldParcel);
    ASSERT_NE(result, nullptr);
    EXPECT_FALSE(result->srcMacEnabled_);
    EXPECT_EQ(result->tproxyLocalPort_, 0U);
    EXPECT_EQ(result->tproxyMark_, 0U);
    EXPECT_EQ(result->tproxyTableId_, 0U);
    EXPECT_EQ(result->priority_, rule.priority_);
    EXPECT_EQ(result->dstPort_.single_, rule.dstPort_.single_);
}

HWTEST_F(TproxyRuleAbiTest, TruncatedParcel001, TestSize.Level1)
{
    // 恶意截断（连既有字段也不完整）：解析必须失败返回 nullptr，不崩溃
    TrafficFilterRedirectRule rule = CreateUdpFullRule();
    Parcel parcel;
    ASSERT_TRUE(rule.Marshalling(parcel));
    const size_t fullSize = parcel.GetDataSize();
    Parcel broken;
    ASSERT_TRUE(broken.WriteBuffer(reinterpret_cast<const void *>(parcel.GetData()), fullSize / 2));
    sptr<TrafficFilterRedirectRule> result = TrafficFilterRedirectRule::Unmarshalling(broken);
    EXPECT_EQ(result, nullptr);
}
} // namespace NetManagerStandard
} // namespace OHOS
