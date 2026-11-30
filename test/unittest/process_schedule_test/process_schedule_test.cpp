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

#include <string>
#include <thread>
#include <vector>

// Workaround to access private members for testing
// NOLINTNEXTLINE(g.nam.03-cpp): Redefining C++ keyword 'private' for unit testing
#define private public
#include "task_mgr/process_schedule.h"
#undef private

#include "task_mgr/common.h"
#include "concurrent_task_client.h"
#include "mem_mgr_client.h"
#include "res_sched_util.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
using AAFwk::ResSchedUtil;
namespace {
constexpr pid_t TEST_PID_A = 4312;
constexpr pid_t TEST_PID_B = 4401;
constexpr pid_t TEST_PID_C = 4500;
constexpr int32_t TEST_UID_A = 20010001;
constexpr int32_t TEST_UID_B = 20010002;
constexpr pid_t TEST_CREATOR_PID_A = 100;
constexpr pid_t TEST_CREATOR_PID_B = 101;
constexpr AttributionId TEST_ID_1 = 1;
constexpr AttributionId TEST_ID_2 = 2;
constexpr AttributionId TEST_ID_3 = 3;
constexpr AttributionId TEST_ID_4 = 4;
const std::string TEST_TASK_HIGH = "sched_t1_high";
const std::string TEST_TASK_MEDIUM = "sched_t2_medium";
const std::string TEST_TASK_LOW = "sched_t3_low";

ScheduleAttributionInfo MakeInfo(const std::string &taskId, int32_t level, pid_t pid,
    AttributionTool tool, AttributionId attributionId, int32_t targetUid = TEST_UID_A)
{
    ScheduleAttributionInfo info;
    info.taskId = taskId;
    info.creatorPid = TEST_CREATOR_PID_A;
    info.creatorUid = TEST_UID_A;
    info.taskLevel = level;
    info.attributionId = attributionId;
    info.record.pid = pid;
    info.record.uid = targetUid;
    info.record.tool = tool;
    info.record.attributedTimeMillis = 100;
    return info;
}

void ResetSchedule()
{
    auto &sched = ProcessSchedule::GetInstance();
    std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
    sched.taskToPids_.clear();
    sched.pidEntries_.clear();
    sched.qosSessionIds_ = {-1, -1, -1};
    sched.qosSessionsCreated_ = false;
}

}  // namespace

class ProcessScheduleTest : public testing::Test {
public:
    void SetUp() override
    {
        ResetSchedule();
        Memory::MemMgrClient::GetInstance().notifications.clear();
        ResSchedUtil::GetInstance().events.clear();
        ConcurrentTask::ConcurrentTaskClient::GetInstance().Reset();
    }
    void TearDown() override
    {
        ResetSchedule();
        Memory::MemMgrClient::GetInstance().notifications.clear();
        ResSchedUtil::GetInstance().events.clear();
        ConcurrentTask::ConcurrentTaskClient::GetInstance().Reset();
    }
};

HWTEST_F(ProcessScheduleTest, ProcessSchedule_OnlyCliStartsEachAttribution_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    auto &entry = sched.pidEntries_[TEST_PID_A];
    EXPECT_EQ(entry.level, TASK_PRIORITY_HIGH);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_2].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_HIGH);
    EXPECT_EQ(entry.lastNotified[TEST_ID_2].effectiveLevel, TASK_PRIORITY_HIGH);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_VirtualWinsOverCli_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_2));
    auto &entry = sched.pidEntries_[TEST_PID_A];
    EXPECT_EQ(entry.level, TASK_PRIORITY_HIGH);
    EXPECT_FALSE(entry.lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_2].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_2].effectiveLevel, TASK_PRIORITY_HIGH);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_OtherToolVetoesAndRecovery_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(1));
    EXPECT_EQ(memNotifications[0].event, Memory::LifecycleEvent::CLI_TOOL_START);

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::INSIGHT, TEST_ID_2));
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(2));
    EXPECT_EQ(memNotifications[1].event, Memory::LifecycleEvent::CLI_TOOL_END);

    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_2);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(3));
    EXPECT_EQ(memNotifications[2].event, Memory::LifecycleEvent::CLI_TOOL_START);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_StrategySwitch_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_2));
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(2));
    EXPECT_EQ(memNotifications[1].event, Memory::LifecycleEvent::CLI_TOOL_END);

    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_2);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(3));
    EXPECT_EQ(memNotifications[2].event, Memory::LifecycleEvent::CLI_TOOL_START);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_DowngradeAppliesLowerLevel_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);

    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_LOW);
    auto &entry = sched.pidEntries_[TEST_PID_A];
    EXPECT_EQ(entry.level, TASK_PRIORITY_LOW);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_1].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_LOW);

    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_1].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_MEDIUM);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_LastEffectiveLevelPerAttribution_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(2));
    EXPECT_EQ(rssEvents[0].type, 3);
    EXPECT_EQ(rssEvents[1].type, 3);

    // Both attributions move from HIGH to MEDIUM; each must use its own previous notified level.
    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(4));
    EXPECT_EQ(rssEvents[2].type, 2);
    EXPECT_EQ(rssEvents[3].type, 2);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].effectiveLevel,
        TASK_PRIORITY_MEDIUM);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].effectiveLevel,
        TASK_PRIORITY_MEDIUM);

    // Raising one task level without changing merged must not emit a new notification.
    sched.OnTaskLevelChanged(TEST_TASK_LOW, TASK_PRIORITY_MEDIUM);
    EXPECT_EQ(rssEvents.size(), static_cast<size_t>(4));

    // END and recovery retain each attribution's own last notified level.
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::INSIGHT, TEST_ID_3));
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(6));
    EXPECT_EQ(rssEvents[4].type, 0);
    EXPECT_EQ(rssEvents[5].type, 0);
    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_3);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(8));
    EXPECT_EQ(rssEvents[6].type, 2);
    EXPECT_EQ(rssEvents[7].type, 2);

    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_HIGH);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(10));
    EXPECT_EQ(rssEvents[8].type, 3);
    EXPECT_EQ(rssEvents[9].type, 3);

    // Removing ID_1 ends that attribution, then ID_2 alone moves HIGH -> MEDIUM.
    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_1);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(12));
    EXPECT_EQ(rssEvents[10].type, 0);
    EXPECT_EQ(rssEvents[11].type, 2);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified.count(TEST_ID_1), 0);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].effectiveLevel,
        TASK_PRIORITY_MEDIUM);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_ConvertEffectiveLevelToPriority_0100, TestSize.Level1)
{
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(TASK_PRIORITY_LOW), 1);
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(TASK_PRIORITY_MEDIUM), 2);
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(TASK_PRIORITY_HIGH), 3);
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(0), -1);
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(50), -1);
    EXPECT_EQ(ProcessSchedule::ConvertEffectiveLevelToPriority(400), -1);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_QosGlobalSessionLifecycle_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto &client = ConcurrentTask::ConcurrentTaskClient::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));

    EXPECT_EQ(client.createCallCount, 3);
    ASSERT_EQ(client.setCalls.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.setCalls[0], std::make_pair(1, 1));
    EXPECT_EQ(client.setCalls[1], std::make_pair(2, 2));
    EXPECT_EQ(client.setCalls[2], std::make_pair(3, 3));
    ASSERT_EQ(client.removePids.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.removePids[0], TEST_PID_A);
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.addCalls[0], std::make_pair(3, TEST_PID_A));

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_B,
        AttributionTool::CLI, TEST_ID_2));
    EXPECT_EQ(client.createCallCount, 3);
    ASSERT_EQ(client.removePids.size(), static_cast<size_t>(2));
    EXPECT_EQ(client.removePids[1], TEST_PID_B);
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(2));
    // LOW maps to session priority 1, not 3.
    EXPECT_EQ(client.addCalls[1], std::make_pair(1, TEST_PID_B));

    // The task level change only re-judges the pids attributed to that task (PID_A);
    // PID_B keeps its own merged LOW level and stays in the LOW session.
    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    ASSERT_EQ(client.removePids.size(), static_cast<size_t>(3));
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.removePids[2], TEST_PID_A);
    EXPECT_EQ(client.addCalls[2], std::make_pair(2, TEST_PID_A));

    auto sameLevel = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1);
    sched.NotifyControlLocked(sameLevel, TASK_PRIORITY_MEDIUM, TASK_PRIORITY_MEDIUM,
        ScheduleControlScenario::SELECTION_RECOVERED);
    // NotifyControlLocked no longer touches QoS membership directly; the per-pid
    // reconciliation in RecomputePidLocked owns session attach/detach.
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(3));

    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_2);
    ASSERT_EQ(client.removePids.size(), static_cast<size_t>(4));
    EXPECT_EQ(client.removePids[3], TEST_PID_B);
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(3));
    sched.OnProcessDied(TEST_PID_A);
    ASSERT_EQ(client.removePids.size(), static_cast<size_t>(5));
    EXPECT_EQ(client.removePids[4], TEST_PID_A);
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.createCallCount, 3);
    EXPECT_EQ(client.setCalls.size(), static_cast<size_t>(3));
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_QosInterfaceFailuresDoNotRetry_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto &client = ConcurrentTask::ConcurrentTaskClient::GetInstance();
    auto info = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1);

    client.createResult = -1;
    sched.OnAttributionAdded(info);
    EXPECT_EQ(client.createCallCount, 3);
    EXPECT_TRUE(client.setCalls.empty());
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.addCalls[0], std::make_pair(-1, TEST_PID_A));
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_B,
        AttributionTool::CLI, TEST_ID_2));
    EXPECT_EQ(client.createCallCount, 3);
    EXPECT_TRUE(client.setCalls.empty());
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(2));
    EXPECT_EQ(client.addCalls[1], std::make_pair(-1, TEST_PID_B));
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(2));

    ResetSchedule();
    client.Reset();
    client.setResult = -1;
    sched.OnAttributionAdded(info);
    EXPECT_EQ(client.createCallCount, 3);
    EXPECT_EQ(client.setCalls.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));
    sched.NotifyControlLocked(info, TASK_PRIORITY_HIGH, TASK_PRIORITY_HIGH,
        ScheduleControlScenario::SELECTION_RECOVERED);
    EXPECT_EQ(client.createCallCount, 3);
    EXPECT_EQ(client.setCalls.size(), static_cast<size_t>(3));
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));

    ResetSchedule();
    client.Reset();
    client.addResult = -1;
    sched.OnAttributionAdded(info);
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    sched.NotifyControlLocked(info, TASK_PRIORITY_HIGH, TASK_PRIORITY_HIGH,
        ScheduleControlScenario::SELECTION_RECOVERED);
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));

    ResetSchedule();
    client.Reset();
    client.removeResult = -1;
    sched.OnAttributionAdded(info);
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.addCalls[0], std::make_pair(3, TEST_PID_A));
    sched.NotifyControlLocked(info, TASK_PRIORITY_HIGH, TASK_PRIORITY_HIGH,
        ScheduleControlScenario::SELECTION_RECOVERED);
    EXPECT_EQ(client.removePids.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.addCalls.size(), static_cast<size_t>(1));
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_StrategySwitchOnDowngrade_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_2));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);

    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_2);
    auto &entry = sched.pidEntries_[TEST_PID_A];
    EXPECT_EQ(entry.level, TASK_PRIORITY_LOW);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_1].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_LOW);
    EXPECT_EQ(entry.lastNotified[TEST_ID_1].info.record.tool, AttributionTool::CLI);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_BatchRemovalKeepsSurvivor_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_2));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_3));
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_3].started);

    sched.OnTaskAttributionsRemoved(TEST_TASK_HIGH, {TEST_ID_1, TEST_ID_2});
    auto &entry = sched.pidEntries_[TEST_PID_A];
    EXPECT_EQ(entry.attributions.size(), 1);
    EXPECT_EQ(entry.lastNotified.count(TEST_ID_1), 0);
    EXPECT_EQ(entry.lastNotified.count(TEST_ID_2), 0);
    EXPECT_TRUE(entry.lastNotified[TEST_ID_3].started);
    EXPECT_EQ(entry.lastNotified[TEST_ID_3].effectiveLevel, TASK_PRIORITY_MEDIUM);
    EXPECT_EQ(sched.taskToPids_.count(TEST_TASK_HIGH), 0);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(3));
    EXPECT_EQ(memNotifications[0].event, Memory::LifecycleEvent::CLI_TOOL_START);
    EXPECT_EQ(memNotifications[1].event, Memory::LifecycleEvent::CLI_TOOL_END);
    EXPECT_EQ(memNotifications[2].event, Memory::LifecycleEvent::CLI_TOOL_START);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(5));
    EXPECT_EQ(rssEvents[0].type, 3);
    EXPECT_EQ(rssEvents[1].type, 0);
    EXPECT_EQ(rssEvents[2].type, 3);
    EXPECT_EQ(rssEvents[3].type, 0);
    EXPECT_EQ(rssEvents[3].pid, TEST_PID_A);
    EXPECT_EQ(rssEvents[4].type, 2);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_UpdatePreservesHandleAndRefreshesState_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    auto info = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::ABILITY, TEST_ID_1);
    sched.OnAttributionAdded(info);
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(rssEvents.empty());

    info.record.tool = AttributionTool::VIRTUAL_SCREEN_ABILITY;
    sched.OnAttributionUpdated(info);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].attributions[TEST_ID_1].record.attributedTimeMillis, 100);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(1));
    EXPECT_EQ(rssEvents[0].type, 3);
    EXPECT_EQ(rssEvents[0].pid, TEST_PID_A);

    info.record.tool = AttributionTool::ABILITY;
    sched.OnAttributionUpdated(info);
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(2));
    EXPECT_EQ(rssEvents[1].type, 0);
    EXPECT_EQ(rssEvents[1].pid, TEST_PID_A);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_RemoveIsByAttributionId_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));

    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_1);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].attributions.count(TEST_ID_1), 0);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].attributions.count(TEST_ID_2), 1);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].level, TASK_PRIORITY_LOW);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(3));
    EXPECT_EQ(memNotifications[2].event, Memory::LifecycleEvent::CLI_TOOL_END);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(4));
    EXPECT_EQ(rssEvents[2].type, 0);
    EXPECT_EQ(rssEvents[2].pid, TEST_PID_A);
    EXPECT_EQ(rssEvents[3].type, 1);

    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_1);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].attributions.count(TEST_ID_2), 1);
    EXPECT_EQ(memNotifications.size(), static_cast<size_t>(3));
    EXPECT_EQ(rssEvents.size(), static_cast<size_t>(4));
    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_2);
    EXPECT_TRUE(sched.pidEntries_.empty());
    EXPECT_TRUE(sched.taskToPids_.empty());
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(4));
    EXPECT_EQ(memNotifications[3].event, Memory::LifecycleEvent::CLI_TOOL_END);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(5));
    EXPECT_EQ(rssEvents[4].type, 0);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_UidMissingAndRecovery_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    auto info = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1, -1);
    sched.OnAttributionAdded(info);
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);

    info.record.uid = 0;
    sched.OnAttributionUpdated(info);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].info.record.uid, 0);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(1));
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(1));
    EXPECT_EQ(rssEvents[0].type, 3);

    info.record.uid = -1;
    sched.OnAttributionUpdated(info);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);

    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_LOW);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_HIGH);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].info.record.uid, 0);
    EXPECT_EQ(memNotifications.size(), static_cast<size_t>(1));
    EXPECT_EQ(rssEvents.size(), static_cast<size_t>(1));

    info.record.uid = TEST_UID_B;
    info.taskLevel = TASK_PRIORITY_LOW;
    sched.OnAttributionUpdated(info);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].effectiveLevel, TASK_PRIORITY_LOW);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].info.record.uid, TEST_UID_B);
    EXPECT_EQ(memNotifications.size(), static_cast<size_t>(1));
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(2));
    EXPECT_EQ(rssEvents[1].type, 1);
    EXPECT_EQ(rssEvents[1].pid, TEST_PID_A);
    EXPECT_EQ(rssEvents[1].uid, TEST_UID_B);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_DeathAndNewLifecycle_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_B,
        AttributionTool::CLI, TEST_ID_2));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_C,
        AttributionTool::CLI, TEST_ID_4, -1));
    sched.OnProcessDied(TEST_PID_C);
    EXPECT_EQ(memNotifications.size(), static_cast<size_t>(1));
    EXPECT_EQ(rssEvents.size(), static_cast<size_t>(2));

    sched.OnProcessDied(TEST_PID_A);
    EXPECT_EQ(sched.pidEntries_.count(TEST_PID_A), 0);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_B].lastNotified[TEST_ID_2].started);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(3));
    EXPECT_EQ(rssEvents[2].type, 0);
    EXPECT_EQ(rssEvents[2].pid, TEST_PID_A);
    EXPECT_EQ(memNotifications.size(), static_cast<size_t>(1));

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_3));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_3].started);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(4));
    EXPECT_EQ(rssEvents[3].type, 3);
    sched.OnProcessDied(TEST_PID_B);
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(2));
    EXPECT_EQ(memNotifications[1].event, Memory::LifecycleEvent::CLI_TOOL_END);
    EXPECT_EQ(memNotifications[1].pid, TEST_PID_B);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(5));
    EXPECT_EQ(rssEvents[4].type, 0);
    EXPECT_EQ(rssEvents[4].pid, TEST_PID_B);
    sched.OnProcessDied(TEST_PID_A);
    EXPECT_TRUE(sched.pidEntries_.empty());
    EXPECT_TRUE(sched.taskToPids_.empty());
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(6));
    EXPECT_EQ(rssEvents[5].type, 0);
    EXPECT_EQ(rssEvents[5].pid, TEST_PID_A);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_InputGuardsAndDump_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, 0,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, 0));
    sched.OnAttributionUpdated(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, -1));
    sched.OnAttributionUpdated(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, -2));
    sched.OnAttributionRemoved(TEST_TASK_HIGH, -1);
    sched.OnAttributionRemoved(TEST_TASK_HIGH, 0);
    sched.OnTaskLevelChanged(std::string("ghost_task"), TASK_PRIORITY_HIGH);
    sched.OnProcessDied(0);
    sched.OnProcessDied(TEST_PID_B);
    EXPECT_TRUE(sched.pidEntries_.empty());
    EXPECT_TRUE(sched.taskToPids_.empty());

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    std::string dump = sched.DumpSchedule();
    EXPECT_NE(dump.find("tasks=1 pids=1"), std::string::npos);
    EXPECT_NE(dump.find("task #" + TEST_TASK_HIGH), std::string::npos);
    EXPECT_NE(dump.find("effectiveLevel [HIGH(300)]"), std::string::npos);
}
HWTEST_F(ProcessScheduleTest, ProcessSchedule_EventSequenceAndPayload_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &memNotifications = Memory::MemMgrClient::GetInstance().notifications;
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(1));
    EXPECT_EQ(memNotifications[0].event, Memory::LifecycleEvent::CLI_TOOL_START);
    EXPECT_EQ(memNotifications[0].pid, TEST_PID_A);
    EXPECT_EQ(memNotifications[0].uid, TEST_UID_A);
    EXPECT_EQ(memNotifications[0].callerPid, TEST_CREATOR_PID_A);
    EXPECT_EQ(memNotifications[0].callerUid, TEST_UID_A);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(1));
    EXPECT_EQ(rssEvents[0].type, 3);
    EXPECT_EQ(rssEvents[0].pid, TEST_PID_A);
    EXPECT_EQ(rssEvents[0].uid, TEST_UID_A);
    EXPECT_EQ(rssEvents[0].callerPid, TEST_CREATOR_PID_A);
    EXPECT_EQ(rssEvents[0].callerUid, TEST_UID_A);
    EXPECT_EQ(rssEvents[0].processType, 1);

    sched.OnAttributionUpdated(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_1));
    ASSERT_EQ(memNotifications.size(), static_cast<size_t>(2));
    EXPECT_EQ(memNotifications[1].event, Memory::LifecycleEvent::CLI_TOOL_END);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(3));
    EXPECT_EQ(rssEvents[1].type, 0);
    EXPECT_EQ(rssEvents[1].processType, 1);
    EXPECT_EQ(rssEvents[2].type, 3);
    EXPECT_EQ(rssEvents[2].pid, TEST_PID_A);
    EXPECT_EQ(rssEvents[2].uid, TEST_UID_A);
    EXPECT_EQ(rssEvents[2].processType, 0);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_DowngradeAppliesCurrentLevelAcrossRecompute_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(4));
    EXPECT_EQ(rssEvents[2].type, 2);
    EXPECT_EQ(rssEvents[3].type, 2);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);

    sched.OnTaskLevelChanged(TEST_TASK_MEDIUM, TASK_PRIORITY_LOW);
    EXPECT_EQ(rssEvents.size(), static_cast<size_t>(4));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].suppressionReasons, 0);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].suppressionReasons, 0);

    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_HIGH);
    ASSERT_EQ(rssEvents.size(), static_cast<size_t>(6));
    EXPECT_EQ(rssEvents[4].type, 3);
    EXPECT_EQ(rssEvents[5].type, 3);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_OtherToolRemovalRecoversAfterDowngrade_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    const auto &rssEvents = ResSchedUtil::GetInstance().events;
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::INSIGHT, TEST_ID_3));
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_3);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(rssEvents.back().type, 2);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_ValidUidRecoveryAppliesCurrentInfo_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    sched.OnTaskLevelChanged(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);

    sched.OnAttributionUpdated(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1, -1));
    sched.OnAttributionUpdated(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].info.record.uid, TEST_UID_A);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].suppressionReasons, 0);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_SelfAttributionDoesNotStart_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto info = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_1);
    info.creatorPid = TEST_PID_A;
    sched.OnAttributionAdded(info);

    ASSERT_EQ(sched.pidEntries_.count(TEST_PID_A), 1);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].attributions.count(TEST_ID_1) == 1);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified.empty());
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_SelfAttributionDoesNotAffectOthers_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto selfVirtual = MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::VIRTUAL_SCREEN_ABILITY, TEST_ID_1);
    selfVirtual.creatorPid = TEST_PID_A;
    sched.OnAttributionAdded(selfVirtual);
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    ASSERT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified.count(TEST_ID_2), 1);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].effectiveLevel, TASK_PRIORITY_MEDIUM);

    auto selfInsight = MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::INSIGHT, TEST_ID_3);
    selfInsight.creatorPid = TEST_PID_A;
    sched.OnAttributionAdded(selfInsight);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].lastNotified.count(TEST_ID_1), 0);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_Concurrent10Tasks_0100, TestSize.Level3)
{
    auto &sched = ProcessSchedule::GetInstance();
    std::vector<std::thread> threads;
    for (int32_t i = 0; i < 10; i++) {
        threads.emplace_back([&sched, i]() {
            std::string taskId = "sched_concurrent_" + std::to_string(i);
            pid_t pid = TEST_PID_C + i;
            AttributionId attributionId = i + 1;
            sched.OnAttributionAdded(MakeInfo(taskId, TASK_PRIORITY_MEDIUM, pid,
                AttributionTool::ABILITY, attributionId));
            sched.OnAttributionRemoved(taskId, attributionId);
        });
    }
    for (auto &thread : threads) {
        thread.join();
    }
    {
        std::lock_guard<std::mutex> lock(sched.scheduleMutex_);
        EXPECT_TRUE(sched.taskToPids_.empty());
        EXPECT_TRUE(sched.pidEntries_.empty());
    }
}

HWTEST_F(ProcessScheduleTest, ProcessSchedule_DumpScheduleDeduplicatesAndSortsTasks_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_MEDIUM, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_HIGH, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_3));

    std::string dump = sched.DumpSchedule();
    std::string expected = "pid " + std::to_string(TEST_PID_A) + " -> tasks [" +
        TEST_TASK_HIGH + " " + TEST_TASK_MEDIUM + "] effectiveLevel [HIGH(300)]";
    EXPECT_NE(dump.find(expected), std::string::npos);
}

/**
 * @tc.name: ProcessSchedule_OtherToolRecoveryReattachesQos_0100
 * @tc.desc: CC-001: after an other-tool veto ends the control (and detaches the pid
 *           from its QoS session), removing the veto at the SAME merged level must
 *           re-attach the pid. The per-pid reconciliation owns membership, so the
 *           recovery is not skipped by an unchanged-level guard.
 */
HWTEST_F(ProcessScheduleTest, ProcessSchedule_OtherToolRecoveryReattachesQos_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto &client = ConcurrentTask::ConcurrentTaskClient::GetInstance();
    const auto &rssEvents = ResSchedUtil::GetInstance().events;

    // Start a CLI control at MEDIUM (priority 2).
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(1));
    EXPECT_EQ(client.addCalls[0], std::make_pair(2, TEST_PID_A));
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].qosPriority, 2);

    // An other-tool attribution vetoes the control: END detaches the pid.
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_LOW, TEST_PID_A,
        AttributionTool::INSIGHT, TEST_ID_2));
    EXPECT_FALSE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].qosPriority, 0);

    // Removing the veto recovers the CLI control at the SAME level: the pid must be
    // re-attached (this was skipped by the old unchanged-level early return).
    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_2);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].qosPriority, 2);
    ASSERT_EQ(client.addCalls.size(), static_cast<size_t>(2));
    EXPECT_EQ(client.addCalls[1], std::make_pair(2, TEST_PID_A));
    // RSS also sees the recovery event.
    EXPECT_EQ(rssEvents.back().type, 2);
}

/**
 * @tc.name: ProcessSchedule_PartialRemovalKeepsSurvivorQos_0100
 * @tc.desc: CC-002: two selected CLI attributions on one pid at the same merged level.
 *           Removing one must NOT detach the pid from the QoS session while the
 *           surviving attribution is still active.
 */
HWTEST_F(ProcessScheduleTest, ProcessSchedule_PartialRemovalKeepsSurvivorQos_0100, TestSize.Level1)
{
    auto &sched = ProcessSchedule::GetInstance();
    auto &client = ConcurrentTask::ConcurrentTaskClient::GetInstance();

    sched.OnAttributionAdded(MakeInfo(TEST_TASK_HIGH, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_1));
    sched.OnAttributionAdded(MakeInfo(TEST_TASK_LOW, TASK_PRIORITY_MEDIUM, TEST_PID_A,
        AttributionTool::CLI, TEST_ID_2));
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_1].started);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].qosPriority, 2);
    size_t removesBefore = client.removePids.size();
    size_t addsBefore = client.addCalls.size();

    // Remove one attribution at the SAME merged level: the survivor stays started and
    // the pid must remain attached (no spurious detach, no redundant re-attach).
    sched.OnAttributionRemoved(TEST_TASK_HIGH, TEST_ID_1);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].attributions.count(TEST_ID_1), 0);
    EXPECT_TRUE(sched.pidEntries_[TEST_PID_A].lastNotified[TEST_ID_2].started);
    EXPECT_EQ(sched.pidEntries_[TEST_PID_A].qosPriority, 2);
    EXPECT_EQ(client.removePids.size(), removesBefore);
    EXPECT_EQ(client.addCalls.size(), addsBefore);

    // Removing the last attribution finally detaches the pid.
    sched.OnAttributionRemoved(TEST_TASK_LOW, TEST_ID_2);
    EXPECT_EQ(sched.pidEntries_.count(TEST_PID_A), 0);
    EXPECT_EQ(client.removePids.size(), removesBefore + 1);
    EXPECT_EQ(client.removePids.back(), TEST_PID_A);
}
}  // namespace AppExecFwk
}  // namespace OHOS
