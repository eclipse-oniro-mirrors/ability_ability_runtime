/*
 * Copyright (c) 2022-2023 Huawei Device Co., Ltd.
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
#include <thread>

#include "bundle_mgr_interface.h"
#include "bundle_mgr_helper.h"
#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "mock_bundle_installer_service.h"
#include "mock_bundle_manager.h"
#include "mock_bundle_manager_service.h"
#include "mock_quick_fix_util.h"
#include "mock_system_ability_manager.h"
#include "permission_verification.h"
#include "quick_fix_error_utils.h"
#include "iservice_registry.h"
#include "quick_fix_manager_service.h"
#include "system_ability_definition.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
sptr<MockBundleInstallerService> mockBundleInstaller = new (std::nothrow) MockBundleInstallerService();
sptr<AppExecFwk::BundleMgrService> mockBundleMgr = new (std::nothrow) AppExecFwk::BundleMgrService();
class QuickFixManagerServiceTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    sptr<QuickFixManagerService> quickFixMs_ = nullptr;
    std::shared_ptr<QuickFixUtil> quickFixUtil_ = nullptr;
    sptr<ISystemAbilityManager> iSystemAbilityMgr_ = nullptr;
    sptr<AppExecFwk::MockSystemAbilityManager> mockSystemAbility_ = nullptr;
};

void QuickFixManagerServiceTest::SetUpTestCase(void)
{}

void QuickFixManagerServiceTest::TearDownTestCase(void)
{}

void QuickFixManagerServiceTest::SetUp()
{
    quickFixMs_ = QuickFixManagerService::GetInstance();
    ASSERT_NE(quickFixMs_, nullptr);

    auto ret = quickFixMs_->Init();
    ASSERT_TRUE(ret);
    ASSERT_NE(quickFixMs_->eventRunner_, nullptr);
    ASSERT_NE(quickFixMs_->eventHandler_, nullptr);

    quickFixUtil_ = std::make_shared<QuickFixUtil>();
    ASSERT_NE(quickFixUtil_, nullptr);

    mockSystemAbility_ = new (std::nothrow) AppExecFwk::MockSystemAbilityManager();
    iSystemAbilityMgr_ = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSystemAbility_;
}

void QuickFixManagerServiceTest::TearDown()
{
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = iSystemAbilityMgr_;
}

/**
 * @tc.name: ApplyQuickFix_0100
 * @tc.desc: ApplyQuickFix
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, ApplyQuickFix_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);

    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        } else {
            return saMgr->GetSystemAbility(systemAbilityId);
        }
    };
    EXPECT_CALL(*mockSystemAbility_, GetSystemAbility(testing::_))
        .WillOnce(testing::Invoke(mockGetSystemAbility))
        .WillRepeatedly(testing::Invoke(mockGetSystemAbility));

    std::vector<std::string> quickFixFiles;
    auto ret = quickFixMs_->ApplyQuickFix(quickFixFiles);
    EXPECT_EQ(ret, QUICK_FIX_OK);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetApplyedQuickFixInfo_0100
 * @tc.desc: ApplyQuickFix
 * @tc.type: FUNC
 * @tc.require: issueI5ODCD
 */
HWTEST_F(QuickFixManagerServiceTest, GetApplyedQuickFixInfo_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);

    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        } else {
            return saMgr->GetSystemAbility(systemAbilityId);
        }
    };
    EXPECT_CALL(*mockSystemAbility_, GetSystemAbility(testing::_))
        .Times(AnyNumber())
        .WillOnce(testing::Invoke(mockGetSystemAbility))
        .WillRepeatedly(testing::Invoke(mockGetSystemAbility));
    std::string bundleName = "com.ohos.quickfix";
    ApplicationQuickFixInfo quickFixInfo;
    auto ret = quickFixMs_->GetApplyedQuickFixInfo(bundleName, quickFixInfo);
    EXPECT_NE(ret, QUICK_FIX_OK);
    EXPECT_EQ(quickFixInfo.bundleName, "");
    EXPECT_EQ(quickFixInfo.bundleVersionCode, static_cast<uint32_t>(0));
    EXPECT_EQ(quickFixInfo.bundleVersionName, "");

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: ApplyAndRemoveTask_0100
 * @tc.desc: AddApplyTask and RemoveApplyTask
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, ApplyAndRemoveTask_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    quickFixMs_->RemoveApplyTask(nullptr);
    quickFixMs_->AddApplyTask(nullptr);

    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    quickFixMs_->RemoveApplyTask(applyTask);
    quickFixMs_->AddApplyTask(applyTask);
    quickFixMs_->AddApplyTask(applyTask);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RevokeQuickFix_0100
 * @tc.desc: RevokeQuickFix
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, RevokeQuickFix_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);

    std::string bundleName = "com.ohos.quickfix";
    auto ret = quickFixMs_->RevokeQuickFix(bundleName);
    EXPECT_NE(ret, QUICK_FIX_OK);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RevokeQuickFix_0200
 * @tc.desc: RevokeQuickFix
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, RevokeQuickFix_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);

    std::string bundleName = "com.ohos.quickfix";
    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    applyTask->InitRevokeTask(bundleName, true);

    auto ret = quickFixMs_->RevokeQuickFix(bundleName);
    EXPECT_NE(ret, QUICK_FIX_DEPLOYING_TASK);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RevokeQuickFix_0300
 * @tc.desc: RevokeQuickFix
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, RevokeQuickFix_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);

    std::string bundleName = "test.bundle.name";
    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    applyTask->InitRevokeTask(bundleName, true);

    auto ret = quickFixMs_->RevokeQuickFix(bundleName);
    EXPECT_EQ(ret, QUICK_FIX_GET_BUNDLE_INFO_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetQuickFixInfo_0100
 * @tc.desc: RevokeQuickFix GetQuickFixInfo
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, GetQuickFixInfo_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "GetQuickFixInfo_0100 start.");

    std::string bundleName = "com.ohos.quickfix";
    auto patchExists = false;
    auto isSoContained = false;
    auto ret = quickFixMs_->GetQuickFixInfo(bundleName, patchExists, isSoContained);
    EXPECT_NE(ret, QUICK_FIX_OK);
    EXPECT_NE(patchExists, true);
    EXPECT_NE(isSoContained, true);

    TAG_LOGI(AAFwkTag::TEST, "GetQuickFixInfo_0100 end.");
}

/**
 * @tc.name: GetApplyedQuickFixInfo_0200
 * @tc.desc: get Apply Quick Fix info.
 * @tc.type: FUNC
 * @tc.require: issueI5ODCD
 */
HWTEST_F(QuickFixManagerServiceTest, GetApplyedQuickFixInfo_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        } else {
            return saMgr->GetSystemAbility(systemAbilityId);
        }
    };
    std::string bundleName = "";
    ApplicationQuickFixInfo quickFixInfo;
    auto ret = quickFixMs_->GetApplyedQuickFixInfo(bundleName, quickFixInfo);
    EXPECT_EQ(ret, QUICK_FIX_OK);
    EXPECT_EQ(quickFixInfo.bundleName, "");
    EXPECT_EQ(quickFixInfo.bundleVersionCode, static_cast<uint32_t>(0));
    EXPECT_EQ(quickFixInfo.bundleVersionName, "");
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: ApplyAndRemoveTask_0200
 * @tc.desc: AddApplyTask and RemoveApplyTask
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, ApplyAndRemoveTask_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    quickFixMs_->RemoveApplyTask(nullptr);
    quickFixMs_->AddApplyTask(nullptr);
    sptr<AppExecFwk::IQuickFixManager> bundleQfMgr = nullptr;
    sptr<AppExecFwk::IAppMgr> appMgr = nullptr;
    std::shared_ptr<AppExecFwk::EventHandler> handler = nullptr;
    wptr<QuickFixManagerService> service = nullptr;
    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(bundleQfMgr, appMgr, handler, service);
    EXPECT_NE(applyTask, nullptr);
    quickFixMs_->RemoveApplyTask(applyTask);
    quickFixMs_->AddApplyTask(applyTask);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: CheckTaskRunningState_0100
 * @tc.desc: check task running state
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, CheckTaskRunningState_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    std::string bundleName = "testbundlename";
    bool result = quickFixMs_->CheckTaskRunningState(bundleName);
    EXPECT_EQ(result, false);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: CheckTaskRunningState_0200
 * @tc.desc: check task running state
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, CheckTaskRunningState_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    quickFixMs_->AddApplyTask(applyTask);
    std::string bundleName = "testbundlename";
    bool result = quickFixMs_->CheckTaskRunningState(bundleName);
    EXPECT_EQ(result, false);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: CheckTaskRunningState_0300
 * @tc.desc: check task running state
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, CheckTaskRunningState_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    auto applyTask = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    quickFixMs_->AddApplyTask(applyTask);
    std::string bundleName = "";
    bool result = quickFixMs_->CheckTaskRunningState(bundleName);
    EXPECT_EQ(result, true);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetApplyedQuickFixInfoForApply_0100
 * @tc.desc: isCheckDebugApp=false uses ANY_USERID, debug check skipped.
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, GetApplyedQuickFixInfoForApply_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        }
        return saMgr->GetSystemAbility(systemAbilityId);
    };
    ON_CALL(*mockSystemAbility_, GetSystemAbility(testing::_))
        .WillByDefault(testing::Invoke(mockGetSystemAbility));

    std::string bundleName = "";
    ApplicationQuickFixInfo quickFixInfo;
    auto ret = quickFixMs_->GetApplyedQuickFixInfoForApply(bundleName, quickFixInfo, 100, false);
    EXPECT_EQ(ret, QUICK_FIX_OK);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetApplyedQuickFixInfoForApply_0200
 * @tc.desc: isCheckDebugApp=true runs debug provision type check.
 * @tc.type: FUNC
 */
HWTEST_F(QuickFixManagerServiceTest, GetApplyedQuickFixInfoForApply_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        }
        return saMgr->GetSystemAbility(systemAbilityId);
    };
    ON_CALL(*mockSystemAbility_, GetSystemAbility(testing::_))
        .WillByDefault(testing::Invoke(mockGetSystemAbility));

    std::string bundleName = "";
    ApplicationQuickFixInfo quickFixInfo;
    auto ret = quickFixMs_->GetApplyedQuickFixInfoForApply(bundleName, quickFixInfo, 100, true);
    EXPECT_EQ(ret, QUICK_FIX_VERIFY_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: AddApplyTask_0100
 * @tc.desc: AddApplyTask rejects a second task with the same bundleName (atomic check-and-add).
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, AddApplyTask_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    auto taskA = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    taskA->InitRevokeTask("dupBundle", true);
    auto taskB = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    taskB->InitRevokeTask("dupBundle", true);
    auto taskC = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    taskC->InitRevokeTask("otherBundle", true);

    EXPECT_TRUE(quickFixMs_->AddApplyTask(taskA));
    EXPECT_FALSE(quickFixMs_->AddApplyTask(taskB));
    EXPECT_TRUE(quickFixMs_->AddApplyTask(taskC));
    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("dupBundle"));
    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("otherBundle"));
    quickFixMs_->RemoveApplyTask(taskA);
    EXPECT_FALSE(quickFixMs_->CheckTaskRunningState("dupBundle"));
    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("otherBundle"));
    quickFixMs_->RemoveApplyTask(taskC);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: AddApplyTask_0200
 * @tc.desc: AddApplyTask always accepts tasks with empty bundleName (apply tasks before deploy result).
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, AddApplyTask_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    auto taskA = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    auto taskB = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);

    EXPECT_TRUE(quickFixMs_->AddApplyTask(taskA));
    EXPECT_TRUE(quickFixMs_->AddApplyTask(taskB));
    quickFixMs_->RemoveApplyTask(taskA);
    quickFixMs_->RemoveApplyTask(taskB);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: AddApplyTask_0300
 * @tc.desc: AddApplyTask with nullptr returns false without crash.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, AddApplyTask_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    EXPECT_FALSE(quickFixMs_->AddApplyTask(nullptr));
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: AddApplyTask_0400
 * @tc.desc: concurrent AddApplyTask for the same bundleName, only one task is accepted.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, AddApplyTask_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_NE(quickFixMs_, nullptr);
    constexpr int32_t threadNum = 8;
    std::atomic<int> successCount = 0;
    std::vector<std::shared_ptr<QuickFixManagerApplyTask>> tasks;
    std::mutex tasksMutex;
    std::vector<std::thread> threads;
    for (int32_t i = 0; i < threadNum; i++) {
        threads.emplace_back([this, &successCount, &tasks, &tasksMutex]() {
            auto task = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
            task->InitRevokeTask("raceBundle", true);
            {
                std::lock_guard<std::mutex> lock(tasksMutex);
                tasks.emplace_back(task);
            }
            if (quickFixMs_->AddApplyTask(task)) {
                successCount++;
            }
        });
    }
    for (auto &thread : threads) {
        thread.join();
    }

    EXPECT_EQ(successCount.load(), 1);
    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("raceBundle"));
    for (auto &task : tasks) {
        quickFixMs_->RemoveApplyTask(task);
    }
    EXPECT_FALSE(quickFixMs_->CheckTaskRunningState("raceBundle"));
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RemoveApplyTask_NoOp_001
 * @tc.desc: removing nullptr or an unregistered task keeps registered tasks untouched.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, RemoveApplyTask_NoOp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto registered = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    registered->InitRevokeTask("keepBundle", true);
    ASSERT_TRUE(quickFixMs_->AddApplyTask(registered));
    auto unregistered = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    unregistered->InitRevokeTask("unregisteredBundle", true);
    const size_t taskCount = quickFixMs_->applyTasks_.size();

    quickFixMs_->RemoveApplyTask(nullptr);
    quickFixMs_->RemoveApplyTask(unregistered);

    EXPECT_EQ(quickFixMs_->applyTasks_.size(), taskCount);
    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("keepBundle"));
    quickFixMs_->RemoveApplyTask(registered);
    EXPECT_FALSE(quickFixMs_->CheckTaskRunningState("keepBundle"));
    EXPECT_EQ(quickFixMs_->applyTasks_.size(), taskCount - 1);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: RemoveApplyTask_Targeted_002
 * @tc.desc: removing one task does not affect another registered task with a different bundle.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, RemoveApplyTask_Targeted_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto taskA = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    taskA->InitRevokeTask("bundleA", true);
    auto taskB = std::make_shared<QuickFixManagerApplyTask>(nullptr, nullptr, nullptr, nullptr);
    taskB->InitRevokeTask("bundleB", true);
    ASSERT_TRUE(quickFixMs_->AddApplyTask(taskA));
    ASSERT_TRUE(quickFixMs_->AddApplyTask(taskB));

    quickFixMs_->RemoveApplyTask(taskB);

    EXPECT_TRUE(quickFixMs_->CheckTaskRunningState("bundleA"));
    EXPECT_FALSE(quickFixMs_->CheckTaskRunningState("bundleB"));
    quickFixMs_->RemoveApplyTask(taskA);
    EXPECT_FALSE(quickFixMs_->CheckTaskRunningState("bundleA"));
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetQuickFixInfo_ValidAndInvalidBundle_003
 * @tc.desc: GetQuickFixInfo reports bundle query success and failure with matching output flags.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, GetQuickFixInfo_ValidAndInvalidBundle_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    ON_CALL(*mockSystemAbility_, GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID))
        .WillByDefault(Return(mockBundleMgr->AsObject()));
    bool patchExists = false;
    bool isSoContained = false;
    auto ret = quickFixMs_->GetQuickFixInfo("valid.bundle", patchExists, isSoContained);
    EXPECT_EQ(ret, QUICK_FIX_OK);
    EXPECT_FALSE(patchExists);
    EXPECT_FALSE(isSoContained);

    patchExists = true;
    isSoContained = true;
    ret = quickFixMs_->GetQuickFixInfo("com.ohos.quickfix", patchExists, isSoContained);
    EXPECT_EQ(ret, QUICK_FIX_GET_BUNDLE_INFO_FAILED);
    EXPECT_TRUE(patchExists);
    EXPECT_TRUE(isSoContained);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: ApplyQuickFix_NonEmptyFiles_004
 * @tc.desc: ApplyQuickFix accepts a non-empty hqf file list and registers one task.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixManagerServiceTest, ApplyQuickFix_NonEmptyFiles_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    QuickFixUtil::setAppManagerProxyNull_ = false;
    QuickFixUtil::setBundleMgrProxyNull_ = false;
    auto mockGetSystemAbility = [bms = mockBundleMgr, saMgr = iSystemAbilityMgr_](int32_t systemAbilityId) {
        if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
            return bms->AsObject();
        }
        return saMgr->GetSystemAbility(systemAbilityId);
    };
    ON_CALL(*mockSystemAbility_, GetSystemAbility(testing::_))
        .WillByDefault(testing::Invoke(mockGetSystemAbility));
    std::vector<std::string> quickFixFiles = {"/data/test/test.hqf"};
    const size_t beforeSize = quickFixMs_->applyTasks_.size();

    auto ret = quickFixMs_->ApplyQuickFix(quickFixFiles);

    EXPECT_EQ(ret, QUICK_FIX_OK);
    ASSERT_EQ(quickFixMs_->applyTasks_.size(), beforeSize + 1);
    auto task = quickFixMs_->applyTasks_.back();
    quickFixMs_->RemoveApplyTask(task);
    EXPECT_EQ(quickFixMs_->applyTasks_.size(), beforeSize);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}
} // namespace AppExecFwk
} // namespace OHOS