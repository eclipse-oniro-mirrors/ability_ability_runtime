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
#include <functional>

#include "ability_manager_errors.h"
#include "ability_runtime_common.h"
#include "app_mgr_interface.h"
#include "app_mgr_ipc_interface_code.h"
#include "app_mgr_proxy.h"
#include "app_service_manager.h"
#include "errors.h"
#include "ipc_inner_object.h"
#include "ipc_object_stub.h"
#include "ipc_types.h"
#include "launch_service.h"
#include "launch_service_internal.h"
#include "message_parcel.h"

using namespace testing::ext;

namespace OHOS {
namespace {
// Shadow of the samgr chain: every AppServiceManager user inside this binary resolves here,
// so the AppMgrProxy built by launch_service.cpp talks to AppMgrRemoteMock.
sptr<IRemoteObject> g_testAppMgrRemote;
int g_appMgrRequestCount = 0;
OHIPCRemoteStub *g_connectStubTarget = nullptr;
std::atomic<int> g_disconnectCalls(0);
std::atomic<int> g_firstConnectCalls(0);
std::atomic<int> g_secondDisconnectCalls(0);
OH_AbilityRuntime_LaunchServiceHandle g_replaceHandle = nullptr;

class AppMgrRemoteMock : public IPCObjectStub {
public:
    AppMgrRemoteMock() = default;
    ~AppMgrRemoteMock() override = default;
    std::function<int(uint32_t, MessageParcel &, MessageParcel &)> replyHandler;
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &) override
    {
        ++g_appMgrRequestCount;
        EXPECT_EQ(data.ReadInterfaceToken(), AppExecFwk::IAppMgr::GetDescriptor());
        return replyHandler(code, data, reply);
    }
};

OHIPCRemoteStub *MakeRemoteStub(const sptr<IRemoteObject> &remote)
{
    auto *stub = new OHIPCRemoteStub();
    if (stub != nullptr) {
        stub->remote = remote;
    }
    return stub;
}

OHIPCRemoteStub *ConnectCallbackReturnStub(OH_AbilityRuntime_LaunchServiceHandle service)
{
    (void)service;
    return nullptr;
}

OHIPCRemoteStub *ConnectCallbackReturnGlobalStub(OH_AbilityRuntime_LaunchServiceHandle service)
{
    (void)service;
    return g_connectStubTarget;
}

void DisconnectCallbackCounting(OH_AbilityRuntime_LaunchServiceHandle service)
{
    (void)service;
    g_disconnectCalls.fetch_add(1);
}

void DisconnectCallbackSecond(OH_AbilityRuntime_LaunchServiceHandle service)
{
    (void)service;
    g_secondDisconnectCalls.fetch_add(1);
}

OHIPCRemoteStub *ConnectCallbackReplaceAndReturnStub(OH_AbilityRuntime_LaunchServiceHandle service)
{
    (void)service;
    g_firstConnectCalls.fetch_add(1);
    // Replace the disconnect callback while the connect callback is executing.
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(
        g_replaceHandle, DisconnectCallbackSecond), ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    return g_connectStubTarget;
}
} // namespace

namespace AppExecFwk {
sptr<IRemoteObject> AppServiceManager::GetAppMgrService() const
{
    return g_testAppMgrRemote;
}
} // namespace AppExecFwk

namespace AbilityRuntime {
class LaunchServiceNdkTest : public testing::Test {
public:
    void SetUp() override
    {
        g_appMgrRequestCount = 0;
        g_connectStubTarget = nullptr;
        g_disconnectCalls.store(0);
        g_firstConnectCalls.store(0);
        g_secondDisconnectCalls.store(0);
        g_replaceHandle = nullptr;
        remote_ = sptr<AppMgrRemoteMock>::MakeSptr();
        ASSERT_NE(remote_, nullptr);
        g_testAppMgrRemote = remote_;
        remote_->replyHandler = [](uint32_t, MessageParcel &, MessageParcel &reply) {
            EXPECT_TRUE(reply.WriteInt32(ERR_OK));
            return ERR_OK;
        };
    }
    void TearDown() override
    {
        g_testAppMgrRemote = nullptr;
        remote_ = nullptr;
        g_connectStubTarget = nullptr;
        g_replaceHandle = nullptr;
    }

    sptr<AppMgrRemoteMock> remote_;
};

/**
 * @tc.name: LaunchServiceCreate_001
 * @tc.desc: A created handle is unpublished, has no callbacks and no scheduler.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, LaunchServiceCreate_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    EXPECT_FALSE(handle->published);
    EXPECT_EQ(handle->scheduler, nullptr);
    EXPECT_EQ(handle->onConnectFunc, nullptr);
    EXPECT_EQ(handle->onDisconnectFunc, nullptr);
    delete handle;
}

/**
 * @tc.name: RegisterOnConnectFunc_001
 * @tc.desc: RegisterOnConnectFunc rejects null service/func and stores the callback.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, RegisterOnConnectFunc_001, TestSize.Level1)
{
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(nullptr, ConnectCallbackReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, nullptr),
        ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    EXPECT_EQ(handle->onConnectFunc, &ConnectCallbackReturnStub);
    delete handle;
}

/**
 * @tc.name: RegisterOnDisconnectFunc_001
 * @tc.desc: RegisterOnDisconnectFunc rejects null service/func and stores the callback.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, RegisterOnDisconnectFunc_001, TestSize.Level1)
{
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(nullptr, DisconnectCallbackCounting),
        ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(handle, nullptr),
        ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(handle, DisconnectCallbackCounting),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    EXPECT_EQ(handle->onDisconnectFunc, &DisconnectCallbackCounting);
    delete handle;
}

/**
 * @tc.name: Publish_ParamInvalid_001
 * @tc.desc: Publish rejects a null handle and a handle without an onConnect callback.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, Publish_ParamInvalid_001, TestSize.Level1)
{
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(nullptr), ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(handle), ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID);
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
}

/**
 * @tc.name: Publish_NoAppMgr_001
 * @tc.desc: An unreachable AppMgr keeps the handle unpublished and reports an internal error.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, Publish_NoAppMgr_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    g_testAppMgrRemote = nullptr;
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(handle), ABILITY_RUNTIME_ERROR_CODE_INTERNAL);
    EXPECT_FALSE(handle->published);
    EXPECT_EQ(handle->scheduler, nullptr);
    delete handle;
}

/**
 * @tc.name: Publish_ErrorMapping_001
 * @tc.desc: Internal AppMs error codes map to the public SDK error codes.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, Publish_ErrorMapping_001, TestSize.Level1)
{
    struct Mapping {
        int32_t internal;
        int32_t expected;
    };
    const Mapping mappings[] = {
        { AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED, ABILITY_RUNTIME_ERROR_CODE_ALREADY_PUBLISHED },
        { AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING, ABILITY_RUNTIME_ERROR_CODE_INVALID_SERVICE },
        { AAFwk::ERR_LAUNCH_SERVICE_IPC_NOT_PROVIDED, ABILITY_RUNTIME_ERROR_CODE_INVALID_SERVICE },
        { ERR_INVALID_VALUE, ABILITY_RUNTIME_ERROR_CODE_INTERNAL },
    };
    for (const auto &mapping : mappings) {
        OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
        ASSERT_NE(handle, nullptr);
        ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnStub),
            ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
        remote_->replyHandler = [mapping](uint32_t code, MessageParcel &, MessageParcel &reply) {
            EXPECT_EQ(code, static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::PUBLISH_LAUNCH_SERVICE));
            EXPECT_TRUE(reply.WriteInt32(mapping.internal));
            return ERR_OK;
        };
        EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(handle), mapping.expected);
        EXPECT_FALSE(handle->published);
        EXPECT_EQ(handle->scheduler, nullptr);
        delete handle;
    }
}

/**
 * @tc.name: Publish_SuccessAndDuplicate_001
 * @tc.desc: A successful publish forwards the scheduler stub to AppMs; a second publish is rejected locally.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, Publish_SuccessAndDuplicate_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    int publishCalls = 0;
    remote_->replyHandler = [handle, &publishCalls](uint32_t code, MessageParcel &data, MessageParcel &reply) {
        EXPECT_EQ(code, static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::PUBLISH_LAUNCH_SERVICE));
        EXPECT_EQ(data.ReadRemoteObject().GetRefPtr(), handle->scheduler.GetRefPtr());
        ++publishCalls;
        EXPECT_TRUE(reply.WriteInt32(ERR_OK));
        return ERR_OK;
    };
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(handle), ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    EXPECT_EQ(publishCalls, 1);
    EXPECT_TRUE(handle->published);
    EXPECT_NE(handle->scheduler, nullptr);
    // The duplicate publish is rejected before any IPC leaves the process.
    EXPECT_EQ(OH_AbilityRuntime_LaunchService_Publish(handle), ABILITY_RUNTIME_ERROR_CODE_ALREADY_PUBLISHED);
    EXPECT_EQ(publishCalls, 1);
    EXPECT_EQ(g_appMgrRequestCount, 1);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_OnRemoteRequest_001
 * @tc.desc: The scheduler stub validates the interface token and dispatches the two codes.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnRemoteRequest_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    LaunchServiceSchedulerStub stub(handle);
    MessageParcel reply;
    MessageOption option;
    MessageParcel badToken;
    EXPECT_TRUE(badToken.WriteInterfaceToken(u"ohos.abilityshell.Bogus"));
    EXPECT_EQ(stub.OnRemoteRequest(ILaunchServiceScheduler::ON_CLIENT_CONNECT, badToken, reply, option),
        ERR_INVALID_STATE);
    MessageParcel connect;
    EXPECT_TRUE(connect.WriteInterfaceToken(ILaunchServiceScheduler::GetDescriptor()));
    EXPECT_EQ(stub.OnRemoteRequest(ILaunchServiceScheduler::ON_CLIENT_CONNECT, connect, reply, option), ERR_OK);
    MessageParcel disconnect;
    EXPECT_TRUE(disconnect.WriteInterfaceToken(ILaunchServiceScheduler::GetDescriptor()));
    EXPECT_EQ(stub.OnRemoteRequest(ILaunchServiceScheduler::ON_CLIENT_DISCONNECT, disconnect, reply, option),
        ERR_OK);
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_OnRemoteRequest_UnknownCode_001
 * @tc.desc: Unknown transaction codes are forwarded to the base stub without invoking callbacks.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnRemoteRequest_UnknownCode_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    LaunchServiceSchedulerStub stub(handle);
    MessageParcel data;
    EXPECT_TRUE(data.WriteInterfaceToken(ILaunchServiceScheduler::GetDescriptor()));
    MessageParcel reply;
    MessageOption option;
    stub.OnRemoteRequest(ILaunchServiceScheduler::ON_CLIENT_DISCONNECT + 100, data, reply, option);
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_OnClientConnect_NullHandle_001
 * @tc.desc: A null handle is tolerated without callbacks or IPC.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientConnect_NullHandle_001, TestSize.Level1)
{
    LaunchServiceSchedulerStub stub(nullptr);
    stub.OnClientConnect();
    stub.OnClientDisconnect();
    EXPECT_EQ(g_appMgrRequestCount, 0);
}

/**
 * @tc.name: SchedulerStub_OnClientConnect_NoCallback_001
 * @tc.desc: A connect notification without a registered callback triggers nothing.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientConnect_NoCallback_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    LaunchServiceSchedulerStub stub(handle);
    stub.OnClientConnect();
    stub.OnClientDisconnect();
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_OnClientConnect_NullStub_001
 * @tc.desc: A callback returning a null stub notifies AppMs so waiting clients fail fast.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientConnect_NullStub_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    LaunchServiceSchedulerStub stub(handle);
    remote_->replyHandler = [](uint32_t code, MessageParcel &data, MessageParcel &reply) {
        EXPECT_EQ(code, static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::ON_LAUNCH_SERVICE_STUB_READY));
        // A rejected round is reported through the explicit null-stub flag.
        bool nullStub = false;
        EXPECT_TRUE(data.ReadBool(nullStub));
        EXPECT_TRUE(nullStub);
        EXPECT_TRUE(reply.WriteInt32(AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND));
        return ERR_OK;
    };
    stub.OnClientConnect();
    EXPECT_EQ(g_appMgrRequestCount, 1);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_OnClientConnect_NoAppMgr_001
 * @tc.desc: A missing AppMgr proxy aborts the stub forwarding without crashing.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientConnect_NoAppMgr_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    sptr<IPCObjectStub> stubRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(stubRemote, nullptr);
    g_connectStubTarget = MakeRemoteStub(stubRemote);
    ASSERT_NE(g_connectStubTarget, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnGlobalStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    LaunchServiceSchedulerStub stub(handle);
    g_testAppMgrRemote = nullptr;
    stub.OnClientConnect();
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
    delete g_connectStubTarget;
    g_connectStubTarget = nullptr;
}

/**
 * @tc.name: SchedulerStub_OnClientConnect_StubReady_001
 * @tc.desc: A non-null stub is forwarded to AppMs through OnLaunchServiceStubReady.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientConnect_StubReady_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    sptr<IPCObjectStub> stubRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(stubRemote, nullptr);
    g_connectStubTarget = MakeRemoteStub(stubRemote);
    ASSERT_NE(g_connectStubTarget, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReturnGlobalStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    LaunchServiceSchedulerStub stub(handle);
    remote_->replyHandler = [stubRemote](uint32_t code, MessageParcel &data, MessageParcel &reply) {
        EXPECT_EQ(code, static_cast<uint32_t>(AppExecFwk::AppMgrInterfaceCode::ON_LAUNCH_SERVICE_STUB_READY));
        bool nullStub = true;
        EXPECT_TRUE(data.ReadBool(nullStub));
        EXPECT_FALSE(nullStub);
        EXPECT_EQ(data.ReadRemoteObject().GetRefPtr(), stubRemote.GetRefPtr());
        EXPECT_TRUE(reply.WriteInt32(ERR_OK));
        return ERR_OK;
    };
    stub.OnClientConnect();
    EXPECT_EQ(g_appMgrRequestCount, 1);
    delete handle;
    delete g_connectStubTarget;
    g_connectStubTarget = nullptr;
}

/**
 * @tc.name: SchedulerStub_OnClientDisconnect_001
 * @tc.desc: The disconnect notification invokes the registered callback once per trigger.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_OnClientDisconnect_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(handle, DisconnectCallbackCounting),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    LaunchServiceSchedulerStub stub(handle);
    stub.OnClientDisconnect();
    stub.OnClientDisconnect();
    EXPECT_EQ(g_disconnectCalls.load(), 2);
    EXPECT_EQ(g_appMgrRequestCount, 0);
    delete handle;
}

/**
 * @tc.name: SchedulerStub_ReplaceCallbackDuringExecution_001
 * @tc.desc: Replacing a callback from inside the running callback takes effect on the next trigger.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceNdkTest, SchedulerStub_ReplaceCallbackDuringExecution_001, TestSize.Level1)
{
    OH_AbilityRuntime_LaunchServiceHandle handle = OH_AbilityRuntime_LaunchService_Create();
    ASSERT_NE(handle, nullptr);
    sptr<IPCObjectStub> stubRemote = sptr<IPCObjectStub>::MakeSptr();
    ASSERT_NE(stubRemote, nullptr);
    g_connectStubTarget = MakeRemoteStub(stubRemote);
    ASSERT_NE(g_connectStubTarget, nullptr);
    g_replaceHandle = handle;
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(handle, DisconnectCallbackCounting),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    ASSERT_EQ(OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(handle, ConnectCallbackReplaceAndReturnStub),
        ABILITY_RUNTIME_ERROR_CODE_NO_ERROR);
    LaunchServiceSchedulerStub stub(handle);
    stub.OnClientConnect();
    EXPECT_EQ(g_firstConnectCalls.load(), 1);
    // The disconnect callback was replaced while the connect callback ran; only the new one fires.
    stub.OnClientDisconnect();
    EXPECT_EQ(g_disconnectCalls.load(), 0);
    EXPECT_EQ(g_secondDisconnectCalls.load(), 1);
    delete handle;
    delete g_connectStubTarget;
    g_connectStubTarget = nullptr;
}
} // namespace AbilityRuntime
} // namespace OHOS
