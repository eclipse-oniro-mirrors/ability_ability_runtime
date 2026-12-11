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
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "appexecfwk_errors.h"
#include "sub_spawn_state_data.h"
#include "sub_spawn_state_observer_manager.h"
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
 * @tc.desc: Created/Died events with no observer do not crash
 */
HWTEST_F(SubSpawnStateObserverManagerTest, OnSubSpawnProcessCreated_002, TestSize.Level1)
{
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
        4321, "com.none.app", 30000);
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        4321, "com.none.app", 30000);
    SUCCEED();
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
