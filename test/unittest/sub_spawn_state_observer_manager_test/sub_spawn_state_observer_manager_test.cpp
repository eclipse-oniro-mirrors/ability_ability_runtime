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

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "appexecfwk_errors.h"
#include "ipc_types.h"
#include "iremote_object.h"
#include "message_parcel.h"
#include "sub_spawn_state_data.h"
#include "sub_spawn_state_observer_manager.h"
#include "sub_spawn_state_observer_proxy.h"
#include "sub_spawn_state_observer_stub.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

// Polling interval in milliseconds while waiting for asynchronously dispatched events.
constexpr int POLL_INTERVAL_MS = 10;

class SubSpawnStateObserverManagerTest : public ::testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown() {}
};

class MockSubSpawnObserver : public SubSpawnStateObserverStub {
public:
    MockSubSpawnObserver() = default;
    ~MockSubSpawnObserver() override = default;

    void OnSubSpawnProcessCreated(const SubSpawnStateData &data) override
    {
        lastData_ = data;
        createdCount_++;
    }

    void OnSubSpawnProcessDied(const SubSpawnStateData &data) override
    {
        lastData_ = data;
        diedCount_++;
    }

    // IPCObjectStub::AddDeathRecipient is hardcoded false; a local in-process mock
    // must accept it locally to pass registration (ERR_INVALID_OPERATION otherwise).
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    int GetCreatedCount() const { return createdCount_; }
    int GetDiedCount() const { return diedCount_; }
    const SubSpawnStateData &GetLastData() const { return lastData_; }

    bool WaitForCounts(int created, int died, std::chrono::milliseconds timeout)
    {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            if (createdCount_ == created && diedCount_ == died) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(POLL_INTERVAL_MS));
        }
        return createdCount_ == created && diedCount_ == died;
    }

private:
    std::atomic<int> createdCount_ = 0;
    std::atomic<int> diedCount_ = 0;
    SubSpawnStateData lastData_;
};

// Remote object mock recording death recipient operations and parsing the parcel
// written by the proxy, so register/death branches and proxy payloads can be
// asserted in-process without real IPC.
class MockRemoteObject : public IRemoteObject {
public:
    MockRemoteObject() : IRemoteObject(u"mock_sub_spawn_remote_object") {}

    ~MockRemoteObject() override = default;

    int32_t GetObjectRefCount() override
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        lastCode_ = code;
        data.RewindRead(0);
        data.ReadInterfaceToken();
        std::unique_ptr<SubSpawnStateData> payload(data.ReadParcelable<SubSpawnStateData>());
        payloadValid_ = (payload != nullptr);
        if (payload != nullptr) {
            lastPid_ = payload->pid;
            lastUid_ = payload->uid;
            lastBundleName_ = payload->bundleName;
        }
        return sendRequestResult_;
    }

    bool IsProxyObject() const override
    {
        return true;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        addDeathCount_++;
        deathRecipient_ = recipient;
        return addDeathResult_;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        removeDeathCount_++;
        return removeDeathResult_;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        return true;
    }

    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        return 0;
    }

    void SetAddDeathResult(bool result)
    {
        addDeathResult_ = result;
    }

    void SetRemoveDeathResult(bool result)
    {
        removeDeathResult_ = result;
    }

    void SetSendRequestResult(int result)
    {
        sendRequestResult_ = result;
    }

    int GetAddDeathCount() const { return addDeathCount_; }
    int GetRemoveDeathCount() const { return removeDeathCount_; }
    const sptr<DeathRecipient> &GetDeathRecipient() const { return deathRecipient_; }
    uint32_t GetLastCode() const { return lastCode_; }
    bool IsPayloadValid() const { return payloadValid_; }
    int32_t GetLastPid() const { return lastPid_; }
    int32_t GetLastUid() const { return lastUid_; }
    const std::string &GetLastBundleName() const { return lastBundleName_; }

private:
    int addDeathCount_ = 0;
    int removeDeathCount_ = 0;
    bool addDeathResult_ = true;
    bool removeDeathResult_ = true;
    int sendRequestResult_ = NO_ERROR;
    sptr<DeathRecipient> deathRecipient_;
    uint32_t lastCode_ = 0;
    bool payloadValid_ = false;
    int32_t lastPid_ = 0;
    int32_t lastUid_ = 0;
    std::string lastBundleName_;
};

// Observer mock implementing the interface directly so its AsObject can return a
// controlled remote object (or null) without a stub.
class FakeObserver : public ISubSpawnStateObserver {
public:
    explicit FakeObserver(const sptr<IRemoteObject> &object) : object_(object) {}

    ~FakeObserver() override = default;

    sptr<IRemoteObject> AsObject() override
    {
        return object_;
    }

    void OnSubSpawnProcessCreated(const SubSpawnStateData &data) override {}

    void OnSubSpawnProcessDied(const SubSpawnStateData &data) override {}

private:
    sptr<IRemoteObject> object_;
};

/**
 * @tc.name: RegisterSubSpawnStateObserver_001
 * @tc.desc: Register with null observer returns error
 */
HWTEST_F(SubSpawnStateObserverManagerTest, RegisterSubSpawnStateObserver_001, TestSize.Level1)
{
    sptr<ISubSpawnStateObserver> observer = nullptr;
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_INVALID_VALUE);
}

/**
 * @tc.name: RegisterSubSpawnStateObserver_002
 * @tc.desc: Register twice with same observer, second time returns error
 */
HWTEST_F(SubSpawnStateObserverManagerTest, RegisterSubSpawnStateObserver_002, TestSize.Level1)
{
    sptr<ISubSpawnStateObserver> observer = sptr<MockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_ALREADY_EXISTS);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
}

/**
 * @tc.name: RegisterSubSpawnStateObserver_003
 * @tc.desc: Register fails with ERR_OVERFLOW when the observer list is full
 */
HWTEST_F(SubSpawnStateObserverManagerTest, RegisterSubSpawnStateObserver_003, TestSize.Level1)
{
    std::vector<sptr<ISubSpawnStateObserver>> observers;
    for (size_t i = 0; i < MAX_SUB_SPAWN_OBSERVERS; ++i) {
        sptr<ISubSpawnStateObserver> observer = sptr<MockSubSpawnObserver>::MakeSptr();
        ASSERT_NE(observer, nullptr);
        ASSERT_EQ(
            DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
            ERR_OK);
        observers.emplace_back(observer);
    }
    sptr<ISubSpawnStateObserver> extra = sptr<MockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(extra, nullptr);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(extra),
        ERR_OVERFLOW);
    for (auto &item : observers) {
        DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(item);
    }
}

/**
 * @tc.name: UnregisterSubSpawnStateObserver_001
 * @tc.desc: Unregister with null observer or unknown observer returns error
 */
HWTEST_F(SubSpawnStateObserverManagerTest, UnregisterSubSpawnStateObserver_001, TestSize.Level1)
{
    sptr<ISubSpawnStateObserver> observer = nullptr;
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_INVALID_VALUE);
    sptr<ISubSpawnStateObserver> unknown = sptr<MockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(unknown, nullptr);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(unknown),
        ERR_NAME_NOT_FOUND);
}

/**
 * @tc.name: OnSubSpawnProcessCreated_001
 * @tc.desc: Created/Died events dispatch to registered observers with correct data
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnSubSpawnProcessCreated_001, TestSize.Level1)
{
    sptr<MockSubSpawnObserver> observer = sptr<MockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);

    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        1234, "com.test.app", 20000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        1234, "com.test.app", 20000);

    ASSERT_TRUE(observer->WaitForCounts(1, 1, std::chrono::seconds(2)));
    EXPECT_EQ(observer->GetCreatedCount(), 1);
    EXPECT_EQ(observer->GetDiedCount(), 1);
    EXPECT_EQ(observer->GetLastData().pid, 1234);
    EXPECT_EQ(observer->GetLastData().uid, 20000);
    EXPECT_EQ(observer->GetLastData().bundleName, "com.test.app");

    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        1235, "com.test.app", 20000);
    EXPECT_FALSE(observer->WaitForCounts(2, 1, std::chrono::milliseconds(200)));
    EXPECT_EQ(observer->GetCreatedCount(), 1);
}

/**
 * @tc.name: OnSubSpawnProcessCreated_002
 * @tc.desc: Events dispatched with no observer registered are skipped, not queued or leaked
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnSubSpawnProcessCreated_002, TestSize.Level1)
{
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        4321, "com.none.app", 30000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        4321, "com.none.app", 30000);
    // Let the serial queue drain the no-observer dispatches while the list is still empty.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    sptr<MockSubSpawnObserver> sentinel = sptr<MockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(sentinel, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(sentinel),
        ERR_OK);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        4322, "com.none.app", 30000);
    // The sentinel sees exactly the one event sent after its registration.
    ASSERT_TRUE(sentinel->WaitForCounts(1, 0, std::chrono::seconds(2)));
    EXPECT_EQ(sentinel->GetCreatedCount(), 1);
    EXPECT_EQ(sentinel->GetDiedCount(), 0);
    EXPECT_EQ(sentinel->GetLastData().pid, 4322);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(sentinel),
        ERR_OK);
}

/**
 * @tc.name: SubSpawnStateData_001
 * @tc.desc: SubSpawnStateData parcel round trip keeps all fields
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateData_001, TestSize.Level1)
{
    SubSpawnStateData in;
    in.pid = 5678;
    in.uid = 21000;
    in.bundleName = "com.parcel.app";

    Parcel parcel;
    ASSERT_TRUE(in.Marshalling(parcel));
    parcel.RewindRead(0);
    SubSpawnStateData *out = SubSpawnStateData::Unmarshalling(parcel);
    ASSERT_NE(out, nullptr);
    EXPECT_EQ(out->pid, in.pid);
    EXPECT_EQ(out->uid, in.uid);
    EXPECT_EQ(out->bundleName, in.bundleName);
    delete out;
}

/**
 * @tc.name: OnSubSpawnProcessCreated_003
 * @tc.desc: Created is always dispatched before Died on the serial task queue
 */
class OrderedMockSubSpawnObserver : public SubSpawnStateObserverStub {
public:
    OrderedMockSubSpawnObserver() = default;
    ~OrderedMockSubSpawnObserver() override = default;

    void OnSubSpawnProcessCreated(const SubSpawnStateData &data) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back("created");
    }

    void OnSubSpawnProcessDied(const SubSpawnStateData &data) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back("died");
    }

    // Same as MockSubSpawnObserver: accept death recipient locally so registration succeeds.
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool WaitForEventCount(int32_t count, std::chrono::milliseconds timeout)
    {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (static_cast<int32_t>(events_.size()) >= count) {
                    return true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(POLL_INTERVAL_MS));
        }
        return false;
    }

    std::vector<std::string> GetEvents()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::vector<std::string> events_;
};

HWTEST_F(SubSpawnStateObserverManagerTest, OnSubSpawnProcessCreated_003, TestSize.Level1)
{
    sptr<OrderedMockSubSpawnObserver> observer = sptr<OrderedMockSubSpawnObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);

    // Two lifecycles submitted back to back: the serial queue must deliver each
    // pid's Created strictly before its Died, in submission order.
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        2000, "com.order.app", 20000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        2000, "com.order.app", 20000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        2001, "com.order.app", 20000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        2001, "com.order.app", 20000);

    ASSERT_TRUE(observer->WaitForEventCount(4, std::chrono::seconds(2)));
    EXPECT_EQ(observer->GetEvents(), (std::vector<std::string> {"created", "died", "created", "died"}));

    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
}

/**
 * @tc.name: RegisterSubSpawnStateObserver_004
 * @tc.desc: Register/Unregister with an observer whose AsObject returns null fail with ERR_INVALID_VALUE
 */
HWTEST_F(SubSpawnStateObserverManagerTest, RegisterSubSpawnStateObserver_004, TestSize.Level1)
{
    sptr<FakeObserver> nullObjectObserver = sptr<FakeObserver>::MakeSptr(nullptr);
    ASSERT_NE(nullObjectObserver, nullptr);
    EXPECT_EQ(
        DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(
            nullObjectObserver),
        ERR_INVALID_VALUE);
    EXPECT_EQ(
        DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(
            nullObjectObserver),
        ERR_INVALID_VALUE);
}

/**
 * @tc.name: RegisterSubSpawnStateObserver_005
 * @tc.desc: Register fails with ERR_INVALID_OPERATION when AddDeathRecipient fails, and the observer is not kept
 */
HWTEST_F(SubSpawnStateObserverManagerTest, RegisterSubSpawnStateObserver_005, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    remoteObject->SetAddDeathResult(false);
    sptr<FakeObserver> observer = sptr<FakeObserver>::MakeSptr(remoteObject);
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_INVALID_OPERATION);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_NAME_NOT_FOUND);
}

/**
 * @tc.name: UnregisterSubSpawnStateObserver_002
 * @tc.desc: Unregister still returns ERR_OK when RemoveDeathRecipient fails (warning only path)
 */
HWTEST_F(SubSpawnStateObserverManagerTest, UnregisterSubSpawnStateObserver_002, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    sptr<FakeObserver> observer = sptr<FakeObserver>::MakeSptr(remoteObject);
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    remoteObject->SetRemoveDeathResult(false);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
    EXPECT_EQ(remoteObject->GetRemoveDeathCount(), 1);
}

/**
 * @tc.name: OnObserverDied_001
 * @tc.desc: A death notification automatically unregisters the observer
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnObserverDied_001, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    sptr<FakeObserver> observer = sptr<FakeObserver>::MakeSptr(remoteObject);
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    EXPECT_EQ(remoteObject->GetAddDeathCount(), 1);
    sptr<IRemoteObject::DeathRecipient> recipient = remoteObject->GetDeathRecipient();
    ASSERT_NE(recipient, nullptr);

    // Fire the death notification in-process; the manager must remove the observer itself.
    recipient->OnRemoteDied(wptr<IRemoteObject>(remoteObject));
    EXPECT_EQ(remoteObject->GetRemoveDeathCount(), 1);
    // The auto-unregister is observable: registering again succeeds instead of ERR_ALREADY_EXISTS.
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
}

/**
 * @tc.name: OnObserverDied_002
 * @tc.desc: A death notification for a null remote object is ignored and keeps the observer registered
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnObserverDied_002, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    sptr<FakeObserver> observer = sptr<FakeObserver>::MakeSptr(remoteObject);
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    sptr<IRemoteObject::DeathRecipient> recipient = remoteObject->GetDeathRecipient();
    ASSERT_NE(recipient, nullptr);

    recipient->OnRemoteDied(wptr<IRemoteObject>());
    EXPECT_EQ(remoteObject->GetRemoveDeathCount(), 0);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_ALREADY_EXISTS);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
}

/**
 * @tc.name: OnObserverDied_003
 * @tc.desc: A second death notification for an already removed observer only retries the removal
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnObserverDied_003, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    sptr<FakeObserver> observer = sptr<FakeObserver>::MakeSptr(remoteObject);
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    sptr<IRemoteObject::DeathRecipient> recipient = remoteObject->GetDeathRecipient();
    ASSERT_NE(recipient, nullptr);

    recipient->OnRemoteDied(wptr<IRemoteObject>(remoteObject));
    recipient->OnRemoteDied(wptr<IRemoteObject>(remoteObject));
    EXPECT_EQ(remoteObject->GetRemoveDeathCount(), 2);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(observer),
        ERR_OK);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(observer),
        ERR_OK);
}

/**
 * @tc.name: SubSpawnStateObserverRecipient_001
 * @tc.desc: OnRemoteDied invokes the handler; a null handler is skipped without crash
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverRecipient_001, TestSize.Level1)
{
    bool handlerCalled = false;
    sptr<SubSpawnStateObserverRecipient> recipient = sptr<SubSpawnStateObserverRecipient>::MakeSptr(
        [&handlerCalled](const wptr<IRemoteObject> &remote) { handlerCalled = true; });
    ASSERT_NE(recipient, nullptr);
    recipient->OnRemoteDied(wptr<IRemoteObject>());
    EXPECT_TRUE(handlerCalled);

    sptr<SubSpawnStateObserverRecipient> nullHandlerRecipient =
        sptr<SubSpawnStateObserverRecipient>::MakeSptr(nullptr);
    ASSERT_NE(nullHandlerRecipient, nullptr);
    EXPECT_NO_THROW(nullHandlerRecipient->OnRemoteDied(wptr<IRemoteObject>()));
}

/**
 * @tc.name: SubSpawnStateData_002
 * @tc.desc: ReadFromParcel fails on truncated parcels at each field; Unmarshalling then returns null
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateData_002, TestSize.Level1)
{
    Parcel emptyParcel;
    SubSpawnStateData readPid;
    EXPECT_FALSE(readPid.ReadFromParcel(emptyParcel));

    Parcel pidOnly;
    ASSERT_TRUE(pidOnly.WriteInt32(1111));
    SubSpawnStateData readUid;
    EXPECT_FALSE(readUid.ReadFromParcel(pidOnly));

    Parcel noBundleName;
    ASSERT_TRUE(noBundleName.WriteInt32(1111));
    ASSERT_TRUE(noBundleName.WriteInt32(2222));
    SubSpawnStateData readBundleName;
    EXPECT_FALSE(readBundleName.ReadFromParcel(noBundleName));

    Parcel truncated;
    ASSERT_TRUE(truncated.WriteInt32(1));
    ASSERT_TRUE(truncated.WriteInt32(3333));
    EXPECT_EQ(SubSpawnStateData::Unmarshalling(truncated), nullptr);
}

/**
 * @tc.name: SubSpawnStateObserverStub_001
 * @tc.desc: OnRemoteRequest with a wrong interface token returns ERR_INVALID_STATE
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverStub_001, TestSize.Level1)
{
    MockSubSpawnObserver observer;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    ASSERT_TRUE(data.WriteInterfaceToken(u"ohos.appexecfwk.IWrongObserver"));
    EXPECT_EQ(observer.OnRemoteRequest(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_CREATED, data, reply, option),
        ERR_INVALID_STATE);
    EXPECT_EQ(observer.GetCreatedCount(), 0);
}

/**
 * @tc.name: SubSpawnStateObserverStub_002
 * @tc.desc: OnRemoteRequest returns ERR_APPEXECFWK_PARCEL_ERROR for a null or truncated payload
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverStub_002, TestSize.Level1)
{
    MockSubSpawnObserver observer;
    MessageParcel reply;
    MessageOption option;

    // Null parcelable marker: ReadParcelable returns null.
    MessageParcel nullPayload;
    ASSERT_TRUE(nullPayload.WriteInterfaceToken(SubSpawnStateObserverStub::GetDescriptor()));
    ASSERT_TRUE(nullPayload.WriteInt32(0));
    EXPECT_EQ(observer.OnRemoteRequest(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_CREATED, nullPayload, reply,
        option), ERR_APPEXECFWK_PARCEL_ERROR);
    EXPECT_EQ(observer.GetCreatedCount(), 0);

    // Non-null marker but only pid present: ReadFromParcel fails and Unmarshalling returns null.
    MessageParcel truncatedPayload;
    ASSERT_TRUE(truncatedPayload.WriteInterfaceToken(SubSpawnStateObserverStub::GetDescriptor()));
    ASSERT_TRUE(truncatedPayload.WriteInt32(1));
    ASSERT_TRUE(truncatedPayload.WriteInt32(4444));
    EXPECT_EQ(observer.OnRemoteRequest(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_DIED, truncatedPayload, reply,
        option), ERR_APPEXECFWK_PARCEL_ERROR);
    EXPECT_EQ(observer.GetDiedCount(), 0);
}

/**
 * @tc.name: SubSpawnStateObserverStub_003
 * @tc.desc: OnRemoteRequest dispatches created/died payloads to the observer with correct fields
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverStub_003, TestSize.Level1)
{
    MockSubSpawnObserver observer;
    MessageParcel reply;
    MessageOption option;

    SubSpawnStateData created;
    created.pid = 1111;
    created.uid = 21000;
    created.bundleName = "com.stub.app";
    MessageParcel createdData;
    ASSERT_TRUE(createdData.WriteInterfaceToken(SubSpawnStateObserverStub::GetDescriptor()));
    ASSERT_TRUE(createdData.WriteParcelable(&created));
    EXPECT_EQ(observer.OnRemoteRequest(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_CREATED, createdData, reply,
        option), NO_ERROR);
    EXPECT_EQ(observer.GetCreatedCount(), 1);
    EXPECT_EQ(observer.GetLastData().pid, created.pid);
    EXPECT_EQ(observer.GetLastData().uid, created.uid);
    EXPECT_EQ(observer.GetLastData().bundleName, created.bundleName);

    SubSpawnStateData died;
    died.pid = 2222;
    died.uid = 21000;
    died.bundleName = "com.stub.app";
    MessageParcel diedData;
    ASSERT_TRUE(diedData.WriteInterfaceToken(SubSpawnStateObserverStub::GetDescriptor()));
    ASSERT_TRUE(diedData.WriteParcelable(&died));
    EXPECT_EQ(observer.OnRemoteRequest(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_DIED, diedData, reply, option),
        NO_ERROR);
    EXPECT_EQ(observer.GetDiedCount(), 1);
    EXPECT_EQ(observer.GetLastData().pid, died.pid);
}

/**
 * @tc.name: SubSpawnStateObserverStub_004
 * @tc.desc: OnRemoteRequest with an unknown code falls back to IPCObjectStub and returns the unknown error
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverStub_004, TestSize.Level1)
{
    MockSubSpawnObserver observer;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    ASSERT_TRUE(data.WriteInterfaceToken(SubSpawnStateObserverStub::GetDescriptor()));
    EXPECT_EQ(observer.OnRemoteRequest(999, data, reply, option), IPC_STUB_UNKNOW_TRANS_ERR);
    EXPECT_EQ(observer.GetCreatedCount(), 0);
    EXPECT_EQ(observer.GetDiedCount(), 0);
}

/**
 * @tc.name: SubSpawnStateObserverProxy_001
 * @tc.desc: Proxy calls with a null remote object complete without crash
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverProxy_001, TestSize.Level1)
{
    SubSpawnStateObserverProxy nullRemoteProxy(nullptr);
    SubSpawnStateData data;
    data.pid = 5555;
    data.uid = 23000;
    data.bundleName = "com.proxy.app";
    EXPECT_NO_THROW(nullRemoteProxy.OnSubSpawnProcessCreated(data));
    EXPECT_NO_THROW(nullRemoteProxy.OnSubSpawnProcessDied(data));
}

/**
 * @tc.name: SubSpawnStateObserverProxy_002
 * @tc.desc: Proxy OnSubSpawnProcessCreated sends the created code with the payload intact
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverProxy_002, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    SubSpawnStateObserverProxy proxy(remoteObject);
    SubSpawnStateData data;
    data.pid = 3333;
    data.uid = 22000;
    data.bundleName = "com.proxy.app";
    proxy.OnSubSpawnProcessCreated(data);
    EXPECT_EQ(remoteObject->GetLastCode(), static_cast<uint32_t>(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_CREATED));
    EXPECT_TRUE(remoteObject->IsPayloadValid());
    EXPECT_EQ(remoteObject->GetLastPid(), data.pid);
    EXPECT_EQ(remoteObject->GetLastUid(), data.uid);
    EXPECT_EQ(remoteObject->GetLastBundleName(), data.bundleName);
}

/**
 * @tc.name: SubSpawnStateObserverProxy_003
 * @tc.desc: Proxy OnSubSpawnProcessDied sends the died code with the payload intact
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverProxy_003, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    SubSpawnStateObserverProxy proxy(remoteObject);
    SubSpawnStateData data;
    data.pid = 6666;
    data.uid = 24000;
    data.bundleName = "com.proxy.died";
    proxy.OnSubSpawnProcessDied(data);
    EXPECT_EQ(remoteObject->GetLastCode(), static_cast<uint32_t>(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_DIED));
    EXPECT_TRUE(remoteObject->IsPayloadValid());
    EXPECT_EQ(remoteObject->GetLastPid(), data.pid);
    EXPECT_EQ(remoteObject->GetLastUid(), data.uid);
    EXPECT_EQ(remoteObject->GetLastBundleName(), data.bundleName);
}

/**
 * @tc.name: SubSpawnStateObserverProxy_004
 * @tc.desc: Proxy completes when SendRequest fails with different error codes
 */
HWTEST_F(SubSpawnStateObserverManagerTest, SubSpawnStateObserverProxy_004, TestSize.Level1)
{
    sptr<MockRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    ASSERT_NE(remoteObject, nullptr);
    SubSpawnStateObserverProxy proxy(remoteObject);
    SubSpawnStateData data;
    data.pid = 7777;
    data.uid = 25000;
    data.bundleName = "com.proxy.err";

    // Generic failure is logged by the proxy.
    remoteObject->SetSendRequestResult(ERR_TRANSACTION_FAILED);
    EXPECT_NO_THROW(proxy.OnSubSpawnProcessCreated(data));
    // Any nonzero return is handled identically by the proxy (warn only, no throw).
    remoteObject->SetSendRequestResult(32);
    EXPECT_NO_THROW(proxy.OnSubSpawnProcessDied(data));
    EXPECT_EQ(remoteObject->GetLastCode(), static_cast<uint32_t>(ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_DIED));
}
