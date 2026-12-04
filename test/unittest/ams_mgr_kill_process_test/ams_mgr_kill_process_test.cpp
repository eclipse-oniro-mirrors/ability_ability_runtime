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

#define private public
#include "ams_mgr_scheduler.h"
#undef private
#include "app_mgr_interface.h"
#include "hilog_tag_wrapper.h"
#include "mock_bundle_manager.h"
#include "mock_native_token.h"
#include "mock_sa_call.h"
#include "system_ability_definition.h"
#include "sys_mgr_client.h"

using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AppExecFwk;

namespace {
const std::string STRING_BUNDLE_NAME = "com.example.bundle";
const std::string CLEAR_MISSION_PROCESS_NAME = "clearMissionProcessName";

constexpr int ACCOUNT_ID = 100;
constexpr int32_t CLEAR_MISSION_TEST_UID = 200000;
constexpr int32_t OTHER_CLEAR_MISSION_TEST_UID = 200001;
}  // namespace

class AmsMgrKillProcessTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp(void) override;
    void TearDown(void) override;

    std::shared_ptr<AppMgrServiceInner> GetAppMgrServiceInner(void);
    sptr<IAppMgr> GetAppMgrProxy(void);
};

void AmsMgrKillProcessTest::SetUpTestCase(void)
{
    MockNativeToken::SetNativeToken();
}

void AmsMgrKillProcessTest::TearDownTestCase(void)
{}

void AmsMgrKillProcessTest::SetUp(void)
{}

void AmsMgrKillProcessTest::TearDown(void)
{}

std::shared_ptr<AppMgrServiceInner> AmsMgrKillProcessTest::GetAppMgrServiceInner(void)
{
    auto appMgrServiceInner = std::make_shared<AppMgrServiceInner>();
    EXPECT_NE(appMgrServiceInner, nullptr);
    auto bundleMgr = DelayedSingleton<BundleMgrHelper>::GetInstance();
    appMgrServiceInner->remoteClientManager_->SetBundleManagerHelper(bundleMgr);

    return appMgrServiceInner;
}

sptr<IAppMgr> AmsMgrKillProcessTest::GetAppMgrProxy(void)
{
    auto instance = DelayedSingleton<SysMrgClient>::GetInstance();
    EXPECT_NE(instance, nullptr);

    auto object = instance->GetSystemAbility(APP_MGR_SERVICE_ID);
    EXPECT_NE(object, nullptr);

    auto proxy = iface_cast<IAppMgr>(object);
    EXPECT_NE(proxy, nullptr);

    return proxy;
}

/*
 * Feature: AppMgrServiceInner
 * Function: KillApplicationByUserId
 * SubFunction: NA
 * FunctionPoints:Kill process
 * EnvConditions: NA
 * CaseDescription: creat AppMgrServiceInner object, call function.
 */
HWTEST_F(AmsMgrKillProcessTest, KillProcess_0100, TestSize.Level0)
{
    TAG_LOGI(AAFwkTag::TEST, "AmsMgrKillProcessTest_KillProcess_0100");

    AAFwk::IsMockSaCall::IsMockSpecificSystemAbilityAccessPermission();
    auto appMgrServiceInner = GetAppMgrServiceInner();
    EXPECT_NE(appMgrServiceInner, nullptr);

    ErrCode result = appMgrServiceInner->KillApplicationByUserId(STRING_BUNDLE_NAME, 0, ACCOUNT_ID);
    EXPECT_NE(result, ERR_OK);
}

/*
 * Feature: AppMgrProxy
 * Function: KillApplicationByUserId
 * SubFunction: NA
 * FunctionPoints:Kill process
 * EnvConditions: NA
 * CaseDescription: creat AppMgrProxy object, call function.
 */
HWTEST_F(AmsMgrKillProcessTest, KillProcess_0200, TestSize.Level0)
{
    TAG_LOGI(AAFwkTag::TEST, "AmsMgrKillProcessTest_KillProcess_0200");

    AAFwk::IsMockSaCall::IsMockSpecificSystemAbilityAccessPermission();
    auto proxy = GetAppMgrProxy();
    EXPECT_NE(proxy, nullptr);

    ErrCode result = proxy->GetAmsMgr()->KillProcessWithAccount(STRING_BUNDLE_NAME, ACCOUNT_ID);
    EXPECT_NE(result, ERR_OK);
}

/*
 * Feature: AppMgrServiceInner
 * Function: KillClearMissionTerminatingAppRecord
 * SubFunction: NA
 * FunctionPoints: Kill clear mission terminating records by uid
 * EnvConditions: NA
 * CaseDescription: appRunningManager_ is null, records are not consumed from the terminating set.
 */
HWTEST_F(AmsMgrKillProcessTest, KillClearMissionTerminating_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AmsMgrKillProcessTest_KillClearMissionTerminating_0100");

    auto appMgrServiceInner = GetAppMgrServiceInner();
    ASSERT_NE(appMgrServiceInner, nullptr);
    auto appInfo = std::make_shared<ApplicationInfo>();
    appInfo->bundleName = STRING_BUNDLE_NAME;
    appInfo->uid = CLEAR_MISSION_TEST_UID;
    auto appRecord = appMgrServiceInner->appRunningManager_->CreateAppRunningRecord(
        appInfo, CLEAR_MISSION_PROCESS_NAME, BundleInfo(), "");
    ASSERT_NE(appRecord, nullptr);
    appRecord->SetUid(CLEAR_MISSION_TEST_UID);
    appMgrServiceInner->appRunningManager_->AddClearMissionTerminatingAppRecord(appRecord);

    // appRunningManager_ is null, the function returns before fetching records
    auto appRunningManager = appMgrServiceInner->appRunningManager_;
    appMgrServiceInner->appRunningManager_ = nullptr;
    appMgrServiceInner->KillClearMissionTerminatingAppRecord(CLEAR_MISSION_TEST_UID);
    appMgrServiceInner->appRunningManager_ = appRunningManager;
    auto records = appMgrServiceInner->appRunningManager_->FetchClearMissionTerminatingAppRecordByUid(
        CLEAR_MISSION_TEST_UID);
    EXPECT_EQ(records.size(), 1);
}

/*
 * Feature: AppMgrServiceInner
 * Function: KillClearMissionTerminatingAppRecord
 * SubFunction: NA
 * FunctionPoints: Kill clear mission terminating records by uid
 * EnvConditions: NA
 * CaseDescription: records with the same uid are consumed, records with other uid are kept,
 *                  records with an invalid pid do not submit kill tasks.
 */
HWTEST_F(AmsMgrKillProcessTest, KillClearMissionTerminating_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AmsMgrKillProcessTest_KillClearMissionTerminating_0200");

    auto appMgrServiceInner = GetAppMgrServiceInner();
    ASSERT_NE(appMgrServiceInner, nullptr);
    auto appInfo = std::make_shared<ApplicationInfo>();
    appInfo->bundleName = STRING_BUNDLE_NAME;
    appInfo->uid = CLEAR_MISSION_TEST_UID;
    auto sameUidRecord = appMgrServiceInner->appRunningManager_->CreateAppRunningRecord(
        appInfo, CLEAR_MISSION_PROCESS_NAME, BundleInfo(), "");
    ASSERT_NE(sameUidRecord, nullptr);
    sameUidRecord->SetUid(CLEAR_MISSION_TEST_UID);
    auto otherUidRecord = appMgrServiceInner->appRunningManager_->CreateAppRunningRecord(
        appInfo, CLEAR_MISSION_PROCESS_NAME + "Other", BundleInfo(), "");
    ASSERT_NE(otherUidRecord, nullptr);
    otherUidRecord->SetUid(OTHER_CLEAR_MISSION_TEST_UID);
    appMgrServiceInner->appRunningManager_->AddClearMissionTerminatingAppRecord(sameUidRecord);
    appMgrServiceInner->appRunningManager_->AddClearMissionTerminatingAppRecord(otherUidRecord);

    // default pid is invalid, no kill task is submitted for the same uid records
    appMgrServiceInner->KillClearMissionTerminatingAppRecord(CLEAR_MISSION_TEST_UID);
    auto records = appMgrServiceInner->appRunningManager_->FetchClearMissionTerminatingAppRecordByUid(
        CLEAR_MISSION_TEST_UID);
    EXPECT_EQ(records.size(), 0);
    auto keptRecords = appMgrServiceInner->appRunningManager_->FetchClearMissionTerminatingAppRecordByUid(
        OTHER_CLEAR_MISSION_TEST_UID);
    EXPECT_EQ(keptRecords.size(), 1);
}

/*
 * Feature: AppMgrServiceInner
 * Function: KillClearMissionTerminatingAppRecord
 * SubFunction: NA
 * FunctionPoints: Kill clear mission terminating records by uid
 * EnvConditions: NA
 * CaseDescription: no record matches the uid, the function does nothing and does not crash.
 */
HWTEST_F(AmsMgrKillProcessTest, KillClearMissionTerminating_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AmsMgrKillProcessTest_KillClearMissionTerminating_0300");

    auto appMgrServiceInner = GetAppMgrServiceInner();
    ASSERT_NE(appMgrServiceInner, nullptr);

    appMgrServiceInner->KillClearMissionTerminatingAppRecord(CLEAR_MISSION_TEST_UID);
    auto records = appMgrServiceInner->appRunningManager_->FetchClearMissionTerminatingAppRecordByUid(
        CLEAR_MISSION_TEST_UID);
    EXPECT_EQ(records.size(), 0);
}
