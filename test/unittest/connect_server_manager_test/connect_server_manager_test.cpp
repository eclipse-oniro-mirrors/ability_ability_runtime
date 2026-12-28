/*
 * Copyright (c) 2022-2024 Huawei Device Co., Ltd.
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

#include <dlfcn.h>
#include <gtest/gtest.h>
#include <mutex>
#include <unordered_map>
#define private public
#define protected public
#include "connect_server_manager.h"
#undef private
#undef protected
#include "hilog_tag_wrapper.h"
using namespace testing::ext;
using namespace testing;
using namespace OHOS::AbilityRuntime;
namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t ONE = 1;
constexpr int32_t TWO = 2;
}
class ConnectServerManagerTest : public testing::Test {
public:
    static void SetUpTestCase(void) {};
    static void TearDownTestCase(void) {};
    void SetUp() {};
    void TearDown() {};
};

/*
 * @tc.number    : ConnectServerManagerTest_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::Get and ConnectServerManager::~ConnectServerManager
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0100 is start");
    std::shared_ptr<ConnectServerManager> connectServerManager = std::make_shared<ConnectServerManager>();
    EXPECT_TRUE(connectServerManager != nullptr);
    connectServerManager.reset();
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0100 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0200
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::StartConnectServer
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0200 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    const std::string bundleName = "StartServer";
    uint32_t socketFd = 0;
    connectServerManager.StartConnectServer(bundleName, socketFd, true);
    EXPECT_TRUE(connectServerManager.bundleName_ == "StartServer");
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0200 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0300
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::StopConnectServer
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0300 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.StopConnectServer();
    EXPECT_FALSE(connectServerManager.handlerConnectServerSo_);
    connectServerManager.handlerConnectServerSo_ = nullptr;
    connectServerManager.StopConnectServer();
    EXPECT_FALSE(connectServerManager.handlerConnectServerSo_);
    char data[] = "StopServer";
    char *dptr = data;
    connectServerManager.handlerConnectServerSo_ = dptr;
    connectServerManager.StopConnectServer();
    EXPECT_FALSE(connectServerManager.handlerConnectServerSo_);
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0300 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0400
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RemoveInstance
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0400 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.handlerConnectServerSo_ = nullptr;
    EXPECT_FALSE(connectServerManager.handlerConnectServerSo_);
    connectServerManager.RemoveInstance(ONE);
    const std::string instanceName = "test";
    char data[] = "WaitForConnection";
    char *dptr = data;
    connectServerManager.handlerConnectServerSo_ = dptr;
    connectServerManager.instanceMap_.clear();
    auto res = connectServerManager.instanceMap_.try_emplace(ONE, instanceName, gettid());
    EXPECT_TRUE(res.second);
    connectServerManager.RemoveInstance(ONE);
    EXPECT_TRUE(connectServerManager.handlerConnectServerSo_);
    connectServerManager.RemoveInstance(ONE);
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0400 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0500
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::SendInspector
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0500 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    const std::string jsonTreeStr = "jsonTreeStr";
    const std::string jsonSnapshotStr = "jsonSnapshotStr";
    connectServerManager.handlerConnectServerSo_ = nullptr;
    EXPECT_FALSE(connectServerManager.handlerConnectServerSo_);
    connectServerManager.SendInspector(jsonTreeStr, jsonSnapshotStr);
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0500 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0600
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RemoveInstance
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0600 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    const std::string instanceName = "test02";
    connectServerManager.handlerConnectServerSo_ = nullptr;
    const std::string bundleName = "StartServer";
    uint32_t socketFd = 0;
    connectServerManager.StartConnectServer(bundleName, socketFd, true);
    connectServerManager.RemoveInstance(TWO);
    EXPECT_TRUE(connectServerManager.instanceMap_.find(TWO) == connectServerManager.instanceMap_.end());
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0600 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0700
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::SendInspector
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0700 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    const std::string instanceName = "test02";
    connectServerManager.handlerConnectServerSo_ = nullptr;
    const std::string bundleName = "StartServer";
    uint32_t socketFd = 0;
    connectServerManager.StartConnectServer(bundleName, socketFd, true);
    const std::string jsonTreeStr = "jsonTreeStr";
    const std::string jsonSnapshotStr = "jsonSnapshotStr";
    connectServerManager.SendInspector(jsonTreeStr, jsonSnapshotStr);
    EXPECT_TRUE(connectServerManager.handlerConnectServerSo_ != nullptr);
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0700 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0800
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::SetRecordCallback
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0800 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    auto startRecordFunc = []() {};
    auto stopRecordFunc = []() {};
    bool result = connectServerManager.SetRecordCallback(startRecordFunc, stopRecordFunc);
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0800 is end");
}

/*
 * @tc.number    : ConnectServerManagerTest_0900
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RemoveInstance::g_debuggerInfo
 */
HWTEST_F(ConnectServerManagerTest, ConnectServerManagerTest_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0900 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    const std::string instanceName = "test";
    connectServerManager.instanceMap_.clear();
    auto res_1 = connectServerManager.instanceMap_.try_emplace(ONE, instanceName, getproctid());
    EXPECT_TRUE(res_1.second);
    void* vm = nullptr;
    DebuggerPostTask debuggerPostTask = [](std::function<void()>&&) {};
    connectServerManager.g_debuggerInfo.clear();
    auto res_2 = connectServerManager.g_debuggerInfo.try_emplace(getproctid(), std::make_pair(vm, debuggerPostTask));
    EXPECT_TRUE(res_2.second);
    connectServerManager.RemoveInstance(ONE);
    EXPECT_TRUE(connectServerManager.g_debuggerInfo.empty());
    TAG_LOGI(AAFwkTag::TEST, "ConnectServerManagerTest_0900 is end");
}
/*
 * @tc.number    : SendInstanceMessageTest_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::SendInstanceMessage
 */
HWTEST_F(ConnectServerManagerTest, SendInstanceMessageTest_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SendInstanceMessageTest_0100 is start");
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    std::string message = "Message";
    connectServerManager.SendMessage(message);
    int32_t tid = 1;
    int32_t instanceId = 1;
    const std::string instanceName = "instanceName";
    connectServerManager.SetConnectedCallback();
    bool result = connectServerManager.SendInstanceMessage(tid, instanceId, instanceName);
    EXPECT_EQ(result, true);
    connectServerManager.SendInstanceMessageAll(nullptr);
    TAG_LOGI(AAFwkTag::TEST, "SendInstanceMessageTest_0100 is end");
}

/*
 * @tc.number    : RegisterConnectServerCallbackTest_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RegisterConnectServerCallback
 */
HWTEST_F(ConnectServerManagerTest, RegisterConnectServerCallbackTest_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterConnectServerCallbackTest_0100 is start");
    bool needBreakPoint = false;
    bool isDebugApp = false;
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.SendDebuggerInfo(needBreakPoint, isDebugApp);
    auto connectServerCB = []() {};
    ServerConnectCallback connectServerCallback = connectServerCB;
    connectServerManager.connectServerCallbacks_.clear();
    connectServerManager.RegisterConnectServerCallback(connectServerCallback);
    EXPECT_FALSE(connectServerManager.connectServerCallbacks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "RegisterConnectServerCallbackTest_0100 is end");
}

/*
 * @tc.number    : RegisterSendInstanceMessageCallbackTest_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RegisterSendInstanceMessageCallback
 */
HWTEST_F(ConnectServerManagerTest, RegisterSendInstanceMessageCallbackTest_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterSendInstanceMessageCallbackTest_0100 is start");
    std::string jsonArrayStr = "jsonArrayStr";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.SetRecordResults(jsonArrayStr);
    auto sendInstanceMessageCB = [](int32_t) {};
    SendInstanceMessageCallBack sendInstanceMessageCallback = sendInstanceMessageCB;
    connectServerManager.sendInstanceMessageCallbacks_.clear();
    connectServerManager.RegisterSendInstanceMessageCallback(sendInstanceMessageCallback);
    EXPECT_FALSE(connectServerManager.sendInstanceMessageCallbacks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "RegisterSendInstanceMessageCallbackTest_0100 is end");
}

/*
 * @tc.number    : RegisterAddInstanceCallbackTest_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::RegisterAddInstanceCallback
 */
HWTEST_F(ConnectServerManagerTest, RegisterAddInstanceCallbackTest_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterAddInstanceCallbackTest_0100 is start");
    auto addInstanceCB = [](int32_t) {};
    AddInstanceCallBack addInstanceCallback = addInstanceCB;
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.addInstanceCallbacks_.clear();
    connectServerManager.RegisterAddInstanceCallback(addInstanceCallback);
    EXPECT_FALSE(connectServerManager.addInstanceCallbacks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "RegisterAddInstanceCallbackTest_0100 is end");
}

/*
 * @tc.number    : StoreInstanceMessage_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::StoreInstanceMessage
 */
HWTEST_F(ConnectServerManagerTest, StoreInstanceMessage_0100, TestSize.Level1)
{
    int32_t tid = 1;
    int32_t instanceId = 1;

    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    auto result = connectServerManager.StoreInstanceMessage(tid, instanceId);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_EQ(result, true);
}

/*
 * @tc.number    : StoreDebuggerInfo_0100
 * @tc.name      : StoreDebuggerInfo
 * @tc.desc      : Test Function ConnectServerManager::StoreDebuggerInfo
 */
HWTEST_F(ConnectServerManagerTest, StoreDebuggerInfo_0100, TestSize.Level1)
{
    int32_t tid = 1;
    void* vm = nullptr;
    panda::JSNApi::DebugOption debugOption;
    DebuggerPostTask debuggerPostTask = [](std::function<void()>&&) {};
    bool isDebugApp = false;
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.StoreDebuggerInfo(tid, vm, debugOption, debuggerPostTask, isDebugApp);
    EXPECT_NE(&connectServerManager, nullptr);
}

/*
 * @tc.number    : AddInstance_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test Function ConnectServerManager::AddInstance when isConnected_ is false
 */
HWTEST_F(ConnectServerManagerTest, AddInstance_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AddInstance_0100 is start");
    int32_t tid = 2;
    int32_t instanceId = 2;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = false;
    bool result = connectServerManager.AddInstance(tid, instanceId, instanceName);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_FALSE(result);
    TAG_LOGI(AAFwkTag::TEST, "AddInstance_0100 is end");
}

/*
 * @tc.number    : StoreInstanceForDebug_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test StoreInstanceForDebug registers instance without notification when not connected
 */
HWTEST_F(ConnectServerManagerTest, StoreInstanceForDebug_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0100 is start");
    int32_t tid = 3;
    int32_t instanceId = 3;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = false;
    bool result = connectServerManager.StoreInstanceForDebug(tid, instanceId, instanceName);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_FALSE(result);
    connectServerManager.isConnected_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0100 is end");
}

/*
 * @tc.number    : StoreInstanceForDebug_0200
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test StoreInstanceForDebug returns false for duplicate instance
 */
HWTEST_F(ConnectServerManagerTest, StoreInstanceForDebug_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0200 is start");
    int32_t tid = 4;
    int32_t instanceId = 4;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = true;
    bool result = connectServerManager.StoreInstanceForDebug(tid, instanceId, instanceName);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_TRUE(result);
    result = connectServerManager.StoreInstanceForDebug(tid, instanceId, instanceName);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_FALSE(result);
    connectServerManager.isConnected_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0200 is end");
}

/*
 * @tc.number    : StoreInstanceForDebug_0300
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test StoreInstanceForDebug returns true for new instance when connected
 */
HWTEST_F(ConnectServerManagerTest, StoreInstanceForDebug_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0300 is start");
    int32_t tid = 5;
    int32_t instanceId = 5;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = true;
    bool result = connectServerManager.StoreInstanceForDebug(tid, instanceId, instanceName);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 1);
    EXPECT_TRUE(result);
    connectServerManager.isConnected_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StoreInstanceForDebug_0300 is end");
}

/*
 * @tc.number    : NotifyInstanceAdded_0100
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test NotifyInstanceAdded returns false when instance is not registered
 */
HWTEST_F(ConnectServerManagerTest, NotifyInstanceAdded_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "NotifyInstanceAdded_0100 is start");
    int32_t tid = 6;
    int32_t instanceId = 6;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = true;
    bool result = connectServerManager.NotifyInstanceAdded(tid, instanceId, instanceName);
    EXPECT_FALSE(result);
    EXPECT_EQ(connectServerManager.instanceMap_.size(), 0);
    connectServerManager.isConnected_ = false;
    TAG_LOGI(AAFwkTag::TEST, "NotifyInstanceAdded_0100 is end");
}

/*
 * @tc.number    : NotifyInstanceAdded_0200
 * @tc.name      : ConnectServerManager
 * @tc.desc      : Test NotifyInstanceAdded returns false when not connected and no crash when connected
 */
HWTEST_F(ConnectServerManagerTest, NotifyInstanceAdded_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "NotifyInstanceAdded_0200 is start");
    int32_t tid = 7;
    int32_t instanceId = 7;
    const std::string instanceName = "testInstance";
    ConnectServerManager &connectServerManager = AbilityRuntime::ConnectServerManager::Get();
    connectServerManager.instanceMap_.clear();
    connectServerManager.isConnected_ = false;
    bool result = connectServerManager.StoreInstanceForDebug(tid, instanceId, instanceName);
    EXPECT_FALSE(result);
    result = connectServerManager.NotifyInstanceAdded(tid, instanceId, instanceName);
    EXPECT_FALSE(result);
    connectServerManager.isConnected_ = true;
    // The return value of the connected case depends on whether libark_connect_inspector.z.so
    // is loadable in the runtime environment (device: loadable -> true; host without the so:
    // not loadable -> false), so only crash-safety is asserted here, not the return value.
    connectServerManager.NotifyInstanceAdded(tid, instanceId, instanceName);
    connectServerManager.isConnected_ = false;
    TAG_LOGI(AAFwkTag::TEST, "NotifyInstanceAdded_0200 is end");
}

} // namespace AAFwk
} // namespace OHOS
