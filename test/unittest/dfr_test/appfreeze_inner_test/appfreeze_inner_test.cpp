/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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
#include <chrono>

#define private public
#include "appfreeze_inner.h"
#include "application_anr_listener.h"
#undef private

#include "xcollie/watchdog.h"
#include "dfx_jsnapi.h"
#include "parameter.h"
#include "parameters.h"
#include "ohos_application.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace AppExecFwk {
class AppfreezeInnerTest : public testing::Test {
public:
    AppfreezeInnerTest()
    {}
    ~AppfreezeInnerTest()
    {}
    std::shared_ptr<AppfreezeInner> appfreezeInner = nullptr;
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void AppfreezeInnerTest::SetUpTestCase(void)
{}

void AppfreezeInnerTest::TearDownTestCase(void)
{}

void AppfreezeInnerTest::SetUp(void)
{
    appfreezeInner = AppfreezeInner::GetInstance();
}

void AppfreezeInnerTest::TearDown(void)
{
    OHOS::HiviewDFX::Watchdog::GetInstance().StopWatchdog();
    AppfreezeInner::DestroyInstance();
}

/**
 * @tc.number: AppfreezeInnerTest_SetMainHandler_001
 * @tc.name: SetMainHandler
 * @tc.desc: Verify that function SetMainHandler.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__SetMainHandler_001, TestSize.Level0)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__SetMainHandler_001 start";
    std::shared_ptr<EventHandler> eventHandler = std::make_shared<EventHandler>();
    EXPECT_TRUE(eventHandler != nullptr);
    AppfreezeInner::SetMainHandler(eventHandler);
    GTEST_LOG_(INFO) << "AppfreezeInner__SetMainHandler_001 end";
}

/**
 * @tc.number: AppfreezeInnerTest_SetApplicationInfo_001
 * @tc.name: SetApplicationInfo
 * @tc.desc: Verify that function SetApplicationInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__SetApplicationInfo_001, TestSize.Level0)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__SetApplicationInfo_001 start";
    std::shared_ptr<ApplicationInfo> applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_TRUE(applicationInfo != nullptr);
    appfreezeInner->SetApplicationInfo(applicationInfo);
    GTEST_LOG_(INFO) << "AppfreezeInner__SetApplicationInfo_001 end";
}

/**
 * @tc.number: AppfreezeInnerTest_ThreadBlock_001
 * @tc.name: ThreadBlock
 * @tc.desc: Verify that function ThreadBlock.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__ThreadBlock_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__ThreadBlock_001 start";
    std::atomic_bool isSixSecondEvent = false;
    appfreezeInner->ThreadBlock(isSixSecondEvent);
    EXPECT_TRUE(isSixSecondEvent);
    GTEST_LOG_(INFO) << "AppfreezeInner__ThreadBlock_001 end";
}

/**
 * @tc.number: AppfreezeInnerTest_ThreadBlock_002
 * @tc.name: ThreadBlock
 * @tc.desc: Verify that function ThreadBlock.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__ThreadBlock_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__ThreadBlock_002 start";
    std::atomic_bool isSixSecondEvent = true;
    appfreezeInner->ThreadBlock(isSixSecondEvent);
    EXPECT_TRUE(isSixSecondEvent);

    appfreezeInner->SetAppDebug(true);
    appfreezeInner->ThreadBlock(isSixSecondEvent);
    EXPECT_TRUE(isSixSecondEvent);
    GTEST_LOG_(INFO) << "AppfreezeInner__ThreadBlock_002 end";
}

/**
 * @tc.number: AppfreezeInner_IsNeedIgnoreFreezeEvent_001
 * @tc.name: IsNeedIgnoreFreezeEvent
 * @tc.desc: Verify that function IsNeedIgnoreFreezeEvent.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsNeedIgnoreFreezeEvent_001, TestSize.Level1)
{
    std::atomic_bool isSixSecondEvent = true;
    appfreezeInner->isAppDebug_ = false;
    appfreezeInner->ThreadBlock(isSixSecondEvent);
    EXPECT_TRUE(isSixSecondEvent);
}

/**
 * @tc.number: AppfreezeInner_AppfreezeHandle_001
 * @tc.name: AppfreezeHandle
 * @tc.desc: Verify that function AppfreezeHandle.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppfreezeHandle_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__AppfreezeHandle_001 start";
    FaultData faultData;
    faultData.state = 1;
    faultData.errorObject.message = AppFreezeType::THREAD_BLOCK_6S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    faultData.timeoutMarkers = "";
    bool onlyMainThread = true;
    std::shared_ptr<ApplicationInfo> applicationInfo = std::make_shared<ApplicationInfo>();
    applicationInfo->bundleName = "debug_bundle";
    appfreezeInner->SetApplicationInfo(applicationInfo);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "debug_bundle");
    int ret = appfreezeInner->AppfreezeHandle(faultData, onlyMainThread);
    EXPECT_EQ(ret, -1);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "");
    appfreezeInner->SetAppDebug(true);
    ret = appfreezeInner->AppfreezeHandle(faultData, onlyMainThread);
    appfreezeInner->ReportAppfreezeTask(faultData, onlyMainThread);
    EXPECT_EQ(ret, -1);
    GTEST_LOG_(INFO) << "AppfreezeInner__AppfreezeHandle_001 end";
}

/**
 * @tc.number: AppfreezeInner_AppfreezeHandle_002
 * @tc.name: AppfreezeHandle
 * @tc.desc: Verify IsProcessDebug branch in AppfreezeHandle.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppfreezeHandle_002, TestSize.Level1)
{
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_NE(applicationInfo, nullptr);
    applicationInfo->bundleName = "debug_bundle";
    appfreezeInner->SetApplicationInfo(applicationInfo);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "debug_bundle");
    appfreezeInner->SetAppDebug(false);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    int ret = appfreezeInner->AppfreezeHandle(faultData, true);
    EXPECT_EQ(ret, -1);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "");
}

/**
 * @tc.number: AppfreezeInner_AppfreezeHandle_003
 * @tc.name: AppfreezeHandle
 * @tc.desc: Verify IsAsanEnabled branch in AppfreezeHandle returns ERR_OK.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppfreezeHandle_003, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_AppfreezeHandle_003 start";
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_NE(applicationInfo, nullptr);
    applicationInfo->asanEnabled = true;
    applicationInfo->hwasanEnabled = false;
    applicationInfo->tsanEnabled = false;
    appfreezeInner->SetApplicationInfo(applicationInfo);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    int ret = appfreezeInner->AppfreezeHandle(faultData, true);
    EXPECT_EQ(ret, ERR_OK);
    GTEST_LOG_(INFO) << "AppfreezeInner_AppfreezeHandle_003 end";
}

/**
 * @tc.number: AppfreezeInner__AcquireStack_001
 * @tc.name: AcquireStack
 * @tc.desc: Verify that function AcquireStack.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__AcquireStack_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__AcquireStack_001 start";

    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    bool onlyMainThread = true;
    int ret = appfreezeInner->AcquireStack(faultData, onlyMainThread);
    EXPECT_EQ(ret, 0);
    GTEST_LOG_(INFO) << "AppfreezeInner__AcquireStack_001 end";
}

/**
 * @tc.number: AppfreezeInner_IsExitApp_001
 * @tc.name: IsExitApp
 * @tc.desc: Verify that function IsExitApp.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsExitApp_001, TestSize.Level1)
{
    bool ret = appfreezeInner->IsExitApp(AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(ret, true);
    ret = appfreezeInner->IsExitApp(AppFreezeType::LIFECYCLE_HALF_TIMEOUT);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.number: AppfreezeInner_NotifyANR
 * @tc.name: NotifyANR
 * @tc.desc: Verify that function NotifyANR.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_NotifyANR, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    int ret = appfreezeInner->NotifyANR(faultData);
    EXPECT_EQ(ret, -1);
    std::shared_ptr<EventHandler> eventHandler = std::make_shared<EventHandler>();
    EXPECT_TRUE(eventHandler != nullptr);
    AppfreezeInner::SetMainHandler(eventHandler);
    ret = appfreezeInner->NotifyANR(faultData);
    EXPECT_EQ(ret, -1);
    ret = appfreezeInner->AcquireStack(faultData, true);
    EXPECT_EQ(ret, 0);
    appfreezeInner->AppFreezeRecovery();
}

/**
 * @tc.number: AppfreezeInner__Dump_001
 * @tc.name: Dump
 * @tc.desc: Verify that function Dump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__Dump_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__Dump_001 start";
    std::string msgContent = "App main thread is not response!";
    MainHandlerDumper handlerDumper;
    handlerDumper.Dump(msgContent);
    EXPECT_EQ(msgContent, handlerDumper.GetDumpInfo());
    GTEST_LOG_(INFO) << "AppfreezeInner__Dump_001 end";
}

/**
 * @tc.number: AppfreezeInner__Dump_002
 * @tc.name: Dump
 * @tc.desc: Verify that function Dump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner__Dump_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner__Dump_002 start";
    MainHandlerDumper handlerDumper;
    EXPECT_EQ("", handlerDumper.GetTag());
    GTEST_LOG_(INFO) << "AppfreezeInner__Dump_002 end";
}

/**
 * @tc.number: AppfreezeInner_AppfreezeHandleOverReportCount_001
 * @tc.name: AppfreezeHandleOverReportCount
 * @tc.desc: Verify IsProcessDebug branch in AppfreezeHandleOverReportCount.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppfreezeHandleOverReportCount_001, TestSize.Level1)
{
    bool isSixSecondEvent = false;
    appfreezeInner->AppfreezeHandleOverReportCount(isSixSecondEvent);
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_TRUE(applicationInfo != nullptr);
    applicationInfo->bundleName = "debug_bundle";
    appfreezeInner->SetApplicationInfo(applicationInfo);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "debug_bundle");
    appfreezeInner->SetAppDebug(false);
    isSixSecondEvent = true;
    appfreezeInner->AppfreezeHandleOverReportCount(isSixSecondEvent);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "");
}

/**
 * @tc.number: AppfreezeInner_AppfreezeHandleOverReportCount_002
 * @tc.name: AppfreezeHandleOverReportCount
 * @tc.desc: Verify IsAsanEnabled branch in AppfreezeHandle returns ERR_OK.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppfreezeHandleOverReportCount_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_AppfreezeHandleOverReportCount_002 start";
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_NE(applicationInfo, nullptr);
    applicationInfo->asanEnabled = true;
    applicationInfo->hwasanEnabled = false;
    applicationInfo->tsanEnabled = false;
    EXPECT_NE(appfreezeInner, nullptr);
    appfreezeInner->SetApplicationInfo(applicationInfo);
    bool isSixSecondEvent = false;
    appfreezeInner->AppfreezeHandleOverReportCount(isSixSecondEvent);
    isSixSecondEvent = true;
    appfreezeInner->AppfreezeHandleOverReportCount(isSixSecondEvent);
    GTEST_LOG_(INFO) << "AppfreezeInner_AppfreezeHandleOverReportCount_002 end";
}

/**
 * @tc.number: AppfreezeInner_GetProcStatm_001
 * @tc.name: GetProcStatm
 * @tc.desc: Verify that function GetProcStatm.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetProcStatm_001, TestSize.Level1)
{
    int32_t pid = static_cast<int32_t>(getpid());
    std::string procStatm = appfreezeInner->GetProcStatm(pid);
    EXPECT_TRUE(!procStatm.empty());
    pid = -1;
    procStatm = appfreezeInner->GetProcStatm(pid);
    EXPECT_TRUE(procStatm.empty());
}

/**
 * @tc.number: AppfreezeInner_EnableFreezeSample_001
 * @tc.name: EnableFreezeSample
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_EnableFreezeSample_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    appfreezeInner->EnableFreezeSample(faultData);
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    appfreezeInner->EnableFreezeSample(faultData);
    EXPECT_TRUE(appfreezeInner != nullptr);
}

/**
 * @tc.number: AppfreezeInner_AppInForeground_001
 * @tc.name: SetAppInForeground and GetAppInForeground
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_AppInForeground_001, TestSize.Level1)
{
    appfreezeInner->SetAppInForeground(true);
    EXPECT_TRUE(appfreezeInner->GetAppInForeground());
    appfreezeInner->SetAppInForeground(false);
    EXPECT_TRUE(!appfreezeInner->GetAppInForeground());
}

/**
 * @tc.number: AppfreezeInner_MainThreadSample_001
 * @tc.name: SetMainThreadSample and GetMainThreadSample
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_MainThreadSample_001, TestSize.Level1)
{
    appfreezeInner->SetMainThreadSample(true);
    EXPECT_TRUE(appfreezeInner->GetMainThreadSample());
    appfreezeInner->SetMainThreadSample(false);
    EXPECT_TRUE(!appfreezeInner->GetMainThreadSample());
}
/**
 * @tc.number: AppfreezeInner_GetApplicationInfo_001
 * @tc.name: GetApplicationInfo
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetApplicationInfo_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    appfreezeInner->GetApplicationInfo(faultData);
    appfreezeInner->application_ == nullptr;
    appfreezeInner->GetApplicationInfo(faultData);
    EXPECT_TRUE(appfreezeInner != nullptr);
}

/**
 * @tc.number: AppfreezeInner_LogFormat_001
 * @tc.name: LogFormatHeapSize
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_LogFormat_001, TestSize.Level1)
{
    std::string ret = appfreezeInner->LogFormatHeapSize(0, 0, 0);
    EXPECT_TRUE(!ret.empty());
    ret = appfreezeInner->LogFormatHeapSize(123, 123, 123);
    EXPECT_TRUE(!ret.empty());
}

/**
 * @tc.number: AppfreezeInner_GetProcessLifeCycle_001
 * @tc.name: GetProcessLifeCycle
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetProcessLifeCycle_001, TestSize.Level1)
{
    std::string ret = appfreezeInner->GetProcessLifeCycle();
    printf("%s\n", ret.c_str());
    ret = appfreezeInner->GetProcessLifeCycle();
    printf("%s\n", ret.c_str());
    EXPECT_TRUE(appfreezeInner);
    ret = appfreezeInner->GetProcessLifeCycle();
    if (!ret.empty()) {
        EXPECT_NE(ret.find("PROCESS_LIFETIME:"), std::string::npos);
        EXPECT_EQ(ret.back(), 's');
    }
}

/**
 * @tc.number: AppfreezeInner_IsAppFreeze_001
 * @tc.name: IsAppFreeze
 * @tc.desc: Verify that function IsAppFreeze.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsAppFreeze_001, TestSize.Level1)
{
    bool ret = appfreezeInner->IsAppFreeze(AppFreezeType::THREAD_BLOCK_3S);
    EXPECT_EQ(ret, false);
    ret = appfreezeInner->IsAppFreeze(AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(ret, true);
}

/**
 * @tc.number: AppfreezeInner_IsAppFreezeWarning_001
 * @tc.name: IsAppFreezeWarning
 * @tc.desc: Verify that function IsAppFreezeWarning.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsAppFreezeWarning_001, TestSize.Level1)
{
    bool ret = appfreezeInner->IsAppFreezeWarning(AppFreezeType::THREAD_BLOCK_3S);
    EXPECT_EQ(ret, true);
    ret = appfreezeInner->IsAppFreezeWarning(AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(ret, false);
    ret = appfreezeInner->IsAppFreezeWarning(AppFreezeType::LIFECYCLE_HALF_TIMEOUT);
    EXPECT_EQ(ret, true);
    ret = appfreezeInner->IsAppFreezeWarning(AppFreezeType::LIFECYCLE_TIMEOUT);
    EXPECT_EQ(ret, false);
}


/**
 * @tc.number: AppfreezeInner_ChangeFaultDateInfo_001
 * @tc.name: ChangeFaultDateInfo
 * @tc.desc: Verify that function ChangeFaultDateInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ChangeFaultDateInfo_001, TestSize.Level1)
{
    FaultData faultData;
    std::string msgContent = "AppfreezeInner_ChangeFaultDateInfo_001";
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    EXPECT_EQ(faultData.errorObject.message, msgContent);
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    std::string ret = "AppfreezeInner_ChangeFaultDateInfo_001AppfreezeInner_ChangeFaultDateInfo_001";
    EXPECT_EQ(faultData.errorObject.message, ret);
}

/**
 * @tc.number: AppfreezeInner_ChangeFaultDateInfo_002
 * @tc.name: ChangeFaultDateInfo
 * @tc.desc: Verify that function ChangeFaultDateInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ChangeFaultDateInfo_002, TestSize.Level1)
{
    FaultData faultData;
    std::string testValue = "AppfreezeInner_ChangeFaultDateInfo_002";
    std::string msgContent = testValue;
    EXPECT_EQ(faultData.errorObject.message, "");
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    std::string ret = "AppfreezeInner_ChangeFaultDateInfo_002";
    EXPECT_EQ(faultData.errorObject.message, ret);
    EXPECT_EQ(faultData.forceExit, false);
}

/**
 * @tc.number: AppfreezeInner_ChangeFaultDateInfo_003
 * @tc.name: ChangeFaultDateInfo
 * @tc.desc: Verify that function ChangeFaultDateInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ChangeFaultDateInfo_003, TestSize.Level1)
{
    FaultData faultData;
    std::string testValue = "AppfreezeInner_ChangeFaultDateInfo_003";
    std::string msgContent = testValue;
    faultData.errorObject.name = testValue;
    faultData.timeoutMarkers = testValue;
    faultData.eventId = 123;
    faultData.needKillProcess = false;
    faultData.appfreezeInfo = testValue;
    faultData.appRunningUniqueId = testValue;
    faultData.procStatm = testValue;
    faultData.isEnableMainThreadSample = false;
    uint64_t testTime = 12345;
    faultData.schedTime = testTime;
    faultData.detectTime = testTime;
    int32_t count = 123;
    faultData.appStatus = count;
    faultData.samplerStartTime = testTime;
    faultData.samplerFinishTime = testTime;
    faultData.samplerCount = count;
    faultData.pid = getpid();
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    EXPECT_EQ(faultData.errorObject.message, msgContent);
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.needKillProcess = true;
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    std::string ret = "AppfreezeInner_ChangeFaultDateInfo_003AppfreezeInner_ChangeFaultDateInfo_003";
    EXPECT_EQ(faultData.errorObject.message, ret);
    EXPECT_EQ(faultData.forceExit, true);
}

/**
 * @tc.number: AppfreezeInner_ChangeFaultDateInfo_004
 * @tc.name: ChangeFaultDateInfo
 * @tc.desc: Verify that function ChangeFaultDateInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ChangeFaultDateInfo_004, TestSize.Level1)
{
    FaultData faultData;
    std::string msgContent = "AppfreezeInner_ChangeFaultDateInfo_004";
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    appfreezeInner->ChangeFaultDateInfo(faultData, msgContent);
    EXPECT_TRUE(!faultData.errorObject.message.empty());
    EXPECT_TRUE(faultData.forceExit);
}

/**
 * @tc.number: AppfreezeInner_GetMainStackDump_001
 * @tc.name: GetMainStackDump
 * @tc.desc: Verify that function GetMainStackDump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetMainStackDump_001, TestSize.Level1)
{
    appfreezeInner->lastMainStack_ = "";
    int pid = -1;
    std::string ret = appfreezeInner->GetMainStackDump(pid);
    pid = getpid();
    appfreezeInner->GetMainStackDump(pid);
    pid = 1;
    appfreezeInner->GetMainStackDump(pid);
    EXPECT_TRUE(!ret.empty());
}

/**
 * @tc.number: AppfreezeInner_GetMainStackDump_002
 * @tc.name: GetMainStackDump
 * @tc.desc: Verify that function GetMainStackDump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetMainStackDump_002, TestSize.Level1)
{
    appfreezeInner->lastMainStack_ = "";
    int pid = getpid();
    std::string firstCall = appfreezeInner->GetMainStackDump(pid);
    std::string secondCall = appfreezeInner->GetMainStackDump(pid);
    EXPECT_EQ(firstCall, secondCall);
}

/**
 * @tc.number: AppfreezeInner_GetMainStackDump_003
 * @tc.name: GetMainStackDump
 * @tc.desc: Verify that function GetMainStackDump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetMainStackDump_003, TestSize.Level1)
{
    appfreezeInner->lastMainStack_ = "";
    int pid = 999999;
    std::string ret = appfreezeInner->GetMainStackDump(pid);
    EXPECT_TRUE(ret.empty());
    appfreezeInner->GetMainStackDump(pid);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function SetMainHandler.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_SetMainHandler_001, TestSize.Level1)
{
    std::shared_ptr<EventHandler> eventHandler;
    AppfreezeInner::SetMainHandler(eventHandler);
    AppfreezeInner::SetMainHandler(nullptr);
    std::shared_ptr<EventHandler> eventHandler1 = std::make_shared<EventHandler>();
    EXPECT_TRUE(eventHandler1 != nullptr);
    AppfreezeInner::SetMainHandler(eventHandler1);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function SetApplicationInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_SetApplicationInfo_001, TestSize.Level1)
{
    std::shared_ptr<ApplicationInfo> applicationInfo1;
    appfreezeInner->SetApplicationInfo(applicationInfo1);
    appfreezeInner->SetApplicationInfo(nullptr);
    std::shared_ptr<ApplicationInfo> applicationInfo = std::make_shared<ApplicationInfo>();
    EXPECT_TRUE(applicationInfo != nullptr);
    appfreezeInner->SetApplicationInfo(applicationInfo);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function IsHandleAppfreeze.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_IsHandleAppfreeze_001, TestSize.Level1)
{
    appfreezeInner->isAppDebug_ = true;
    bool ret = appfreezeInner->IsHandleAppfreeze();
    EXPECT_TRUE(!ret);
    appfreezeInner->isAppDebug_ = false;
    ret = appfreezeInner->IsHandleAppfreeze();
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function GetMainHandlerDump.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_GetMainHandlerDump_001, TestSize.Level1)
{
    std::string testValue = "appfreeze";
    std::string msgContent = testValue;
    appfreezeInner->GetMainHandlerDump(msgContent);
    bool ret = msgContent.find(testValue) != std::string::npos;
    EXPECT_TRUE(!ret);
    msgContent = "";
    appfreezeInner->GetMainHandlerDump(msgContent);
    ret = !msgContent.empty();
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function LogFormatHeapSize.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_LogFormat_001, TestSize.Level1)
{
    size_t totalSize = 0;
    size_t objectSize = 0;
    size_t sharedSize = 0;
    std::string ret = appfreezeInner->LogFormatHeapSize(totalSize, objectSize, sharedSize);
    std::string testValue = "HEAP_TOTAL_SIZE:0,HEAP_OBJECT_SIZE:0,HEAP_SHARED_SIZE:0";
    EXPECT_EQ(ret, testValue);
    ret = appfreezeInner->LogFormatHeapSize(totalSize, objectSize, sharedSize);
    totalSize = 1234;
    objectSize = 1234;
    sharedSize = 1234;
    ret = appfreezeInner->LogFormatHeapSize(totalSize, objectSize, sharedSize);
    testValue = "HEAP_TOTAL_SIZE:1234,HEAP_OBJECT_SIZE:1234,HEAP_SHARED_SIZE:1234";
    EXPECT_EQ(ret, testValue);
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function GetApplicationInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_GetApplicationInfo_001, TestSize.Level1)
{
    FaultData faultData;
    std::string testValue = "";
    faultData.errorObject.name = testValue;
    faultData.timeoutMarkers = testValue;
    appfreezeInner->GetApplicationInfo(faultData);
    EXPECT_TRUE(faultData.timeoutMarkers.empty());
}

/**
 * @tc.number: AppfreezeInnerTest
 * @tc.name: add test
 * @tc.desc: Verify that function GetApplicationInfo.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_GetApplicationInfo_002, TestSize.Level1)
{
    FaultData faultData;
    std::string testValue = "AppfreezeInnerTest_GetApplicationInfo_002";
    faultData.errorObject.name = testValue;
    faultData.timeoutMarkers = testValue;
    faultData.eventId = 123;
    faultData.needKillProcess = false;
    faultData.appfreezeInfo = testValue;
    faultData.appRunningUniqueId = testValue;
    faultData.procStatm = testValue;
    faultData.isEnableMainThreadSample = false;
    uint64_t testTime = 12345;
    faultData.schedTime = testTime;
    faultData.detectTime = testTime;
    int32_t count = 123;
    faultData.appStatus = count;
    faultData.samplerStartTime = testTime;
    faultData.samplerFinishTime = testTime;
    faultData.samplerCount = count;
    faultData.pid = getpid();
    appfreezeInner->GetApplicationInfo(faultData);
    EXPECT_TRUE(!faultData.timeoutMarkers.empty());
}

/**
* @tc.number: AppfreezeInnerTest
* @tc.name: add test
* @tc.desc: TransformHicollieFaultNumber Test.
*/
HWTEST_F(AppfreezeInnerTest, AppfreezeInnerTest_TransformHicollieFaultNumber_001, TestSize.Level1)
{
    const int businessInputBlockType = 7;
    int ret = appfreezeInner->TransformHicollieFaultNumber(AppFreezeType::BUSINESS_INPUT_BLOCK);
    EXPECT_EQ(ret, businessInputBlockType);
}

/**
 * @tc.number: AppfreezeInner_ReportLifeCycleAsAppfreeze_001
 * @tc.name: SetReportLifeCycleAsAppfreeze and GetReportLifeCycleAsAppfreeze
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ReportLifeCycleAsAppfreeze_001, TestSize.Level1)
{
    appfreezeInner->SetReportLifeCycleAsAppfreeze(true);
    EXPECT_TRUE(appfreezeInner->GetReportLifeCycleAsAppfreeze());
    appfreezeInner->SetReportLifeCycleAsAppfreeze(false);
    EXPECT_TRUE(!appfreezeInner->GetReportLifeCycleAsAppfreeze());
}

/**
 * @tc.number: AppfreezeInner_LogFormatGC_001
 * @tc.name: LogFormatGC
 * @tc.desc: Verify that function LogFormatGC.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_LogFormatGC_001, TestSize.Level1)
{
    panda::GCStatistic gCStatistic;
    gCStatistic.count = 10;
    gCStatistic.maxPause = 100;
    gCStatistic.minPause = 10;
    gCStatistic.averagePause = 50;
    gCStatistic.lastStartTime = 1000;
    gCStatistic.lastEndTime = 1100;
    gCStatistic.lastType = "test_type";
    std::string ret = appfreezeInner->LogFormatGC(gCStatistic);
    EXPECT_TRUE(!ret.empty());
    EXPECT_NE(ret.find("count:10"), std::string::npos);
    EXPECT_NE(ret.find("maxPause:100"), std::string::npos);
    EXPECT_NE(ret.find("minPause:10"), std::string::npos);
    EXPECT_NE(ret.find("averagePause:50"), std::string::npos);
    EXPECT_NE(ret.find("lastStartTime:1000"), std::string::npos);
    EXPECT_NE(ret.find("lastEndTime:1100"), std::string::npos);
    EXPECT_NE(ret.find("lastType:test_type"), std::string::npos);
}

/**
 * @tc.number: AppfreezeInner_ParseIOValue_001
 * @tc.name: ParseIOValue
 * @tc.desc: Verify that function ParseIOValue.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ParseIOValue_001, TestSize.Level1)
{
    appfreezeInner->GetProcessIOStr();
    std::string ioStr = "read_bytes: 1234\nwrite_bytes: 5678";
    std::string ret = appfreezeInner->ParseIOValue(ioStr);
    EXPECT_TRUE(!ret.empty());
    EXPECT_NE(ret.find("read_bytes"), std::string::npos);
    EXPECT_NE(ret.find("1234"), std::string::npos);
    EXPECT_NE(ret.find("write_bytes"), std::string::npos);
    EXPECT_NE(ret.find("5678"), std::string::npos);
}

/**
 * @tc.number: AppfreezeInner_ParseIOValue_002
 * @tc.name: ParseIOValue with empty string
 * @tc.desc: Verify that function ParseIOValue with empty string.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ParseIOValue_002, TestSize.Level1)
{
    std::string ioStr = "";
    std::string ret = appfreezeInner->ParseIOValue(ioStr);
    EXPECT_TRUE(ret.empty());
}

/**
 * @tc.number: AppfreezeInner_ParseIOValue_003
 * @tc.name: ParseIOValue with invalid format
 * @tc.desc: Verify that function ParseIOValue with invalid format.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ParseIOValue_003, TestSize.Level1)
{
    std::string ioStr = "invalid_line_without_colon\nanother_invalid_line";
    std::string ret = appfreezeInner->ParseIOValue(ioStr);
    EXPECT_TRUE(ret.empty());
}

/**
 * @tc.number: AppfreezeInner_ParseIOValue_004
 * @tc.name: ParseIOValue with empty lines
 * @tc.desc: Verify that function ParseIOValue with empty lines.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ParseIOValue_004, TestSize.Level1)
{
    std::string ioStr = "\n\nread_bytes: 1234\n\nwrite_bytes: 5678\n";
    std::string ret = appfreezeInner->ParseIOValue(ioStr);
    EXPECT_TRUE(!ret.empty());
}

/**
 * @tc.number: AppfreezeInner_GetProcessIOStr_001
 * @tc.name: GetProcessIOStr
 * @tc.desc: Verify that GetProcessIOStr returns non-empty parsed io info from /proc/self/io.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetProcessIOStr_001, TestSize.Level1)
{
    std::string ret = appfreezeInner->GetProcessIOStr();
    EXPECT_TRUE(appfreezeInner);
    if (!ret.empty()) {
        EXPECT_NE(ret.find(":"), std::string::npos);
    }
}

/**
 * @tc.number: AppfreezeInner_GetProcessIOStr_002
 * @tc.name: GetProcessIOStr repeated
 * @tc.desc: Verify repeated calls do not leak fd or trigger fdsan abort.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetProcessIOStr_002, TestSize.Level1)
{
    EXPECT_TRUE(appfreezeInner);
    for (int i = 0; i < 10; i++) {
        std::string ret = appfreezeInner->GetProcessIOStr();
        if (!ret.empty()) {
            EXPECT_NE(ret.find(":"), std::string::npos);
        }
    }
}

/**
 * @tc.number: AppfreezeInner_GetFreezeCurrentTime_001
 * @tc.name: GetFreezeCurrentTime
 * @tc.desc: Verify that function GetFreezeCurrentTime.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetFreezeCurrentTime_001, TestSize.Level1)
{
    int64_t time1 = appfreezeInner->GetFreezeCurrentTime();
    EXPECT_TRUE(time1 > 0);
    usleep(1000);
    int64_t time2 = appfreezeInner->GetFreezeCurrentTime();
    EXPECT_TRUE(time2 >= time1);
    EXPECT_TRUE(time2 - time1 < 10);
}

/**
 * @tc.number: AppfreezeInner_IsFreezeTimeInGCPeriod_001
 * @tc.name: IsFreezeTimeInGCPeriod
 * @tc.desc: Verify that function IsFreezeTimeInGCPeriod with valid period.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsFreezeTimeInGCPeriod_001, TestSize.Level1)
{
    uint64_t halfTime = 1000;
    uint64_t blockTime = 2000;
    uint64_t lastStartTime = 900;
    uint64_t lastEndTime = 100;
    bool ret = appfreezeInner->IsFreezeTimeInGCPeriod(halfTime, blockTime, lastStartTime, lastEndTime);
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInner_IsFreezeTimeInGCPeriod_002
 * @tc.name: IsFreezeTimeInGCPeriod with no overlap
 * @tc.desc: Verify that function IsFreezeTimeInGCPeriod
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsFreezeTimeInGCPeriod_002, TestSize.Level1)
{
    uint64_t halfTime = 1000;
    uint64_t blockTime = 2000;
    uint64_t lastStartTime = 3000;
    uint64_t lastEndTime = 4000;
    bool ret = appfreezeInner->IsFreezeTimeInGCPeriod(halfTime, blockTime, lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);
    ret = appfreezeInner->IsFreezeTimeInGCPeriod(0, 0, 0, 0);
    EXPECT_FALSE(ret);
}

/**
 * @tc.number: AppfreezeInner_IsFreezeTimeInGCPeriod_003
 * @tc.name: IsFreezeTimeInGCPeriod with invalid time range
 * @tc.desc: Verify that function IsFreezeTimeInGCPeriod.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsFreezeTimeInGCPeriod_003, TestSize.Level1)
{
    uint64_t halfTime = 2000;
    uint64_t blockTime = 1000;
    uint64_t lastStartTime = 900;
    uint64_t lastEndTime = 2100;
    bool ret = appfreezeInner->IsFreezeTimeInGCPeriod(halfTime, blockTime, lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);
}

/**
 * @tc.number: AppfreezeInner_IsFreezeTimeInGCPeriod_004
 * @tc.name: IsFreezeTimeInGCPeriod with invalid GC time range
 * @tc.desc: Verify that function IsFreezeTimeInGCPeriod with invalid GC time range.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsFreezeTimeInGCPeriod_004, TestSize.Level1)
{
    uint64_t halfTime = 1000;
    uint64_t blockTime = 2000;
    uint64_t lastStartTime = 2100;
    uint64_t lastEndTime = 900;
    bool ret = appfreezeInner->IsFreezeTimeInGCPeriod(halfTime, blockTime, lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);
}

/**
 * @tc.number: AppfreezeInner_CheckBlockInGC_001
 * @tc.name: CheckBlockInGC with THREAD_BLOCK_6S
 * @tc.desc: Verify that function CheckBlockInGC with THREAD_BLOCK_6S.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckBlockInGC_001, TestSize.Level1)
{
    uint64_t lastStartTime = 1000;
    uint64_t lastEndTime = 2000;
    bool ret = appfreezeInner->CheckBlockInGC(AppFreezeType::THREAD_BLOCK_3S, lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);

    // Simulate: THREAD_BLOCK_3S happened at (now - 100), THREAD_BLOCK_6S happens at now
    // GC period is [now - 200, now + 100], which contains [now - 100, now]
    uint64_t now = static_cast<uint64_t>(appfreezeInner->GetFreezeCurrentTime());
    appfreezeInner->threadBlock3STime_ = now - 100;
    lastEndTime = now - 400;
    lastStartTime = now - 200;
    ret = appfreezeInner->CheckBlockInGC(AppFreezeType::THREAD_BLOCK_6S, lastStartTime, lastEndTime);
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInner_CheckBlockInGC_003
 * @tc.name: CheckBlockInGC with LIFECYCLE_TIMEOUT
 * @tc.desc: Verify that function CheckBlockInGC with LIFECYCLE_TIMEOUT.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckBlockInGC_003, TestSize.Level1)
{
    uint64_t lastStartTime = 1000;
    uint64_t lastEndTime = 2000;
    bool ret = appfreezeInner->CheckBlockInGC(AppFreezeType::LIFECYCLE_HALF_TIMEOUT, lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);

    uint64_t now = static_cast<uint64_t>(appfreezeInner->GetFreezeCurrentTime());
    appfreezeInner->lifeCycleHalfTime_ = now - 100;
    lastEndTime = now - 400;
    lastStartTime = now - 200;
    ret = appfreezeInner->CheckBlockInGC(AppFreezeType::LIFECYCLE_TIMEOUT, lastStartTime, lastEndTime);
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInner_CheckBlockInGC_005
 * @tc.name: CheckBlockInGC with APP_INPUT_BLOCK
 * @tc.desc: Verify that function CheckBlockInGC with APP_INPUT_BLOCK.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckBlockInGC_005, TestSize.Level1)
{
    uint64_t now = static_cast<uint64_t>(appfreezeInner->GetFreezeCurrentTime());
    // GC period should contain the input block period [now - 8000, now]
    uint64_t lastStartTime = now - 10000;  // GC starts before input block
    uint64_t lastEndTime = now - 20000;     // GC ends after input block
    bool ret = appfreezeInner->CheckBlockInGC(AppFreezeType::APP_INPUT_BLOCK, lastStartTime, lastEndTime);
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInner_CheckBlockInGC_006
 * @tc.name: CheckBlockInGC with unknown fault name
 * @tc.desc: Verify that function CheckBlockInGC with unknown fault name.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckBlockInGC_006, TestSize.Level1)
{
    uint64_t lastStartTime = 1000;
    uint64_t lastEndTime = 2000;
    bool ret = appfreezeInner->CheckBlockInGC("UNKNOWN_FAULT", lastStartTime, lastEndTime);
    EXPECT_FALSE(ret);
}

/**
 * @tc.number: AppfreezeInner_CheckGCType_001
 * @tc.name: CheckGCType
 * @tc.desc: Verify that function CheckGCType.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckGCType_001, TestSize.Level1)
{
    bool ret = appfreezeInner->CheckGCType("Shared GC");
    EXPECT_FALSE(ret);
    ret = appfreezeInner->CheckGCType("OTHER");
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeInner_IsProcessDebug_001
 * @tc.name: IsProcessDebug
 * @tc.desc: Verify that function IsProcessDebug.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsProcessDebug_001, TestSize.Level1)
{
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "");
    int32_t pid = getpid();
    bool ret = appfreezeInner->IsProcessDebug(pid, "test_bundle");
    EXPECT_FALSE(ret);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "test_bundle");
    ret = appfreezeInner->IsProcessDebug(pid, "test_bundle");
    EXPECT_TRUE(ret);
    OHOS::system::SetParameter("hiviewdfx.appfreeze.filter_bundle_name", "");
}

/**
 * @tc.number: AppfreezeInner_GetBundleNameByApplication_001
 * @tc.name: GetBundleNameByApplication
 * @tc.desc: Verify that function GetBundleNameByApplication.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_GetBundleNameByApplication_001, TestSize.Level1)
{
    std::string bundleName = appfreezeInner->GetBundleNameByApplication();
    EXPECT_TRUE(bundleName.empty());
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    applicationInfo->bundleName = "test_bundle";
    appfreezeInner->SetApplicationInfo(applicationInfo);
    bundleName = appfreezeInner->GetBundleNameByApplication();
    EXPECT_EQ(bundleName, "test_bundle");
}

/**
 * @tc.number: AppfreezeInner_ChangeFaultDateInfo_LifecycleTimeout_001
 * @tc.name: ChangeFaultDateInfo lifecycle timeout logic
 * @tc.desc: Verify LIFECYCLE_HALF_TIMEOUT and LIFECYCLE_TIMEOUT reportLifecycleToFreeze logic.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ChangeFaultDateInfo_LifecycleTimeout_001, TestSize.Level1)
{
    appfreezeInner->SetReportLifeCycleAsAppfreeze(true);

    FaultData halfTimeoutData;
    halfTimeoutData.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    appfreezeInner->ChangeFaultDateInfo(halfTimeoutData, "test_half");
    EXPECT_TRUE(halfTimeoutData.reportLifecycleToFreeze);

    FaultData timeoutData;
    timeoutData.errorObject.name = AppFreezeType::LIFECYCLE_TIMEOUT;
    appfreezeInner->SetReportLifeCycleAsAppfreeze(false);
    appfreezeInner->ChangeFaultDateInfo(timeoutData, "test_timeout");
    EXPECT_TRUE(!timeoutData.reportLifecycleToFreeze);

    appfreezeInner->SetReportLifeCycleAsAppfreeze(true);
    FaultData timeoutTrue;
    timeoutTrue.errorObject.name = AppFreezeType::LIFECYCLE_TIMEOUT;
    appfreezeInner->ChangeFaultDateInfo(timeoutTrue, "test_get_report_true");
    EXPECT_TRUE(timeoutTrue.reportLifecycleToFreeze);
}

/**
 * @tc.number: AppfreezeInner_SetAppfreezeApplication_001
 * @tc.name: SetAppfreezeApplication
 * @tc.desc: Verify that SetAppfreezeApplication works correctly.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_SetAppfreezeApplication_001, TestSize.Level1)
{
    appfreezeInner->application_ = nullptr;
    appfreezeInner->SetAppfreezeApplication(nullptr);
    EXPECT_TRUE(appfreezeInner->application_ == nullptr);

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    EXPECT_TRUE(application != nullptr);
    appfreezeInner->SetAppfreezeApplication(application);
    EXPECT_TRUE(appfreezeInner->application_ != nullptr);
    EXPECT_TRUE(appfreezeInner->application_ == application);

    appfreezeInner->application_ = nullptr;
}

/**
 * @tc.number: AppfreezeInner_IsAsanEnabled_001
 * @tc.name: IsAsanEnabled
 * @tc.desc: Verify that IsAsanEnabled returns false when applicationInfo is nullptr.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsAsanEnabled_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_IsAsanEnabled_001 start";
    appfreezeInner->applicationInfo_.reset();
    bool ret = appfreezeInner->IsAsanEnabled();
    EXPECT_EQ(ret, false);
    GTEST_LOG_(INFO) << "AppfreezeInner_IsAsanEnabled_001 end";
}

/**
 * @tc.number: AppfreezeInner_IsAsanEnabled_002
 * @tc.name: IsAsanEnabled
 * @tc.desc: Verify that IsAsanEnabled returns true when asanEnabled is true.
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_IsAsanEnabled_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_IsAsanEnabled_002 start";
    auto applicationInfo = std::make_shared<ApplicationInfo>();
    applicationInfo->asanEnabled = true;
    applicationInfo->hwasanEnabled = false;
    applicationInfo->tsanEnabled = false;
    appfreezeInner->SetApplicationInfo(applicationInfo);
    bool ret = appfreezeInner->IsAsanEnabled();
    EXPECT_EQ(ret, true);
    GTEST_LOG_(INFO) << "AppfreezeInner_IsAsanEnabled_002 end";
}

/**
 * @tc.name: AppfreezeInner_CheckMainFreezeCallback_001
 * @tc.desc: Verify non-6S/non-INPUT_BLOCK events are always admitted.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckMainFreezeCallback_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_001 start";
    appfreezeInner->mainFreezeCallbackTime_ = std::chrono::steady_clock::time_point::min();
    appfreezeInner->mainFreezeRecoveryTime_ = std::chrono::steady_clock::time_point::min();
    auto now = std::chrono::steady_clock::now();
    EXPECT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::THREAD_BLOCK_3S, now, true));
    EXPECT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::LIFECYCLE_TIMEOUT, now, true));
    EXPECT_EQ(appfreezeInner->mainFreezeCallbackTime_, std::chrono::steady_clock::time_point::min());
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_001 end";
}

/**
 * @tc.name: AppfreezeInner_CheckMainFreezeCallback_002
 * @tc.desc: Verify first 6S with startProcessing=true is admitted and consumes the callback.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckMainFreezeCallback_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_002 start";
    appfreezeInner->mainFreezeCallbackTime_ = std::chrono::steady_clock::time_point::min();
    appfreezeInner->mainFreezeRecoveryTime_ = std::chrono::steady_clock::time_point::min();
    auto now = std::chrono::steady_clock::now();
    EXPECT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::THREAD_BLOCK_6S, now, true));
    EXPECT_NE(appfreezeInner->mainFreezeCallbackTime_, std::chrono::steady_clock::time_point::min());
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_002 end";
}

/**
 * @tc.name: AppfreezeInner_CheckMainFreezeCallback_003
 * @tc.desc: Verify startProcessing=false does not consume the callback opportunity.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_CheckMainFreezeCallback_003, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_003 start";
    appfreezeInner->mainFreezeCallbackTime_ = std::chrono::steady_clock::time_point::min();
    appfreezeInner->mainFreezeRecoveryTime_ = std::chrono::steady_clock::time_point::min();
    auto now = std::chrono::steady_clock::now();
    EXPECT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::APP_INPUT_BLOCK, now, false));
    EXPECT_EQ(appfreezeInner->mainFreezeCallbackTime_, std::chrono::steady_clock::time_point::min());
    GTEST_LOG_(INFO) << "AppfreezeInner_CheckMainFreezeCallback_003 end";
}

/**
 * @tc.name: AppfreezeInner_ResetMainFreezeCallback_001
 * @tc.desc: Verify ResetMainFreezeCallback allows subsequent callbacks after reset.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ResetMainFreezeCallback_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeCallback_001 start";
    appfreezeInner->mainFreezeCallbackTime_ = std::chrono::steady_clock::time_point::min();
    appfreezeInner->mainFreezeRecoveryTime_ = std::chrono::steady_clock::time_point::min();
    auto now = std::chrono::steady_clock::now();
    ASSERT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::THREAD_BLOCK_6S, now, true));
    ASSERT_FALSE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::THREAD_BLOCK_6S,
        std::chrono::steady_clock::now(), true));
    appfreezeInner->ResetMainFreezeCallback();
    auto afterReset = std::chrono::steady_clock::now();
    EXPECT_TRUE(appfreezeInner->CheckMainFreezeCallback(AppFreezeType::THREAD_BLOCK_6S, afterReset, true));
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeCallback_001 end";
}

/**
 * @tc.name: AppfreezeInner_SetThreadBlockDetectTime_001
 * @tc.desc: Verify SetThreadBlockDetectTime sets detectTime and deduplicates 3S half events.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_SetThreadBlockDetectTime_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_SetThreadBlockDetectTime_001 start";
    appfreezeInner->mainFreezeHalfDetectTime_ = 0;
    FaultData fault;
    fault.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    appfreezeInner->SetThreadBlockDetectTime(fault, 1000);
    EXPECT_EQ(fault.detectTime, 1000u);
    EXPECT_EQ(appfreezeInner->mainFreezeHalfDetectTime_, 1000u);
    FaultData second;
    second.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    appfreezeInner->SetThreadBlockDetectTime(second, 2000);
    EXPECT_EQ(second.detectTime, 1000u);
    GTEST_LOG_(INFO) << "AppfreezeInner_SetThreadBlockDetectTime_001 end";
}

/**
 * @tc.name: AppfreezeInner_SetThreadBlockDetectTime_002
 * @tc.desc: Verify SetThreadBlockDetectTime does not deduplicate non-3S events.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_SetThreadBlockDetectTime_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_SetThreadBlockDetectTime_002 start";
    appfreezeInner->mainFreezeHalfDetectTime_ = 0;
    FaultData fault;
    fault.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    appfreezeInner->SetThreadBlockDetectTime(fault, 5000);
    EXPECT_EQ(fault.detectTime, 5000u);
    EXPECT_EQ(appfreezeInner->mainFreezeHalfDetectTime_, 0u);
    GTEST_LOG_(INFO) << "AppfreezeInner_SetThreadBlockDetectTime_002 end";
}

/**
 * @tc.name: AppfreezeInner_ResetMainFreezeHalfDetectTime_001
 * @tc.desc: Verify ResetMainFreezeHalfDetectTime sets mainFreezeHalfDetectTime_ to 0.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ResetMainFreezeHalfDetectTime_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeHalfDetectTime_001 start";
    appfreezeInner->mainFreezeHalfDetectTime_ = 12345;
    EXPECT_NE(appfreezeInner->mainFreezeHalfDetectTime_, 0u);
    appfreezeInner->ResetMainFreezeHalfDetectTime();
    EXPECT_EQ(appfreezeInner->mainFreezeHalfDetectTime_, 0u);
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeHalfDetectTime_001 end";
}

/**
 * @tc.name: AppfreezeInner_ResetMainFreezeHalfDetectTime_002
 * @tc.desc: Verify ResetMainFreezeHalfDetectTime is idempotent when already 0.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ResetMainFreezeHalfDetectTime_002, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeHalfDetectTime_002 start";
    appfreezeInner->mainFreezeHalfDetectTime_ = 0;
    appfreezeInner->ResetMainFreezeHalfDetectTime();
    EXPECT_EQ(appfreezeInner->mainFreezeHalfDetectTime_, 0u);
    GTEST_LOG_(INFO) << "AppfreezeInner_ResetMainFreezeHalfDetectTime_002 end";
}

/**
 * @tc.name: AppfreezeInner_ThreadBlock_ForegroundSnapshot_001
 * @tc.desc: Verify ThreadBlock sets isInForeground matching isInBackground=false.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ThreadBlock_ForegroundSnapshot_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_ThreadBlock_ForegroundSnapshot_001 start";
    std::atomic_bool isSixSecondEvent = false;
    appfreezeInner->isInForeground_ = false;
    appfreezeInner->ThreadBlock(isSixSecondEvent, 0, 0, false);
    EXPECT_TRUE(appfreezeInner->isInForeground_);
    GTEST_LOG_(INFO) << "AppfreezeInner_ThreadBlock_ForegroundSnapshot_001 end";
}

/**
 * @tc.name: AppfreezeInner_ThreadBlock_BackgroundSnapshot_001
 * @tc.desc: Verify ThreadBlock sets isInForeground=false when isInBackground=true.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeInnerTest, AppfreezeInner_ThreadBlock_BackgroundSnapshot_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "AppfreezeInner_ThreadBlock_BackgroundSnapshot_001 start";
    std::atomic_bool isSixSecondEvent = false;
    appfreezeInner->isInForeground_ = true;
    appfreezeInner->ThreadBlock(isSixSecondEvent, 0, 0, true);
    EXPECT_FALSE(appfreezeInner->isInForeground_);
    GTEST_LOG_(INFO) << "AppfreezeInner_ThreadBlock_BackgroundSnapshot_001 end";
}

}  // namespace AppExecFwk
}  // namespace OHOS
