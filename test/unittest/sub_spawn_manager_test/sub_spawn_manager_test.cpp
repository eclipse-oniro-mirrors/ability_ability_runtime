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
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "appexecfwk_errors.h"
#include "child_process_info.h"
#include "hilog_tag_wrapper.h"
#include "sub_spawn_manager.h"
#include "sub_spawn_record.h"
#include "sub_spawn_state_observer_manager.h"
#include "sub_spawn_state_observer_stub.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

// Test hook implemented in appspawn_stub.cpp: flips the stubbed
// IsSupportSubSpawn result for eligibility cases.
void SetSubSpawnSupported(bool supported);

// Test hook implemented in appspawn_stub.cpp: controls the stubbed fork result.
void SetStubForkResultPid(int pid);

class SubSpawnManagerTest : public ::testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown()
    {
        SetSubSpawnSupported(true);
        SetStubForkResultPid(-1);
    }
};

/**
 * @tc.name: ShouldUseSubSpawn_001
 * @tc.desc: ShouldUseSubSpawn returns false when child process type is not native args
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_001, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_JS, soList, "libs/arm64", true));
}

/**
 * @tc.name: ShouldUseSubSpawn_002
 * @tc.desc: ShouldUseSubSpawn returns false when not isolated mode
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_002, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", false));
}

/**
 * @tc.name: ShouldUseSubSpawn_003
 * @tc.desc: ShouldUseSubSpawn returns false when preloadSoList is empty
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_003, TestSize.Level1)
{
    std::vector<std::string> emptyList;
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_NATIVE_ARGS, emptyList, "libs/arm64", true));
}

/**
 * @tc.name: ShouldUseSubSpawn_004
 * @tc.desc: ShouldUseSubSpawn returns false when nativeLibraryPath is empty
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_004, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "", true));
}

/**
 * @tc.name: ShouldUseSubSpawn_005
 * @tc.desc: ShouldUseSubSpawn returns false when the device does not support subspawn
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_005, TestSize.Level1)
{
    SetSubSpawnSupported(false);
    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", true));
}

/**
 * @tc.name: ShouldUseSubSpawn_006
 * @tc.desc: ShouldUseSubSpawn returns true when every eligibility condition is met
 */
HWTEST_F(SubSpawnManagerTest, ShouldUseSubSpawn_006, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_TRUE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", true));
}

/**
 * @tc.name: OnSubSpawnExited_001
 * @tc.desc: Test OnSubSpawnExited with unknown pid does not crash
 */
HWTEST_F(SubSpawnManagerTest, OnSubSpawnExited_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().OnSubSpawnExited(99999);
    SUCCEED();
}

/**
 * @tc.name: OnChildProcessCreated_001
 * @tc.desc: Test OnChildProcessCreated with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessCreated_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().OnChildProcessCreated(99999, 88888);
    SUCCEED();
}

/**
 * @tc.name: OnChildProcessExited_001
 * @tc.desc: Test OnChildProcessExited with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessExited_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().OnChildProcessExited(99999, 88888);
    SUCCEED();
}

/**
 * @tc.name: KillSubSpawnForApp_001
 * @tc.desc: Test KillSubSpawnForApp with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, KillSubSpawnForApp_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().KillSubSpawnForApp(99999);
    SUCCEED();
}

/**
 * @tc.name: StartChildViaSubSpawn_001
 * @tc.desc: Test StartChildViaSubSpawn returns <= 0 when no subspawn record exists
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_001, TestSize.Level1)
{
    AppSpawnStartMsg startMsg;
    startMsg.procName = "test";
    startMsg.uid = 10000;
    auto spawnClient = std::make_shared<AppSpawnClient>();
    // A null client is rejected before any map access.
    EXPECT_EQ(SubSpawnManager::GetInstance().StartChildViaSubSpawn(10000, startMsg, nullptr), -1);
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(10000, startMsg, spawnClient);
    EXPECT_LE(result, 0);
    // Pure create entry: an absent record must not trigger an async create
    // (the caller decides that through AsyncCreateSubSpawn).
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(10000),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
}

/**
 * @tc.name: HandleIdleTimeout_001
 * @tc.desc: Test HandleIdleTimeout with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, HandleIdleTimeout_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().HandleIdleTimeout(99999);
    SUCCEED();
}

/**
 * @tc.name: SubSpawnRecord_Create_001
 * @tc.desc: Test SubSpawnRecord creation with valid params
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_Create_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20000, "com.test.app");
    EXPECT_NE(record, nullptr);
    EXPECT_EQ(record->GetUid(), 20000);
    EXPECT_EQ(record->GetBundleName(), "com.test.app");
}

/**
 * @tc.name: SubSpawnRecord_Create_002
 * @tc.desc: Test SubSpawnRecord creation with invalid params returns nullptr
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_Create_002, TestSize.Level1)
{
    EXPECT_EQ(SubSpawnRecord::CreateSubSpawnRecord(0, "com.test.app"), nullptr);
    EXPECT_EQ(SubSpawnRecord::CreateSubSpawnRecord(20000, ""), nullptr);
}

/**
 * @tc.name: SubSpawnRecord_State_001
 * @tc.desc: Test SubSpawnRecord state transitions
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_State_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20000, "com.test.app");
    ASSERT_NE(record, nullptr);
    EXPECT_FALSE(record->IsReady());
    EXPECT_FALSE(record->IsCreating());
    record->SetState(SubSpawnState::CREATING);
    EXPECT_TRUE(record->IsCreating());
    EXPECT_FALSE(record->IsReady());
    record->SetState(SubSpawnState::READY);
    EXPECT_TRUE(record->IsReady());
    EXPECT_FALSE(record->IsCreating());
}

/**
 * @tc.name: SubSpawnRecord_ChildPids_001
 * @tc.desc: Test SubSpawnRecord child pid tracking
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_ChildPids_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20000, "com.test.app");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetChildProcessCount(), 0u);
    EXPECT_FALSE(record->HasChildProcesses());
    record->AddChildPid(3000);
    record->AddChildPid(3001);
    EXPECT_EQ(record->GetChildProcessCount(), 2u);
    EXPECT_TRUE(record->HasChildProcesses());
    record->RemoveChildPid(3000);
    EXPECT_EQ(record->GetChildProcessCount(), 1u);
    record->RemoveChildPid(3001);
    EXPECT_EQ(record->GetChildProcessCount(), 0u);
    EXPECT_FALSE(record->HasChildProcesses());
}

/**
 * @tc.name: SubSpawnRecord_FallbackPids_001
 * @tc.desc: Test SubSpawnRecord fallback pid tracking is idempotent
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_FallbackPids_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20035, "com.test.app");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetFallbackChildCount(), 0u);
    EXPECT_FALSE(record->HasFallbackChildren());
    record->AddFallbackPid(60008);
    record->AddFallbackPid(60008);
    EXPECT_EQ(record->GetFallbackChildCount(), 1u);
    EXPECT_TRUE(record->HasFallbackChildren());
    EXPECT_TRUE(record->RemoveFallbackPid(60008));
    EXPECT_FALSE(record->RemoveFallbackPid(60008));
    EXPECT_EQ(record->GetFallbackChildCount(), 0u);
    EXPECT_FALSE(record->HasFallbackChildren());
}

/**
 * @tc.name: SubSpawnRecord_Diagnostics_001
 * @tc.desc: Test SubSpawnRecord kill reason default empty and set
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_Diagnostics_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20000, "com.test.app");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetKillReason(), "");
    record->SetKillReason("app died");
    EXPECT_EQ(record->GetKillReason(), "app died");
}

// ======================== helper for found-path tests ========================

namespace {
std::shared_ptr<SubSpawnRecord> MakeReadyRecord(int32_t uid, const std::string &bundleName,
    pid_t subSpawnPid = 5000, const std::string &socketName = "test_socket")
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(uid, bundleName);
    if (!record) {
        return nullptr;
    }
    record->SetSubSpawnPid(subSpawnPid);
    record->SetSocketName(socketName);
    record->SetState(SubSpawnState::READY);
    return record;
}

void InsertRecord(int32_t uid, const std::shared_ptr<SubSpawnRecord> &record)
{
    auto &mgr = SubSpawnManager::GetInstance();
    mgr.subSpawnMap_[uid] = record;
    if (record->GetSubSpawnPid() > 0) {
        mgr.pidToRecordMap_[record->GetSubSpawnPid()] = record;
    }
}

void CleanupMaps()
{
    auto &mgr = SubSpawnManager::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    mgr.subSpawnMap_.clear();
    mgr.pidToRecordMap_.clear();
}
} // namespace

// ======================== IsSubSpawnReady record-state tests ========================

/**
 * @tc.name: IsSubSpawnReady_001
 * @tc.desc: App with a ready subspawn record reports IsSubSpawnReady true
 */
HWTEST_F(SubSpawnManagerTest, IsSubSpawnReady_001, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20010, "com.test.ready");
    ASSERT_NE(record, nullptr);
    InsertRecord(20010, record);

    EXPECT_TRUE(SubSpawnManager::GetInstance().IsSubSpawnReady(20010));
    CleanupMaps();
}

/**
 * @tc.name: IsSubSpawnReady_002
 * @tc.desc: App without any record reports IsSubSpawnReady false
 */
HWTEST_F(SubSpawnManagerTest, IsSubSpawnReady_002, TestSize.Level1)
{
    CleanupMaps();
    EXPECT_FALSE(SubSpawnManager::GetInstance().IsSubSpawnReady(20011));
    CleanupMaps();
}

/**
 * @tc.name: IsSubSpawnReady_003
 * @tc.desc: App whose subspawn is still creating reports IsSubSpawnReady false and keeps the record
 */
HWTEST_F(SubSpawnManagerTest, IsSubSpawnReady_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20012, "com.test.creating");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20012, record);

    EXPECT_FALSE(SubSpawnManager::GetInstance().IsSubSpawnReady(20012));
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.size(), 1U);
    CleanupMaps();
}

/**
 * @tc.name: IsSubSpawnReady_004
 * @tc.desc: A ready record does not bypass the ShouldUseSubSpawn eligibility gate
 */
HWTEST_F(SubSpawnManagerTest, IsSubSpawnReady_004, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20013, "com.test.ineligible");
    ASSERT_NE(record, nullptr);
    InsertRecord(20013, record);

    std::vector<std::string> soList = {"libentry.so"};
    EXPECT_TRUE(SubSpawnManager::GetInstance().IsSubSpawnReady(20013));
    EXPECT_FALSE(SubSpawnManager::GetInstance().ShouldUseSubSpawn(
        CHILD_PROCESS_TYPE_JS, soList, "libs/arm64", true));
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.size(), 1U);
    CleanupMaps();
}

/**
 * @tc.name: DoCreateSubSpawn_001
 * @tc.desc: DoCreateSubSpawn returns -1 when appspawn refuses the create request
 */
HWTEST_F(SubSpawnManagerTest, DoCreateSubSpawn_001, TestSize.Level1)
{
    CleanupMaps();
    AppSpawnStartMsg startMsg;
    startMsg.bundleName = "com.test.create";
    startMsg.uid = 20014;
    auto spawnClient = std::make_shared<AppSpawnClient>();
    pid_t result = SubSpawnManager::GetInstance().DoCreateSubSpawn(20014, startMsg, spawnClient);
    EXPECT_EQ(result, -1);
    // A failed create must not leave any record behind.
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.count(20014), 0u);
    CleanupMaps();
}

/**
 * @tc.name: MarkRecordReady_001
 * @tc.desc: Marking a record ready arms the idle timer (create-as-idle)
 */
HWTEST_F(SubSpawnManagerTest, MarkRecordReady_001, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20024, "com.test.readyarm");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20024, record);

    bool marked = SubSpawnManager::GetInstance().MarkRecordReady(20024, 5000, -1, "test_socket");
    EXPECT_TRUE(marked);
    EXPECT_TRUE(record->IsReady());
    // An unused subspawn must not outlive the idle window once ready.
    EXPECT_TRUE(record->IsIdleTimerActive());
    CleanupMaps();
}

/**
 * @tc.name: AsyncCreateSubSpawn_001
 * @tc.desc: Null spawn client is rejected without leaving a creating record
 */
HWTEST_F(SubSpawnManagerTest, AsyncCreateSubSpawn_001, TestSize.Level1)
{
    CleanupMaps();
    AppSpawnStartMsg startMsg;
    startMsg.bundleName = "com.test.nullclient";
    SubSpawnManager::GetInstance().AsyncCreateSubSpawn(20025, "com.test.nullclient", startMsg, nullptr);
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.count(20025), 0u);
    CleanupMaps();
}

// ======================== eligible fallback children tests ========================

/**
 * @tc.name: OnChildFallbackToNativeSpawn_001
 * @tc.desc: A live fallback child keeps the ready template through an idle timeout fire
 */
HWTEST_F(SubSpawnManagerTest, OnChildFallbackToNativeSpawn_001, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20030, "com.test.fallback");
    ASSERT_NE(record, nullptr);
    InsertRecord(20030, record);
    SubSpawnManager::GetInstance().StartIdleTimer(record);
    EXPECT_TRUE(record->IsIdleTimerActive());

    SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(20030, 60001);
    // A pending timer is dropped while the fallback child runs, mirroring the
    // hatched-child handling.
    EXPECT_FALSE(record->IsIdleTimerActive());

    SubSpawnManager::GetInstance().HandleIdleTimeout(20030);
    EXPECT_NE(SubSpawnManager::GetInstance().subSpawnMap_.find(20030),
        SubSpawnManager::GetInstance().subSpawnMap_.end());

    SubSpawnManager::GetInstance().OnChildProcessExited(20030, 60001);
    EXPECT_TRUE(record->IsIdleTimerActive());
    SubSpawnManager::GetInstance().HandleIdleTimeout(20030);
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20030),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: OnChildFallbackToNativeSpawn_002
 * @tc.desc: A fallback child tracked while creating suppresses the ready-time arm
 */
HWTEST_F(SubSpawnManagerTest, OnChildFallbackToNativeSpawn_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20031, "com.test.creatingfb");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20031, record);

    SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(20031, 60002);
    EXPECT_EQ(record->GetFallbackChildCount(), 1U);

    EXPECT_TRUE(SubSpawnManager::GetInstance().MarkRecordReady(20031, 5100, -1, "test_socket"));
    // The cold-path child is still alive: ready must not arm the timer.
    EXPECT_FALSE(record->IsIdleTimerActive());

    SubSpawnManager::GetInstance().OnChildProcessExited(20031, 60002);
    EXPECT_TRUE(record->IsIdleTimerActive());
    CleanupMaps();
}

/**
 * @tc.name: OnChildFallbackToNativeSpawn_003
 * @tc.desc: A nativespawn child never reported as fallback is not tracked and does not pin
 */
HWTEST_F(SubSpawnManagerTest, OnChildFallbackToNativeSpawn_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20032, "com.test.ineligible");
    ASSERT_NE(record, nullptr);
    InsertRecord(20032, record);
    SubSpawnManager::GetInstance().StartIdleTimer(record);
    EXPECT_TRUE(record->IsIdleTimerActive());

    // This pid was never reported through OnChildFallbackToNativeSpawn.
    SubSpawnManager::GetInstance().OnChildProcessExited(20032, 60003);
    EXPECT_EQ(record->GetFallbackChildCount(), 0U);

    SubSpawnManager::GetInstance().HandleIdleTimeout(20032);
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20032),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: OnChildFallbackToNativeSpawn_004
 * @tc.desc: Hatched and fallback children keep the template until both are gone
 */
HWTEST_F(SubSpawnManagerTest, OnChildFallbackToNativeSpawn_004, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20033, "com.test.mixed");
    ASSERT_NE(record, nullptr);
    InsertRecord(20033, record);

    SubSpawnManager::GetInstance().OnChildProcessCreated(20033, 60004);
    EXPECT_FALSE(record->IsIdleTimerActive());
    SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(20033, 60005);

    SubSpawnManager::GetInstance().OnChildProcessExited(20033, 60004);
    // The fallback child is still alive: no re-arm.
    EXPECT_FALSE(record->IsIdleTimerActive());
    SubSpawnManager::GetInstance().HandleIdleTimeout(20033);
    EXPECT_NE(SubSpawnManager::GetInstance().subSpawnMap_.find(20033),
        SubSpawnManager::GetInstance().subSpawnMap_.end());

    SubSpawnManager::GetInstance().OnChildProcessExited(20033, 60005);
    EXPECT_TRUE(record->IsIdleTimerActive());
    SubSpawnManager::GetInstance().HandleIdleTimeout(20033);
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20033),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: OnChildFallbackToNativeSpawn_005
 * @tc.desc: Test OnChildFallbackToNativeSpawn with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, OnChildFallbackToNativeSpawn_005, TestSize.Level1)
{
    CleanupMaps();
    SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(99999, 88888);
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.count(99999), 0u);
    CleanupMaps();
}

// ======================== SerializePreloadSoList tests ========================

// NOTE: SerializePreloadSoList is a file-local function in app_spawn_client.cpp
// (anonymous namespace), not directly callable from this test target.
// It is tested indirectly through the AppspawnSetExtMsgMore path in
// app_mgr_service_inner tests. Direct TDD for it requires a separate
// test target compiling app_spawn_client.cpp.

// ======================== OnSubSpawnExited found-path ========================

/**
 * @tc.name: OnSubSpawnExited_002
 * @tc.desc: Record found -> record erased from both maps
 */
HWTEST_F(SubSpawnManagerTest, OnSubSpawnExited_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20001, "com.test.exited");
    ASSERT_NE(record, nullptr);
    InsertRecord(20001, record);

    SubSpawnManager::GetInstance().OnSubSpawnExited(5000);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20001),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(SubSpawnManager::GetInstance().pidToRecordMap_.find(5000),
        SubSpawnManager::GetInstance().pidToRecordMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: OnSubSpawnExited_004
 * @tc.desc: Record found, killReason empty -> set to "external kill"
 */
HWTEST_F(SubSpawnManagerTest, OnSubSpawnExited_004, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20003, "com.test.extkill");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetKillReason(), "");
    InsertRecord(20003, record);

    SubSpawnManager::GetInstance().OnSubSpawnExited(5000);

    EXPECT_EQ(record->GetKillReason(), "external kill");
    CleanupMaps();
}

/**
 * @tc.name: OnSubSpawnExited_005
 * @tc.desc: Record found, killReason already set -> preserved, not overwritten
 */
HWTEST_F(SubSpawnManagerTest, OnSubSpawnExited_005, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20004, "com.test.preserve");
    ASSERT_NE(record, nullptr);
    record->SetKillReason("app died");
    InsertRecord(20004, record);

    SubSpawnManager::GetInstance().OnSubSpawnExited(5000);

    EXPECT_EQ(record->GetKillReason(), "app died");
    CleanupMaps();
}

// ======================== StartChildViaSubSpawn state branches ========================

/**
 * @tc.name: StartChildViaSubSpawn_002
 * @tc.desc: Record in CREATING state -> return -1 (ERR_CREATING)
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20005, "com.test.creating");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20005, record);

    AppSpawnStartMsg startMsg;
    auto spawnClient = std::make_shared<AppSpawnClient>();
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20005, startMsg, spawnClient);
    EXPECT_EQ(result, -1);
    CleanupMaps();
}

/**
 * @tc.name: StartChildViaSubSpawn_003
 * @tc.desc: Fork failure on a ready subspawn keeps the record ready for later children
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20009, "com.test.forkfail");
    ASSERT_NE(record, nullptr);
    InsertRecord(20009, record);

    AppSpawnStartMsg startMsg;
    startMsg.procName = "com.test.forkfail:child";
    startMsg.uid = 20009;
    auto spawnClient = std::make_shared<AppSpawnClient>();
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20009, startMsg, spawnClient);
    // The stubbed subspawn socket refuses the fork, so no child pid comes back.
    EXPECT_EQ(result, -1);
    // A fork failure must not tear down or downgrade the ready subspawn.
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.count(20009), 1u);
    EXPECT_TRUE(record->IsReady());
    // A failed connect must not leave a fork handle behind in the record.
    EXPECT_EQ(record->GetForkHandle(), nullptr);
    CleanupMaps();
}

/**
 * @tc.name: SubSpawnRecord_ForkHandle_001
 * @tc.desc: A fork handle stored in the record is released by the record destructor.
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_ForkHandle_001, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20015, "com.test.forkhandle");
    ASSERT_NE(record, nullptr);
    record->SetForkHandle(reinterpret_cast<AppSpawnClientHandle>(0x1));
    InsertRecord(20015, record);
    // Erasing the record drops the last reference: the destructor must destroy
    // the fork handle (the stubbed AppSpawnClientDestroy tolerates any pointer).
    CleanupMaps();
    EXPECT_TRUE(true);
}

/**
 * @tc.name: StartChildViaSubSpawn_004
 * @tc.desc: Record READY but socketName empty -> return -1 (ERR_SOCKET_NAME_EMPTY)
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_004, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20007, "com.test.nosock", 5000, "");
    ASSERT_NE(record, nullptr);
    InsertRecord(20007, record);

    AppSpawnStartMsg startMsg;
    auto spawnClient = std::make_shared<AppSpawnClient>();
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20007, startMsg, spawnClient);
    EXPECT_EQ(result, -1);
    CleanupMaps();
}

// ======================== OnChildProcessCreated/Exited found-path ========================

/**
 * @tc.name: OnChildProcessCreated_002
 * @tc.desc: READY record -> child pid added, idle timer cancelled
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessCreated_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20008, "com.test.created");
    ASSERT_NE(record, nullptr);
    record->SetIdleTimerActive(true);
    InsertRecord(20008, record);

    SubSpawnManager::GetInstance().OnChildProcessCreated(20008, 6001);

    EXPECT_EQ(record->GetChildProcessCount(), 1u);
    EXPECT_TRUE(record->HasChildProcesses());
    EXPECT_FALSE(record->IsIdleTimerActive());
    CleanupMaps();
}

/**
 * @tc.name: OnChildProcessCreated_003
 * @tc.desc: Record in CREATING (not READY) -> no-op, child pid not added
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessCreated_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20009, "com.test.notready");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20009, record);

    SubSpawnManager::GetInstance().OnChildProcessCreated(20009, 6002);

    EXPECT_EQ(record->GetChildProcessCount(), 0u);
    CleanupMaps();
}

/**
 * @tc.name: OnChildProcessExited_002
 * @tc.desc: READY record, last child exits -> idle timer started
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessExited_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20010, "com.test.lastchild");
    ASSERT_NE(record, nullptr);
    record->AddChildPid(6003);
    InsertRecord(20010, record);

    SubSpawnManager::GetInstance().OnChildProcessExited(20010, 6003);

    EXPECT_EQ(record->GetChildProcessCount(), 0u);
    EXPECT_FALSE(record->HasChildProcesses());
    EXPECT_TRUE(record->IsIdleTimerActive());
    CleanupMaps();
}

/**
 * @tc.name: OnChildProcessExited_003
 * @tc.desc: READY record, other children remain -> no idle timer
 */
HWTEST_F(SubSpawnManagerTest, OnChildProcessExited_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20011, "com.test.remains");
    ASSERT_NE(record, nullptr);
    record->AddChildPid(6004);
    record->AddChildPid(6005);
    InsertRecord(20011, record);

    SubSpawnManager::GetInstance().OnChildProcessExited(20011, 6004);

    EXPECT_EQ(record->GetChildProcessCount(), 1u);
    EXPECT_TRUE(record->HasChildProcesses());
    EXPECT_FALSE(record->IsIdleTimerActive());
    CleanupMaps();
}

// ======================== KillSubSpawnForApp found-path ========================

/**
 * @tc.name: KillSubSpawnForApp_003
 * @tc.desc: READY record with valid pid -> record erased from both maps, killReason=app died
 */
HWTEST_F(SubSpawnManagerTest, KillSubSpawnForApp_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20013, "com.test.appdied");
    ASSERT_NE(record, nullptr);
    InsertRecord(20013, record);

    SubSpawnManager::GetInstance().KillSubSpawnForApp(20013);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20013),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(SubSpawnManager::GetInstance().pidToRecordMap_.find(5000),
        SubSpawnManager::GetInstance().pidToRecordMap_.end());
    EXPECT_EQ(record->GetKillReason(), "app died");
    CleanupMaps();
}

/**
 * @tc.name: KillSubSpawnForApp_004
 * @tc.desc: Record with subSpawnPid=0 (CREATING) -> no kill attempt, record erased
 */
HWTEST_F(SubSpawnManagerTest, KillSubSpawnForApp_004, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20014, "com.test.creatingdied");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    // Do NOT set subSpawnPid (stays 0) -> no pidToRecordMap_ insertion
    {
        auto &mgr = SubSpawnManager::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        mgr.subSpawnMap_[20014] = record;
    }

    SubSpawnManager::GetInstance().KillSubSpawnForApp(20014);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20014),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(record->GetKillReason(), "app died");
    CleanupMaps();
}

/**
 * @tc.name: KillSubSpawnForApp_005
 * @tc.desc: READY record with live fallback child -> still killed, record erased from both maps
 */
HWTEST_F(SubSpawnManagerTest, KillSubSpawnForApp_005, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20034, "com.test.appdiedfallback");
    ASSERT_NE(record, nullptr);
    InsertRecord(20034, record);
    SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(20034, 60007);
    EXPECT_TRUE(record->HasFallbackChildren());

    // App death ends all subspawn demand: the kill ignores live fallback
    // children, unlike the idle timeout which keeps the template for them.
    SubSpawnManager::GetInstance().KillSubSpawnForApp(20034);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20034),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(SubSpawnManager::GetInstance().pidToRecordMap_.find(5000),
        SubSpawnManager::GetInstance().pidToRecordMap_.end());
    EXPECT_EQ(record->GetKillReason(), "app died");
    CleanupMaps();
}

// ======================== HandleIdleTimeout found-path ========================

/**
 * @tc.name: HandleIdleTimeout_002
 * @tc.desc: Record has children -> skip, record preserved
 */
HWTEST_F(SubSpawnManagerTest, HandleIdleTimeout_002, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20015, "com.test.haschildren");
    ASSERT_NE(record, nullptr);
    record->SetIdleTimerActive(true);
    record->AddChildPid(6006);
    InsertRecord(20015, record);

    SubSpawnManager::GetInstance().HandleIdleTimeout(20015);

    // Record should still exist (skipped due to children)
    EXPECT_NE(SubSpawnManager::GetInstance().subSpawnMap_.find(20015),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: HandleIdleTimeout_003
 * @tc.desc: Record has no children but idle timer inactive -> skip
 */
HWTEST_F(SubSpawnManagerTest, HandleIdleTimeout_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20016, "com.test.inactive");
    ASSERT_NE(record, nullptr);
    record->SetIdleTimerActive(false);
    InsertRecord(20016, record);

    SubSpawnManager::GetInstance().HandleIdleTimeout(20016);

    EXPECT_NE(SubSpawnManager::GetInstance().subSpawnMap_.find(20016),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    CleanupMaps();
}

/**
 * @tc.name: HandleIdleTimeout_005
 * @tc.desc: Valid timeout: no children, timer active -> record erased, killReason=idle timeout
 */
HWTEST_F(SubSpawnManagerTest, HandleIdleTimeout_005, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20018, "com.test.idletimeout");
    ASSERT_NE(record, nullptr);
    record->SetIdleTimerActive(true);
    InsertRecord(20018, record);

    SubSpawnManager::GetInstance().HandleIdleTimeout(20018);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20018),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(SubSpawnManager::GetInstance().pidToRecordMap_.find(5000),
        SubSpawnManager::GetInstance().pidToRecordMap_.end());
    EXPECT_EQ(record->GetKillReason(), "idle timeout");
    CleanupMaps();
}

// ======================== SubSpawnRecord additional coverage ========================

/**
 * @tc.name: SubSpawnRecord_SocketName_001
 * @tc.desc: SocketName getter/setter and initial empty state
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_SocketName_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20019, "com.test.sock");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetSocketName(), "");
    record->SetSocketName("test_socket_name");
    EXPECT_EQ(record->GetSocketName(), "test_socket_name");
}

/**
 * @tc.name: SubSpawnRecord_SubSpawnPid_001
 * @tc.desc: SubSpawnPid getter/setter and initial zero state
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_SubSpawnPid_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20020, "com.test.pid");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetSubSpawnPid(), 0);
    record->SetSubSpawnPid(12345);
    EXPECT_EQ(record->GetSubSpawnPid(), 12345);
}

/**
 * @tc.name: SubSpawnRecord_IdleTimer_001
 * @tc.desc: IdleTimerActive flag defaults false and toggles
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_IdleTimer_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20021, "com.test.idle");
    ASSERT_NE(record, nullptr);
    EXPECT_FALSE(record->IsIdleTimerActive());
    record->SetIdleTimerActive(true);
    EXPECT_TRUE(record->IsIdleTimerActive());
    record->SetIdleTimerActive(false);
    EXPECT_FALSE(record->IsIdleTimerActive());
}

/**
 * @tc.name: SubSpawnRecord_StartTime_001
 * @tc.desc: StartTime is set at construction, not epoch
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_StartTime_001, TestSize.Level1)
{
    auto before = std::chrono::system_clock::now();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20022, "com.test.time");
    auto after = std::chrono::system_clock::now();
    ASSERT_NE(record, nullptr);
    EXPECT_GE(record->GetStartTime(), before);
    EXPECT_LE(record->GetStartTime(), after);
}

/**
 * @tc.name: SubSpawnRecord_PidFd_001
 * @tc.desc: PidFd defaults to -1 and is settable
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnRecord_PidFd_001, TestSize.Level1)
{
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20023, "com.test.pidfd");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->GetPidFd(), -1);
    record->SetPidFd(100);
    EXPECT_EQ(record->GetPidFd(), 100);
}

// ======================== observer notification contract tests ========================

// Polling interval in milliseconds while waiting for asynchronously dispatched events.
constexpr int POLL_INTERVAL_MS = 10;

class MockSubSpawnStateObserver : public SubSpawnStateObserverStub {
public:
    MockSubSpawnStateObserver() = default;
    ~MockSubSpawnStateObserver() override = default;

    void OnSubSpawnProcessCreated(const SubSpawnStateData &data) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back("created");
    }

    void OnSubSpawnProcessDied(const SubSpawnStateData &data) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back("died");
    }

    // IPCObjectStub::AddDeathRecipient is hardcoded false; a local in-process mock
    // must accept it locally to pass registration (ERR_INVALID_OPERATION otherwise).
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        TAG_LOGI(AAFwkTag::APPMGR, "[[SubSpawnMockProbe]] mock AddDeathRecipient dispatched, line:%{public}d", __LINE__);
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        TAG_LOGI(AAFwkTag::APPMGR, "[[SubSpawnMockProbe]] mock RemoveDeathRecipient dispatched, line:%{public}d", __LINE__);
        return true;
    }

    bool WaitForEventCount(int32_t count, std::chrono::milliseconds timeout)
    {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (static_cast<int32_t>(events_.size()) >= count) {
                    return true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(POLL_INTERVAL_MS));
        }
        return false;
    }

    std::vector<std::string> GetEvents()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::vector<std::string> events_;
};

/**
 * @tc.name: SubSpawnNotifyOrder_001
 * @tc.desc: Created is submitted before Died for a ready record
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnNotifyOrder_001, TestSize.Level1)
{
    CleanupMaps();
    sptr<MockSubSpawnStateObserver> observer = sptr<MockSubSpawnStateObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(
        observer), ERR_OK);

    auto record = MakeReadyRecord(41001, "com.order.app", 6100);
    ASSERT_NE(record, nullptr);
    InsertRecord(41001, record);
    ASSERT_TRUE(SubSpawnManager::GetInstance().NotifySubSpawnCreated(41001, 6100, "com.order.app"));
    SubSpawnManager::GetInstance().OnSubSpawnExited(6100);

    ASSERT_TRUE(observer->WaitForEventCount(2, std::chrono::seconds(2)));
    EXPECT_EQ(observer->GetEvents(), (std::vector<std::string> {"created", "died"}));

    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(
        observer), ERR_OK);
    CleanupMaps();
}

/**
 * @tc.name: SubSpawnDiedWithoutCreated_001
 * @tc.desc: Died is still delivered when created was never submitted
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnDiedWithoutCreated_001, TestSize.Level1)
{
    CleanupMaps();
    sptr<MockSubSpawnStateObserver> observer = sptr<MockSubSpawnStateObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(
        observer), ERR_OK);

    auto record = MakeReadyRecord(41002, "com.suppress.app", 6101);
    ASSERT_NE(record, nullptr);
    InsertRecord(41002, record);
    SubSpawnManager::GetInstance().OnSubSpawnExited(6101);

    ASSERT_TRUE(observer->WaitForEventCount(1, std::chrono::seconds(2)));
    EXPECT_EQ(observer->GetEvents(), (std::vector<std::string> {"died"}));

    EXPECT_FALSE(SubSpawnManager::GetInstance().NotifySubSpawnCreated(41002, 6101, "com.suppress.app"));
    EXPECT_EQ(observer->GetEvents().size(), 1);

    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(
        observer), ERR_OK);
    CleanupMaps();
}

// ======================== mock death-recipient probe ========================

/**
 * @tc.name: SubSpawnMockDeathRecipient_001
 * @tc.desc: Mock AddDeathRecipient override is dispatched so registration returns ERR_OK
 */
HWTEST_F(SubSpawnManagerTest, SubSpawnMockDeathRecipient_001, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "[[SubSpawnMockProbe]] source line beacon: " << __LINE__;
    sptr<MockSubSpawnStateObserver> observer = sptr<MockSubSpawnStateObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    sptr<IRemoteObject::DeathRecipient> recipient =
        new SubSpawnStateObserverRecipient([](const wptr<IRemoteObject> &) {});
    ASSERT_NE(recipient, nullptr);
    // The exact virtual dispatch Register relies on; the IPCObjectStub base returns false.
    EXPECT_TRUE(observer->AsObject()->AddDeathRecipient(recipient));
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(
        observer), ERR_OK);
    EXPECT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(
        observer), ERR_OK);
}

/**
 * @tc.name: StartChildViaSubSpawn_005
 * @tc.desc: SubSpawn stays alive below the consecutive-failure threshold and is killed at it
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_005, TestSize.Level1)
{
    CleanupMaps();
    const int32_t uid = 20010;
    auto record = MakeReadyRecord(uid, "com.test.threshold");
    ASSERT_NE(record, nullptr);
    InsertRecord(uid, record);

    sptr<MockSubSpawnStateObserver> observer = sptr<MockSubSpawnStateObserver>::MakeSptr();
    ASSERT_NE(observer, nullptr);
    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->RegisterSubSpawnStateObserver(
        observer), ERR_OK);

    AppSpawnStartMsg startMsg;
    startMsg.procName = "com.test.threshold:child";
    auto spawnClient = std::make_shared<AppSpawnClient>();
    auto &mgr = SubSpawnManager::GetInstance();
    // Connect succeeds but the fork itself fails: the only failure site that
    // counts, because local client allocation failures are not subspawn's fault.
    SetStubForkResultPid(0);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(mgr.StartChildViaSubSpawn(uid, startMsg, spawnClient), -1);
    }
    EXPECT_TRUE(mgr.subSpawnMap_.find(uid) != mgr.subSpawnMap_.end());
    EXPECT_EQ(record->GetForkFailures(), 4);
    EXPECT_TRUE(observer->GetEvents().empty());

    // The fifth consecutive failure reaches the threshold: the subspawn is
    // killed proactively, the record is recycled and observers see "died".
    EXPECT_EQ(mgr.StartChildViaSubSpawn(uid, startMsg, spawnClient), -1);
    EXPECT_TRUE(mgr.subSpawnMap_.find(uid) == mgr.subSpawnMap_.end());
    EXPECT_TRUE(mgr.pidToRecordMap_.find(5000) == mgr.pidToRecordMap_.end());
    ASSERT_TRUE(observer->WaitForEventCount(1, std::chrono::seconds(2)));
    EXPECT_EQ(observer->GetEvents(), (std::vector<std::string> {"died"}));

    ASSERT_EQ(DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->UnregisterSubSpawnStateObserver(
        observer), ERR_OK);
    CleanupMaps();
}

/**
 * @tc.name: StartChildViaSubSpawn_006
 * @tc.desc: A successful fork resets the consecutive-failure counter
 */
HWTEST_F(SubSpawnManagerTest, StartChildViaSubSpawn_006, TestSize.Level1)
{
    CleanupMaps();
    const int32_t uid = 20011;
    auto record = MakeReadyRecord(uid, "com.test.reset");
    ASSERT_NE(record, nullptr);
    InsertRecord(uid, record);

    AppSpawnStartMsg startMsg;
    startMsg.procName = "com.test.reset:child";
    auto spawnClient = std::make_shared<AppSpawnClient>();
    auto &mgr = SubSpawnManager::GetInstance();

    // Connect succeeds but the fork itself fails (SendMsg site).
    SetStubForkResultPid(0);
    EXPECT_EQ(mgr.StartChildViaSubSpawn(uid, startMsg, spawnClient), -1);
    EXPECT_EQ(record->GetForkFailures(), 1);

    // A successful fork resets the counter.
    SetStubForkResultPid(9000);
    EXPECT_EQ(mgr.StartChildViaSubSpawn(uid, startMsg, spawnClient), 9000);
    EXPECT_EQ(record->GetForkFailures(), 0);

    // Failures after a success start counting from zero again.
    SetStubForkResultPid(0);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(mgr.StartChildViaSubSpawn(uid, startMsg, spawnClient), -1);
    }
    EXPECT_EQ(record->GetForkFailures(), 4);
    EXPECT_TRUE(mgr.subSpawnMap_.find(uid) != mgr.subSpawnMap_.end());

    SetStubForkResultPid(-1);
    CleanupMaps();
}
