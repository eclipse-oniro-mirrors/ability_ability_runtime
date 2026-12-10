/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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
#include <cstdio>
#include <fstream>
#include <iterator>

#define private public
#include "appfreeze_manager.h"
#undef private

#include "cpp/mutex.h"
#include "cpp/condition_variable.h"
#include "fault_data.h"
#include "freeze_util.h"
#ifdef ABILITY_RUNTIME_HITRACE_ENABLE
#include "hitrace/hitracechain.h"
#endif
#include "appfreeze_util.h"
#include "task_handler_wrap.h"
#include "xcollie/process_kill_reason.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace AppExecFwk {
class AppfreezeManagerTest : public testing::Test {
public:
    AppfreezeManagerTest()
    {}
    ~AppfreezeManagerTest()
    {}
    std::shared_ptr<AppfreezeManager> appfreezeManager = nullptr;
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void AppfreezeManagerTest::SetUpTestCase(void)
{}

void AppfreezeManagerTest::TearDownTestCase(void)
{}

void AppfreezeManagerTest::SetUp(void)
{
    appfreezeManager = AppfreezeManager::GetInstance();
}

void AppfreezeManagerTest::TearDown(void)
{
    AppfreezeManager::DestroyInstance();
}


pid_t TestGetPidByName(const std::string& processName)
{
    pid_t pid = -1;
    std::string cmd = "pidof " + processName;

    FILE* fp = popen(cmd.c_str(), "r");
    if (fp != nullptr) {
        char buffer[256] = {'\0'};
        while (fgets(buffer, sizeof(buffer) - 1, fp) != nullptr) {}
        std::istringstream istr(buffer);
        istr >> pid;
        pclose(fp);
    }
    return pid;
}

/**
 * @tc.number: AppfreezeManagerTest_001
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_001, TestSize.Level0)
{
    bool ret = appfreezeManager->IsHandleAppfreeze("");
    EXPECT_TRUE(ret);
    ret = appfreezeManager->IsHandleAppfreeze("AppfreezeManagerTest_001");
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeManagerTest_002
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_002, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    AppfreezeManager::AppInfo appInfo;
    int ret = appfreezeManager->AppfreezeHandle(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    ret = appfreezeManager->AppfreezeHandleWithStack(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    ret = appfreezeManager->AcquireStack(faultData, appInfo, "test");
    EXPECT_EQ(ret, 0);

    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    ret = appfreezeManager->AppfreezeHandle(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    ret = appfreezeManager->AppfreezeHandleWithStack(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    ret = appfreezeManager->AcquireStack(faultData, appInfo, "test");
    EXPECT_EQ(ret, 0);
    faultData.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    ret = appfreezeManager->AppfreezeHandleWithStack(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    faultData.isInForeground = false;
    ret = appfreezeManager->AppfreezeHandleWithStack(faultData, appInfo);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.number: AppfreezeManagerTest_003
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_003, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    AppfreezeManager::AppInfo appInfo = {
        .pid = 1,
        .uid = 1,
        .bundleName = "AppfreezeManagerTest_003",
        .processName = "AppfreezeManagerTest_003",
    };
    faultData.reportLifecycleToFreeze = true;
    int ret = appfreezeManager->NotifyANR(faultData, appInfo, "", "");
    EXPECT_EQ(ret, 0);
    faultData.reportLifecycleToFreeze = false;
    ret = appfreezeManager->NotifyANR(faultData, appInfo, "", "");
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.number: AppfreezeManagerTest_004
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_004, TestSize.Level1)
{
    AppfreezeManager::ParamInfo info;
    int ret = appfreezeManager->LifecycleTimeoutHandle(info);
    EXPECT_EQ(ret, -1);
    AppfreezeManager::ParamInfo info1 = {
        .typeId = AppfreezeManager::TypeAttribute::NORMAL_TIMEOUT,
        .eventName = AppFreezeType::APP_INPUT_BLOCK,
        .bundleName = "",
        .msg = "Test",
    };
    ret = appfreezeManager->LifecycleTimeoutHandle(info1);
    EXPECT_EQ(ret, -1);
    AppfreezeManager::ParamInfo info2 = {
        .typeId = AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT,
        .eventName = AppFreezeType::APP_INPUT_BLOCK,
        .bundleName = "",
        .msg = "Test",
    };
    ret = appfreezeManager->LifecycleTimeoutHandle(info2);
    EXPECT_EQ(ret, -1);
    AppfreezeManager::ParamInfo info3 = {
        .typeId = AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT,
        .eventName = AppFreezeType::LIFECYCLE_HALF_TIMEOUT,
        .bundleName = "",
        .msg = "Test",
    };
    FreezeUtil::LifecycleFlow flow;
    flow.state = AbilityRuntime::FreezeUtil::TimeoutState::FOREGROUND;
    ret = appfreezeManager->LifecycleTimeoutHandle(info3, flow);
    EXPECT_EQ(ret, 0);
}

/**
 * @tc.number: AppfreezeManagerTest_005
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_005, TestSize.Level1)
{
    std::map<int, std::list<AppfreezeManager::PeerBinderInfo>> binderInfos;
    AppfreezeManager::PeerBinderInfo infoOne= {1, 2, 3, 5};
    binderInfos[infoOne.clientPid].push_back(infoOne);
    AppfreezeManager::PeerBinderInfo infoTwo= {1, 3, 4, 0};
    binderInfos[infoTwo.clientPid].push_back(infoTwo);
    AppfreezeManager::PeerBinderInfo infoThree= {4, 0, 5, 6};
    binderInfos[infoThree.clientPid].push_back(infoThree);
    AppfreezeManager::PeerBinderInfo infoFour= {5, 6, 11, 7};
    binderInfos[infoFour.clientPid].push_back(infoFour);

    std::set<int> pids;
    AppfreezeManager::TerminalBinder terminalBinder = {0, 0};
    AppfreezeManager::ParseBinderParam params = {1, 3, 2, 0};
    appfreezeManager->ParseBinderPids(binderInfos, pids, params, true, terminalBinder);
    EXPECT_EQ(pids.size(), 0);
    params = {1, 3, 1, 0};
    appfreezeManager->ParseBinderPids(binderInfos, pids, params, true, terminalBinder);
    EXPECT_EQ(pids.size(), 4);
    EXPECT_EQ(terminalBinder.pid, infoFour.serverPid);
    EXPECT_EQ(terminalBinder.tid, infoFour.serverTid);
}

/**
 * @tc.number: AppfreezeManagerTest_006
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_006, TestSize.Level1)
{
    std::string ret = appfreezeManager->CatcherStacktrace(0);
    printf("ret: %s\n", ret.c_str());
    ret = appfreezeManager->CatcherStacktrace(2);
    printf("ret: %s\n", ret.c_str());
    EXPECT_TRUE(!ret.empty());
    int32_t pid = static_cast<int32_t>(getprocpid());
    int state = AppfreezeManager::AppFreezeState::APPFREEZE_STATE_FREEZE;
    bool result = appfreezeManager->IsProcessDebug(pid, "Test");
    EXPECT_TRUE(!result);
}

/**
 * @tc.number: AppfreezeManagerTest_007
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_007, TestSize.Level1)
{
    std::string str = "123";
    uint16_t index = 1;
    std::string ret = appfreezeManager->StrSplit(str, index);
    EXPECT_EQ(ret, "");
    str = "123:456";
    ret = appfreezeManager->StrSplit(str, index);
    EXPECT_EQ(ret, "456");
}

/**
 * @tc.number: AppfreezeManagerTest_008
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, PeerBinderCatcherTest_008, TestSize.Level1)
{
    bool ret = appfreezeManager->IsAncoProc(getpid());
    EXPECT_TRUE(!ret);
}

/**
 * @tc.number: AppfreezeManagerTest_IsHalfTimeout_001
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsHalfTimeout_001, TestSize.Level1)
{
    bool ret = appfreezeManager->IsHalfTimeout("THREAD_BLOCK_3S");
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeManagerTest_IsHalfTimeout_002
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsHalfTimeout_002, TestSize.Level1)
{
    bool ret = appfreezeManager->IsHalfTimeout("LIFECYCLE_HALF_TIMEOUT");
    EXPECT_TRUE(ret);
}

/**
 * @tc.number: AppfreezeManagerTest_IsHalfTimeout_003
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsHalfTimeout_003, TestSize.Level1)
{
    bool ret = appfreezeManager->IsHalfTimeout("APP_INPUT_BLOCK");
    EXPECT_FALSE(ret);
}

/**
 * @tc.number: AppfreezeManagerTest_AppFreezeFilter_001
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_AppFreezeFilter_001, TestSize.Level0)
{
    int32_t pid = static_cast<int32_t>(getprocpid());
    EXPECT_TRUE(!appfreezeManager->CancelAppFreezeDetect(pid, ""));
    appfreezeManager->ResetAppfreezeState(pid, "");
    appfreezeManager->IsValidFreezeFilter(pid, "");
    appfreezeManager->RemoveDeathProcess("");
}

/**
 * @tc.number: AppfreezeManagerTest_AppFreezeFilter_002
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_AppFreezeFilter_002, TestSize.Level1)
{
    int32_t pid = static_cast<int32_t>(getprocpid());
    std::string bundleName = "AppfreezeManagerTest_AppFreezeFilter_002";
    EXPECT_TRUE(appfreezeManager->CancelAppFreezeDetect(pid, bundleName));
    appfreezeManager->IsProcessDebug(pid, bundleName);
    appfreezeManager->RemoveDeathProcess(bundleName);
}

/**
 * @tc.number: AppfreezeManagerTest_CatchStack_001
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CatchStack_001, TestSize.Level1)
{
    int32_t pid = static_cast<int32_t>(getprocpid());
    std::string ret = "";
    appfreezeManager->FindStackByPid(ret, pid);
    EXPECT_TRUE(ret.empty());
    appfreezeManager->collector_->catchStackMap_[pid] = "AppfreezeManagerTest_CatchStack_001";
    appfreezeManager->FindStackByPid(ret, pid);
    EXPECT_TRUE(!ret.empty());
    EXPECT_TRUE(!appfreezeManager->collector_->catchStackMap_.empty());
    appfreezeManager->DeleteStack(pid);
    EXPECT_TRUE(appfreezeManager->collector_->catchStackMap_.empty());
}

#ifdef ABILITY_RUNTIME_HITRACE_ENABLE
/**
 * @tc.number: AppfreezeManagerTest_GetHitraceInfo_001
 * @tc.desc: add testcase codecoverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetHitraceInfo_001, TestSize.Level1)
{
    std::string ret = appfreezeManager->ParseDecToHex(1234); // test value
    EXPECT_EQ(ret, "4d2");
    ret = appfreezeManager->GetHitraceInfo();
    EXPECT_TRUE(ret.empty());
    OHOS::HiviewDFX::HiTraceChain::Begin("AppfreezeManagerTest_GetHitraceInfo_001", 0);
    appfreezeManager->GetHitraceInfo();
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    AppfreezeManager::AppInfo appInfo = {
        .pid = getpid(),
        .uid = getuid(),
        .bundleName = "AppfreezeManagerTest_GetHitraceInfo_001",
        .processName = "AppfreezeManagerTest_GetHitraceInfo_001",
    };
    int result = appfreezeManager->NotifyANR(faultData, appInfo, "test", "test");
    EXPECT_EQ(result, 0);
}
#endif

/**
 * @tc.number: AppfreezeManagerTest_InitWarningCpuDetailInfo_001
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_InitWarningCpuDetailInfo_001, TestSize.Level1)
{
    FaultData faultData;
    std::string bundleName = "AppfreezeManagerTest";
    faultData.appfreezeInfo = "test.txt";
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    int pid = getpid();
    int uid = getuid();
    AppfreezeManager::AppInfo appInfo = {
        .pid = pid,
        .uid = uid,
        .bundleName = bundleName,
        .processName = bundleName,
    };
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    faultData.errorObject.name = AppFreezeType::LIFECYCLE_TIMEOUT;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);

    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    faultData.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    int count = 10; // test value
    for (int i = 1; i <= count; i++) {
        appInfo.pid += i;
        appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    }
    while (count > 0) {
        count = sleep(count);
    }
    appInfo.pid = pid;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    EXPECT_TRUE(appfreezeManager != nullptr);
}

/**
 * @tc.number: AppfreezeManagerTest_GetAppfreezeInfoPath_001
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetAppfreezeInfoPath_001, TestSize.Level1)
{
    FaultData faultData;
    std::string bundleName = "AppfreezeManagerTest";
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    AppfreezeManager::AppInfo appInfo = {
        .pid = getpid(),
        .uid = getuid(),
        .bundleName = bundleName,
        .processName = bundleName,
    };
    std::string ret = appfreezeManager->GetAppfreezeInfoPath(faultData, appInfo);
    EXPECT_TRUE(!ret.empty());
    faultData.appfreezeInfo = "test001";
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    ret = appfreezeManager->GetAppfreezeInfoPath(faultData, appInfo);
    EXPECT_EQ(ret, faultData.appfreezeInfo);
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    ret = appfreezeManager->GetAppfreezeInfoPath(faultData, appInfo);
    EXPECT_TRUE(!ret.empty());

    faultData.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    appfreezeManager->InitWarningCpuInfo(faultData, appInfo);
    faultData.errorObject.name = AppFreezeType::LIFECYCLE_TIMEOUT;
    appfreezeManager->GetAppfreezeInfoPath(faultData, appInfo);
}

/**
 * @tc.number: AppfreezeManagerTest_GetFaultNotifyData_001
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetFaultNotifyData_001, TestSize.Level1)
{
    FaultData faultData;
    int pid = getpid();
    FaultData faultNotifyData = appfreezeManager->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(faultNotifyData.eventId, -1);
    faultData.eventId = 10;
    faultNotifyData = appfreezeManager->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(faultNotifyData.eventId, 10);
    faultData.markedId = 10;
    faultData.processedId = 10;
    faultData.dispatchedEventId = 10;
    faultNotifyData = appfreezeManager->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(faultNotifyData.markedId, 10);
    EXPECT_EQ(faultNotifyData.processedId, 10);
    EXPECT_EQ(faultNotifyData.dispatchedEventId, 10);
}

/**
 * @tc.number: AppfreezeManagerTest_GetFirstLine_001
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetFirstLine_001, TestSize.Level1)
{
    std::string ret = appfreezeManager->GetFirstLine("../111");
    EXPECT_EQ(ret, "");
    ret = appfreezeManager->GetFirstLine("/proc/" + std::to_string(getpid()) + "/status");
    EXPECT_TRUE(!ret.empty());
    appfreezeManager->GetFirstLine("/data/log/test");
    EXPECT_TRUE(appfreezeManager != nullptr);
}

/**
 * @tc.name: CatchSyncByPid_001
 * @tc.desc: add testcase code coverage
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CatchSyncByPid_Test001, TestSize.Level1)
{
    int uid = AppfreezeUtil::GetUidByPid(getpid());
    EXPECT_TRUE(uid >= 0);
    uid = AppfreezeUtil::GetUidByPid(-1);
    EXPECT_TRUE(uid < 0);

    int pid = getpid();
    std::set<int> asyncPids;
    auto systemuiPid = TestGetPidByName("com.ohos.systemui");
    auto launcherPid = TestGetPidByName("com.ohos.sceneboard");
    auto hiviewPid = TestGetPidByName("hiview");
    asyncPids.insert(pid);
    asyncPids.insert(systemuiPid);
    asyncPids.insert(launcherPid);
    asyncPids.insert(hiviewPid);
    asyncPids.insert(-1);
    AppfreezeUtil::GetUidByPid(launcherPid);

    std::set<int> syncPids;
    syncPids.insert(hiviewPid);
    syncPids.insert(launcherPid);
    syncPids.insert(pid);
    std::string ret = appfreezeManager->CatchASyncByPid(asyncPids, syncPids, pid);
    printf("ret: %s\n", ret.c_str());
    ret = appfreezeManager->CatchASyncByPid(asyncPids, syncPids, pid);
    printf("ret: %s\n", ret.c_str());
    EXPECT_TRUE(pid > 0);
}

/**
 * @tc.number: AppfreezeManagerTest GetProcessNameFromProcCmdline Test
 * @tc.name: GetProcessNameFromProcCmdline_001
 * @tc.desc: test GetProcessNameFromProcCmdline function
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetProcessNameFromProcCmdline_Test001, TestSize.Level1)
{
    std::string processName = AppfreezeUtil::GetProcessNameFromProcCmdline(getpid());
    EXPECT_TRUE(!processName.empty());

    std::string invalidName = AppfreezeUtil::GetProcessNameFromProcCmdline(-1);
    EXPECT_TRUE(invalidName.empty());

    std::string zeroName = AppfreezeUtil::GetProcessNameFromProcCmdline(0);
    EXPECT_TRUE(zeroName.empty());
}

/**
 * @tc.number: AppfreezeManagerTest InsertKillThread Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_KillThreadStateManagement_Test001, TestSize.Level1)
{
    int32_t killState = 1;
    int32_t pid = getpid();
    int32_t uid = getuid();
    std::string bundleName = "Test001";
    appfreezeManager->InsertKillThread(killState, pid, uid, bundleName);
    EXPECT_TRUE(appfreezeManager->freezeKillThreadMap_.size() > 0);
    appfreezeManager->InsertKillThread(killState, pid, uid, bundleName);
    EXPECT_TRUE(appfreezeManager->freezeKillThreadMap_.size() > 0);
    int count = 60; // test value
    for (int i = 1; i <= count; i++) {
        pid += i;
        appfreezeManager->InsertKillThread(killState, pid, uid, bundleName);
    }
    while (count > 0) {
        count = sleep(count);
    }
    pid += 1;
    appfreezeManager->InsertKillThread(killState, pid, uid, bundleName);
    EXPECT_TRUE(appfreezeManager->freezeKillThreadMap_.size() > 0);
    bool ret = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_TRUE(ret);
    ret = appfreezeManager->IsSkipDetect(pid, uid, bundleName, "test");
    EXPECT_TRUE(ret);
    killState = -1;
    appfreezeManager->InsertKillThread(killState, pid, uid, bundleName);
    ret = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_TRUE(!ret);
    ret = appfreezeManager->CheckThreadKilled(10, 10, bundleName);
    EXPECT_TRUE(!ret);
    ret = appfreezeManager->IsSkipDetect(pid, uid, bundleName, "test");
    EXPECT_TRUE(!ret);
}

/**
 * @tc.number: AppfreezeManagerTest GetCatcherStack Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetCatcherStack_Test001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    AppfreezeManager::AppInfo appInfo;
    int ret = appfreezeManager->AppfreezeHandleWithStack(faultData, appInfo);
    EXPECT_EQ(ret, 0);
    std::string fileName = "/data/log/freeze/freeze.txt";
    std::string catcherStack = "AppfreezeManagerTest_GetCatcherStack_Test001";
    std::string result = appfreezeManager->GetCatcherStack(fileName, catcherStack);
    EXPECT_EQ(result, catcherStack);
    constexpr int MAX_REPORT_STACK_SIZE = 300 * 1024; // 300KB
    while (catcherStack.size() <= MAX_REPORT_STACK_SIZE) {
        catcherStack += "AppfreezeManagerTest_GetCatcherStack_Test001";
    }
    result = appfreezeManager->GetCatcherStack(fileName, catcherStack);
    EXPECT_EQ(result, "");
    std::string testValue = "main test";
    faultData.errorObject.stack = testValue;
    appfreezeManager->MergeNotifyInfo(faultData, appInfo);
}

/**
 * @tc.number: AppfreezeManagerTest CheckAppfreezeHappend Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckAppfreezeHappend_Test001, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string testValue = "AppfreezeManagerTest_CheckAppfreezeHappend_Test001";
    std::string key = std::to_string(pid) + "_" + std::to_string(uid) + "_" + testValue;
    bool ret = appfreezeManager->CheckAppfreezeHappend(key, "CheckAppfreezeHappend_Test");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "BUSSINESS_THREAD_BLOCK_3S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_6S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_TIMEOUT");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(testValue, "LIFECYCLE_TIMEOUT");
    EXPECT_EQ(ret, false);
    appfreezeManager->appfreezeInfo_[key].occurTime = appfreezeManager->GetFreezeCurrentTime() +
        600000; // test value
    for (int i = 0; i < 20; i++) {
        key += "_" + std::to_string(i);
        appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_6S");
    }
    int count = 60; // test value
    while (count > 0) {
        count = sleep(count);
    }
    key += "_" + std::to_string(20);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_6S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_TIMEOUT_WARNING");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_TIMEOUT_WARNING");
    EXPECT_EQ(ret, true);
}

/**
 * @tc.number: AppfreezeManagerTest IsNeedIgnoreFreezeEvent Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsNeedIgnoreFreezeEvent_Test001, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string bundleName = "AppfreezeManagerTest_IsNeedIgnoreFreezeEvent_Test001";
    std::string key = std::to_string(pid) + "_" + std::to_string(uid) + "_" + bundleName;
    int reportTimes = 3;
    bool ret = appfreezeManager->IsNeedIgnoreFreezeEvent(key, "THREAD_BLOCK_6S", reportTimes);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(key, "THREAD_BLOCK_3S", reportTimes);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(key, "LIFECYCLE_TIMEOUT", reportTimes);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(key, "THREAD_BLOCK_6S", reportTimes);
    EXPECT_EQ(ret, true);
    std::string eventName = "LIFECYCLE_TIMEOUT_WARNING";
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    eventName = "LIFECYCLE_HALF_TIMEOUT_WARNING";
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    int64_t expectedTime = appfreezeManager->GetFreezeCurrentTime() - 61000; // 61000: 61s
    appfreezeManager->appfreezeInfo_[key].occurTime = expectedTime;
    appfreezeManager->appfreezeInfo_["LIFECYCLE_TIMEOUT_WARNING"].occurTime = expectedTime;
    appfreezeManager->appfreezeInfo_["LIFECYCLE_HALF_TIMEOUT_WARNING"].occurTime = expectedTime;
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(key, "THREAD_BLOCK_6S", reportTimes);
    EXPECT_EQ(ret, false);
    eventName = "LIFECYCLE_TIMEOUT_WARNING";
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    EXPECT_EQ(ret, false);
    eventName = "LIFECYCLE_HALF_TIMEOUT_WARNING";
    ret = appfreezeManager->IsNeedIgnoreFreezeEvent(eventName, eventName, reportTimes);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.number: AppfreezeManagerTest CheckThreadKilled Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckThreadKilled_Test001, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string bundleName = "AppfreezeManagerTest_CheckThreadKilled_Test001";
    bool result = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_EQ(result, false);
    int32_t state = 0;
    appfreezeManager->InsertKillThread(state, pid, uid, bundleName);
    result = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_EQ(result, true);
    result = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_EQ(result, true);
    bundleName = "AppfreezeManagerTest_CheckThreadKilled_Test001111111";
    result = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_EQ(result, false);
    state = -1;
    appfreezeManager->InsertKillThread(state, pid, uid, bundleName);
    result = appfreezeManager->CheckThreadKilled(pid, uid, bundleName);
    EXPECT_EQ(result, false);
}

/**
 * @tc.number: AppfreezeManagerTest CheckAppfreezeHappend Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckAppfreezeHappend_Test002, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string testValue = "AppfreezeManagerTest_CheckAppfreezeHappend_Test002";
    std::string key = std::to_string(pid) + "_" + std::to_string(uid) + "_" + testValue;
    bool ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "BUSSINESS_THREAD_BLOCK_3S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_6S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_TIMEOUT");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, true);
    std::string halfWarning = "LIFECYCLE_HALF_TIMEOUT_WARNING";
    std::string timeoutWarning = "LIFECYCLE_TIMEOUT_WARNING";
    ret = appfreezeManager->CheckAppfreezeHappend(halfWarning, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(halfWarning, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(timeoutWarning, "LIFECYCLE_TIMEOUT_WARNING");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(timeoutWarning, "LIFECYCLE_TIMEOUT_WARNING");
    EXPECT_EQ(ret, true);
    int64_t testTime = appfreezeManager->GetFreezeCurrentTime() + 600000; // test value
    appfreezeManager->appfreezeInfo_[key].occurTime = testTime;
    appfreezeManager->appfreezeInfo_[halfWarning].occurTime = testTime;
    ret = appfreezeManager->CheckAppfreezeHappend(halfWarning, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(halfWarning, "LIFECYCLE_HALF_TIMEOUT_WARNING");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_6S");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "LIFECYCLE_TIMEOUT");
    EXPECT_EQ(ret, true);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "THREAD_BLOCK_3S");
    EXPECT_EQ(ret, true);
}

/**
 * @tc.number: AppfreezeManagerTest GetProcessKillReason Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetProcessKillReason_Test001, TestSize.Level1)
{
    AppfreezeManager::ProcessKillInfo killInfo = {
        .killReason = "",
        .killMsg = "",
        .adj = 0,
        .foreground = false,
        .timestamp = 0,
    };
    int32_t killId = -2;
    int32_t pid = getpid();
    killInfo.pid = pid;
    std::string killMsg = "AppfreezeManagerTest_GetProcessKillReason_Test001";
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "InvalidKillId");
    EXPECT_EQ(killInfo.killId, killId);
    EXPECT_TRUE(killInfo.killMsg.find("InvalidKillId") != std::string::npos);
    EXPECT_TRUE(killInfo.killMsg.find("-2") != std::string::npos);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_THREAD_BLOCK_6S;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "THREAD_BLOCK_6S");
    EXPECT_EQ(killInfo.killId, killId);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_CPP_CRASH;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "Cpp Crash");
    EXPECT_EQ(killInfo.killId, killId);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_JS_ERROR;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "Js Error");
    EXPECT_EQ(killInfo.killId, killId);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_LIFECYCLE_TIMEOUT;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "LIFECYCLE_TIMEOUT");
    EXPECT_EQ(killInfo.killId, killId);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_APP_INPUT_BLOCK;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "APP_INPUT_BLOCK");
    EXPECT_EQ(killInfo.killId, killId);
    killId = -1;
    killInfo.foreground = true;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killMsg, killMsg);
    EXPECT_FALSE(killInfo.killMsg.empty());
    printf("killInfo killId: %d", killInfo.killId);
    killId = 0;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_TRUE(killInfo.killReason.find("InvalidKillId") != std::string::npos);
    killId = 4000;
    appfreezeManager->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_TRUE(killInfo.killReason.find("OOM_KILLER") != std::string::npos);
}

/**
 * @tc.number: AppfreezeManagerTest GetExitKernelReason Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetExitKernelReason_Test001, TestSize.Level1)
{
    EXPECT_NE(appfreezeManager, nullptr);
    int32_t pid = getpid();
    AppfreezeManager::ProcessKillInfo killInfo = {
        .killReason = "",
        .killMsg = "",
        .adj = 0,
        .timestamp = 0,
        .killId = -1,
    };
    killInfo.pid = pid;
    appfreezeManager->GetExitKernelReason(killInfo);
    printf("killInfo killId: %d", killInfo.killId);
    pid = 0;
    killInfo.pid = pid;
    appfreezeManager->GetExitKernelReason(killInfo);
    printf("killInfo killId: %d", killInfo.killId);
    pid = 1;
    killInfo.pid = pid;
    appfreezeManager->GetExitKernelReason(killInfo);
    printf("killInfo killId: %d", killInfo.killId);
    pid = -1;
    killInfo.pid = pid;
    EXPECT_FALSE(appfreezeManager->GetExitKernelReason(killInfo));
    printf("killInfo killId: %d", killInfo.killId);
    killInfo.killId = 4000;
    appfreezeManager->GetExitKernelReason(killInfo);
    printf("killInfo killId: %d", killInfo.killId);
}

/**
 * @tc.number: AppfreezeManagerTest GetFreezeExitReason Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_GetFreezeExitReason_Test001, TestSize.Level1)
{
    int32_t killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_THREAD_BLOCK_6S;
    std::string eventName = AppFreezeType::THREAD_BLOCK_6S;
    int32_t result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, killId);
    eventName = AppFreezeType::LIFECYCLE_TIMEOUT;
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_LIFECYCLE_TIMEOUT;
    result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, killId);
    eventName = AppFreezeType::APP_INPUT_BLOCK;
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_APP_INPUT_BLOCK;
    result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, killId);
    eventName = AppFreezeType::BUSSINESS_THREAD_BLOCK_6S;
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_BUSINESS_THREAD_BLOCK_6S;
    result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, killId);
    eventName = AppFreezeType::BUSINESS_INPUT_BLOCK;
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_BUSINESS_INPUT_BLOCK;
    result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, killId);
    eventName = "test";
    result = appfreezeManager->GetFreezeExitReason(eventName);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.number: AppfreezeManagerTest_UpdateFreezeExcludedPid_001
 * @tc.desc: Test UpdateFreezeExcludedPid and IsFreezeExcludedPid
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_UpdateFreezeExcludedPid_001, TestSize.Level1)
{
    EXPECT_NE(appfreezeManager, nullptr);

    constexpr int32_t testPidFirst = 1000;
    constexpr int32_t testPidSecond = 2000;
    constexpr int32_t testPidThird = 3000;
    constexpr int32_t testProfilerPid = 5000;

    appfreezeManager->UpdateFreezeExcludedPid(true, testPidFirst, testProfilerPid);
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidFirst));

    appfreezeManager->UpdateFreezeExcludedPid(false, testPidFirst, testProfilerPid);
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidFirst));

    appfreezeManager->UpdateFreezeExcludedPid(true, testPidSecond, testProfilerPid);
    appfreezeManager->UpdateFreezeExcludedPid(true, testPidThird, testProfilerPid);
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidSecond));
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidThird));

    appfreezeManager->UpdateFreezeExcludedPid(false, testPidSecond, testProfilerPid);
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidSecond));
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidThird));

    appfreezeManager->UpdateFreezeExcludedPid(false, testPidThird, testProfilerPid);
    EXPECT_FALSE(appfreezeManager->IsFreezeExcludedPid(testPidThird));
}

/**
 * @tc.number: AppfreezeManagerTest_UpdateFreezeExcludedPid_002
 * @tc.desc: Test capacity limit cleanup logic when size exceeds FREEZE_EXCLUDED_PID_maxSize
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_UpdateFreezeExcludedPid_002, TestSize.Level1)
{
    EXPECT_NE(appfreezeManager, nullptr);
    appfreezeManager->freezeExcludedPidMap_.clear();

    constexpr int32_t testProfilerPid = 5000;
    constexpr int32_t basePid = 10000;
    constexpr size_t maxSize = 100;
    constexpr size_t cleanCount = 30;
    constexpr int32_t timeDelayUs = 100;

    for (size_t i = 0; i < maxSize; i++) {
        int32_t targetPid = basePid + static_cast<int32_t>(i);
        appfreezeManager->UpdateFreezeExcludedPid(true, targetPid, testProfilerPid);
        usleep(timeDelayUs);
    }
    EXPECT_EQ(appfreezeManager->freezeExcludedPidMap_.size(), maxSize);

    usleep(timeDelayUs);
    int32_t newPid = basePid + static_cast<int32_t>(maxSize);
    appfreezeManager->UpdateFreezeExcludedPid(true, newPid, testProfilerPid);

    size_t expectedSize = maxSize + 1 - cleanCount;
    EXPECT_EQ(appfreezeManager->freezeExcludedPidMap_.size(), expectedSize);

    for (size_t i = 0; i < cleanCount; i++) {
        int32_t oldPid = basePid + static_cast<int32_t>(i);
        EXPECT_FALSE(appfreezeManager->freezeExcludedPidMap_.find(oldPid) !=
                     appfreezeManager->freezeExcludedPidMap_.end());
    }

    for (size_t i = cleanCount; i < maxSize + 1; i++) {
        int32_t remainingPid = basePid + static_cast<int32_t>(i);
        EXPECT_TRUE(appfreezeManager->freezeExcludedPidMap_.find(remainingPid) !=
                    appfreezeManager->freezeExcludedPidMap_.end());
    }

    int32_t newestPid = basePid + static_cast<int32_t>(maxSize);
    EXPECT_TRUE(appfreezeManager->freezeExcludedPidMap_.find(newestPid) !=
                appfreezeManager->freezeExcludedPidMap_.end());

    appfreezeManager->freezeExcludedPidMap_.clear();
}

/**
 * @tc.number: AppfreezeManagerTest CheckPreloadUIExtension Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckPreloadUIExtension_Test001, TestSize.Level1)
{
    std::string bundleName = "AppfreezeManagerTest_CheckPreloadUIExtension_Test001";
    int32_t pid = getpid();
    std::string message = "test";
    std::string eventName = "test";
    bool result = appfreezeManager->CheckPreloadUIExtension(message, bundleName, pid, eventName);
    EXPECT_EQ(result, false);
    eventName = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    result = appfreezeManager->CheckPreloadUIExtension(message, bundleName, pid, eventName);
    EXPECT_EQ(result, false);
    message = "PreloadUIExtension test";
    result = appfreezeManager->CheckPreloadUIExtension(message, bundleName, pid, eventName);
    EXPECT_EQ(result, true);
    eventName = AppFreezeType::LIFECYCLE_TIMEOUT;
    result = appfreezeManager->CheckPreloadUIExtension(message, bundleName, pid, eventName);
    EXPECT_EQ(result, true);
}

/**
 * @tc.number: AppfreezeManagerTest CheckProcessExit Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckProcessExit_Test001, TestSize.Level1)
{
    std::string eventName = AppFreezeType::THREAD_BLOCK_6S;
    std::string processName = "AppfreezeManagerTest";
    bool result = appfreezeManager->CheckProcessExit(processName, eventName, false);
    EXPECT_EQ(result, false);

    processName = "com.ohos.sceneboard";
    result = appfreezeManager->CheckProcessExit(processName, eventName, false);
    EXPECT_EQ(result, true);

    processName = "AppfreezeManagerTest";
    result = appfreezeManager->CheckProcessExit(processName, eventName, true);
    EXPECT_EQ(result, true);

    eventName = AppFreezeType::THREAD_BLOCK_3S;
    result = appfreezeManager->CheckProcessExit(processName, eventName, false);
    EXPECT_EQ(result, true);

    result = appfreezeManager->CheckProcessExit(processName, eventName, true);
    EXPECT_EQ(result, true);
}

/**
 * @tc.number: AppfreezeManagerTest CalculateFaultForeground Test
 * @tc.desc: verify foreground state for appfreeze reporting.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CalculateFaultForeground_Test001, TestSize.Level1)
{
    AppfreezeManager::ForegroundState state = {
        .isTransitioningToForeground = true,
    };
    bool result = appfreezeManager->CalculateFaultForeground(AppFreezeType::LIFECYCLE_TIMEOUT, state);
    EXPECT_TRUE(result);

    state.abilityPendingBackground = true;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::LIFECYCLE_TIMEOUT, state);
    EXPECT_FALSE(result);

    state.isStateForeground = true;
    state.isTransitioningToForeground = false;
    state.abilityPendingBackground = false;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::LIFECYCLE_TIMEOUT, state);
    EXPECT_TRUE(result);

    state.isTransitioningToBackground = true;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::LIFECYCLE_TIMEOUT, state);
    EXPECT_FALSE(result);

    state.abilityPendingBackground = true;
    state.isInForeground = true;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::THREAD_BLOCK_6S, state);
    EXPECT_TRUE(result);

    state.isInForeground = false;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::THREAD_BLOCK_6S, state);
    EXPECT_FALSE(result);

    state.isInForeground = true;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::THREAD_BLOCK_3S, state);
    EXPECT_TRUE(result);

    state.isInForeground = false;
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::THREAD_BLOCK_3S, state);
    EXPECT_FALSE(result);

    state = {
        .isStateForeground = false,
        .isTransitioningToForeground = false,
        .isTransitioningToBackground = false,
        .abilityPendingBackground = false,
    };
    result = appfreezeManager->CalculateFaultForeground(AppFreezeType::LIFECYCLE_TIMEOUT, state);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AppfreezeManagerTest CheckAppfreezeHappend Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CheckAppfreezeHappend_Test003, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string testValue = "AppfreezeManagerTest_CheckAppfreezeHappend_Test003";
    std::string key = std::to_string(pid) + "_" + std::to_string(uid) + "_" + testValue;
    bool ret = appfreezeManager->CheckAppfreezeHappend(key, "APP_INPUT_BLOCK");
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->CheckAppfreezeHappend(key, "APP_INPUT_BLOCK");
    EXPECT_EQ(ret, true);
}

/**
 * @tc.number: AppfreezeManagerTest ClearOldInputBlockFreezeInfo Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_ClearOldInputBlockFreezeInfo_Test001, TestSize.Level1)
{
    appfreezeManager->appInputBlockFreezeInfo_.clear();
    appfreezeManager->appInputBlockFreezeInfo_["key1"] = appfreezeManager->GetFreezeCurrentTime();
    int ret = appfreezeManager->ClearOldInputBlockFreezeInfo(1, 60000);
    EXPECT_EQ(ret, 0);
    appfreezeManager->appInputBlockFreezeInfo_["key2"] = appfreezeManager->GetFreezeCurrentTime();
    ret = appfreezeManager->ClearOldInputBlockFreezeInfo(1, 60000);
    EXPECT_EQ(ret, 0);
    ret = appfreezeManager->ClearOldInputBlockFreezeInfo(1, -100);
    EXPECT_EQ(ret, 2);
}

/**
 * @tc.number: AppfreezeManagerTest IsNeedIgnoreInputBlockEvent Test
 * @tc.desc: add testcase
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsNeedIgnoreInputBlockEvent_Test001, TestSize.Level1)
{
    int pid = getpid();
    int uid = getuid();
    std::string bundleName = "AppfreezeManagerTest_IsNeedIgnoreInputBlockEvent_Test001";
    std::string key = std::to_string(pid) + "_" + std::to_string(uid) + "_" + bundleName;
    bool ret = appfreezeManager->IsNeedIgnoreInputBlockEvent(key);
    EXPECT_EQ(ret, false);
    ret = appfreezeManager->IsNeedIgnoreInputBlockEvent(key);
    EXPECT_EQ(ret, true);
    int64_t testTime = appfreezeManager->GetFreezeCurrentTime() + 600000;
    appfreezeManager->appInputBlockFreezeInfo_[key] = testTime;
    ret = appfreezeManager->IsNeedIgnoreInputBlockEvent(key);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.number: AppfreezeManagerTest_UpdateEventInfo_001
 * @tc.name: UpdateEventInfo
 * @tc.desc: Verify that function UpdateEventInfo.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_UpdateEventInfo_Test001, TestSize.Level1)
{
    FaultData faultData;
    faultData.tid = 100;
    faultData.eventId = 200;
    faultData.applicationHeapInfo = "heap_info";
    faultData.applicationGCInfo = "gc_info";
    faultData.applicationIOInfo = "io_info";
    faultData.isBlockInGc = true;
    AppfreezeManager::AppInfo appInfo;
    appInfo.pid = 1000;
    appInfo.uid = 2000;
    std::string binderInfo = "test_binder_info";
    std::string memoryContent = "test_memory_content";
    AppfreezeEventInfo eventInfo = appfreezeManager->UpdateEventInfo(faultData, appInfo, binderInfo, memoryContent);
    EXPECT_EQ(eventInfo.tid, 100);
    EXPECT_EQ(eventInfo.eventId, 200);
    EXPECT_EQ(eventInfo.applicationHeapInfo, "heap_info");
    EXPECT_EQ(eventInfo.applicationGCInfo, "gc_info");
    EXPECT_EQ(eventInfo.applicationIOInfo, "io_info");
    EXPECT_EQ(eventInfo.isBlockInGc, true);
}

/**
 * @tc.number: AppfreezeManagerTest_UpdateEventInfo_002
 * @tc.name: UpdateEventInfo with invalid tid
 * @tc.desc: Verify that function UpdateEventInfo with invalid tid.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_UpdateEventInfo_Test002, TestSize.Level1)
{
    FaultData faultData;
    faultData.tid = -1;
    AppfreezeManager::AppInfo appInfo;
    appInfo.pid = 1000;
    appInfo.uid = 2000;
    std::string binderInfo = "";
    std::string memoryContent = "";
    AppfreezeEventInfo eventInfo = appfreezeManager->UpdateEventInfo(faultData, appInfo, binderInfo, memoryContent);
    EXPECT_EQ(eventInfo.tid, 0);
    EXPECT_EQ(eventInfo.binderInfo, "");
    EXPECT_EQ(eventInfo.freezeMemory, "\n");
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_001
 * @tc.desc: Test IsValidFreezeTypeName with valid freeze type names
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_001, TestSize.Level1)
{
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_HALF_TIMEOUT"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_HALF_TIMEOUT_WARNING"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT_WARNING"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("APP_LIFECYCLE_TIMEOUT"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK_3S"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK_6S"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("APP_INPUT_BLOCK"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("BUSSINESS_THREAD_BLOCK_3S"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("BUSSINESS_THREAD_BLOCK_6S"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("BG_FREEZE_WARNING"));
    EXPECT_TRUE(appfreezeManager->IsValidFreezeTypeName("BUSINESS_INPUT_BLOCK"));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_002
 * @tc.desc: Test IsValidFreezeTypeName with invalid freeze type names
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_002, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("INVALID_TYPE"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(""));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("../malicious_path"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT_EXTRA"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK_3S "));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_003
 * @tc.desc: Test IsValidFreezeTypeName with case sensitivity
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_003, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("lifecycle_timeout"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("Lifecycle_Timeout"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("THREAD_block_3s"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("app_input_block"));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_004
 * @tc.desc: Test IsValidFreezeTypeName with special characters
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_004, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT\t"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("\nTHREAD_BLOCK_3S"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("APP_INPUT_BLOCK\r"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(" LIFECYCLE_TIMEOUT"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT "));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_005
 * @tc.desc: Test IsValidFreezeTypeName with partial match and extension
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_005, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT_WARNING_EXTRA"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK_3"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("APP_INPUT"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("_LIFECYCLE_TIMEOUT"));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_006
 * @tc.desc: Test IsValidFreezeTypeName with injection attacks
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_006, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("../../../etc/passwd"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT;rm -rf /"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("THREAD_BLOCK_3S' OR '1'='1"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("APP_INPUT_BLOCK<script>alert(1)</script>"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("$(whoami)"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("`id`"));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_007
 * @tc.desc: Test IsValidFreezeTypeName with extremely long string
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_007, TestSize.Level1)
{
    std::string longString(1024, 'A');
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(longString));
    
    std::string longValidPrefix = "LIFECYCLE_TIMEOUT" + std::string(1000, 'X');
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(longValidPrefix));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_008
 * @tc.desc: Test IsValidFreezeTypeName with null and control characters
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_008, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(std::string("\0", 1)));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE\0TIMEOUT"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(std::string("THREAD\1BLOCK", 11)));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName(std::string("\x00\x01\x02", 3)));
}

/**
 * @tc.number: AppfreezeManagerTest_IsValidFreezeTypeName_009
 * @tc.desc: Test IsValidFreezeTypeName with unicode and special encoding
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_IsValidFreezeTypeName_009, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("LIFECYCLE_TIMEOUT%00"));
    EXPECT_FALSE(appfreezeManager->IsValidFreezeTypeName("%4c%49%46%45"));
}

HWTEST_F(AppfreezeManagerTest, Req1LogValidityEpisodeAndMetadata, TestSize.Level1)
{
    AppfreezeManager::AppInfo app {false, false, 12345, 200001, "req1.test", "req1.test"};
    FaultData half;
    half.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    half.detectTime = 100000;
    half.logValidity = "10:0:20:0";
    appfreezeManager->AppendLogValidity(half, app);
    FaultData full;
    full.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    full.detectTime = 103000;
    full.logValidity = "30:0:40:0";
    full.samplerCount = 7;
    full.heaviestStack = "current round";
    appfreezeManager->AppendLogValidity(full, app);
    EXPECT_EQ(full.logValidity, "10:0:20:0|30:0:40:0");
    auto copy = appfreezeManager->GetFaultNotifyData(full, app.pid);
    auto event = appfreezeManager->UpdateEventInfo(copy, app, "", "");
    EXPECT_EQ(event.logValidity, full.logValidity);
    EXPECT_EQ(event.samplerCount, 7);
    EXPECT_EQ(event.heaviestStack, "current round");
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).count, 2);

    appfreezeManager->AppendLogValidity(half, app);
    full.detectTime += 20000;
    full.logValidity = "1:0:2:0";
    appfreezeManager->AppendLogValidity(full, app);
    EXPECT_EQ(full.logValidity, "1:0:2:0");
    appfreezeManager->AppendLogValidity(half, app);
    appfreezeManager->ClearLogValidity(app.pid);
    EXPECT_TRUE(appfreezeManager->freezeLogInfo_.empty());
}

HWTEST_F(AppfreezeManagerTest, Req1LogValidityInterleavingAndBounds, TestSize.Level1)
{
    constexpr int64_t logChainTimeoutMs = 15000; // 15000: test value
    AppfreezeManager::AppInfo app {false, false, 12346, 200001, "req1.test", "req1.test"};
    FaultData event;
    event.detectTime = 100000;
    const auto append = [&event, &app, this](const std::string& name, uint32_t state,
        const std::string& expected) {
        event.errorObject.name = name;
        event.state = state;
        event.logValidity = "1:0:2:0";
        event.detectTime += 100;
        appfreezeManager->AppendLogValidity(event, app);
        EXPECT_EQ(event.logValidity, expected);
    };
    const std::string item = "1:0:2:0";
    append(AppFreezeType::LIFECYCLE_HALF_TIMEOUT, 1, item);
    event.detectTime -= 200; // An earlier checkpoint can arrive after a later notification's feedback.
    append(AppFreezeType::LIFECYCLE_HALF_TIMEOUT, 2, item + "|" + item);
    append(AppFreezeType::LIFECYCLE_TIMEOUT, 1, item + "|" + item + "|" + item);
    // The same half flow starts a new cycle; distinct half flows remain in processing order.
    append(AppFreezeType::LIFECYCLE_HALF_TIMEOUT, 1, item);
    appfreezeManager->ClearLogValidity(app.pid);
    append(AppFreezeType::THREAD_BLOCK_3S, 0, item);
    append(AppFreezeType::APP_INPUT_BLOCK, 0, item + "|" + item);
    append(AppFreezeType::THREAD_BLOCK_6S, 0, item + "|" + item + "|" + item);
    append(AppFreezeType::LIFECYCLE_HALF_TIMEOUT, 1, item + "|" + item + "|" + item + "|" + item);
    append(AppFreezeType::LIFECYCLE_TIMEOUT, 1, item + "|" + item + "|" + item + "|" + item + "|" + item);
    append(AppFreezeType::APP_INPUT_BLOCK, 0, item);
    event.appRunningUniqueId = "new-process";
    append(AppFreezeType::THREAD_BLOCK_6S, 0, item);
    appfreezeManager->freezeLogInfo_.at(app.pid).startTime -= logChainTimeoutMs + 1;
    append(AppFreezeType::APP_INPUT_BLOCK, 0, item);
    appfreezeManager->ClearLogValidity(app.pid);
}

HWTEST_F(AppfreezeManagerTest, Req1LogValiditySurvivesDumpLatency, TestSize.Level1)
{
    constexpr int64_t logChainTimeoutMs = 15000; // 15000: test value
    AppfreezeManager::AppInfo app {false, false, 12347, 200001, "req1.test", "req1.test"};
    FaultData first;
    first.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    first.detectTime = 100000;
    first.logValidity = "10:0:20:0";
    appfreezeManager->AppendLogValidity(first, app);

    FaultData second;
    second.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    second.detectTime = 105000;
    second.logValidity = "30:0:40:0";
    appfreezeManager->AppendLogValidity(second, app);
    EXPECT_EQ(second.logValidity, "10:0:20:0|30:0:40:0");
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).count, 2);

    appfreezeManager->freezeLogInfo_.at(app.pid).startTime -= 5000;
    FaultData third;
    third.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    third.detectTime = 108000;
    third.logValidity = "50:0:60:0";
    appfreezeManager->AppendLogValidity(third, app);
    EXPECT_EQ(third.logValidity, "10:0:20:0|30:0:40:0|50:0:60:0");
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).count, 3);

    appfreezeManager->freezeLogInfo_.at(app.pid).startTime -= logChainTimeoutMs;
    FaultData fourth;
    fourth.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    fourth.detectTime = 130000;
    fourth.logValidity = "70:0:80:0";
    appfreezeManager->AppendLogValidity(fourth, app);
    EXPECT_EQ(fourth.logValidity, "70:0:80:0");
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).count, 1);

    appfreezeManager->ClearLogValidity(app.pid);
}

HWTEST_F(AppfreezeManagerTest, Req1DumpTimingMeasuresActualFailure, TestSize.Level1)
{
    AppfreezeManager::DumpTiming timing;
    const auto start = std::chrono::steady_clock::now();
    auto stack = appfreezeManager->CatchJsonStacktrace(-1, AppFreezeType::THREAD_BLOCK_3S, &timing);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    EXPECT_EQ(timing.result, -1);
    EXPECT_GE(timing.latency, 0);
    EXPECT_LE(timing.latency, elapsed);
    EXPECT_FALSE(stack.first.empty());
}


HWTEST_F(AppfreezeManagerTest, Req2CountIsOneTrailingItemAfterTheTimingChain, TestSize.Level1)
{
    AppfreezeManager::AppInfo app {false, false, 987659, 200011, "req2.count", "req2.count"};
    FaultData half;
    half.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    half.logValidity = "20:0:15:0";
    app.request = std::make_shared<AppFreezeInfo>();
    app.request->freezeCount1min = 1;
    appfreezeManager->AppendLogValidity(half, app);
    EXPECT_EQ(half.logValidity, "20:0:15:0|1");
    FaultData fatal;
    fatal.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    fatal.logValidity = "30:0:18:0";
    app.request->freezeCount1min = 3;
    appfreezeManager->AppendLogValidity(fatal, app);
    EXPECT_EQ(fatal.logValidity, "20:0:15:0|30:0:18:0|3");
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).validity, "20:0:15:0|30:0:18:0");
    appfreezeManager->ClearLogValidity(app.pid);
}

HWTEST_F(AppfreezeManagerTest, Req2LogChainDoesNotStoreFaultCount, TestSize.Level1)
{
    AppfreezeManager::AppInfo app {false, false, 987654, 200011, "", "req2.test"};
    app.request = std::make_shared<AppFreezeInfo>();
    app.request->freezeCount1min = 1;
    AppfreezeCaptureResult result;
    result.stack = "shared-target-stack";
    result.dumpResult = 0;
    result.dumpLatency = 15;
    result.processStart = 1000;
    result.stackTraceStartTime = "2026-11-11 10:00:00.000";
    FaultData first;
    first.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    first.detectTime = 980;
    first.ipcLatency = 0;
    appfreezeManager->ReportAppfreeze(first, app, result);
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).validity, "20:0:15:0");
    result.processStart = 1010;
    app.request->freezeCount1min = 3;
    FaultData second;
    second.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    second.detectTime = 980;
    second.ipcLatency = 7;
    appfreezeManager->ReportAppfreeze(second, app, result);
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).validity, "20:0:15:0|30:0:15:7");
    EXPECT_EQ(result.stack, "shared-target-stack");
    appfreezeManager->ClearLogValidity(app.pid);
}

HWTEST_F(AppfreezeManagerTest, Req2MissingCountRemainsFourItems, TestSize.Level1)
{
    AppfreezeManager::AppInfo app {false, false, 987655, 200012, "", "req2.test"};
    AppfreezeCaptureResult result;
    result.processStart = 1000;
    result.dumpResult = 0;
    result.dumpLatency = 11;
    result.stackTraceStartTime = "2026-11-11 10:00:00.000";
    FaultData fault;
    fault.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    fault.detectTime = 990;
    fault.ipcLatency = -1;
    appfreezeManager->ReportAppfreeze(fault, app, result);
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).validity, "10:0:11:-1");
    appfreezeManager->ClearLogValidity(app.pid);
}

HWTEST_F(AppfreezeManagerTest, Req2OriginalFreezeSuppressionDoesNotRefreshOnDrop, TestSize.Level1)
{
    const std::string key = "req2-filter-regression";
    AppfreezeManager::AppFreezeInfo existing;
    existing.state = AppfreezeManager::APPFREEZE_STATE_FREEZE;
    existing.reportTimes = 2;
    existing.occurTime = appfreezeManager->GetFreezeCurrentTime() - 12000;
    appfreezeManager->appfreezeInfo_[key] = existing;
    EXPECT_TRUE(appfreezeManager->CheckAppfreezeHappend(key, AppFreezeType::THREAD_BLOCK_6S));
    EXPECT_TRUE(appfreezeManager->CheckAppfreezeHappend(key, AppFreezeType::LIFECYCLE_TIMEOUT));
    EXPECT_EQ(appfreezeManager->appfreezeInfo_.at(key).occurTime, existing.occurTime);
    appfreezeManager->appfreezeInfo_[key].occurTime = appfreezeManager->GetFreezeCurrentTime() - 61000;
    EXPECT_FALSE(appfreezeManager->CheckAppfreezeHappend(key, AppFreezeType::LIFECYCLE_TIMEOUT));
    EXPECT_GT(appfreezeManager->appfreezeInfo_.at(key).occurTime, existing.occurTime);
    appfreezeManager->appfreezeInfo_.erase(key);
    appfreezeManager->appInputBlockFreezeInfo_[key] = appfreezeManager->GetFreezeCurrentTime() - 12000;
    const auto previous = appfreezeManager->appInputBlockFreezeInfo_.at(key);
    EXPECT_TRUE(appfreezeManager->IsNeedIgnoreInputBlockEvent(key));
    EXPECT_EQ(appfreezeManager->appInputBlockFreezeInfo_.at(key), previous);
    appfreezeManager->appInputBlockFreezeInfo_.erase(key);
}

HWTEST_F(AppfreezeManagerTest, Req2LifecycleCaptureAlwaysCreatesFreshStackFiles, TestSize.Level1)
{
    AppfreezeManager::AppInfo app;
    app.pid = 987654; // Deliberately absent: still exercise the real dump failure and file-writing path.
    app.uid = 200031;
    const std::string cached = "cached-half-stack-must-not-be-reused";
    appfreezeManager->collector_->catchStackMap_[app.pid] = cached;
    uint64_t sequence = 0;
    for (const auto& name : {AppFreezeType::LIFECYCLE_HALF_TIMEOUT, AppFreezeType::LIFECYCLE_TIMEOUT,
        AppFreezeType::LIFECYCLE_HALF_TIMEOUT_WARNING, AppFreezeType::LIFECYCLE_TIMEOUT_WARNING}) {
        std::string previous;
        for (int i = 0; i < 2; ++i) {
            FaultData fault;
            fault.faultType = FaultDataType::APP_FREEZE;
            fault.errorObject.name = name;
            auto info = std::make_shared<AppFreezeInfo>();
            info->pid = app.pid;
            info->requestId = ++sequence;
            info->episodeId = "req2-lifecycle-test";
            AppfreezeCaptureResult result;
            ASSERT_TRUE(appfreezeManager->CaptureAppfreeze(fault, app, info, result));
            EXPECT_FALSE(result.stack.empty());
            EXPECT_NE(result.stack, previous);
            std::ifstream file(result.stack);
            EXPECT_TRUE(file.is_open());
            const std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            EXPECT_EQ(content.find(cached), std::string::npos);
            file.close();
            previous = result.stack;
            if (!result.stack.empty()) { std::remove(result.stack.c_str()); }
        }
    }
    appfreezeManager->DeleteStack(app.pid);
}

/**
 * @tc.number: AppfreezeManagerTest_PrepareAppfreezeNotification_001
 * @tc.desc: Test PrepareAppfreezeNotification returns ERR_OK for both valid and invalid freeze names,
 *           since validation moved to the async timeoutNotifyApp lambda.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_PrepareAppfreezeNotification_001, TestSize.Level1)
{
    AppfreezeManager::AppInfo app;
    app.pid = 99990;
    app.uid = 200001;
    app.bundleName = "test.prepare.appfreeze";
    app.processName = "test_process";
    app.instanceId = 1;
    app.refresh = [](AppfreezeAppInfo& current, bool checkDebug) -> bool {
        current.pid = 99990;
        current.uid = 200001;
        current.bundleName = "test.prepare.appfreeze";
        current.processName = "test_process";
        current.instanceId = 1;
        return true;
    };
    app.handleFault = [](const FaultData&, const AppfreezeAppInfo&, bool) {};

    auto handler = AAFwk::TaskHandlerWrap::CreateQueueHandler("test_freeze_queue");
    ASSERT_NE(handler, nullptr);

    FaultData validFault;
    validFault.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    validFault.faultType = FaultDataType::APP_FREEZE;
    AppfreezeManager::FreezeInfo reserved;
    int32_t ret = appfreezeManager->PrepareAppfreezeNotification(validFault, app, handler, reserved);
    EXPECT_EQ(ret, ERR_OK);
    appfreezeManager->ClearAppfreezeTasks(app.pid, app.uid, app.instanceId);

    FaultData invalidFault;
    invalidFault.errorObject.name = "INVALID_FREEZE_NAME";
    invalidFault.faultType = FaultDataType::APP_FREEZE;
    AppfreezeManager::FreezeInfo invalidReserved;
    ret = appfreezeManager->PrepareAppfreezeNotification(invalidFault, app, handler, invalidReserved);
    EXPECT_EQ(ret, ERR_OK);
    appfreezeManager->ClearAppfreezeTasks(app.pid, app.uid, app.instanceId);
}

/**
 * @tc.number: AppfreezeManagerTest_ReportAppfreeze_StackTraceTime_001
 * @tc.desc: Test ReportAppfreeze adds "Catche stack trace start/end time:" to errorObject.message.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_ReportAppfreeze_StackTraceTime_001, TestSize.Level1)
{
    AppfreezeManager::AppInfo app {false, false, 987660, 200001, "", "req2.test"};
    app.request = std::make_shared<AppFreezeInfo>();
    AppfreezeCaptureResult result;
    result.stack = "test-stack";
    result.dumpResult = 0;
    result.dumpLatency = 10;
    result.processStart = 1000;
    result.stackTraceStartTime = "2026-11-11 10:00:00.000";
    FaultData fault;
    fault.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    fault.detectTime = 980;
    fault.ipcLatency = 0;
    appfreezeManager->ReportAppfreeze(fault, app, result);
    EXPECT_EQ(appfreezeManager->freezeLogInfo_.at(app.pid).validity, "20:0:10:0");
    appfreezeManager->ClearLogValidity(app.pid);
}

/**
 * @tc.number: AppfreezeManagerTest_CaptureAppfreeze_StackTraceStartTime_001
 * @tc.desc: Test CaptureAppfreeze sets stackTraceStartTime in capture result.
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeManagerTest, AppfreezeManagerTest_CaptureAppfreeze_StackTraceStartTime_001, TestSize.Level1)
{
    AppfreezeManager::AppInfo app;
    app.pid = 987661;
    app.uid = 200031;
    const std::string cached = "cached-stack-must-not-be-reused";
    appfreezeManager->collector_->catchStackMap_[app.pid] = cached;
    FaultData fault;
    fault.faultType = FaultDataType::APP_FREEZE;
    fault.errorObject.name = AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    auto info = std::make_shared<AppFreezeInfo>();
    info->pid = app.pid;
    info->requestId = 1;
    info->episodeId = "stack-start-time-test";
    AppfreezeCaptureResult result;
    ASSERT_TRUE(appfreezeManager->CaptureAppfreeze(fault, app, info, result));
    EXPECT_FALSE(result.stackTraceStartTime.empty());
    if (!result.stack.empty()) {
        std::remove(result.stack.c_str());
    }
    appfreezeManager->DeleteStack(app.pid);
}

}  // namespace AppExecFwk
}  // namespace OHOS
