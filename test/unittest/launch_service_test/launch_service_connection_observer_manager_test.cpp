/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include "ability_manager_errors.h"
#include "errors.h"
#include "ipc_object_stub.h"
#define private public
#include "launch_service_connection_observer_manager.h"
#undef private
#include "launch_service_connection_observer.h"
#include "launch_service_connection_data.h"

using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int32_t WAIT_TIMEOUT_MS = 3000;

// Synchronization helper so a missing async dispatch fails instead of hanging.
class Signal {
public:
    void Notify()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++count_;
        cv_.notify_all();
    }
    bool WaitFor(int expected)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        return cv_.wait_for(lock, std::chrono::milliseconds(WAIT_TIMEOUT_MS),
            [this, expected]() { return count_ >= expected; });
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    int count_ = 0;
};

// Local observer stub: the manager keeps the sptr and invokes typed calls directly.
class ConnectionObserverRemoteMock : public IRemoteStub<AbilityRuntime::ILaunchServiceConnectionObserver> {
public:
    ConnectionObserverRemoteMock() = default;
    ~ConnectionObserverRemoteMock() override = default;
    void OnLaunchServiceConnected(const AbilityRuntime::LaunchServiceConnectionData &data) override
    {
        lastConnected = data;
        ++onConnectedCalls;
        signal_.Notify();
    }
    void OnLaunchServiceDisconnected(const AbilityRuntime::LaunchServiceConnectionData &data) override
    {
        lastDisconnected = data;
        ++onDisconnectedCalls;
        signal_.Notify();
    }

    Signal signal_;
    std::atomic<int> onConnectedCalls{ 0 };
    std::atomic<int> onDisconnectedCalls{ 0 };
    AbilityRuntime::LaunchServiceConnectionData lastConnected;
    AbilityRuntime::LaunchServiceConnectionData lastDisconnected;
};

AbilityRuntime::LaunchServiceConnectionData MakeData(int32_t pid, int32_t type)
{
    AbilityRuntime::LaunchServiceConnectionData data;
    data.serviceName = "svc";
    data.bundleName = "com.example.agent";
    data.moduleName = "entry";
    data.pid = pid;
    data.uid = 20000001;
    data.callerPid = 4321;
    data.callerUid = 2000100;
    data.type = static_cast<AbilityRuntime::LaunchServiceType>(type);
    return data;
}

class LaunchServiceConnectionObserverManagerTest : public testing::Test {
public:
    void SetUp() override {}
    void TearDown() override
    {
        auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
        std::lock_guard<std::mutex> lock(manager.mutex_);
        manager.observers_.clear();
    }
};

/**
 * @tc.name: RegisterObserver_001
 * @tc.desc: Null observers are rejected without touching the observer table.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RegisterObserver_001, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    EXPECT_EQ(manager.RegisterObserver(nullptr, 2000100), ERR_INVALID_VALUE);
    EXPECT_TRUE(manager.observers_.empty());
}

/**
 * @tc.name: RegisterObserver_002
 * @tc.desc: A valid observer registers successfully and receives both notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RegisterObserver_002, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    EXPECT_EQ(manager.observers_.size(), 1u);

    auto data = MakeData(100, 1);
    manager.NotifyConnectionConnected(data);
    ASSERT_TRUE(observer->signal_.WaitFor(1));
    EXPECT_EQ(observer->onConnectedCalls.load(), 1);
    EXPECT_EQ(observer->lastConnected.pid, 100);
    EXPECT_EQ(observer->lastConnected.callerUid, 2000100);
    EXPECT_EQ(observer->lastConnected.type, AbilityRuntime::LaunchServiceType::AGENT);
    EXPECT_EQ(observer->lastConnected.serviceName, "svc");

    auto data2 = MakeData(101, 0);
    manager.NotifyConnectionDisconnected(data2);
    ASSERT_TRUE(observer->signal_.WaitFor(2));
    EXPECT_EQ(observer->onDisconnectedCalls.load(), 1);
    EXPECT_EQ(observer->lastDisconnected.pid, 101);
    EXPECT_EQ(observer->lastDisconnected.type, AbilityRuntime::LaunchServiceType::DAEMON);
}

/**
 * @tc.name: RegisterObserver_003
 * @tc.desc: Registering the same observer twice with the same uid is idempotent.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RegisterObserver_003, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    EXPECT_EQ(manager.observers_.size(), 1u);
}

/**
 * @tc.name: RegisterObserver_004
 * @tc.desc: Registering the same observer with a different uid is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RegisterObserver_004, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000101), ERR_INVALID_VALUE);
    EXPECT_EQ(manager.observers_.size(), 1u);
}

/**
 * @tc.name: RegisterObserver_005
 * @tc.desc: Each caller uid can hold at most ten observers.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RegisterObserver_005, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    std::vector<sptr<ConnectionObserverRemoteMock>> observers;
    for (int i = 0; i < 10; ++i) {
        auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
        ASSERT_NE(observer, nullptr);
        EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
        observers.emplace_back(observer);
    }
    EXPECT_EQ(manager.observers_.size(), 10u);
    auto extra = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(extra, nullptr);
    EXPECT_EQ(manager.RegisterObserver(extra, 2000100), AAFwk::ERR_LAUNCH_SERVICE_OBSERVER_LIMIT);
    EXPECT_EQ(manager.observers_.size(), 10u);
    // Another uid is not affected by the limit.
    EXPECT_EQ(manager.RegisterObserver(extra, 2000101), ERR_OK);
}

/**
 * @tc.name: UnregisterObserver_001
 * @tc.desc: Null or unknown observers are rejected by unregister.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, UnregisterObserver_001, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    EXPECT_EQ(manager.UnregisterObserver(nullptr), ERR_INVALID_VALUE);
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.UnregisterObserver(observer), ERR_INVALID_VALUE);
}

/**
 * @tc.name: UnregisterObserver_002
 * @tc.desc: An unregistered observer no longer receives notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, UnregisterObserver_002, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    EXPECT_EQ(manager.UnregisterObserver(observer), ERR_OK);
    EXPECT_TRUE(manager.observers_.empty());

    manager.NotifyConnectionConnected(MakeData(100, 1));
    sleep(0);
    EXPECT_EQ(observer->onConnectedCalls.load(), 0);
}

/**
 * @tc.name: NotifyObservers_001
 * @tc.desc: Notifications fan out to all registered observers.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, NotifyObservers_001, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto first = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    auto second = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(manager.RegisterObserver(first, 2000100), ERR_OK);
    EXPECT_EQ(manager.RegisterObserver(second, 2000101), ERR_OK);

    manager.NotifyConnectionDisconnected(MakeData(200, 1));
    ASSERT_TRUE(first->signal_.WaitFor(1));
    ASSERT_TRUE(second->signal_.WaitFor(1));
    EXPECT_EQ(first->onDisconnectedCalls.load(), 1);
    EXPECT_EQ(second->onDisconnectedCalls.load(), 1);
    EXPECT_EQ(first->lastDisconnected.pid, 200);
}

/**
 * @tc.name: RemoveObserver_001
 * @tc.desc: Death-cleanup removes the observer by id and stops its notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionObserverManagerTest, RemoveObserver_001, TestSize.Level1)
{
    auto &manager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    EXPECT_EQ(manager.RegisterObserver(observer, 2000100), ERR_OK);
    ASSERT_EQ(manager.observers_.size(), 1u);
    int32_t id = manager.observers_.begin()->first;

    manager.RemoveObserver(id);
    EXPECT_TRUE(manager.observers_.empty());
    manager.NotifyConnectionConnected(MakeData(300, 1));
    EXPECT_EQ(observer->onConnectedCalls.load(), 0);
    // Removing an unknown id is a no-op.
    manager.RemoveObserver(id);
}
} // namespace
} // namespace AppExecFwk
} // namespace OHOS
