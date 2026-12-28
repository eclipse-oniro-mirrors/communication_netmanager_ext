/*
 * Copyright (C) 2023-2024 Huawei Device Co., Ltd.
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

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <net/if.h>
#include <ifaddrs.h>

#ifdef GTEST_API_
#define private public
#define protected public
#endif

#include "ffrt.h"
#include "ipc_skeleton.h"
#include "mdns_client.h"
#include "mdns_client_resume.h"
#include "mdns_common.h"
#include "discovery_callback_stub.h"
#include "registration_callback_stub.h"
#include "resolve_callback_stub.h"
#include "mock_i_discovery_callback_test.h"
#include "net_conn_client.h"
#include "netmanager_ext_test_security.h"
#include "netmgr_ext_log_wrapper.h"
#include "refbase.h"
#include "mdns_protocol_impl.h"
#include "mdns_service.h"

namespace OHOS {
namespace NetManagerStandard {
using namespace testing::ext;

constexpr int DEMO_PORT = 12345;
constexpr int TIME_ONE_MS = 1;
constexpr int TIME_TWO_MS = 2;
constexpr int TIME_FOUR_MS = 4;
constexpr int TIME_FIVE_MS = 5;
constexpr uint32_t DEFAULT_LOST_MS = 20000;
constexpr const char *DEMO_NAME = "ala";
constexpr const char *DEMO_TYPE = "_hellomdns._tcp";
constexpr int CLOSED_PORT = 1;
constexpr int PHASE_PTR = 1;
constexpr int PHASE_DOMAIN = 3;

static const TxtRecord g_txt{{"key", {'v', 'a', 'l', 'u', 'e'}}, {"null", {'\0'}}};

int64_t MilliSecondsSinceEpochTest()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

MDnsProtocolImpl::AnswerAdmissionContext MakeAnswerAdmission(
    const std::set<std::string> &packetPtrInstances, const std::set<std::string> &packetSrvDomains)
{
    MDnsProtocolImpl::AnswerAdmissionContext admission;
    admission.packetPtrInstances = packetPtrInstances;
    admission.packetSrvDomains = packetSrvDomains;
    return admission;
}

enum class EventType {
    UNKNOWN,
    REGISTER,
    FOUND,
    LOST,
    RESOLVE,
};

std::mutex g_mtx;
std::condition_variable g_cv;
int g_register = 0;
int g_found = 0;
int g_lost = 0;
int g_resolve = 0;

class MDnsTestRegistrationCallback : public RegistrationCallbackStub {
public:
    explicit MDnsTestRegistrationCallback(const MDnsServiceInfo &info) : expected_(info) {}
    virtual ~MDnsTestRegistrationCallback() = default;
    int32_t HandleRegister(const MDnsServiceInfo &info, int32_t retCode) override { return 0; }
    int32_t HandleUnRegister(const MDnsServiceInfo &info, int32_t retCode) override { return 0; }
    int32_t HandleRegisterResult(const MDnsServiceInfo &info, int32_t retCode) override
    {
        g_mtx.lock();
        EXPECT_EQ(retCode, NETMANAGER_EXT_SUCCESS);
        std::cerr << "registered instance " << info.name + MDNS_DOMAIN_SPLITER_STR + info.type << "\n";
        EXPECT_EQ(expected_.name, info.name);
        EXPECT_EQ(expected_.type, info.type);
        EXPECT_EQ(expected_.port, info.port);
        g_register++;
        g_mtx.unlock();
        g_cv.notify_one();
        return NETMANAGER_EXT_SUCCESS;
    }
    MDnsServiceInfo expected_;
};

class MDnsTestDiscoveryCallback : public DiscoveryCallbackStub {
public:
    explicit MDnsTestDiscoveryCallback(const std::vector<MDnsServiceInfo> &info) : expected_(info) {}
    virtual ~MDnsTestDiscoveryCallback() = default;
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override { return 0; }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override { return 0; }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        g_mtx.lock();
        EXPECT_EQ(retCode, NETMANAGER_EXT_SUCCESS);
        std::cerr << "found instance " << info.name + MDNS_DOMAIN_SPLITER_STR + info.type << "\n";
        EXPECT_TRUE(std::find_if(expected_.begin(), expected_.end(),
                                 [&](auto const &x) { return x.name == info.name; }) != expected_.end());
        EXPECT_TRUE(std::find_if(expected_.begin(), expected_.end(),
                                 [&](auto const &x) { return x.type == info.type; }) != expected_.end());
        g_found++;
        g_mtx.unlock();
        g_cv.notify_one();
        return NETMANAGER_EXT_SUCCESS;
    }

    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override
    {
        g_mtx.lock();
        EXPECT_EQ(retCode, NETMANAGER_EXT_SUCCESS);
        std::cerr << "lost instance " << info.name + MDNS_DOMAIN_SPLITER_STR + info.type << "\n";
        EXPECT_TRUE(std::find_if(expected_.begin(), expected_.end(),
                                 [&](auto const &x) { return x.name == info.name; }) != expected_.end());
        EXPECT_TRUE(std::find_if(expected_.begin(), expected_.end(),
                                 [&](auto const &x) { return x.type == info.type; }) != expected_.end());
        g_lost++;
        g_mtx.unlock();
        g_cv.notify_one();
        return NETMANAGER_EXT_SUCCESS;
    }
    std::vector<MDnsServiceInfo> expected_;
};

class MDnsTestResolveCallback : public ResolveCallbackStub {
public:
    explicit MDnsTestResolveCallback(const MDnsServiceInfo &info) : expected_(info) {}
    virtual ~MDnsTestResolveCallback() = default;
    int32_t HandleResolveResult(const MDnsServiceInfo &info, int32_t retCode) override
    {
        g_mtx.lock();
        EXPECT_EQ(retCode, NETMANAGER_EXT_SUCCESS);
        std::cerr << "resolved instance " << info.addr + MDNS_HOSTPORT_SPLITER_STR + std::to_string(info.port) << "\n";
        EXPECT_EQ(expected_.name, info.name);
        EXPECT_EQ(expected_.type, info.type);
        EXPECT_EQ(expected_.port, info.port);
        EXPECT_EQ(expected_.txtRecord, info.txtRecord);
        g_resolve++;
        g_mtx.unlock();
        g_cv.notify_one();
        return NETMANAGER_EXT_SUCCESS;
    }
    MDnsServiceInfo expected_;
};

class MDnsDeathAwareDiscoveryCallback : public MockIDiscoveryCallbackTest {
public:
    bool AddDeathRecipient(const sptr<IRemoteObject::DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
    bool RemoveDeathRecipient(const sptr<IRemoteObject::DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
};

class MDnsDeathAwareRegistrationCallback : public RegistrationCallbackStub {
public:
    int32_t HandleRegister(const MDnsServiceInfo &info, int32_t retCode) override
    {
        (void)info;
        (void)retCode;
        return 0;
    }
    int32_t HandleUnRegister(const MDnsServiceInfo &info, int32_t retCode) override
    {
        (void)info;
        (void)retCode;
        return 0;
    }
    int32_t HandleRegisterResult(const MDnsServiceInfo &info, int32_t retCode) override
    {
        (void)info;
        registerResultCount++;
        registerResultCode = retCode;
        return 0;
    }
    bool AddDeathRecipient(const sptr<IRemoteObject::DeathRecipient> &recipient) override
    {
        (void)recipient;
        addDeathCount++;
        return addDeathRet;
    }
    bool RemoveDeathRecipient(const sptr<IRemoteObject::DeathRecipient> &recipient) override
    {
        (void)recipient;
        removeDeathCount++;
        return true;
    }
    bool addDeathRet = true;
    int addDeathCount = 0;
    int removeDeathCount = 0;
    std::atomic<int> registerResultCount{0};
    std::atomic<int32_t> registerResultCode{0};
};

class MDnsTestDeathRecipient : public IRemoteObject::DeathRecipient {
public:
    void OnRemoteDied(const wptr<IRemoteObject> &remote) override
    {
        (void)remote;
    }
};

void EnsureServiceDeathRecipient(const std::shared_ptr<MDnsService> &service)
{
    if (service->deathRecipient_ == nullptr) {
        service->deathRecipient_ = sptr<IRemoteObject::DeathRecipient>(new (std::nothrow) MDnsTestDeathRecipient());
    }
    if (service->serviceDeathRecipient_ == nullptr) {
        service->serviceDeathRecipient_ = sptr<MDnsService::MdnsServiceCallbackDeathRecipient>::MakeSptr(*service);
    }
}

void FlushManagerRegisterTasks()
{
    auto &manager = MDnsManager::GetInstance();
    manager.impl_->RunTaskQueue(manager.impl_->criticalTaskQueue_);
    manager.impl_->RunTaskQueue(manager.impl_->taskQueue_);
    // The listener thread may consume the task concurrently with the test flush; wait briefly for it.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

void WaitRegisterResult(const sptr<MDnsDeathAwareRegistrationCallback> &cb, int expected = 1)
{
    auto &manager = MDnsManager::GetInstance();
    for (int i = 0; i < 100 && cb->registerResultCount.load() < expected; ++i) {
        manager.impl_->RunTaskQueue(manager.impl_->criticalTaskQueue_);
        manager.impl_->RunTaskQueue(manager.impl_->taskQueue_);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

class MDnsCountingDiscoveryCallback : public DiscoveryCallbackStub {
public:
    MDnsCountingDiscoveryCallback() = default;
    virtual ~MDnsCountingDiscoveryCallback() = default;
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        foundCount++;
        foundServices.emplace_back(info);
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override
    {
        lostCount++;
        lostServices.emplace_back(info);
        return NETMANAGER_EXT_SUCCESS;
    }
    int foundCount = 0;
    int lostCount = 0;
    std::vector<MDnsServiceInfo> foundServices;
    std::vector<MDnsServiceInfo> lostServices;
};

class MDnsClientResumeTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void MDnsClientResumeTest::SetUpTestCase() {}

void MDnsClientResumeTest::TearDownTestCase() {}

void MDnsClientResumeTest::SetUp() {}

void MDnsClientResumeTest::TearDown() {}

class MDnsClientTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void MDnsClientTest::SetUpTestCase() {}

void MDnsClientTest::TearDownTestCase() {}

void MDnsClientTest::SetUp() {}

void MDnsClientTest::TearDown() {}

class MDnsServerTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void MDnsServerTest::SetUpTestCase() {}

void MDnsServerTest::TearDownTestCase() {}

void MDnsServerTest::SetUp() {}

void MDnsServerTest::TearDown() {}

class MDnsProtocolImplTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void MDnsProtocolImplTest::SetUpTestCase() {}

void MDnsProtocolImplTest::TearDownTestCase() {}

void MDnsProtocolImplTest::SetUp() {}

void MDnsProtocolImplTest::TearDown() {}

class MDnsServiceTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void MDnsServiceTest::SetUpTestCase() {}

void MDnsServiceTest::TearDownTestCase() {}

void MDnsServiceTest::SetUp() {}

void MDnsServiceTest::TearDown() {}


struct MdnsClientTestParams {
    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    sptr<MDnsTestRegistrationCallback> registration;
    sptr<MDnsTestRegistrationCallback> registrationBack;
    sptr<MDnsTestDiscoveryCallback> discovery;
    sptr<MDnsTestDiscoveryCallback> discoveryBack;
    sptr<MDnsTestResolveCallback> resolve;
    sptr<MDnsTestResolveCallback> resolveBack;
};

void DoTestForMdnsClient(MdnsClientTestParams param)
{
    NetManagerExtAccessToken token;
    bool flag = false;
    NetConnClient::GetInstance().HasDefaultNet(flag);
    if (!flag) {
        return;
    }
    std::unique_lock<std::mutex> lock(g_mtx);
    DelayedSingleton<MDnsClient>::GetInstance()->RegisterService(param.info, param.registration);
    DelayedSingleton<MDnsClient>::GetInstance()->RegisterService(param.infoBack, param.registrationBack);
    if (!g_cv.wait_for(lock, std::chrono::seconds(TIME_FIVE_MS), []() { return g_register == TIME_TWO_MS; })) {
        FAIL();
    }
    DelayedSingleton<MDnsClient>::GetInstance()->StartDiscoverService(param.info.type, param.discovery);
    DelayedSingleton<MDnsClient>::GetInstance()->StartDiscoverService(param.info.type, param.discoveryBack);
    if (!g_cv.wait_for(lock, std::chrono::seconds(TIME_FIVE_MS), []() { return g_found >= TIME_FOUR_MS; })) {
        FAIL();
    }
    DelayedSingleton<MDnsClient>::GetInstance()->ResolveService(param.info, param.resolve);
    if (!g_cv.wait_for(lock, std::chrono::seconds(TIME_FIVE_MS), []() { return g_resolve >= TIME_ONE_MS; })) {
        FAIL();
    }
    DelayedSingleton<MDnsClient>::GetInstance()->ResolveService(param.infoBack, param.resolveBack);
    if (!g_cv.wait_for(lock, std::chrono::seconds(TIME_FIVE_MS), []() { return g_resolve >= TIME_TWO_MS; })) {
        FAIL();
    }
    DelayedSingleton<MDnsClient>::GetInstance()->StopDiscoverService(param.discovery);
    DelayedSingleton<MDnsClient>::GetInstance()->StopDiscoverService(param.discoveryBack);
    if (!g_cv.wait_for(lock, std::chrono::seconds(TIME_FIVE_MS), []() { return g_lost >= TIME_ONE_MS; })) {
        FAIL();
    }
    DelayedSingleton<MDnsClient>::GetInstance()->UnRegisterService(param.registration);
    DelayedSingleton<MDnsClient>::GetInstance()->UnRegisterService(param.registrationBack);

    std::this_thread::sleep_for(std::chrono::seconds(TIME_ONE_MS));

    DelayedSingleton<MDnsClient>::GetInstance()->RestartResume();
}

HWTEST_F(MDnsClientResumeTest, ResumeTest001, TestSize.Level1)
{
    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    info.SetAttrMap(g_txt);

    sptr<MDnsTestRegistrationCallback> registration(new (std::nothrow) MDnsTestRegistrationCallback(info));
    sptr<MDnsTestDiscoveryCallback> discovery(new (std::nothrow) MDnsTestDiscoveryCallback({info, infoBack}));
    ASSERT_NE(registration, nullptr);
    ASSERT_NE(discovery, nullptr);

    int32_t ret = MDnsClientResume::GetInstance().SaveRegisterService(info, registration);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().SaveRegisterService(info, registration);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().SaveStartDiscoverService(info.type, discovery);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().SaveStartDiscoverService(info.type, discovery);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().RemoveRegisterService(registration);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().RemoveRegisterService(registration);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().RemoveStopDiscoverService(discovery);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    ret = MDnsClientResume::GetInstance().RemoveStopDiscoverService(discovery);
    EXPECT_EQ(ret, NETMANAGER_EXT_SUCCESS);

    MDnsClientResume::GetInstance().ReRegisterService();

    MDnsClientResume::GetInstance().RestartDiscoverService();
}

HWTEST_F(MDnsServerTest, ServerTest, TestSize.Level1)
{
    MDnsServiceInfo info;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    TxtRecord txt{};
    info.SetAttrMap(txt);
    info.SetAttrMap(g_txt);
    auto retMap = info.GetAttrMap();
    EXPECT_NE(retMap.size(), 0);

    MessageParcel parcel;
    auto retMar = info.Marshalling(parcel);
    EXPECT_EQ(retMar, true);

    auto serviceInfo = info.Unmarshalling(parcel);
    retMar = info.Marshalling(parcel, serviceInfo);
    EXPECT_EQ(retMar, true);
}

/**
 * @tc.name: MDnsCommonTest001
 * @tc.desc: Test MDnsServerTest
 * @tc.type: FUNC
 */
HWTEST_F(MDnsServerTest, MDnsCommonTest001, TestSize.Level1)
{
    std::string testStr = "abbcccddddcccbba";
    for (size_t i = 0; i < testStr.size(); ++i) {
    EXPECT_TRUE(EndsWith(testStr, testStr.substr(i)));
    }

    for (size_t i = 0; i < testStr.size(); ++i) {
    EXPECT_TRUE(StartsWith(testStr, testStr.substr(0, testStr.size() - i)));
    }

    auto lhs = Split(testStr, 'c');
    auto rhs = std::vector<std::string_view>{
        "abb",
        "dddd",
        "bba",
    };
    EXPECT_EQ(lhs, rhs);
}

/**
 * @tc.name: MDnsCommonTest002
 * @tc.desc: Test MDnsServerTest
 * @tc.type: FUNC
 */
HWTEST_F(MDnsServerTest, MDnsCommonTest002, TestSize.Level1)
{
    constexpr size_t isNameIndex = 1;
    constexpr size_t isTypeIndex = 2;
    constexpr size_t isInstanceIndex = 3;
    constexpr size_t isDomainIndex = 4;
    std::vector<std::tuple<std::string, bool, bool, bool, bool>> test = {
        {"abbcccddddcccbba", true,  false, false, true },
        {"",                 false, false, false, true },
        {"a.b",              true,  false, false, true },
        {"_xxx.tcp",         true,  false, false, true },
        {"xxx._tcp",         true,  false, false, true },
        {"xxx.yyy",          true,  false, false, true },
        {"xxx.yyy",          true,  false, false, true },
        {"_xxx._yyy",        true,  false, false, true },
        {"hello._ipp._tcp",  true,  false, true,  true },
        {"_x._y._tcp",       true,  false, true,  true },
        {"_ipp._tcp",        true,  true,  false, true },
        {"_http._tcp",       true,  true,  false, true },
    };

    for (auto line : test) {
        EXPECT_EQ(IsNameValid(std::get<0>(line)), std::get<isNameIndex>(line));
        EXPECT_EQ(IsTypeValid(std::get<0>(line)), std::get<isTypeIndex>(line));
        EXPECT_EQ(IsInstanceValid(std::get<0>(line)), std::get<isInstanceIndex>(line));
        EXPECT_EQ(IsDomainValid(std::get<0>(line)), std::get<isDomainIndex>(line));
    }

    EXPECT_TRUE(IsPortValid(22));
    EXPECT_TRUE(IsPortValid(65535));
    EXPECT_TRUE(IsPortValid(0));
    EXPECT_FALSE(IsPortValid(-1));
    EXPECT_FALSE(IsPortValid(65536));
}

/**
 * @tc.name: MDnsCommonTest003
 * @tc.desc: Test MDnsServerTest
 * @tc.type: FUNC
 */
HWTEST_F(MDnsServerTest, MDnsCommonTest003, TestSize.Level1)
{
    std::string instance = "hello._ipp._tcp";
    std::string instance1 = "_x._y._tcp";
    std::string name;
    std::string type;
    ExtractNameAndType(instance, name, type);
    EXPECT_EQ(name, "hello");
    EXPECT_EQ(type, "_ipp._tcp");

    ExtractNameAndType(instance1, name, type);
    EXPECT_EQ(name, "_x");
    EXPECT_EQ(type, "_y._tcp");
}

HWTEST_F(MDnsServerTest, MDnsServerBranchTest001, TestSize.Level1)
{
    std::string serviceType = "test";
    sptr<IDiscoveryCallback> callback = new (std::nothrow) MockIDiscoveryCallbackTest();
    EXPECT_TRUE(callback != nullptr);
    auto ret = DelayedSingleton<MDnsClient>::GetInstance()->StartDiscoverService(serviceType, callback);
    EXPECT_EQ(ret, NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    ret = DelayedSingleton<MDnsClient>::GetInstance()->StopDiscoverService(callback);
    EXPECT_EQ(ret, NET_MDNS_ERR_CALLBACK_NOT_FOUND);

    callback = nullptr;
    ret = DelayedSingleton<MDnsClient>::GetInstance()->StartDiscoverService(serviceType, callback);
    EXPECT_EQ(ret, NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    ret = DelayedSingleton<MDnsClient>::GetInstance()->StopDiscoverService(callback);
    EXPECT_EQ(ret, NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

/**
 * @tc.name: MDnsProtocolImplCesTest001
 * @tc.desc: Test SetScreenState
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, MDnsProtocolImplCesTest001, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->SubscribeCes();

    EXPECT_NE(mDnsProtocolImpl->subscriber_, nullptr);

    mDnsProtocolImpl->SubscribeCes();
    mDnsProtocolImpl->SetScreenState(true);
    mDnsProtocolImpl->SetScreenState(false);
}

/**
 * @tc.name: MDnsProtocolImplCesTest002
 * @tc.desc: Test OnReceiveEvent
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, MDnsProtocolImplCesTest002, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->SubscribeCes();

    EventFwk::CommonEventData eventData;
    EventFwk::Want want;
    want.SetAction(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_ON);
    eventData.SetWant(want);
    mDnsProtocolImpl->subscriber_->OnReceiveEvent(eventData);

    want.SetAction(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_OFF);
    eventData.SetWant(want);
    mDnsProtocolImpl->subscriber_->OnReceiveEvent(eventData);

    EXPECT_NE(mDnsProtocolImpl->subscriber_, nullptr);
}

HWTEST_F(MDnsClientTest, RegisterServiceTest001, TestSize.Level1)
{
    MDnsClient mdnsclient;
    MDnsServiceInfo serviceInfo;
    serviceInfo.name = "1234";
    serviceInfo.type = "_xyz._udp";
    serviceInfo.port = 123;
    sptr<IRegistrationCallback> cb;
    EXPECT_EQ(mdnsclient.RegisterService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    serviceInfo.name = "12.34";
    EXPECT_EQ(mdnsclient.RegisterService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsClientTest, UnRegisterServiceTest001, TestSize.Level1)
{
    MDnsClient mdnsclient;
    sptr<IRegistrationCallback> cb;
    EXPECT_EQ(mdnsclient.UnRegisterService(cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsClientTest, StartDiscoverServiceTest001, TestSize.Level1)
{
    std::string serviceType = "_xyz._udp";
    MDnsClient mdnsclient;
    sptr<IDiscoveryCallback> cb;
    EXPECT_EQ(mdnsclient.StartDiscoverService(serviceType, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsClientTest, ResolveServiceTest001, TestSize.Level1)
{
    MDnsClient mdnsclient;
    MDnsServiceInfo serviceInfo;
    serviceInfo.name = "1234";
    serviceInfo.type = "_xyz.udp";
    serviceInfo.port = 123;
    sptr<IResolveCallback> cb;
    EXPECT_EQ(mdnsclient.ResolveService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    serviceInfo.name = "12.34";
    EXPECT_EQ(mdnsclient.ResolveService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    serviceInfo.name = "1234";
    serviceInfo.type = "_xyz._udp";
    EXPECT_EQ(mdnsclient.ResolveService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    serviceInfo.name = "12.34";
    EXPECT_EQ(mdnsclient.ResolveService(serviceInfo, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsProtocolImplTest, InitTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    EXPECT_NE(mDnsProtocolImpl, nullptr);
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->config_.configAllIface = false;
    mDnsProtocolImpl->Init();
}

HWTEST_F(MDnsProtocolImplTest, BrowseTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->lastRunTime = -1;
    MDnsProtocolImpl::SetScreenState(true);
    bool ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    MDnsProtocolImpl::SetScreenState(false);
    ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);

    mDnsProtocolImpl->lastRunTime = 1;
    MDnsProtocolImpl::SetScreenState(true);
    ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    MDnsProtocolImpl::SetScreenState(false);
    ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    MDnsProtocolImpl::SetScreenState(true);
}

/**
 * @tc.name: BrowseTest002
 * @tc.desc: Test Browse with screen off: cleanup continues while query multicast is skipped
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, BrowseTest002, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->typeCallbacks_.clear();
    mDnsProtocolImpl->cacheMap_.clear();

    std::string key = "_test._tcp.local";
    MDnsProtocolImpl::Result expired;
    expired.serviceName = "svc";
    expired.serviceType = "_test._tcp";
    expired.state = MDnsProtocolImpl::State::LIVE;
    mDnsProtocolImpl->lastRunTime = MilliSecondsSinceEpochTest();
    expired.refrehTime = mDnsProtocolImpl->lastRunTime - DEFAULT_LOST_MS - 1;
    mDnsProtocolImpl->browserMap_[key].push_back(expired);

    MDnsProtocolImpl::SetScreenState(false);
    mDnsProtocolImpl->lastRunTime = -1;
    bool ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    EXPECT_TRUE(mDnsProtocolImpl->browserMap_[key].empty());

    mDnsProtocolImpl->browserMap_[key].push_back(expired);
    MDnsProtocolImpl::SetScreenState(true);
    mDnsProtocolImpl->lastRunTime = -1;
    ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    EXPECT_TRUE(mDnsProtocolImpl->browserMap_[key].empty());

    mDnsProtocolImpl->browserMap_[key].push_back(expired);
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    mDnsProtocolImpl->typeCallbacks_[key] = {cb};
    mDnsProtocolImpl->lastRunTime = -1;
    ret = mDnsProtocolImpl->Browse();
    EXPECT_EQ(ret, false);
    EXPECT_TRUE(mDnsProtocolImpl->browserMap_[key].empty());

    mDnsProtocolImpl->typeCallbacks_.clear();
    MDnsProtocolImpl::SetScreenState(true);
}

HWTEST_F(MDnsProtocolImplTest, TriggerRefreshWhenListenerStoppedTest, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    EXPECT_FALSE(mDnsProtocolImpl->listener_.runningFlag_);
    int savedWriteFd = mDnsProtocolImpl->listener_.ctrlPair_[1];
    mDnsProtocolImpl->listener_.ctrlPair_[1] = -1;
    mDnsProtocolImpl->listener_.TriggerRefresh();
    mDnsProtocolImpl->listener_.ctrlPair_[1] = savedWriteFd;
    for (int i = 0; i < 100000; ++i) {
        mDnsProtocolImpl->listener_.TriggerRefresh();
    }
    EXPECT_EQ(mDnsProtocolImpl->GetSrvMapSize(), 0u);
}

HWTEST_F(MDnsProtocolImplTest, ConnectControlTest001, TestSize.Level0)
{
    int32_t sockfd = 0;
    sockaddr serverAddr;
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    int32_t result = mDnsProtocolImpl->ConnectControl(sockfd, &serverAddr);
    EXPECT_EQ(result, NETMANAGER_EXT_ERR_INTERNAL);
}

HWTEST_F(MDnsProtocolImplTest, IsConnectivityTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    bool result = mDnsProtocolImpl->IsConnectivity("", 1234);
    EXPECT_FALSE(result);

    result = mDnsProtocolImpl->IsConnectivity("192.168.1.1", 1234);
    EXPECT_FALSE(result);
}

HWTEST_F(MDnsProtocolImplTest, HandleOfflineServiceTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::vector<MDnsProtocolImpl::Result> res;
    mDnsProtocolImpl->handleOfflineService("test_key", res);

    MDnsProtocolImpl::Result result;
    result.state = MDnsProtocolImpl::State::LIVE;
    result.refrehTime = mDnsProtocolImpl->lastRunTime - DEFAULT_LOST_MS + 1;
    res.push_back(result);
    mDnsProtocolImpl->handleOfflineService("test_key", res);
    EXPECT_EQ(mDnsProtocolImpl->lastRunTime, -1);
}

/**
 * @tc.name: HandleOfflineServiceTest002
 * @tc.desc: Test handleOfflineService erases DEAD entries regardless of refresh time
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, HandleOfflineServiceTest002, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->typeCallbacks_.clear();
    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->lastRunTime = MilliSecondsSinceEpochTest();

    MDnsProtocolImpl::Result dead;
    dead.serviceName = "deadsvc";
    dead.serviceType = "_test._tcp";
    dead.state = MDnsProtocolImpl::State::DEAD;
    dead.refrehTime = MilliSecondsSinceEpochTest();
    std::string fullName =
        mDnsProtocolImpl->Decorated(dead.serviceName + MDNS_DOMAIN_SPLITER_STR + dead.serviceType);
    mDnsProtocolImpl->cacheMap_[fullName].addr = "127.0.0.1";

    MDnsProtocolImpl::Result alive;
    alive.serviceName = "livesvc";
    alive.serviceType = "_test._tcp";
    alive.state = MDnsProtocolImpl::State::LIVE;
    alive.refrehTime = MilliSecondsSinceEpochTest();

    std::vector<MDnsProtocolImpl::Result> res;
    res.push_back(dead);
    res.push_back(alive);
    mDnsProtocolImpl->handleOfflineService("test_key", res);
    EXPECT_EQ(res.size(), 1);
    EXPECT_EQ(res[0].serviceName, "livesvc");
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.find(fullName), mDnsProtocolImpl->cacheMap_.end());
}

/**
 * @tc.name: HandleOfflineServiceTest003
 * @tc.desc: Test handleOfflineService defers entries beyond connectivity check limit per round
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, HandleOfflineServiceTest003, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->typeCallbacks_.clear();
    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->lastRunTime = MilliSecondsSinceEpochTest();

    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    mDnsProtocolImpl->typeCallbacks_["test_key"] = {cb};
    auto &manager = MDnsManager::GetInstance();
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb] = "test_key";
    }

    constexpr int entryCount = 9;
    std::vector<MDnsProtocolImpl::Result> res;
    for (int i = 0; i < entryCount; ++i) {
        MDnsProtocolImpl::Result r;
        r.serviceName = "svc" + std::to_string(i);
        r.serviceType = "_test._tcp";
        r.state = MDnsProtocolImpl::State::LIVE;
        r.refrehTime = mDnsProtocolImpl->lastRunTime - DEFAULT_LOST_MS - 1;
        res.push_back(r);
        std::string fullName =
            mDnsProtocolImpl->Decorated(r.serviceName + MDNS_DOMAIN_SPLITER_STR + r.serviceType);
        mDnsProtocolImpl->cacheMap_[fullName].addr = "";
        mDnsProtocolImpl->cacheMap_[fullName].port = CLOSED_PORT;
    }

    mDnsProtocolImpl->handleOfflineService("test_key", res);
    EXPECT_EQ(res.size(), 1);
    EXPECT_EQ(res[0].serviceName, "svc8");

    mDnsProtocolImpl->handleOfflineService("test_key", res);
    EXPECT_TRUE(res.empty());

    auto countingCb = static_cast<MDnsCountingDiscoveryCallback *>(cb.GetRefPtr());
    ASSERT_NE(countingCb, nullptr);
    EXPECT_EQ(countingCb->lostCount, entryCount);
    mDnsProtocolImpl->typeCallbacks_.clear();
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb);
    }
}

/**
 * @tc.name: HandleOfflineServiceTest004
 * @tc.desc: Test handleOfflineService keeps expired entry when connectivity check succeeds
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, HandleOfflineServiceTest004, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->typeCallbacks_.clear();
    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->lastRunTime = MilliSecondsSinceEpochTest();

    int listenFd = socket(AF_INET, SOCK_STREAM, 0);
    ASSERT_GE(listenFd, 0);
    struct sockaddr_in listenAddr {};
    listenAddr.sin_family = AF_INET;
    listenAddr.sin_addr.s_addr = inet_addr("127.0.0.1");
    listenAddr.sin_port = 0;
    ASSERT_EQ(bind(listenFd, reinterpret_cast<sockaddr *>(&listenAddr), sizeof(listenAddr)), 0);
    ASSERT_EQ(listen(listenFd, 1), 0);
    socklen_t addrLen = sizeof(listenAddr);
    ASSERT_EQ(getsockname(listenFd, reinterpret_cast<sockaddr *>(&listenAddr), &addrLen), 0);
    int listenPort = ntohs(listenAddr.sin_port);

    MDnsProtocolImpl::Result r;
    r.serviceName = "reachsvc";
    r.serviceType = "_test._tcp";
    r.state = MDnsProtocolImpl::State::LIVE;
    r.refrehTime = mDnsProtocolImpl->lastRunTime - DEFAULT_LOST_MS - 1;
    std::string fullName = mDnsProtocolImpl->Decorated(r.serviceName + MDNS_DOMAIN_SPLITER_STR + r.serviceType);
    mDnsProtocolImpl->cacheMap_[fullName].addr = "127.0.0.1";
    mDnsProtocolImpl->cacheMap_[fullName].port = listenPort;

    std::vector<MDnsProtocolImpl::Result> res;
    res.push_back(r);
    mDnsProtocolImpl->handleOfflineService("test_key", res);
    EXPECT_EQ(res.size(), 1);
    EXPECT_EQ(res[0].state, MDnsProtocolImpl::State::LIVE);
    EXPECT_NE(mDnsProtocolImpl->cacheMap_.find(fullName), mDnsProtocolImpl->cacheMap_.end());

    close(listenFd);
}

HWTEST_F(MDnsProtocolImplTest, RegisterAndUnregisterTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    MDnsProtocolImpl::Result info;
    info.serviceName = "test_service";
    info.serviceType = "_test._tcp";
    info.port = 1234;

    std::vector<uint8_t> txtData;
    std::string txtStr = "test_txt";
    for (char c : txtStr) {
        txtData.push_back(static_cast<uint8_t>(c));
    }
    info.txt = txtData;

    EXPECT_GE(mDnsProtocolImpl->Register(info), NETMANAGER_EXT_SUCCESS);
    std::string name = mDnsProtocolImpl->Decorated(info.serviceName + MDNS_DOMAIN_SPLITER_STR + info.serviceType);
    EXPECT_NE(mDnsProtocolImpl->srvMap_.find(name), mDnsProtocolImpl->srvMap_.end());
    EXPECT_EQ(mDnsProtocolImpl->Register(info), NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE);

    EXPECT_EQ(mDnsProtocolImpl->UnRegister(info.serviceName + MDNS_DOMAIN_SPLITER_STR + info.serviceType),
        NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mDnsProtocolImpl->srvMap_.find(name), mDnsProtocolImpl->srvMap_.end());
    EXPECT_EQ(mDnsProtocolImpl->UnRegister(info.serviceName), NET_MDNS_ERR_SERVICE_INSTANCE_NOT_FOUND);
}

HWTEST_F(MDnsProtocolImplTest, RegisterTest001, TestSize.Level0)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    MDnsProtocolImpl::Result info;

    info.serviceName = "";
    info.serviceType = "_test._tcp";
    info.port = 1234;
    EXPECT_EQ(mDnsProtocolImpl->Register(info), NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    info.serviceName = "test_service";
    info.serviceType = "_test";
    EXPECT_EQ(mDnsProtocolImpl->Register(info), NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    info.serviceType = "_test._tcp";
    info.port = -1;
    EXPECT_EQ(mDnsProtocolImpl->Register(info), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsProtocolImplTest, DiscoveryFromCacheTest001, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string serviceType = "_test._tcp";
    std::string topDomain = "local";
    mDnsProtocolImpl->config_.topDomain = topDomain;

    std::string decoratedName = serviceType + topDomain;
    MDnsProtocolImpl::Result result;
    result.state = MDnsProtocolImpl::State::LIVE;
    mDnsProtocolImpl->browserMap_[decoratedName].push_back(result);

    class MockIDiscoveryCallback : public sptr<IDiscoveryCallback> {
    public:
        MockIDiscoveryCallback() = default;
        ~MockIDiscoveryCallback() = default;

        void HandleServiceFound(const MDnsServiceInfo &info, int32_t code) {
            EXPECT_EQ(code, NETMANAGER_EXT_SUCCESS);
        }
    };
    MockIDiscoveryCallback mockCallback;
    bool ret = mDnsProtocolImpl->DiscoveryFromCache(serviceType, mockCallback);
    EXPECT_TRUE(ret);
    EXPECT_FALSE(mDnsProtocolImpl->browserMap_[decoratedName].empty());

    result.state = MDnsProtocolImpl::State::REMOVE;
    mDnsProtocolImpl->browserMap_[decoratedName].push_back(result);
    ret = mDnsProtocolImpl->DiscoveryFromCache(serviceType, mockCallback);
    EXPECT_TRUE(ret);

    result.state = MDnsProtocolImpl::State::DEAD;
    mDnsProtocolImpl->browserMap_[decoratedName].push_back(result);
    ret = mDnsProtocolImpl->DiscoveryFromCache(serviceType, mockCallback);
    EXPECT_TRUE(ret);
}

HWTEST_F(MDnsProtocolImplTest, DiscoveryFromCacheTest002, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string serviceType = "nonexistent_service";
    std::string topDomain = "local";
    mDnsProtocolImpl->config_.topDomain = topDomain;

    mDnsProtocolImpl->browserMap_.clear();
    class MockIDiscoveryCallback : public sptr<IDiscoveryCallback> {
    public:
        MockIDiscoveryCallback() = default;
        ~MockIDiscoveryCallback() = default;

        void HandleServiceFound(const MDnsServiceInfo &info, int32_t code) {
            FAIL() << "Callback should not be called";
        }
    };
    MockIDiscoveryCallback mockCallback;
    bool ret = mDnsProtocolImpl->DiscoveryFromCache(serviceType, mockCallback);
    EXPECT_FALSE(ret);
    EXPECT_TRUE(mDnsProtocolImpl->browserMap_.empty());
}

HWTEST_F(MDnsProtocolImplTest, DiscoveryFromNetTest001, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string serviceType = "_test._tcp";
    std::string topDomain = "local";
    mDnsProtocolImpl->config_.topDomain = topDomain;

    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->taskOnChange_.clear();
    mDnsProtocolImpl->cacheMap_.clear();

    class MockIDiscoveryCallback : public sptr<IDiscoveryCallback> {
    public:
        MockIDiscoveryCallback() = default;
        ~MockIDiscoveryCallback() = default;

        void HandleServiceFound(const MDnsServiceInfo &info, int32_t code) {
            EXPECT_EQ(code, NETMANAGER_EXT_SUCCESS);
        }

        void HandleServiceLost(const MDnsServiceInfo &info, int32_t code) {
            EXPECT_EQ(code, NETMANAGER_EXT_SUCCESS);
        }
    };
    MockIDiscoveryCallback mockCallback;
    bool ret = mDnsProtocolImpl->DiscoveryFromNet(serviceType, mockCallback);
    EXPECT_TRUE(ret);
    std::string decoratedName = serviceType + topDomain;
    EXPECT_FALSE(mDnsProtocolImpl->browserMap_.find(decoratedName) == mDnsProtocolImpl->browserMap_.end());
    EXPECT_FALSE(mDnsProtocolImpl->typeCallbacks_.find(decoratedName) == mDnsProtocolImpl->typeCallbacks_.end());
}

HWTEST_F(MDnsProtocolImplTest, ResolveInstanceFromCacheTest001, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string instanceName = "test_instance.local";
    std::string domain = "test_domain.local";
    std::string topDomain = "local";
    mDnsProtocolImpl->config_.topDomain = topDomain;

    class MockIResolveCallback : public sptr<IResolveCallback> {
    public:
        MockIResolveCallback() = default;
        ~MockIResolveCallback() = default;

        bool handleResolveResultCalled = false;

        void HandleResolveResult(const MDnsServiceInfo &info, int32_t code) {
            handleResolveResultCalled = true;
        }
    };
    MockIResolveCallback mockCallback;

    MDnsProtocolImpl::Result result;
    result.domain = domain;
    result.addr = "192.168.1.1";
    result.ipv6 = false;
    result.ttl = 100;
    result.refrehTime = MilliSecondsSinceEpochTest() - 50000;
    mDnsProtocolImpl->cacheMap_[instanceName] = result;
    bool ret = mDnsProtocolImpl->ResolveInstanceFromCache(instanceName, mockCallback);
    EXPECT_TRUE(ret);
    EXPECT_FALSE(mDnsProtocolImpl->taskQueue_.empty());
    auto task = mDnsProtocolImpl->taskQueue_.front();
    task();

    mockCallback.handleResolveResultCalled = false;
    mDnsProtocolImpl->taskQueue_.clear();
    mDnsProtocolImpl->cacheMap_.clear();

    result.domain = domain;
    result.addr = "";
    result.ipv6 = false;
    result.ttl = 100;
    result.refrehTime = MilliSecondsSinceEpochTest() - 50000;

    mDnsProtocolImpl->cacheMap_[instanceName] = result;
    ret = mDnsProtocolImpl->ResolveInstanceFromCache(instanceName, mockCallback);
    EXPECT_TRUE(ret);
    EXPECT_FALSE(mDnsProtocolImpl->taskOnChange_[domain].empty());
    auto eventTask = mDnsProtocolImpl->taskOnChange_[domain].front();
    eventTask();

    mockCallback.handleResolveResultCalled = false;
    mDnsProtocolImpl->taskQueue_.clear();
    mDnsProtocolImpl->taskOnChange_.clear();
    mDnsProtocolImpl->cacheMap_.clear();

    ret = mDnsProtocolImpl->ResolveInstanceFromCache(instanceName, mockCallback);
    EXPECT_FALSE(ret);
    EXPECT_TRUE(mDnsProtocolImpl->taskQueue_.empty());
    EXPECT_TRUE(mDnsProtocolImpl->taskOnChange_.empty());
}

HWTEST_F(MDnsProtocolImplTest, ResolveFromCacheTest001, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string domain = "nonexistent_domain";
    mDnsProtocolImpl->browserMap_.clear();
    class MockIResolveCallback : public sptr<IResolveCallback> {
    public:
        MockIResolveCallback() = default;
        ~MockIResolveCallback() = default;

        void HandleResolveResult(const MDnsServiceInfo &info, int32_t code) {
            FAIL() << "Callback should not be called";
        }
    };
    MockIResolveCallback mockCallback;
    bool ret = mDnsProtocolImpl->ResolveFromCache(domain, mockCallback);
    EXPECT_FALSE(ret);
    EXPECT_TRUE(mDnsProtocolImpl->browserMap_.empty());
}

HWTEST_F(MDnsProtocolImplTest, ResolveFromCacheTest002, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string domain = "valid_domain";
    mDnsProtocolImpl->cacheMap_[domain].addr = "127.0.0.1";
    mDnsProtocolImpl->cacheMap_[domain].ttl = 1000;
    mDnsProtocolImpl->cacheMap_[domain].refrehTime = MilliSecondsSinceEpochTest() - 500;
    mDnsProtocolImpl->browserMap_.clear();
    class MockIResolveCallback : public sptr<IResolveCallback> {
    public:
        MockIResolveCallback() = default;
        ~MockIResolveCallback() = default;

        void HandleResolveResult(const MDnsServiceInfo &info, int32_t code) {
            FAIL() << "Callback should not be called";
        }
    };
    MockIResolveCallback mockCallback;
    bool ret = mDnsProtocolImpl->ResolveFromCache(domain, mockCallback);
    EXPECT_TRUE(ret);
}

HWTEST_F(MDnsProtocolImplTest, ResolveInstanceTest001, TestSize.Level0) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string instance = "valid._instance._udp";
    class MockIResolveCallback : public sptr<IResolveCallback> {
    public:
        MockIResolveCallback() = default;
        ~MockIResolveCallback() = default;

        void HandleResolveResult(const MDnsServiceInfo &info, int32_t code) {
            FAIL() << "Callback should not be called";
        }
    };
    MockIResolveCallback mockCallback;
    int32_t ret = mDnsProtocolImpl->ResolveInstance(instance, mockCallback);
    EXPECT_GE(ret, NETMANAGER_EXT_SUCCESS);

    instance = "";
    ret = mDnsProtocolImpl->ResolveInstance(instance, mockCallback);
    EXPECT_EQ(ret, NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    instance = "invalid_domain";
    ret = mDnsProtocolImpl->ResolveInstance(instance, mockCallback);
    EXPECT_EQ(ret, NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsServerTest, MDnsCommonTest004, TestSize.Level0)
{
    std::string str = "abc";
    std::string pat = "abcd";
    EXPECT_FALSE(StartsWith(str, pat));

    std::string instance = "1.2.3";
    std::string name = "";
    std::string type = "";
    ExtractNameAndType(instance, name, type);
    EXPECT_NE(name, "");

    instance = "1.2.3.4.5";
    name = "";
    ExtractNameAndType(instance, name, type);
    EXPECT_EQ(name, "");

    instance = "1.2.3._tcp.4";
    ExtractNameAndType(instance, name, type);
    EXPECT_NE(name, "");
}

HWTEST_F(MDnsClientTest, IsKeyValueVaildTest001, TestSize.Level0)
{
    MDnsServiceInfo serviceInfo;
    std::string key = "";
    std::vector<uint8_t> value;
    EXPECT_FALSE(serviceInfo.IsKeyValueVaild(key, value));
    key = "1234567890";
    EXPECT_TRUE(serviceInfo.IsKeyValueVaild(key, value));
    key = "\tdef";
    EXPECT_FALSE(serviceInfo.IsKeyValueVaild(key, value));
    key = "\x80";
    EXPECT_FALSE(serviceInfo.IsKeyValueVaild(key, value));
    key = "=";
    EXPECT_FALSE(serviceInfo.IsKeyValueVaild(key, value));
    key = "abc";
    EXPECT_TRUE(serviceInfo.IsKeyValueVaild(key, value));
}

HWTEST_F(MDnsClientTest, GetAttrMapTest001, TestSize.Level0)
{
    MDnsServiceInfo serviceInfo;
    serviceInfo.txtRecord = {0};
    auto result = serviceInfo.GetAttrMap();
    EXPECT_TRUE(result.empty());
}

HWTEST_F(MDnsClientTest, SetAttrMapTest001, TestSize.Level0)
{
    MDnsServiceInfo serviceInfo;
    TxtRecord map;
    map["abc=def"] = {};
    serviceInfo.SetAttrMap(map);
    EXPECT_FALSE(map.empty());
}

HWTEST_F(MDnsProtocolImplTest, ReceivePacketTest, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    int sock = 0;
    MDnsPayload payload;
    mDnsProtocolImpl->ReceivePacket(sock, payload);
    payload = {0x00, 0x00, 0x00, 0x00};
    mDnsProtocolImpl->ReceivePacket(sock, payload);
    payload = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    mDnsProtocolImpl->ReceivePacket(sock, payload);
    EXPECT_EQ(mDnsProtocolImpl->lastRunTime, -1);
}

HWTEST_F(MDnsProtocolImplTest, ProcessQuestionTest, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    int sock = 0;
    MDnsMessage msg;
    mDnsProtocolImpl->ProcessQuestion(sock, msg);
    mDnsProtocolImpl->ProcessAnswer(sock, msg);
    EXPECT_EQ(mDnsProtocolImpl->lastRunTime, -1);
}

HWTEST_F(MDnsProtocolImplTest, ProcessQuestionTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    int sock = 0;
    MDnsMessage msg;
    msg.header.qdcount = 1;
    mDnsProtocolImpl->ProcessQuestion(sock, msg);
    EXPECT_EQ(mDnsProtocolImpl->lastRunTime, -1);
}

HWTEST_F(MDnsProtocolImplTest, ProcessQuestionRecordTest, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    MDnsMessage msg;
    std::string serviceName = "test_service";
    MDnsProtocolImpl::Result result;
    result.port = 1234;
    const char* txtData = "test_txt";
    size_t txtLength = strlen(txtData);
    result.txt = std::vector<unsigned char>(txtData, txtData + txtLength);
    mDnsProtocolImpl->srvMap_[serviceName] = result;

    DNSProto::Question qu;
    qu.name = "example.local";
    qu.qtype = DNSProto::RRTYPE_ANY;

    std::any anyAddr = in_addr_t{INADDR_ANY};
    DNSProto::RRType anyAddrType = DNSProto::RRTYPE_A;
    int phase = 0;
    MDnsMessage response;

    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(phase, 0);

    qu.qtype = DNSProto::RRTYPE_PTR;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(phase, 0);

    qu.name = "service1";
    qu.qtype = DNSProto::RRTYPE_SRV;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(phase, 0);

    qu.name = "service1";
    qu.qtype = DNSProto::RRTYPE_TXT;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(phase, 0);

    qu.name = mDnsProtocolImpl->GetHostDomain();
    qu.qtype = DNSProto::RRTYPE_A;
    in_addr_t ipv4Addr = INADDR_ANY;
    anyAddr = ipv4Addr;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_GE(phase, PHASE_DOMAIN);

    qu.name = mDnsProtocolImpl->GetHostDomain();
    qu.qtype = DNSProto::RRTYPE_AAAA;
    in6_addr ipv6Addr = in6_addr();
    anyAddr = ipv6Addr;
    anyAddrType = DNSProto::RRTYPE_AAAA;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_GE(phase, PHASE_DOMAIN);

    MDnsProtocolImpl::Result valid;
    valid.serviceName = "validSvc";
    valid.serviceType = "_valid._tcp";
    valid.port = 1234;
    mDnsProtocolImpl->srvMap_[mDnsProtocolImpl->Decorated("validSvc." + valid.serviceType)] = valid;
    MDnsMessage validResp;
    phase = 0;
    qu.name = mDnsProtocolImpl->Decorated(valid.serviceType);
    qu.qtype = DNSProto::RRTYPE_PTR;
    mDnsProtocolImpl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, validResp);
    EXPECT_EQ(phase, PHASE_PTR);
    EXPECT_EQ(validResp.answers.size(), 1u);
}

HWTEST_F(MDnsProtocolImplTest, UpdatePtrTest_RdataNull, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::any();
    std::set<std::string> changed;
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
    rr.rdata = std::string("srv.example.com");
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdatePtrTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::string("srv.example.com");
    std::set<std::string> changed;
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);

    rr.rdata = std::string("");
    mDnsProtocolImpl->browserMap_["test"] = std::vector<MDnsProtocolImpl::Result>();
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"].size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdatePtrTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::string("srv.example.com");
    std::set<std::string> changed;

    mDnsProtocolImpl->browserMap_["test"] = std::vector<MDnsProtocolImpl::Result>();
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"].size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);

    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->browserMap_["test1"] = std::vector<MDnsProtocolImpl::Result>
        {MDnsProtocolImpl::Result{.serviceName = "srv", .state = MDnsProtocolImpl::State::ADD}};
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test1"].size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test1"), 0);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test1"][0].state, MDnsProtocolImpl::State::ADD);
}

HWTEST_F(MDnsProtocolImplTest, UpdatePtrTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::string("srv.example.com");
    std::set<std::string> changed;
    mDnsProtocolImpl->browserMap_["test"] = std::vector<MDnsProtocolImpl::Result>
        {MDnsProtocolImpl::Result{.serviceName = "srv", .state = MDnsProtocolImpl::State::DEAD}};
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"].size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"][0].state, MDnsProtocolImpl::State::REFRESH);

    rr.ttl = 0;
    mDnsProtocolImpl->browserMap_["test"] = std::vector<MDnsProtocolImpl::Result>
        {MDnsProtocolImpl::Result{.serviceName = "srv", .state = MDnsProtocolImpl::State::ADD}};
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"].size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_["test"][0].state, MDnsProtocolImpl::State::REMOVE);
}

/**
 * @tc.name: UpdatePtrTest004
 * @tc.desc: Test UpdatePtr drops new instances when results reach the per-type limit
 * @tc.type: FUNC
 */
HWTEST_F(MDnsProtocolImplTest, UpdatePtrTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    DNSProto::ResourceRecord rr;
    rr.name = "_cap._tcp.local";
    rr.ttl = 100;
    rr.length = 0;
    mDnsProtocolImpl->browserMap_[rr.name] = std::vector<MDnsProtocolImpl::Result>();
    std::set<std::string> changed;

    constexpr int maxResultsPerType = 1024;
    for (int i = 0; i < maxResultsPerType; ++i) {
        rr.rdata = std::string("inst" + std::to_string(i) + "._cap._tcp.local");
        mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    }
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[rr.name].size(), static_cast<size_t>(maxResultsPerType));

    rr.rdata = std::string("overflow._cap._tcp.local");
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[rr.name].size(), static_cast<size_t>(maxResultsPerType));
    bool overflowDropped = true;
    for (auto &elem : mDnsProtocolImpl->browserMap_[rr.name]) {
        if (elem.serviceName == "overflow") {
            overflowDropped = false;
        }
    }
    EXPECT_TRUE(overflowDropped);

    rr.rdata = std::string("inst0._cap._tcp.local");
    rr.ttl = 0;
    mDnsProtocolImpl->UpdatePtr(false, rr, changed);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[rr.name].size(), static_cast<size_t>(maxResultsPerType));
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[rr.name].front().state, MDnsProtocolImpl::State::REMOVE);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::string("invalid");
    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    DNSProto::RDataSrv srv;
    srv.name = "srv.example.com";
    srv.port = 1234;
    rr.rdata = srv;
    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 1);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    DNSProto::RDataSrv srv;
    srv.name = "srv.example.com";
    srv.port = 1234;
    rr.rdata = srv;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result {
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .domain = "old.example.com",
        .port = 5678,
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].domain, "srv.example.com");
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].port, 1234);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REFRESH);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 0;
    rr.length = 0;
    DNSProto::RDataSrv srv;
    srv.name = "srv.example.com";
    srv.port = 1234;
    rr.rdata = srv;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result {
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .domain = "srv.example.com",
        .port = 1234,
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REMOVE);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest005, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    DNSProto::RDataSrv srv;
    srv.name = "srv.example.com";
    srv.port = 1234;
    rr.rdata = srv;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result {
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .domain = "old.example.com",
        .port = 5678,
        .state = MDnsProtocolImpl::State::DEAD
    };

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].domain, "srv.example.com");
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].port, 1234);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REFRESH);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateSrvTest006, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    DNSProto::RDataSrv srv;
    srv.name = "srv.example.com";
    srv.port = 1234;
    rr.rdata = srv;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result {
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .domain = "srv.example.com",
        .port = 1234,
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateSrv(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::LIVE);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = std::string("invalid");
    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    TxtRecordEncoded txt;
    txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65};
    rr.rdata = txt;
    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 1);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    TxtRecordEncoded txt;
    txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65};
    rr.rdata = txt;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result{
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .txt = {0x6F, 0x6C, 0x64, 0x5F, 0x6B, 0x65, 0x79, 0x00, 0x6F,
            0x6C, 0x64, 0x5F, 0x76, 0x61, 0x6C, 0x75, 0x65},
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].txt.size(), 9);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REFRESH);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 0;
    rr.length = 0;
    TxtRecordEncoded txt;
    txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65};
    rr.rdata = txt;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result{
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65},
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REMOVE);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest005, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    TxtRecordEncoded txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65};
    rr.rdata = txt;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result{
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .txt = {0x6F, 0x6C, 0x64, 0x5F, 0x6B, 0x65, 0x79, 0x00, 0x6F,
            0x6C, 0x64, 0x5F, 0x76, 0x61, 0x6C, 0x75, 0x65},
        .state = MDnsProtocolImpl::State::DEAD
    };

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::REFRESH);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_EQ(changed.count("test"), 1);
}

HWTEST_F(MDnsProtocolImplTest, UpdateTxtTest006, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.ttl = 100;
    rr.length = 0;
    TxtRecordEncoded txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65};
    rr.rdata = txt;
    std::set<std::string> changed;

    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result {
        .serviceName = "srv",
        .serviceType = "_srv._tcp",
        .txt = {0x6B, 0x65, 0x79, 0x00, 0x76, 0x61, 0x6C, 0x75, 0x65},
        .state = MDnsProtocolImpl::State::LIVE
    };

    mDnsProtocolImpl->UpdateTxt(false, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_["test"].state, MDnsProtocolImpl::State::LIVE);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateAddrTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = DNSProto::RRTYPE_A;
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = "192.168.1.1";

    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateAddrTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = DNSProto::RRTYPE_AAAA;
    rr.ttl = 100;
    rr.length = 0;
    rr.rdata = "";

    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 0);
    EXPECT_EQ(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateAddrTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "testnew";
    rr.rtype = DNSProto::RRTYPE_AAAA;
    rr.ttl = 100;
    rr.length = 0;

    in6_addr ipv6Addr;
    inet_pton(AF_INET6, "2001:0db8:85a3:0000:0000:8a2e:0370:7334", &ipv6Addr);
    rr.rdata = std::any(ipv6Addr);

    mDnsProtocolImpl->cacheMap_.clear();
    std::set<std::string> changed;

    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_NE(changed.find("testnew"), changed.end());

    const auto& result = mDnsProtocolImpl->cacheMap_.at("testnew");
    EXPECT_EQ(result.state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(result.ipv6, true);
    EXPECT_EQ(result.addr, "2001:db8:85a3::8a2e:370:7334");
    EXPECT_EQ(result.ttl, 100);
    EXPECT_GT(result.refrehTime, 0);
}

HWTEST_F(MDnsProtocolImplTest, UpdateAddrTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "testupdate";
    rr.rtype = DNSProto::RRTYPE_AAAA;
    rr.ttl = 100;
    rr.length = 0;

    in6_addr oldIpv6Addr;
    inet_pton(AF_INET6, "2001:0db8:85a3:0000:0000:8a2e:0370:7334", &oldIpv6Addr);
    rr.rdata = std::any(oldIpv6Addr);

    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->cacheMap_["testupdate"].addr = "2001:db8:85a3::8a2e:370:7334";
    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = true;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::DEAD;

    std::set<std::string> changed;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    EXPECT_EQ(mDnsProtocolImpl->cacheMap_.size(), 1);
    EXPECT_EQ(changed.size(), 1);
    EXPECT_NE(changed.find("testupdate"), changed.end());

    const auto& result = mDnsProtocolImpl->cacheMap_.at("testupdate");
    EXPECT_EQ(result.state, MDnsProtocolImpl::State::REFRESH);
    EXPECT_EQ(result.ipv6, true);
    EXPECT_EQ(result.addr, "2001:db8:85a3::8a2e:370:7334");
    EXPECT_EQ(result.ttl, 100);
    EXPECT_GT(result.refrehTime, 0);

    mDnsProtocolImpl->cacheMap_["testupdate"].addr = "2001:db8:85a3::8a2e:370:7334";
    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = false;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::ADD;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    EXPECT_EQ(result.ipv6, true);

    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = false;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::DEAD;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    EXPECT_EQ(result.ipv6, true);

    mDnsProtocolImpl->cacheMap_["testupdate"].addr = "2001:db8:85a3::8a2e:370:7335";
    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = true;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::DEAD;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    EXPECT_EQ(result.addr, "2001:db8:85a3::8a2e:370:7334");

    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = false;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    EXPECT_EQ(result.ipv6, true);

    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = true;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::ADD;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = false;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    EXPECT_EQ(result.ipv6, true);
}

HWTEST_F(MDnsProtocolImplTest, UpdateAddrTest005, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "testupdate";
    rr.rtype = DNSProto::RRTYPE_AAAA;
    rr.ttl = 100;
    rr.length = 0;

    in6_addr oldIpv6Addr;
    inet_pton(AF_INET6, "2001:0db8:85a3:0000:0000:8a2e:0370:7334", &oldIpv6Addr);
    rr.rdata = std::any(oldIpv6Addr);

    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->cacheMap_["testupdate"].addr = "2001:db8:85a3::8a2e:370:7335";
    mDnsProtocolImpl->cacheMap_["testupdate"].ipv6 = false;
    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::ADD;
    std::set<std::string> changed;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);

    rr.ttl = 0;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
    const auto& result = mDnsProtocolImpl->cacheMap_.at("testupdate");
    EXPECT_EQ(result.state, MDnsProtocolImpl::State::REMOVE);

    mDnsProtocolImpl->cacheMap_["testupdate"].state = MDnsProtocolImpl::State::LIVE;
    mDnsProtocolImpl->UpdateAddr(true, rr, changed);
}

HWTEST_F(MDnsProtocolImplTest, ProcessAnswerRecordTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = DNSProto::RRTYPE_SRV;
    mDnsProtocolImpl->srvMap_["test"] = MDnsProtocolImpl::Result{};
    std::set<std::string> changed;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_TRUE(changed.empty());
}

HWTEST_F(MDnsProtocolImplTest, ProcessAnswerRecordTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = DNSProto::RRTYPE_PTR;
    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result{};
    std::set<std::string> changed;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_GE(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, ProcessAnswerRecordTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = DNSProto::RRTYPE_SRV;
    mDnsProtocolImpl->browserMap_["test"] = std::vector<MDnsProtocolImpl::Result>();
    std::set<std::string> changed;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_GE(changed.size(), 0);

    rr.rtype = DNSProto::RRTYPE_TXT;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_GE(changed.size(), 0);

    rr.rtype = DNSProto::RRTYPE_A;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_GE(changed.size(), 0);

    rr.rtype = DNSProto::RRTYPE_AAAA;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_GE(changed.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, ProcessAnswerRecordTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    DNSProto::ResourceRecord rr;
    rr.name = "test";
    rr.rtype = static_cast<DNSProto::RRType>(999);
    mDnsProtocolImpl->cacheMap_["test"] = MDnsProtocolImpl::Result{};
    std::set<std::string> changed;
    mDnsProtocolImpl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_TRUE(changed.empty());
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test1";

    mDnsProtocolImpl->browserMap_[key].emplace_back();
    mDnsProtocolImpl->browserMap_[key].back().state = MDnsProtocolImpl::State::REMOVE;

    mDnsProtocolImpl->cacheMap_[key].state = MDnsProtocolImpl::State::REMOVE;
    mDnsProtocolImpl->cacheMap_[key].ttl = 1000;
    mDnsProtocolImpl->cacheMap_[key].refrehTime = MilliSecondsSinceEpochTest() - 500;

    mDnsProtocolImpl->KillCache(key);

    EXPECT_TRUE(mDnsProtocolImpl->browserMap_[key].empty());
    EXPECT_FALSE(mDnsProtocolImpl->cacheMap_.count(key));
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test2";
    mDnsProtocolImpl->browserMap_[key].emplace_back();
    mDnsProtocolImpl->browserMap_[key].back().state = MDnsProtocolImpl::State::REMOVE;
    mDnsProtocolImpl->cacheMap_.clear();
    mDnsProtocolImpl->KillCache(key);

    EXPECT_TRUE(mDnsProtocolImpl->browserMap_[key].empty());
    EXPECT_FALSE(mDnsProtocolImpl->IsCacheAvailable(key));
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test3";
    mDnsProtocolImpl->cacheMap_[key].state = MDnsProtocolImpl::State::ADD;
    mDnsProtocolImpl->cacheMap_[key].ttl = 1000;
    mDnsProtocolImpl->cacheMap_[key].refrehTime = MilliSecondsSinceEpochTest() - 500;
    mDnsProtocolImpl->KillCache(key);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_[key].state, MDnsProtocolImpl::State::LIVE);
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test4";
    mDnsProtocolImpl->cacheMap_[key].state = MDnsProtocolImpl::State::REFRESH;
    mDnsProtocolImpl->cacheMap_[key].ttl = 1000;
    mDnsProtocolImpl->cacheMap_[key].refrehTime = MilliSecondsSinceEpochTest() - 500;
    mDnsProtocolImpl->KillCache(key);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_[key].state, MDnsProtocolImpl::State::LIVE);
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest005, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test5";
    mDnsProtocolImpl->cacheMap_[key].state = MDnsProtocolImpl::State::ADD;
    mDnsProtocolImpl->cacheMap_[key].ttl = 1;
    mDnsProtocolImpl->cacheMap_[key].refrehTime = MilliSecondsSinceEpochTest() - 2000;
    mDnsProtocolImpl->KillCache(key);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_[key].state, MDnsProtocolImpl::State::ADD);
}

HWTEST_F(MDnsProtocolImplTest, KillCacheTest006, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test6";
    mDnsProtocolImpl->cacheMap_[key].state = MDnsProtocolImpl::State::DEAD;
    mDnsProtocolImpl->cacheMap_[key].ttl = 1000;
    mDnsProtocolImpl->cacheMap_[key].refrehTime = MilliSecondsSinceEpochTest() - 500;
    mDnsProtocolImpl->KillCache(key);
    EXPECT_EQ(mDnsProtocolImpl->cacheMap_[key].state, MDnsProtocolImpl::State::DEAD);
}

HWTEST_F(MDnsProtocolImplTest, KillBrowseCacheTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test1";
    MDnsProtocolImpl::Result resultAdd;
    resultAdd.state = MDnsProtocolImpl::State::ADD;
    resultAdd.serviceName = "service1";
    resultAdd.serviceType = "_http._tcp";
    mDnsProtocolImpl->browserMap_[key].push_back(resultAdd);
    auto it = mDnsProtocolImpl->browserMap_[key].begin();
    mDnsProtocolImpl->KillBrowseCache(key, it);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[key].front().state, MDnsProtocolImpl::State::LIVE);
}

HWTEST_F(MDnsProtocolImplTest, KillBrowseCacheTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test2";
    MDnsProtocolImpl::Result resultRefresh;
    resultRefresh.state = MDnsProtocolImpl::State::REFRESH;
    resultRefresh.serviceName = "service2";
    resultRefresh.serviceType = "_http._tcp";
    mDnsProtocolImpl->browserMap_[key].push_back(resultRefresh);
    auto it = mDnsProtocolImpl->browserMap_[key].begin();
    mDnsProtocolImpl->KillBrowseCache(key, it);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[key].front().state, MDnsProtocolImpl::State::LIVE);
}

HWTEST_F(MDnsProtocolImplTest, KillBrowseCacheTest003, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test3";
    MDnsProtocolImpl::Result resultRefresh;
    resultRefresh.state = MDnsProtocolImpl::State::REMOVE;
    resultRefresh.serviceName = "service3";
    resultRefresh.serviceType = "_http._tcp";
    mDnsProtocolImpl->browserMap_[key].push_back(resultRefresh);
    auto it = mDnsProtocolImpl->browserMap_[key].begin();
    mDnsProtocolImpl->KillBrowseCache(key, it);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[key].front().state, MDnsProtocolImpl::State::DEAD);
}

HWTEST_F(MDnsProtocolImplTest, KillBrowseCacheTest004, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    std::string key = "test4";
    MDnsProtocolImpl::Result resultRefresh;
    resultRefresh.state = MDnsProtocolImpl::State::DEAD;
    resultRefresh.serviceName = "service4";
    resultRefresh.serviceType = "_http._tcp";
    mDnsProtocolImpl->browserMap_[key].push_back(resultRefresh);
    auto it = mDnsProtocolImpl->browserMap_[key].begin();
    mDnsProtocolImpl->KillBrowseCache(key, it);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_[key].front().state, MDnsProtocolImpl::State::DEAD);
}

HWTEST_F(MDnsProtocolImplTest, StopCbMapTest001, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->config_.topDomain = ".local";
    std::string serviceType = "_http._tcp";
    std::string name = mDnsProtocolImpl->Decorated(serviceType);
    int32_t ret = mDnsProtocolImpl->StopCbMap(serviceType);
    EXPECT_EQ(ret, NETMANAGER_SUCCESS);
    EXPECT_EQ(mDnsProtocolImpl->typeCallbacks_.size(), 0);
    EXPECT_EQ(mDnsProtocolImpl->taskOnChange_.size(), 0);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.size(), 0);
}

HWTEST_F(MDnsProtocolImplTest, StopCbMapTest002, TestSize.Level1) {
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->config_.topDomain = ".local";
    std::string serviceType = "_http._tcp";
    std::string name = mDnsProtocolImpl->Decorated(serviceType);
    MDnsProtocolImpl::Result result1, result2;
    result1.serviceName = "service1";
    result1.serviceType = serviceType;
    result2.serviceName = "service2";
    result2.serviceType = serviceType;
    mDnsProtocolImpl->browserMap_[name].push_back(result1);
    mDnsProtocolImpl->browserMap_[name].push_back(result2);
    int32_t ret = mDnsProtocolImpl->StopCbMap(serviceType);
    EXPECT_EQ(ret, NETMANAGER_SUCCESS);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.find(name), mDnsProtocolImpl->browserMap_.end());
}

HWTEST_F(MDnsClientTest, RestartResumeTest001, TestSize.Level1)
{
    MDnsClient mdnsclient;
    sptr<IRegistrationCallback> cb;
    mdnsclient.RestartResume();
    EXPECT_EQ(mdnsclient.UnRegisterService(cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsServiceTest, OnServiceRemoteDiedTest001, TestSize.Level1)
{
    wptr<IRemoteObject> remote = nullptr;
    auto mDnsService = new (std::nothrow) MDnsService();
    mDnsService->OnServiceRemoteDied(remote);

    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    info.SetAttrMap(g_txt);
    sptr<IRegistrationCallback> callback = new (std::nothrow) MDnsTestRegistrationCallback(info);
    sptr<IRemoteObject> obj = callback->AsObject();
    IRemoteObject *object = obj.GetRefPtr();
    remote = object;
    mDnsService->OnServiceRemoteDied(remote);
    EXPECT_NE(mDnsService, nullptr);

    delete mDnsService;
}

HWTEST_F(MDnsServiceTest, AddServiceDeathRecipientTest001, TestSize.Level1)
{
    auto mDnsService = new (std::nothrow) MDnsService();
    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    info.SetAttrMap(g_txt);
    sptr<IRegistrationCallback> callback = new (std::nothrow) MDnsTestRegistrationCallback(info);
    mDnsService->AddServiceDeathRecipient(callback);
    EXPECT_TRUE(mDnsService->serviceRemoteCallback_.empty());

    mDnsService->serviceDeathRecipient_ = sptr<MDnsService::MdnsServiceCallbackDeathRecipient>::MakeSptr(*mDnsService);
    mDnsService->AddServiceDeathRecipient(callback);

    delete mDnsService;
}

HWTEST_F(MDnsServiceTest, RemoveServiceDeathRecipientTest001, TestSize.Level1)
{
    auto mDnsService = new (std::nothrow) MDnsService();
    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    info.SetAttrMap(g_txt);
    sptr<IRegistrationCallback> callback = new (std::nothrow) MDnsTestRegistrationCallback(info);
    EXPECT_FALSE(mDnsService->EraseServiceDeathRecipient(callback));

    mDnsService->serviceRemoteCallback_.emplace_back(callback);
    EXPECT_TRUE(mDnsService->EraseServiceDeathRecipient(callback));
    EXPECT_TRUE(mDnsService->serviceRemoteCallback_.empty());

    delete mDnsService;
}

HWTEST_F(MDnsServiceTest, RemoveALLServiceDeathRecipientTest001, TestSize.Level1)
{
    auto mDnsService = new (std::nothrow) MDnsService();
    MDnsServiceInfo info;
    MDnsServiceInfo infoBack;
    info.name = DEMO_NAME;
    info.type = DEMO_TYPE;
    info.port = DEMO_PORT;
    info.SetAttrMap(g_txt);
    sptr<IRegistrationCallback> callback = new (std::nothrow) MDnsTestRegistrationCallback(info);

    mDnsService->serviceRemoteCallback_.emplace_back(callback);
    mDnsService->RemoveALLServiceDeathRecipient();
    EXPECT_TRUE(mDnsService->serviceRemoteCallback_.empty());

    delete mDnsService;
}

HWTEST_F(MDnsProtocolImplTest, DecoratedTest001, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string nameWithDot = "_http._tcp.";
    std::string result = mDnsProtocolImpl->Decorated(nameWithDot);
    EXPECT_EQ(result, "_http._tcp.local");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest002, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string nameWithoutDot = "_http._tcp";
    std::string result = mDnsProtocolImpl->Decorated(nameWithoutDot);
    EXPECT_EQ(result, "_http._tcp.local");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest003, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = ".example.com";
    std::string nameWithDot = "_http._tcp.";
    std::string result = mDnsProtocolImpl->Decorated(nameWithDot);
    EXPECT_EQ(result, "_http._tcp..example.com");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest004, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = ".example.com";
    std::string nameWithoutDot = "_http._tcp";
    std::string result = mDnsProtocolImpl->Decorated(nameWithoutDot);
    EXPECT_EQ(result, "_http._tcp.example.com");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest005, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string emptyName = "";
    std::string result = mDnsProtocolImpl->Decorated(emptyName);
    EXPECT_EQ(result, ".local");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest006, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string singleDotName = ".";
    std::string result = mDnsProtocolImpl->Decorated(singleDotName);
    EXPECT_EQ(result, ".local");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest007, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string serviceName = "MyService._http._tcp.";
    std::string result = mDnsProtocolImpl->Decorated(serviceName);
    EXPECT_EQ(result, "MyService._http._tcp.local");
}
 
HWTEST_F(MDnsProtocolImplTest, DecoratedTest008, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->config_.topDomain = MDNS_TOP_DOMAIN_DEFAULT;
    std::string serviceName = "MyService._http._tcp";
    std::string result = mDnsProtocolImpl->Decorated(serviceName);
    EXPECT_EQ(result, "MyService._http._tcp.local");
}

HWTEST_F(MDnsProtocolImplTest, StopCbMapSilentlyTest001, TestSize.Level1)
{
    auto mDnsProtocolImpl = std::make_shared<MDnsProtocolImpl>();
    mDnsProtocolImpl->Init();
    mDnsProtocolImpl->browserMap_.clear();
    mDnsProtocolImpl->taskOnChange_.clear();
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    std::string serviceType = "_silent._tcp";
    EXPECT_TRUE(mDnsProtocolImpl->DiscoveryFromNet(serviceType, cb));
    std::string decoratedName = mDnsProtocolImpl->Decorated(serviceType);
    EXPECT_EQ(mDnsProtocolImpl->typeCallbacks_.count(decoratedName), 1u);
    EXPECT_EQ(mDnsProtocolImpl->taskOnChange_.count(decoratedName), 1u);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.count(decoratedName), 1u);
    EXPECT_EQ(mDnsProtocolImpl->StopCbMapSilently(serviceType), NETMANAGER_SUCCESS);
    EXPECT_EQ(mDnsProtocolImpl->typeCallbacks_.count(decoratedName), 0u);
    EXPECT_EQ(mDnsProtocolImpl->taskOnChange_.count(decoratedName), 0u);
    EXPECT_EQ(mDnsProtocolImpl->browserMap_.count(decoratedName), 0u);
    auto emptyInfos = mDnsProtocolImpl->StopCbMapSilentlyCollect("_none._tcp");
    EXPECT_TRUE(emptyInfos.empty());
}

HWTEST_F(MDnsServiceTest, DiscoveryOverwriteByUidTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    std::string serviceType = "_owt1._tcp";
    sptr<IDiscoveryCallback> cb1 = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    sptr<IDiscoveryCallback> cb2 = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(service->StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    size_t managerBefore = MDnsManager::GetInstance().discoveryMap_.size();
    size_t ownerBefore = service->discoveryOwners_.size();
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cb1), 1u);
    EXPECT_EQ(service->StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.size(), managerBefore);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cb1), 0u);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cb2), 1u);
    EXPECT_EQ(service->discoveryOwners_.size(), ownerBefore);
    std::string decorated = MDnsManager::GetInstance().impl_->Decorated(serviceType);
    EXPECT_EQ(MDnsManager::GetInstance().impl_->typeCallbacks_.count(decorated), 1u);
    EXPECT_EQ(MDnsManager::GetInstance().impl_->taskOnChange_.count(decorated), 1u);
    EXPECT_EQ(service->StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->StopDiscoverService(cb1), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.size(), managerBefore - 1);
    EXPECT_EQ(service->discoveryOwners_.size(), ownerBefore - 1);
}

HWTEST_F(MDnsServiceTest, DiscoveryTypeLimitByUidTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    size_t uidCount = 0;
    for (const auto &owner : service->discoveryOwners_)
    {
        if (owner.first.first == uid)
        {
            uidCount++;
        }
    }
    std::vector<sptr<IDiscoveryCallback>> cbs;
    size_t need = (uidCount < MDNS_MAX_DISCOVERY_TYPES_PER_UID) ? (MDNS_MAX_DISCOVERY_TYPES_PER_UID - uidCount) : 0;
    for (size_t i = 0; i < need; ++i)
    {
        sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
        std::string serviceType = "_lt" + std::to_string(i) + "._tcp";
        ASSERT_EQ(service->StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
        cbs.emplace_back(cb);
    }
    size_t ownerBefore = service->discoveryOwners_.size();
    size_t managerBefore = MDnsManager::GetInstance().discoveryMap_.size();
    sptr<IDiscoveryCallback> cbExtra = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    EXPECT_EQ(service->StartDiscoverService("_ltover._tcp", cbExtra), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->discoveryOwners_.size(), ownerBefore);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.size(), managerBefore);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cbExtra), 0u);
    for (const auto &cb : cbs)
    {
        EXPECT_EQ(service->StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
    }
    EXPECT_EQ(service->discoveryOwners_.size(), uidCount);
}

HWTEST_F(MDnsServiceTest, DiscoveryInvalidTypeNoTrackTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    size_t ownerBefore = service->discoveryOwners_.size();
    size_t managerBefore = MDnsManager::GetInstance().discoveryMap_.size();
    EXPECT_EQ(service->StartDiscoverService("test", cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(service->discoveryOwners_.size(), ownerBefore);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.size(), managerBefore);
}

class MockMdnsServiceProxy : public IMdnsService {
public:
    ErrCode RegisterService(const MDnsServiceInfo &serviceInfo, const sptr<IRegistrationCallback> &cb) override
    {
        (void)serviceInfo;
        (void)cb;
        return NETMANAGER_EXT_SUCCESS;
    }
    ErrCode UnRegisterService(const sptr<IRegistrationCallback> &cb) override
    {
        (void)cb;
        return NETMANAGER_EXT_SUCCESS;
    }
    ErrCode StartDiscoverService(const std::string &serviceType, const sptr<IDiscoveryCallback> &cb) override
    {
        (void)serviceType;
        std::unique_lock<ffrt::mutex> lock(stateMutex_);
        startCount_++;
        startedCb_ = cb;
        if (blockStart_) {
            startEntered_ = true;
            startEnteredCv_.notify_all();
            startReleaseCv_.wait(lock, [this]() { return releaseStart_; });
        }
        return startRet_;
    }
    ErrCode StopDiscoverService(const sptr<IDiscoveryCallback> &cb) override
    {
        (void)cb;
        std::lock_guard<ffrt::mutex> lock(stateMutex_);
        stopCount_++;
        return stopRet_;
    }
    ErrCode ResolveService(const MDnsServiceInfo &serviceInfo, const sptr<IResolveCallback> &cb) override
    {
        (void)serviceInfo;
        (void)cb;
        return NETMANAGER_EXT_SUCCESS;
    }
    sptr<IRemoteObject> AsObject() override
    {
        return nullptr;
    }
    sptr<IDiscoveryCallback> GetStartedCallback()
    {
        std::lock_guard<ffrt::mutex> lock(stateMutex_);
        return startedCb_;
    }
    void WaitStartEntered()
    {
        std::unique_lock<ffrt::mutex> lock(stateMutex_);
        startEnteredCv_.wait(lock, [this]() { return startEntered_; });
    }
    void ReleaseStart()
    {
        {
            std::lock_guard<ffrt::mutex> lock(stateMutex_);
            releaseStart_ = true;
        }
        startReleaseCv_.notify_all();
    }
    int32_t GetStartCount()
    {
        std::lock_guard<ffrt::mutex> lock(stateMutex_);
        return startCount_;
    }
    int32_t GetStopCount()
    {
        std::lock_guard<ffrt::mutex> lock(stateMutex_);
        return stopCount_;
    }
    int32_t startRet_ = NETMANAGER_EXT_SUCCESS;
    int32_t stopRet_ = NETMANAGER_EXT_SUCCESS;
    bool blockStart_ = false;
    bool startEntered_ = false;
    bool releaseStart_ = false;
    int32_t startCount_ = 0;
    int32_t stopCount_ = 0;
    sptr<IDiscoveryCallback> startedCb_ = nullptr;

private:
    ffrt::mutex stateMutex_;
    ffrt::condition_variable startEnteredCv_;
    ffrt::condition_variable startReleaseCv_;
};

HWTEST_F(MDnsClientTest, StartDiscoverDuplicateTest001, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_dupck._tcp";
    sptr<IDiscoveryCallback> cb1 = new (std::nothrow) MockIDiscoveryCallbackTest();
    sptr<IDiscoveryCallback> cb2 = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StartDiscoverService(serviceType, cb1), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb1), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb2), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsClientTest, StartDiscoverProxyErrorTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    mock->startRet_ = NETMANAGER_EXT_ERR_OPERATION_FAILED;
    MDnsClient localClient;
    localClient.mdnsService_ = sptr<IMdnsService>(mock);
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    EXPECT_EQ(localClient.StartDiscoverService("_mockfail._tcp", cb), NETMANAGER_EXT_ERR_OPERATION_FAILED);
}

HWTEST_F(MDnsClientTest, StopDiscoverServerNotFoundTest, TestSize.Level1)
{
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    sptr<MockMdnsServiceProxy> startMock = sptr<MockMdnsServiceProxy>::MakeSptr();
    MDnsClient starter;
    starter.mdnsService_ = sptr<IMdnsService>(startMock);
    ASSERT_EQ(starter.StartDiscoverService("_srvnf._tcp", cb), NETMANAGER_EXT_SUCCESS);
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    mock->stopRet_ = NET_MDNS_ERR_CALLBACK_NOT_FOUND;
    MDnsClient localClient;
    localClient.mdnsService_ = sptr<IMdnsService>(mock);
    EXPECT_EQ(localClient.StopDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    EXPECT_EQ(localClient.StopDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsClientTest, StopDiscoverProxyNullTest, TestSize.Level1)
{
    std::string serviceType = "_noproxy._tcp";
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    sptr<MockMdnsServiceProxy> startMock = sptr<MockMdnsServiceProxy>::MakeSptr();
    MDnsClient starter;
    starter.mdnsService_ = sptr<IMdnsService>(startMock);
    ASSERT_EQ(starter.StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    MDnsClient localClient;
    EXPECT_EQ(localClient.StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(localClient.StopDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsClientTest, StopDiscoverRetryOnFailTest, TestSize.Level1)
{
    std::string serviceType = "_stoperr._tcp";
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    sptr<MockMdnsServiceProxy> startMock = sptr<MockMdnsServiceProxy>::MakeSptr();
    MDnsClient starter;
    starter.mdnsService_ = sptr<IMdnsService>(startMock);
    ASSERT_EQ(starter.StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    mock->stopRet_ = NETMANAGER_EXT_ERR_OPERATION_FAILED;
    MDnsClient localClient;
    localClient.mdnsService_ = sptr<IMdnsService>(mock);
    EXPECT_EQ(localClient.StopDiscoverService(cb), NETMANAGER_EXT_ERR_OPERATION_FAILED);
    mock->stopRet_ = NETMANAGER_EXT_SUCCESS;
    EXPECT_EQ(localClient.StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(localClient.StopDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsServiceTest, DiscoveryStartNullCallbackTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EXPECT_EQ(service->StartDiscoverService("_nullcb._tcp", nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(service->StopDiscoverService(nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsServiceTest, DiscoveryDuplicateCallbackTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    std::string serviceType = "_dupsrv._tcp";
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    ASSERT_EQ(service->StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->StartDiscoverService(serviceType, cb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(service->StartDiscoverService("_dupsrv2._tcp", cb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(service->StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsServiceTest, DiscoveryDeathRecipientFailRollbackTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    std::string serviceType = "_drf._tcp";
    sptr<IDiscoveryCallback> cbFail = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cbFail, nullptr);
    size_t ownerBefore = service->discoveryOwners_.size();
    EXPECT_EQ(service->StartDiscoverService(serviceType, cbFail), NET_MDNS_ERR_UNKNOWN);
    EXPECT_EQ(service->discoveryOwners_.size(), ownerBefore);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cbFail), 0u);
    std::string decorated = MDnsManager::GetInstance().impl_->Decorated(serviceType);
    EXPECT_EQ(MDnsManager::GetInstance().impl_->typeCallbacks_.count(decorated), 0u);

    std::string serviceType2 = "_drf2._tcp";
    sptr<IDiscoveryCallback> cbOld = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cbOld, nullptr);
    ASSERT_EQ(service->StartDiscoverService(serviceType2, cbOld), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> cbFail2 = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cbFail2, nullptr);
    EXPECT_EQ(service->StartDiscoverService(serviceType2, cbFail2), NET_MDNS_ERR_UNKNOWN);
    auto key = std::make_pair(static_cast<int32_t>(IPCSkeleton::GetCallingUid()), serviceType2);
    auto ownerIter = service->discoveryOwners_.find(key);
    ASSERT_NE(ownerIter, service->discoveryOwners_.end());
    EXPECT_EQ(ownerIter->second, cbOld);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cbOld), 1u);
    EXPECT_EQ(MDnsManager::GetInstance().discoveryMap_.count(cbFail2), 0u);
    EXPECT_EQ(service->StopDiscoverService(cbOld), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsServiceTest, DiscoveryStopNotifyLostTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    std::string serviceType = "_lostnotify._tcp";
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    ASSERT_EQ(service->StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    std::string decorated = MDnsManager::GetInstance().impl_->Decorated(serviceType);
    MDnsProtocolImpl::Result res;
    res.serviceName = "svc";
    res.serviceType = serviceType;
    MDnsManager::GetInstance().impl_->browserMap_[decorated].emplace_back(res);
    EXPECT_EQ(service->StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(MDnsManager::GetInstance().impl_->browserMap_.count(decorated), 0u);
}

HWTEST_F(MDnsServiceTest, DeathRecipientHelperTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    EXPECT_FALSE(service->AddClientDeathRecipient(nullptr));
    EXPECT_TRUE(service->AddClientDeathRecipient(cb));
    EXPECT_TRUE(service->AddClientDeathRecipient(cb));
    EXPECT_TRUE(service->EraseClientDeathRecipient(cb, true));
    EXPECT_FALSE(service->EraseClientDeathRecipient(cb, true));
    EXPECT_FALSE(service->EraseClientDeathRecipient(nullptr, true));
    EXPECT_FALSE(service->EraseClientDeathRecipient(nullptr, false));

    auto oldDeathRecipient = service->deathRecipient_;
    service->deathRecipient_ = nullptr;
    EXPECT_FALSE(service->AddClientDeathRecipient(cb));
    service->remoteCallback_.emplace_back(cb);
    EXPECT_TRUE(service->EraseClientDeathRecipient(cb, false));
    sptr<IDiscoveryCallback> cb2 = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb2, nullptr);
    service->remoteCallback_.emplace_back(cb);
    service->remoteCallback_.emplace_back(cb2);
    EXPECT_TRUE(service->EraseClientDeathRecipient(cb, true));
    EXPECT_TRUE(service->EraseClientDeathRecipient(cb2, true));
    service->deathRecipient_ = oldDeathRecipient;
}

HWTEST_F(MDnsServerTest, DiscoveryManagerBranchTest, TestSize.Level1)
{
    auto &manager = MDnsManager::GetInstance();
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsDeathAwareDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    EXPECT_EQ(manager.CheckStartDiscoverService("_chk._tcp", nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(manager.CheckStartDiscoverService("test", cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(manager.CheckStartDiscoverService("_chk._tcp", cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(manager.StartDiscoverService("_chk._tcp", cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(manager.CheckStartDiscoverService("_chk._tcp", cb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(manager.StartDiscoverService("_chk._tcp", cb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(manager.EraseDiscoverService(cb), NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.EraseDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    EXPECT_EQ(manager.EraseDiscoverService(nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    std::vector<MDnsServiceInfo> lostInfos;
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(cb, lostInfos), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(nullptr, lostInfos), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    std::string oldDomain = manager.impl_->config_.topDomain;
    manager.impl_->config_.topDomain = std::string(300, 'd');
    EXPECT_EQ(manager.CheckStartDiscoverService("_chk2._tcp", cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    manager.impl_->config_.topDomain = oldDomain;
}

HWTEST_F(MDnsClientTest, StartDiscoverConcurrentTest001, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    MDnsClient localClient;
    localClient.mdnsService_ = sptr<IMdnsService>(mock);
    MDnsClient *client = &localClient;
    std::string serviceType = "_concur._tcp";
    const int threadNum = 8;
    std::vector<sptr<IDiscoveryCallback>> cbs;
    std::vector<int32_t> rets(threadNum, NETMANAGER_EXT_ERR_INTERNAL);
    for (int i = 0; i < threadNum; ++i)
    {
        cbs.emplace_back(new (std::nothrow) MockIDiscoveryCallbackTest());
    }
    std::vector<std::thread> threads;
    for (int i = 0; i < threadNum; ++i)
    {
        threads.emplace_back([client, &serviceType, &cbs, &rets, i]()
                             { rets[i] = client->StartDiscoverService(serviceType, cbs[i]); });
    }
    for (auto &thread : threads)
    {
        thread.join();
    }
    for (int i = 0; i < threadNum; ++i)
    {
        EXPECT_EQ(rets[i], NETMANAGER_EXT_SUCCESS);
    }
    for (int i = 0; i < threadNum; ++i)
    {
        EXPECT_EQ(client->StopDiscoverService(cbs[i]), NETMANAGER_EXT_SUCCESS);
    }
    EXPECT_EQ(client->StopDiscoverService(cbs[0]), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsClientTest, StartStopDiscoverRaceTest001, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    mock->blockStart_ = true;
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_race._tcp";
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MockIDiscoveryCallbackTest();
    ASSERT_NE(cb, nullptr);
    constexpr int32_t kSentinel = NETMANAGER_EXT_ERR_INTERNAL;
    std::atomic<int32_t> startRet(kSentinel);
    std::atomic<int32_t> stopRet(kSentinel);
    std::thread starter([&client, &serviceType, &cb, &startRet]()
                        { startRet.store(client.StartDiscoverService(serviceType, cb)); });
    mock->WaitStartEntered();
    std::thread stopper([&client, &cb, &stopRet]()
                        { stopRet.store(client.StopDiscoverService(cb)); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    // Stop must serialize behind the in-flight Start (placeholder entry exists) instead of failing locally.
    EXPECT_EQ(stopRet.load(), kSentinel);
    mock->ReleaseStart();
    starter.join();
    stopper.join();
    EXPECT_EQ(startRet.load(), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(stopRet.load(), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStartCount(), 1);
    EXPECT_EQ(mock->GetStopCount(), 1);
    EXPECT_EQ(MDnsClientResume::GetInstance().discoveryMap_.count(mock->GetStartedCallback()), 0u);
    EXPECT_EQ(client.StopDiscoverService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
}

HWTEST_F(MDnsClientTest, StartDiscoverReplayFoundTest001, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replay._tcp";
    sptr<IDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<IDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<IDiscoveryCallback> cb3 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_NE(cb3, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> dispatcher = mock->GetStartedCallback();
    ASSERT_NE(dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "svc";
    info.type = serviceType;
    info.port = DEMO_PORT;
    ASSERT_EQ(dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    auto *count1 = static_cast<MDnsCountingDiscoveryCallback *>(cb1.GetRefPtr());
    auto *count2 = static_cast<MDnsCountingDiscoveryCallback *>(cb2.GetRefPtr());
    auto *count3 = static_cast<MDnsCountingDiscoveryCallback *>(cb3.GetRefPtr());
    EXPECT_EQ(count1->foundCount, 1);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStartCount(), 1);
    EXPECT_EQ(count1->foundCount, 1);
    EXPECT_EQ(count2->foundCount, 1);
    ASSERT_EQ(dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(count1->foundCount, 2);
    EXPECT_EQ(count2->foundCount, 2);
    ASSERT_EQ(dispatcher->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(count1->lostCount, 1);
    EXPECT_EQ(count2->lostCount, 1);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb3), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(count3->foundCount, 0);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStopCount(), 0);
    EXPECT_EQ(client.StopDiscoverService(cb3), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStopCount(), 1);
}

HWTEST_F(MDnsClientTest, StartDiscoverReplayLatestPayloadTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replaypayload._tcp";
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> dispatcher = mock->GetStartedCallback();
    ASSERT_NE(dispatcher, nullptr);
    MDnsServiceInfo oldInfo;
    oldInfo.name = "svcPayload";
    oldInfo.type = serviceType;
    oldInfo.addr = "10.0.0.1";
    oldInfo.port = 1111;
    MDnsServiceInfo newInfo = oldInfo;
    newInfo.addr = "10.0.0.2";
    newInfo.port = 2222;
    newInfo.txtRecord = TxtRecordEncoded{'n', 'e', 'w'};
    ASSERT_EQ(dispatcher->HandleServiceFound(oldInfo, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(dispatcher->HandleServiceFound(newInfo, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(cb2->foundCount, 1);
    ASSERT_EQ(cb2->foundServices.size(), 1u);
    EXPECT_EQ(cb2->foundServices[0].addr, newInfo.addr);
    EXPECT_EQ(cb2->foundServices[0].port, newInfo.port);
    EXPECT_EQ(cb2->foundServices[0].txtRecord, newInfo.txtRecord);
    EXPECT_EQ(cb1->foundCount, 2);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb1->foundCount, 3);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
}

class MDnsReentrantAttachCallback : public DiscoveryCallbackStub {
public:
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        foundCount++;
        if (!triggered && client != nullptr && dispatcher != nullptr && target != nullptr) {
            triggered = true;
            MDnsClient *targetClient = client;
            sptr<IDiscoveryCallback> targetDispatcher = dispatcher;
            sptr<IDiscoveryCallback> targetCb = target;
            if (queueLostFirst) {
                lostRet = targetDispatcher->HandleServiceLost(info, NETMANAGER_EXT_SUCCESS);
            }
            startRet = targetClient->StartDiscoverService(info.type, targetCb);
        }
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override
    {
        lostCount++;
        return NETMANAGER_EXT_SUCCESS;
    }
    MDnsClient *client = nullptr;
    sptr<IDiscoveryCallback> dispatcher;
    sptr<IDiscoveryCallback> target;
    bool queueLostFirst = false;
    bool triggered = false;
    int foundCount = 0;
    int lostCount = 0;
    int32_t startRet = NETMANAGER_EXT_ERR_INTERNAL;
    int32_t lostRet = NETMANAGER_EXT_ERR_INTERNAL;
};

HWTEST_F(MDnsClientTest, StartDiscoverReplayReentrantAttachTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replayattach._tcp";
    sptr<MDnsReentrantAttachCallback> cb1 = new (std::nothrow) MDnsReentrantAttachCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    cb1->client = &client;
    cb1->dispatcher = mock->GetStartedCallback();
    cb1->target = cb2;
    ASSERT_NE(cb1->dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "svcAttach";
    info.type = serviceType;
    info.port = DEMO_PORT;
    ASSERT_EQ(cb1->dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb1->foundCount, 1);
    EXPECT_EQ(cb1->startRet, NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb2->foundCount, 1);
    EXPECT_EQ(mock->GetStartCount(), 1);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsClientTest, StartDiscoverReplayQueuedLostBeforeAttachTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replaylostq._tcp";
    sptr<MDnsReentrantAttachCallback> cb1 = new (std::nothrow) MDnsReentrantAttachCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    cb1->client = &client;
    cb1->dispatcher = mock->GetStartedCallback();
    cb1->target = cb2;
    cb1->queueLostFirst = true;
    ASSERT_NE(cb1->dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "svcLostBeforeAttach";
    info.type = serviceType;
    info.port = DEMO_PORT;
    ASSERT_EQ(cb1->dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb1->lostRet, NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb1->startRet, NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb1->foundCount, 1);
    EXPECT_EQ(cb1->lostCount, 1);
    EXPECT_EQ(cb2->foundCount, 0);
    EXPECT_EQ(cb2->lostCount, 0);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsClientTest, StartDiscoverReplayPartialStopTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replaypartial._tcp";
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb3 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_NE(cb3, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> dispatcher = mock->GetStartedCallback();
    ASSERT_NE(dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "svcPartial";
    info.type = serviceType;
    info.port = DEMO_PORT;
    ASSERT_EQ(dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb2->foundCount, 1);
    ASSERT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(mock->GetStopCount(), 0);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb3), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb2->foundCount, 1);
    EXPECT_EQ(cb3->foundCount, 1);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb3), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStopCount(), 1);
}

HWTEST_F(MDnsServiceTest, RegisterInvalidServiceNoRetainTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    size_t cbBefore = service->serviceRemoteCallback_.size();
    size_t ownerBefore = service->registerOwners_.size();
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    MDnsServiceInfo info;
    info.name = std::string(64, 'a');
    info.type = "_regbad._tcp";
    info.port = 12345;
    EXPECT_EQ(service->RegisterService(info, cb), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore);
    EXPECT_EQ(service->registerOwners_.size(), ownerBefore);
    EXPECT_EQ(cb->addDeathCount, 0);
    WaitRegisterResult(cb);
    EXPECT_EQ(cb->registerResultCount.load(), 1);
    EXPECT_EQ(cb->registerResultCode.load(), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsServiceTest, RegisterDuplicateNoRetainTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    auto &manager = MDnsManager::GetInstance();
    MDnsServiceInfo info;
    info.name = "dupregsrv";
    info.type = "_dupreg._tcp";
    info.port = 12345;
    MDnsProtocolImpl::Result result;
    result.serviceName = info.name;
    result.serviceType = info.type;
    result.port = info.port;
    std::string decorated = manager.impl_->Decorated(info.name + MDNS_DOMAIN_SPLITER_STR + info.type);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_[decorated] = result;
    }
    size_t cbBefore = service->serviceRemoteCallback_.size();
    size_t ownerBefore = service->registerOwners_.size();
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    EXPECT_EQ(service->RegisterService(info, cb), NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE);
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore);
    EXPECT_EQ(service->registerOwners_.size(), ownerBefore);
    EXPECT_EQ(cb->addDeathCount, 0);
    WaitRegisterResult(cb);
    EXPECT_EQ(cb->registerResultCount.load(), 1);
    EXPECT_EQ(cb->registerResultCode.load(), NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decorated);
    }
}

HWTEST_F(MDnsServiceTest, RegisterDeathRecipientDedupTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    size_t cbBefore = service->serviceRemoteCallback_.size();
    EXPECT_TRUE(service->AddServiceDeathRecipient(cb));
    EXPECT_TRUE(service->AddServiceDeathRecipient(cb));
    EXPECT_EQ(cb->addDeathCount, 1);
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore + 1);
    EXPECT_TRUE(service->EraseServiceDeathRecipient(cb));
    EXPECT_EQ(cb->removeDeathCount, 1);
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore);

    sptr<MDnsDeathAwareRegistrationCallback> cbFail = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cbFail, nullptr);
    cbFail->addDeathRet = false;
    EXPECT_FALSE(service->AddServiceDeathRecipient(cbFail));
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore);
}

HWTEST_F(MDnsServiceTest, RegisterOverLimitByUidTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    sptr<MDnsDeathAwareRegistrationCallback> filler = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(filler, nullptr);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        size_t uidCount = 0;
        for (const auto &owner : service->registerOwners_)
        {
            if (owner.first.first == uid)
            {
                uidCount++;
            }
        }
        for (size_t i = uidCount; i < MDNS_MAX_REGISTER_SERVICES_PER_UID; ++i)
        {
            service->registerOwners_[std::make_pair(uid, "_limit" + std::to_string(i) + "._tcp")] = filler;
        }
    }
    size_t ownerBefore = service->registerOwners_.size();
    size_t cbBefore = service->serviceRemoteCallback_.size();
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    MDnsServiceInfo info;
    info.name = "overlimitsrv";
    info.type = "_overlimit._tcp";
    info.port = 12345;
    EXPECT_EQ(service->RegisterService(info, cb), NET_MDNS_ERR_UNKNOWN);
    EXPECT_EQ(service->registerOwners_.size(), ownerBefore);
    EXPECT_EQ(service->serviceRemoteCallback_.size(), cbBefore);
    EXPECT_EQ(cb->addDeathCount, 0);
    WaitRegisterResult(cb);
    EXPECT_EQ(cb->registerResultCount.load(), 1);
    EXPECT_EQ(cb->registerResultCode.load(), NET_MDNS_ERR_UNKNOWN);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        for (auto iter = service->registerOwners_.begin(); iter != service->registerOwners_.end();)
        {
            if (iter->first.first == uid && iter->first.second.rfind("_limit", 0) == 0)
            {
                iter = service->registerOwners_.erase(iter);
            }
            else
            {
                ++iter;
            }
        }
    }
}

HWTEST_F(MDnsServiceTest, UnRegisterEraseOwnerTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    MDnsServiceInfo info;
    info.name = "unregowner";
    info.type = "_unregowner._tcp";
    info.port = 12345;
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_[std::make_pair(uid, info.name + MDNS_DOMAIN_SPLITER_STR + info.type)] = cb;
    }
    service->serviceRemoteCallback_.emplace_back(cb);
    EXPECT_EQ(service->UnRegisterService(cb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        auto iter = std::find_if(service->registerOwners_.begin(), service->registerOwners_.end(),
                                 [&cb](const std::pair<const std::pair<int32_t, std::string>, sptr<IRegistrationCallback>> &item)
                                 {
                                     return item.second != nullptr && item.second->AsObject() != nullptr &&
                                            cb->AsObject() != nullptr &&
                                            item.second->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
                                 });
        EXPECT_EQ(iter, service->registerOwners_.end());
    }
    auto iter = std::find_if(service->serviceRemoteCallback_.begin(), service->serviceRemoteCallback_.end(),
                             [&cb](const sptr<IRegistrationCallback> &item)
                             {
                                 return item != nullptr && item->AsObject() != nullptr && cb->AsObject() != nullptr &&
                                        item->AsObject().GetRefPtr() == cb->AsObject().GetRefPtr();
                             });
    EXPECT_EQ(iter, service->serviceRemoteCallback_.end());
    EXPECT_EQ(cb->removeDeathCount, 1);
}

HWTEST_F(MDnsProtocolImplTest, RegisterAnnounceFailRollbackTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->listener_.Stop();
    impl->listener_.socks_.clear();
    impl->listener_.runningFlag_ = true;
    MDnsProtocolImpl::Result info;
    info.serviceName = "rollbacksrv";
    info.serviceType = "_rollback._tcp";
    info.port = 12345;
    EXPECT_EQ(impl->Register(info), NET_MDNS_ERR_SEND);
    EXPECT_EQ(impl->GetSrvMapSize(), 0u);
    impl->listener_.runningFlag_ = false;
}

HWTEST_F(MDnsServerTest, ManagerReuseCallbackDifferentServiceRejectedTest, TestSize.Level1)
{
    auto &manager = MDnsManager::GetInstance();
    MDnsServiceInfo info1;
    info1.name = "reuseA";
    info1.type = "_reuseA._tcp";
    info1.port = 12345;
    MDnsServiceInfo info2;
    info2.name = "reuseB";
    info2.type = "_reuseB._tcp";
    info2.port = 12345;
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_[cb] = info1;
    }
    size_t srvSize = manager.impl_->GetSrvMapSize();
    EXPECT_EQ(manager.RegisterService(info2, cb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    EXPECT_EQ(manager.impl_->GetSrvMapSize(), srvSize);
    EXPECT_EQ(manager.registerMap_[cb].name, info1.name);
    WaitRegisterResult(cb);
    EXPECT_EQ(cb->registerResultCount.load(), 1);
    EXPECT_EQ(cb->registerResultCode.load(), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_.erase(cb);
    }
}

HWTEST_F(MDnsServerTest, ManagerReuseCallbackSameServiceKeepErrorTest, TestSize.Level1)
{
    auto &manager = MDnsManager::GetInstance();
    MDnsServiceInfo info;
    info.name = "reuseSame";
    info.type = "_reuseSame._tcp";
    info.port = 12345;
    std::string decorated = manager.impl_->Decorated(info.name + MDNS_DOMAIN_SPLITER_STR + info.type);
    MDnsProtocolImpl::Result result;
    result.serviceName = info.name;
    result.serviceType = info.type;
    result.port = info.port;
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_[decorated] = result;
    }
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_[cb] = info;
    }
    EXPECT_EQ(manager.RegisterService(info, cb), NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE);
    EXPECT_EQ(manager.impl_->GetSrvMapSize(), 1u);
    EXPECT_EQ(manager.registerMap_[cb].name, info.name);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_.erase(cb);
    }
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decorated);
    }
}

HWTEST_F(MDnsProtocolImplTest, MultiSubscriberDiscoveryIsolationTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    std::string serviceType = "_multi._tcp";
    std::string decorated = impl->Decorated(serviceType);
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    auto &manager = MDnsManager::GetInstance();
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb1] = serviceType;
        manager.discoveryMap_[cb2] = serviceType;
    }
    ASSERT_TRUE(impl->DiscoveryFromNet(serviceType, cb1));
    ASSERT_TRUE(impl->DiscoveryFromNet(serviceType, cb2));
    EXPECT_EQ(impl->typeCallbacks_[decorated].size(), 2u);
    EXPECT_EQ(impl->taskOnChange_[decorated].size(), 1u);
    EXPECT_EQ(impl->typeCallbacks_.count(decorated), 1u);

    MDnsProtocolImpl::Result res;
    res.serviceName = "multiSvc";
    res.serviceType = serviceType;
    res.state = MDnsProtocolImpl::State::ADD;
    impl->browserMap_[decorated].emplace_back(res);
    auto task = impl->taskOnChange_[decorated].front();
    task();
    EXPECT_EQ(cb1->foundCount, 1);
    EXPECT_EQ(cb2->foundCount, 1);

    auto lost1 = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb1);
    EXPECT_EQ(lost1.size(), 1u);
    EXPECT_EQ(impl->typeCallbacks_[decorated].size(), 1u);
    EXPECT_EQ(impl->browserMap_.count(decorated), 1u);
    EXPECT_EQ(impl->taskOnChange_.count(decorated), 1u);
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb1);
    }
    std::string fullName = impl->Decorated("multiSvc." + serviceType);
    impl->cacheMap_[fullName].ttl = 120;
    impl->cacheMap_[fullName].refrehTime = MilliSecondsSinceEpochTest();
    impl->browserMap_[decorated][0].state = MDnsProtocolImpl::State::REMOVE;
    task();
    EXPECT_EQ(cb1->lostCount, 0);
    EXPECT_EQ(cb2->lostCount, 1);

    auto lost2 = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb2);
    EXPECT_EQ(lost2.size(), 0u);
    EXPECT_EQ(impl->browserMap_.count(decorated), 0u);
    EXPECT_EQ(impl->taskOnChange_.count(decorated), 0u);
    EXPECT_EQ(impl->typeCallbacks_.count(decorated), 0u);
    EXPECT_EQ(impl->typeCallbacks_.count(decorated), 0u);
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb2);
    }
}

HWTEST_F(MDnsProtocolImplTest, ProcessAnswerRecordAdmissionTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->cacheMap_.clear();
    impl->srvMap_.clear();
    std::set<std::string> changed;
    DNSProto::ResourceRecord rr;
    rr.name = "evil.local";
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.ttl = 120;
    DNSProto::RDataSrv srv;
    srv.name = "evilhost.local";
    srv.port = 1234;
    rr.rdata = srv;
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_TRUE(impl->cacheMap_.empty());

    rr.rtype = DNSProto::RRTYPE_A;
    rr.name = "evilhost.local";
    rr.rdata = in_addr_t{INADDR_ANY};
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_TRUE(impl->cacheMap_.empty());

    std::string serviceType = "_adm._tcp";
    std::string decoratedType = impl->Decorated(serviceType);
    impl->browserMap_[decoratedType] = std::vector<MDnsProtocolImpl::Result>{};
    rr.name = decoratedType;
    rr.rtype = DNSProto::RRTYPE_PTR;
    rr.ttl = 120;
    rr.rdata = std::string("admSvc.") + serviceType + ".local";
    // Decorated full instance name is admSvc._adm._tcp.local
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_EQ(impl->browserMap_[decoratedType].size(), 1u);
    std::string fullInstance = impl->Decorated("admSvc." + serviceType);
    rr.name = fullInstance;
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.rdata = srv;
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_EQ(impl->cacheMap_.count(fullInstance), 1u);
    rr.name = "evilhost.local";
    rr.rtype = DNSProto::RRTYPE_A;
    in_addr addr{};
    inet_pton(AF_INET, "10.0.0.1", &addr);
    rr.rdata = addr;
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_EQ(impl->cacheMap_.count("evilhost.local"), 1u);

    rr.name = fullInstance;
    rr.rtype = DNSProto::RRTYPE_TXT;
    TxtRecordEncoded hugeTxt(9000, 0x61);
    rr.rdata = hugeTxt;
    impl->ProcessAnswerRecord(false, rr, changed);
    EXPECT_FALSE(impl->cacheMap_[fullInstance].txt.size() > 8000);

    impl->cacheMap_.clear();
    impl->browserMap_.clear();
    impl->srvMap_.clear();
}

HWTEST_F(MDnsProtocolImplTest, EmptyQNameRejectedTest, TestSize.Level1)
{
    MDnsPayloadParser parser;
    MDnsPayload payload = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x0c, 0x00, 0x01};
    auto msg = parser.FromBytes(payload);
    (void)msg;
    EXPECT_NE(parser.GetError(), 0);
}

HWTEST_F(MDnsProtocolImplTest, ProcessQuestionExactMatchTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->srvMap_.clear();
    std::string serviceType = "_exact._tcp";
    std::string srvKey = impl->Decorated("svcExact." + serviceType);
    MDnsProtocolImpl::Result result;
    result.serviceName = "svcExact";
    result.serviceType = serviceType;
    result.port = 12345;
    result.txt = {0x61};
    impl->srvMap_[srvKey] = result;
    std::any anyAddr = in_addr_t{INADDR_ANY};
    DNSProto::RRType anyAddrType = DNSProto::RRTYPE_A;
    DNSProto::Question qu;
    qu.qtype = DNSProto::RRTYPE_ANY;
    int phase = 0;
    MDnsMessage response;
    qu.name = "local";
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_TRUE(response.answers.empty());
    qu.name.clear();
    phase = 0;
    response = MDnsMessage{};
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(phase, 0);
    EXPECT_TRUE(response.answers.empty());
    qu.name = impl->Decorated(serviceType);
    phase = 0;
    response = MDnsMessage{};
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, response);
    EXPECT_EQ(response.answers.size(), 1u);
    EXPECT_FALSE(response.additional.empty());
}

HWTEST_F(MDnsServiceTest, RegistrationBranchCoverageTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    MDnsServiceInfo info;
    info.name = "branchreg";
    info.type = "_branchreg._tcp";
    info.port = 12345;
    EXPECT_EQ(service->RegisterService(info, nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    EXPECT_EQ(service->UnRegisterService(nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);

    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    service->EraseRegisterOwner(nullptr);
    service->EraseRegisterOwner(cb);
    ASSERT_TRUE(service->AddServiceDeathRecipient(cb));
    EXPECT_FALSE(service->AddServiceDeathRecipient(nullptr));
    auto oldRecipient = service->serviceDeathRecipient_;
    service->serviceDeathRecipient_ = nullptr;
    EXPECT_FALSE(service->AddServiceDeathRecipient(cb));
    service->serviceDeathRecipient_ = oldRecipient;
    EXPECT_FALSE(service->EraseServiceDeathRecipient(nullptr));
    EXPECT_TRUE(service->EraseServiceDeathRecipient(cb));

    auto &manager = MDnsManager::GetInstance();
    EXPECT_EQ(manager.RegisterService(info, nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_[std::make_pair(-1, "nullowner")] = nullptr;
    }
    service->EraseRegisterOwner(cb);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_.erase(std::make_pair(-1, "nullowner"));
    }
    sptr<MDnsDeathAwareRegistrationCallback> otherUidCb =
        new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(otherUidCb, nullptr);
    int32_t callerUid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_[std::make_pair(callerUid + 1, "otheruidowner")] = otherUidCb;
    }
    MDnsServiceInfo newInfo;
    newInfo.name = "branchnew";
    newInfo.type = "_branchnew._tcp";
    newInfo.port = 12345;
    sptr<MDnsDeathAwareRegistrationCallback> newCb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(newCb, nullptr);
    EXPECT_EQ(service->RegisterService(newInfo, newCb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(service->UnRegisterService(newCb), NETMANAGER_EXT_SUCCESS);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_.erase(std::make_pair(callerUid + 1, "otheruidowner"));
    }
    MDnsServiceInfo failInfo;
    failInfo.name = "branchdeathfail";
    failInfo.type = "_branchdeathfail._tcp";
    failInfo.port = 12345;
    sptr<MDnsDeathAwareRegistrationCallback> failCb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(failCb, nullptr);
    failCb->addDeathRet = false;
    EXPECT_EQ(service->RegisterService(failInfo, failCb), NET_MDNS_ERR_UNKNOWN);
    EXPECT_EQ(manager.registerMap_.count(failCb), 0u);
    WaitRegisterResult(failCb);
    EXPECT_EQ(failCb->registerResultCount.load(), 1);
    EXPECT_EQ(failCb->registerResultCode.load(), NET_MDNS_ERR_UNKNOWN);
    std::string failKey = failInfo.name + MDNS_DOMAIN_SPLITER_STR + failInfo.type;
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        EXPECT_EQ(service->registerOwners_.count(std::make_pair(callerUid, failKey)), 0u);
    }
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    MDnsServiceInfo ownerInfo;
    ownerInfo.name = "ownerbranch";
    ownerInfo.type = "_ownerbranch._tcp";
    ownerInfo.port = 12345;
    std::string ownerKey = ownerInfo.name + MDNS_DOMAIN_SPLITER_STR + ownerInfo.type;
    std::string decorated = manager.impl_->Decorated(ownerKey);
    MDnsProtocolImpl::Result result;
    result.serviceName = ownerInfo.name;
    result.serviceType = ownerInfo.type;
    result.port = ownerInfo.port;
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_[decorated] = result;
    }
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_[std::make_pair(uid, ownerKey)] = cb;
    }
    EXPECT_EQ(service->RegisterService(ownerInfo, cb), NET_MDNS_ERR_SERVICE_INSTANCE_DUPLICATE);
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        service->registerOwners_.erase(std::make_pair(uid, ownerKey));
    }
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decorated);
    }

    auto localService = new (std::nothrow) MDnsService();
    ASSERT_NE(localService, nullptr);
    SystemAbilityOnDemandReason reason;
    sptr<MDnsDeathAwareRegistrationCallback> ownerCb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(ownerCb, nullptr);
    {
        std::lock_guard<ffrt::mutex> guard(localService->registerOpMutex_);
        localService->registerOwners_[std::make_pair(1, "idle")] = ownerCb;
    }
    EXPECT_NE(localService->OnIdle(reason), 0);
    {
        std::lock_guard<ffrt::mutex> guard(localService->registerOpMutex_);
        localService->registerOwners_.clear();
    }
    EXPECT_EQ(localService->OnIdle(reason), 0);
    delete localService;
}

HWTEST_F(MDnsProtocolImplTest, DiscoveryCallbackBranchCoverageTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    impl->srvMap_.clear();
    std::string serviceType = "_dbranch._tcp";
    std::string name = impl->Decorated(serviceType);
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    auto &manager = MDnsManager::GetInstance();

    EXPECT_TRUE(impl->GetDiscoveryCallbacksLocked(name).empty());
    EXPECT_FALSE(impl->HasActiveDiscoveryCallbackLocked(name));
    impl->typeCallbacks_[name] = {nullptr, cb1, cb1};
    EXPECT_EQ(impl->GetDiscoveryCallbacksLocked(name).size(), 1u);
    impl->typeCallbacks_[name] = {cb1, cb2, cb2};
    EXPECT_EQ(impl->GetDiscoveryCallbacksLocked(name).size(), 2u);
    impl->typeCallbacks_.clear();
    EXPECT_TRUE(impl->GetDiscoveryCallbacksLocked(name).empty());

    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb1] = serviceType;
    }
    impl->typeCallbacks_[name] = {nullptr, cb1};
    EXPECT_TRUE(impl->HasActiveDiscoveryCallbackLocked(name));
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb1);
    }
    EXPECT_FALSE(impl->HasActiveDiscoveryCallbackLocked(name));

    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    impl->browserMap_[name] = {MDnsProtocolImpl::Result{
        .serviceName = "pending", .serviceType = serviceType, .state = MDnsProtocolImpl::State::ADD}};
    impl->typeCallbacks_[name] = {cb1};
    EXPECT_TRUE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(impl->browserMap_[name][0].state, MDnsProtocolImpl::State::ADD);

    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb2] = serviceType;
    }
    impl->typeCallbacks_[name] = {cb2};
    impl->browserMap_[name] = {MDnsProtocolImpl::Result{
        .serviceName = "dbsvc", .serviceType = serviceType, .state = MDnsProtocolImpl::State::ADD}};
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(cb2->foundCount, 1);
    std::string fullName = impl->Decorated("dbsvc." + serviceType);
    impl->cacheMap_[fullName].ttl = 120;
    impl->cacheMap_[fullName].refrehTime = MilliSecondsSinceEpochTest();
    impl->browserMap_[name][0].state = MDnsProtocolImpl::State::REMOVE;
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(cb2->lostCount, 1);
    EXPECT_EQ(impl->cacheMap_.count(fullName), 0u);
    impl->browserMap_[name][0].state = MDnsProtocolImpl::State::REMOVE;
    impl->cacheMap_.erase(fullName);
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(cb2->foundCount, 1);
    EXPECT_EQ(cb2->lostCount, 2);

    cb2->foundCount = 0;
    cb2->lostCount = 0;
    impl->typeCallbacks_[name] = {cb1, cb2};
    impl->browserMap_[name] = {MDnsProtocolImpl::Result{
        .serviceName = "skipSvc", .serviceType = serviceType, .state = MDnsProtocolImpl::State::ADD}};
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(cb1->foundCount, 0);
    EXPECT_EQ(cb2->foundCount, 1);
    std::string refreshFull = impl->Decorated("refreshSvc." + serviceType);
    impl->cacheMap_[refreshFull].ttl = 120;
    impl->browserMap_[name] = {MDnsProtocolImpl::Result{
        .serviceName = "refreshSvc", .serviceType = serviceType, .state = MDnsProtocolImpl::State::REFRESH}};
    impl->typeCallbacks_[name] = {cb2};
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    EXPECT_EQ(cb2->foundCount, 2);
    impl->typeCallbacks_.clear();
    impl->browserMap_[name] = {MDnsProtocolImpl::Result{
        .serviceName = "emptyCbSvc", .serviceType = serviceType, .state = MDnsProtocolImpl::State::ADD}};
    EXPECT_FALSE(impl->NotifyBrowserChanges(name));
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb2);
    }

    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->typeCallbacks_[name] = {nullptr};
    EXPECT_TRUE(impl->DiscoveryFromNet(serviceType, cb1));
    EXPECT_EQ(impl->typeCallbacks_[name].size(), 2u);
    EXPECT_EQ(impl->GetDiscoveryCallbacksLocked(name).size(), 1u);
    EXPECT_TRUE(impl->DiscoveryFromNet(serviceType, cb1));
    EXPECT_EQ(impl->typeCallbacks_[name].size(), 2u);
    impl->taskOnChange_[name].clear();
    EXPECT_TRUE(impl->DiscoveryFromNet(serviceType, cb1));
    EXPECT_EQ(impl->taskOnChange_[name].size(), 1u);
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->typeCallbacks_[name] = {cb1};
    EXPECT_TRUE(impl->DiscoveryFromNet(serviceType, nullptr));
    EXPECT_EQ(impl->typeCallbacks_[name].size(), 2u);
    EXPECT_EQ(impl->GetDiscoveryCallbacksLocked(name).size(), 1u);
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();

    std::string browseType = "_browsebranch._tcp";
    std::string browseKey = impl->Decorated(browseType);
    MDnsProtocolImpl::Result browsePending;
    browsePending.serviceName = "browsePending";
    browsePending.serviceType = browseType;
    browsePending.state = MDnsProtocolImpl::State::ADD;
    impl->browserMap_[browseKey] = {browsePending};
    MDnsProtocolImpl::SetScreenState(true);
    impl->lastRunTime = -1;
    EXPECT_FALSE(impl->Browse());
    impl->typeCallbacks_[browseKey] = {cb1};
    impl->lastRunTime = -1;
    EXPECT_FALSE(impl->Browse());
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb1] = browseType;
    }
    impl->lastRunTime = -1;
    EXPECT_FALSE(impl->Browse());
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb1);
    }
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, StopCallbackBranchCoverageTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    std::string serviceType = "_sbranch._tcp";
    std::string name = impl->Decorated(serviceType);
    MDnsProtocolImpl::Result res;
    res.serviceName = "svc";
    res.serviceType = serviceType;
    res.state = MDnsProtocolImpl::State::ADD;
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);

    impl->browserMap_[name] = {res};
    auto lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb1);
    EXPECT_EQ(lost.size(), 0u);
    EXPECT_EQ(impl->browserMap_.count(name), 1u);

    impl->typeCallbacks_[name] = {cb2};
    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb1);
    EXPECT_EQ(lost.size(), 0u);
    EXPECT_EQ(impl->typeCallbacks_[name].size(), 1u);
    EXPECT_EQ(impl->browserMap_.count(name), 1u);

    impl->typeCallbacks_[name] = {cb1, cb2};
    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb1);
    EXPECT_EQ(lost.size(), 1u);
    ASSERT_EQ(impl->typeCallbacks_[name].size(), 1u);
    EXPECT_EQ(impl->typeCallbacks_[name][0].GetRefPtr(), cb2.GetRefPtr());
    EXPECT_EQ(impl->browserMap_.count(name), 1u);

    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb2);
    EXPECT_EQ(lost.size(), 1u);
    EXPECT_EQ(impl->typeCallbacks_.count(name), 0u);
    EXPECT_EQ(impl->browserMap_.count(name), 0u);
    EXPECT_EQ(impl->taskOnChange_.count(name), 0u);

    impl->browserMap_[name] = {res};
    impl->typeCallbacks_[name] = {nullptr};
    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, nullptr);
    EXPECT_EQ(lost.size(), 0u);
    EXPECT_EQ(impl->browserMap_.count(name), 1u);

    impl->typeCallbacks_[name] = {cb1, cb2};
    impl->browserMap_[name] = {res};
    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, cb2);
    EXPECT_EQ(lost.size(), 1u);
    ASSERT_EQ(impl->typeCallbacks_[name].size(), 1u);
    EXPECT_EQ(impl->typeCallbacks_[name][0].GetRefPtr(), cb1.GetRefPtr());
    lost = impl->StopCbMapSilentlyCollectForCallback(serviceType, nullptr);
    EXPECT_EQ(lost.size(), 0u);
    EXPECT_EQ(impl->browserMap_.count(name), 1u);

    impl->typeCallbacks_[name] = {cb1};
    impl->browserMap_[name] = {res};
    impl->browserMap_[name][0].state = MDnsProtocolImpl::State::REMOVE;
    auto it = impl->browserMap_[name].begin();
    impl->KillBrowseCache(name, it);
    EXPECT_EQ(cb1->lostCount, 1);

    impl->typeCallbacks_[name] = {cb1};
    impl->browserMap_[name] = {res};
    EXPECT_EQ(impl->StopCbMap(serviceType), NETMANAGER_SUCCESS);
    EXPECT_EQ(cb1->lostCount, 2);
    EXPECT_EQ(impl->browserMap_.count(name), 0u);
    EXPECT_EQ(impl->typeCallbacks_.count(name), 0u);
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, AnswerRecordAdmissionBranchCoverageTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->cacheMap_.clear();
    impl->srvMap_.clear();
    MDnsConfig oldConfig = impl->GetConfig();
    EXPECT_FALSE(impl->IsAllowedAnswerNameLocked(""));
    EXPECT_FALSE(impl->IsAllowedAnswerNameLocked("notlocal"));
    MDnsConfig config = oldConfig;
    config.topDomain = "";
    impl->SetConfig(config);
    EXPECT_FALSE(impl->IsAllowedAnswerNameLocked("svc.local"));
    config = oldConfig;
    config.topDomain = "local";
    impl->SetConfig(config);
    EXPECT_FALSE(impl->IsAllowedAnswerNameLocked("local"));
    impl->SetConfig(oldConfig);
    EXPECT_TRUE(impl->IsAllowedAnswerNameLocked("svc.local"));
    EXPECT_FALSE(impl->IsAllowedAnswerNameLocked(std::string(300, 'a') + ".local"));

    std::string serviceType = "_adm._tcp";
    std::string ptrName = impl->Decorated(serviceType);
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked("bad"));
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc._bad._tcp")));
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc.bad._tcp")));
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc._adm._tcp") + "."));
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc." + serviceType)));
    impl->browserMap_[ptrName] = {};
    EXPECT_FALSE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc." + serviceType)));
    MDnsProtocolImpl::Result browseRes;
    browseRes.serviceName = "svc";
    browseRes.serviceType = serviceType;
    impl->browserMap_[ptrName].push_back(browseRes);
    MDnsProtocolImpl::Result browseOnly;
    browseOnly.serviceName = "browseronly";
    browseOnly.serviceType = serviceType;
    impl->browserMap_[ptrName].push_back(browseOnly);
    EXPECT_TRUE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("svc." + serviceType)));
    EXPECT_TRUE(impl->IsBrowserKnownInstanceLocked(impl->Decorated("browseronly." + serviceType)));

    impl->cacheMap_["existing"] = MDnsProtocolImpl::Result{};
    EXPECT_TRUE(impl->EnsureCacheCapacityLocked("existing"));
    impl->cacheMap_.clear();
    for (size_t i = 0; i < 4096; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.ttl = 0;
        entry.state = MDnsProtocolImpl::State::LIVE;
        if (i == 0)
        {
            entry.ttl = 1;
            entry.refrehTime = 0;
        }
        else if (i == 1)
        {
            entry.state = MDnsProtocolImpl::State::REMOVE;
        }
        impl->cacheMap_["ph" + std::to_string(i)] = entry;
    }
    EXPECT_TRUE(impl->EnsureCacheCapacityLocked("newentry"));
    EXPECT_EQ(impl->cacheMap_.count("ph0"), 0u);
    EXPECT_EQ(impl->cacheMap_.count("ph1"), 0u);
    EXPECT_EQ(impl->cacheMap_.count("ph2"), 1u);
    impl->cacheMap_.clear();
    for (size_t i = 0; i < 4096; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.ttl = 0;
        entry.state = MDnsProtocolImpl::State::LIVE;
        impl->cacheMap_["ph" + std::to_string(i)] = entry;
    }
    EXPECT_TRUE(impl->EnsureCacheCapacityLocked("newentry"));
    EXPECT_EQ(impl->cacheMap_.size(), 4095u);
    EXPECT_EQ(impl->cacheMap_.count("ph0"), 0u);
    impl->cacheMap_.clear();

    MDnsMessage msg;
    DNSProto::ResourceRecord ptrBadName;
    ptrBadName.name = "bad.other";
    ptrBadName.rtype = DNSProto::RRTYPE_PTR;
    ptrBadName.rdata = std::string("svc._adm._tcp.local");
    msg.answers.push_back(ptrBadName);
    DNSProto::ResourceRecord ptrNoBrowser;
    ptrNoBrowser.name = impl->Decorated("_absent._tcp");
    ptrNoBrowser.rtype = DNSProto::RRTYPE_PTR;
    ptrNoBrowser.rdata = std::string("svc._absent._tcp.local");
    msg.answers.push_back(ptrNoBrowser);
    DNSProto::ResourceRecord ptrWrongData;
    ptrWrongData.name = ptrName;
    ptrWrongData.rtype = DNSProto::RRTYPE_PTR;
    ptrWrongData.rdata = int32_t{1};
    msg.answers.push_back(ptrWrongData);
    ptrWrongData.rdata = std::string("baddata");
    msg.answers.push_back(ptrWrongData);
    ptrWrongData.rdata = std::string("other._other._tcp.local");
    msg.answers.push_back(ptrWrongData);
    DNSProto::ResourceRecord ptrValid;
    ptrValid.name = ptrName;
    ptrValid.rtype = DNSProto::RRTYPE_PTR;
    ptrValid.rdata = std::string("svc._adm._tcp.local");
    msg.answers.push_back(ptrValid);
    DNSProto::ResourceRecord nonPtr;
    nonPtr.name = ptrName;
    nonPtr.rtype = DNSProto::RRTYPE_A;
    msg.answers.push_back(nonPtr);
    DNSProto::ResourceRecord srvUnknown;
    srvUnknown.name = impl->Decorated("unknown._adm._tcp");
    srvUnknown.rtype = DNSProto::RRTYPE_SRV;
    srvUnknown.rdata = DNSProto::RDataSrv{.port = 1, .name = "host.local"};
    msg.additional.push_back(srvUnknown);
    DNSProto::ResourceRecord srvWrongData;
    srvWrongData.name = impl->Decorated("svc._adm._tcp");
    srvWrongData.rtype = DNSProto::RRTYPE_SRV;
    srvWrongData.rdata = std::string("bad");
    msg.additional.push_back(srvWrongData);
    DNSProto::ResourceRecord srvBadHost;
    srvBadHost.name = impl->Decorated("svc._adm._tcp");
    srvBadHost.rtype = DNSProto::RRTYPE_SRV;
    srvBadHost.rdata = DNSProto::RDataSrv{.port = 1, .name = "bad"};
    msg.additional.push_back(srvBadHost);
    std::string cachedInstance = impl->Decorated("cached._adm._tcp");
    impl->cacheMap_[cachedInstance].domain = "cachedhost.local";
    impl->cacheMap_[cachedInstance].state = MDnsProtocolImpl::State::LIVE;
    impl->cacheMap_[cachedInstance].ttl = 120;
    impl->cacheMap_[cachedInstance].refrehTime = MilliSecondsSinceEpochTest();
    DNSProto::ResourceRecord srvCached;
    srvCached.name = cachedInstance;
    srvCached.rtype = DNSProto::RRTYPE_SRV;
    srvCached.rdata = DNSProto::RDataSrv{.port = 1, .name = "cachedhost.local"};
    msg.additional.push_back(srvCached);
    DNSProto::ResourceRecord srvBrowserKnown;
    srvBrowserKnown.name = impl->Decorated("svc._adm._tcp");
    srvBrowserKnown.rtype = DNSProto::RRTYPE_SRV;
    srvBrowserKnown.rdata = DNSProto::RDataSrv{.port = 1, .name = "browserhost.local"};
    msg.additional.push_back(srvBrowserKnown);
    DNSProto::ResourceRecord srvBrowserOnly;
    srvBrowserOnly.name = impl->Decorated("browseronly._adm._tcp");
    srvBrowserOnly.rtype = DNSProto::RRTYPE_SRV;
    srvBrowserOnly.rdata = DNSProto::RDataSrv{.port = 1, .name = "browseronlyhost.local"};
    msg.additional.push_back(srvBrowserOnly);
    DNSProto::ResourceRecord srvBadName;
    srvBadName.name = "bad.other";
    srvBadName.rtype = DNSProto::RRTYPE_SRV;
    srvBadName.rdata = DNSProto::RDataSrv{.port = 1, .name = "host.local"};
    msg.additional.push_back(srvBadName);
    DNSProto::ResourceRecord ptrBadType;
    ptrBadType.name = ptrName;
    ptrBadType.rtype = DNSProto::RRTYPE_PTR;
    ptrBadType.rdata = std::string("svc.bad._tcp.local");
    msg.answers.push_back(ptrBadType);
    DNSProto::ResourceRecord ptrAdditional;
    ptrAdditional.name = ptrName;
    ptrAdditional.rtype = DNSProto::RRTYPE_PTR;
    ptrAdditional.rdata = std::string("svc._adm._tcp.local");
    msg.additional.push_back(ptrAdditional);
    std::set<std::string> packetPtrInstances;
    std::set<std::string> packetSrvDomains;
    impl->PreparePacketAdmissionLocked(msg, packetPtrInstances, packetSrvDomains);
    EXPECT_EQ(packetPtrInstances.count(impl->Decorated("svc._adm._tcp")), 1u);
    EXPECT_EQ(packetSrvDomains.count("cachedhost.local"), 1u);
    EXPECT_EQ(packetSrvDomains.count("browserhost.local"), 1u);
    EXPECT_EQ(packetSrvDomains.count("browseronlyhost.local"), 1u);

    std::set<std::string> changed;
    std::set<std::string> emptyPtr;
    std::set<std::string> emptySrv;
    DNSProto::ResourceRecord rr;
    rr.name = "notlocal";
    rr.rtype = DNSProto::RRTYPE_PTR;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.name = impl->Decorated("_nobrowser._tcp");
    rr.rdata = std::string("svc._nobrowser._tcp.local");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.name = ptrName;
    rr.rdata = int32_t{1};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.rdata = std::string("baddata");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.rdata = std::string("other._other._tcp.local");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.rdata = std::string("svc.bad._tcp.local");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));

    std::string srvMapName = impl->Decorated("s._adm._tcp");
    impl->srvMap_[srvMapName] = MDnsProtocolImpl::Result{.serviceName = "s", .serviceType = serviceType, .port = 1};
    rr.name = srvMapName;
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.ttl = 120;
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "host.local"};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.name = impl->Decorated("unknown._adm._tcp");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    std::set<std::string> ptrInstances;
    ptrInstances.insert(rr.name);
    rr.ttl = 0;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    for (size_t i = 0; i < 4096; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.ttl = 0;
        entry.state = MDnsProtocolImpl::State::LIVE;
        impl->cacheMap_["cap" + std::to_string(i)] = entry;
    }
    rr.ttl = 120;
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "host.local"};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    impl->cacheMap_.clear();
    rr.rdata = std::string("bad");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "bad"};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "host.local"};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    EXPECT_EQ(impl->cacheMap_.count(rr.name), 1u);

    rr.rtype = DNSProto::RRTYPE_TXT;
    rr.rdata = std::string("bad");
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    TxtRecordEncoded hugeTxt(9000, 0x61);
    rr.rdata = hugeTxt;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    TxtRecordEncoded validTxt(1, 0x61);
    rr.rdata = validTxt;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));

    std::string browserOnlyInstance = impl->Decorated("browseronly._adm._tcp");
    rr.name = browserOnlyInstance;
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.ttl = 120;
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "browseronlyhost.local"};
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_EQ(impl->cacheMap_.count(browserOnlyInstance), 1u);
    rr.ttl = 0;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));

    rr.rtype = DNSProto::RRTYPE_A;
    rr.name = impl->Decorated("addr._adm._tcp");
    rr.ttl = 0;
    in_addr addr{};
    inet_pton(AF_INET, "10.0.0.1", &addr);
    rr.rdata = addr;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.ttl = 120;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    std::set<std::string> srvDomains;
    srvDomains.insert(rr.name);
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, srvDomains));
    EXPECT_EQ(impl->cacheMap_.count(rr.name), 1u);

    std::string hostEntry = "entryhost.local";
    impl->cacheMap_[hostEntry].domain = hostEntry;
    rr.name = hostEntry;
    rr.ttl = 120;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    std::string hostDomain = impl->GetHostDomain();
    rr.name = hostDomain;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    rr.name = hostEntry;
    rr.ttl = 0;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    impl->cacheMap_.clear();
    MDnsProtocolImpl::Result searchEntry;
    searchEntry.domain = "searchhost.local";
    searchEntry.state = MDnsProtocolImpl::State::LIVE;
    searchEntry.ttl = 120;
    searchEntry.refrehTime = MilliSecondsSinceEpochTest();
    impl->cacheMap_["otherdomain"] = searchEntry;
    rr.name = "searchhost.local";
    rr.ttl = 120;
    MDnsProtocolImpl::AnswerAdmissionContext cachedHostAdmission;
    cachedHostAdmission.cachedDomains.insert("searchhost.local");
    impl->ProcessAnswerRecordInternal(false, rr, changed, cachedHostAdmission);
    EXPECT_EQ(impl->cacheMap_.count("searchhost.local"), 1u);
    impl->cacheMap_.clear();
    for (size_t i = 0; i < 4096; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.ttl = 0;
        entry.state = MDnsProtocolImpl::State::LIVE;
        impl->cacheMap_["afull" + std::to_string(i)] = entry;
    }
    rr.name = hostDomain;
    rr.ttl = 120;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    impl->cacheMap_.clear();
    impl->browserMap_.clear();
    impl->srvMap_.clear();
}

HWTEST_F(MDnsProtocolImplTest, QuestionLimitBranchCoverageTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->srvMap_.clear();
    int sock = 100;
    sockaddr_storage storage{};
    auto *sin = reinterpret_cast<sockaddr_in *>(&storage);
    sin->sin_family = AF_INET;
    sin->sin_addr.s_addr = INADDR_ANY;
    impl->listener_.saddr_[sock] = storage;
    MDnsMessage emptyMsg;
    impl->ProcessQuestion(sock, emptyMsg);

    std::string serviceType = "_qlimit._tcp";
    std::string decoratedType = impl->Decorated(serviceType);
    MDnsProtocolImpl::Result result;
    result.serviceName = "svcQ";
    result.serviceType = serviceType;
    result.port = 12345;
    result.txt = TxtRecordEncoded(8900, 0x61);
    impl->srvMap_[impl->Decorated("svcQ." + serviceType)] = result;
    MDnsProtocolImpl::Result badType;
    badType.serviceName = "bad";
    badType.serviceType = "badtype";
    impl->srvMap_["badkey"] = badType;
    MDnsProtocolImpl::Result otherType;
    otherType.serviceName = "otherQ";
    otherType.serviceType = "_otherq._tcp";
    otherType.port = 12345;
    impl->srvMap_[impl->Decorated("otherQ._otherq._tcp")] = otherType;

    DNSProto::Question qu;
    qu.name = decoratedType;
    qu.qtype = DNSProto::RRTYPE_PTR;
    std::any anyAddr = in_addr_t{INADDR_ANY};
    DNSProto::RRType anyAddrType = DNSProto::RRTYPE_A;
    MDnsMessage resp;
    resp.answers.resize(256);
    int phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    resp = MDnsMessage{};
    resp.answers.resize(254);
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_EQ(resp.answers.size(), 254u);
    resp = MDnsMessage{};
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_TRUE(resp.answers.empty());
    EXPECT_TRUE(resp.additional.empty());

    qu.name = impl->Decorated("missing." + serviceType);
    qu.qtype = DNSProto::RRTYPE_SRV;
    phase = 0;
    resp = MDnsMessage{};
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_EQ(phase, 0);

    auto makeLargeResponse = []()
    {
        MDnsMessage message;
        for (int i = 0; i < 12; ++i)
        {
            DNSProto::ResourceRecord big;
            big.name = "x.local";
            big.rtype = DNSProto::RRTYPE_TXT;
            big.rclass = DNSProto::RRCLASS_IN;
            big.ttl = 120;
            big.rdata = TxtRecordEncoded(900, 0x61);
            message.additional.push_back(big);
        }
        return message;
    };
    qu.name = impl->Decorated("svcQ." + serviceType);
    qu.qtype = DNSProto::RRTYPE_SRV;
    resp = makeLargeResponse();
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_TRUE(resp.answers.empty());
    qu.qtype = DNSProto::RRTYPE_PTR;
    resp = makeLargeResponse();
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_TRUE(resp.answers.empty());
    qu.qtype = DNSProto::RRTYPE_TXT;
    resp = makeLargeResponse();
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_TRUE(resp.answers.empty());
    qu.name = impl->Decorated("missing." + serviceType);
    resp = MDnsMessage{};
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_EQ(phase, 0);

    qu.name = impl->GetHostDomain();
    qu.qtype = DNSProto::RRTYPE_A;
    anyAddrType = DNSProto::RRTYPE_AAAA;
    resp = makeLargeResponse();
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_TRUE(resp.answers.empty());
    resp = MDnsMessage{};
    phase = 0;
    impl->ProcessQuestionRecord(anyAddr, anyAddrType, qu, phase, resp);
    EXPECT_EQ(phase, 0);

    MDnsConfig config = impl->GetConfig();
    config.hostname = std::string(120, 'h');
    impl->SetConfig(config);
    MDnsMessage processMsg;
    processMsg.header.qdcount = 1;
    processMsg.questions.emplace_back(DNSProto::Question{
        .name = impl->Decorated("svcQ." + serviceType),
        .qtype = DNSProto::RRTYPE_TXT,
        .qclass = DNSProto::RRCLASS_IN,
    });
    impl->ProcessQuestion(sock, processMsg);
    impl->srvMap_.clear();
}

HWTEST_F(MDnsClientTest, StartDiscoverReplayErrorTest001, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replayerr._tcp";
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> cb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_NE(cb2, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> dispatcher = mock->GetStartedCallback();
    ASSERT_NE(dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "svcErr";
    info.type = serviceType;
    info.port = DEMO_PORT;
    ASSERT_EQ(dispatcher->HandleServiceFound(info, NETMANAGER_EXT_ERR_OPERATION_FAILED), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(dispatcher->HandleServiceLost(info, NETMANAGER_EXT_ERR_OPERATION_FAILED), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb2->foundCount, 0);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(client.StopDiscoverService(cb2), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsClientResumeTest, SaveRegisterServiceLimitTest001, TestSize.Level1)
{
    auto &resume = MDnsClientResume::GetInstance();
    std::lock_guard<std::recursive_mutex> guard(resume.registerMutex_);
    RegisterServiceMap backup = resume.registerMap_;
    resume.registerMap_.clear();
    MDnsServiceInfo info;
    info.name = "resumeLimit";
    info.type = "_resumelimit._tcp";
    info.port = DEMO_PORT;
    sptr<MDnsDeathAwareRegistrationCallback> firstCb = nullptr;
    for (size_t i = 0; i < 64; ++i)
    {
        sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
        ASSERT_NE(cb, nullptr);
        if (firstCb == nullptr)
        {
            firstCb = cb;
        }
        EXPECT_EQ(resume.SaveRegisterService(info, cb), NETMANAGER_EXT_SUCCESS);
        EXPECT_EQ(resume.registerMap_.size(), i + 1);
    }
    sptr<MDnsDeathAwareRegistrationCallback> extra = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(extra, nullptr);
    EXPECT_EQ(resume.SaveRegisterService(info, extra), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(resume.registerMap_.size(), 64u);
    EXPECT_EQ(resume.registerMap_.count(extra), 0u);
    EXPECT_EQ(resume.SaveRegisterService(info, firstCb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(resume.registerMap_.size(), 64u);
    resume.registerMap_.swap(backup);
}

HWTEST_F(MDnsServerTest, ManagerChangedBranchCoverageTest, TestSize.Level1)
{
    auto &manager = MDnsManager::GetInstance();
    MDnsServiceInfo infoA;
    infoA.name = "mgrBranch";
    infoA.type = "_mgrbranchA._tcp";
    infoA.port = DEMO_PORT;
    MDnsServiceInfo infoB;
    infoB.name = "mgrBranch";
    infoB.type = "_mgrbranchB._tcp";
    infoB.port = DEMO_PORT;
    sptr<MDnsDeathAwareRegistrationCallback> regCb =
        new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(regCb, nullptr);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_[regCb] = infoA;
    }
    EXPECT_EQ(manager.RegisterService(infoB, regCb), NET_MDNS_ERR_CALLBACK_DUPLICATED);
    std::string decoratedA = manager.impl_->Decorated(infoA.name + MDNS_DOMAIN_SPLITER_STR + infoA.type);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decoratedA);
    }
    EXPECT_EQ(manager.RegisterService(infoA, regCb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(manager.registerMap_.count(regCb), 1u);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decoratedA);
    }
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        manager.registerMap_.erase(regCb);
    }

    EXPECT_EQ(manager.StopDiscoverService(nullptr), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
    sptr<MDnsCountingDiscoveryCallback> unknownCb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(unknownCb, nullptr);
    EXPECT_EQ(manager.StopDiscoverService(unknownCb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);

    std::string serviceType = "_mgrstop._tcp";
    sptr<MDnsCountingDiscoveryCallback> stopCb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(stopCb, nullptr);
    ASSERT_EQ(manager.StartDiscoverService(serviceType, stopCb), NETMANAGER_EXT_SUCCESS);
    std::string decoratedStop = manager.impl_->Decorated(serviceType);
    MDnsProtocolImpl::Result lostRes;
    lostRes.serviceName = "lostSvc";
    lostRes.serviceType = serviceType;
    lostRes.state = MDnsProtocolImpl::State::LIVE;
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->browserMap_[decoratedStop] = {lostRes};
    }
    EXPECT_EQ(manager.StopDiscoverService(stopCb), NETMANAGER_SUCCESS);
    EXPECT_EQ(stopCb->lostCount, 1);
    EXPECT_EQ(manager.StopDiscoverService(stopCb), NET_MDNS_ERR_CALLBACK_NOT_FOUND);

    std::string emptyType = "_mgrempty._tcp";
    sptr<MDnsCountingDiscoveryCallback> emptyCb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(emptyCb, nullptr);
    ASSERT_EQ(manager.StartDiscoverService(emptyType, emptyCb), NETMANAGER_EXT_SUCCESS);
    std::string decoratedEmpty = manager.impl_->Decorated(emptyType);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->browserMap_.erase(decoratedEmpty);
    }
    EXPECT_EQ(manager.StopDiscoverService(emptyCb), NETMANAGER_SUCCESS);
    EXPECT_EQ(emptyCb->lostCount, 0);

    std::string atomicType = "_mgratomic._tcp";
    sptr<MDnsCountingDiscoveryCallback> atomicCb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(atomicCb, nullptr);
    ASSERT_EQ(manager.StartDiscoverService(atomicType, atomicCb), NETMANAGER_EXT_SUCCESS);
    std::string decoratedAtomic = manager.impl_->Decorated(atomicType);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->browserMap_[decoratedAtomic] = {lostRes};
    }
    std::vector<MDnsServiceInfo> lostInfos;
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(atomicCb, lostInfos), NETMANAGER_SUCCESS);
    EXPECT_EQ(lostInfos.size(), 1u);

    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        auto backup = manager.discoveryMap_;
        manager.discoveryMap_.clear();
        guard.unlock();
        manager.RestartDiscoverService();
        guard.lock();
        manager.discoveryMap_.swap(backup);
    }

    std::string restartType = "_mgrrestart._tcp";
    std::string restartOther = "_mgrrestart2._tcp";
    sptr<MDnsCountingDiscoveryCallback> restartCb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> restartCb2 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    sptr<MDnsCountingDiscoveryCallback> restartCb3 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(restartCb1, nullptr);
    ASSERT_NE(restartCb2, nullptr);
    ASSERT_NE(restartCb3, nullptr);
    ASSERT_EQ(manager.StartDiscoverService(restartType, restartCb1), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(manager.StartDiscoverService(restartType, restartCb2), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(manager.StartDiscoverService(restartOther, restartCb3), NETMANAGER_EXT_SUCCESS);
    manager.RestartDiscoverService();
    std::string decoratedRestart = manager.impl_->Decorated(restartType);
    EXPECT_EQ(manager.impl_->typeCallbacks_[decoratedRestart].size(), 2u);
    std::vector<MDnsServiceInfo> restartLost;
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(restartCb1, restartLost), NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(restartCb2, restartLost), NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(restartCb3, restartLost), NETMANAGER_SUCCESS);
}

HWTEST_F(MDnsServiceTest, UnRegisterMissingInstanceConsistencyTest, TestSize.Level1)
{
    auto service = DelayedSingleton<MDnsService>::GetInstance();
    ASSERT_NE(service, nullptr);
    EnsureServiceDeathRecipient(service);
    auto &manager = MDnsManager::GetInstance();
    int32_t uid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    MDnsServiceInfo info;
    info.name = "unregmissing";
    info.type = "_unregmissing._tcp";
    info.port = DEMO_PORT;
    sptr<MDnsDeathAwareRegistrationCallback> cb = new (std::nothrow) MDnsDeathAwareRegistrationCallback();
    ASSERT_NE(cb, nullptr);
    ASSERT_EQ(service->RegisterService(info, cb), NETMANAGER_EXT_SUCCESS);
    FlushManagerRegisterTasks();
    std::string key = info.name + MDNS_DOMAIN_SPLITER_STR + info.type;
    std::string decorated = manager.impl_->Decorated(key);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.impl_->mutex_);
        manager.impl_->srvMap_.erase(decorated);
    }
    EXPECT_EQ(service->UnRegisterService(cb), NET_MDNS_ERR_SERVICE_INSTANCE_NOT_FOUND);
    {
        std::lock_guard<std::recursive_mutex> guard(manager.registerMutex_);
        EXPECT_EQ(manager.registerMap_.count(cb), 0u);
    }
    {
        std::lock_guard<ffrt::mutex> guard(service->registerOpMutex_);
        EXPECT_EQ(service->registerOwners_.count(std::make_pair(uid, key)), 0u);
    }
    EXPECT_EQ(cb->removeDeathCount, 1);
}

HWTEST_F(MDnsProtocolImplTest, CacheAdmissionHygieneTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->cacheMap_.clear();
    impl->srvMap_.clear();
    std::string serviceType = "_hygiene._tcp";
    std::string zombie = impl->Decorated("zombie." + serviceType);
    impl->cacheMap_[zombie].state = MDnsProtocolImpl::State::REMOVE;
    impl->cacheMap_[zombie].ttl = 0;
    impl->cacheMap_[zombie].refrehTime = MilliSecondsSinceEpochTest();
    impl->cacheMap_[zombie].domain = "zombiehost.local";
    EXPECT_FALSE(impl->IsCacheEntryUsableLocked(zombie));
    impl->KillCache(zombie);
    EXPECT_EQ(impl->cacheMap_.count(zombie), 0u);

    impl->cacheMap_[zombie].state = MDnsProtocolImpl::State::REMOVE;
    impl->cacheMap_[zombie].ttl = 0;
    impl->cacheMap_[zombie].refrehTime = MilliSecondsSinceEpochTest();
    impl->cacheMap_[zombie].domain = "zombiehost.local";
    DNSProto::ResourceRecord rr;
    rr.name = zombie;
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.ttl = 120;
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "newhost.local"};
    std::set<std::string> changed;
    std::set<std::string> emptyPtr;
    std::set<std::string> emptySrv;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_TRUE(changed.empty());
    EXPECT_EQ(impl->cacheMap_[zombie].domain, "zombiehost.local");

    impl->cacheMap_.clear();
    int64_t now = MilliSecondsSinceEpochTest();
    impl->cacheMap_["expired.local"].state = MDnsProtocolImpl::State::LIVE;
    impl->cacheMap_["expired.local"].ttl = 1;
    impl->cacheMap_["expired.local"].refrehTime = now - 5000;
    impl->cacheMap_["pending.local"].state = MDnsProtocolImpl::State::ADD;
    impl->cacheMap_["pending.local"].ttl = 0;
    impl->cacheMap_["pending.local"].refrehTime = now - 31000;
    impl->cacheMap_["fresh.local"].state = MDnsProtocolImpl::State::LIVE;
    impl->cacheMap_["fresh.local"].ttl = 120;
    impl->cacheMap_["fresh.local"].refrehTime = now;
    MDnsProtocolImpl::SetScreenState(true);
    impl->lastRunTime = -1;
    EXPECT_FALSE(impl->Browse());
    EXPECT_EQ(impl->cacheMap_.count("expired.local"), 0u);
    EXPECT_EQ(impl->cacheMap_.count("pending.local"), 0u);
    EXPECT_EQ(impl->cacheMap_.count("fresh.local"), 1u);

    impl->cacheMap_.clear();
    for (size_t i = 0; i < 4096; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.state = MDnsProtocolImpl::State::LIVE;
        entry.ttl = 0;
        entry.refrehTime = 0;
        impl->cacheMap_["resfull" + std::to_string(i)] = entry;
    }
    EXPECT_TRUE(impl->ResolveInstanceFromNet(impl->Decorated("newres." + serviceType), nullptr));
    EXPECT_EQ(impl->cacheMap_.size(), 4096u);
    EXPECT_EQ(impl->cacheMap_.count("resfull0"), 0u);
    EXPECT_TRUE(impl->ResolveFromNet("newres.local", nullptr));
    EXPECT_EQ(impl->cacheMap_.size(), 4096u);
    EXPECT_EQ(impl->cacheMap_.count("resfull1"), 0u);
    impl->cacheMap_.clear();
}

HWTEST_F(MDnsProtocolImplTest, CacheTtlClampAndPendingResolveLimitTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    impl->srvMap_.clear();
    std::string serviceType = "_ttlclamp._tcp";
    std::string instance = impl->Decorated("ttlSvc." + serviceType);
    DNSProto::ResourceRecord rr;
    rr.name = instance;
    rr.rtype = DNSProto::RRTYPE_SRV;
    rr.ttl = 0xFFFFFFFFU;
    rr.rdata = DNSProto::RDataSrv{.port = 1, .name = "ttlhost.local"};
    std::set<std::string> changed;
    std::set<std::string> ptrInstances{instance};
    std::set<std::string> emptySrv;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(ptrInstances, emptySrv));
    ASSERT_EQ(impl->cacheMap_.count(instance), 1u);
    EXPECT_EQ(impl->cacheMap_[instance].ttl, 4500u);

    impl->cacheMap_.clear();
    int64_t now = MilliSecondsSinceEpochTest();
    for (size_t i = 0; i < 256; ++i)
    {
        MDnsProtocolImpl::Result entry;
        entry.state = MDnsProtocolImpl::State::ADD;
        entry.ttl = 0;
        entry.refrehTime = now;
        impl->cacheMap_["pendingResolve" + std::to_string(i)] = entry;
    }
    EXPECT_FALSE(impl->ResolveFromNet("overflow.local", nullptr));
    EXPECT_FALSE(impl->ResolveInstanceFromNet(impl->Decorated("overflow." + serviceType), nullptr));
    EXPECT_EQ(impl->cacheMap_.size(), 256u);

    impl->cacheMap_.clear();
    MDnsProtocolImpl::Result stale;
    stale.state = MDnsProtocolImpl::State::ADD;
    stale.ttl = 0;
    stale.refrehTime = now - 31000;
    impl->cacheMap_["staleResolve"] = stale;
    impl->AddEvent("staleResolve", []()
                   { return false; });
    EXPECT_EQ(impl->taskOnChange_["staleResolve"].size(), 1u);
    impl->PruneExpiredCacheLocked();
    EXPECT_EQ(impl->cacheMap_.count("staleResolve"), 0u);
    EXPECT_EQ(impl->taskOnChange_.count("staleResolve"), 0u);
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, BrowserCacheEvictionConsistencyTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    int64_t now = MilliSecondsSinceEpochTest();
    impl->lastRunTime = now;
    std::string serviceType = "_browserconsist._tcp";
    std::string decorated = impl->Decorated(serviceType);
    sptr<MDnsCountingDiscoveryCallback> cb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    auto &manager = MDnsManager::GetInstance();
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_[cb] = decorated;
    }
    impl->typeCallbacks_[decorated] = {cb};
    MDnsProtocolImpl::Result live;
    live.serviceName = "browserSvc";
    live.serviceType = serviceType;
    live.state = MDnsProtocolImpl::State::LIVE;
    live.ttl = 120;
    live.refrehTime = now;
    std::string fullName = impl->Decorated(live.serviceName + MDNS_DOMAIN_SPLITER_STR + serviceType);
    impl->browserMap_[decorated] = {live};
    impl->cacheMap_[fullName] = live;
    impl->cacheMap_[fullName].ttl = 1;
    impl->cacheMap_[fullName].refrehTime = now - 5000;
    impl->PruneExpiredCacheLocked();
    EXPECT_EQ(impl->cacheMap_.count(fullName), 0u);
    EXPECT_FALSE(impl->NotifyBrowserChanges(decorated));
    EXPECT_EQ(cb->foundCount, 0);

    std::vector<MDnsProtocolImpl::Result> results;
    for (int i = 0; i < 9; ++i)
    {
        MDnsProtocolImpl::Result r;
        r.serviceName = "probeSvc" + std::to_string(i);
        r.serviceType = serviceType;
        r.state = MDnsProtocolImpl::State::LIVE;
        r.refrehTime = now - DEFAULT_LOST_MS - 1;
        r.probeAddr = "127.0.0.1";
        r.probePort = CLOSED_PORT;
        results.push_back(r);
    }
    impl->handleOfflineService(decorated, results);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].serviceName, "probeSvc8");

    impl->cacheMap_.clear();
    MDnsProtocolImpl::Result fresh;
    fresh.serviceName = "probeUpdate";
    fresh.serviceType = serviceType;
    fresh.state = MDnsProtocolImpl::State::ADD;
    impl->browserMap_[decorated] = {fresh};
    DNSProto::ResourceRecord srvRR;
    srvRR.name = impl->Decorated(fresh.serviceName + MDNS_DOMAIN_SPLITER_STR + serviceType);
    srvRR.rtype = DNSProto::RRTYPE_SRV;
    srvRR.ttl = 120;
    srvRR.rdata = DNSProto::RDataSrv{.priority = 0, .weight = 0, .port = 4242, .name = impl->GetHostDomain()};
    std::set<std::string> changed;
    impl->UpdateSrv(false, srvRR, changed);
    EXPECT_EQ(impl->browserMap_[decorated][0].probePort, 4242);
    DNSProto::ResourceRecord addrRR;
    addrRR.name = impl->GetHostDomain();
    addrRR.rtype = DNSProto::RRTYPE_A;
    addrRR.ttl = 120;
    in_addr addr{};
    ASSERT_EQ(inet_pton(AF_INET, "127.0.0.1", &addr), 1);
    addrRR.rdata = addr;
    impl->UpdateAddr(false, addrRR, changed);
    EXPECT_EQ(impl->browserMap_[decorated][0].probeAddr, "127.0.0.1");
    srvRR.rdata = DNSProto::RDataSrv{.priority = 0, .weight = 0, .port = 4243, .name = "newhost.local"};
    impl->UpdateSrv(false, srvRR, changed);
    EXPECT_EQ(impl->browserMap_[decorated][0].probePort, 4243);
    EXPECT_TRUE(impl->browserMap_[decorated][0].probeAddr.empty());
    impl->typeCallbacks_.clear();
    {
        std::unique_lock<std::shared_mutex> guard(manager.discoveryMutex_);
        manager.discoveryMap_.erase(cb);
    }
    impl->browserMap_.clear();
    impl->cacheMap_.clear();
}

HWTEST_F(MDnsProtocolImplTest, TaskQueueAndListenerFailureBoundTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    for (size_t i = 0; i < 1024; ++i)
    {
        impl->AddTask([]()
                      { return true; }, false);
    }
    EXPECT_EQ(impl->taskQueue_.size(), 1024u);
    impl->AddTask([]()
                  { return true; }, false);
    EXPECT_EQ(impl->taskQueue_.size(), 1024u);
    impl->AddCriticalTask([]()
                          { return true; }, false);
    EXPECT_EQ(impl->criticalTaskQueue_.size(), 1u);
    impl->RunTaskQueue(impl->criticalTaskQueue_);
    EXPECT_TRUE(impl->criticalTaskQueue_.empty());
    impl->RunTaskQueue(impl->taskQueue_);
    EXPECT_TRUE(impl->taskQueue_.empty());

    impl->listener_.ctrlPair_[0] = -1;
    EXPECT_FALSE(impl->listener_.Start());
}

HWTEST_F(MDnsProtocolImplTest, ExpiredResolveDoesNotReturnStaleDataTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    int64_t now = MilliSecondsSinceEpochTest();
    std::string serviceType = "_stale._tcp";
    std::string instance = impl->Decorated("staleSvc." + serviceType);
    MDnsProtocolImpl::Result stale;
    stale.serviceName = "staleSvc";
    stale.serviceType = serviceType;
    stale.domain = "stalehost.local";
    stale.port = DEMO_PORT;
    stale.addr = "10.0.0.9";
    stale.txt = TxtRecordEncoded(8, 0x61);
    stale.state = MDnsProtocolImpl::State::LIVE;
    stale.ttl = 120;
    stale.refrehTime = now - 500000;
    impl->cacheMap_[instance] = stale;
    EXPECT_FALSE(impl->IsInstanceCacheAvailable(instance));
    (void)impl->ResolveInstanceFromNet(instance, nullptr);
    EXPECT_EQ(impl->cacheMap_[instance].state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(impl->cacheMap_[instance].ttl, 0u);
    EXPECT_EQ(impl->cacheMap_[instance].domain, stale.domain);
    EXPECT_EQ(impl->cacheMap_[instance].addr, stale.addr);
    EXPECT_EQ(impl->cacheMap_[instance].txt, stale.txt);
    EXPECT_EQ(impl->cacheMap_[instance].port, stale.port);
    EXPECT_FALSE(impl->ResolveInstanceFromCache(instance, nullptr));

    std::string domain = "staleweb.local";
    MDnsProtocolImpl::Result staleDomain;
    staleDomain.domain = domain;
    staleDomain.addr = "10.0.0.8";
    staleDomain.state = MDnsProtocolImpl::State::LIVE;
    staleDomain.ttl = 120;
    staleDomain.refrehTime = now - 500000;
    impl->cacheMap_[domain] = staleDomain;
    EXPECT_FALSE(impl->IsDomainCacheAvailable(domain));
    (void)impl->ResolveFromNet(domain, nullptr);
    EXPECT_EQ(impl->cacheMap_[domain].state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(impl->cacheMap_[domain].ttl, 0u);
    EXPECT_EQ(impl->cacheMap_[domain].addr, staleDomain.addr);
    EXPECT_FALSE(impl->ResolveFromCache(domain, nullptr));
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, ExistingCacheEntryTxtBudgetTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->taskOnChange_.clear();
    impl->cacheMap_.clear();
    int64_t now = MilliSecondsSinceEpochTest();
    std::string serviceType = "_budget._tcp";
    std::string target = impl->Decorated("budgetSvc." + serviceType);
    MDnsProtocolImpl::Result targetEntry;
    targetEntry.serviceName = "budgetSvc";
    targetEntry.serviceType = serviceType;
    targetEntry.state = MDnsProtocolImpl::State::LIVE;
    targetEntry.ttl = 120;
    targetEntry.refrehTime = now;
    impl->cacheMap_[target] = targetEntry;
    MDnsProtocolImpl::Result filler;
    filler.serviceName = "filler";
    filler.serviceType = serviceType;
    filler.txt = TxtRecordEncoded(2048, 0x62);
    filler.state = MDnsProtocolImpl::State::LIVE;
    filler.ttl = 120;
    filler.refrehTime = now - 100000;
    for (size_t i = 0; i < 4095; ++i)
    {
        std::string key = "evictable" + std::to_string(i);
        filler.refrehTime = (i == 0) ? 0 : now - static_cast<int64_t>(i);
        impl->cacheMap_[key] = filler;
    }
    impl->AddEvent("evictable0", []()
                   { return false; });
    EXPECT_EQ(impl->taskOnChange_.count("evictable0"), 1u);
    DNSProto::ResourceRecord rr;
    rr.name = target;
    rr.rtype = DNSProto::RRTYPE_TXT;
    rr.ttl = 120;
    rr.rdata = TxtRecordEncoded(8900, 0x63);
    std::set<std::string> changed;
    std::set<std::string> emptyPtr;
    std::set<std::string> emptySrv;
    impl->ProcessAnswerRecordInternal(false, rr, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_LT(impl->cacheMap_.size(), 4096u);
    EXPECT_EQ(impl->cacheMap_.count("evictable0"), 0u);
    EXPECT_EQ(impl->taskOnChange_.count("evictable0"), 0u);
    size_t totalBytes = 0;
    for (const auto &item : impl->cacheMap_)
    {
        totalBytes += item.second.serviceName.size() + item.second.serviceType.size() +
                      item.second.domain.size() + item.second.addr.size() + item.second.txt.size();
    }
    EXPECT_LE(totalBytes, 8u * 1024u * 1024u);
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
}

class MDnsStopOnFoundCallback : public IRemoteStub<IDiscoveryCallback>
{
public:
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        foundCount++;
        if (client != nullptr)
        {
            MDnsClient *target = client;
            client = nullptr;
            sptr<IDiscoveryCallback> self = this;
            stopRet = target->StopDiscoverService(self);
        }
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override { return NETMANAGER_EXT_SUCCESS; }
    MDnsClient *client = nullptr;
    int32_t stopRet = NETMANAGER_EXT_ERR_INTERNAL;
    int foundCount = 0;
};

HWTEST_F(MDnsClientTest, StartDiscoverReplayReentrantStopTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_replaystop._tcp";
    sptr<MDnsCountingDiscoveryCallback> cb1 = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb1, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb1), NETMANAGER_EXT_SUCCESS);
    sptr<IDiscoveryCallback> dispatcher = mock->GetStartedCallback();
    ASSERT_NE(dispatcher, nullptr);
    MDnsServiceInfo info1;
    info1.name = "svcA";
    info1.type = serviceType;
    info1.port = DEMO_PORT;
    MDnsServiceInfo info2 = info1;
    info2.name = "svcB";
    ASSERT_EQ(dispatcher->HandleServiceFound(info1, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(dispatcher->HandleServiceFound(info2, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);

    sptr<MDnsStopOnFoundCallback> cb2 = new (std::nothrow) MDnsStopOnFoundCallback();
    ASSERT_NE(cb2, nullptr);
    cb2->client = &client;
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb2), NETMANAGER_EXT_SUCCESS);
    ASSERT_EQ(dispatcher->HandleServiceFound(info1, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(cb2->foundCount, 1);
    EXPECT_EQ(cb2->stopRet, NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStopCount(), 0);
    EXPECT_EQ(client.StopDiscoverService(cb1), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(mock->GetStopCount(), 1);
}

class MDnsQueueBurstCallback : public DiscoveryCallbackStub
{
public:
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        ports.push_back(info.port);
        if (!burstDone && dispatcher != nullptr && info.port == 1)
        {
            burstDone = true;
            for (int port = 2; port <= 300; ++port)
            {
                MDnsServiceInfo next = info;
                next.port = port;
                dispatcher->HandleServiceFound(next, NETMANAGER_EXT_SUCCESS);
            }
        }
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    sptr<IDiscoveryCallback> dispatcher;
    bool burstDone = false;
    std::vector<int> ports;
};

HWTEST_F(MDnsClientTest, DiscoveryEventQueueCoalesceLatestPayloadTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_queueburst._tcp";
    sptr<MDnsQueueBurstCallback> cb = new (std::nothrow) MDnsQueueBurstCallback();
    ASSERT_NE(cb, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    cb->dispatcher = mock->GetStartedCallback();
    ASSERT_NE(cb->dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "burstSvc";
    info.type = serviceType;
    info.port = 1;
    ASSERT_EQ(cb->dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    EXPECT_GT(cb->ports.size(), 1u);
    if (cb->ports.size() > 1)
    {
        auto iter = std::find(cb->ports.begin() + 1, cb->ports.end(), 300);
        EXPECT_NE(iter, cb->ports.end());
    }
    EXPECT_EQ(client.StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
}

class MDnsErrorResolveCallback : public ResolveCallbackStub
{
public:
    int32_t HandleResolveResult(const MDnsServiceInfo &info, int32_t retCode) override
    {
        (void)info;
        count++;
        code = retCode;
        codes.push_back(retCode);
        return NETMANAGER_EXT_SUCCESS;
    }
    int count = 0;
    int32_t code = NETMANAGER_EXT_SUCCESS;
    std::vector<int32_t> codes;
};

HWTEST_F(MDnsProtocolImplTest, SplitPacketAndTypeAdmissionTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
    impl->pendingResolveCallbacks_.clear();
    std::string serviceType = "_split._tcp";
    std::string decoratedType = impl->Decorated(serviceType);
    impl->browserMap_[decoratedType] = {};

    MDnsProtocolImpl::Result dummy;
    (void)dummy;
    in_addr addr{};
    ASSERT_EQ(inet_pton(AF_INET, "10.1.2.3", &addr), 1);
    std::set<std::string> changed;
    std::set<std::string> emptyPtr;
    std::set<std::string> emptySrv;
    DNSProto::ResourceRecord aRR;
    aRR.name = impl->Decorated("splitHost");
    aRR.rtype = DNSProto::RRTYPE_A;
    aRR.ttl = 120;
    aRR.rdata = addr;
    impl->ProcessAnswerRecordInternal(false, aRR, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_EQ(impl->cacheMap_.count(aRR.name), 0u);
    EXPECT_EQ(impl->pendingHostRecords_.count(aRR.name), 1u);

    DNSProto::ResourceRecord badSrv;
    badSrv.name = aRR.name;
    badSrv.rtype = DNSProto::RRTYPE_SRV;
    badSrv.ttl = 120;
    badSrv.rdata = DNSProto::RDataSrv{.priority = 0, .weight = 0, .port = 9999, .name = "other.local"};
    impl->ProcessAnswerRecordInternal(false, badSrv, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_FALSE(impl->cacheMap_[aRR.name].hasSrv);
    EXPECT_TRUE(impl->cacheMap_[aRR.name].domain.empty());

    std::string instance = impl->Decorated("splitSvc." + serviceType);
    DNSProto::ResourceRecord srvRR;
    srvRR.name = instance;
    srvRR.rtype = DNSProto::RRTYPE_SRV;
    srvRR.ttl = 120;
    srvRR.rdata = DNSProto::RDataSrv{.priority = 0, .weight = 0, .port = 4321, .name = aRR.name};
    impl->ProcessAnswerRecordInternal(false, srvRR, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    ASSERT_EQ(impl->cacheMap_.count(instance), 1u);
    EXPECT_EQ(impl->cacheMap_[instance].port, 4321);
    EXPECT_EQ(impl->cacheMap_[instance].domain, aRR.name);
    EXPECT_EQ(impl->pendingHostRecords_.count(aRR.name), 0u);
    ASSERT_EQ(impl->cacheMap_.count(aRR.name), 1u);
    EXPECT_EQ(impl->cacheMap_[aRR.name].addr, "10.1.2.3");
    EXPECT_TRUE(impl->cacheMap_[aRR.name].hasAddr);

    DNSProto::ResourceRecord txtRR;
    txtRR.name = instance;
    txtRR.rtype = DNSProto::RRTYPE_TXT;
    txtRR.ttl = 120;
    txtRR.rdata = TxtRecordEncoded{0x01, 0x61};
    impl->ProcessAnswerRecordInternal(false, txtRR, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_TRUE(impl->cacheMap_[instance].hasTxt);

    DNSProto::ResourceRecord ptrRR;
    ptrRR.name = decoratedType;
    ptrRR.rtype = DNSProto::RRTYPE_PTR;
    ptrRR.ttl = 120;
    ptrRR.rdata = instance;
    impl->ProcessAnswerRecordInternal(false, ptrRR, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    ASSERT_FALSE(impl->browserMap_[decoratedType].empty());
    EXPECT_EQ(impl->browserMap_[decoratedType][0].serviceName, "splitSvc");
    EXPECT_EQ(impl->browserMap_[decoratedType][0].state, MDnsProtocolImpl::State::ADD);

    impl->cacheMap_.clear();
    impl->browserMap_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, PendingResolveEvictionNotifiesErrorTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
    impl->taskQueue_.clear();
    impl->criticalTaskQueue_.clear();
    impl->pendingResolveCallbacks_.clear();
    sptr<MDnsErrorResolveCallback> cb = new (std::nothrow) MDnsErrorResolveCallback();
    ASSERT_NE(cb, nullptr);
    std::string instance = impl->Decorated("pendingSvc._pending._tcp");
    (void)impl->ResolveInstanceFromNet(instance, cb);
    EXPECT_EQ(impl->cacheMap_.count(instance), 1u);
    impl->EraseCacheEntryLocked(instance);
    EXPECT_EQ(impl->cacheMap_.count(instance), 0u);
    impl->RunTaskQueue(impl->criticalTaskQueue_);
    EXPECT_EQ(cb->count, 1);
    EXPECT_EQ(cb->code, NET_MDNS_ERR_TIMEOUT);
}

class MDnsOrderEventCallback : public DiscoveryCallbackStub
{
public:
    struct RecEvent
    {
        bool lost;
        std::string name;
        int32_t port;
    };
    int32_t HandleStartDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleStopDiscover(const MDnsServiceInfo &info, int32_t retCode) override
    {
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceFound(const MDnsServiceInfo &info, int32_t retCode) override
    {
        events.push_back(RecEvent{false, info.name, info.port});
        if (!triggered && info.name == "orderA")
        {
            triggered = true;
            for (int i = 0; i < 255; ++i)
            {
                MDnsServiceInfo filler = info;
                filler.name = "fill" + std::to_string(i);
                dispatcher->HandleServiceFound(filler, NETMANAGER_EXT_SUCCESS);
            }
            MDnsServiceInfo aOld = info;
            aOld.port = 2;
            dispatcher->HandleServiceFound(aOld, NETMANAGER_EXT_SUCCESS);
            MDnsServiceInfo lostInfo = info;
            lostInfo.port = 2;
            dispatcher->HandleServiceLost(lostInfo, NETMANAGER_EXT_SUCCESS);
            MDnsServiceInfo aNew = info;
            aNew.port = 3;
            dispatcher->HandleServiceFound(aNew, NETMANAGER_EXT_SUCCESS);
        }
        return NETMANAGER_EXT_SUCCESS;
    }
    int32_t HandleServiceLost(const MDnsServiceInfo &info, int32_t retCode) override
    {
        events.push_back(RecEvent{true, info.name, info.port});
        return NETMANAGER_EXT_SUCCESS;
    }
    sptr<IDiscoveryCallback> dispatcher;
    bool triggered = false;
    std::vector<RecEvent> events;
};

HWTEST_F(MDnsClientTest, DiscoveryEventQueuePreserveFoundLostOrderTest, TestSize.Level1)
{
    sptr<MockMdnsServiceProxy> mock = sptr<MockMdnsServiceProxy>::MakeSptr();
    ASSERT_NE(mock, nullptr);
    MDnsClient client;
    client.mdnsService_ = sptr<IMdnsService>(mock);
    std::string serviceType = "_queueorder._tcp";
    sptr<MDnsOrderEventCallback> cb = new (std::nothrow) MDnsOrderEventCallback();
    ASSERT_NE(cb, nullptr);
    ASSERT_EQ(client.StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    cb->dispatcher = mock->GetStartedCallback();
    ASSERT_NE(cb->dispatcher, nullptr);
    MDnsServiceInfo info;
    info.name = "orderA";
    info.type = serviceType;
    info.port = 1;
    ASSERT_EQ(cb->dispatcher->HandleServiceFound(info, NETMANAGER_EXT_SUCCESS), NETMANAGER_EXT_SUCCESS);
    bool foundNewAfterLost = false;
    bool sawLost = false;
    for (const auto &event : cb->events)
    {
        if (event.name != "orderA")
        {
            continue;
        }
        if (event.lost)
        {
            sawLost = true;
        }
        else if (sawLost && event.port == 3)
        {
            foundNewAfterLost = true;
        }
    }
    EXPECT_TRUE(foundNewAfterLost);
    EXPECT_EQ(client.StopDiscoverService(cb), NETMANAGER_EXT_SUCCESS);
}

HWTEST_F(MDnsServiceTest, ManagerDiscoveryListenerFailureRollbackTest, TestSize.Level1)
{
    auto &manager = MDnsManager::GetInstance();
    auto &listener = manager.impl_->listener_;
    int saved0 = listener.ctrlPair_[0];
    int saved1 = listener.ctrlPair_[1];
    sptr<IDiscoveryCallback> cb = new (std::nothrow) MDnsCountingDiscoveryCallback();
    ASSERT_NE(cb, nullptr);
    const std::string serviceType = "_listenerfail._tcp";
    int32_t ret = NETMANAGER_EXT_SUCCESS;
    {
        listener.ctrlPair_[0] = -1;
        listener.ctrlPair_[1] = -1;
        ret = manager.StartDiscoverService(serviceType, cb);
        listener.ctrlPair_[0] = saved0;
        listener.ctrlPair_[1] = saved1;
    }
    EXPECT_EQ(ret, NET_MDNS_ERR_SEND);
    EXPECT_EQ(manager.discoveryMap_.count(cb), 0u);
    EXPECT_FALSE(manager.IsAvailableCallback(cb));
    EXPECT_EQ(manager.StartDiscoverService(serviceType, cb), NETMANAGER_EXT_SUCCESS);
    EXPECT_EQ(manager.discoveryMap_.count(cb), 1u);
    std::vector<MDnsServiceInfo> lostInfos;
    EXPECT_EQ(manager.StopDiscoverServiceAtomic(cb, lostInfos), NETMANAGER_SUCCESS);
    EXPECT_EQ(manager.discoveryMap_.count(cb), 0u);
}

HWTEST_F(MDnsProtocolImplTest, ResolveSuccessEvictionNoDoubleCallbackTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->cacheMap_.clear();
    impl->criticalTaskQueue_.clear();
    impl->taskQueue_.clear();
    impl->pendingResolveCallbacks_.clear();
    std::string host = impl->Decorated("resolveHost");
    std::string instance = impl->Decorated("resolveSvc._resolve._tcp");
    MDnsProtocolImpl::Result instanceEntry;
    instanceEntry.serviceName = "resolveSvc";
    instanceEntry.serviceType = "_resolve._tcp";
    instanceEntry.domain = host;
    instanceEntry.port = 4242;
    instanceEntry.state = MDnsProtocolImpl::State::LIVE;
    instanceEntry.ttl = 120;
    instanceEntry.refrehTime = MilliSecondsSinceEpochTest();
    MDnsProtocolImpl::Result hostEntry;
    hostEntry.domain = host;
    hostEntry.addr = "10.9.8.7";
    hostEntry.state = MDnsProtocolImpl::State::LIVE;
    hostEntry.ttl = 120;
    hostEntry.refrehTime = MilliSecondsSinceEpochTest();
    impl->cacheMap_[instance] = instanceEntry;
    impl->cacheMap_[host] = hostEntry;
    sptr<MDnsErrorResolveCallback> cb = new (std::nothrow) MDnsErrorResolveCallback();
    ASSERT_NE(cb, nullptr);
    impl->AddPendingResolveCallbackLocked(instance, cb);
    ASSERT_TRUE(impl->ResolveInstanceFromCache(instance, cb));
    EXPECT_TRUE(impl->pendingResolveCallbacks_.empty());
    impl->EraseCacheEntryLocked(instance);
    impl->RunTaskQueue(impl->criticalTaskQueue_);
    EXPECT_EQ(cb->count, 1);
    ASSERT_EQ(cb->codes.size(), 1u);
    EXPECT_EQ(cb->codes[0], NETMANAGER_EXT_SUCCESS);
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, PendingHostAdmissionBoundsAndTypeIsolationTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->browserMap_.clear();
    impl->typeCallbacks_.clear();
    impl->cacheMap_.clear();
    impl->pendingHostRecords_.clear();
    std::string serviceType = "_pendhost._tcp";
    std::string decorated = impl->Decorated(serviceType);
    impl->browserMap_[decorated] = {};
    in_addr addr{};
    ASSERT_EQ(inet_pton(AF_INET, "10.20.30.40", &addr), 1);
    std::set<std::string> changed;
    std::set<std::string> emptyPtr;
    std::set<std::string> emptySrv;
    // Service-instance-looking names cannot be injected as A records.
    DNSProto::ResourceRecord instanceA;
    instanceA.name = impl->Decorated("svcA." + serviceType);
    instanceA.rtype = DNSProto::RRTYPE_A;
    instanceA.ttl = 120;
    instanceA.rdata = addr;
    impl->ProcessAnswerRecordInternal(false, instanceA, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_EQ(impl->pendingHostRecords_.count(instanceA.name), 0u);
    EXPECT_EQ(impl->cacheMap_.count(instanceA.name), 0u);
    for (size_t i = 0; i < 64; ++i)
    {
        DNSProto::ResourceRecord hostA;
        hostA.name = impl->Decorated("pending" + std::to_string(i));
        hostA.rtype = DNSProto::RRTYPE_A;
        hostA.ttl = 120;
        hostA.rdata = addr;
        impl->ProcessAnswerRecordInternal(false, hostA, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
        EXPECT_EQ(impl->pendingHostRecords_.count(hostA.name), 1u);
        EXPECT_EQ(impl->cacheMap_.count(hostA.name), 0u);
    }
    DNSProto::ResourceRecord overflowA;
    overflowA.name = impl->Decorated("pendingOverflow");
    overflowA.rtype = DNSProto::RRTYPE_A;
    overflowA.ttl = 120;
    overflowA.rdata = addr;
    impl->ProcessAnswerRecordInternal(false, overflowA, changed, MakeAnswerAdmission(emptyPtr, emptySrv));
    EXPECT_EQ(impl->pendingHostRecords_.count(overflowA.name), 0u);
    EXPECT_EQ(impl->cacheMap_.count(overflowA.name), 0u);
    impl->pendingHostRecords_.clear();
    impl->browserMap_.clear();
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
}

HWTEST_F(MDnsProtocolImplTest, RegisterInvalidArgumentBeforeListenerStartTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    if (impl->listener_.ctrlPair_[0] >= 0)
    {
        close(impl->listener_.ctrlPair_[0]);
    }
    if (impl->listener_.ctrlPair_[1] >= 0)
    {
        close(impl->listener_.ctrlPair_[1]);
    }
    impl->listener_.ctrlPair_[0] = -1;
    impl->listener_.ctrlPair_[1] = -1;
    MDnsProtocolImpl::Result info;
    info.serviceName = "";
    info.serviceType = "_bad._tcp";
    info.port = 1234;
    EXPECT_EQ(impl->Register(info), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}

HWTEST_F(MDnsProtocolImplTest, ResolveRefreshPreservesLastKnownFieldsTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    impl->Init();
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
    impl->pendingResolveCallbacks_.clear();
    std::string host = impl->Decorated("preserveHost");
    std::string instance = impl->Decorated("preserveSvc._preserve._tcp");
    MDnsProtocolImpl::Result instanceEntry;
    instanceEntry.serviceName = "preserveSvc";
    instanceEntry.serviceType = "_preserve._tcp";
    instanceEntry.domain = host;
    instanceEntry.port = 4321;
    instanceEntry.txt = TxtRecordEncoded{'k', 'v'};
    instanceEntry.state = MDnsProtocolImpl::State::LIVE;
    instanceEntry.ttl = 120;
    instanceEntry.refrehTime = MilliSecondsSinceEpochTest() - 3600000;
    MDnsProtocolImpl::Result hostEntry;
    hostEntry.domain = host;
    hostEntry.addr = "10.30.40.50";
    hostEntry.state = MDnsProtocolImpl::State::LIVE;
    hostEntry.ttl = 120;
    hostEntry.refrehTime = MilliSecondsSinceEpochTest() - 3600000;
    impl->cacheMap_[instance] = instanceEntry;
    impl->cacheMap_[host] = hostEntry;
    sptr<MDnsErrorResolveCallback> cb = new (std::nothrow) MDnsErrorResolveCallback();
    ASSERT_NE(cb, nullptr);
    (void)impl->ResolveInstanceFromNet(instance, cb);
    auto instanceIter = impl->cacheMap_.find(instance);
    ASSERT_NE(instanceIter, impl->cacheMap_.end());
    EXPECT_EQ(instanceIter->second.state, MDnsProtocolImpl::State::ADD);
    EXPECT_EQ(instanceIter->second.ttl, 0u);
    EXPECT_EQ(instanceIter->second.domain, host);
    EXPECT_EQ(instanceIter->second.port, 4321);
    EXPECT_EQ(instanceIter->second.txt, instanceEntry.txt);
    (void)impl->ResolveFromNet(host, cb);
    auto hostIter = impl->cacheMap_.find(host);
    ASSERT_NE(hostIter, impl->cacheMap_.end());
    EXPECT_EQ(hostIter->second.addr, "10.30.40.50");
    EXPECT_EQ(hostIter->second.domain, host);
    impl->cacheMap_.clear();
    impl->taskOnChange_.clear();
    impl->pendingResolveCallbacks_.clear();
    impl->taskQueue_.clear();
    impl->criticalTaskQueue_.clear();
}

HWTEST_F(MDnsProtocolImplTest, RegisterTxtPayloadBoundaryTest, TestSize.Level1)
{
    auto impl = std::make_shared<MDnsProtocolImpl>();
    MDnsProtocolImpl::Result info;
    info.serviceName = "boundarySvc";
    info.serviceType = "_boundary._tcp";
    info.port = 12345;
    info.txt = TxtRecordEncoded(8900, 'x');
    EXPECT_EQ(impl->Register(info), NET_MDNS_ERR_ILLEGAL_ARGUMENT);
}
} // namespace NetManagerStandard
} // namespace OHOS