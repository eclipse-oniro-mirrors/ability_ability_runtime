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
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "accesstoken_kit.h"
#include "mock_crypto_helper.h"
#include "mock_ipc_skeleton.h"
#include "mock_parameter.h"
#include "mock_saf_agent_fence.h"
#include "nativetoken_kit.h"
#include "saf_result_code.h"
#include "token_setproc.h"

// Workaround to access private members for testing
// NOLINTNEXTLINE(g.nam.03-cpp): Redefining C++ keyword 'private' for unit testing
#define private public
#include "task_mgr/task_manager_service.h"
#include "task_mgr/task_priority_judge.h"
#include "task_mgr/process_schedule.h"
#include "app_mgr_service.h"
#undef private

#include "ability_manager_errors.h"
#include "app_mgr_service_dump_error_code.h"
#include "errors.h"
#include "hilog_tag_wrapper.h"
#include "isystem_ability_status_change.h"
#include "message_parcel.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int32_t TEST_CREATOR_UID = 20000001;
constexpr int32_t TEST_OTHER_UID = 20000002;
constexpr pid_t TEST_CREATOR_PID = 100;
constexpr pid_t TEST_OTHER_PID = 101;
constexpr pid_t TEST_MANAGED_PID = 4321;
constexpr AttributionId TEST_UNKNOWN_ATTRIBUTION_ID = 9999;
constexpr int32_t TEST_HIDUMPER_SERVICE_UID = 1212;
constexpr int32_t TEST_TARGET_UID = 20000003;
constexpr int32_t TEST_AIMGR_SERVICE_UID = 3092;
constexpr int32_t TEST_FOUNDATION_UID = 5523;
constexpr int64_t TEST_SLEEP_MILLIS = 20;
// same bit the access token kit checks in IsSystemAppByFullTokenID
constexpr uint64_t TEST_SYSTEM_APP_FLAG = (1ULL << 32);
// Registrant-channel stamps as applied by the app_mgr_service trusted gate
// (raw GetCallingUid at the moment of the climgr IPC).
constexpr int32_t TEST_CLI_OWNER_UID = AIMGR_SERVICE_UID;  // direct climgr channel
constexpr pid_t TEST_CLI_OWNER_PID = 300;                   // the aimgr process pid
constexpr pid_t TEST_CLI_OWNER_RELOADED_PID = 301;
const std::string TEST_TASK_PREFIX = "tms_tdd_";

std::string MakeTaskId(const std::string &tag)
{
    return TEST_TASK_PREFIX + tag;
}

// Builds the task options; timeout defaults to 0 = unspecified.
AgentTaskOptions MakeTaskOptions(int32_t timeout = 0)
{
    AgentTaskOptions options;
    options.timeout = timeout;
    return options;
}

// Clears the process schedule index so service-level tests observe only their own
// attributions; the singleton is shared process-wide.
void ResetScheduleState()
{
    auto &sched = ProcessSchedule::GetInstance();
    std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
    sched.taskToPids_.clear();
    sched.pidEntries_.clear();
}

// Clears the judge inputs so a task started in a service test gets the deterministic
// fallback level MEDIUM (spec R-7); the judge singleton is shared process-wide.
void ResetJudgeState()
{
    auto &judge = TaskPriorityJudge::GetInstance();
    std::lock_guard<std::mutex> lock(judge.judgeMutex_);
    judge.trackedPids_.clear();
    judge.fgAbilities_.clear();
    judge.loadLevel_ = -1;
    judge.foregroundSeeder_ = nullptr;
}

// Mirror of AppMgrServiceInner::IsFoundationCall: the foundation process uid.
constexpr int32_t FOUNDATION_UID = 5523;

void SetTestCaller(int32_t uid, pid_t pid)
{
    IPCSkeleton::SetCallingUid(uid);
    IPCSkeleton::SetCallingPid(pid);
}

void SetNativeTokenForTaskTest()
{
    const char *perms[] = {
        "ohos.permission.DUMP",
        "ohos.permission.GET_RUNNING_INFO",
    };
    NativeTokenInfoParams infoInstance = {
        .dcapsNum = 0,
        .permsNum = static_cast<int32_t>(sizeof(perms) / sizeof(perms[0])),
        .aclsNum = 0,
        .dcaps = nullptr,
        .perms = perms,
        .acls = nullptr,
        .aplStr = "system_core",
    };
    infoInstance.processName = "task_manager_service_test";
    uint64_t tokenId = GetAccessTokenId(&infoInstance);
    SetSelfTokenID(tokenId);
    Security::AccessToken::AccessTokenKit::ReloadNativeTokenInfo();
    IPCSkeleton::SetCallingTokenID(static_cast<pid_t>(tokenId));
    // IsSystemAppCall checks the full token id; mark the native token as a system app
    IPCSkeleton::SetCallingFullTokenID(tokenId | TEST_SYSTEM_APP_FLAG);
}

void SetFoundationTokenForTaskTest()
{
    const char *perms[] = {
        "ohos.permission.DUMP",
        "ohos.permission.GET_RUNNING_INFO",
    };
    NativeTokenInfoParams infoInstance = {
        .dcapsNum = 0,
        .permsNum = static_cast<int32_t>(sizeof(perms) / sizeof(perms[0])),
        .aclsNum = 0,
        .dcaps = nullptr,
        .perms = perms,
        .acls = nullptr,
        .aplStr = "system_core",
    };
    infoInstance.processName = "foundation";
    uint64_t tokenId = GetAccessTokenId(&infoInstance);
    SetSelfTokenID(tokenId);
    Security::AccessToken::AccessTokenKit::ReloadNativeTokenInfo();
    IPCSkeleton::SetCallingTokenID(static_cast<pid_t>(tokenId));
    IPCSkeleton::SetCallingFullTokenID(tokenId | TEST_SYSTEM_APP_FLAG);
}

class FoundationTokenGuard {
public:
    FoundationTokenGuard()
    {
        SetFoundationTokenForTaskTest();
    }
    ~FoundationTokenGuard()
    {
        SetNativeTokenForTaskTest();
    }
};

std::vector<std::u16string> MakeDumpArgs(const std::vector<std::string> &args)
{
    std::vector<std::u16string> u16Args;
    for (const auto &arg : args) {
        u16Args.emplace_back(Str8ToStr16(arg));
    }
    return u16Args;
}
}  // namespace

class TaskManagerServiceTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp(void);
    void TearDown(void);
};

void TaskManagerServiceTest::SetUpTestCase(void)
{
    SetNativeTokenForTaskTest();
}

void TaskManagerServiceTest::TearDownTestCase(void)
{}

void TaskManagerServiceTest::SetUp(void)
{
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}

void TaskManagerServiceTest::TearDown(void)
{
    OHOS::Security::SAF::SetMockFenceResult(SAF_SUCCESS);
    OHOS::Security::SAF::SetMockFenceToken({});
    SetMockCryptoFunc(nullptr);
    TaskManagerService::GetInstance().SetPidValidator(nullptr);
}

/**
 * @tc.number: TaskManagerService_HelperToString_0100
 * @tc.name: finish reason and priority to string
 * @tc.desc: verify the string conversion helpers of task finish reason and priority.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_HelperToString_0100, TestSize.Level1)
{
    EXPECT_STREQ(TaskFinishReasonToString(TaskFinishReason::FINISHED_BY_CALLER), "caller");
    EXPECT_STREQ(TaskFinishReasonToString(TaskFinishReason::FINISHED_BY_TIMEOUT), "timeout");
    EXPECT_STREQ(TaskFinishReasonToString(TaskFinishReason::FINISHED_BY_CREATOR_DIED), "creatorDied");
    EXPECT_STREQ(TaskFinishReasonToString(static_cast<TaskFinishReason>(-1)), "unknown");

    EXPECT_STREQ(TaskPriorityToString(TASK_PRIORITY_LOW), "LOW(100)");
    EXPECT_STREQ(TaskPriorityToString(TASK_PRIORITY_MEDIUM), "MEDIUM(200)");
    EXPECT_STREQ(TaskPriorityToString(TASK_PRIORITY_HIGH), "HIGH(300)");
    EXPECT_STREQ(TaskPriorityToString(0), "INVALID");
}

/**
 * @tc.number: TaskManagerService_AttributionToolToString_0100
 * @tc.name: attribution tool string conversion
 * @tc.desc: verify the string conversion helpers of the attribution tool.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributionToolToString_0100, TestSize.Level1)
{
    EXPECT_STREQ(AttributionToolToString(AttributionTool::INSIGHT), "insight");
    EXPECT_STREQ(AttributionToolToString(AttributionTool::CLI), "cli");
    EXPECT_STREQ(AttributionToolToString(AttributionTool::A2A), "a2a");
    EXPECT_STREQ(AttributionToolToString(AttributionTool::ABILITY), "ability");
    EXPECT_STREQ(AttributionToolToString(AttributionTool::VIRTUAL_SCREEN_ABILITY), "virtual_screen_ability");
    EXPECT_STREQ(AttributionToolToString(AttributionTool::UNKNOWN), "unknown");

    EXPECT_EQ(AttributionToolFromString("insight"), AttributionTool::INSIGHT);
    EXPECT_EQ(AttributionToolFromString("cli"), AttributionTool::CLI);
    EXPECT_EQ(AttributionToolFromString("a2a"), AttributionTool::A2A);
    EXPECT_EQ(AttributionToolFromString("ability"), AttributionTool::ABILITY);
    EXPECT_EQ(AttributionToolFromString("virtual_screen_ability"), AttributionTool::VIRTUAL_SCREEN_ABILITY);
    EXPECT_EQ(AttributionToolFromString("virtual"), AttributionTool::UNKNOWN);
    EXPECT_EQ(AttributionToolFromString("not_a_tool"), AttributionTool::UNKNOWN);
}

/**
 * @tc.number: TaskManagerService_StartTask_0100
 * @tc.name: start task with valid params
 * @tc.desc: a valid task is started and visible in the active task dump.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    std::string dump = service.DumpActiveTasks();
    EXPECT_NE(dump.find(taskId), std::string::npos);
    EXPECT_NE(dump.find("priority [MEDIUM(200)]"), std::string::npos);
    EXPECT_NE(dump.find("creator uid [" + std::to_string(TEST_CREATOR_UID) + "]"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    EXPECT_EQ(service.DumpActiveTasks().find(taskId), std::string::npos);
}

/**
 * @tc.number: TaskManagerService_StartTask_0200
 * @tc.name: start multiple tasks, priorities judged by the system
 * @tc.desc: without any foreground/load input the judge falls back to MEDIUM for every task,
 *           so several started tasks all carry the judged fallback level.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0200, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::vector<std::string> taskIds = {
        MakeTaskId("start_0200_first"),
        MakeTaskId("start_0200_second"),
        MakeTaskId("start_0200_third"),
    };
    for (const auto &taskId : taskIds) {
        EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    }
    std::string dump = service.DumpActiveTasks();
    for (const auto &taskId : taskIds) {
        EXPECT_NE(dump.find("task ID #" + taskId), std::string::npos);
    }
    EXPECT_NE(dump.find("priority [MEDIUM(200)]"), std::string::npos);
    for (const auto &taskId : taskIds) {
        EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    }
}

/**
 * @tc.number: TaskManagerService_StartTask_0300
 * @tc.name: start task records the judged priority
 * @tc.desc: the priority is judged by the system at creation; with no foreground/load
 *           input the fallback level MEDIUM is recorded.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0300, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_0300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_MEDIUM);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_0400
 * @tc.name: start task with invalid task id
 * @tc.desc: an empty or over-length task id is rejected.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0400, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    EXPECT_EQ(service.StartTask("", MakeTaskOptions(0)), AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTaskId(TASK_ID_MAX_LEN + 1, 'a');
    EXPECT_EQ(service.StartTask(tooLongTaskId, MakeTaskOptions(0)), AAFwk::INVALID_PARAMETERS_ERR);
}

/**
 * @tc.number: TaskManagerService_StartTask_0500
 * @tc.name: start task with boundary task id length
 * @tc.desc: the task id length boundary 1 and 256 bytes are accepted.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0500, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string minLenTaskId = MakeTaskId("a");
    std::string maxLenTaskId(TASK_ID_MAX_LEN, 'b');
    EXPECT_EQ(service.StartTask(minLenTaskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.StartTask(maxLenTaskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.FinishTask(minLenTaskId), ERR_OK);
    EXPECT_EQ(service.FinishTask(maxLenTaskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_0600
 * @tc.name: start a duplicated task
 * @tc.desc: starting an existing task id fails and keeps the original task.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0600, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_0600");
    ResetJudgeState();
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), AAFwk::ERR_TASK_ALREADY_EXISTS);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_MEDIUM);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_0800
 * @tc.name: start task with a valid timeout records the per-task window
 * @tc.desc: a started task records the given timeout seconds and the creation window
 *           is computed from the per-task value instead of the system parameter.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0800, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_0800");
    constexpr int32_t timeoutSeconds = 60;
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(timeoutSeconds)), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].timeoutSeconds, timeoutSeconds);
        int64_t windowMillis = service.tasks_[taskId].deadlineMillis - service.tasks_[taskId].createTimeMillis;
        EXPECT_GT(windowMillis, (timeoutSeconds - 1) * 1000);
        EXPECT_LT(windowMillis, (timeoutSeconds + 1) * 1000);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_0900
 * @tc.name: start task without a timeout keeps the system parameter window
 * @tc.desc: timeout 0 means unspecified: the record stores the resolved system
 *           parameter window (default 600 seconds) at creation.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_0900, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_0900");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].timeoutSeconds, service.GetTimeoutSeconds());
        int64_t windowMillis = service.tasks_[taskId].deadlineMillis - service.tasks_[taskId].createTimeMillis;
        EXPECT_GT(windowMillis, (TASK_DEFAULT_TIMEOUT_SECONDS - 1) * 1000);
        EXPECT_LT(windowMillis, (TASK_DEFAULT_TIMEOUT_SECONDS + 1) * 1000);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_1000
 * @tc.name: start task with boundary timeouts 1 and 86400
 * @tc.desc: both boundary values of the timeout range are accepted and recorded.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_1000, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string minTaskId = MakeTaskId("start_1000_min");
    std::string maxTaskId = MakeTaskId("start_1000_max");
    EXPECT_EQ(service.StartTask(minTaskId, MakeTaskOptions(1)), ERR_OK);
    EXPECT_EQ(service.StartTask(maxTaskId, MakeTaskOptions(TASK_TIMEOUT_MAX_SECONDS)), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[minTaskId].timeoutSeconds, 1);
        EXPECT_EQ(service.tasks_[maxTaskId].timeoutSeconds, TASK_TIMEOUT_MAX_SECONDS);
    }
    EXPECT_EQ(service.FinishTask(minTaskId), ERR_OK);
    EXPECT_EQ(service.FinishTask(maxTaskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_1100
 * @tc.name: start task with an out-of-range timeout is rejected
 * @tc.desc: a timeout outside [1, 86400] (other than the unspecified sentinel 0)
 *           is rejected with INVALID_PARAMETERS_ERR and no task is created.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_1100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_1100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(-1)), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(TASK_TIMEOUT_MAX_SECONDS + 1)), AAFwk::INVALID_PARAMETERS_ERR);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.find(taskId), service.tasks_.end());
    }
    EXPECT_EQ(service.DumpActiveTasks().find(taskId), std::string::npos);
}

/**
 * @tc.number: TaskManagerService_TaskOptionsMarshalling_0100
 * @tc.name: task options parcel round-trip keeps the timeout sentinel
 * @tc.desc: AgentTaskOptions marshals and unmarshals timeout symmetrically;
 *           the unspecified timeout stays 0 after the round-trip.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_TaskOptionsMarshalling_0100, TestSize.Level1)
{
    AgentTaskOptions options;
    options.timeout = TASK_TIMEOUT_MAX_SECONDS;
    MessageParcel parcel;
    ASSERT_TRUE(options.Marshalling(parcel));
    AgentTaskOptions *read = AgentTaskOptions::Unmarshalling(parcel);
    ASSERT_NE(read, nullptr);
    EXPECT_EQ(read->timeout, options.timeout);
    delete read;

    AgentTaskOptions unspecified;
    MessageParcel sentinelParcel;
    ASSERT_TRUE(unspecified.Marshalling(sentinelParcel));
    AgentTaskOptions *readSentinel = AgentTaskOptions::Unmarshalling(sentinelParcel);
    ASSERT_NE(readSentinel, nullptr);
    EXPECT_EQ(readSentinel->timeout, 0); // 0 = unspecified survives the round-trip
    delete readSentinel;
}

/**
 * @tc.number: TaskManagerService_StartTask_1200
 * @tc.name: start task rejected by the security fence
 * @tc.desc: any fence failure (invalid, expired, revoked or mismatched task identity,
 *           fence IPC failure or fence service unavailable) rejects the task, and a
 *           later valid verdict recovers.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_1200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("start_1200");
    const int32_t fenceRejects[] = {
        SAF_ERR_TASK_IDENTITY_NOT_FOUND,
        SAF_ERR_TASK_IDENTITY_EXPIRED,
        SAF_ERR_TASK_IDENTITY_REVOKED,
        SAF_ERR_TASK_IDENTITY_MISMATCH,
        SAF_ERR_IPC_PROXY_FAIL,
        SAF_ERR_SERVICE_UNAVAILABLE,
    };
    for (int32_t fenceRet : fenceRejects) {
        OHOS::Security::SAF::SetMockFenceResult(fenceRet);
        EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), AAFwk::INVALID_PARAMETERS_ERR);
    }
    EXPECT_EQ(service.DumpActiveTasks().find(taskId), std::string::npos);
    OHOS::Security::SAF::SetMockFenceResult(SAF_SUCCESS);
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_FinishTask_0100
 * @tc.name: finish task and finish it again
 * @tc.desc: the creator finishes its task and a repeated finish is idempotently not found.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_FinishTask_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("finish_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.DumpActiveTasks().find(taskId), std::string::npos);
}

/**
 * @tc.number: TaskManagerService_FinishTask_0200
 * @tc.name: finish task with invalid task id
 * @tc.desc: an empty or over-length task id is rejected.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_FinishTask_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    EXPECT_EQ(service.FinishTask(""), AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTaskId(TASK_ID_MAX_LEN + 1, 'c');
    EXPECT_EQ(service.FinishTask(tooLongTaskId), AAFwk::INVALID_PARAMETERS_ERR);
}

/**
 * @tc.number: TaskManagerService_FinishTask_0300
 * @tc.name: finish task by a non-creator app
 * @tc.desc: an app that did not create the task cannot finish it, the creator still can.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_FinishTask_0300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("finish_0300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    SetTestCaller(TEST_OTHER_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.FinishTask(taskId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_NE(service.DumpActiveTasks().find(taskId), std::string::npos);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_FinishTask_0400
 * @tc.name: finish task by a sibling process of the creator app
 * @tc.desc: a process of the creator app that did not create the task (same uid,
 *           different pid) cannot finish it, the creating process still can.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_FinishTask_0400, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("finish_0400");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.FinishTask(taskId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_NE(service.DumpActiveTasks().find(taskId), std::string::npos);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OnTaskTimeout_0100
 * @tc.name: task timeout with stale and current deadline
 * @tc.desc: a stale timeout fire is a no-op and a current deadline finishes the task.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnTaskTimeout_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("timeout_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    int64_t deadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        deadline = service.tasks_[taskId].deadlineMillis;
    }
    service.OnTaskTimeout(taskId, deadline + 1);
    EXPECT_NE(service.DumpActiveTasks().find(taskId), std::string::npos);
    service.OnTaskTimeout(taskId, deadline);
    EXPECT_EQ(service.DumpActiveTasks().find(taskId), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), AAFwk::ERR_TASK_NOT_FOUND);
}

/**
 * @tc.number: TaskManagerService_TimeoutWindow_0100
 * @tc.name: timeout window wiring and restart
 * @tc.desc: the deadline is wired to the timeout config and restarts on managed process changes.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_TimeoutWindow_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("window_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    int64_t createMillis = 0;
    int64_t deadline = 0;
    int32_t timeoutSeconds = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        createMillis = service.tasks_[taskId].createTimeMillis;
        deadline = service.tasks_[taskId].deadlineMillis;
        timeoutSeconds = service.GetTimeoutSeconds();
    }
    EXPECT_EQ(deadline - createMillis, static_cast<int64_t>(timeoutSeconds) * 1000);

    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_MILLIS));
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    int64_t newDeadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        newDeadline = service.tasks_[taskId].deadlineMillis;
    }
    EXPECT_GT(newDeadline, deadline);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_RegisterAttribution_0100
 * @tc.name: register managed attribution twice
 * @tc.desc: two registrations create two records with distinct attribution ids.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RegisterAttribution_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("register_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId firstId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, firstId), ERR_OK);
    EXPECT_GT(firstId, 0);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(firstId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(insight"), std::string::npos);

    attribution.tool = AttributionTool::CLI;
    AttributionId secondId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, secondId), ERR_OK);
    EXPECT_NE(secondId, firstId);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(firstId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(insight"), std::string::npos);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(secondId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(cli"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_RegisterAttribution_0200
 * @tc.name: register attribution with invalid params
 * @tc.desc: an invalid pid (0 / -1), tool or task id is rejected and an unknown task
 *           is not found.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RegisterAttribution_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("register_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution("", attribution, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTaskId(TASK_ID_MAX_LEN + 1, 'd');
    EXPECT_EQ(service.RegisterAttribution(tooLongTaskId, attribution, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);

    AttributionRecord invalidPid = attribution;
    invalidPid.pid = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, invalidPid, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);

    AttributionRecord noPid = attribution;
    noPid.pid = -1;
    AttributionId noPidId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, noPid, noPidId),
        AAFwk::INVALID_PARAMETERS_ERR);

    AttributionRecord unknownTool = attribution;
    unknownTool.tool = AttributionTool::UNKNOWN;
    EXPECT_EQ(service.RegisterAttribution(taskId, unknownTool, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);

    AttributionRecord outOfRangeTool = attribution;
    outOfRangeTool.tool = static_cast<AttributionTool>(99);
    EXPECT_EQ(service.RegisterAttribution(taskId, outOfRangeTool, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);

    EXPECT_EQ(service.RegisterAttribution(MakeTaskId("register_0200_none"), attribution,
        attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_RegisterAttribution_0300
 * @tc.name: register attribution validated by the wired pid validator
 * @tc.desc: a pid rejected by the wired validator is refused while the format check
 *           still precedes the validator.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RegisterAttribution_0300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("register_0300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    service.SetPidValidator([](pid_t) { return true; });
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);

    service.SetPidValidator([](pid_t) { return false; });
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId),
        AAFwk::ERR_INVALID_PID);
    attribution.pid = -1;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_UnregisterManagedProcess_0100
 * @tc.name: unregister managed attribution
 * @tc.desc: an attribution is removed from the task by its id and a repeat unregister
 *           reports the missing record.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_UnregisterManagedProcess_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("unregister_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::A2A;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(a2a"), std::string::npos);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, attributionId), ERR_OK);
    EXPECT_EQ(service.DumpActiveTasks().find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(a2a"), std::string::npos);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, attributionId),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_UnregisterManagedProcess_0200
 * @tc.name: unregister managed process with invalid params
 * @tc.desc: an invalid attribution id or task id is rejected, an unknown task is not
 *           found and a missing attribution record is reported.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_UnregisterManagedProcess_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("unregister_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, 0), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, -1), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.UnregisterManagedProcess("", TEST_UNKNOWN_ATTRIBUTION_ID),
        AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTaskId(TASK_ID_MAX_LEN + 1, 'e');
    EXPECT_EQ(service.UnregisterManagedProcess(tooLongTaskId, TEST_UNKNOWN_ATTRIBUTION_ID),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.UnregisterManagedProcess(MakeTaskId("unregister_0200_none"),
        TEST_UNKNOWN_ATTRIBUTION_ID), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, TEST_UNKNOWN_ATTRIBUTION_ID),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OnProcessDied_0100
 * @tc.name: creator process died
 * @tc.desc: only the tasks whose creator matches the dead (pid, uid) pair are finished.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnProcessDied_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string creatorTaskId = MakeTaskId("died_0100_creator");
    std::string sameUidTaskId = MakeTaskId("died_0100_same_uid");
    std::string samePidTaskId = MakeTaskId("died_0100_same_pid");
    EXPECT_EQ(service.StartTask(creatorTaskId, MakeTaskOptions(0)), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.StartTask(sameUidTaskId, MakeTaskOptions(0)), ERR_OK);
    SetTestCaller(TEST_OTHER_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.StartTask(samePidTaskId, MakeTaskOptions(0)), ERR_OK);

    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    std::string dump = service.DumpActiveTasks();
    EXPECT_EQ(dump.find(creatorTaskId), std::string::npos);
    EXPECT_NE(dump.find(sameUidTaskId), std::string::npos);
    EXPECT_NE(dump.find(samePidTaskId), std::string::npos);

    SetTestCaller(TEST_CREATOR_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.FinishTask(sameUidTaskId), ERR_OK);
    SetTestCaller(TEST_OTHER_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishTask(samePidTaskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OnProcessDied_0200
 * @tc.name: managed process died
 * @tc.desc: the attributions anchored to a dead managed process are removed from every
 *           surviving task.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnProcessDied_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("died_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::ABILITY;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(ability"), std::string::npos);

    service.OnProcessDied(TEST_MANAGED_PID, TEST_OTHER_UID);
    std::string dump = service.DumpActiveTasks();
    EXPECT_EQ(dump.find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(ability"), std::string::npos);
    EXPECT_NE(dump.find(taskId), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_StartTask_JudgedHigh_0100
 * @tc.name: start task records the judged HIGH level for a foreground caller (VM-1 core)
 * @tc.desc: with one foreground ability cached, the created task carries HIGH and the dump
 *           reports it in both the priority field and the sched level field.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartTask_JudgedHigh_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &judge = TaskPriorityJudge::GetInstance();
    judge.TrackForeground(TEST_CREATOR_PID);
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9001, true);
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("judged_high_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_HIGH);
    }
    std::string dump = service.DumpActiveTasks();
    EXPECT_NE(dump.find("priority [HIGH(300)]"), std::string::npos);
    EXPECT_NE(dump.find("sched level [task:HIGH(300)]"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9001, false);
    ResetJudgeState();
}

/**
 * @tc.number: TaskManagerService_RejudgeOnForeground_0100
 * @tc.name: foreground transition re-judges the caller's tasks and re-merges the pids (AC-6.7)
 * @tc.desc: a background task created at MEDIUM moves to HIGH when the caller's ability
 *           enters the foreground; the managed pid's effective level follows to HIGH.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RejudgeOnForeground_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("rejudge_fg_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::ABILITY;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    auto &sched = ProcessSchedule::GetInstance();
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        ASSERT_EQ(sched.pidEntries_.count(TEST_MANAGED_PID), 1);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].level, TASK_PRIORITY_MEDIUM);
    }

    // ability enters the foreground -> re-judge -> HIGH
    service.OnAbilityForegroundChanged(TEST_CREATOR_PID, 0x9002, true);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_HIGH);
    }
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        ASSERT_EQ(sched.pidEntries_.count(TEST_MANAGED_PID), 1);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].level, TASK_PRIORITY_HIGH);
    }

    // ability leaves the foreground -> re-judge back to MEDIUM
    service.OnAbilityForegroundChanged(TEST_CREATOR_PID, 0x9002, false);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_MEDIUM);
    }
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].level, TASK_PRIORITY_MEDIUM);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_RejudgeUnchanged_0100
 * @tc.name: a re-judge that yields the same level keeps the record untouched (INV-4 anti-jitter)
 * @tc.desc: with two foreground abilities the level is HIGH; adding another foreground
 *           transition leaves the task level HIGH without a downgrade or error.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RejudgeUnchanged_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &judge = TaskPriorityJudge::GetInstance();
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9001, true);
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("rejudge_same_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    service.OnAbilityForegroundChanged(TEST_CREATOR_PID, 0x9002, true);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_HIGH);
    }
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9001, false);
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9002, false);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    ResetJudgeState();
}

/**
 * @tc.number: TaskManagerService_OnProcessDied_KeepsTask_0100
 * @tc.name: a died managed process leaves the task alive and clears the schedule index
 *           (AC-6.3 / R-8)
 * @tc.desc: killing a managed pid removes it from the task's attribution set and from the
 *           process schedule, but the task record itself survives and stays in the dump.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnProcessDied_KeepsTask_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("death_keep_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    auto &sched = ProcessSchedule::GetInstance();
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        ASSERT_EQ(sched.pidEntries_.count(TEST_MANAGED_PID), 1);
    }

    service.OnProcessDied(TEST_MANAGED_PID, TEST_OTHER_UID);
    // the task survives: it stays in the dump without the dead pid in the attribution set
    std::string dump = service.DumpActiveTasks();
    EXPECT_NE(dump.find("task ID #" + taskId), std::string::npos);
    EXPECT_EQ(dump.find(std::to_string(TEST_MANAGED_PID) + "(cli"), std::string::npos);
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_TRUE(sched.pidEntries_.empty());
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_RejudgeOnLoadLevel_0100
 * @tc.name: a fusion level change re-judges every task through the judge hook (F-02/AC-6.7)
 * @tc.desc: with the level-changed hook wired, a load jump 4->5 moves a background task from
 *           MEDIUM to LOW and the managed pid's effective level follows; a jump back restores
 *           MEDIUM. Mirrors the real provider-callback wiring.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RejudgeOnLoadLevel_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &judge = TaskPriorityJudge::GetInstance();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("rejudge_load_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::ABILITY;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);

    // wire the hook exactly like RegisterScheduleListeners does
    judge.SetLevelChangedHook([](int32_t level) {
        TaskManagerService::GetInstance().OnSystemLoadLevelChanged(level);
    });
    // seed an initial valid level, then jump across the 4/5 boundary
    judge.OnSystemLoadLevelChanged(4);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_MEDIUM);
    }
    judge.OnSystemLoadLevelChanged(5);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_LOW);
    }
    {
        auto &sched = ProcessSchedule::GetInstance();
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        ASSERT_EQ(sched.pidEntries_.count(TEST_MANAGED_PID), 1);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].level, TASK_PRIORITY_LOW);
    }
    judge.OnSystemLoadLevelChanged(2);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].priority, TASK_PRIORITY_MEDIUM);
    }
    judge.SetLevelChangedHook(nullptr);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_DoubleAttributionRefCount_0100
 * @tc.name: a double registration of one pid is released only after both attributions end
 *           (F-01 regression, service level)
 * @tc.desc: registering the same pid twice then unregistering one keeps the process in the
 *           schedule index; the second unregister fully releases it.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DoubleAttributionRefCount_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("dbl_attr_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::ABILITY;
    AttributionId firstId = 0;
    AttributionId secondId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, firstId), ERR_OK);
    attribution.tool = AttributionTool::CLI;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, secondId), ERR_OK);
    ASSERT_NE(firstId, secondId);

    auto &sched = ProcessSchedule::GetInstance();
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].attributions.size(), static_cast<size_t>(2));
    }
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, firstId), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        ASSERT_EQ(sched.pidEntries_.count(TEST_MANAGED_PID), 1);
        EXPECT_EQ(sched.pidEntries_[TEST_MANAGED_PID].attributions.size(), static_cast<size_t>(1));
    }
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, secondId), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_TRUE(sched.pidEntries_.empty());
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_ProcessDiedClearsJudgeFg_0100
 * @tc.name: process death clears the judge foreground set of the dead pid (test finding 1)
 * @tc.desc: a caller with a cached foreground entry that dies has its judge state removed,
 *           so the count cannot leak into later tasks of unrelated pids.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_ProcessDiedClearsJudgeFg_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &judge = TaskPriorityJudge::GetInstance();
    judge.TrackForeground(TEST_CREATOR_PID);
    judge.OnForegroundAbilityChanged(TEST_CREATOR_PID, 0x9001, true);
    ASSERT_TRUE(judge.IsForeground(TEST_CREATOR_PID));

    TaskManagerService::GetInstance().OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);

    EXPECT_FALSE(judge.IsForeground(TEST_CREATOR_PID));
    {
        std::lock_guard<std::mutex> lock(judge.judgeMutex_);
        EXPECT_EQ(judge.fgAbilities_.count(TEST_CREATOR_PID), 0);
    }
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_FinishUntracksForeground_0100
 * @tc.name: finishing the last task of a creator stops its foreground tracking
 * @tc.desc: after the task ends, ability state events of the creator pid must no longer
 *           be recorded, so unrelated foreground traffic cannot leak into the judge.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_FinishUntracksForeground_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("finish_untrack_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(TaskPriorityJudge::GetInstance().judgeMutex_);
        EXPECT_EQ(TaskPriorityJudge::GetInstance().trackedPids_.count(TEST_CREATOR_PID), 1);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(TaskPriorityJudge::GetInstance().judgeMutex_);
        EXPECT_EQ(TaskPriorityJudge::GetInstance().trackedPids_.count(TEST_CREATOR_PID), 0);
    }
    // a foreground event after the finish is ignored
    service.OnAbilityForegroundChanged(TEST_CREATOR_PID, 0x9003, true);
    EXPECT_FALSE(TaskPriorityJudge::GetInstance().IsForeground(TEST_CREATOR_PID));
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_CreatorDeathCleanup_0100
 * @tc.name: creator death ends the task and releases its schedule attributions (F-08/AC-6.3)
 * @tc.desc: killing the creator process removes the task from the dump and cleans every
 *           schedule entry of the task's managed pids.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreatorDeathCleanup_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("creator_death_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);

    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    EXPECT_EQ(service.DumpActiveTasks().find("task ID #" + taskId), std::string::npos);
    auto &sched = ProcessSchedule::GetInstance();
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_TRUE(sched.pidEntries_.empty());
    }
    ResetJudgeState();
    ResetScheduleState();
}

/**
 * @tc.number: TaskManagerService_DumpActiveTasks_0100
 * @tc.name: dump active tasks layout
 * @tc.desc: the dump text carries the fixed layout fields the scripts rely on.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DumpActiveTasks_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("dump_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);

    std::string dump = service.DumpActiveTasks();
    EXPECT_NE(dump.find("TaskManager active tasks: total="), std::string::npos);
    EXPECT_NE(dump.find("task ID #" + taskId), std::string::npos);
    EXPECT_NE(dump.find("priority [MEDIUM(200)]"), std::string::npos);
    EXPECT_NE(dump.find("creator uid ["), std::string::npos);
    EXPECT_NE(dump.find("managed processes [" + std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(cli"), std::string::npos);
    EXPECT_NE(dump.find("sched level [task:MEDIUM(200)]"), std::string::npos);
    EXPECT_NE(dump.find("remain timeout ["), std::string::npos);
    EXPECT_NE(dump.find("create time ["), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_DumpRegisterManagedProcess_0100
 * @tc.name: dump register managed process hook
 * @tc.desc: the dump register hook attributes an entity into the task and reports the
 *           assigned attribution id.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DumpRegisterManagedProcess_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("dump_reg_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    std::string result;
    EXPECT_EQ(service.DumpRegisterManagedProcess(taskId, std::to_string(TEST_MANAGED_PID), "insight",
        result), ERR_OK);
    EXPECT_NE(result.find("register ok, attributionId="), std::string::npos);
    EXPECT_NE(service.DumpActiveTasks().find(":" + std::to_string(TEST_MANAGED_PID) + "(insight"),
        std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_DumpRegisterVirtualScreen_0100
 * @tc.name: dump register accepts only virtual_screen_ability and rejects the virtual alias
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DumpRegisterVirtualScreen_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    for (const std::string &toolText : {std::string("virtual_screen_ability")}) {
        std::string taskId = MakeTaskId("dump_virtual_" + toolText);
        EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
        std::string result;
        EXPECT_EQ(service.DumpRegisterManagedProcess(taskId, std::to_string(TEST_MANAGED_PID), toolText,
            result), ERR_OK);
        AttributionId attributionId = 0;
        {
            std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
            ASSERT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(1));
            const auto &item = *service.tasks_[taskId].attributions.begin();
            attributionId = item.first;
            EXPECT_EQ(item.second.tool, AttributionTool::VIRTUAL_SCREEN_ABILITY);
        }
        EXPECT_NE(service.DumpActiveTasks().find("(virtual_screen_ability,owner="), std::string::npos);

        result.clear();
        EXPECT_EQ(service.DumpUnregisterManagedProcess(taskId, std::to_string(attributionId), result), ERR_OK);
        EXPECT_EQ(result, "unregister ok\n");
        EXPECT_EQ(service.DumpActiveTasks().find("(virtual_screen_ability,owner="), std::string::npos);
        EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    }

    std::string aliasTaskId = MakeTaskId("dump_virtual_alias_reject");
    EXPECT_EQ(service.StartTask(aliasTaskId, MakeTaskOptions(0)), ERR_OK);
    std::string aliasResult;
    EXPECT_EQ(service.DumpRegisterManagedProcess(aliasTaskId, std::to_string(TEST_MANAGED_PID), "virtual",
        aliasResult), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_NE(aliasResult.find("error: invalid pid or tool"), std::string::npos);
    EXPECT_EQ(service.FinishTask(aliasTaskId), ERR_OK);

    std::string genericTaskId = MakeTaskId("dump_virtual_generic_reject");
    EXPECT_EQ(service.StartTask(genericTaskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::VIRTUAL_SCREEN_ABILITY;
    AttributionId rejectedId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(genericTaskId, attribution, TEST_CREATOR_UID, rejectedId),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.FinishTask(genericTaskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_DumpRegisterManagedProcess_0200
 * @tc.name: dump register hook with invalid texts
 * @tc.desc: unparsable pid/tool texts, an unmanaged pid and unknown tasks are rejected
 *           with an explanatory text.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DumpRegisterManagedProcess_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string result;
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "not_a_pid", "insight",
        result), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_NE(result.find("error: invalid pid or tool"), std::string::npos);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "12x", "insight", result),
        AAFwk::INVALID_PARAMETERS_ERR);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "99999999999", "insight",
        result), AAFwk::INVALID_PARAMETERS_ERR);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "-5", "insight", result),
        AAFwk::INVALID_PARAMETERS_ERR);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "-", "insight", result),
        AAFwk::INVALID_PARAMETERS_ERR);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200"), "4321", "not_a_tool",
        result), AAFwk::INVALID_PARAMETERS_ERR);

    service.SetPidValidator([](pid_t) { return false; });
    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200_pid"), "4321", "insight",
        result), AAFwk::ERR_INVALID_PID);
    EXPECT_NE(result.find("register failed:"), std::string::npos);
    service.SetPidValidator(nullptr);

    result.clear();
    EXPECT_EQ(service.DumpRegisterManagedProcess(MakeTaskId("dump_reg_0200_none"), "4321", "insight",
        result), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_NE(result.find("register failed:"), std::string::npos);
}

/**
 * @tc.number: TaskManagerService_DumpUnregisterManagedProcess_0100
 * @tc.name: dump unregister managed process hook
 * @tc.desc: the dump unregister hook removes an attribution by its id and rejects
 *           unparsable, stale or unknown inputs.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_DumpUnregisterManagedProcess_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("dump_unreg_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);

    std::string result;
    EXPECT_EQ(service.DumpUnregisterManagedProcess(taskId, std::to_string(attributionId), result),
        ERR_OK);
    EXPECT_EQ(result, "unregister ok\n");
    EXPECT_EQ(service.DumpActiveTasks().find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(cli"), std::string::npos);

    result.clear();
    EXPECT_EQ(service.DumpUnregisterManagedProcess(taskId, "not_an_id", result),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_NE(result.find("error: invalid attribution id"), std::string::npos);

    result.clear();
    EXPECT_EQ(service.DumpUnregisterManagedProcess(taskId, "-5", result),
        AAFwk::INVALID_PARAMETERS_ERR);

    result.clear();
    EXPECT_EQ(service.DumpUnregisterManagedProcess(taskId, std::to_string(attributionId), result),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    EXPECT_NE(result.find("unregister failed:"), std::string::npos);

    result.clear();
    EXPECT_EQ(service.DumpUnregisterManagedProcess(MakeTaskId("dump_unreg_0100_none"),
        std::to_string(attributionId), result), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_NE(result.find("unregister failed:"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_Display_0100
 * @tc.name: old interface derives VIRTUAL only for virtual display ids
 * @tc.desc: display ids 500, 900 and 1000 derive VIRTUAL; the original handle carries
 *           targetUid, while other values remain ABILITY and displayId is not persisted.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_Display_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    const std::vector<uint64_t> virtualIds = {500, 900, 1000};
    for (uint64_t displayId : virtualIds) {
        std::string taskId = MakeTaskId("display_virtual_" + std::to_string(displayId));
        EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
        AttributionId attributionId = 0;
        EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
            TEST_TARGET_UID, TEST_MANAGED_PID, displayId, attributionId), ERR_OK);
        ASSERT_GT(attributionId, 0);
        {
            std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
            const auto &record = service.tasks_[taskId].attributions[attributionId];
            EXPECT_EQ(record.tool, AttributionTool::VIRTUAL_SCREEN_ABILITY);
            EXPECT_EQ(record.uid, TEST_TARGET_UID);
        }
        EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    }

    const std::vector<uint64_t> normalIds = {0, 499, 901, 999};
    for (uint64_t displayId : normalIds) {
        std::string taskId = MakeTaskId("display_normal_" + std::to_string(displayId));
        EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
        AttributionId attributionId = 0;
        EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
            TEST_TARGET_UID, TEST_MANAGED_PID, displayId, attributionId), ERR_OK);
        ASSERT_GT(attributionId, 0);
        {
            std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
            const auto &record = service.tasks_[taskId].attributions[attributionId];
            EXPECT_EQ(record.tool, AttributionTool::ABILITY);
            EXPECT_EQ(record.uid, TEST_TARGET_UID);
        }
        EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    }
}

/**
 * @tc.number: TaskManagerService_UpdateTaskAttributionForAbility_0100
 * @tc.name: UpdateTaskAttributionForAbility preserves handle, pid and registration time
 * @tc.desc: ABILITY can move to VIRTUAL and back without unregister/register.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_UpdateTaskAttributionForAbility_0100, TestSize.Level1)
{
    ResetScheduleState();
    auto &service = TaskManagerService::GetInstance();
    auto &sched = ProcessSchedule::GetInstance();
    std::string taskId = MakeTaskId("update_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        TEST_TARGET_UID, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    int64_t attributedTimeMillis = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        const auto &record = service.tasks_[taskId].attributions[attributionId];
        ASSERT_EQ(record.tool, AttributionTool::ABILITY);
        attributedTimeMillis = record.attributedTimeMillis;
    }

    EXPECT_EQ(service.UpdateTaskAttributionForAbility(taskId, attributionId, TEST_TARGET_UID, 500), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        const auto &record = service.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.tool, AttributionTool::VIRTUAL_SCREEN_ABILITY);
        EXPECT_EQ(record.attributedTimeMillis, attributedTimeMillis);
        EXPECT_EQ(record.pid, TEST_MANAGED_PID);
        EXPECT_EQ(record.uid, TEST_TARGET_UID);
    }
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        const auto &scheduleRecord = sched.pidEntries_[TEST_MANAGED_PID].attributions[attributionId];
        EXPECT_EQ(scheduleRecord.record.tool, AttributionTool::VIRTUAL_SCREEN_ABILITY);
        EXPECT_EQ(scheduleRecord.record.uid, TEST_TARGET_UID);
        EXPECT_TRUE(sched.pidEntries_[TEST_MANAGED_PID].lastNotified[attributionId].started);
    }

    EXPECT_EQ(service.UpdateTaskAttributionForAbility(taskId, attributionId, TEST_TARGET_UID, 0), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        const auto &record = service.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.tool, AttributionTool::ABILITY);
        EXPECT_EQ(record.attributedTimeMillis, attributedTimeMillis);
    }
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        const auto &scheduleRecord = sched.pidEntries_[TEST_MANAGED_PID].attributions[attributionId];
        EXPECT_EQ(scheduleRecord.record.tool, AttributionTool::ABILITY);
        EXPECT_EQ(scheduleRecord.record.uid, TEST_TARGET_UID);
        EXPECT_FALSE(sched.pidEntries_[TEST_MANAGED_PID].lastNotified[attributionId].started);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_UpdateTaskAttributionForAbility_0200
 * @tc.name: UpdateTaskAttributionForAbility rejects missing records and non-ABILITY families
 * @tc.desc: stale handles and CLI records cannot be updated through the ABILITY-family API.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_UpdateTaskAttributionForAbility_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("update_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord cliRecord;
    cliRecord.pid = TEST_MANAGED_PID;
    cliRecord.tool = AttributionTool::CLI;
    AttributionId cliId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, cliRecord, cliId), ERR_OK);
    EXPECT_EQ(service.UpdateTaskAttributionForAbility(taskId, cliId, TEST_TARGET_UID, 500),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.UpdateTaskAttributionForAbility(taskId, TEST_UNKNOWN_ATTRIBUTION_ID, TEST_TARGET_UID, 500),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    EXPECT_EQ(service.UpdateTaskAttributionForAbility(MakeTaskId("update_0200_none"), cliId, TEST_TARGET_UID, 500),
        AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_ForCallerVirtualRejected_0100
 * @tc.name: ForCaller rejects direct VIRTUAL while dump accepts it through the unified path
 * @tc.desc: VIRTUAL is accepted by the private dump attribution path and rejected by ForCaller.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_ForCallerVirtualRejected_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("generic_virtual_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::VIRTUAL_SCREEN_ABILITY;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, attributionId), ERR_OK);
    EXPECT_GT(attributionId, 0);
    AttributionId rejectedId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, TEST_CREATOR_UID, rejectedId),
        AAFwk::INVALID_PARAMETERS_ERR);
    std::string result;
    EXPECT_EQ(service.DumpRegisterManagedProcess(taskId, std::to_string(TEST_MANAGED_PID),
        "virtual_screen_ability", result), ERR_OK);
    EXPECT_NE(result.find("register ok"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_ForCallerUidZero_0100
 * @tc.name: uid=0 is valid only when the creator uid also matches
 * @tc.desc: zero is no longer rejected as an invalid uid, while ownership remains strict.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_ForCallerUidZero_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    IPCSkeleton::SetCallingUid(0);
    IPCSkeleton::SetCallingPid(TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("for_caller_zero_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, 0, attributionId), ERR_OK);
    EXPECT_GT(attributionId, 0);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, attributionId, 0), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, attributionId, 0),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);

    std::string otherTaskId = MakeTaskId("for_caller_zero_0200");
    EXPECT_EQ(service.StartTask(otherTaskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId mismatchId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(otherTaskId, attribution, TEST_CREATOR_UID, mismatchId),
        AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(mismatchId, 0);
    AttributionId negativeId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(otherTaskId, attribution, -1, negativeId),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(negativeId, 0);
    EXPECT_EQ(service.FinishTask(otherTaskId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}

/**
 * @tc.number: TaskManagerService_AttributeTaskForA2A_ManagedUid_0100
 * @tc.name: A2A targetUid is preserved from the AppMgr-resolved target uid
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeTaskForA2A_ManagedUid_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("a2a_managed_uid_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    uint32_t creatorTokenId = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        creatorTokenId = service.tasks_[taskId].creatorTokenId;
    }
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeTaskForA2A(taskId, creatorTokenId, TEST_TARGET_UID, TEST_MANAGED_PID,
        attributionId), ERR_OK);
    ASSERT_GT(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        const auto &record = service.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.uid, TEST_TARGET_UID);
        EXPECT_EQ(record.tool, AttributionTool::A2A);
    }
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, attributionId), ERR_OK);

    int32_t validatorCalls = 0;
    service.SetPidValidator([&validatorCalls](pid_t) {
        ++validatorCalls;
        return true;
    });
    AttributionId verifiedId = 0;
    EXPECT_EQ(service.AttributeTaskForA2A(taskId, creatorTokenId, TEST_TARGET_UID, TEST_MANAGED_PID,
        verifiedId), ERR_OK);
    ASSERT_GT(verifiedId, 0);
    EXPECT_EQ(validatorCalls, 1);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, verifiedId), ERR_OK);
    service.SetPidValidator(nullptr);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_Param_0100
 * @tc.name: create agent task with empty and oversized titles
 * @tc.desc: empty and oversized titles are rejected without storing a record;
 *           title content is stored verbatim (no content rules).
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_Param_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId = "untouched";
    EXPECT_EQ(service.CreateAgentTask("", "", localId), AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTitle(TASK_TITLE_MAX_LEN + 1, 'a');
    EXPECT_EQ(service.CreateAgentTask(tooLongTitle, "", localId), AAFwk::INVALID_PARAMETERS_ERR);
    // rejected calls leave the output parameter empty
    EXPECT_TRUE(localId.empty());
    EXPECT_TRUE(service.tasks_.empty());
    // title content is stored verbatim: newline, DEL and embedded NUL pass through
    EXPECT_EQ(service.CreateAgentTask("bad\ntitle", "", localId), ERR_OK);
    EXPECT_EQ(service.CreateAgentTask("del\x7f", "", localId), ERR_OK);
    EXPECT_EQ(service.CreateAgentTask(std::string("a\0b", 3), "", localId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
    EXPECT_TRUE(service.tasks_.empty());
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_Param_0200
 * @tc.name: create agent task with boundary and multibyte inputs
 * @tc.desc: max-length title/description and multibyte UTF-8 pass; an oversized or
 *           control-character description is rejected.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_Param_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    std::string maxTitle(TASK_TITLE_MAX_LEN, 'a');
    std::string maxDescription(TASK_DESCRIPTION_MAX_LEN, 'b');
    EXPECT_EQ(service.CreateAgentTask(maxTitle, maxDescription, localId), ERR_OK);
    std::string tooLongDescription(TASK_DESCRIPTION_MAX_LEN + 1, 'c');
    EXPECT_EQ(service.CreateAgentTask("tms_param_0200", tooLongDescription, localId), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.CreateAgentTask("tms_param_0200", "bad\ndescription", localId), AAFwk::INVALID_PARAMETERS_ERR);
    // multibyte UTF-8 bytes are all >= 0x80, so the control scan lets them pass
    EXPECT_EQ(service.CreateAgentTask("中文标题", "描述文本", localId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
    EXPECT_TRUE(service.tasks_.empty());
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_Param_0300
 * @tc.name: create agent task with code-point length boundaries
 * @tc.desc: the length limit counts Unicode code points, not bytes: max-length
 *           CJK/emoji titles pass while one extra code point is rejected, a bidi
 *           control character passes as opaque data, and a continuation-byte
 *           flood is rejected by the 4x byte backstop.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_Param_0300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    std::string cjkTitle;
    for (size_t i = 0; i < TASK_TITLE_MAX_LEN; ++i) {
        cjkTitle += "中"; // 3 bytes each: 768 bytes, 256 code points
    }
    EXPECT_EQ(service.CreateAgentTask(cjkTitle, "", localId), ERR_OK);
    cjkTitle += "中";
    EXPECT_EQ(service.CreateAgentTask(cjkTitle, "", localId), AAFwk::INVALID_PARAMETERS_ERR);
    std::string emojiTitle;
    for (size_t i = 0; i < TASK_TITLE_MAX_LEN; ++i) {
        emojiTitle += "\xf0\x9f\x98\x80"; // U+1F600, 4 bytes each: exactly the byte backstop
    }
    EXPECT_EQ(service.CreateAgentTask(emojiTitle, "", localId), ERR_OK);
    emojiTitle += "\xf0\x9f\x98\x80";
    EXPECT_EQ(service.CreateAgentTask(emojiTitle, "", localId), AAFwk::INVALID_PARAMETERS_ERR);
    // U+202E RTL override is stored opaquely: title content is never logged or rendered
    EXPECT_EQ(service.CreateAgentTask("title\xe2\x80\xae", "", localId), ERR_OK);
    // a pure continuation-byte flood is bounded by the backstop, not the code-point count
    EXPECT_EQ(service.CreateAgentTask(std::string(TASK_TITLE_MAX_LEN * 4 + 1, '\x80'), "", localId),
              AAFwk::INVALID_PARAMETERS_ERR);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
}

/**
 * @tc.number: TaskManagerService_AgentTaskStateMachine_Table_0100
 * @tc.name: agent task state machine handlers
 * @tc.desc: the two live states dispatch their documented rows (S+ACTIVATE->WORKING,
 *           S+FINISH->REJECTED, S+CREATOR_DIED->FAILED, W+FINISH->COMPLETED,
 *           W+TIMEOUT->FAILED, W+CREATOR_DIED->FAILED) and the illegal combinations
 *           (S+TIMEOUT, W+ACTIVATE) are refused by the base fallback.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AgentTaskStateMachine_Table_0100, TestSize.Level1)
{
    auto &submitted = AgentTaskSubmittedState::GetInstance();
    auto &working = AgentTaskWorkingState::GetInstance();
    EXPECT_EQ(submitted.GetState(), AgentTaskState::SUBMITTED);
    EXPECT_EQ(working.GetState(), AgentTaskState::WORKING);

    TaskRecord record;
    record.taskId = "tms_state_table";
    record.fromAgentApi = true;
    AgentTaskState next = AgentTaskState::UNSPECIFIED;
    // Mock environment: the handlers now act on the service through this handle.
    // The table test only checks the state flip and label, so the effects are
    // no-ops and the timer is always reported as armed.
    struct TestCtx : AgentTaskTransitionContext {
        void ChangeTaskCountLocked(int32_t, int32_t) override {}
        bool ArmTimeoutTimerLocked(TaskRecord &) override { return true; }
    };
    TestCtx ctx;
    // SUBMITTED rows: a pre-activation finish rejects the ticket, the creator's
    // death fails it, and a timeout has no meaning before activation.
    record.state = &submitted;
    EXPECT_EQ(submitted.HandleFinish(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::REJECTED);
    EXPECT_EQ(submitted.HandleCreatorDied(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::FAILED);
    EXPECT_EQ(submitted.HandleTimeout(record, ctx, next), AAFwk::ERR_TASK_STATE_INVALID);
    // ACTIVATE flips the record in place.
    record.state = &submitted;
    EXPECT_EQ(submitted.HandleActivate(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::WORKING);
    EXPECT_EQ(record.state, &AgentTaskWorkingState::GetInstance());
    // WORKING rows: finish completes, timeout and the creator's death fail, and a
    // second activation is refused.
    record.state = &working;
    EXPECT_EQ(working.HandleFinish(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::COMPLETED);
    EXPECT_EQ(working.HandleTimeout(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::FAILED);
    EXPECT_EQ(working.HandleCreatorDied(record, ctx, next), ERR_OK);
    EXPECT_EQ(next, AgentTaskState::FAILED);
    EXPECT_EQ(working.HandleActivate(record, ctx, next), AAFwk::ERR_TASK_STATE_INVALID);
}

/**
 * @tc.number: TaskManagerService_AgentTaskLifecycle_State_0100
 * @tc.name: agent task lifecycle states across create, activate and finish
 * @tc.desc: the record is SUBMITTED at creation, the active record is stamped
 *           WORKING by a successful activation, and the finish erases the
 *           terminal record (delete-as-terminal).
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AgentTaskLifecycle_State_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_life_title", "", localId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.at(localId).state->GetState(), AgentTaskState::SUBMITTED);
    }
    EXPECT_EQ(service.StartAgentTask(localId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.at(localId).state->GetState(), AgentTaskState::WORKING);
    }
    EXPECT_EQ(service.FinishAgentTask(localId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.count(localId), 0U);
    }
}

/**
 * @tc.number: TaskManagerService_GetAgentTaskInfo_0100
 * @tc.name: agent task info query across the live lifecycle
 * @tc.desc: the query returns SUBMITTED while submitted and WORKING after activation,
 *           echoing the creator identity; a finished task reports ERR_TASK_NOT_FOUND
 *           (delete-as-terminal leaves nothing to query).
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_GetAgentTaskInfo_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_query_title", "", localId), ERR_OK);
    AgentTaskInfo info;
    EXPECT_EQ(service.GetAgentTaskInfo(localId, info), ERR_OK);
    EXPECT_EQ(info.localId, localId);
    EXPECT_EQ(info.creatorUid, TEST_CREATOR_UID);
    EXPECT_EQ(info.creatorPid, TEST_CREATOR_PID);
    EXPECT_EQ(info.state, AgentTaskState::SUBMITTED);
    EXPECT_EQ(service.StartAgentTask(localId), ERR_OK);
    EXPECT_EQ(service.GetAgentTaskInfo(localId, info), ERR_OK);
    EXPECT_EQ(info.state, AgentTaskState::WORKING);
    EXPECT_EQ(service.FinishAgentTask(localId), ERR_OK);
    EXPECT_EQ(service.GetAgentTaskInfo(localId, info), AAFwk::ERR_TASK_NOT_FOUND);
}

/**
 * @tc.number: TaskManagerService_GetAgentTaskInfo_0200
 * @tc.name: agent task info query rejects invalid input and unknown ids
 * @tc.desc: an out-of-bounds localId is rejected with INVALID_PARAMETERS_ERR and an
 *           unknown valid-form id with ERR_TASK_NOT_FOUND; both leave the info
 *           parameter untouched.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_GetAgentTaskInfo_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    AgentTaskInfo info;
    info.state = AgentTaskState::WORKING;
    EXPECT_EQ(service.GetAgentTaskInfo("", info), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.GetAgentTaskInfo(std::string(TASK_ID_MAX_LEN + 1, 'a'), info),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.GetAgentTaskInfo("tms_query_unknown", info), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(info.state, AgentTaskState::WORKING);
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_Normal_0100
 * @tc.name: create agent task with a valid request
 * @tc.desc: a valid request stores a submitted record keyed by the generated localId, whose
 *           shape is UUID v4 (8-4-4-4-12, version nibble 4, RFC 4122 variant).
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_Normal_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_normal_title", "tms_normal_description", localId), ERR_OK);
    ASSERT_EQ(localId.size(), 36U);
    EXPECT_EQ(localId[8], '-');
    EXPECT_EQ(localId[13], '-');
    EXPECT_EQ(localId[18], '-');
    EXPECT_EQ(localId[23], '-');
    EXPECT_EQ(localId[14], '4');
    EXPECT_TRUE(localId[19] == '8' || localId[19] == '9' || localId[19] == 'a' || localId[19] == 'b');
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        ASSERT_EQ(service.tasks_.count(localId), 1U);
        const auto &record = service.tasks_.at(localId);
        EXPECT_EQ(record.title, "tms_normal_title");
        EXPECT_EQ(record.description, "tms_normal_description");
        EXPECT_EQ(record.state->GetState(), AgentTaskState::SUBMITTED);
        EXPECT_EQ(record.creatorUid, TEST_CREATOR_UID);
        EXPECT_EQ(record.creatorPid, TEST_CREATOR_PID);
        EXPECT_GT(record.createTimeMillis, 0);
    }
    // the creator's death reclaims the submitted record and frees the quota slot
    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    EXPECT_EQ(service.tasks_.count(localId), 0U);
    EXPECT_EQ(service.FinishAgentTask(localId), AAFwk::ERR_TASK_NOT_FOUND);
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_ProcessDied_0100
 * @tc.name: creator death reclaims only its own submitted records
 * @tc.desc: the dead creator's submitted records are reclaimed with their quota
 *           slots, a different app's record survives, and generated ids are
 *           unique per creation.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_ProcessDied_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string firstId;
    std::string secondId;
    std::string otherId;
    EXPECT_EQ(service.CreateAgentTask("tms_die_first", "", firstId), ERR_OK);
    EXPECT_EQ(service.CreateAgentTask("tms_die_second", "", secondId), ERR_OK);
    EXPECT_NE(firstId, secondId);
    SetTestCaller(TEST_OTHER_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.CreateAgentTask("tms_die_other", "", otherId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);

    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    EXPECT_EQ(service.tasks_.count(firstId), 0U);
    EXPECT_EQ(service.tasks_.count(secondId), 0U);
    EXPECT_EQ(service.tasks_.count(otherId), 1U);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.taskCountByUid_.count(TEST_CREATOR_UID), 0U);
        EXPECT_EQ(service.taskCountByUid_.at(TEST_OTHER_UID), 1U);
    }

    // a reclaimed record is gone for good: a late finish misses it
    EXPECT_EQ(service.FinishAgentTask(firstId), AAFwk::ERR_TASK_NOT_FOUND);
    SetTestCaller(TEST_OTHER_UID, TEST_OTHER_PID);
    EXPECT_EQ(service.FinishAgentTask(otherId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_TRUE(service.tasks_.empty());
}

/**
 * @tc.number: TaskManagerService_CreateAgentTask_Quota_0100
 * @tc.name: per-app live-task quota
 * @tc.desc: the light store rejects an app's next submission beyond the per-app
 *           live-task ceiling (SUBMITTED + WORKING) with ERR_TASK_SUBMITTED_EXCEEDED
 *           and recovers the slot once the app finishes one record; leftover
 *           records are reclaimed by creator death.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CreateAgentTask_Quota_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
    std::string firstId;
    for (uint32_t i = 0; i < service.GetMaxTasksPerApp(); ++i) {
        std::string localId;
        EXPECT_EQ(service.CreateAgentTask("tms_quota_fill", "", localId), ERR_OK);
        if (i == 0) {
            firstId = localId;
        }
    }
    std::string rejected;
    EXPECT_EQ(service.CreateAgentTask("tms_quota_reject", "", rejected),
        AAFwk::ERR_TASK_SUBMITTED_EXCEEDED);
    EXPECT_TRUE(rejected.empty());
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        auto countIt = service.taskCountByUid_.find(TEST_CREATOR_UID);
        ASSERT_NE(countIt, service.taskCountByUid_.end());
        EXPECT_EQ(countIt->second, service.GetMaxTasksPerApp());
    }
    // recovery: the app finishes one record and may submit again
    EXPECT_EQ(service.FinishAgentTask(firstId), ERR_OK);
    EXPECT_EQ(service.CreateAgentTask("tms_quota_recover", "", rejected), ERR_OK);
    // cleanup: the creator's death reclaims the leftover records and their slots
    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    EXPECT_TRUE(service.tasks_.empty());
}

/**
 * @tc.number: TaskManagerService_StartAgentTask_0100
 * @tc.name: activate an agent task twice
 * @tc.desc: the second activation is rejected with ERR_TASK_ALREADY_EXISTS and
 *           leaves the working record and its live-task quota slot intact.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartAgentTask_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_start_twice", "", localId), ERR_OK);
    EXPECT_EQ(service.StartAgentTask(localId), ERR_OK);
    EXPECT_EQ(service.StartAgentTask(localId), AAFwk::ERR_TASK_ALREADY_EXISTS);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.at(localId).state->GetState(), AgentTaskState::WORKING);
        EXPECT_EQ(service.taskCountByUid_.at(TEST_CREATOR_UID), 1U);
    }
    EXPECT_EQ(service.FinishAgentTask(localId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AgentTaskSubmittedInvisible_0100
 * @tc.name: submitted agent ticket is invisible to non-agent channels
 * @tc.desc: while SUBMITTED the record answers the taskpool finish channel, the A2A
 *           precheck and the attribution registration with ERR_TASK_NOT_FOUND /
 *           false and no attribution id is minted; after activation the same
 *           attribution registration succeeds on the same pid.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AgentTaskSubmittedInvisible_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_invisible", "", localId), ERR_OK);
    EXPECT_EQ(service.FinishTask(localId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_FALSE(service.PrecheckTaskForA2A(localId, 0));
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterAttribution(localId, attribution, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.count(localId), 1U);
    }
    EXPECT_EQ(service.StartAgentTask(localId), ERR_OK);
    EXPECT_EQ(service.RegisterAttribution(localId, attribution, attributionId), ERR_OK);
    EXPECT_GT(attributionId, 0);
    EXPECT_EQ(service.FinishAgentTask(localId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AgentTaskTimeout_0100
 * @tc.name: timeout removes the activated agent record
 * @tc.desc: a stale timeout fire leaves the working record in place; a current
 *           deadline finishes it delete-as-terminal, so the record leaves the map
 *           and a late finish reports ERR_TASK_NOT_FOUND.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AgentTaskTimeout_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string localId;
    EXPECT_EQ(service.CreateAgentTask("tms_timeout_agent", "", localId), ERR_OK);
    EXPECT_EQ(service.StartAgentTask(localId), ERR_OK);
    int64_t deadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        deadline = service.tasks_.at(localId).deadlineMillis;
    }
    service.OnTaskTimeout(localId, deadline + 1);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.count(localId), 1U);
        EXPECT_EQ(service.tasks_.at(localId).state->GetState(), AgentTaskState::WORKING);
    }
    service.OnTaskTimeout(localId, deadline);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_.count(localId), 0U);
    }
    EXPECT_EQ(service.FinishAgentTask(localId), AAFwk::ERR_TASK_NOT_FOUND);
}

/**
 * @tc.number: TaskManagerService_StartAgentTask_0200
 * @tc.name: activation keeps the live-task quota slot counted
 * @tc.desc: the per-uid live-task counter stays at 1 across activation (the slot
 *           is released only on a terminal transition), and a second create from
 *           the same app raises it to 2.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_StartAgentTask_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
    std::string workingId;
    EXPECT_EQ(service.CreateAgentTask("tms_quota_release", "", workingId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.taskCountByUid_.at(TEST_CREATOR_UID), 1U);
    }
    EXPECT_EQ(service.StartAgentTask(workingId), ERR_OK);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.taskCountByUid_.at(TEST_CREATOR_UID), 1U);
    }
    std::string submittedId;
    EXPECT_EQ(service.CreateAgentTask("tms_quota_next", "", submittedId), ERR_OK);
    EXPECT_NE(workingId, submittedId);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.taskCountByUid_.at(TEST_CREATOR_UID), 2U);
    }
    EXPECT_EQ(service.FinishAgentTask(workingId), ERR_OK);
    EXPECT_EQ(service.FinishAgentTask(submittedId), ERR_OK);
    EXPECT_TRUE(service.tasks_.empty());
}

class AppMgrServiceTaskTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp(void);
    void TearDown(void);

    std::shared_ptr<AppMgrService> appMgrService_ = nullptr;
};

void AppMgrServiceTaskTest::SetUpTestCase(void)
{
    SetNativeTokenForTaskTest();
}

void AppMgrServiceTaskTest::TearDownTestCase(void)
{}

void AppMgrServiceTaskTest::SetUp(void)
{
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    appMgrService_ = std::make_shared<AppMgrService>();
    ASSERT_NE(appMgrService_, nullptr);
    appMgrService_->taskHandler_ = AAFwk::TaskHandlerWrap::CreateQueueHandler(
        Constants::APP_MGR_SERVICE_NAME);
    ASSERT_NE(appMgrService_->taskHandler_, nullptr);
    appMgrService_->eventHandler_ = std::make_shared<AMSEventHandler>(
        appMgrService_->taskHandler_, appMgrService_->appMgrServiceInner_);
    ASSERT_NE(appMgrService_->eventHandler_, nullptr);
}

void AppMgrServiceTaskTest::TearDown(void)
{}

/**
 * @tc.number: AppMgrServiceTask_StartFinishTask_0100
 * @tc.name: start and finish task through app manager service
 * @tc.desc: a system app starts and finishes its task through the app manager service.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_StartFinishTask_0100, TestSize.Level1)
{
    std::string taskId = MakeTaskId("service_0100");
    EXPECT_EQ(appMgrService_->StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_NE(TaskManagerService::GetInstance().DumpActiveTasks().find(taskId), std::string::npos);
    EXPECT_EQ(appMgrService_->StartTask(taskId, MakeTaskOptions(0)), AAFwk::ERR_TASK_ALREADY_EXISTS);
    EXPECT_EQ(appMgrService_->FinishTask(taskId), ERR_OK);
    EXPECT_EQ(appMgrService_->FinishTask(taskId), AAFwk::ERR_TASK_NOT_FOUND);
}

/**
 * @tc.number: AppMgrServiceTask_StartFinishTask_0200
 * @tc.name: start and finish task by a non-system caller
 * @tc.desc: a non-system caller is rejected by both the start and the finish entry.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_StartFinishTask_0200, TestSize.Level1)
{
    IPCSkeleton::SetCallingFullTokenID(0);
    std::string taskId = MakeTaskId("service_0200");
    EXPECT_EQ(appMgrService_->StartTask(taskId, MakeTaskOptions(0)), AAFwk::ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(appMgrService_->FinishTask(taskId), AAFwk::ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(TaskManagerService::GetInstance().DumpActiveTasks().find(taskId), std::string::npos);
    SetNativeTokenForTaskTest();
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0100
 * @tc.name: dump active tasks and help text
 * @tc.desc: the --task dump entry prints the active tasks and the help text lists the option.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0100, TestSize.Level1)
{
    ResetJudgeState();
    ResetScheduleState();
    IPCSkeleton::SetCallingUid(TEST_HIDUMPER_SERVICE_UID);
    std::string result;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task"}), result), ERR_OK);
    EXPECT_NE(result.find("TaskManager active tasks: total="), std::string::npos);

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"-h"}), result), ERR_OK);
    EXPECT_NE(result.find("--task"), std::string::npos);
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0200
 * @tc.name: register and unregister through the dump hooks
 * @tc.desc: the --task register/unregister dump hooks drive the managed process attribution.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("dump_task_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    IPCSkeleton::SetCallingUid(TEST_HIDUMPER_SERVICE_UID);
    std::string result;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "register", taskId,
        std::to_string(TEST_MANAGED_PID), "insight"}), result), ERR_OK);
    EXPECT_NE(result.find("register ok, attributionId="), std::string::npos);
    EXPECT_NE(service.DumpActiveTasks().find(":" + std::to_string(TEST_MANAGED_PID) + "(insight"),
        std::string::npos);
    std::string idText = result.substr(result.find("=") + 1);
    idText.pop_back();

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "unregister", taskId, idText}), result),
        ERR_OK);
    EXPECT_EQ(result, "unregister ok\n");
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0300
 * @tc.name: dump task with invalid arguments
 * @tc.desc: wrong argument counts, unknown subcommands and bad tool texts map to error codes.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0300, TestSize.Level1)
{
    IPCSkeleton::SetCallingUid(TEST_HIDUMPER_SERVICE_UID);
    std::string result;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "register", "x"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "register", "x", "4321"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "register", "x", "4321", "bad_tool"}), result),
        DumpErrorCode::ERR_INTERNAL_ERROR);
    EXPECT_NE(result.find("error: invalid pid or tool"), std::string::npos);

    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "unregister", "x"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "unregister", "x", "4321", "extra"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);

    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "id"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "id", "x", "extra"}), result),
        DumpErrorCode::ERR_INVALID_NUM_ARGS_ERROR);

    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "not_a_sub"}), result),
        DumpErrorCode::ERR_INVALID_CMD_ERROR);
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0400
 * @tc.name: dump task from a non-hidumper caller
 * @tc.desc: a caller that is not the hidumper service is rejected by the --task entry.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0400, TestSize.Level1)
{
    std::string result;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task"}), result),
        DumpErrorCode::ERR_PERMISSION_DENY_ERROR);
    EXPECT_NE(result.find("permission deny"), std::string::npos);
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0500
 * @tc.name: dump the task with an exact id
 * @tc.desc: the --task id <taskId> filter prints exactly the task whose id equals
 *           the text; id fragments and unknown ids are reported as not found.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0500, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskIdA = MakeTaskId("dump_task_0500_a");
    std::string taskIdB = MakeTaskId("dump_task_0500_b");
    EXPECT_EQ(service.StartTask(taskIdA, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.StartTask(taskIdB, MakeTaskOptions(0)), ERR_OK);

    IPCSkeleton::SetCallingUid(TEST_HIDUMPER_SERVICE_UID);
    std::string result;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "id", taskIdA}), result), ERR_OK);
    EXPECT_NE(result.find(taskIdA), std::string::npos);
    EXPECT_EQ(result.find(taskIdB), std::string::npos);

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "id", "dump_task_0500"}), result), ERR_OK);
    EXPECT_NE(result.find("TaskManager task not found"), std::string::npos);
    EXPECT_EQ(result.find(taskIdA), std::string::npos);

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "id", MakeTaskId("dump_task_0500_none")}),
        result), ERR_OK);
    EXPECT_NE(result.find("TaskManager task not found"), std::string::npos);

    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishTask(taskIdA), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskIdB), ERR_OK);
}

/**
 * @tc.number: AppMgrServiceTask_DumpTask_0600
 * @tc.name: register and unregister hooks on a non-debuggable build
 * @tc.desc: the --task register/unregister subcommands do not exist when the system
 *           is not a debug build (commercial-like): they answer with the same
 *           unknown-command error and text as any other unknown subcommand and
 *           stay hidden from the help text, while the plain task dump stays
 *           available.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_DumpTask_0600, TestSize.Level1)
{
    IPCSkeleton::SetCallingUid(TEST_HIDUMPER_SERVICE_UID);
    std::string result;
    std::string unknownResult;
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "not_a_sub"}), unknownResult),
        DumpErrorCode::ERR_INVALID_CMD_ERROR);

    OHOS::system::SetMockSystemDebuggable(false);
    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "register", "x", "4321", "insight"}), result),
        DumpErrorCode::ERR_INVALID_CMD_ERROR);
    EXPECT_EQ(result, unknownResult);
    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task", "unregister", "x", "1"}), result),
        DumpErrorCode::ERR_INVALID_CMD_ERROR);
    EXPECT_EQ(result, unknownResult);

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"--task"}), result), ERR_OK);
    EXPECT_NE(result.find("TaskManager active tasks: total="), std::string::npos);

    result.clear();
    EXPECT_EQ(appMgrService_->Dump(MakeDumpArgs({"-h"}), result), ERR_OK);
    EXPECT_NE(result.find("--task id"), std::string::npos);
    EXPECT_EQ(result.find("--task register"), std::string::npos);
    EXPECT_EQ(result.find("--task unregister"), std::string::npos);
    OHOS::system::SetMockSystemDebuggable(true);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0100
 * @tc.name: attribute process via startAbility by the creator
 * @tc.desc: a creator-uid caller attributes the target process with the ability tool and
 *           the inactivity window restarts.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    int64_t deadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        deadline = service.tasks_[taskId].deadlineMillis;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_MILLIS));
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_NE(attributionId, 0);
    EXPECT_NE(service.DumpActiveTasks().find(std::to_string(attributionId) + ":" +
        std::to_string(TEST_MANAGED_PID) + "(ability"), std::string::npos);
    int64_t newDeadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        newDeadline = service.tasks_[taskId].deadlineMillis;
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(1));
        EXPECT_EQ(service.tasks_[taskId].attributions[attributionId].tool, AttributionTool::ABILITY);
        EXPECT_EQ(service.tasks_[taskId].attributions[attributionId].pid, TEST_MANAGED_PID);
    }
    // the window restart must be a fresh full window: the deadline moved forward by the
    // elapsed time (>= sleep) but never by more than one full timeout.
    EXPECT_GE(newDeadline - deadline, TEST_SLEEP_MILLIS);
    EXPECT_LE(newDeadline - deadline,
        static_cast<int64_t>(service.GetTimeoutSeconds()) * 1000);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0200
 * @tc.name: attribute process via startAbility by a task member
 * @tc.desc: the startAbility channel trusts the task creator alone: a managed member
 *           process carrying the key is not a reporter and no attribution happens.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_OTHER_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId memberId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, memberId), ERR_OK);

    // the managed member (different uid than the creator) is rejected while its entry is alive
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_OTHER_UID, TEST_OTHER_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(attributionId, 0);
    EXPECT_EQ(service.DumpActiveTasks().find(std::to_string(TEST_MANAGED_PID) + "(ability"),
        std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0300
 * @tc.name: attribute process via startAbility with a spoofed taskId
 * @tc.desc: a caller that is not the task creator is rejected: no attribution happens
 *           and the code does not disclose existence.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_OTHER_UID, TEST_OTHER_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(attributionId, 0);
    EXPECT_EQ(service.DumpActiveTasks().find(std::to_string(TEST_MANAGED_PID) + "(ability"),
        std::string::npos);
    // a negative uid is not the creator either
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, -1, TEST_CREATOR_PID, -1, TEST_MANAGED_PID, 0,
        attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0400
 * @tc.name: attribute process via startAbility with a replayed taskId
 * @tc.desc: a taskId of a finished or never-existing task is not trusted: no attribution
 *           happens.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0400, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0400");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
    AttributionId attributionId = 0;
    // finished task: replay
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    // never-existing task
    EXPECT_EQ(service.AttributeProcessForAbility(MakeTaskId("attr_0400_none"), TEST_CREATOR_UID,
        TEST_CREATOR_PID, -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.DumpActiveTasks().find(std::to_string(TEST_MANAGED_PID) + "(ability"),
        std::string::npos);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0500
 * @tc.name: attribute process via startAbility with invalid params
 * @tc.desc: an empty/oversized taskId or a non-positive target pid is rejected.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0500, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0500");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility("", TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::INVALID_PARAMETERS_ERR);
    std::string tooLongTaskId(TASK_ID_MAX_LEN + 1, 'd');
    EXPECT_EQ(service.AttributeProcessForAbility(tooLongTaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::INVALID_PARAMETERS_ERR);
    // control characters are never legitimate in a taskId and would allow log-line
    // injection in the security logs
    std::string injectedTaskId = "evil\r\n2026-10-15 fake-audit-line";
    EXPECT_EQ(service.AttributeProcessForAbility(injectedTaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::INVALID_PARAMETERS_ERR);
    // one-character taskId is the valid length boundary
    EXPECT_EQ(service.StartTask("x", MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.AttributeProcessForAbility("x", TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_EQ(service.FinishTask("x"), ERR_OK);
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID, 0, -1, 0,
        attributionId), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.DumpActiveTasks().find("(ability"), std::string::npos);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0600
 * @tc.name: warm restart re-attribution retires the previous handle
 * @tc.desc: each attribution gets a fresh handle; retiring the previous one before
 *           re-registering keeps a single live entry and restarts the window again.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0600, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0600");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId firstId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, firstId), ERR_OK);
    int64_t deadline = 0;
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        deadline = service.tasks_[taskId].deadlineMillis;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(TEST_SLEEP_MILLIS));
    // the same pid is re-attributed on a warm start after retiring the previous handle
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, firstId), ERR_OK);
    AttributionId secondId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, secondId), ERR_OK);
    EXPECT_NE(secondId, firstId);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(1));
        EXPECT_EQ(service.tasks_[taskId].attributions[secondId].tool, AttributionTool::ABILITY);
        // the window restart must be a fresh full window: the deadline
        // moved forward by at least the sleep but by no more than one full timeout.
        EXPECT_GE(service.tasks_[taskId].deadlineMillis - deadline, TEST_SLEEP_MILLIS);
        EXPECT_LE(service.tasks_[taskId].deadlineMillis - deadline,
            static_cast<int64_t>(service.GetTimeoutSeconds()) * 1000);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0700
 * @tc.name: member rejection holds regardless of the member entry lifecycle
 * @tc.desc: creator-only authorization is independent of the managed set: a member is
 *           rejected whether its attribution entry is alive or already retired.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0700, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0700");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionRecord attribution;
    attribution.pid = TEST_OTHER_PID;
    attribution.tool = AttributionTool::INSIGHT;
    AttributionId memberId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, memberId), ERR_OK);

    // the member is rejected while its entry is alive
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_OTHER_UID, TEST_OTHER_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    // the member entry is retired by its handle: the rejection is unchanged
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, memberId), ERR_OK);
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_OTHER_UID, TEST_OTHER_PID,
        -1, TEST_MANAGED_PID + 1, 0, attributionId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_0800
 * @tc.name: attribution quota bounds the startAbility channel
 * @tc.desc: once the per-task attribution set reaches TASK_MAX_ATTRIBUTIONS_PER_TASK,
 *           further attributions are dropped.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_0800, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0800");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    for (size_t i = 0; i < TASK_MAX_ATTRIBUTIONS_PER_TASK; ++i) {
        EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
            -1, static_cast<pid_t>(5000 + i), 0, attributionId), ERR_OK);
    }
    // quota reached: a new attribution is dropped
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_INVALID_OPERATION);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_RegisterAttributionQuota_0900
 * @tc.name: attribution quota bounds the register channel
 * @tc.desc: the per-task attribution quota also bounds RegisterAttribution: once the
 *           set reaches TASK_MAX_ATTRIBUTIONS_PER_TASK, further registrations are dropped.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RegisterAttributionQuota_0900, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_0900");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    for (size_t i = 0; i < TASK_MAX_ATTRIBUTIONS_PER_TASK; ++i) {
        AttributionRecord record;
        record.pid = static_cast<pid_t>(6000 + i);
        record.tool = AttributionTool::INSIGHT;
        EXPECT_EQ(service.RegisterAttribution(taskId, record, attributionId), ERR_OK);
    }
    // quota reached: a new registration is dropped
    AttributionRecord overflow;
    overflow.pid = TEST_MANAGED_PID;
    overflow.tool = AttributionTool::INSIGHT;
    EXPECT_EQ(service.RegisterAttribution(taskId, overflow, attributionId), ERR_INVALID_OPERATION);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OnProcessDiedCleanup_1100
 * @tc.name: process death removes attribution entries
 * @tc.desc: entries of a dead pid are removed from every task, so the quota slot is
 *           freed for new attributions.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnProcessDiedCleanup_1100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_1100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    service.OnProcessDied(TEST_MANAGED_PID, TEST_TARGET_UID);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(0));
    }
    // the freed quota slot is usable again
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeRegisterReuse_1200
 * @tc.name: ability attribution funnels into the shared registration path
 * @tc.desc: attribution and explicit registration write the same managed set with
 *           distinct handles; a process death sweeps every entry of the pid from that
 *           set.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeRegisterReuse_1200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_1200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    // creator attributes a process; the refresh path (retire + re-register) keeps one entry
    AttributionId abilityId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, abilityId), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcess(taskId, abilityId), ERR_OK);
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, abilityId), ERR_OK);
    // register the same pid explicitly with a different tool: the same set, a distinct handle
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId cliId = 0;
    EXPECT_EQ(service.RegisterAttribution(taskId, attribution, cliId), ERR_OK);
    EXPECT_NE(cliId, abilityId);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(2));
    }
    // the shared death sweep retires every entry of the pid at once
    service.OnProcessDied(TEST_MANAGED_PID, TEST_TARGET_UID);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(0));
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_1300
 * @tc.name: creator authorization is uid-only
 * @tc.desc: the startAbility channel trusts the creator uid alone: any caller pid is
 *           accepted for the task creator.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_1300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("attr_1300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    // creator uid with an arbitrary (unrelated) caller pid: accepted
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId, TEST_CREATOR_UID, 98765,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_NE(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId].attributions.size(), static_cast<size_t>(1));
        EXPECT_EQ(service.tasks_[taskId].attributions[attributionId].pid, TEST_MANAGED_PID);
    }
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_AttributeProcessForAbility_1400
 * @tc.name: taskId validity boundary cases
 * @tc.desc: a taskId of exactly TASK_ID_MAX_LEN is accepted; DEL (0x7f) and 0x1f
 *           control characters are rejected (log injection guard); high-bit UTF-8
 *           bytes are legitimate.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_AttributeProcessForAbility_1400, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string maxLenTaskId(TASK_ID_MAX_LEN, 'a');
    EXPECT_EQ(service.StartTask(maxLenTaskId, MakeTaskOptions(0)), ERR_OK);
    AttributionId attributionId = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(maxLenTaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_NE(attributionId, 0);
    EXPECT_EQ(service.FinishTask(maxLenTaskId), ERR_OK);

    std::string delTaskId = "evil\x7f";
    EXPECT_EQ(service.AttributeProcessForAbility(delTaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::INVALID_PARAMETERS_ERR);
    std::string unitSepTaskId = "evil\x1f";
    EXPECT_EQ(service.AttributeProcessForAbility(unitSepTaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), AAFwk::INVALID_PARAMETERS_ERR);

    // multi-byte UTF-8 (bytes >= 0x80) is legitimate
    std::string utf8TaskId = "\u4efb\u52a1";
    EXPECT_EQ(service.StartTask(utf8TaskId, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.AttributeProcessForAbility(utf8TaskId, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, attributionId), ERR_OK);
    EXPECT_EQ(service.FinishTask(utf8TaskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OnProcessDiedCleanup_1500
 * @tc.name: process death sweeps the pid from every task
 * @tc.desc: a pid attributed in two different tasks is removed from both at once.
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OnProcessDiedCleanup_1500, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId1 = MakeTaskId("attr_1500_a");
    std::string taskId2 = MakeTaskId("attr_1500_b");
    EXPECT_EQ(service.StartTask(taskId1, MakeTaskOptions(0)), ERR_OK);
    EXPECT_EQ(service.StartTask(taskId2, MakeTaskOptions(0)), ERR_OK);
    AttributionId id1 = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId1, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, id1), ERR_OK);
    AttributionId id2 = 0;
    EXPECT_EQ(service.AttributeProcessForAbility(taskId2, TEST_CREATOR_UID, TEST_CREATOR_PID,
        -1, TEST_MANAGED_PID, 0, id2), ERR_OK);

    // one death event sweeps the pid from both tasks
    service.OnProcessDied(TEST_MANAGED_PID, TEST_TARGET_UID);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_EQ(service.tasks_[taskId1].attributions.size(), static_cast<size_t>(0));
        EXPECT_EQ(service.tasks_[taskId2].attributions.size(), static_cast<size_t>(0));
    }
    EXPECT_EQ(service.FinishTask(taskId1), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId2), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_RegisterManagedProcessForCaller_0100
 * @tc.name: creator-ownership gate on the trusted in-process channel
 * @tc.desc: registration only succeeds on the task owned by the forwarded callerUid;
 *           a mismatched uid is rejected, a negative uid is rejected (no anchor)
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_RegisterManagedProcessForCaller_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("for_caller_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId ownerId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, TEST_CREATOR_UID, ownerId),
        ERR_OK);
    EXPECT_GT(ownerId, 0);

    // Forged taskId of another app's task: ownership mismatch must reject.
    AttributionId intruderId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, TEST_CREATOR_UID + 1,
        intruderId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(intruderId, 0);

    // A negative callerUid has no creator anchor. uid=0 is valid, but this task was
    // created by TEST_CREATOR_UID, so it is still rejected by the ownership check.
    AttributionId anchorlessId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, -1, anchorlessId),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, 0, anchorlessId),
        AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(anchorlessId, 0);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, ownerId, -1),
        AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, ownerId, 0),
        AAFwk::ERR_TASK_NOT_FOUND);

    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, ownerId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_UnregisterManagedProcessForCaller_0100
 * @tc.name: creator-ownership gate and idempotency on unregister
 * @tc.desc: unregister is keyed by attributionId; a mismatched uid is rejected,
 *           an already-removed attribution returns ERR_ATTRIBUTION_NOT_FOUND
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_UnregisterManagedProcessForCaller_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("for_caller_unreg_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    AttributionId attributionId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, TEST_CREATOR_UID,
        attributionId), ERR_OK);
    EXPECT_GT(attributionId, 0);

    // Ownership mismatch must reject.
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, attributionId, TEST_CREATOR_UID + 1),
        AAFwk::ERR_TASK_NOT_FOUND);

    // Owner unregister succeeds; a repeat is the legal already-removed timing.
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, attributionId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, attributionId, TEST_CREATOR_UID),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);

    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_CliOwnerDeathSweep_0100
 * @tc.name: sweep CLI attributions of the dead climgr owner
 * @tc.desc: OnCliOwnerDied removes only owner-stamped CLI records; the task record
 *           and its own lifecycle survive; the schedule index is released in the
 *           same critical section (a later unregister observes the removed timing)
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CliOwnerDeathSweep_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    ResetJudgeState();
    ResetScheduleState();
    service.OnCliOwnerResumed();  // normalize the singleton state shared across tests
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("cli_owner_sweep_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    // Mirror the production chain: the app_mgr_service gate stamps ownerUid from the
    // raw calling uid (aimgr), while callerUid stays the task creator's uid.
    SetTestCaller(TEST_CLI_OWNER_UID, TEST_CLI_OWNER_PID);
    AttributionRecord attribution;
    attribution.pid = TEST_MANAGED_PID;
    attribution.tool = AttributionTool::CLI;
    attribution.ownerUid = TEST_CLI_OWNER_UID;
    AttributionId ownerId = 0;
    EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution, TEST_CREATOR_UID, ownerId),
        ERR_OK);
    EXPECT_GT(ownerId, 0);

    service.OnCliOwnerDied();

    // The swept record is gone: unregister observes the legal already-removed timing.
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, ownerId, TEST_CREATOR_UID),
        AAFwk::ERR_ATTRIBUTION_NOT_FOUND);
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        EXPECT_TRUE(service.tasks_[taskId].attributions.empty());  // task record survives
    }
    {
        auto &sched = ProcessSchedule::GetInstance();
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        auto it = sched.taskToPids_.find(taskId);
        if (it != sched.taskToPids_.end()) {
            EXPECT_EQ(it->second.count(TEST_MANAGED_PID), 0u);  // schedule index released
        }
    }
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);  // restore identity for FinishTask
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_CliOwnerDeathSweep_0200
 * @tc.name: sweep scope is (ownerUid == AIMGR && tool == CLI)
 * @tc.desc: ability-manager-relay CLI (owner=5523), ownerless direct-call CLI (owner=0 — the
 *           dump/insight channel that bypasses the trusted gate) and a non-CLI record
 *           stamped owner=AIMGR all survive; only the direct-climgr CLI record is swept
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CliOwnerDeathSweep_0200, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    ResetJudgeState();
    ResetScheduleState();
    service.OnCliOwnerResumed();  // normalize the singleton state shared across tests
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("cli_owner_sweep_0200");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    auto registerRecord = [&service, &taskId](pid_t pid, int32_t ownerUid,
        AttributionTool tool) -> AttributionId {
        AttributionRecord attribution;
        attribution.pid = pid;
        attribution.tool = tool;
        attribution.ownerUid = ownerUid;
        AttributionId id = 0;
        EXPECT_EQ(service.RegisterManagedProcessForCaller(taskId, attribution,
            TEST_CREATOR_UID, id), ERR_OK);
        return id;
    };
    // direct climgr (swept) / ability-manager skill relay, stamped 5523 by IN_PROCESS_CALL (kept) /
    // ownerless direct-call channel: dump/insight bypass the trusted gate (kept)
    AttributionId directId = registerRecord(TEST_MANAGED_PID, TEST_CLI_OWNER_UID,
        AttributionTool::CLI);
    AttributionId relayId = registerRecord(TEST_MANAGED_PID + 1, 5523,
        AttributionTool::CLI);  // ability-manager relay uid; the skill executor shares the CLI tool value
    AttributionId inprocId = registerRecord(TEST_MANAGED_PID + 2, 0,
        AttributionTool::CLI);
    // defense in depth of the tool filter: even an AIMGR-stamped non-CLI record is kept
    AttributionId abilityId = registerRecord(TEST_MANAGED_PID + 3, TEST_CLI_OWNER_UID,
        AttributionTool::ABILITY);

    service.OnCliOwnerDied();

    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        auto &attributions = service.tasks_[taskId].attributions;
        EXPECT_EQ(attributions.count(directId), 0u);
        EXPECT_NE(attributions.count(relayId), 0u);
        EXPECT_NE(attributions.count(inprocId), 0u);
        EXPECT_NE(attributions.count(abilityId), 0u);
        EXPECT_EQ(attributions.size(), 3u);
    }
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, relayId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, inprocId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, abilityId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_CliOwnerDeathSweep_0300
 * @tc.name: stale in-flight guard and the resume path
 * @tc.desc: while the dead flag is set, every direct-climgr-channel registration is
 *           rejected regardless of the registrant pid — the window is total, with no
 *           pid comparison and no resume-on-fresh-pid; the samgr OnAdd signal
 *           (OnCliOwnerResumed) is the only channel re-opener
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_CliOwnerDeathSweep_0300, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    ResetJudgeState();
    ResetScheduleState();
    service.OnCliOwnerResumed();  // normalize the singleton state shared across tests
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("cli_owner_sweep_0300");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    auto registerCli = [&service, &taskId](pid_t registrantPid) {
        SetTestCaller(TEST_CLI_OWNER_UID, registrantPid);
        AttributionRecord attribution;
        attribution.pid = TEST_MANAGED_PID;
        attribution.tool = AttributionTool::CLI;
        attribution.ownerUid = TEST_CLI_OWNER_UID;
        AttributionId id = 0;
        int32_t ret = service.RegisterManagedProcessForCaller(taskId, attribution,
            TEST_CREATOR_UID, id);
        SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);  // restore identity for FinishTask
        return ret;
    };

    EXPECT_EQ(registerCli(TEST_CLI_OWNER_PID), ERR_OK);         // accepted while alive
    service.OnCliOwnerDied();                                    // dead: the window is total
    EXPECT_EQ(registerCli(TEST_CLI_OWNER_PID), AAFwk::INNER_ERR); // dead registrant pid rejected
    EXPECT_EQ(registerCli(TEST_CLI_OWNER_RELOADED_PID), AAFwk::INNER_ERR); // fresh pid too
    EXPECT_EQ(registerCli(TEST_CLI_OWNER_PID), AAFwk::INNER_ERR); // retry: no accidental resume
    service.OnCliOwnerResumed();                                 // samgr OnAdd: the only resume path
    EXPECT_EQ(registerCli(TEST_CLI_OWNER_RELOADED_PID), ERR_OK);

    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: TaskManagerService_OwnerStampAtGate_0100
 * @tc.name: the trusted gate stamps ownerUid from the raw calling uid
 * @tc.desc: AppMgrService::RegisterManagedProcess is the single authoritative stamp
 *           point: a raw 3092 caller stamps the AIMGR owner (death-sweep target), a
 *           raw 5523 caller stamps the ability-manager skill relay (never swept), an untrusted
 *           caller is rejected before any record exists — locking the cross-file
 *           contract that only the raw IPC uid decides the stamp, never callerUid
 */
HWTEST_F(TaskManagerServiceTest, TaskManagerService_OwnerStampAtGate_0100, TestSize.Level1)
{
    auto &service = TaskManagerService::GetInstance();
    ResetJudgeState();
    ResetScheduleState();
    service.OnCliOwnerResumed();  // normalize the singleton state shared across tests
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("owner_stamp_at_gate_0100");
    EXPECT_EQ(service.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);

    // The wrapper goes straight to the TaskManagerService singleton, so a bare
    // AppMgrService instance is enough (no Init/event handler needed).
    sptr<AppMgrService> appMgr = new (std::nothrow) AppMgrService();
    ASSERT_NE(appMgr, nullptr);

    // Direct climgr channel: the raw calling uid 3092 stamps the record AIMGR-owned.
    SetTestCaller(TEST_CLI_OWNER_UID, TEST_CLI_OWNER_PID);
    AttributionId cliId = 0;
    EXPECT_EQ(appMgr->RegisterManagedProcess(taskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::CLI), TEST_CREATOR_UID, cliId), ERR_OK);
    EXPECT_GT(cliId, 0);

    // ability-manager skill relay channel: the raw calling uid 5523 stamps foundation — the
    // stamp never comes from the forwarded callerUid, which is the creator's uid.
    SetTestCaller(5523, TEST_CLI_OWNER_PID + 1);
    AttributionId relayId = 0;
    EXPECT_EQ(appMgr->RegisterManagedProcess(taskId, TEST_MANAGED_PID + 1,
        static_cast<int32_t>(AttributionTool::CLI), TEST_CREATOR_UID, relayId), ERR_OK);
    EXPECT_GT(relayId, 0);

    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        auto &attributions = service.tasks_[taskId].attributions;
        EXPECT_EQ(attributions[cliId].ownerUid, TEST_CLI_OWNER_UID);   // 3092 stamped
        EXPECT_EQ(attributions[relayId].ownerUid, 5523);               // 5523 stamped
    }

    // Untrusted caller: rejected before any record exists (no attribution leaked).
    SetTestCaller(TEST_OTHER_UID, TEST_OTHER_PID);
    AttributionId rejectedId = 0;
    EXPECT_EQ(appMgr->RegisterManagedProcess(taskId, TEST_MANAGED_PID + 2,
        static_cast<int32_t>(AttributionTool::CLI), TEST_CREATOR_UID, rejectedId),
        AAFwk::ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(rejectedId, 0);

    // The stamp decides the sweep: the 3092 record is removed on the CLI owner
    // death, the 5523 record survives it.
    service.OnCliOwnerDied();
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        auto &attributions = service.tasks_[taskId].attributions;
        EXPECT_EQ(attributions.count(cliId), 0u);
        EXPECT_NE(attributions.count(relayId), 0u);
    }

    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.UnregisterManagedProcessForCaller(taskId, relayId, TEST_CREATOR_UID), ERR_OK);
    EXPECT_EQ(service.FinishTask(taskId), ERR_OK);
}

/**
 * @tc.number: AppMgrServiceTask_CliManagedUid_0100
 * @tc.name: CLI targetUid comes from the existing callerUid channel
 * @tc.desc: AppMgrService maps callerUid to targetUid only for CLI, including uid=0.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_CliManagedUid_0100, TestSize.Level1)
{
    TaskManagerService::GetInstance().OnCliOwnerResumed();  // normalize the shared death-watch state
    IPCSkeleton::SetCallingUid(0);
    IPCSkeleton::SetCallingPid(TEST_CREATOR_PID);
    std::string taskId = MakeTaskId("cli_managed_uid_0100");
    auto &taskManager = TaskManagerService::GetInstance();
    EXPECT_EQ(taskManager.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    IPCSkeleton::SetCallingUid(TEST_AIMGR_SERVICE_UID);
    AttributionId attributionId = 0;
    EXPECT_EQ(appMgrService_->RegisterManagedProcess(taskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::CLI), 0, attributionId), ERR_OK);
    ASSERT_GT(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(taskManager.tasksMutex_);
        const auto &record = taskManager.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.uid, 0);
        EXPECT_EQ(record.tool, AttributionTool::CLI);
    }
    EXPECT_EQ(appMgrService_->UnregisterManagedProcess(taskId, attributionId, 0), ERR_OK);
    IPCSkeleton::SetCallingUid(0);
    EXPECT_EQ(taskManager.FinishTask(taskId), ERR_OK);

    IPCSkeleton::SetCallingUid(0);
    std::string mismatchTaskId = MakeTaskId("cli_managed_uid_0200");
    EXPECT_EQ(taskManager.StartTask(mismatchTaskId, MakeTaskOptions(0)), ERR_OK);
    IPCSkeleton::SetCallingUid(TEST_AIMGR_SERVICE_UID);
    AttributionId mismatchId = 0;
    EXPECT_EQ(appMgrService_->RegisterManagedProcess(mismatchTaskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::CLI), TEST_CREATOR_UID, mismatchId), AAFwk::ERR_TASK_NOT_FOUND);
    EXPECT_EQ(mismatchId, 0);
    AttributionId negativeId = 0;
    EXPECT_EQ(appMgrService_->RegisterManagedProcess(mismatchTaskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::CLI), -1, negativeId), AAFwk::INVALID_PARAMETERS_ERR);
    EXPECT_EQ(negativeId, 0);
    IPCSkeleton::SetCallingUid(0);
    EXPECT_EQ(taskManager.FinishTask(mismatchTaskId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}

/**
 * @tc.number: AppMgrServiceTask_SkillCliManagedUid_0100
 * @tc.name: foundation-relayed CLI resolves targetUid from the target AppRunningRecord
 * @tc.desc: Skill keeps the CLI tool type but does not confuse its creator uid with the target uid.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_SkillCliManagedUid_0100, TestSize.Level1)
{
    auto appInfo = std::make_shared<ApplicationInfo>();
    appInfo->uid = TEST_TARGET_UID;
    BundleInfo bundleInfo;
    auto appRecord = appMgrService_->appMgrServiceInner_->appRunningManager_->CreateAppRunningRecord(
        appInfo, "task_skill_cli_managed_uid_test", bundleInfo, "");
    ASSERT_NE(appRecord, nullptr);
    appRecord->SetUid(TEST_TARGET_UID);
    appRecord->GetPriorityObject()->SetPid(TEST_MANAGED_PID);

    auto &taskManager = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("skill_cli_managed_uid_0100");
    EXPECT_EQ(taskManager.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    IPCSkeleton::SetCallingUid(TEST_FOUNDATION_UID);
    AttributionId attributionId = 0;
    EXPECT_EQ(appMgrService_->RegisterManagedProcess(taskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::CLI), TEST_CREATOR_UID, attributionId), ERR_OK);
    EXPECT_GT(attributionId, 0);
    if (attributionId <= 0) {
        SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
        EXPECT_EQ(taskManager.FinishTask(taskId), ERR_OK);
        return;
    }
    {
        std::lock_guard<ffrt::mutex> lock(taskManager.tasksMutex_);
        const auto &record = taskManager.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.uid, TEST_TARGET_UID);
        EXPECT_NE(record.uid, TEST_CREATOR_UID);
        EXPECT_EQ(record.tool, AttributionTool::CLI);
    }
    EXPECT_EQ(appMgrService_->UnregisterManagedProcess(taskId, attributionId, TEST_CREATOR_UID), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(taskManager.FinishTask(taskId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}

/**
 * @tc.number: AppMgrServiceTask_InsightManagedUid_0100
 * @tc.name: Insight targetUid comes from the target AppRunningRecord
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_InsightManagedUid_0100, TestSize.Level1)
{
    TaskManagerService::GetInstance().OnCliOwnerResumed();  // normalize the shared death-watch state
    auto appInfo = std::make_shared<ApplicationInfo>();
    appInfo->uid = TEST_TARGET_UID;
    BundleInfo bundleInfo;
    auto appRecord = appMgrService_->appMgrServiceInner_->appRunningManager_->CreateAppRunningRecord(
        appInfo, "task_managed_uid_test", bundleInfo, "");
    ASSERT_NE(appRecord, nullptr);
    appRecord->SetUid(TEST_TARGET_UID);
    appRecord->GetPriorityObject()->SetPid(TEST_MANAGED_PID);

    auto &taskManager = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("insight_managed_uid_0100");
    EXPECT_EQ(taskManager.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    IPCSkeleton::SetCallingUid(TEST_AIMGR_SERVICE_UID);
    AttributionId attributionId = 0;
    EXPECT_EQ(appMgrService_->RegisterManagedProcess(taskId, TEST_MANAGED_PID,
        static_cast<int32_t>(AttributionTool::INSIGHT), TEST_CREATOR_UID, attributionId), ERR_OK);
    ASSERT_GT(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(taskManager.tasksMutex_);
        const auto &record = taskManager.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.uid, TEST_TARGET_UID);
        EXPECT_EQ(record.tool, AttributionTool::INSIGHT);
    }
    EXPECT_EQ(appMgrService_->UnregisterManagedProcess(taskId, attributionId, TEST_CREATOR_UID), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(taskManager.FinishTask(taskId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}
/**
 * @tc.number: AppMgrServiceTask_A2AManagedUid_0100
 * @tc.name: AppMgrService resolves A2A targetUid from the target AppRunningRecord
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_A2AManagedUid_0100, TestSize.Level1)
{
    FoundationTokenGuard tokenGuard;
    auto appInfo = std::make_shared<ApplicationInfo>();
    appInfo->uid = TEST_TARGET_UID;
    BundleInfo bundleInfo;
    auto appRecord = appMgrService_->appMgrServiceInner_->appRunningManager_->CreateAppRunningRecord(
        appInfo, "task_a2a_managed_uid_test", bundleInfo, "");
    ASSERT_NE(appRecord, nullptr);
    appRecord->SetUid(TEST_TARGET_UID);
    appRecord->GetPriorityObject()->SetPid(TEST_MANAGED_PID);

    auto &taskManager = TaskManagerService::GetInstance();
    std::string taskId = MakeTaskId("app_a2a_managed_uid_0100");
    EXPECT_EQ(taskManager.StartTask(taskId, MakeTaskOptions(0)), ERR_OK);
    uint32_t creatorTokenId = 0;
    {
        std::lock_guard<ffrt::mutex> lock(taskManager.tasksMutex_);
        creatorTokenId = taskManager.tasks_[taskId].creatorTokenId;
    }
    AttributionId attributionId = 0;
    EXPECT_EQ(appMgrService_->AttributeTaskForA2A(taskId, creatorTokenId, TEST_MANAGED_PID, attributionId), ERR_OK);
    ASSERT_GT(attributionId, 0);
    {
        std::lock_guard<ffrt::mutex> lock(taskManager.tasksMutex_);
        const auto &record = taskManager.tasks_[taskId].attributions[attributionId];
        EXPECT_EQ(record.uid, TEST_TARGET_UID);
        EXPECT_EQ(record.tool, AttributionTool::A2A);
    }
    EXPECT_EQ(appMgrService_->UnregisterTaskForA2A(taskId, attributionId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(taskManager.FinishTask(taskId), ERR_OK);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
}

/**
 * @tc.number: AppMgrServiceTask_CreateAgentTask_0200
 * @tc.name: create agent task through the app manager entry
 * @tc.desc: the createAgentTask entry is guarded by the ccm switch (on by default)
 *           and creates a submitted record through the app manager service entry.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_CreateAgentTask_0200, TestSize.Level1)
{
    std::string localId;
    EXPECT_EQ(appMgrService_->CreateAgentTask("tms_gate_granted", "tms_gate_desc", localId), ERR_OK);
    auto &service = TaskManagerService::GetInstance();
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        ASSERT_EQ(service.tasks_.count(localId), 1U);
        const auto &record = service.tasks_.at(localId);
        EXPECT_EQ(record.title, "tms_gate_granted");
        EXPECT_EQ(record.state->GetState(), AgentTaskState::SUBMITTED);
        EXPECT_EQ(record.creatorUid, TEST_CREATOR_UID);
        EXPECT_EQ(record.creatorPid, TEST_CREATOR_PID);
    }
    service.OnProcessDied(TEST_CREATOR_PID, TEST_CREATOR_UID);
    // only the creator process may activate or finish a submitted record, so the dead
    // creator's record is reclaimed together with its quota slot
    EXPECT_EQ(service.tasks_.count(localId), 0U);
    EXPECT_TRUE(service.taskCountByUid_.empty());
    {
        std::lock_guard<ffrt::mutex> lock(service.tasksMutex_);
        service.tasks_.clear();
        service.taskCountByUid_.clear();
    }
}

/**
 * @tc.number: AppMgrServiceTask_GetAgentTaskInfo_0100
 * @tc.name: query agent task info from a non-foundation caller
 * @tc.desc: a caller outside the foundation process is rejected with
 *           ERR_PERMISSION_DENIED and the info parameter stays untouched.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_GetAgentTaskInfo_0100, TestSize.Level1)
{
    // the fixture's caller identity (TEST_CREATOR_UID) is not the foundation process
    AgentTaskInfo info;
    info.state = AgentTaskState::WORKING;
    EXPECT_EQ(appMgrService_->GetAgentTaskInfo("tms_query_gate", info), ERR_PERMISSION_DENIED);
    // the gate rejects without touching the output parameter
    EXPECT_EQ(info.state, AgentTaskState::WORKING);
}

/**
 * @tc.number: AppMgrServiceTask_GetAgentTaskInfo_0200
 * @tc.name: query agent task info from the foundation process
 * @tc.desc: a foundation-process caller reads the live task info (creator identity
 *           included) through the app manager service entry; a finished task
 *           reports ERR_TASK_NOT_FOUND.
 */
HWTEST_F(AppMgrServiceTaskTest, AppMgrServiceTask_GetAgentTaskInfo_0200, TestSize.Level1)
{
    std::string localId;
    auto &service = TaskManagerService::GetInstance();
    EXPECT_EQ(appMgrService_->CreateAgentTask("tms_query_gate_ok", "", localId), ERR_OK);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    AgentTaskInfo info;
    EXPECT_EQ(appMgrService_->GetAgentTaskInfo(localId, info), ERR_OK);
    EXPECT_EQ(info.creatorUid, TEST_CREATOR_UID);
    EXPECT_EQ(info.state, AgentTaskState::SUBMITTED);
    SetTestCaller(TEST_CREATOR_UID, TEST_CREATOR_PID);
    EXPECT_EQ(service.FinishAgentTask(localId), ERR_OK);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    EXPECT_EQ(appMgrService_->GetAgentTaskInfo(localId, info), AAFwk::ERR_TASK_NOT_FOUND);
}

}  // namespace AppExecFwk
}  // namespace OHOS
