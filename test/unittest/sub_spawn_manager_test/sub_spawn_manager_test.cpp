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
#include <vector>
#include <string>

#include "child_process_info.h"
#include "sub_spawn_manager.h"
#include "sub_spawn_record.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

// Test hook implemented in appspawn_stub.cpp: flips the stubbed
// IsSupportSubSpawn result for eligibility cases.
void SetSubSpawnSupported(bool supported);

class SubSpawnManagerTest : public ::testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() {}
    void TearDown()
    {
        SetSubSpawnSupported(true);
    }
};

/**
 * @tc.name: EnsureSubSpawnReady_001
 * @tc.desc: EnsureSubSpawnReady returns false when child process type is not native args
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_001, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20001, "com.test.type", CHILD_PROCESS_TYPE_JS, soList, "libs/arm64", "lib:path", true, startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
    EXPECT_TRUE(startMsg.bundleName.empty());
}

/**
 * @tc.name: EnsureSubSpawnReady_002
 * @tc.desc: EnsureSubSpawnReady returns false when not isolated mode
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_002, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20002, "com.test.isolation", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", "lib:path", false,
        startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
}

/**
 * @tc.name: EnsureSubSpawnReady_003
 * @tc.desc: EnsureSubSpawnReady returns false when preloadSoList is empty
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_003, TestSize.Level1)
{
    std::vector<std::string> emptyList;
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20003, "com.test.solist", CHILD_PROCESS_TYPE_NATIVE_ARGS, emptyList, "libs/arm64", "lib:path", true,
        startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
}

/**
 * @tc.name: EnsureSubSpawnReady_004
 * @tc.desc: EnsureSubSpawnReady returns false when nativeLibraryPath is empty
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_004, TestSize.Level1)
{
    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20004, "com.test.libpath", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "", "lib:path", true, startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
}

/**
 * @tc.name: EnsureSubSpawnReady_005
 * @tc.desc: EnsureSubSpawnReady returns false when the device does not support subspawn
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_005, TestSize.Level1)
{
    SetSubSpawnSupported(false);
    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20005, "com.test.unsupported", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", "lib:path", true,
        startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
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
 * @tc.name: OnAppProcessDied_001
 * @tc.desc: Test OnAppProcessDied with unknown uid does not crash
 */
HWTEST_F(SubSpawnManagerTest, OnAppProcessDied_001, TestSize.Level1)
{
    SubSpawnManager::GetInstance().OnAppProcessDied(99999);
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
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(10000, startMsg);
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

// ======================== EnsureSubSpawnReady ready-gate tests ========================

/**
 * @tc.name: EnsureSubSpawnReady_006
 * @tc.desc: Eligible app with a ready subspawn record uses subspawn and gets startMsg filled
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_006, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20010, "com.test.ready");
    ASSERT_NE(record, nullptr);
    InsertRecord(20010, record);

    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_TRUE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20010, "com.test.ready", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", "lib:path", true,
        startMsg));
    EXPECT_EQ(startMsg.preloadSoList, soList);
    EXPECT_EQ(startMsg.appLibPath, "lib:path");
    EXPECT_EQ(startMsg.bundleName, "com.test.ready");
    CleanupMaps();
}

/**
 * @tc.name: EnsureSubSpawnReady_007
 * @tc.desc: Eligible app without any record falls back and triggers async create with filled startMsg
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_007, TestSize.Level1)
{
    CleanupMaps();
    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20011, "com.test.create", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", "lib:path", true,
        startMsg));
    EXPECT_EQ(startMsg.preloadSoList, soList);
    EXPECT_EQ(startMsg.appLibPath, "lib:path");
    EXPECT_EQ(startMsg.bundleName, "com.test.create");
    CleanupMaps();
}

/**
 * @tc.name: EnsureSubSpawnReady_008
 * @tc.desc: Eligible app whose subspawn is still creating keeps a single record and falls back
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_008, TestSize.Level1)
{
    CleanupMaps();
    auto record = SubSpawnRecord::CreateSubSpawnRecord(20012, "com.test.creating");
    ASSERT_NE(record, nullptr);
    record->SetState(SubSpawnState::CREATING);
    InsertRecord(20012, record);

    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20012, "com.test.creating", CHILD_PROCESS_TYPE_NATIVE_ARGS, soList, "libs/arm64", "lib:path", true,
        startMsg));
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.size(), 1U);
    CleanupMaps();
}

/**
 * @tc.name: EnsureSubSpawnReady_009
 * @tc.desc: Ineligible app with a ready subspawn record does not use subspawn
 */
HWTEST_F(SubSpawnManagerTest, EnsureSubSpawnReady_009, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20013, "com.test.ineligible");
    ASSERT_NE(record, nullptr);
    InsertRecord(20013, record);

    std::vector<std::string> soList = {"libentry.so"};
    AppSpawnStartMsg startMsg;
    EXPECT_FALSE(SubSpawnManager::GetInstance().EnsureSubSpawnReady(
        20013, "com.test.ineligible", CHILD_PROCESS_TYPE_JS, soList, "libs/arm64", "lib:path", true, startMsg));
    EXPECT_TRUE(startMsg.preloadSoList.empty());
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
    pid_t result = SubSpawnManager::GetInstance().DoCreateSubSpawn(20014, startMsg);
    EXPECT_EQ(result, -1);
    // A failed create must not leave any record behind.
    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.count(20014), 0u);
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
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20005, startMsg);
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
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20009, startMsg);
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
    pid_t result = SubSpawnManager::GetInstance().StartChildViaSubSpawn(20007, startMsg);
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

// ======================== OnAppProcessDied found-path ========================

/**
 * @tc.name: OnAppProcessDied_003
 * @tc.desc: READY record with valid pid -> record erased from both maps, killReason=app died
 */
HWTEST_F(SubSpawnManagerTest, OnAppProcessDied_003, TestSize.Level1)
{
    CleanupMaps();
    auto record = MakeReadyRecord(20013, "com.test.appdied");
    ASSERT_NE(record, nullptr);
    InsertRecord(20013, record);

    SubSpawnManager::GetInstance().OnAppProcessDied(20013);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20013),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
    EXPECT_EQ(SubSpawnManager::GetInstance().pidToRecordMap_.find(5000),
        SubSpawnManager::GetInstance().pidToRecordMap_.end());
    EXPECT_EQ(record->GetKillReason(), "app died");
    CleanupMaps();
}

/**
 * @tc.name: OnAppProcessDied_004
 * @tc.desc: Record with subSpawnPid=0 (CREATING) -> no kill attempt, record erased
 */
HWTEST_F(SubSpawnManagerTest, OnAppProcessDied_004, TestSize.Level1)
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

    SubSpawnManager::GetInstance().OnAppProcessDied(20014);

    EXPECT_EQ(SubSpawnManager::GetInstance().subSpawnMap_.find(20014),
        SubSpawnManager::GetInstance().subSpawnMap_.end());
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

/**
 * @tc.name: BuildSubSpawnChildMsg_001
 * @tc.desc: Fork msg carries the isolated uid as appUid, clears spawner-owned paths, passes the rest through
 */
HWTEST_F(SubSpawnManagerTest, BuildSubSpawnChildMsg_001, TestSize.Level1)
{
    AppSpawnStartMsg startMsg = {};
    startMsg.uid = 99001;
    startMsg.gid = 99001;
    startMsg.appUid = 20010034;
    startMsg.procName = "com.test.app:isolated_child";
    startMsg.bundleName = "com.test.app";
    startMsg.preloadSoList = {"libentry.so"};
    startMsg.appLibPath = "/data/app/el1/bundle/libs/arm64";
    startMsg.fds = {{"code", 1}};

    AppSpawnStartMsg childMsg = SubSpawnManager::BuildSubSpawnChildMsg(startMsg);
    // The fork message reports the isolated uid as the ownership uid.
    EXPECT_EQ(childMsg.appUid, startMsg.uid);
    EXPECT_EQ(childMsg.uid, startMsg.uid);
    EXPECT_EQ(childMsg.gid, startMsg.gid);
    // The spawner owns the preload list and so search path, not the child.
    EXPECT_TRUE(childMsg.preloadSoList.empty());
    EXPECT_TRUE(childMsg.appLibPath.empty());
    // Everything else is passed through untouched.
    EXPECT_EQ(childMsg.procName, "com.test.app:isolated_child");
    EXPECT_EQ(childMsg.bundleName, "com.test.app");
    EXPECT_EQ(childMsg.fds.size(), static_cast<size_t>(1));
    // The caller's message must stay intact: the builder only touches its own copy.
    EXPECT_EQ(startMsg.appUid, 20010034);
    EXPECT_EQ(startMsg.preloadSoList.size(), static_cast<size_t>(1));
    EXPECT_EQ(startMsg.appLibPath, "/data/app/el1/bundle/libs/arm64");
}
