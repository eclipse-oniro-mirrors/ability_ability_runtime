/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include <unistd.h>
#include <atomic>
#include <string>
#include <vector>

#include "bundle_constants.h"
#include "hilog_tag_wrapper.h"
#include "ipc_skeleton.h"
#include "mock_app_mgr_service.h"
#include "mock_bundle_manager.h"
#include "quick_fix_error_utils.h"
#include "quick_fix_manager_service.h"
#include "quick_fix_manager_apply_task.h"
#include "quick_fix_result_info.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t TEST_BUNDLE_VERSION_CODE = 10;
constexpr int32_t TEST_PATCH_VERSION_CODE = 20;

template<typename F>
static void WaitUntilTaskCalled(const F &f, const std::shared_ptr<AppExecFwk::EventHandler> &handler,
    std::atomic<bool> &taskCalled)
{
    const uint32_t maxRetryCount = 1000;
    const uint32_t sleepTime = 1000;
    uint32_t count = 0;
    if (handler->PostTask(f)) {
        while (!taskCalled.load()) {
            ++count;
            if (count >= maxRetryCount) {
                break;
            }
            usleep(sleepTime);
        }
    }
}

static void WaitUntilTaskDone(const std::shared_ptr<AppExecFwk::EventHandler> &handler)
{
    std::atomic<bool> taskCalled(false);
    auto f = [&taskCalled]() { taskCalled.store(true); };
    WaitUntilTaskCalled(f, handler, taskCalled);
}
} // namespace

class QuickFixManagerApplyTaskMoreTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    std::shared_ptr<QuickFixManagerApplyTask> CreateTask(
        const wptr<QuickFixManagerService> &service = wptr<QuickFixManagerService>())
    {
        return std::make_shared<QuickFixManagerApplyTask>(bundleQfMgr_, appMgr_,
            quickFixMs_->eventHandler_, service);
    }

    sptr<QuickFixManagerService> quickFixMs_ = nullptr;
    sptr<AppExecFwk::QuickFixManagerHostImpl> bundleQfMgr_ = nullptr;
    sptr<AppExecFwk::MockAppMgrService> appMgr_ = nullptr;
};

void QuickFixManagerApplyTaskMoreTest::SetUpTestCase(void)
{}

void QuickFixManagerApplyTaskMoreTest::TearDownTestCase(void)
{}

void QuickFixManagerApplyTaskMoreTest::SetUp()
{
    quickFixMs_ = QuickFixManagerService::GetInstance();
    ASSERT_NE(quickFixMs_, nullptr);
    quickFixMs_->Stop();
    ASSERT_TRUE(quickFixMs_->Init());
    ASSERT_NE(quickFixMs_->eventHandler_, nullptr);

    bundleQfMgr_ = new (std::nothrow) AppExecFwk::QuickFixManagerHostImpl();
    ASSERT_NE(bundleQfMgr_, nullptr);
    appMgr_ = new (std::nothrow) AppExecFwk::MockAppMgrService();
    ASSERT_NE(appMgr_, nullptr);
}

void QuickFixManagerApplyTaskMoreTest::TearDown()
{
    if (quickFixMs_ != nullptr) {
        quickFixMs_->Stop();
    }
    QuickFixManagerService::ResetInstance();
}

/**
 * @tc.name: Run_ForwardsOptionsAndCallerUid_001
 * @tc.desc: Run forwards all options, the callback and the caller uid, and records caller user id.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, Run_ForwardsOptionsAndCallerUid_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    const std::vector<std::string> quickFixFiles = {"/data/quickfix/test.hqf"};
    const int32_t expectedCallerUid = IPCSkeleton::GetCallingUid();
    sptr<AppExecFwk::IQuickFixStatusCallback> capturedCallback = nullptr;
    applyTask->taskType_ = QuickFixManagerApplyTask::TaskType::QUICK_FIX_REVOKE;
    applyTask->callerUid_ = -1;
    applyTask->callerUserId_ = -1;
    EXPECT_CALL(*bundleQfMgr_, DeployQuickFix(quickFixFiles, _, true, "", true, true, expectedCallerUid))
        .WillOnce(DoAll(SaveArg<1>(&capturedCallback), Return(0)));

    applyTask->Run(quickFixFiles, true, true, true);
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_EQ(applyTask->GetTaskType(), QuickFixManagerApplyTask::TaskType::QUICK_FIX_APPLY);
    EXPECT_EQ(applyTask->callerUid_, expectedCallerUid);
    EXPECT_EQ(applyTask->callerUserId_, expectedCallerUid / AppExecFwk::Constants::BASE_USER_RANGE);
    EXPECT_TRUE(applyTask->isCheckDebugApp_);
    EXPECT_NE(capturedCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: Run_DeployFailure_RemovesRegisteredTask_002
 * @tc.desc: a failing DeployQuickFix call removes the task from the service task list.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, Run_DeployFailure_RemovesRegisteredTask_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*bundleQfMgr_, DeployQuickFix(_, _, false, "", false, false, _)).WillOnce(Return(1));

    applyTask->Run({}, false, false, false);
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandlePatchSwitched_RunningNotSoContained_LoadsPatch_003
 * @tc.desc: a running task without SO patch requests app manager to load the repair patch.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, HandlePatchSwitched_RunningNotSoContained_LoadsPatch_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isRunning_ = true;
    applyTask->isSoContained_ = false;
    sptr<AppExecFwk::IQuickFixCallback> notifyCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyLoadRepairPatch("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&notifyCallback), Return(0)));
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix(_, _)).Times(0);

    applyTask->HandlePatchSwitched();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(notifyCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandlePatchSwitched_NotRunning_DeletesPatch_004
 * @tc.desc: a non-running task deletes the patch instead of loading it.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, HandlePatchSwitched_NotRunning_DeletesPatch_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isRunning_ = false;
    sptr<AppExecFwk::IQuickFixStatusCallback> deleteCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&deleteCallback), Return(0)));
    EXPECT_CALL(*appMgr_, NotifyLoadRepairPatch(_, _)).Times(0);

    applyTask->HandlePatchSwitched();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(deleteCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandlePatchDeleted_HotReloadRunning_ReloadsPage_005
 * @tc.desc: a running hot reload patch requests app manager to reload the page.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, HandlePatchDeleted_HotReloadRunning_ReloadsPage_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isRunning_ = true;
    applyTask->isSoContained_ = false;
    applyTask->type_ = AppExecFwk::QuickFixType::HOT_RELOAD;
    sptr<AppExecFwk::IQuickFixCallback> reloadCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyHotReloadPage("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&reloadCallback), Return(0)));

    applyTask->HandlePatchDeleted();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(reloadCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandlePatchDeleted_PatchRunning_RemovesTask_006
 * @tc.desc: a running non-hot-reload patch removes the registered task from the service task list.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, HandlePatchDeleted_PatchRunning_RemovesTask_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isRunning_ = true;
    applyTask->isSoContained_ = false;
    applyTask->type_ = AppExecFwk::QuickFixType::PATCH;
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*appMgr_, NotifyHotReloadPage(_, _)).Times(0);

    applyTask->HandlePatchDeleted();

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandleRevokeQuickFixAppRunning_SoContained_RegistersObserver_007
 * @tc.desc: a running SO-contained revoke task registers an app state observer for the bundle.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest,
    HandleRevokeQuickFixAppRunning_SoContained_RegistersObserver_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isSoContained_ = true;
    sptr<AppExecFwk::IApplicationStateObserver> registeredObserver = nullptr;
    std::vector<std::string> registeredBundles;
    EXPECT_CALL(*appMgr_, RegisterApplicationStateObserver(_, _))
        .WillOnce(DoAll(SaveArg<0>(&registeredObserver), SaveArg<1>(&registeredBundles), Return(0)));

    applyTask->HandleRevokeQuickFixAppRunning();

    EXPECT_NE(applyTask->appStateCallback_, nullptr);
    EXPECT_NE(registeredObserver, nullptr);
    ASSERT_EQ(registeredBundles.size(), 1U);
    EXPECT_EQ(registeredBundles[0], "com.example.bundle");
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandleRevokeQuickFixAppRunning_NotSoContained_SwitchesOff_008
 * @tc.desc: a non-SO-contained revoke task requests bundle manager to switch the patch off.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest,
    HandleRevokeQuickFixAppRunning_NotSoContained_SwitchesOff_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isSoContained_ = false;
    sptr<AppExecFwk::IQuickFixStatusCallback> switchCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix("com.example.bundle", false, _))
        .WillOnce(DoAll(SaveArg<2>(&switchCallback), Return(0)));

    applyTask->HandleRevokeQuickFixAppRunning();

    EXPECT_NE(switchCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandleRevokeQuickFixAppStop_SwitchFailure_RemovesTask_009
 * @tc.desc: a failed switch-off returns false and removes the registered revoke task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, HandleRevokeQuickFixAppStop_SwitchFailure_RemovesTask_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix("com.example.bundle", false, _)).WillOnce(Return(1));

    EXPECT_FALSE(applyTask->HandleRevokeQuickFixAppStop());
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostRevokeQuickFixDeleteTask_DeleteFailure_RemovesTask_010
 * @tc.desc: a failed revoke delete removes the registered revoke task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostRevokeQuickFixDeleteTask_DeleteFailure_RemovesTask_010,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixStatusCallback> deleteCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&deleteCallback), Return(1)));

    applyTask->PostRevokeQuickFixDeleteTask();

    EXPECT_NE(deleteCallback, nullptr);
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostRevokeQuickFixNotifyUnloadPatchTask_Failure_RemovesTask_011
 * @tc.desc: a failed app-manager unload request removes the registered revoke task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest,
    PostRevokeQuickFixNotifyUnloadPatchTask_Failure_RemovesTask_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixCallback> unloadCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyUnLoadRepairPatch("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&unloadCallback), Return(1)));

    applyTask->PostRevokeQuickFixNotifyUnloadPatchTask();

    EXPECT_NE(unloadCallback, nullptr);
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostSwitchQuickFixTask_SwitchFailure_RemovesTask_012
 * @tc.desc: a failed enable-switch request removes the registered apply task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostSwitchQuickFixTask_SwitchFailure_RemovesTask_012, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixStatusCallback> switchCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix("com.example.bundle", true, _))
        .WillOnce(DoAll(SaveArg<2>(&switchCallback), Return(1)));

    applyTask->PostSwitchQuickFixTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(switchCallback, nullptr);
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostDeleteQuickFixTask_DeleteFailure_RemovesTask_013
 * @tc.desc: a failed delete request removes the registered apply task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostDeleteQuickFixTask_DeleteFailure_RemovesTask_013, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixStatusCallback> deleteCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&deleteCallback), Return(1)));

    applyTask->PostDeleteQuickFixTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(deleteCallback, nullptr);
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostNotifyLoadRepairPatchTask_AppMgrFailure_RemovesTask_014
 * @tc.desc: a failed app-manager load request removes the registered apply task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostNotifyLoadRepairPatchTask_AppMgrFailure_RemovesTask_014,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*appMgr_, NotifyLoadRepairPatch("com.example.bundle", _)).WillOnce(Return(1));

    applyTask->PostNotifyLoadRepairPatchTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostNotifyUnloadRepairPatchTask_AppMgrFailure_RemovesTask_015
 * @tc.desc: a failed app-manager unload request removes the registered apply task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostNotifyUnloadRepairPatchTask_AppMgrFailure_RemovesTask_015,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*appMgr_, NotifyUnLoadRepairPatch("com.example.bundle", _)).WillOnce(Return(1));

    applyTask->PostNotifyUnloadRepairPatchTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: PostNotifyHotReloadPageTask_AppMgrFailure_RemovesTask_016
 * @tc.desc: a failed app-manager reload request removes the registered apply task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, PostNotifyHotReloadPageTask_AppMgrFailure_RemovesTask_016,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*appMgr_, NotifyHotReloadPage("com.example.bundle", _)).WillOnce(Return(1));

    applyTask->PostNotifyHotReloadPageTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetRunningState_DelegatesToAppMgr_017
 * @tc.desc: GetRunningState returns the app manager running state for the task bundle.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, GetRunningState_DelegatesToAppMgr_017, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    EXPECT_CALL(*appMgr_, GetAppRunningStateByBundleName("com.example.bundle"))
        .WillOnce(Return(true))
        .WillOnce(Return(false));

    EXPECT_TRUE(applyTask->GetRunningState());
    EXPECT_FALSE(applyTask->GetRunningState());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RegAppStateObserver_Failure_KeepsCallbackNull_018
 * @tc.desc: a failed observer registration leaves no callback and removes the registered task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, RegAppStateObserver_Failure_KeepsCallbackNull_018, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    EXPECT_CALL(*appMgr_, RegisterApplicationStateObserver(_, _)).WillOnce(Return(1));

    applyTask->RegAppStateObserver();

    EXPECT_EQ(applyTask->appStateCallback_, nullptr);
    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: UnregAppStateObserver_Success_UnregistersCapturedObserver_019
 * @tc.desc: unregistering uses the observer created by a successful registration.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest,
    UnregAppStateObserver_Success_UnregistersCapturedObserver_019, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    sptr<AppExecFwk::IApplicationStateObserver> registeredObserver = nullptr;
    EXPECT_CALL(*appMgr_, RegisterApplicationStateObserver(_, _))
        .WillOnce(DoAll(SaveArg<0>(&registeredObserver), Return(0)));
    applyTask->RegAppStateObserver();
    ASSERT_NE(registeredObserver, nullptr);

    sptr<AppExecFwk::IApplicationStateObserver> unregisteredObserver = nullptr;
    EXPECT_CALL(*appMgr_, UnregisterApplicationStateObserver(_))
        .WillOnce(DoAll(SaveArg<0>(&unregisteredObserver), Return(0)));

    applyTask->UnregAppStateObserver();

    EXPECT_EQ(unregisteredObserver, registeredObserver);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: HandlePatchDeployed_RunningSoContained_RegistersObserver_020
 * @tc.desc: a running SO-contained task registers an app state observer instead of switching the patch.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest,
    HandlePatchDeployed_RunningSoContained_RegistersObserver_020, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    wptr<QuickFixManagerService> noService = nullptr;
    auto applyTask = CreateTask(noService);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->isSoContained_ = true;
    sptr<AppExecFwk::IApplicationStateObserver> registeredObserver = nullptr;
    std::vector<std::string> registeredBundles;
    EXPECT_CALL(*appMgr_, GetAppRunningStateByBundleName("com.example.bundle")).WillOnce(Return(true));
    EXPECT_CALL(*appMgr_, RegisterApplicationStateObserver(_, _))
        .WillOnce(DoAll(SaveArg<0>(&registeredObserver), SaveArg<1>(&registeredBundles), Return(0)));
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix(_, _, _)).Times(0);

    applyTask->HandlePatchDeployed();

    EXPECT_NE(applyTask->appStateCallback_, nullptr);
    EXPECT_NE(registeredObserver, nullptr);
    ASSERT_EQ(registeredBundles.size(), 1U);
    EXPECT_EQ(registeredBundles[0], "com.example.bundle");
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnPatchDeployed_Success_FlowsToSwitch_021
 * @tc.desc: a successful deploy callback parses the result and posts the enable-switch task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnPatchDeployed_Success_FlowsToSwitch_021, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    sptr<AppExecFwk::IQuickFixStatusCallback> statusCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeployQuickFix(_, _, false, "", false, false, _))
        .WillOnce(DoAll(SaveArg<1>(&statusCallback), Return(0)));
    applyTask->Run({});
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(statusCallback, nullptr);

    auto result = std::make_shared<AppExecFwk::DeployQuickFixResult>();
    result->resultCode = 0;
    result->bundleName = "com.example.bundle";
    result->bundleVersionCode = TEST_BUNDLE_VERSION_CODE;
    result->patchVersionCode = TEST_PATCH_VERSION_CODE;
    result->isSoContained = false;
    result->type = AppExecFwk::QuickFixType::PATCH;
    result->moduleNames = {"entry"};
    EXPECT_CALL(*appMgr_, GetAppRunningStateByBundleName("com.example.bundle")).WillOnce(Return(false));
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix("com.example.bundle", true, _)).WillOnce(Return(0));

    statusCallback->OnPatchDeployed(result);
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_EQ(applyTask->GetBundleName(), "com.example.bundle");
    EXPECT_EQ(applyTask->GetBundleNameSnapshot(), "com.example.bundle");
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnPatchDeployed_NullResult_RemovesRegisteredTask_022
 * @tc.desc: a null deploy callback result removes the registered task without switching the patch.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnPatchDeployed_NullResult_RemovesRegisteredTask_022,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixStatusCallback> statusCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeployQuickFix(_, _, false, "", false, false, _))
        .WillOnce(DoAll(SaveArg<1>(&statusCallback), Return(0)));
    applyTask->Run({});
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(statusCallback, nullptr);
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix(_, _, _)).Times(0);

    statusCallback->OnPatchDeployed(nullptr);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnPatchSwitched_Failure_RemovesRegisteredTask_023
 * @tc.desc: a non-zero switch callback result removes the registered task without deleting the patch.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnPatchSwitched_Failure_RemovesRegisteredTask_023, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixStatusCallback> statusCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, SwitchQuickFix("com.example.bundle", true, _))
        .WillOnce(DoAll(SaveArg<2>(&statusCallback), Return(0)));
    applyTask->PostSwitchQuickFixTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(statusCallback, nullptr);
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix(_, _)).Times(0);

    auto result = std::make_shared<AppExecFwk::SwitchQuickFixResult>();
    result->resultCode = 1;
    result->bundleName = "com.example.bundle";
    statusCallback->OnPatchSwitched(result);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnLoadPatchDone_Success_FlowsToDelete_024
 * @tc.desc: a successful load-patch callback posts the delete task for the same bundle.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnLoadPatchDone_Success_FlowsToDelete_024, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask();
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    sptr<AppExecFwk::IQuickFixCallback> notifyCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyLoadRepairPatch("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&notifyCallback), Return(0)));
    sptr<AppExecFwk::IQuickFixStatusCallback> deleteCallback = nullptr;
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&deleteCallback), Return(0)));
    applyTask->PostNotifyLoadRepairPatchTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(notifyCallback, nullptr);

    notifyCallback->OnLoadPatchDone(0, 0);
    WaitUntilTaskDone(quickFixMs_->eventHandler_);

    EXPECT_NE(deleteCallback, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnLoadPatchDone_Failure_RemovesRegisteredTask_025
 * @tc.desc: a failed load-patch callback removes the registered task without deleting the patch.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnLoadPatchDone_Failure_RemovesRegisteredTask_025,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixCallback> notifyCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyLoadRepairPatch("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&notifyCallback), Return(0)));
    applyTask->PostNotifyLoadRepairPatchTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(notifyCallback, nullptr);
    EXPECT_CALL(*bundleQfMgr_, DeleteQuickFix(_, _)).Times(0);

    notifyCallback->OnLoadPatchDone(1, 0);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnReloadPageDone_RemovesRegisteredTask_026
 * @tc.desc: a reload-page callback completion removes the registered task from the service.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerApplyTaskMoreTest, OnReloadPageDone_RemovesRegisteredTask_026,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto applyTask = CreateTask(quickFixMs_);
    ASSERT_NE(applyTask, nullptr);
    applyTask->bundleName_ = "com.example.bundle";
    applyTask->SetBundleNameSnapshot("com.example.bundle");
    ASSERT_TRUE(quickFixMs_->AddApplyTask(applyTask));
    sptr<AppExecFwk::IQuickFixCallback> notifyCallback = nullptr;
    EXPECT_CALL(*appMgr_, NotifyHotReloadPage("com.example.bundle", _))
        .WillOnce(DoAll(SaveArg<1>(&notifyCallback), Return(0)));
    applyTask->PostNotifyHotReloadPageTask();
    WaitUntilTaskDone(quickFixMs_->eventHandler_);
    ASSERT_NE(notifyCallback, nullptr);

    notifyCallback->OnReloadPageDone(0, 0);

    EXPECT_TRUE(quickFixMs_->applyTasks_.empty());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}
} // namespace AAFwk
} // namespace OHOS
