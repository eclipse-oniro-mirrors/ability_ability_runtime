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

#include "ability_manager_errors.h"
#include "app_mgr_interface.h"
#include "app_mgr_ipc_interface_code.h"
#include "app_mgr_proxy.h"
#include "app_service_manager.h"
#include "errors.h"
#include "ipc_object_stub.h"
#include "ipc_types.h"
#include "launch_service_connection.h"
#include "message_parcel.h"

#define private public
#include "launch_service_connection_manager.h"
#undef private

using namespace testing::ext;

namespace OHOS {
namespace {
constexpr int32_t TEST_USER_ID = 100;
constexpr int32_t TEST_APP_INDEX = 2;
constexpr int WAIT_TIMEOUT_MS = 3000;

// Timeout-aware synchronization helper so a missing dispatch fails instead of hanging.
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
    int Count() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return count_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    int count_ = 0;
};

// Shadow of the samgr chain for the AppMgrProxy used by DaemonServiceManagerClient.
sptr<IRemoteObject> g_testAppMgrRemote;
int g_appMgrConnectCalls = 0;
int g_appMgrDisconnectCalls = 0;
int g_appMgrConnectReply = ERR_OK;
int g_appMgrDisconnectReply = ERR_OK;

class AppMgrRemoteMock : public IPCObjectStub {
public:
    AppMgrRemoteMock() = default;
    ~AppMgrRemoteMock() override = default;
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &) override
    {
        EXPECT_EQ(data.ReadInterfaceToken(), AppExecFwk::IAppMgr::GetDescriptor());
        if (code == static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::CONNECT_LAUNCH_SERVICE)) {
            ++g_appMgrConnectCalls;
            EXPECT_EQ(data.ReadString(), "com.example.daemon");
            EXPECT_EQ(data.ReadString(), "entry");
            EXPECT_EQ(data.ReadString(), "worker");
            EXPECT_EQ(data.ReadInt32(), TEST_USER_ID);
            EXPECT_EQ(data.ReadInt32(), TEST_APP_INDEX);
            lastConnectRemote = data.ReadRemoteObject();
            EXPECT_TRUE(reply.WriteInt32(g_appMgrConnectReply));
            return ERR_OK;
        }
        if (code == static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::DISCONNECT_LAUNCH_SERVICE)) {
            ++g_appMgrDisconnectCalls;
            lastDisconnectRemote = data.ReadRemoteObject();
            EXPECT_TRUE(reply.WriteInt32(g_appMgrDisconnectReply));
            return ERR_OK;
        }
        ADD_FAILURE() << "unexpected appmgr code " << code;
        return ERR_INVALID_VALUE;
    }
    sptr<IRemoteObject> lastConnectRemote;
    sptr<IRemoteObject> lastDisconnectRemote;
};

// Remote that records what LaunchServiceSchedulerProxy sends (async IPC).
class SchedulerRemoteMock : public IPCObjectStub {
public:
    SchedulerRemoteMock() = default;
    ~SchedulerRemoteMock() override = default;
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &, MessageOption &) override
    {
        EXPECT_EQ(data.ReadInterfaceToken(), AbilityRuntime::ILaunchServiceScheduler::GetDescriptor());
        if (code == AbilityRuntime::ILaunchServiceScheduler::ON_CLIENT_CONNECT) {
            ++onClientConnectCalls;
        } else if (code == AbilityRuntime::ILaunchServiceScheduler::ON_CLIENT_DISCONNECT) {
            ++onClientDisconnectCalls;
        } else {
            ADD_FAILURE() << "unexpected scheduler code " << code;
        }
        signal_.Notify();
        return ERR_OK;
    }
    std::atomic<int> onClientConnectCalls{ 0 };
    std::atomic<int> onClientDisconnectCalls{ 0 };
    Signal signal_;
};

// Remote that records what LaunchServiceConnectionProxy sends (async IPC).
class ConnectionRemoteMock : public IPCObjectStub {
public:
    ConnectionRemoteMock() = default;
    ~ConnectionRemoteMock() override = default;
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &, MessageOption &) override
    {
        EXPECT_EQ(data.ReadInterfaceToken(), AbilityRuntime::ILaunchServiceConnection::GetDescriptor());
        if (code == AbilityRuntime::ILaunchServiceConnection::ON_CONNECT) {
            bundleName = data.ReadString();
            moduleName = data.ReadString();
            serviceName = data.ReadString();
            userId = data.ReadInt32();
            appIndex = data.ReadInt32();
            remote = data.ReadRemoteObject();
            ++onConnectCalls;
        } else if (code == AbilityRuntime::ILaunchServiceConnection::ON_DISCONNECT) {
            bundleName = data.ReadString();
            moduleName = data.ReadString();
            serviceName = data.ReadString();
            userId = data.ReadInt32();
            appIndex = data.ReadInt32();
            ++onDisconnectCalls;
        } else if (code == AbilityRuntime::ILaunchServiceConnection::ON_FAILED) {
            failedCode = data.ReadInt32();
            ++onFailedCalls;
        } else {
            ADD_FAILURE() << "unexpected connection code " << code;
        }
        signal_.Notify();
        return ERR_OK;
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

// In-process callback implementation: invoked directly by LaunchServiceConnection.
class TestConnectCallback : public AbilityRuntime::ILaunchServiceConnectCallback {
public:
    void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> remote) override
    {
        ++onConnectCalls;
        lastDescriptor = descriptor;
        lastRemote = remote;
    }
    void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) override
    {
        ++onDisconnectCalls;
        lastDescriptor = descriptor;
    }
    void OnFailed(int32_t code) override
    {
        ++onFailedCalls;
        lastFailedCode = code;
    }

    int onConnectCalls = 0;
    int onDisconnectCalls = 0;
    int onFailedCalls = 0;
    int32_t lastFailedCode = 0;
    AbilityRuntime::LaunchServiceDescriptor lastDescriptor;
    sptr<IRemoteObject> lastRemote;
};

AbilityRuntime::LaunchServiceDescriptor MakeAafwkDescriptor()
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.userId = TEST_USER_ID;
    descriptor.appIndex = TEST_APP_INDEX;
    return descriptor;
}
} // namespace

namespace AppExecFwk {
sptr<IRemoteObject> AppServiceManager::GetAppMgrService() const
{
    return g_testAppMgrRemote;
}
} // namespace AppExecFwk

namespace AbilityRuntime {
class LaunchServiceConnectionTest : public testing::Test {
public:
    void SetUp() override
    {
        g_appMgrConnectCalls = 0;
        g_appMgrDisconnectCalls = 0;
        g_appMgrConnectReply = ERR_OK;
        g_appMgrDisconnectReply = ERR_OK;
        remote_ = sptr<AppMgrRemoteMock>::MakeSptr();
        ASSERT_NE(remote_, nullptr);
        g_testAppMgrRemote = remote_;
        descriptor_.bundleName = "com.example.daemon";
        descriptor_.moduleName = "entry";
        descriptor_.serviceName = "worker";
        descriptor_.userId = TEST_USER_ID;
        descriptor_.appIndex = TEST_APP_INDEX;
    }
    void TearDown() override
    {
        auto &manager = LaunchServiceConnectionManager::GetInstance();
        std::lock_guard<std::mutex> lock(manager.mutex_);
        manager.serviceConnections_.clear();
        g_testAppMgrRemote = nullptr;
        remote_ = nullptr;
    }

    sptr<AppMgrRemoteMock> remote_;
    LaunchServiceDescriptor descriptor_;
    LaunchServiceConnectionManager &manager_ = LaunchServiceConnectionManager::GetInstance();
};

/**
 * @tc.name: ConnectionManager_Connect_001
 * @tc.desc: A null callback is rejected without any IPC.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Connect_001, TestSize.Level1)
{
    EXPECT_EQ(manager_.Connect(descriptor_, nullptr), ERR_INVALID_VALUE);
    EXPECT_EQ(g_appMgrConnectCalls, 0);
}

/**
 * @tc.name: ConnectionManager_Connect_002
 * @tc.desc: The first connect sends the IPC with the descriptor and the connection remote.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Connect_002, TestSize.Level1)
{
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_.Connect(descriptor_, callback), ERR_OK);
    EXPECT_EQ(g_appMgrConnectCalls, 1);
    ASSERT_NE(remote_->lastConnectRemote, nullptr);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_EQ(manager_.serviceConnections_.size(), 1u);
        auto it = manager_.serviceConnections_.begin();
        EXPECT_EQ(it->second->AsObject(), remote_->lastConnectRemote);
        EXPECT_TRUE(it->second->HasCallbacks());
    }
}

/**
 * @tc.name: ConnectionManager_Connect_003
 * @tc.desc: A failed IPC rolls the connection back so the next connect retries.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Connect_003, TestSize.Level1)
{
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    g_appMgrConnectReply = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_.Connect(descriptor_, callback), ERR_INVALID_VALUE);
    EXPECT_EQ(g_appMgrConnectCalls, 1);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_TRUE(manager_.serviceConnections_.empty());
    }
    g_appMgrConnectReply = ERR_OK;
    EXPECT_EQ(manager_.Connect(descriptor_, callback), ERR_OK);
    EXPECT_EQ(g_appMgrConnectCalls, 2);
}

/**
 * @tc.name: ConnectionManager_Connect_004
 * @tc.desc: Callbacks for the same service share one connection and one IPC.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Connect_004, TestSize.Level1)
{
    auto first = sptr<TestConnectCallback>::MakeSptr();
    auto second = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(manager_.Connect(descriptor_, first), ERR_OK);
    EXPECT_EQ(manager_.Connect(descriptor_, second), ERR_OK);
    EXPECT_EQ(g_appMgrConnectCalls, 1);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_EQ(manager_.serviceConnections_.size(), 1u);
        EXPECT_EQ(manager_.serviceConnections_.begin()->second->AsObject(), remote_->lastConnectRemote);
    }
}

/**
 * @tc.name: ConnectionManager_Disconnect_001
 * @tc.desc: A null callback is rejected without any IPC.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Disconnect_001, TestSize.Level1)
{
    EXPECT_EQ(manager_.Disconnect(descriptor_, nullptr), ERR_INVALID_VALUE);
    EXPECT_EQ(g_appMgrDisconnectCalls, 0);
}

/**
 * @tc.name: ConnectionManager_Disconnect_002
 * @tc.desc: Disconnecting an unknown service reports a missing connection.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Disconnect_002, TestSize.Level1)
{
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_.Disconnect(descriptor_, callback), AAFwk::CONNECTION_NOT_EXIST);
    EXPECT_EQ(g_appMgrDisconnectCalls, 0);
}

/**
 * @tc.name: ConnectionManager_Disconnect_003
 * @tc.desc: Dropping the last callback tears down the IPC connection.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Disconnect_003, TestSize.Level1)
{
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ASSERT_EQ(manager_.Connect(descriptor_, callback), ERR_OK);
    ASSERT_EQ(g_appMgrConnectCalls, 1);
    EXPECT_EQ(manager_.Disconnect(descriptor_, callback), ERR_OK);
    EXPECT_EQ(g_appMgrDisconnectCalls, 1);
    ASSERT_NE(remote_->lastDisconnectRemote, nullptr);
    EXPECT_EQ(remote_->lastDisconnectRemote, remote_->lastConnectRemote);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_TRUE(manager_.serviceConnections_.empty());
    }
    // The connection is gone; a further disconnect reports a missing connection.
    EXPECT_EQ(manager_.Disconnect(descriptor_, callback), AAFwk::CONNECTION_NOT_EXIST);
    EXPECT_EQ(g_appMgrDisconnectCalls, 1);
}

/**
 * @tc.name: ConnectionManager_Disconnect_004
 * @tc.desc: Dropping one of several callbacks keeps the IPC connection alive.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_Disconnect_004, TestSize.Level1)
{
    auto first = sptr<TestConnectCallback>::MakeSptr();
    auto second = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(first, nullptr);
    ASSERT_NE(second, nullptr);
    ASSERT_EQ(manager_.Connect(descriptor_, first), ERR_OK);
    ASSERT_EQ(manager_.Connect(descriptor_, second), ERR_OK);
    EXPECT_EQ(manager_.Disconnect(descriptor_, first), ERR_OK);
    EXPECT_EQ(g_appMgrDisconnectCalls, 0);
    EXPECT_EQ(manager_.Disconnect(descriptor_, second), ERR_OK);
    EXPECT_EQ(g_appMgrDisconnectCalls, 1);
}

/**
 * @tc.name: ConnectionManager_RemoveConnection_001
 * @tc.desc: A server-side disconnect notification removes the connection from the manager.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionManager_RemoveConnection_001, TestSize.Level1)
{
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    ASSERT_EQ(manager_.Connect(descriptor_, callback), ERR_OK);
    sptr<LaunchServiceConnection> connection;
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        ASSERT_EQ(manager_.serviceConnections_.size(), 1u);
        connection = manager_.serviceConnections_.begin()->second;
    }
    ASSERT_NE(connection, nullptr);
    AbilityRuntime::LaunchServiceDescriptor aafwkDescriptor = MakeAafwkDescriptor();
    connection->OnDisconnect(aafwkDescriptor);
    EXPECT_EQ(callback->onDisconnectCalls, 1);
    EXPECT_EQ(callback->lastDescriptor.serviceName, aafwkDescriptor.serviceName);
    {
        std::lock_guard<std::mutex> lock(manager_.mutex_);
        EXPECT_TRUE(manager_.serviceConnections_.empty());
    }
    EXPECT_EQ(g_appMgrDisconnectCalls, 0);
}

/**
 * @tc.name: Connection_OnRemoteRequest_001
 * @tc.desc: A wrong interface token is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_001, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(u"ohos.abilityshell.Bogus"));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_CONNECT, data, reply, option),
        ERR_INVALID_STATE);
}

/**
 * @tc.name: Connection_OnRemoteRequest_002
 * @tc.desc: ON_CONNECT with a complete parcel notifies the callback with the remote.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_002, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    AbilityRuntime::LaunchServiceDescriptor descriptor = MakeAafwkDescriptor();
    sptr<IPCObjectStub> serviceRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(serviceRemote, nullptr);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    EXPECT_TRUE(data.WriteString(descriptor.bundleName));
    EXPECT_TRUE(data.WriteString(descriptor.moduleName));
    EXPECT_TRUE(data.WriteString(descriptor.serviceName));
    EXPECT_TRUE(data.WriteInt32(descriptor.userId));
    EXPECT_TRUE(data.WriteInt32(descriptor.appIndex));
    EXPECT_TRUE(data.WriteRemoteObject(serviceRemote));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_CONNECT, data, reply, option), ERR_OK);
    EXPECT_EQ(callback->onConnectCalls, 1);
    EXPECT_EQ(callback->lastDescriptor.bundleName, descriptor.bundleName);
    EXPECT_EQ(callback->lastDescriptor.serviceName, descriptor.serviceName);
    EXPECT_EQ(callback->lastDescriptor.userId, descriptor.userId);
    EXPECT_EQ(callback->lastRemote.GetRefPtr(), serviceRemote.GetRefPtr());
}

/**
 * @tc.name: Connection_OnRemoteRequest_003
 * @tc.desc: A truncated ON_CONNECT parcel is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_003, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    EXPECT_TRUE(data.WriteString("com.example.daemon"));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_CONNECT, data, reply, option),
        ERR_INVALID_VALUE);
    EXPECT_EQ(callback->onConnectCalls, 0);
}

/**
 * @tc.name: Connection_OnRemoteRequest_004
 * @tc.desc: ON_DISCONNECT with a complete parcel notifies the callback.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_004, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    AbilityRuntime::LaunchServiceDescriptor descriptor = MakeAafwkDescriptor();
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    EXPECT_TRUE(data.WriteString(descriptor.bundleName));
    EXPECT_TRUE(data.WriteString(descriptor.moduleName));
    EXPECT_TRUE(data.WriteString(descriptor.serviceName));
    EXPECT_TRUE(data.WriteInt32(descriptor.userId));
    EXPECT_TRUE(data.WriteInt32(descriptor.appIndex));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_DISCONNECT, data, reply, option), ERR_OK);
    EXPECT_EQ(callback->onDisconnectCalls, 1);
    EXPECT_EQ(callback->lastDescriptor.moduleName, descriptor.moduleName);
    EXPECT_EQ(callback->lastDescriptor.appIndex, descriptor.appIndex);
}

/**
 * @tc.name: Connection_OnRemoteRequest_005
 * @tc.desc: A truncated ON_DISCONNECT parcel is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_005, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    EXPECT_TRUE(data.WriteString("com.example.daemon"));
    EXPECT_TRUE(data.WriteString("entry"));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_DISCONNECT, data, reply, option),
        ERR_INVALID_VALUE);
    EXPECT_EQ(callback->onDisconnectCalls, 0);
}

/**
 * @tc.name: Connection_OnRemoteRequest_006
 * @tc.desc: ON_FAILED forwards the error code to all callbacks.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_006, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    EXPECT_TRUE(data.WriteInt32(AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND));
    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(connection->OnRemoteRequest(ILaunchServiceConnection::ON_FAILED, data, reply, option), ERR_OK);
    EXPECT_EQ(callback->onFailedCalls, 1);
    EXPECT_EQ(callback->lastFailedCode, AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}

/**
 * @tc.name: Connection_OnRemoteRequest_007
 * @tc.desc: Unknown codes are forwarded to the base stub without notifying callbacks.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnRemoteRequest_007, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()));
    MessageParcel reply;
    MessageOption option;
    connection->OnRemoteRequest(ILaunchServiceConnection::ON_FAILED + 100, data, reply, option);
    EXPECT_EQ(callback->onConnectCalls, 0);
    EXPECT_EQ(callback->onDisconnectCalls, 0);
    EXPECT_EQ(callback->onFailedCalls, 0);
}

/**
 * @tc.name: Connection_CallbackBookkeeping_001
 * @tc.desc: Null callbacks are ignored, tracked callbacks report presence, removal works.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_CallbackBookkeeping_001, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    connection->AddConnectCallback(nullptr);
    EXPECT_FALSE(connection->HasCallbacks());
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    EXPECT_TRUE(connection->HasCallbacks());
    connection->RemoveConnectCallback(nullptr);
    EXPECT_TRUE(connection->HasCallbacks());
    connection->RemoveConnectCallback(callback);
    EXPECT_FALSE(connection->HasCallbacks());
}

/**
 * @tc.name: Connection_ReplayOnAdd_001
 * @tc.desc: A callback added after the connection is established receives the cached remote.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_ReplayOnAdd_001, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor = MakeAafwkDescriptor();
    sptr<IPCObjectStub> serviceRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(serviceRemote, nullptr);
    connection->OnConnect(descriptor, serviceRemote);
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    EXPECT_EQ(callback->onConnectCalls, 1);
    EXPECT_EQ(callback->lastRemote.GetRefPtr(), serviceRemote.GetRefPtr());
    EXPECT_EQ(callback->lastDescriptor.serviceName, descriptor.serviceName);
}

/**
 * @tc.name: Connection_OnFailedAndState_001
 * @tc.desc: OnFailed notifies callbacks and does not change the connected replay state.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, Connection_OnFailedAndState_001, TestSize.Level1)
{
    auto connection = sptr<LaunchServiceConnection>::MakeSptr();
    ASSERT_NE(connection, nullptr);
    AbilityRuntime::LaunchServiceDescriptor descriptor = MakeAafwkDescriptor();
    sptr<IPCObjectStub> serviceRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(serviceRemote, nullptr);
    connection->OnConnect(descriptor, serviceRemote);
    connection->OnFailed(AAFwk::ERR_LAUNCH_SERVICE_CONNECT_TIMEOUT);
    // A callback added while connected still gets the remote replay.
    auto callback = sptr<TestConnectCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    connection->AddConnectCallback(callback);
    EXPECT_EQ(callback->onConnectCalls, 1);
    EXPECT_NE(callback->lastRemote, nullptr);
}

/**
 * @tc.name: SchedulerProxy_Serialize_001
 * @tc.desc: The scheduler proxy serializes client connect and disconnect notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, SchedulerProxy_Serialize_001, TestSize.Level1)
{
    auto remote = sptr<SchedulerRemoteMock>::MakeSptr();
    ASSERT_NE(remote, nullptr);
    LaunchServiceSchedulerProxy proxy(remote);
    proxy.OnClientConnect();
    ASSERT_TRUE(remote->signal_.WaitFor(1));
    EXPECT_EQ(remote->onClientConnectCalls.load(), 1);
    EXPECT_EQ(remote->onClientDisconnectCalls.load(), 0);
    proxy.OnClientDisconnect();
    ASSERT_TRUE(remote->signal_.WaitFor(2));
    EXPECT_EQ(remote->onClientConnectCalls.load(), 1);
    EXPECT_EQ(remote->onClientDisconnectCalls.load(), 1);
}

/**
 * @tc.name: ConnectionProxy_Serialize_001
 * @tc.desc: The connection proxy serializes connect, disconnect and failure notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceConnectionTest, ConnectionProxy_Serialize_001, TestSize.Level1)
{
    auto remote = sptr<ConnectionRemoteMock>::MakeSptr();
    ASSERT_NE(remote, nullptr);
    LaunchServiceConnectionProxy proxy(remote);
    AbilityRuntime::LaunchServiceDescriptor descriptor = MakeAafwkDescriptor();
    sptr<IPCObjectStub> serviceRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(serviceRemote, nullptr);
    proxy.OnConnect(descriptor, serviceRemote);
    ASSERT_TRUE(remote->signal_.WaitFor(1));
    EXPECT_EQ(remote->onConnectCalls.load(), 1);
    EXPECT_EQ(remote->bundleName, descriptor.bundleName);
    EXPECT_EQ(remote->moduleName, descriptor.moduleName);
    EXPECT_EQ(remote->serviceName, descriptor.serviceName);
    EXPECT_EQ(remote->userId, descriptor.userId);
    EXPECT_EQ(remote->appIndex, descriptor.appIndex);
    EXPECT_EQ(remote->remote.GetRefPtr(), serviceRemote.GetRefPtr());

    proxy.OnDisconnect(descriptor);
    ASSERT_TRUE(remote->signal_.WaitFor(2));
    EXPECT_EQ(remote->onDisconnectCalls.load(), 1);
    EXPECT_EQ(remote->serviceName, descriptor.serviceName);

    proxy.OnFailed(AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    ASSERT_TRUE(remote->signal_.WaitFor(3));
    EXPECT_EQ(remote->onFailedCalls.load(), 1);
    EXPECT_EQ(remote->failedCode, AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}
} // namespace AbilityRuntime
} // namespace OHOS
