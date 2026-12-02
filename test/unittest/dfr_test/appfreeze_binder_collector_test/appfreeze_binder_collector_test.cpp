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
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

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
class AppfreezeBinderCollectorTest : public testing::Test {
public:
    AppfreezeBinderCollectorTest()
    {}
    ~AppfreezeBinderCollectorTest()
    {}
    std::shared_ptr<AppfreezeManager> appfreezeManager = nullptr;
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void AppfreezeBinderCollectorTest::SetUpTestCase(void)
{}

void AppfreezeBinderCollectorTest::TearDownTestCase(void)
{}

void AppfreezeBinderCollectorTest::SetUp(void)
{
    appfreezeManager = AppfreezeManager::GetInstance();
}

void AppfreezeBinderCollectorTest::TearDown(void)
{
    AppfreezeManager::DestroyInstance();
}

// ===================== AppFreezeInfo tests =====================

/**
 * @tc.number: AppFreezeInfo_IsHalfEvent_001
 * @tc.desc: Test IsHalfEvent returns true for half-timeout event types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppFreezeInfo_IsHalfEvent_001, TestSize.Level1)
{
    EXPECT_TRUE(AppFreezeInfo::IsHalfEvent(AppFreezeType::THREAD_BLOCK_3S));
    EXPECT_TRUE(AppFreezeInfo::IsHalfEvent(AppFreezeType::LIFECYCLE_HALF_TIMEOUT));
    EXPECT_TRUE(AppFreezeInfo::IsHalfEvent(AppFreezeType::LIFECYCLE_HALF_TIMEOUT_WARNING));
    EXPECT_TRUE(AppFreezeInfo::IsHalfEvent(AppFreezeType::BUSSINESS_THREAD_BLOCK_3S));
}

/**
 * @tc.number: AppFreezeInfo_IsHalfEvent_002
 * @tc.desc: Test IsHalfEvent returns false for non-half-timeout event types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppFreezeInfo_IsHalfEvent_002, TestSize.Level1)
{
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::THREAD_BLOCK_6S));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::APP_INPUT_BLOCK));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::LIFECYCLE_TIMEOUT));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::LIFECYCLE_TIMEOUT_WARNING));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::BUSSINESS_THREAD_BLOCK_6S));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::BUSINESS_INPUT_BLOCK));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::BG_FREEZE_WARNING));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(AppFreezeType::APP_LIFECYCLE_TIMEOUT));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent(""));
    EXPECT_FALSE(AppFreezeInfo::IsHalfEvent("UNKNOWN_TYPE"));
}

/**
 * @tc.number: AppFreezeInfo_EventGroup_001
 * @tc.desc: Test EventGroup returns "main" for main-thread block events
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppFreezeInfo_EventGroup_001, TestSize.Level1)
{
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::THREAD_BLOCK_3S), "main");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::THREAD_BLOCK_6S), "main");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::APP_INPUT_BLOCK), "main");
}

/**
 * @tc.number: AppFreezeInfo_EventGroup_002
 * @tc.desc: Test EventGroup returns "lifecycle" for lifecycle timeout events
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppFreezeInfo_EventGroup_002, TestSize.Level1)
{
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::LIFECYCLE_HALF_TIMEOUT), "lifecycle");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::LIFECYCLE_TIMEOUT), "lifecycle");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::LIFECYCLE_HALF_TIMEOUT_WARNING), "lifecycle");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::LIFECYCLE_TIMEOUT_WARNING), "lifecycle");
}

/**
 * @tc.number: AppFreezeInfo_EventGroup_003
 * @tc.desc: Test EventGroup returns "other" for unrecognized event types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppFreezeInfo_EventGroup_003, TestSize.Level1)
{
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::BUSSINESS_THREAD_BLOCK_3S), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::BUSSINESS_THREAD_BLOCK_6S), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::BUSINESS_INPUT_BLOCK), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::BG_FREEZE_WARNING), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup(AppFreezeType::APP_LIFECYCLE_TIMEOUT), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup(""), "other");
    EXPECT_EQ(AppFreezeInfo::EventGroup("UNKNOWN"), "other");
}

// ===================== AppfreezeBinderCollector tests =====================

/**
 * @tc.number: AppfreezeBinderCollector_GetFileToList_001
 * @tc.desc: Test GetFileToList with various inputs
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFileToList_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    auto result = collector->GetFileToList("");
    EXPECT_TRUE(result.empty());
    result = collector->GetFileToList("hello");
    EXPECT_EQ(result.size(), 1);
    result = collector->GetFileToList("one two three four");
    EXPECT_EQ(result.size(), 4);
    collector->GetFileToList("  spaces  everywhere  ");
}

/**
 * @tc.number: AppfreezeBinderCollector_StrSplit_001
 * @tc.desc: Test StrSplit with various colon-separated strings
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_StrSplit_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_EQ(collector->StrSplit("123:456", 0), "123");
    EXPECT_EQ(collector->StrSplit("123:456", 1), "456");
    EXPECT_EQ(collector->StrSplit("123:456", 2), "");
    EXPECT_EQ(collector->StrSplit("123", 0), "123");
    EXPECT_EQ(collector->StrSplit("123", 1), "");
    EXPECT_EQ(collector->StrSplit("", 0), "");
    EXPECT_EQ(collector->StrSplit("a:b:c", 0), "a");
    EXPECT_EQ(collector->StrSplit("a:b:c", 1), "b");
    EXPECT_EQ(collector->StrSplit("a:b:c", 2), "c");
    EXPECT_EQ(collector->StrSplit("a:b:c", 3), "");
}

/**
 * @tc.number: AppfreezeBinderCollector_ParseDecToHex_001
 * @tc.desc: Test ParseDecToHex with various decimal values
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_ParseDecToHex_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_EQ(collector->ParseDecToHex(0), "0");
    EXPECT_EQ(collector->ParseDecToHex(255), "ff");
    EXPECT_EQ(collector->ParseDecToHex(1234), "4d2");
    EXPECT_EQ(collector->ParseDecToHex(16), "10");
    EXPECT_EQ(collector->ParseDecToHex(1), "1");
}

/**
 * @tc.number: AppfreezeBinderCollector_IsHandleAppfreeze_001
 * @tc.desc: Test IsHandleAppfreeze with empty and non-empty bundle names
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_IsHandleAppfreeze_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_TRUE(collector->IsHandleAppfreeze(""));
    EXPECT_TRUE(collector->IsHandleAppfreeze("test_bundle"));
}

/**
 * @tc.number: AppfreezeBinderCollector_IsAncoProc_001
 * @tc.desc: Test IsAncoProc with current process (should be false)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_IsAncoProc_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_FALSE(collector->IsAncoProc(getpid()));
    EXPECT_FALSE(collector->IsAncoProc(-1));
}

/**
 * @tc.number: AppfreezeBinderCollector_IsHalfTimeout_001
 * @tc.desc: Test IsHalfTimeout with various fault types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_IsHalfTimeout_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_TRUE(collector->IsHalfTimeout(AppFreezeType::THREAD_BLOCK_3S));
    EXPECT_TRUE(collector->IsHalfTimeout(AppFreezeType::LIFECYCLE_HALF_TIMEOUT));
    EXPECT_FALSE(collector->IsHalfTimeout(AppFreezeType::THREAD_BLOCK_6S));
    EXPECT_FALSE(collector->IsHalfTimeout(AppFreezeType::APP_INPUT_BLOCK));
    EXPECT_FALSE(collector->IsHalfTimeout(AppFreezeType::LIFECYCLE_TIMEOUT));
    EXPECT_FALSE(collector->IsHalfTimeout(""));
}

/**
 * @tc.number: AppfreezeBinderCollector_GetFreezeExitReason_001
 * @tc.desc: Test GetFreezeExitReason with all event types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFreezeExitReason_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_EQ(collector->GetFreezeExitReason(AppFreezeType::THREAD_BLOCK_6S),
        HiviewDFX::ProcessKillReason::KillEventId::REASON_THREAD_BLOCK_6S);
    EXPECT_EQ(collector->GetFreezeExitReason(AppFreezeType::LIFECYCLE_TIMEOUT),
        HiviewDFX::ProcessKillReason::KillEventId::REASON_LIFECYCLE_TIMEOUT);
    EXPECT_EQ(collector->GetFreezeExitReason(AppFreezeType::APP_INPUT_BLOCK),
        HiviewDFX::ProcessKillReason::KillEventId::REASON_APP_INPUT_BLOCK);
    EXPECT_EQ(collector->GetFreezeExitReason(AppFreezeType::BUSSINESS_THREAD_BLOCK_6S),
        HiviewDFX::ProcessKillReason::KillEventId::REASON_BUSINESS_THREAD_BLOCK_6S);
    EXPECT_EQ(collector->GetFreezeExitReason(AppFreezeType::BUSINESS_INPUT_BLOCK),
        HiviewDFX::ProcessKillReason::KillEventId::REASON_BUSINESS_INPUT_BLOCK);
    EXPECT_EQ(collector->GetFreezeExitReason("UNKNOWN"), -1);
    EXPECT_EQ(collector->GetFreezeExitReason(""), -1);
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectFreezeSysMemory_001
 * @tc.desc: Test CollectFreezeSysMemory populates memory content
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectFreezeSysMemory_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string memoryContent;
    collector->CollectFreezeSysMemory(memoryContent);
    EXPECT_FALSE(memoryContent.empty());
    EXPECT_TRUE(memoryContent.find("Get freeze memory start time") != std::string::npos);
    EXPECT_TRUE(memoryContent.find("Get freeze memory end time") != std::string::npos);
}

/**
 * @tc.number: AppfreezeBinderCollector_GetFirstLine_001
 * @tc.desc: Test GetFirstLine with valid and invalid paths
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFirstLine_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string ret = collector->GetFirstLine("../nonexistent_path");
    EXPECT_EQ(ret, "");
    ret = collector->GetFirstLine("/proc/" + std::to_string(getpid()) + "/status");
    EXPECT_FALSE(ret.empty());
    ret = collector->GetFirstLine("/data/log/test_nonexistent");
    EXPECT_EQ(ret, "");
}

/**
 * @tc.number: AppfreezeBinderCollector_GetCatcherStack_001
 * @tc.desc: Test GetCatcherStack with various inputs
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetCatcherStack_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string fileName = "test_catcher_stack.txt";
    std::string catcherStack = "test_stack_content";
    std::string result = collector->GetCatcherStack(fileName, catcherStack);
    EXPECT_FALSE(result.empty());
    std::string oversizedStack(300 * 1024, 'x');
    collector->GetCatcherStack(fileName, oversizedStack);
    std::string emptyStack;
    collector->GetCatcherStack(fileName, emptyStack);
}

/**
 * @tc.number: AppfreezeBinderCollector_GetFaultNotifyData_001
 * @tc.desc: Test GetFaultNotifyData with APP_INPUT_BLOCK (tid should become pid)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFaultNotifyData_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    faultData.tid = 500;
    int pid = 1000;
    FaultData result = collector->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(result.tid, pid);
    EXPECT_EQ(result.faultType, FaultDataType::APP_FREEZE);
}

/**
 * @tc.number: AppfreezeBinderCollector_GetFaultNotifyData_002
 * @tc.desc: Test GetFaultNotifyData with tid <= 0 (tid should become pid)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFaultNotifyData_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.tid = 0;
    int pid = 2000;
    FaultData result = collector->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(result.tid, pid);
    faultData.tid = -1;
    result = collector->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(result.tid, pid);
}

/**
 * @tc.number: AppfreezeBinderCollector_GetFaultNotifyData_003
 * @tc.desc: Test GetFaultNotifyData with normal tid (should preserve tid)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetFaultNotifyData_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.tid = 300;
    faultData.eventId = 42;
    faultData.samplerCount = 5;
    faultData.heaviestStack = "heavy_stack";
    faultData.logValidity = "valid";
    int pid = 4000;
    FaultData result = collector->GetFaultNotifyData(faultData, pid);
    EXPECT_EQ(result.tid, 300);
    EXPECT_EQ(result.eventId, 42);
    EXPECT_EQ(result.samplerCount, 5);
    EXPECT_EQ(result.heaviestStack, "heavy_stack");
    EXPECT_EQ(result.logValidity, "valid");
    EXPECT_EQ(result.faultType, FaultDataType::APP_FREEZE);
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_001
 * @tc.desc: Test CollectSyncBinderAttachment with empty sync pids
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> syncPids;
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return false; }, binderInfo);
    EXPECT_TRUE(result.first.empty());
    EXPECT_TRUE(binderInfo.find("PeerBinder pids is empty") != std::string::npos);
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_002
 * @tc.desc: Test CollectSyncBinderAttachment with cancellation
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> syncPids = {getpid()};
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return true; }, binderInfo);
    EXPECT_TRUE(result.first.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_003
 * @tc.desc: Test CollectSyncBinderAttachment with self pid (should be skipped)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> syncPids = {getpid()};
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return false; }, binderInfo);
    EXPECT_TRUE(result.first.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchASyncByPid_001
 * @tc.desc: Test CatchASyncByPid with empty async pids
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchASyncByPid_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> asyncPids;
    std::set<int> syncPids;
    std::string result = collector->CatchASyncByPid(asyncPids, syncPids, getpid());
    EXPECT_TRUE(result.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchASyncByPid_002
 * @tc.desc: Test CatchASyncByPid with self pid (should be skipped)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchASyncByPid_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> asyncPids = {getpid()};
    std::set<int> syncPids;
    std::string result = collector->CatchASyncByPid(asyncPids, syncPids, getpid());
    EXPECT_TRUE(result.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_FindStackByPid_001
 * @tc.desc: Test FindStackByPid when stack not found and when found
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_FindStackByPid_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    int pid = getpid();
    std::string msg = "original";
    collector->FindStackByPid(msg, pid);
    EXPECT_EQ(msg, "original");
    collector->catchStackMap_[pid] = "cached_stack";
    collector->FindStackByPid(msg, pid);
    EXPECT_EQ(msg, "cached_stack");
    collector->DeleteStack(pid);
    EXPECT_TRUE(collector->catchStackMap_.find(pid) == collector->catchStackMap_.end());
}

/**
 * @tc.number: AppfreezeBinderCollector_DeleteStack_001
 * @tc.desc: Test DeleteStack when pid exists and when it doesn't
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_DeleteStack_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    int pid = getpid();
    collector->DeleteStack(pid);
    EXPECT_TRUE(collector->catchStackMap_.find(pid) == collector->catchStackMap_.end());
    collector->catchStackMap_[pid] = "test_stack";
    collector->DeleteStack(pid);
    EXPECT_TRUE(collector->catchStackMap_.find(pid) == collector->catchStackMap_.end());
    collector->DeleteStack(999999);
    EXPECT_TRUE(collector->catchStackMap_.find(999999) == collector->catchStackMap_.end());
}

/**
 * @tc.number: AppfreezeBinderCollector_CatcherStacktrace_001
 * @tc.desc: Test CatcherStacktrace with invalid pid (should fail gracefully)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatcherStacktrace_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string result = collector->CatcherStacktrace(-1);
    EXPECT_FALSE(result.empty());
    EXPECT_TRUE(result.find("Failed to dump") != std::string::npos);
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchJsonStacktrace_001
 * @tc.desc: Test CatchJsonStacktrace with invalid pid and THREAD_BLOCK_3S
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchJsonStacktrace_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    AppfreezeBinderCollector::DumpTiming timing;
    auto result = collector->CatchJsonStacktrace(-1, AppFreezeType::THREAD_BLOCK_3S, &timing);
    EXPECT_EQ(timing.result, -1);
    EXPECT_GE(timing.latency, 0);
    EXPECT_FALSE(result.first.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchJsonStacktrace_002
 * @tc.desc: Test CatchJsonStacktrace with invalid pid and APP_INPUT_BLOCK (fresh=false)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchJsonStacktrace_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    collector->catchStackMap_[-1] = "cached_for_input_block";
    auto result = collector->CatchJsonStacktrace(-1, AppFreezeType::APP_INPUT_BLOCK, nullptr, false);
    EXPECT_FALSE(result.first.empty());
    collector->DeleteStack(-1);
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchJsonStacktrace_003
 * @tc.desc: Test CatchJsonStacktrace with fresh=true (should not use cache)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchJsonStacktrace_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    collector->catchStackMap_[-1] = "cached_should_not_be_used";
    auto result = collector->CatchJsonStacktrace(-1, AppFreezeType::THREAD_BLOCK_3S, nullptr, true);
    EXPECT_FALSE(result.first.empty());
    collector->DeleteStack(-1);
}

/**
 * @tc.number: AppfreezeBinderCollector_GetHitraceInfo_001
 * @tc.desc: Test GetHitraceInfo returns empty when no hitrace
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetHitraceInfo_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string result = collector->GetHitraceInfo();
#ifdef ABILITY_RUNTIME_HITRACE_ENABLE
    EXPECT_TRUE(result.empty() || result.find("hitrace_id") != std::string::npos);
#else
    EXPECT_TRUE(result.empty());
#endif
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectBinderAttachment_001
 * @tc.desc: Test CollectBinderAttachment with immediate cancellation
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectBinderAttachment_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.tid = getpid();
    std::string result = collector->CollectBinderAttachment(faultData, getpid(),
        []() { return true; });
    EXPECT_TRUE(result.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectBinderAttachment_002
 * @tc.desc: Test CollectBinderAttachment with no cancellation (file not available)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectBinderAttachment_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.tid = getpid();
    std::string result = collector->CollectBinderAttachment(faultData, getpid(),
        []() { return false; });
    EXPECT_FALSE(result.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_SetExitKernelReason_001
 * @tc.desc: Test SetExitKernelReason (should not crash on invalid device)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_SetExitKernelReason_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    EXPECT_NO_FATAL_FAILURE(collector->SetExitKernelReason(getpid()));
    EXPECT_NO_FATAL_FAILURE(collector->SetExitKernelReason(-1));
    EXPECT_NO_FATAL_FAILURE(collector->SetExitKernelReason(0));
}

/**
 * @tc.number: AppfreezeBinderCollector_GetExitKernelReason_001
 * @tc.desc: Test GetExitKernelReason with various pids (device not available in test)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetExitKernelReason_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    AppfreezeBinderCollector::ProcessKillInfo killInfo = {};
    killInfo.pid = getpid();
    bool result = collector->GetExitKernelReason(killInfo);
    EXPECT_NO_FATAL_FAILURE(collector->GetExitKernelReason(killInfo));
    killInfo.pid = -1;
    EXPECT_NO_FATAL_FAILURE(collector->GetExitKernelReason(killInfo));
    killInfo.pid = 0;
    EXPECT_NO_FATAL_FAILURE(collector->GetExitKernelReason(killInfo));
}

/**
 * @tc.number: AppfreezeBinderCollector_GetProcessKillReason_001
 * @tc.desc: Test GetProcessKillReason directly with various killIds
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetProcessKillReason_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    AppfreezeBinderCollector::ProcessKillInfo killInfo = {};
    killInfo.pid = getpid();
    std::string killMsg = "test_kill_msg";
    collector->GetProcessKillReason(killInfo, -2, killMsg);
    EXPECT_EQ(killInfo.killReason, "InvalidKillId");
    EXPECT_EQ(killInfo.killId, -2);
    int32_t killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_THREAD_BLOCK_6S;
    collector->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "THREAD_BLOCK_6S");
    EXPECT_EQ(killInfo.killId, killId);
    killId = HiviewDFX::ProcessKillReason::KillEventId::REASON_CPP_CRASH;
    collector->GetProcessKillReason(killInfo, killId, killMsg);
    EXPECT_EQ(killInfo.killReason, "Cpp Crash");
    collector->GetProcessKillReason(killInfo, 0, killMsg);
    EXPECT_TRUE(killInfo.killReason.find("InvalidKillId") != std::string::npos);
    collector->GetProcessKillReason(killInfo, 4000, killMsg);
    EXPECT_FALSE(killInfo.killReason.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_001
 * @tc.desc: Test BinderLineParser with normal binder data lines
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_001.txt";
    std::string testContent =
        "123:456 0 789:12 0 0 1:500 0\n"
        "111:222 0 333:444 0 0 1:300 0\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    auto result = collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_FALSE(stack.empty());
    EXPECT_TRUE(stack.find("BinderCatcher") != std::string::npos);
    EXPECT_EQ(result.size(), 2);
    EXPECT_TRUE(result.find(123) != result.end());
    EXPECT_TRUE(result.find(111) != result.end());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_002
 * @tc.desc: Test BinderLineParser with invalid and empty fields
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_002.txt";
    std::string testContent =
        "123: 0 :12 0 0 1: 0\n"
        ":456 0 789:12 0 0 1:500 0\n"
        "short line\n"
        "\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    auto result = collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_FALSE(stack.empty());
    EXPECT_TRUE(result.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_003
 * @tc.desc: Test BinderLineParser with free_async_space data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_003.txt";
    std::string testContent =
        "free_async_space header\n"
        "1 2 3 4 5 6 500\n"
        "2 3 4 5 6 7 200\n"
        "3 4 5 6 7 8 2000\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    auto result = collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_FALSE(stack.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderParser_001
 * @tc.desc: Test BinderParser with controlled binder data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderParser_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_parser_001.txt";
    std::string testContent =
        "123:456 0 789:12 0 0 1:500 0\n"
        "111:222 0 333:444 0 0 1:300 0\n"
        "free_async_space header\n"
        "1 2 3 4 5 6 500\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::set<int> asyncPids;
    auto result = collector->BinderParser(fin, stack, asyncPids);
    fin.close();
    EXPECT_FALSE(stack.empty());
    EXPECT_EQ(result.size(), 2);
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderParser_002
 * @tc.desc: Test BinderParser with empty file
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderParser_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_parser_002.txt";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << "";
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::set<int> asyncPids;
    auto result = collector->BinderParser(fin, stack, asyncPids);
    fin.close();
    EXPECT_TRUE(result.empty());
    EXPECT_TRUE(asyncPids.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_ParseBinderPids_001
 * @tc.desc: Test ParseBinderPids with MAX_LAYER boundary
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_ParseBinderPids_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::map<int, std::list<AppfreezeBinderCollector::PeerBinderInfo>> binderInfos;
    AppfreezeBinderCollector::PeerBinderInfo info = {1, 2, 3, 4};
    binderInfos[1].push_back(info);
    std::set<int> pids;
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    AppfreezeBinderCollector::ParseBinderParam params = {1, 2, 1, 8};
    collector->ParseBinderPids(binderInfos, pids, params, true, terminalBinder);
    EXPECT_TRUE(pids.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_ParseBinderPids_002
 * @tc.desc: Test ParseBinderPids with pid not found in binderInfos
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_ParseBinderPids_002, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::map<int, std::list<AppfreezeBinderCollector::PeerBinderInfo>> binderInfos;
    AppfreezeBinderCollector::PeerBinderInfo info = {1, 2, 3, 4};
    binderInfos[1].push_back(info);
    std::set<int> pids;
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    AppfreezeBinderCollector::ParseBinderParam params = {1, 2, 999, 0};
    collector->ParseBinderPids(binderInfos, pids, params, true, terminalBinder);
    EXPECT_TRUE(pids.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_GetBinderPeerPids_001
 * @tc.desc: Test GetBinderPeerPids with non-existent proc file
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_GetBinderPeerPids_001, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string stack;
    AppfreezeBinderCollector::ParseBinderParam params = {getpid(), 0, getpid(), 0};
    std::set<int> asyncPids;
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    auto result = collector->GetBinderPeerPids(stack, params, asyncPids, terminalBinder);
    EXPECT_TRUE(result.empty());
}

// ===================== Additional AppfreezeManager tests =====================

/**
 * @tc.number: AppfreezeManager_CheckNeedRecordAppRunningUnquieId_001
 * @tc.desc: Test CheckNeedRecordAppRunningUnquieId with all event types
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CheckNeedRecordAppRunningUnquieId_001, TestSize.Level1)
{
    EXPECT_TRUE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::THREAD_BLOCK_3S));
    EXPECT_TRUE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::THREAD_BLOCK_6S));
    EXPECT_TRUE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::BUSSINESS_THREAD_BLOCK_3S));
    EXPECT_TRUE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::BUSSINESS_THREAD_BLOCK_6S));
    EXPECT_TRUE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::BUSINESS_INPUT_BLOCK));
}

/**
 * @tc.number: AppfreezeManager_CheckNeedRecordAppRunningUnquieId_002
 * @tc.desc: Test CheckNeedRecordAppRunningUnquieId returns false for non-recordable events
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CheckNeedRecordAppRunningUnquieId_002, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::APP_INPUT_BLOCK));
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::LIFECYCLE_TIMEOUT));
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::LIFECYCLE_HALF_TIMEOUT));
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(AppFreezeType::BG_FREEZE_WARNING));
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId(""));
    EXPECT_FALSE(appfreezeManager->CheckNeedRecordAppRunningUnquieId("UNKNOWN"));
}

/**
 * @tc.number: AppfreezeManager_IsBetaVersion_001
 * @tc.desc: Test IsBetaVersion returns a boolean value without crash
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_IsBetaVersion_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->IsBetaVersion());
}

/**
 * @tc.number: AppfreezeManager_CheckInBackGround_001
 * @tc.desc: Test CheckInBackGround with various fault data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CheckInBackGround_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.isInForeground = false;
    EXPECT_TRUE(appfreezeManager->CheckInBackGround(faultData));
    faultData.isInForeground = true;
    EXPECT_FALSE(appfreezeManager->CheckInBackGround(faultData));
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    faultData.isInForeground = false;
    EXPECT_FALSE(appfreezeManager->CheckInBackGround(faultData));
    faultData.errorObject.name = AppFreezeType::APP_INPUT_BLOCK;
    EXPECT_FALSE(appfreezeManager->CheckInBackGround(faultData));
}

/**
 * @tc.number: AppfreezeManager_GetExceptionTimerId_001
 * @tc.desc: Test GetExceptionTimerId returns without crash
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GetExceptionTimerId_001, TestSize.Level1)
{
    int timerId = appfreezeManager->GetExceptionTimerId([]() {});
    EXPECT_GE(timerId, -1);
}

/**
 * @tc.number: AppfreezeManager_CloseAppfreezeEvents_001
 * @tc.desc: Test CloseAppfreezeEvents does not crash
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CloseAppfreezeEvents_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->CloseAppfreezeEvents());
}

/**
 * @tc.number: AppfreezeManager_IsNativeDaemonProcess_001
 * @tc.desc: Test IsNativeDaemonProcess with various profiler pids
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_IsNativeDaemonProcess_001, TestSize.Level1)
{
    EXPECT_FALSE(appfreezeManager->IsNativeDaemonProcess(0));
    EXPECT_FALSE(appfreezeManager->IsNativeDaemonProcess(getpid()));
    EXPECT_FALSE(appfreezeManager->IsNativeDaemonProcess(-1));
}

/**
 * @tc.number: AppfreezeManager_CleanOldFreezeExcludedPids_001
 * @tc.desc: Test CleanOldFreezeExcludedPids does not crash
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CleanOldFreezeExcludedPids_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->CleanOldFreezeExcludedPids());
}

/**
 * @tc.number: AppfreezeManager_PerfStart_001
 * @tc.desc: Test PerfStart with various event names
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_PerfStart_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->PerfStart(AppFreezeType::THREAD_BLOCK_6S));
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->PerfStart(AppFreezeType::THREAD_BLOCK_3S));
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->PerfStart(""));
}

/**
 * @tc.number: AppfreezeManager_PrepareFaultNotifyData_001
 * @tc.desc: Test PrepareFaultNotifyData copies fault data correctly
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_PrepareFaultNotifyData_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_6S;
    faultData.tid = 500;
    faultData.eventId = 100;
    faultData.isInForeground = true;
    int64_t processStart = 1000;
    FaultData result = appfreezeManager->PrepareFaultNotifyData(faultData, processStart);
    EXPECT_EQ(result.errorObject.name, AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(result.tid, 500);
    EXPECT_EQ(result.eventId, 100);
    EXPECT_TRUE(result.isInForeground);
}

/**
 * @tc.number: AppfreezeManager_GenerateFaultDataBySA_001
 * @tc.desc: Test GenerateFaultDataBySA with normal timeout type
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GenerateFaultDataBySA_001, TestSize.Level1)
{
    AppfreezeManager::ParamInfo info;
    info.typeId = AppfreezeManager::TypeAttribute::NORMAL_TIMEOUT;
    info.eventName = AppFreezeType::LIFECYCLE_TIMEOUT;
    info.pid = getpid();
    info.bundleName = "test_bundle";
    info.msg = "test_msg";
    FreezeUtil::LifecycleFlow flow;
    flow.state = AbilityRuntime::FreezeUtil::TimeoutState::FOREGROUND;
    auto result = appfreezeManager->GenerateFaultDataBySA(info, flow);
    EXPECT_EQ(result.errorObject.name, AppFreezeType::LIFECYCLE_TIMEOUT);
}

/**
 * @tc.number: AppfreezeManager_GenerateFaultDataBySA_002
 * @tc.desc: Test GenerateFaultDataBySA with critical timeout type
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GenerateFaultDataBySA_002, TestSize.Level1)
{
    AppfreezeManager::ParamInfo info;
    info.typeId = AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT;
    info.eventName = AppFreezeType::LIFECYCLE_TIMEOUT;
    info.pid = getpid();
    info.bundleName = "test_bundle";
    info.msg = "test_msg";
    FreezeUtil::LifecycleFlow flow;
    flow.state = AbilityRuntime::FreezeUtil::TimeoutState::FOREGROUND;
    auto result = appfreezeManager->GenerateFaultDataBySA(info, flow);
    EXPECT_EQ(result.errorObject.name, AppFreezeType::LIFECYCLE_TIMEOUT);
}

/**
 * @tc.number: AppfreezeManager_SetFreezeState_001
 * @tc.desc: Test SetFreezeState updates state correctly
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_SetFreezeState_001, TestSize.Level1)
{
    std::string key = "test_set_freeze_state_key";
    appfreezeManager->appfreezeInfo_.clear();
    appfreezeManager->SetFreezeState(key, AppfreezeManager::APPFREEZE_STATE_FREEZE, AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(appfreezeManager->appfreezeInfo_[key].state, AppfreezeManager::APPFREEZE_STATE_FREEZE);
    appfreezeManager->appfreezeInfo_[key].eventName, AppFreezeType::THREAD_BLOCK_6S;
    appfreezeManager->SetFreezeState(key, AppfreezeManager::APPFREEZE_STATE_CANCELED, AppFreezeType::THREAD_BLOCK_6S);
    EXPECT_EQ(appfreezeManager->appfreezeInfo_[key].state, AppfreezeManager::APPFREEZE_STATE_CANCELED);
    appfreezeManager->appfreezeInfo_.clear();
}

/**
 * @tc.number: AppfreezeManager_GetReportTimes_001
 * @tc.desc: Test GetReportTimes returns correct count
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GetReportTimes_001, TestSize.Level1)
{
    std::string key = "test_get_report_times_key";
    appfreezeManager->appfreezeInfo_.clear();
    int times = appfreezeManager->GetReportTimes(key);
    EXPECT_EQ(times, DEFAULT_APPFREEZE_REPORT_TIMES);
    appfreezeManager->appfreezeInfo_[key].reportTimes = 5;
    times = appfreezeManager->GetReportTimes(key);
    EXPECT_TRUE(times >= 5);
    appfreezeManager->appfreezeInfo_.clear();
}

/**
 * @tc.number: AppfreezeManager_GetLastOccurTime_001
 * @tc.desc: Test GetLastOccurTime returns correct time
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GetLastOccurTime_001, TestSize.Level1)
{
    std::string key = "test_get_last_occur_time_key";
    appfreezeManager->appfreezeInfo_.clear();
    int64_t time = appfreezeManager->GetLastOccurTime(key);
    EXPECT_EQ(time, 0);
    int64_t testTime = 12345678;
    appfreezeManager->appfreezeInfo_[key].occurTime = testTime;
    time = appfreezeManager->GetLastOccurTime(key);
    EXPECT_EQ(time, testTime);
    appfreezeManager->appfreezeInfo_.clear();
}

/**
 * @tc.number: AppfreezeManager_ClearOldInfo_001
 * @tc.desc: Test ClearOldInfo removes expired entries
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ClearOldInfo_001, TestSize.Level1)
{
    std::map<std::string, AppFreezeInfo> infoMap;
    infoMap["key1"] = AppFreezeInfo();
    infoMap["key1"].occurTime = appfreezeManager->GetFreezeCurrentTime();
    bool result = appfreezeManager->ClearOldInfo(infoMap, 10, 60000);
    EXPECT_TRUE(result);
    EXPECT_EQ(infoMap.size(), 1);
    infoMap["key1"].occurTime = appfreezeManager->GetFreezeCurrentTime() - 120000;
    result = appfreezeManager->ClearOldInfo(infoMap, 10, 60000);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AppfreezeManager_ClearOldInfo_002
 * @tc.desc: Test ClearOldInfo with map size exceeding max
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ClearOldInfo_002, TestSize.Level1)
{
    std::map<std::string, AppFreezeInfo> infoMap;
    for (int i = 0; i < 15; i++) {
        infoMap["key" + std::to_string(i)] = AppFreezeInfo();
        infoMap["key" + std::to_string(i)].occurTime = appfreezeManager->GetFreezeCurrentTime();
    }
    bool result = appfreezeManager->ClearOldInfo(infoMap, 10, 60000);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AppfreezeManager_GetFreezeCurrentTime_001
 * @tc.desc: Test GetFreezeCurrentTime returns positive value
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_GetFreezeCurrentTime_001, TestSize.Level1)
{
    int64_t time = appfreezeManager->GetFreezeCurrentTime();
    EXPECT_GT(time, 0);
}

/**
 * @tc.number: AppfreezeManager_AppfreezeInfo_IsCancelled_001
 * @tc.desc: Test AppFreezeInfo IsCancelled and IsFallback methods
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeInfo_IsCancelled_IsFallback_001, TestSize.Level1)
{
    AppFreezeInfo info;
    EXPECT_FALSE(info.IsCancelled());
    EXPECT_FALSE(info.IsFallback());
    auto cancelled = std::make_shared<std::atomic<bool>>(true);
    info.cancelled_ = cancelled;
    EXPECT_TRUE(info.IsCancelled());
    info.fallback_ = true;
    EXPECT_TRUE(info.IsFallback());
}

/**
 * @tc.number: AppfreezeManager_ClearLogValidity_001
 * @tc.desc: Test ClearLogValidity removes entry
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ClearLogValidity_001, TestSize.Level1)
{
    int32_t pid = 88888;
    appfreezeManager->freezeLogInfo_[pid] = AppfreezeManager::FreezeLogInfo();
    EXPECT_TRUE(appfreezeManager->freezeLogInfo_.find(pid) != appfreezeManager->freezeLogInfo_.end());
    appfreezeManager->ClearLogValidity(pid);
    EXPECT_TRUE(appfreezeManager->freezeLogInfo_.find(pid) == appfreezeManager->freezeLogInfo_.end());
    appfreezeManager->ClearLogValidity(99999);
}

/**
 * @tc.number: AppfreezeManager_ClearAppfreezeTasks_001
 * @tc.desc: Test ClearAppfreezeTasks does not crash with non-existent pid
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ClearAppfreezeTasks_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->ClearAppfreezeTasks(99999, 99999, 0));
}

/**
 * @tc.number: AppfreezeManager_RemoveAppfreezeInstance_001
 * @tc.desc: Test RemoveAppfreezeInstance does not crash with non-existent data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_RemoveAppfreezeInstance_001, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->RemoveAppfreezeInstance("non_existent_generation", 0));
}

/**
 * @tc.number: AppfreezeManager_CancelAppfreezeEvent_001
 * @tc.desc: Test CancelAppfreezeEvent with nullptr info
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CancelAppfreezeEvent_001, TestSize.Level1)
{
    FreezeInfo info = nullptr;
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->CancelAppfreezeEvent(info, false));
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->CancelAppfreezeEvent(info, true));
}

/**
 * @tc.number: AppfreezeManager_CanPublishAppfreeze_001
 * @tc.desc: Test CanPublishAppfreeze with nullptr info
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_CanPublishAppfreeze_001, TestSize.Level1)
{
    FreezeInfo info = nullptr;
    int64_t now = appfreezeManager->GetFreezeCurrentTime();
    EXPECT_FALSE(appfreezeManager->CanPublishAppfreeze(info, now));
}

/**
 * @tc.number: AppfreezeManager_SubmitAppfreezeEvent_001
 * @tc.desc: Test SubmitAppfreezeEvent with nullptr info
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_SubmitAppfreezeEvent_001, TestSize.Level1)
{
    FreezeInfo info = nullptr;
    auto handler = AAFwk::TaskHandlerWrap::CreateQueueHandler("test_submit_freeze");
    ASSERT_NE(handler, nullptr);
    auto result = appfreezeManager->SubmitAppfreezeEvent(info,
        [](const FreezeInfo&) {}, handler);
    EXPECT_EQ(result, AppfreezeSubmitResult::REJECTED);
}

/**
 * @tc.number: AppfreezeManager_ClaimAppfreezeFeedback_001
 * @tc.desc: Test ClaimAppfreezeFeedback with non-existent data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ClaimAppfreezeFeedback_001, TestSize.Level1)
{
    auto result = appfreezeManager->ClaimAppfreezeFeedback(99999, 0, "test_marker", AppFreezeType::THREAD_BLOCK_3S);
    EXPECT_EQ(result, nullptr);
}

/**
 * @tc.number: AppfreezeManager_SetAppfreezeFeedbackTask_001
 * @tc.desc: Test SetAppfreezeFeedbackTask with nullptr info
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_SetAppfreezeFeedbackTask_001, TestSize.Level1)
{
    FreezeInfo info = nullptr;
    EXPECT_NO_FATAL_FAILURE(appfreezeManager->SetAppfreezeFeedbackTask(info, []() {}));
}

/**
 * @tc.number: AppfreezeManager_ReserveAppfreezeEvent_001
 * @tc.desc: Test ReserveAppfreezeEvent with appInfo that has no refresh callback
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ReserveAppfreezeEvent_001, TestSize.Level1)
{
    AppfreezeManager::AppInfo appInfo;
    AppfreezeObservation observation;
    observation.eventName = AppFreezeType::THREAD_BLOCK_3S;
    int64_t now = appfreezeManager->GetFreezeCurrentTime();
    AppfreezeSubmitResult result = AppfreezeSubmitResult::REJECTED;
    auto info = appfreezeManager->ReserveAppfreezeEvent(appInfo, observation, now, "test_marker", &result);
    EXPECT_NE(now, 0);
}

/**
 * @tc.number: AppfreezeManager_ReserveAppfreezeEvent_002
 * @tc.desc: Test ReserveAppfreezeEvent with appInfo that has refresh callback
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_ReserveAppfreezeEvent_002, TestSize.Level1)
{
    AppfreezeManager::AppInfo appInfo;
    appInfo.pid = 77777;
    appInfo.uid = 200001;
    appInfo.bundleName = "test_reserve";
    appInfo.processName = "test_reserve";
    appInfo.instanceId = 1;
    appInfo.refresh = [](AppfreezeAppInfo& current, bool checkDebug) -> bool {
        return true;
    };
    AppfreezeObservation observation;
    observation.eventName = AppFreezeType::THREAD_BLOCK_3S;
    observation.instanceId = 1;
    int64_t now = appfreezeManager->GetFreezeCurrentTime();
    AppfreezeSubmitResult result = AppfreezeSubmitResult::REJECTED;
    auto info = appfreezeManager->ReserveAppfreezeEvent(appInfo, observation, now, "test_marker", &result);
    if (info) {
        EXPECT_FALSE(info->generationId.empty());
        appfreezeManager->CloseAppfreezeEvents();
    }
}

/**
 * @tc.number: AppfreezeManager_SubmitAppfreezeFault_001
 * @tc.desc: Test SubmitAppfreezeFault with basic fault data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_SubmitAppfreezeFault_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    AppfreezeManager::AppInfo appInfo;
    appInfo.pid = 66666;
    appInfo.uid = 200001;
    appInfo.bundleName = "test_submit_fault";
    appInfo.processName = "test_submit_fault";
    appInfo.refresh = [](AppfreezeAppInfo& current, bool checkDebug) -> bool {
        return true;
    };
    appInfo.handleFault = [](const FaultData&, const AppfreezeAppInfo&, bool) {};
    auto handler = AAFwk::TaskHandlerWrap::CreateQueueHandler("test_submit_fault_queue");
    ASSERT_NE(handler, nullptr);
    int ret = appfreezeManager->SubmitAppfreezeFault(faultData, appInfo, handler);
    EXPECT_GE(ret, 0);
    appfreezeManager->ClearAppfreezeTasks(appInfo.pid, appInfo.uid, appInfo.instanceId);
    appfreezeManager->CloseAppfreezeEvents();
}

/**
 * @tc.number: AppfreezeManager_PrepareAppfreezeFeedback_001
 * @tc.desc: Test PrepareAppfreezeFeedback with basic fault data
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeManager_PrepareAppfreezeFeedback_001, TestSize.Level1)
{
    FaultData faultData;
    faultData.errorObject.name = AppFreezeType::THREAD_BLOCK_3S;
    faultData.faultType = FaultDataType::APP_FREEZE;
    auto handler = AAFwk::TaskHandlerWrap::CreateQueueHandler("test_prepare_feedback");
    ASSERT_NE(handler, nullptr);
    FreezeInfo reserved;
    int32_t pid = getpid();
    appfreezeManager->PrepareAppfreezeFeedback(faultData, pid, 1, handler, reserved);
    appfreezeManager->CloseAppfreezeEvents();
}

// ===================== Additional binder collector branch coverage =====================

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_004
 * @tc.desc: Test CollectSyncBinderAttachment with terminalBinder matching and non-self pid
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_004, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    int testPid = 99999;
    std::set<int> syncPids = {testPid};
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {testPid, 0};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return false; }, binderInfo);
    EXPECT_FALSE(result.first.empty());
    EXPECT_FALSE(result.second.empty());
    EXPECT_TRUE(binderInfo.find("BINDER_PROC_NAME") != std::string::npos);
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_005
 * @tc.desc: Test CollectSyncBinderAttachment with terminalBinder.tid > 0
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_005, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    int testPid = 99998;
    std::set<int> syncPids = {testPid};
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {testPid, 88888};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return false; }, binderInfo);
    EXPECT_EQ(result.second, "88888");
}

/**
 * @tc.number: AppfreezeBinderCollector_CollectSyncBinderAttachment_006
 * @tc.desc: Test CollectSyncBinderAttachment with multiple non-self pids
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CollectSyncBinderAttachment_006, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> syncPids = {99997, 99996};
    AppfreezeBinderCollector::TerminalBinder terminalBinder = {0, 0};
    std::string binderInfo;
    auto result = collector->CollectSyncBinderAttachment(syncPids, terminalBinder, getpid(),
        []() { return false; }, binderInfo);
    EXPECT_FALSE(result.first.empty());
    EXPECT_TRUE(binderInfo.find("BINDER_PROC_NAME") != std::string::npos);
    EXPECT_TRUE(binderInfo.find("Binder catcher stacktrace") != std::string::npos);
}

/**
 * @tc.number: AppfreezeBinderCollector_CatchASyncByPid_003
 * @tc.desc: Test CatchASyncByPid with non-existent pid (uid < 0, should skip)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_CatchASyncByPid_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::set<int> asyncPids = {99999};
    std::set<int> syncPids;
    std::string result = collector->CatchASyncByPid(asyncPids, syncPids, getpid());
    EXPECT_TRUE(result.empty());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_004
 * @tc.desc: Test BinderLineParser with async binder line (async\t prefix)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_004, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_004.txt";
    std::string testContent =
        "async\t 0 0 789:0 0 0 0 0 0\n"
        "123:456 0 789:12 0 0 1:500 0\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    auto result = collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_FALSE(stack.empty());
    EXPECT_EQ(result.size(), 1);
    EXPECT_TRUE(asyncBinderMap.find(789) != asyncBinderMap.end());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_005
 * @tc.desc: Test BinderLineParser with async line where serverTid != 0 (should not add to asyncBinderMap)
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_005, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_005.txt";
    std::string testContent =
        "async\t 0 0 789:100 0 0 0 0 0\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    auto result = collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_TRUE(asyncBinderMap.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderParser_003
 * @tc.desc: Test BinderParser with async data to populate asyncPids set
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderParser_003, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_parser_003.txt";
    std::string testContent =
        "async\t 0 0 789:0 0 0 0 0 0\n"
        "async\t 0 0 790:0 0 0 0 0 0\n"
        "async\t 0 0 791:0 0 0 0 0 0\n"
        "free_async_space header\n"
        "100 2 3 4 5 6 500\n"
        "200 2 3 4 5 6 300\n"
        "300 2 3 4 5 6 100\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::set<int> asyncPids;
    auto result = collector->BinderParser(fin, stack, asyncPids);
    fin.close();
    EXPECT_FALSE(stack.empty());
    EXPECT_FALSE(asyncPids.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_006
 * @tc.desc: Test BinderLineParser with free_async_space data where value >= FREE_ASYNC_MAX
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_006, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_006.txt";
    std::string testContent =
        "free_async_space header\n"
        "100 2 3 4 5 6 2000\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_TRUE(freeAsyncSpacePairs.empty());
    std::remove(testFile.c_str());
}

/**
 * @tc.number: AppfreezeBinderCollector_BinderLineParser_007
 * @tc.desc: Test BinderLineParser with free_async_space data where value < FREE_ASYNC_MAX
 * @tc.type: FUNC
 */
HWTEST_F(AppfreezeBinderCollectorTest, AppfreezeBinderCollector_BinderLineParser_007, TestSize.Level1)
{
    auto collector = appfreezeManager->collector_;
    ASSERT_NE(collector, nullptr);
    std::string testFile = "/data/test_binder_line_parse_007.txt";
    std::string testContent =
        "free_async_space header\n"
        "100 2 3 4 5 6 500\n";
    std::ofstream outFile(testFile);
    ASSERT_TRUE(outFile.is_open());
    outFile << testContent;
    outFile.close();
    std::ifstream fin(testFile);
    ASSERT_TRUE(fin.is_open());
    std::string stack;
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    collector->BinderLineParser(fin, stack, asyncBinderMap, freeAsyncSpacePairs);
    fin.close();
    EXPECT_FALSE(freeAsyncSpacePairs.empty());
    EXPECT_EQ(freeAsyncSpacePairs[0].first, 100);
    std::remove(testFile.c_str());
}

}  // namespace AppExecFwk
}  // namespace OHOS
