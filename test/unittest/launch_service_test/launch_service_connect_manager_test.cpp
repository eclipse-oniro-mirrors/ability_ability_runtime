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
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "ability_manager_errors.h"
#include "errors.h"
#include "ipc_object_stub.h"
#include "ipc_types.h"
#include "launch_service_connection.h"
#include "message_parcel.h"
#include "task_handler_wrap.h"

#define private public
#include "launch_service_connect_manager.h"
#include "launch_service_connection_observer_manager.h"
#undef private
#include "launch_service_connection_observer.h"
#include "launch_service_connection_data.h"

using namespace testing::ext;

namespace OHOS {
namespace {
constexpr int WAIT_TIMEOUT_MS = 3000;

// Timeout-aware synchronization helper so a missing async IPC fails instead of hanging.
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

// Daemon-side scheduler remote. ILaunchServiceScheduler local implementation: the manager's
// iface_cast resolves local stubs directly (descriptor match + AsInterface), so notifications
// arrive as synchronous typed calls instead of proxy IPC round-trips.
class SchedulerRemoteMock : public IRemoteStub<AbilityRuntime::ILaunchServiceScheduler> {
public:
    SchedulerRemoteMock() = default;
    ~SchedulerRemoteMock() override = default;
    void OnClientConnect() override
    {
        ++onClientConnectCalls;
        signal_.Notify();
    }
    void OnClientDisconnect() override
    {
        ++onClientDisconnectCalls;
        signal_.Notify();
    }

    Signal signal_;
    std::atomic<int> onClientConnectCalls{ 0 };
    std::atomic<int> onClientDisconnectCalls{ 0 };
};

// Client callback remote. ILaunchServiceConnection local implementation, same rationale:
// notifications from the manager arrive as synchronous typed calls.
class ConnectionCallbackRemoteMock : public IRemoteStub<AbilityRuntime::ILaunchServiceConnection> {
public:
    ConnectionCallbackRemoteMock() = default;
    ~ConnectionCallbackRemoteMock() override = default;
    void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> remoteObject) override
    {
        bundleName = descriptor.bundleName;
        moduleName = descriptor.moduleName;
        serviceName = descriptor.serviceName;
        userId = descriptor.userId;
        appIndex = descriptor.appIndex;
        remote = remoteObject;
        ++onConnectCalls;
        signal_.Notify();
    }
    void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) override
    {
        ++onDisconnectCalls;
        signal_.Notify();
    }
    void OnFailed(int32_t code) override
    {
        failedCode = code;
        ++onFailedCalls;
        signal_.Notify();
    }

    Signal signal_;
    std::atomic<int> onConnectCalls{ 0 };
    std::atomic<int> onDisconnectCalls{ 0 };
    std::atomic<int> onFailedCalls{ 0 };
    int32_t failedCode = 0;
    int32_t userId = -1;
    int32_t appIndex = -1;
    std::string bundleName;
    std::string moduleName;
    std::string serviceName;
    sptr<IRemoteObject> remote;
};

// Local connection observer stub: the manager invokes typed calls directly in-process.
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

// Records timeout task submissions without scheduling them. The task map is only touched
// from the test thread because this handler never executes anything.
class RecordingTaskHandler : public AAFwk::TaskHandlerWrap {
public:
    RecordingTaskHandler() : TaskHandlerWrap("launch_service_recording") {}
    ~RecordingTaskHandler() override = default;

    int CountSubmitted(const std::string &name) const
    {
        int count = 0;
        for (const auto &submitted : submittedNames) {
            if (submitted == name) {
                ++count;
            }
        }
        return count;
    }
    bool HasTimedTask(const std::string &name) const
    {
        return tasks_.find(name) != tasks_.end();
    }
    std::vector<std::string> submittedNames;
    std::vector<int64_t> submittedDelays;

protected:
    std::shared_ptr<AAFwk::InnerTaskHandle> SubmitTaskInner(std::function<void()> &&,
        const AAFwk::TaskAttribute &taskAttr) override
    {
        submittedNames.push_back(taskAttr.taskName_);
        submittedDelays.push_back(taskAttr.delayMillis_);
        return nullptr;
    }
    bool CancelTaskInner(const std::shared_ptr<AAFwk::InnerTaskHandle> &) override
    {
        return true;
    }
    void WaitTaskInner(const std::shared_ptr<AAFwk::InnerTaskHandle> &) override {}
};

std::string MakeConnectTimeoutTaskName(const AppExecFwk::LaunchServiceKey &key)
{
    return "LaunchServiceConnectTimeout_" + key.bundleName + "_" + key.moduleName + "_" + key.serviceName + "_" +
        std::to_string(key.userId) + "_" + std::to_string(key.appIndex);
}

std::string MakePublishTimeoutTaskName(const AppExecFwk::LaunchServiceKey &key)
{
    return "LaunchServicePublishTimeout_" + key.bundleName + "_" + key.moduleName + "_" + key.serviceName + "_" +
        std::to_string(key.userId) + "_" + std::to_string(key.appIndex);
}
} // namespace

namespace AppExecFwk {
class LaunchServiceConnectManagerTest : public testing::Test {
public:
    void SetUp() override
    {
        auto &manager = LaunchServiceConnectManager::GetInstance();
        std::lock_guard<std::mutex> lock(manager.mutex_);
        manager.serviceRecords_.clear();
        manager.taskHandler_ = nullptr;
        key_ = { "com.example.daemon", "entry", "worker", 100, 0 };
        otherKey_ = { "com.example.daemon", "entry", "helper", 100, 0 };
    }
    void TearDown() override
    {
        auto &manager = LaunchServiceConnectManager::GetInstance();
        std::lock_guard<std::mutex> lock(manager.mutex_);
        manager.serviceRecords_.clear();
        manager.taskHandler_ = nullptr;
    }

    LaunchServiceConnectManager &manager_ = LaunchServiceConnectManager::GetInstance();
    LaunchServiceKey key_;
    LaunchServiceKey otherKey_;

    void ConnectDirect(const LaunchServiceKey &key, const sptr<IRemoteObject> &callback)
    {
        AbilityRuntime::LaunchServiceDescriptor descriptor;
        descriptor.bundleName = key.bundleName;
        descriptor.moduleName = key.moduleName;
        descriptor.serviceName = key.serviceName;
        descriptor.userId = key.userId;
        descriptor.appIndex = key.appIndex;
        LaunchServiceConnectionInfo info;
        EXPECT_EQ(manager_.Connect(key, descriptor, callback, info), ERR_OK);
    }
};

/**
 * @tc.name: ConnectManager_Connect_001
 * @tc.desc: A null callback is rejected without creating any record.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    LaunchServiceConnectionInfo info;
    EXPECT_EQ(manager_.Connect(key_, descriptor, nullptr, info), ERR_INVALID_VALUE);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_Connect_002
 * @tc.desc: A first connect without a scheduler parks the connection in CONNECTING and arms the publish timeout.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_002, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    ASSERT_EQ(manager_.serviceRecords_.size(), 1u);
    const auto &record = manager_.serviceRecords_.begin()->second;
    EXPECT_EQ(record.connections.size(), 1u);
    EXPECT_EQ(record.connections.front().callback.GetRefPtr(), callback.GetRefPtr());
    EXPECT_NE(record.connections.front().deathRecipient, nullptr);
    EXPECT_EQ(record.connections.front().state, LaunchServiceConnectState::CONNECTING);
    EXPECT_EQ(record.scheduler, nullptr);
    EXPECT_EQ(record.stub, nullptr);
    EXPECT_EQ(handler->CountSubmitted(MakePublishTimeoutTaskName(key_)), 1);
}

/**
 * @tc.name: ConnectManager_Connect_003
 * @tc.desc: Only the first waiting connection arms the publish timeout.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_003, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto first = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    auto second = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ConnectDirect(key_, first);
    ConnectDirect(key_, second);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).connections.size(), 2u);
    EXPECT_EQ(handler->CountSubmitted(MakePublishTimeoutTaskName(key_)), 1);
}

/**
 * @tc.name: ConnectManager_Connect_004
 * @tc.desc: A duplicate callback is ignored.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_004, TestSize.Level1)
{
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    LaunchServiceConnectionInfo info;
    EXPECT_EQ(manager_.Connect(key_, descriptor, callback, info), ERR_OK);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).connections.size(), 1u);
}

/**
 * @tc.name: ConnectManager_Connect_005
 * @tc.desc: With a scheduler present, the first connect triggers OnClientConnect and arms the connect timeout.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_005, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    EXPECT_EQ(scheduler->onClientConnectCalls.load(), 1);
    EXPECT_EQ(handler->CountSubmitted(MakeConnectTimeoutTaskName(key_)), 1);
    EXPECT_EQ(handler->CountSubmitted(MakePublishTimeoutTaskName(key_)), 0);
}

/**
 * @tc.name: ConnectManager_Connect_006
 * @tc.desc: While a connection is already connecting, further connects do not re-trigger OnClientConnect.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_006, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto first = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    auto second = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ConnectDirect(key_, first);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    ConnectDirect(key_, second);
    EXPECT_EQ(scheduler->onClientConnectCalls.load(), 1);
}

/**
 * @tc.name: ConnectManager_Connect_007
 * @tc.desc: A cached stub answers new connections immediately as CONNECTED.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_007, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(callback->onConnectCalls.load(), 1);
    EXPECT_EQ(callback->serviceName, key_.serviceName);
    EXPECT_EQ(callback->remote.GetRefPtr(), daemonStub.GetRefPtr());
    // A second connection against the cached stub is connected without new scheduler traffic.
    auto latecomer = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(latecomer, nullptr);
    ConnectDirect(key_, latecomer);
    ASSERT_TRUE(latecomer->signal_.WaitFor(1));
    EXPECT_EQ(latecomer->onConnectCalls.load(), 1);
    EXPECT_EQ(latecomer->remote.GetRefPtr(), daemonStub.GetRefPtr());
    EXPECT_EQ(scheduler->onClientConnectCalls.load(), 1);
}

/**
 * @tc.name: ConnectManager_Connect_NoTaskHandler_001
 * @tc.desc: Missing task handler does not arm timeouts and does not crash.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Connect_NoTaskHandler_001, TestSize.Level1)
{
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).connections.size(), 1u);
}

/**
 * @tc.name: ConnectManager_OnServicePublished_001
 * @tc.desc: A null scheduler is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnServicePublished_001, TestSize.Level1)
{
    EXPECT_EQ(manager_.OnServicePublished(key_, nullptr), ERR_INVALID_VALUE);
}

/**
 * @tc.name: ConnectManager_OnServicePublished_002
 * @tc.desc: Publishing twice for the same service is rejected with ALREADY_REGISTERED.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnServicePublished_002, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    EXPECT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto second = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(manager_.OnServicePublished(key_, second), AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).scheduler.GetRefPtr(), scheduler.GetRefPtr());
}

/**
 * @tc.name: ConnectManager_OnServicePublished_003
 * @tc.desc: Publishing while connections wait triggers OnClientConnect and cancels the publish timeout.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnServicePublished_003, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    EXPECT_TRUE(handler->HasTimedTask(MakePublishTimeoutTaskName(key_)));
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    EXPECT_EQ(scheduler->onClientConnectCalls.load(), 1);
    EXPECT_FALSE(handler->HasTimedTask(MakePublishTimeoutTaskName(key_)));
    EXPECT_EQ(handler->CountSubmitted(MakeConnectTimeoutTaskName(key_)), 1);
}

/**
 * @tc.name: ConnectManager_OnServicePublished_004
 * @tc.desc: Publishing without waiting connections does not disturb the daemon.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnServicePublished_004, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    EXPECT_EQ(scheduler->onClientConnectCalls.load(), 0);
    EXPECT_EQ(handler->CountSubmitted(MakeConnectTimeoutTaskName(key_)), 0);
}

/**
 * @tc.name: ConnectManager_OnStubReady_001
 * @tc.desc: An unknown service reports NOT_RUNNING.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnStubReady_001, TestSize.Level1)
{
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    EXPECT_EQ(manager_.OnStubReady(otherKey_, daemonStub), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
}

/**
 * @tc.name: ConnectManager_OnStubReady_002
 * @tc.desc: A null stub fails all waiting connections with NOT_FOUND and closes the daemon round.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnStubReady_002, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    EXPECT_EQ(manager_.OnStubReady(key_, nullptr), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(callback->onFailedCalls.load(), 1);
    EXPECT_EQ(callback->failedCode, AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.at(key_).connections.empty());
}

/**
 * @tc.name: ConnectManager_OnStubReady_003
 * @tc.desc: A valid stub connects every waiting connection exactly once.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnStubReady_003, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto first = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    auto second = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ConnectDirect(key_, first);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    ConnectDirect(key_, second);
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(first->signal_.WaitFor(1));
    ASSERT_TRUE(second->signal_.WaitFor(1));
    EXPECT_EQ(first->onConnectCalls.load(), 1);
    EXPECT_EQ(second->onConnectCalls.load(), 1);
    EXPECT_EQ(first->remote.GetRefPtr(), daemonStub.GetRefPtr());
    EXPECT_EQ(second->remote.GetRefPtr(), daemonStub.GetRefPtr());
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    const auto &record = manager_.serviceRecords_.at(key_);
    EXPECT_EQ(record.stub.GetRefPtr(), daemonStub.GetRefPtr());
    EXPECT_EQ(record.connections.size(), 2u);
    for (const auto &conn : record.connections) {
        EXPECT_EQ(conn.state, LaunchServiceConnectState::CONNECTED);
    }
    EXPECT_FALSE(handler->HasTimedTask(MakeConnectTimeoutTaskName(key_)));
}

/**
 * @tc.name: ConnectManager_OnStubReady_004
 * @tc.desc: A second stub is ignored while the service stub is already cached.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnStubReady_004, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> firstStub = sptr<IPCObjectStub>::MakeSptr();
    sptr<IPCObjectStub> secondStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(firstStub, nullptr);
    ASSERT_NE(secondStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, firstStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(manager_.OnStubReady(key_, secondStub), ERR_OK);
    EXPECT_EQ(callback->onConnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).stub.GetRefPtr(), firstStub.GetRefPtr());
}

/**
 * @tc.name: ConnectManager_OnStubReady_Late_001
 * @tc.desc: A stub arriving after the waiting connections are gone is discarded.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnStubReady_Late_001, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    // No waiting connections: the stub round is over, the late stub must not be cached.
    EXPECT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).stub, nullptr);
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 0);
}

/**
 * @tc.name: ConnectManager_Disconnect_001
 * @tc.desc: A null callback is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_001, TestSize.Level1)
{
    EXPECT_EQ(manager_.Disconnect(nullptr), ERR_INVALID_VALUE);
}

/**
 * @tc.name: ConnectManager_Disconnect_002
 * @tc.desc: Disconnecting an unknown callback reports CONNECTION_NOT_EXIST without side effects.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_002, TestSize.Level1)
{
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_.Disconnect(callback), AAFwk::CONNECTION_NOT_EXIST);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_Disconnect_003
 * @tc.desc: The last disconnect notifies the client and closes the daemon round.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_003, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(manager_.Disconnect(callback), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(2));
    EXPECT_EQ(callback->onDisconnectCalls.load(), 1);
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    // The scheduler is kept for the next round; the connection and the stub are gone.
    ASSERT_EQ(manager_.serviceRecords_.count(key_), 1u);
    const auto &record = manager_.serviceRecords_.at(key_);
    EXPECT_TRUE(record.connections.empty());
    EXPECT_EQ(record.stub, nullptr);
}

/**
 * @tc.name: ConnectManager_Disconnect_004
 * @tc.desc: Disconnecting one of several connections keeps the daemon round open.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_004, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto first = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    auto second = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ConnectDirect(key_, first);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    ConnectDirect(key_, second);
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(first->signal_.WaitFor(1));
    ASSERT_TRUE(second->signal_.WaitFor(1));
    EXPECT_EQ(manager_.Disconnect(first), ERR_OK);
    ASSERT_TRUE(first->signal_.WaitFor(2));
    EXPECT_EQ(first->onDisconnectCalls.load(), 1);
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 0);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.at(key_).connections.size(), 1u);
}

/**
 * @tc.name: ConnectManager_Disconnect_Connecting_001
 * @tc.desc: Disconnecting a waiting connection closes the round without a client notification.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_Connecting_001, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    EXPECT_EQ(manager_.Disconnect(callback), ERR_OK);
    EXPECT_EQ(callback->onDisconnectCalls.load(), 0);
    // The scheduler round is closed once the last connection is gone.
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    ASSERT_EQ(manager_.serviceRecords_.count(key_), 1u);
    EXPECT_TRUE(manager_.serviceRecords_.at(key_).connections.empty());
}

/**
 * @tc.name: ConnectManager_RemoveService_001
 * @tc.desc: Removing an unknown service is a no-op.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_RemoveService_001, TestSize.Level1)
{
    manager_.RemoveService(otherKey_);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_RemoveService_002
 * @tc.desc: Removing a service disconnects established connections and fails waiting ones.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_RemoveService_002, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(callback->onConnectCalls.load(), 1);

    auto otherScheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(otherScheduler, nullptr);
    ASSERT_EQ(manager_.OnServicePublished(otherKey_, otherScheduler), ERR_OK);
    auto waiting = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(waiting, nullptr);
    ConnectDirect(otherKey_, waiting);
    ASSERT_TRUE(otherScheduler->signal_.WaitFor(1));

    manager_.RemoveService(key_);
    ASSERT_TRUE(callback->signal_.WaitFor(2));
    EXPECT_EQ(callback->onDisconnectCalls.load(), 1);
    EXPECT_EQ(callback->onFailedCalls.load(), 0);
    // A stopped service does not notify its scheduler through the client-disconnect channel.
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 0);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_EQ(manager_.serviceRecords_.count(key_), 0u);
    }

    manager_.RemoveService(otherKey_);
    ASSERT_TRUE(waiting->signal_.WaitFor(1));
    EXPECT_EQ(waiting->onFailedCalls.load(), 1);
    EXPECT_EQ(waiting->onDisconnectCalls.load(), 0);
    EXPECT_EQ(waiting->failedCode, AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_EQ(manager_.serviceRecords_.count(otherKey_), 0u);
    }
}

/**
 * @tc.name: ConnectManager_HandleConnectTimeout_001
 * @tc.desc: A connect timeout fails all waiting connections with the connect timeout error.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_HandleConnectTimeout_001, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    manager_.HandleConnectTimeout(key_);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(callback->onFailedCalls.load(), 1);
    EXPECT_EQ(callback->failedCode, AAFwk::ERR_LAUNCH_SERVICE_CONNECT_TIMEOUT);
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    // The scheduler record is kept for the next round, but the failed connection is gone.
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    const auto &record = manager_.serviceRecords_.at(key_);
    EXPECT_TRUE(record.connections.empty());
    EXPECT_NE(record.scheduler, nullptr);
    EXPECT_EQ(record.stub, nullptr);
}

/**
 * @tc.name: ConnectManager_HandleConnectTimeout_002
 * @tc.desc: A connect timeout for an unknown service is a no-op.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_HandleConnectTimeout_002, TestSize.Level1)
{
    manager_.HandleConnectTimeout(otherKey_);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_HandlePublishTimeout_001
 * @tc.desc: A publish timeout fails waiting connections and removes a scheduler-less record.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_HandlePublishTimeout_001, TestSize.Level1)
{
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    manager_.HandlePublishTimeout(key_);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    EXPECT_EQ(callback->onFailedCalls.load(), 1);
    EXPECT_EQ(callback->failedCode, AAFwk::ERR_LAUNCH_SERVICE_PUBLISH_TIMEOUT);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_HandlePublishTimeout_002
 * @tc.desc: A publish timeout for an unknown service is a no-op.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_HandlePublishTimeout_002, TestSize.Level1)
{
    manager_.HandlePublishTimeout(otherKey_);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_OnCallbackDied_001
 * @tc.desc: Death notifications with a null callback or an unknown key are ignored.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnCallbackDied_001, TestSize.Level1)
{
    manager_.OnCallbackDied(key_, nullptr);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    manager_.OnCallbackDied(otherKey_, callback);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_OnCallbackDied_002
 * @tc.desc: A dead client removes its connection and closes the round without a client notification.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnCallbackDied_002, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    manager_.OnCallbackDied(key_, callback);
    // Death cleanup does not notify the dead client.
    EXPECT_EQ(callback->onDisconnectCalls.load(), 0);
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    ASSERT_EQ(manager_.serviceRecords_.count(key_), 1u);
    EXPECT_TRUE(manager_.serviceRecords_.at(key_).connections.empty());
}

/**
 * @tc.name: ConnectManager_DeathRecipient_001
 * @tc.desc: A death recipient with an unpromotable remote is ignored.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_DeathRecipient_001, TestSize.Level1)
{
    LaunchServiceCallbackDeathRecipient recipient(key_, nullptr);
    wptr<IRemoteObject> dangling;
    recipient.OnRemoteDied(dangling);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectManager_DeathRecipient_002
 * @tc.desc: A death recipient forwards a live remote to the manager.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_DeathRecipient_002, TestSize.Level1)
{
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IRemoteObject> callbackObject = callback;
    LaunchServiceCallbackDeathRecipient recipient(key_, callbackObject);
    wptr<IRemoteObject> remote(callbackObject);
    recipient.OnRemoteDied(remote);
    ASSERT_TRUE(scheduler->signal_.WaitFor(2));
    EXPECT_EQ(scheduler->onClientDisconnectCalls.load(), 1);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    ASSERT_EQ(manager_.serviceRecords_.count(key_), 1u);
    EXPECT_TRUE(manager_.serviceRecords_.at(key_).connections.empty());
}

/**
 * @tc.name: ConnectManager_SetTaskHandler_001
 * @tc.desc: SetTaskHandler stores the handler and missing handlers keep timeout arming silent.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_SetTaskHandler_001, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_EQ(manager_.taskHandler_, handler);
    }
    manager_.SetTaskHandler(nullptr);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    EXPECT_EQ(handler->submittedNames.size(), 0u);
}

/**
 * @tc.name: ConnectManager_TimeoutDelays_001
 * @tc.desc: Connect and publish timeouts are armed with the ten-second constant.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_TimeoutDelays_001, TestSize.Level1)
{
    auto handler = std::make_shared<RecordingTaskHandler>();
    ASSERT_NE(handler, nullptr);
    manager_.SetTaskHandler(handler);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    // The publish timeout (first waiter) and connect timeout (scheduler round) are both 10s.
    EXPECT_EQ(handler->CountSubmitted(MakePublishTimeoutTaskName(key_)), 1);
    EXPECT_EQ(handler->CountSubmitted(MakeConnectTimeoutTaskName(key_)), 1);
    for (size_t i = 0; i < handler->submittedNames.size(); ++i) {
        if (handler->submittedNames[i] == MakePublishTimeoutTaskName(key_) ||
            handler->submittedNames[i] == MakeConnectTimeoutTaskName(key_)) {
            EXPECT_EQ(handler->submittedDelays[i], 10000);
        }
    }
}

/**
 * @tc.name: LaunchServiceKey_001
 * @tc.desc: Keys compare by identity, order deterministically and hash consistently.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, LaunchServiceKey_001, TestSize.Level1)
{
    LaunchServiceKey base{ "com.example.daemon", "entry", "worker", 100, 0 };
    LaunchServiceKey same{ "com.example.daemon", "entry", "worker", 100, 0 };
    EXPECT_TRUE(base == same);
    EXPECT_FALSE(base < same);
    EXPECT_FALSE(same < base);
    LaunchServiceKey::Hash hash;
    EXPECT_EQ(hash(base), hash(same));

    LaunchServiceKey variants[] = {
        { "com.example.other", "entry", "worker", 100, 0 },
        { "com.example.daemon", "feature", "worker", 100, 0 },
        { "com.example.daemon", "entry", "helper", 100, 0 },
        { "com.example.daemon", "entry", "worker", 101, 0 },
        { "com.example.daemon", "entry", "worker", 100, 1 },
    };
    for (const auto &variant : variants) {
        EXPECT_FALSE(base == variant);
        EXPECT_TRUE(base < variant || variant < base);
    }
}

/**
 * @tc.name: ConnectManager_OnCallbackDied_003
 * @tc.desc: A dead caller notifies connection observers even without a client callback.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_OnCallbackDied_003, TestSize.Level1)
{
    auto &observerManager = LaunchServiceConnectionObserverManager::GetInstance();
    auto observer = sptr<ConnectionObserverRemoteMock>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(observerManager.RegisterObserver(observer, 2000100), ERR_OK);

    auto scheduler = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    ASSERT_EQ(manager_.OnServicePublished(key_, scheduler), ERR_OK);
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ConnectDirect(key_, callback);
    ASSERT_TRUE(scheduler->signal_.WaitFor(1));
    sptr<IPCObjectStub> daemonStub = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(daemonStub, nullptr);
    ASSERT_EQ(manager_.OnStubReady(key_, daemonStub), ERR_OK);
    ASSERT_TRUE(callback->signal_.WaitFor(1));
    // The observer sees the connection established.
    ASSERT_TRUE(observer->signal_.WaitFor(1));
    EXPECT_EQ(observer->onConnectedCalls.load(), 1);

    manager_.OnCallbackDied(key_, callback);
    // Death cleanup does not notify the dead client, but observers see the disconnect.
    EXPECT_EQ(callback->onDisconnectCalls.load(), 0);
    ASSERT_TRUE(observer->signal_.WaitFor(2));
    EXPECT_EQ(observer->onDisconnectedCalls.load(), 1);
    EXPECT_EQ(observer->lastDisconnected.serviceName, key_.serviceName);
    observerManager.UnregisterObserver(observer);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_EQ(manager_.serviceRecords_.count(key_), 1u);
    EXPECT_TRUE(manager_.serviceRecords_.at(key_).connections.empty());
}

/**
 * @tc.name: ConnectManager_Disconnect_Unknown_001
 * @tc.desc: Disconnecting an unknown callback reports CONNECTION_NOT_EXIST without notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectManagerTest, ConnectManager_Disconnect_Unknown_001, TestSize.Level1)
{
    auto callback = sptr<ConnectionCallbackRemoteMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_.Disconnect(callback), AAFwk::CONNECTION_NOT_EXIST);
    EXPECT_EQ(callback->onDisconnectCalls.load(), 0);
    EXPECT_EQ(callback->onFailedCalls.load(), 0);
    std::lock_guard<std::mutex> lock(manager_.mutex_);
    EXPECT_TRUE(manager_.serviceRecords_.empty());
}

} // namespace AppExecFwk
} // namespace OHOS
