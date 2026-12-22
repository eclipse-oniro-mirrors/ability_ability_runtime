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
#include <limits>

#include <gtest/gtest.h>
#include <unistd.h>
#include "mock_my_status.h"
#define private public
#include "ability_manager_service.h"
#undef private
#include "ability_manager_errors.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent_execute_manager.h"
#include "insight_intent_will_execute_callback_stub.h"
#include "rate_limiter.h"
#include "sub_managers_helper.h"
#include "ui_extension_ability_manager.h"
#include "mission_list_manager.h"
#include "scene_board_judgement.h"
#include "call_record.h"
#include "utils/start_ability_utils.h"
#include "keep_alive_process_manager.h"
#include "skill/skill_execute_manager.h"
#include "user_controller/user_controller.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AppExecFwk;
using OHOS::AppExecFwk::AbilityType;
using OHOS::AppExecFwk::ExtensionAbilityType;
namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t EXTENSION_MAX_LIMIT = 50;
constexpr int32_t GAME_SA_UID = 7800;
constexpr int32_t FOUNDATION_UID = 5523;
constexpr const char* DMS_CALLER_APP_ID = "ohos.dms.param.sourceCallerAppId";
// Rate-limit window of RateLimiter::CheckExtensionLimit is 1s and the first tier is
// EXTENSION_MAX_LIMIT, so the test loop must land 50+ calls inside one window. On
// slow or shared environments (e.g. TCG emulator under host load) a single burst
// can straddle the window; retry with a budget instead of asserting a one-shot
// burst, so transient slowness is tolerated while a real rate-limit regression
// (limit never reached inside the budget) still fails the test.
constexpr int32_t RATE_RETRY_MAX_ROUNDS = 10;
constexpr int32_t RATE_WINDOW_FLUSH_MS = 1200;

// One burst of EXTENSION_MAX_LIMIT + 1 calls. Caller checks the rate limiter
// right after the burst (stamps are still inside the window) and sleeps for
// RATE_WINDOW_FLUSH_MS only when a retry is needed, so the next burst starts
// from a clean window.
void BurstExtensionRateLimit(const std::shared_ptr<AbilityManagerService> &ams, const Want &want)
{
    for (int i = 0; i < EXTENSION_MAX_LIMIT + 1; ++i) {
        ams->CheckExtensionRateLimit(want);
    }
}

class MockWillExecuteCallback : public InsightIntentWillExecuteCallbackStub {
public:
    void OnWillInsightIntentExecute(const AppExecFwk::InsightIntentExecutionInfo &) override
    {
        ++callCount_;
    }

    int32_t callCount_ = 0;
};

class MyStatusGuard {
public:
    ~MyStatusGuard()
    {
        auto &status = MyStatus::GetInstance();
        status.ipcGetCallingUid_ = 1;
        status.getNameForUidRet_ = -1;
        status.bundleNameForUid_.clear();
        status.mockGetJsonProfileSuccess_ = false;
        status.auIsForbidStart_ = false;
    }
};

}
class AbilityManagerServiceFourteenthTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    std::shared_ptr<AbilityRecord> MockAbilityRecord(AbilityType);
    std::shared_ptr<BaseExtensionRecord> MockExtensionRecordBase(AbilityType);
    sptr<Token> MockToken(AbilityType);
    sptr<SessionInfo> MockSessionInfo(int32_t persistentId);
    AbilityRequest GenerateAbilityRequest(const std::string& deviceName, const std::string& abilityName,
        const std::string& appName, const std::string& bundleName, const std::string& moduleName);

    AbilityRequest abilityRequest_{};
    Want want_{};
};

void AbilityManagerServiceFourteenthTest::SetUpTestCase() {}

void AbilityManagerServiceFourteenthTest::TearDownTestCase() {}

void AbilityManagerServiceFourteenthTest::SetUp() {}

void AbilityManagerServiceFourteenthTest::TearDown() {}

std::shared_ptr<AbilityRecord> AbilityManagerServiceFourteenthTest::MockAbilityRecord(AbilityType abilityType)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = abilityType;
    return AbilityRecord::CreateAbilityRecord(abilityRequest);
}

std::shared_ptr<BaseExtensionRecord> AbilityManagerServiceFourteenthTest::MockExtensionRecordBase(
    AbilityType abilityType)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = abilityType;
    return BaseExtensionRecord::CreateBaseExtensionRecord(abilityRequest);
}

sptr<Token> AbilityManagerServiceFourteenthTest::MockToken(AbilityType abilityType)
{
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(abilityType);
    if (!abilityRecord) {
        return nullptr;
    }
    return abilityRecord->GetToken();
}

sptr<SessionInfo> AbilityManagerServiceFourteenthTest::MockSessionInfo(int32_t persistentId)
{
    sptr<SessionInfo> sessionInfo = new (std::nothrow) SessionInfo();
    if (!sessionInfo) {
        TAG_LOGE(AAFwkTag::TEST, "sessionInfo is nullptr");
        return nullptr;
    }
    sessionInfo->persistentId = persistentId;
    return sessionInfo;
}

AbilityRequest AbilityManagerServiceFourteenthTest::GenerateAbilityRequest(const std::string& deviceName,
    const std::string& abilityName, const std::string& appName, const std::string& bundleName,
    const std::string& moduleName)
{
    ElementName element(deviceName, bundleName, abilityName, moduleName);
    want_.SetElement(element);

    AbilityInfo abilityInfo;
    abilityInfo.visible = true;
    abilityInfo.applicationName = appName;
    abilityInfo.type = AbilityType::EXTENSION;
    abilityInfo.name = abilityName;
    abilityInfo.bundleName = bundleName;
    abilityInfo.moduleName = moduleName;
    abilityInfo.deviceId = deviceName;
    ApplicationInfo appinfo;
    appinfo.name = appName;
    appinfo.bundleName = bundleName;
    abilityInfo.applicationInfo = appinfo;
    AbilityRequest abilityRequest;
    abilityRequest.want = want_;
    abilityRequest.abilityInfo = abilityInfo;
    abilityRequest.appInfo = appinfo;

    return abilityRequest;
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyDebugAssertResult_001
 * Function: NotifyDebugAssertResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyDebugAssertResult
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyDebugAssertResult_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_001 start");
    MyStatus::GetInstance().paramGetBoolParameter_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->NotifyDebugAssertResult(0, AAFwk::UserStatus::ASSERT_TERMINATE);
    EXPECT_EQ(retCode, ERR_NOT_SUPPORTED_PRODUCT_TYPE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyDebugAssertResult_002
 * Function: NotifyDebugAssertResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyDebugAssertResult
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyDebugAssertResult_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_002 start");
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().permPermission_ = 0;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->NotifyDebugAssertResult(0, AAFwk::UserStatus::ASSERT_TERMINATE);
    EXPECT_EQ(retCode, ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyDebugAssertResult_003
 * Function: NotifyDebugAssertResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyDebugAssertResult
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyDebugAssertResult_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_003 start");
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().permPermission_ = 1;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->NotifyDebugAssertResult(0, AAFwk::UserStatus::ASSERT_TERMINATE);
    EXPECT_EQ(retCode, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyDebugAssertResult_004
 * Function: NotifyDebugAssertResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyDebugAssertResult
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyDebugAssertResult_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_004 start");
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->NotifyDebugAssertResult(0, AAFwk::UserStatus::ASSERT_TERMINATE);
    EXPECT_EQ(retCode, ERR_NOT_SYSTEM_APP);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyDebugAssertResult_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetForegroundUIAbilities_001
 * Function: GetForegroundUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetForegroundUIAbilities
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetForegroundUIAbilities_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_001 start");
    MyStatus::GetInstance().permPermission_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::vector<AppExecFwk::AbilityStateData> list;
    int retCode = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(retCode, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetForegroundUIAbilities_002
 * Function:GetForegroundUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetForegroundUIAbilities
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetForegroundUIAbilities_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_002 start");
    MyStatus::GetInstance().permPermission_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = nullptr;

    std::vector<AppExecFwk::AbilityStateData> list;
    int retCode = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetForegroundUIAbilities_003
 * Function:GetForegroundUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetForegroundUIAbilities
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetForegroundUIAbilities_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_003 start");
    MyStatus::GetInstance().permPermission_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    std::vector<AppExecFwk::AbilityStateData> list;
    int retCode = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(retCode, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetForegroundUIAbilities_004
 * Function:GetForegroundUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetForegroundUIAbilities
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetForegroundUIAbilities_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_004 start");
    MyStatus::GetInstance().permPermission_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentMissionListManager_ = nullptr;

    std::vector<AppExecFwk::AbilityStateData> list;
    int retCode = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(retCode, ERR_NULL_OBJECT);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetForegroundUIAbilities_005
 * Function:GetForegroundUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetForegroundUIAbilities
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetForegroundUIAbilities_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_005 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::vector<AppExecFwk::AbilityStateData> list;
    int retCode = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(retCode, ERR_NOT_SYSTEM_APP);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetForegroundUIAbilities_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsCallerSceneBoard_001
 * Function: IsCallerSceneBoard
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsCallerSceneBoard
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsCallerSceneBoard_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_001 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->IsCallerSceneBoard();
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsCallerSceneBoard_002
 * Function: IsCallerSceneBoard
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsCallerSceneBoard
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsCallerSceneBoard_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_002 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<CommonExtensionManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    mockCurrentConnectManager->sceneBoardTokenId_ = 0;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentCommonExtensionManager_ = mockCurrentConnectManager;

    int retCode = abilityMs_->IsCallerSceneBoard();
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsCallerSceneBoard_003
 * Function: IsCallerSceneBoard
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsCallerSceneBoard
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsCallerSceneBoard_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_003 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 0;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<CommonExtensionManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    mockCurrentConnectManager->sceneBoardTokenId_ = 1;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentCommonExtensionManager_ = mockCurrentConnectManager;

    int retCode = abilityMs_->IsCallerSceneBoard();
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsCallerSceneBoard_004
 * Function: IsCallerSceneBoard
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsCallerSceneBoard
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsCallerSceneBoard_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_004 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<CommonExtensionManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    mockCurrentConnectManager->sceneBoardTokenId_ = 1;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentCommonExtensionManager_ = mockCurrentConnectManager;

    int retCode = abilityMs_->IsCallerSceneBoard();
    EXPECT_TRUE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsCallerSceneBoard_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: AcquireShareData_001
 * Function: AcquireShareData
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AcquireShareData
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, AcquireShareData_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_001 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->AcquireShareData(0, nullptr);
    EXPECT_EQ(retCode, ERR_NOT_SYSTEM_APP);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: AcquireShareData_002
 * Function: AcquireShareData
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AcquireShareData
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, AcquireShareData_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_002 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = nullptr;

    int retCode = abilityMs_->AcquireShareData(0, nullptr);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: AcquireShareData_003
 * Function: AcquireShareData
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AcquireShareData
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, AcquireShareData_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_003 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    int retCode = abilityMs_->AcquireShareData(0, nullptr);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: AcquireShareData_004
 * Function: AcquireShareData
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AcquireShareData
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, AcquireShareData_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_004 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentMissionListManager_ = nullptr;

    int retCode = abilityMs_->AcquireShareData(0, nullptr);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest AcquireShareData_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionIcon_001
 * Function: SetMissionIcon
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionIcon
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, SetMissionIcon_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_001 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->SetMissionIcon(nullptr, nullptr);
    EXPECT_EQ(retCode, ERR_NOT_SYSTEM_APP);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionIcon_002
 * Function: SetMissionIcon
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionIcon
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, SetMissionIcon_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_002 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->SetMissionIcon(nullptr, nullptr);
    EXPECT_EQ(retCode, -1);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionIcon_003
 * Function: SetMissionIcon
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionIcon
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, SetMissionIcon_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_003 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::PAGE);
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 0;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->SetMissionIcon(nullptr, nullptr);
    EXPECT_EQ(retCode, -1);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionIcon_004
 * Function: SetMissionIcon
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionIcon
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, SetMissionIcon_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_004 start");
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::PAGE);
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int retCode = abilityMs_->SetMissionIcon(nullptr, nullptr);
    EXPECT_EQ(retCode, -1);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetMissionIcon_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetTopAbility_001
 * Function: GetTopAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetTopAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetTopAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_001 start");
    MyStatus::GetInstance().permPermission_ = 0;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = nullptr;
    int retCode = abilityMs_->GetTopAbility(token);
    EXPECT_EQ(retCode, CHECK_PERMISSION_FAILED);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetTopAbility_002
 * Function: GetTopAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetTopAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetTopAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_002 start");
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = nullptr;
    int retCode = abilityMs_->GetTopAbility(token);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetTopAbility_003
 * Function: GetTopAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetTopAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetTopAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_003 start");
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->wmsHandler_ = nullptr;
    sptr<IRemoteObject> token = nullptr;
    int retCode = abilityMs_->GetTopAbility(token);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetTopAbility_004
 * Function: GetTopAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetTopAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetTopAbility_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_004 start");
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = nullptr;
    int retCode = abilityMs_->GetTopAbility(token, -5);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetTopAbility_005
 * Function: GetTopAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetTopAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetTopAbility_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_005 start");
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = nullptr;
    int retCode = abilityMs_->GetTopAbility(token, 100);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetTopAbility_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckUIExtensionIsFocused_001
 * Function: CheckUIExtensionIsFocused
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckUIExtensionIsFocused
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckUIExtensionIsFocused_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionIsFocused_001 start");
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    bool isFocused = true;
    auto retCode = abilityMs_->CheckUIExtensionIsFocused(0, isFocused);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionIsFocused_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_001
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_001 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_002
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_002 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_003
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_003 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::SERVICE);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.bundleName = AbilityConfig::SYSTEM_UI_BUNDLE_NAME;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_004
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_004 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::SERVICE);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.bundleName = AbilityConfig::SYSTEM_UI_NAVIGATION_BAR;
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::SERVICE;
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_005
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_005 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::SERVICE);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.bundleName = AbilityConfig::SYSTEM_UI_NAVIGATION_BAR;
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::SERVICE;
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<CommonExtensionManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentCommonExtensionManager_ = mockCurrentConnectManager;

    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateAbilityWithFlag_006
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateAbilityWithFlag_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_006 start");
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::SERVICE);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.bundleName = AbilityConfig::SYSTEM_UI_NAVIGATION_BAR;
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::DATA;
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    int retCode = abilityMs_->TerminateAbilityWithFlag(nullptr, 0, nullptr, true);
    EXPECT_EQ(retCode, ERR_WRONG_INTERFACE_CALL);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateAbilityWithFlag_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_001
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_001 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(MockSessionInfo(0), connectManager, targetAbility, true);
    EXPECT_EQ(connectManager, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_002
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_002 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    MyStatus::GetInstance().acmGetUIExtensionBySessionFromServiceMap_ = MockExtensionRecordBase(AbilityType::SERVICE);

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<UIExtensionAbilityManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIExtensionAbilityManager_ = mockCurrentConnectManager;

    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(MockSessionInfo(0), connectManager, targetAbility, true);
    EXPECT_NE(connectManager, nullptr);
    EXPECT_NE(targetAbility, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_003
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_003 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    MyStatus::GetInstance().ipcGetCallingUid_ = U0_USER_ID;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<UIExtensionAbilityManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIExtensionAbilityManager_ = mockCurrentConnectManager;

    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(
        MockSessionInfo(0), connectManager, targetAbility, false);
    EXPECT_NE(connectManager, nullptr);
    EXPECT_EQ(targetAbility, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_004
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_004 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    MyStatus::GetInstance().ipcGetCallingUid_ = -1;
    MyStatus::GetInstance().acmGetUIExtensionBySessionFromServiceMap_ = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<UIExtensionAbilityManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIExtensionAbilityManager_ = mockCurrentConnectManager;

    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(MockSessionInfo(0), connectManager, targetAbility, true);
    EXPECT_NE(connectManager, nullptr);
    EXPECT_EQ(targetAbility, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_005
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_005 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    MyStatus::GetInstance().ipcGetCallingUid_ = -1;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<UIExtensionAbilityManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIExtensionAbilityManager_ = mockCurrentConnectManager;

    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(MockSessionInfo(0), connectManager, targetAbility, false);
    EXPECT_NE(connectManager, nullptr);
    EXPECT_EQ(targetAbility, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetConnectManagerAndUIExtensionBySessionInfo_006
 * Function: GetConnectManagerAndUIExtensionBySessionInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerAndUIExtensionBySessionInfo
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerAndUIExtensionBySessionInfo_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_006 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    MyStatus::GetInstance().ipcGetCallingUid_ = -1;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::shared_ptr<UIExtensionAbilityManager> connectManager = nullptr;
    std::shared_ptr<BaseExtensionRecord> targetAbility = nullptr;
    abilityMs_->GetConnectManagerAndUIExtensionBySessionInfo(MockSessionInfo(0), connectManager, targetAbility, false);
    EXPECT_EQ(connectManager, nullptr);
    EXPECT_EQ(targetAbility, nullptr);
    TAG_LOGI(AAFwkTag::TEST,
             "AbilityManagerServiceFourteenthTest GetConnectManagerAndUIExtensionBySessionInfo_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: TerminateUIExtensionAbility_001
 * Function: TerminateUIExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateUIExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, TerminateUIExtensionAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateUIExtensionAbility_001 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = false;
    MyStatus::GetInstance().acmGetUIExtensionBySessionInfo_ = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    int retCode = abilityMs_->TerminateUIExtensionAbility(MockSessionInfo(0), 0, nullptr);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest TerminateUIExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsDelegatorCall_001
 * Function: IsDelegatorCall
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsDelegatorCall
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsDelegatorCall_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsDelegatorCall_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    RunningProcessInfo processInfo;
    processInfo.isTestProcess = false;
    AbilityRequest abilityRequest;
    bool retCode = abilityMs_->IsDelegatorCall(processInfo, abilityRequest);
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsDelegatorCall_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsTargetPermission_001
 * Function: IsTargetPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsTargetPermission
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsTargetPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsTargetPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    ElementName element("", "com.ix.hiAccount", "AccountTest");
    want.SetElement(element);
    bool retCode = abilityMs_->IsTargetPermission(want);
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsTargetPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckNewRuleSwitchState_001
 * Function: CheckNewRuleSwitchState
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckNewRuleSwitchState
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckNewRuleSwitchState_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckNewRuleSwitchState_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    bool retCode = abilityMs_->CheckNewRuleSwitchState("component.startup.newRules");
    EXPECT_TRUE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckNewRuleSwitchState_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckNewRuleSwitchState_002
 * Function: CheckNewRuleSwitchState
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckNewRuleSwitchState
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckNewRuleSwitchState_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckNewRuleSwitchState_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    bool retCode = abilityMs_->CheckNewRuleSwitchState("");
    EXPECT_FALSE(retCode);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckNewRuleSwitchState_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckDlpForExtension_001
 * Function: CheckDlpForExtension
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckDlpForExtension
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckDlpForExtension_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_001 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = AppExecFwk::Constants::FOUNDATION_UID;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    want.SetBundle("com.ohos.formrenderservice");
    sptr<IRemoteObject> token = nullptr;
    EventInfo eventInfo;
    EventName eventName = static_cast<EventName>(-1);
    int retCode = abilityMs_->CheckDlpForExtension(want, token, 0, eventInfo, eventName);
    EXPECT_EQ(retCode, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckDlpForExtension_002
 * Function: CheckDlpForExtension
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckDlpForExtension
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckDlpForExtension_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_002 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = -1;
    MyStatus::GetInstance().permPermission_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    want.SetBundle("com.example.abilityManagerServiceTest");
    sptr<IRemoteObject> token = nullptr;
    EventInfo eventInfo;
    EventName eventName = static_cast<EventName>(-1);
    int retCode = abilityMs_->CheckDlpForExtension(want, token, -1, eventInfo, eventName);
    EXPECT_EQ(retCode, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckDlpForExtension_003
 * Function: CheckDlpForExtension
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckDlpForExtension
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckDlpForExtension_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_003 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = -1;
    MyStatus::GetInstance().permPermission_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    want.SetBundle("com.example.abilityManagerServiceTest");
    sptr<IRemoteObject> token = nullptr;
    EventInfo eventInfo;
    EventName eventName = static_cast<EventName>(-1);
    int retCode = abilityMs_->CheckDlpForExtension(want, token, 0, eventInfo, eventName);
    EXPECT_EQ(retCode, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckDlpForExtension_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetFocusAbility_001
 * Function: GetFocusAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetFocusAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetFocusAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetFocusAbility_001 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = AppExecFwk::Constants::FOUNDATION_UID;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->wmsHandler_ = nullptr;
    EXPECT_EQ(abilityMs_->GetFocusAbility(), nullptr);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetFocusAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetFocusAbility_002
 * Function: GetFocusAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetFocusAbility
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetFocusAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetFocusAbility_002 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = AppExecFwk::Constants::FOUNDATION_UID;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->wmsHandler_ = nullptr;
    EXPECT_EQ(abilityMs_->GetFocusAbility(), nullptr);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetFocusAbility_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckUIExtensionIsFocused_002
 * Function: CheckUIExtensionIsFocused
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckUIExtensionIsFocused
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckUIExtensionIsFocused_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionIsFocused_002 start");
    MyStatus::GetInstance().permPermission_ = 0;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    bool isFocused = false;
    int retCode = abilityMs_->CheckUIExtensionIsFocused(0, isFocused);
    EXPECT_EQ(retCode, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionIsFocused_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckExtensionRateLimit_001
 * Function: CheckExtensionRateLimit
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckExtensionRateLimit
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckExtensionRateLimit_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_001 start");
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto uid = 20010001;
    MyStatus::GetInstance().permPermission_ = 1;
    MyStatus::GetInstance().ipcGetCallingUid_ = uid;
    Want want;
    ElementName element("", "com.acts.testCheckExtensionRateLimit", "TestAbility");
    want.SetElement(element);
    for (int i = 0; i < EXTENSION_MAX_LIMIT + 1; i++) {
        abilityMs_->CheckExtensionRateLimit(want);
    }

    auto &rateLimiter = RateLimiter::GetInstance();
    auto isLimit = rateLimiter.CheckExtensionLimit(uid);
    EXPECT_EQ(isLimit.limited, false);
    
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckExtensionRateLimit_002
 * Function: CheckExtensionRateLimit
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckExtensionRateLimit
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckExtensionRateLimit_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_002 start");
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto uid = 20010001;
    MyStatus::GetInstance().permPermission_ = 0;
    MyStatus::GetInstance().ipcGetCallingUid_ = uid;
    Want want;
    ElementName element("", "com.acts.testCheckExtensionRateLimit", "TestAbility");
    want.SetElement(element);
    // retry until one burst lands inside a single 1s window (or the budget is up)
    auto &rateLimiter = RateLimiter::GetInstance();
    bool limited = false;
    for (int round = 0; round < RATE_RETRY_MAX_ROUNDS && !limited; ++round) {
        BurstExtensionRateLimit(abilityMs_, want);
        limited = rateLimiter.CheckExtensionLimit(uid).limited;
        if (!limited) {
            usleep(RATE_WINDOW_FLUSH_MS * 1000);
        }
    }
    EXPECT_EQ(limited, true);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckExtensionRateLimit_003
 * Function: CheckExtensionRateLimit
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckExtensionRateLimit
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckExtensionRateLimit_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_003 start");
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto uid = 20010001;
    MyStatus::GetInstance().permPermission_ = 0;
    MyStatus::GetInstance().ipcGetCallingUid_ = uid;
    Want want;
    ElementName element("", "com.acts.testCheckExtensionRateLimit", "TestAbility");
    want.SetElement(element);
    // retry until the burst lands inside one 1s window (report window is 5s, so a
    // burst that triggered the limit is still reported when checked right after)
    auto &rateLimiter = RateLimiter::GetInstance();
    bool reported = false;
    for (int round = 0; round < RATE_RETRY_MAX_ROUNDS && !reported; ++round) {
        BurstExtensionRateLimit(abilityMs_, want);
        reported = rateLimiter.CheckReportLimit(uid, 50);
        if (!reported) {
            usleep(RATE_WINDOW_FLUSH_MS * 1000);
        }
    }
    EXPECT_EQ(reported, true);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckExtensionRateLimit_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: EnterKioskMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService EnterKioskMode
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, EnterKioskMode_004, TestSize.Level1) {
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    auto callerToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(callerToken, nullptr);
    auto result = abilityManagerService->EnterKioskMode(callerToken, 0);
    EXPECT_EQ(result, INVALID_PARAMETERS_ERR);
}

/*
 * Feature: AbilityManagerService
 * Function: ExitKioskMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ExitKioskMode
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ExitKioskMode_004, TestSize.Level1) {
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    auto callerToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(callerToken, nullptr);
    auto result = abilityManagerService->ExitKioskMode(callerToken);
    EXPECT_EQ(result, INVALID_PARAMETERS_ERR);
}

/*
 * Feature: AbilityManagerService
 * Function: NotifyStartupExceptionBySCB
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyStartupExceptionBySCB
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyStartupExceptionBySCB_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartupExceptionBySCB_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    int32_t requestId = 0;
    int32_t result = abilityMs->NotifyStartupExceptionBySCB(requestId);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartupExceptionBySCB_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: NotifyStartupExceptionBySCB
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService NotifyStartupExceptionBySCB
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyStartupExceptionBySCB_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartupExceptionBySCB_002 start");
    MyStatus::GetInstance().smhGetConnectManagerByToken_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentConnectManager = std::make_shared<CommonExtensionManager>(0);
    EXPECT_NE(mockCurrentConnectManager, nullptr);
    abilityMs->subManagersHelper_ = mockSubManagersHelper;
    mockCurrentConnectManager->sceneBoardTokenId_ = 1;
    abilityMs->subManagersHelper_->currentCommonExtensionManager_ = mockCurrentConnectManager;
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    abilityMs->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    int32_t requestId = 0;
    int32_t result = abilityMs->NotifyStartupExceptionBySCB(requestId);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartupExceptionBySCB_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ProcessUdmfKey
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ProcessUdmfKey
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ProcessUdmfKey_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_001 start");
    Want want;
    want.SetParam("ability.want.params.udKey", std::string("udkey"));
    uint32_t callerTokenId = 1000001;
    uint32_t targetTokenId = 1000001;
    AppExecFwk::ExtensionAbilityType extensionType = AppExecFwk::ExtensionAbilityType::SYSPICKER_FILEPICKER;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    int32_t result = abilityMs->ProcessUdmfKey(want, callerTokenId, targetTokenId, extensionType);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ProcessUdmfKey
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ProcessUdmfKey
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ProcessUdmfKey_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_002 start");
    Want want;
    want.SetParam("ability.want.params.udKey", std::string("udkey"));
    uint32_t callerTokenId = 1000001;
    uint32_t targetTokenId = 1000001;
    AppExecFwk::ExtensionAbilityType extensionType = AppExecFwk::ExtensionAbilityType::EMBEDDED_UI;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    int32_t result = abilityMs->ProcessUdmfKey(want, callerTokenId, targetTokenId, extensionType);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ProcessUdmfKey
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ProcessUdmfKey
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ProcessUdmfKey_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_003 start");
    Want want;
    uint32_t callerTokenId = 1000001;
    uint32_t targetTokenId = 1000001;
    AppExecFwk::ExtensionAbilityType extensionType = AppExecFwk::ExtensionAbilityType::SYSPICKER_FILEPICKER;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    int32_t result = abilityMs->ProcessUdmfKey(want, callerTokenId, targetTokenId, extensionType);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ProcessUdmfKey
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ProcessUdmfKey
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ProcessUdmfKey_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_004 start");
    Want want;
    uint32_t callerTokenId = 1000001;
    uint32_t targetTokenId = 1000001;
    AppExecFwk::ExtensionAbilityType extensionType = AppExecFwk::ExtensionAbilityType::EMBEDDED_UI;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    int32_t result = abilityMs->ProcessUdmfKey(want, callerTokenId, targetTokenId, extensionType);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ProcessUdmfKey_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: JudgeSystemParamsForPicker
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService JudgeSystemParamsForPicker
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, JudgeSystemParamsForPicker_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    // 创建空的WantParams参数
    WantParams parameters;

    // 测试场景：参数中不包含SCREENCONFIG_SCREENMODE时，应返回true
    EXPECT_TRUE(abilityMs->JudgeSystemParamsForPicker(parameters));

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: JudgeSystemParamsForPicker
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService JudgeSystemParamsForPicker
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, JudgeSystemParamsForPicker_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();

    WantParams parameters;

    // 模拟参数中包含SCREENCONFIG_SCREENMODE
    parameters.SetParam("ohos.verticalpanel.screenconfig.screenmode", nullptr);

    // Mock场景：模拟JudgeCallerIsAllowedToUseSystemAPI返回true
    // 测试场景：当调用者有权限使用系统API时，应返回true
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    EXPECT_TRUE(abilityMs->JudgeSystemParamsForPicker(parameters));

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: JudgeSystemParamsForPicker
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService JudgeSystemParamsForPicker
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, JudgeSystemParamsForPicker_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();

    WantParams parameters;

    // 模拟参数中包含SCREENCONFIG_SCREENMODE
    parameters.SetParam("ohos.verticalpanel.screenconfig.screenmode", nullptr);

    // Mock场景：模拟JudgeCallerIsAllowedToUseSystemAPI返回false
    // 测试场景：当调用者没有权限使用系统API时，应返回false
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = false;
    EXPECT_FALSE(abilityMs->JudgeSystemParamsForPicker(parameters));
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest JudgeSystemParamsForPicker_003 end");
}

/*
 * Feature: HandleShareDataTimeOut_001
 * Function: HandleShareDataTimeOut
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService HandleShareDataTimeOut
 * EnvConditions: no share data callbacks registered
 * CaseDescription: Expect ERR_INVALID_VALUE when share-data timeout cleanup is invoked without registered callbacks
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, HandleShareDataTimeOut_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest HandleShareDataTimeOut_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->HandleShareDataTimeOut(100);
    WantParams wantParams;
    int retCode = abilityMs->GetShareDataPairAndReturnData(nullptr, ERR_TIMED_OUT, 100, wantParams);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest HandleShareDataTimeOut_001 end");
}

/*
 * Feature: OnAbilityDied_001
 * Function: OnAbilityDied
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnAbilityDied
 * EnvConditions: basic ability record creation
 * CaseDescription: Trigger OnAbilityDied to ensure the death path handles a valid ability record
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, OnAbilityDied_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnAbilityDied_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    ASSERT_NE(abilityRecord, nullptr);
    abilityMs->OnAbilityDied(abilityRecord);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnAbilityDied_001 end");
}

/*
 * Feature: OnCallConnectDied_001
 * Function: OnCallConnectDied
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnCallConnectDied
 * EnvConditions: call record creation with null callback
 * CaseDescription: Verify the call-record death handler schedules OnCallConnectDied without crashing
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, OnCallConnectDied_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnCallConnectDied_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto abilityRecord = MockAbilityRecord(AbilityType::SERVICE);
    ASSERT_NE(abilityRecord, nullptr);
    auto callRecord = CallRecord::CreateCallRecord(0, abilityRecord, nullptr, nullptr);
    ASSERT_NE(callRecord, nullptr);
    abilityMs->OnCallConnectDied(callRecord);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnCallConnectDied_001 end");
}

/*
 * Feature: GetConnectManagerByToken_001
 * Function: GetConnectManagerByToken
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetConnectManagerByToken
 * EnvConditions: null token and helper
 * CaseDescription: Expect nullptr when retrieving a connect manager without a helper or sub-managers
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetConnectManagerByToken_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetConnectManagerByToken_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    EXPECT_EQ(abilityMs->GetConnectManagerByToken(nullptr, ExtensionAbilityType::APP_SERVICE), nullptr);
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(abilityMs->subManagersHelper_, nullptr);
    EXPECT_EQ(abilityMs->GetConnectManagerByToken(nullptr, ExtensionAbilityType::EMBEDDED_UI), nullptr);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetConnectManagerByToken_001 end");
}

/*
 * Feature: GetUIExtensionAbilityManagers_001
 * Function: GetUIExtensionAbilityManagers
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetUIExtensionAbilityManagers
 * EnvConditions: helper not initialized
 * CaseDescription: Ensure GetUIExtensionAbilityManagers returns an empty map
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetUIExtensionAbilityManagers_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionAbilityManagers_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto managers = abilityMs->GetUIExtensionAbilityManagers();
    EXPECT_TRUE(managers.empty());
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(abilityMs->subManagersHelper_, nullptr);
    auto managersWithHelper = abilityMs->GetUIExtensionAbilityManagers();
    EXPECT_TRUE(managersWithHelper.empty());
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionAbilityManagers_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckUIExtensionCallerPidByHostWindowId
 * FunctionPoints: AbilityManagerService CheckUIExtensionCallerPidByHostWindowId
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckUIExtensionCallerPidByHostWindowId_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionCallerPidByHostWindowId_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    AbilityRequest callerRequest = GenerateAbilityRequest("0", "abilityName", "appName", "bundleName", "moduleName");
    callerRequest.abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::SYS_COMMON_UI;
    auto callerRecord = AbilityRecord::CreateAbilityRecord(callerRequest);
    ASSERT_NE(callerRecord, nullptr);
    AppInfo info;
    info.userId = 0;
    abilityMs->OnAppStateChanged(info);
    info.userId = 1;
    abilityMs->OnAppStateChanged(info);
    AbilityRequest abilityRequest = GenerateAbilityRequest("0", "abilityName", "appName", "bundleName", "moduleName");
    abilityRequest.callerToken = callerRecord->GetToken();
    auto sessionInfo = sptr<SessionInfo>::MakeSptr();
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->hostWindowId = 1;
    abilityRequest.sessionInfo = sessionInfo;
    auto result = abilityMs->CheckUIExtensionCallerPidByHostWindowId(abilityRequest, ERR_INVALID_VALUE);
    sleep(1);
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        EXPECT_TRUE(result);
    } else {
        EXPECT_FALSE(result);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest CheckUIExtensionCallerPidByHostWindowId_001 end");
}

/**
 * @tc.name: LaunchGameCustomized_001
 * @tc.desc: Test LaunchGameCustomized with valid parameters.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, LaunchGameCustomized_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest LaunchGameCustomized_001 start");
    std::string bundleName = "com.test.game";
    int32_t userId = 100;
    int32_t appIndex = 0;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->LaunchGameCustomized(bundleName, userId, appIndex);
    EXPECT_NE(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest LaunchGameCustomized_001 end");
}

/**
 * @tc.name: SetGamePreLaunchCompleteTime_001
 * @tc.desc: Test SetGamePreLaunchCompleteTime with invalid permission (wrong UID).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, SetGamePreLaunchCompleteTime_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetGamePreLaunchCompleteTime_001 start");
    int32_t userId = 100;
    int64_t completeTime = 1000;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->SetGamePreLaunchCompleteTime(userId, completeTime);
    // Should fail due to permission check (unless running as GAME_SA_UID)
    if (IPCSkeleton::GetCallingUid() != GAME_SA_UID) {
        EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    } else {
        EXPECT_EQ(result, ERR_OK);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest SetGamePreLaunchCompleteTime_001 end");
}

/**
 * @tc.name: ExtendGamePreLaunchTimeout_001
 * @tc.desc: Test ExtendGamePreLaunchTimeout with invalid permission (wrong UID).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ExtendGamePreLaunchTimeout_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_001 start");
    int32_t pid = 100;
    int64_t extendTime = 60 * 1000 * 1000; // 60s in microseconds
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->ExtendGamePreLaunchTimeout(pid, extendTime);
    if (IPCSkeleton::GetCallingUid() != GAME_SA_UID) {
        EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_001 end");
}

/**
 * @tc.name: ExtendGamePreLaunchTimeout_002
 * @tc.desc: Test ExtendGamePreLaunchTimeout with invalid extendTime (<=30s).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ExtendGamePreLaunchTimeout_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_002 start");
    int32_t pid = 100;
    int64_t extendTime = 30 * 1000 * 1000; // 30s, at the boundary
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->ExtendGamePreLaunchTimeout(pid, extendTime);
    if (IPCSkeleton::GetCallingUid() != GAME_SA_UID) {
        EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    } else {
        EXPECT_EQ(result, ERR_INVALID_VALUE);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_002 end");
}

/**
 * @tc.name: ExtendGamePreLaunchTimeout_003
 * @tc.desc: Test ExtendGamePreLaunchTimeout with invalid extendTime (>=4h).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ExtendGamePreLaunchTimeout_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_003 start");
    int32_t pid = 100;
    int64_t extendTime = 4LL * 60 * 60 * 1000 * 1000; // 4h, at the boundary
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->ExtendGamePreLaunchTimeout(pid, extendTime);
    if (IPCSkeleton::GetCallingUid() != GAME_SA_UID) {
        EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    } else {
        EXPECT_EQ(result, ERR_INVALID_VALUE);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ExtendGamePreLaunchTimeout_003 end");
}

/**
 * @tc.name: NotifyCancelGamePreLaunch_001
 * @tc.desc: Test NotifyCancelGamePreLaunch when scene board is not enabled.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCancelGamePreLaunch_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCancelGamePreLaunch_001 start");
    sptr<IRemoteObject> callerToken = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->NotifyCancelGamePreLaunch(callerToken);
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        EXPECT_EQ(result, ERR_CAPABILITY_NOT_SUPPORT);
    } else {
        EXPECT_EQ(result, ERR_INVALID_VALUE);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCancelGamePreLaunch_001 end");
}

/**
 * @tc.name: NotifyCompleteGamePreLaunch_001
 * @tc.desc: Test NotifyCompleteGamePreLaunch when scene board is not enabled.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCompleteGamePreLaunch_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunch_001 start");
    sptr<IRemoteObject> callerToken = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->NotifyCompleteGamePreLaunch(callerToken);
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        EXPECT_EQ(result, ERR_CAPABILITY_NOT_SUPPORT);
    } else {
        EXPECT_EQ(result, ERR_INVALID_VALUE);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunch_001 end");
}

/**
 * @tc.name: NotifyCompleteGamePreLaunchByPid_001
 * @tc.desc: Test NotifyCompleteGamePreLaunchByPid invalid premission (wrong UID).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCompleteGamePreLaunchByPid_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_001 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = 20010001;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->NotifyCompleteGamePreLaunchByPid(12345);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_001 end");
}

/**
 * @tc.name: NotifyCompleteGamePreLaunchByPid_002
 * @tc.desc: Test NotifyCompleteGamePreLaunchByPid when scene board is not enabled.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCompleteGamePreLaunchByPid_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_002 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = GAME_SA_UID;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto result = abilityMs_->NotifyCompleteGamePreLaunchByPid(12345);
    EXPECT_EQ(result, ERR_CAPABILITY_NOT_SUPPORT);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_002 end");
}

/**
 * @tc.name: NotifyCompleteGamePreLaunchByPid_003
 * @tc.desc: Test NotifyCompleteGamePreLaunchByPid when UIAbilityLifecycleManager is nullptr.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCompleteGamePreLaunchByPid_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_003 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = GAME_SA_UID;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = nullptr;
 
    auto result = abilityMs_->NotifyCompleteGamePreLaunchByPid(12345);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_003 end");
}

/**
 * @tc.name: NotifyCompleteGamePreLaunchByPid_004
 * @tc.desc: Test NotifyCompleteGamePreLaunchByPid when UIAbilityLifecycleManager is nullptr.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyCompleteGamePreLaunchByPid_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_004 start");
    MyStatus::GetInstance().ipcGetCallingUid_ = GAME_SA_UID;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
 
    auto result = abilityMs_->NotifyCompleteGamePreLaunchByPid(12345);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyCompleteGamePreLaunchByPid_004 end");
}

/**
 * @tc.number: StartSelfUIAbilityByAppContext_001
 * @tc.name: StartSelfUIAbilityByAppContext
 * @tc.desc: Test StartSelfUIAbilityByAppContext when device not supported
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartSelfUIAbilityByAppContext_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = false;
    Want want;
    want.SetElementName("com.example.bundle", "MainAbility");
    auto result = abilityMs->StartSelfUIAbilityByAppContext(want);
    EXPECT_EQ(result, ERR_CAPABILITY_NOT_SUPPORT);
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_001 end");
}

/**
 * @tc.number: StartSelfUIAbilityByAppContext_002
 * @tc.name: StartSelfUIAbilityByAppContext
 * @tc.desc: Test StartSelfUIAbilityByAppContext when device supported, empty bundle (implicit start)
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartSelfUIAbilityByAppContext_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = true;
    Want want;
    auto result = abilityMs->StartSelfUIAbilityByAppContext(want);
    EXPECT_EQ(result, START_UI_ABILITIES_NOT_SUPPORT_IMPLICIT_START);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_002 end");
}

/**
 * @tc.number: StartSelfUIAbilityByAppContext_003
 * @tc.name: StartSelfUIAbilityByAppContext
 * @tc.desc: Test StartSelfUIAbilityByAppContext with non-empty bundle, falls through to StartAbilityDelayed
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartSelfUIAbilityByAppContext_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = true;
    MyStatus::GetInstance().mockEnableAppMgr_ = true;
    MyStatus::GetInstance().mockDelayedExitEnabled_ = true;
    Want want;
    want.SetElementName("com.example.bundle", "MainAbility");
    auto result = abilityMs->StartSelfUIAbilityByAppContext(want);
    EXPECT_NE(result, ERR_OK);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = false;
    MyStatus::GetInstance().mockEnableAppMgr_ = false;
    MyStatus::GetInstance().mockDelayedExitEnabled_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StartSelfUIAbilityByAppContext_003 end");
}

/**
 * @tc.number: StartAbilityDelayed_001
 * @tc.name: StartAbilityDelayed
 * @tc.desc: Test StartAbilityDelayed with empty bundle name
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityDelayed_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    StartAbilityWrapParam param;
    auto result = abilityMs->StartAbilityDelayed(param);
    EXPECT_EQ(result, TARGET_BUNDLE_NOT_EXIST);
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_001 end");
}

/**
 * @tc.number: StartAbilityDelayed_002
 * @tc.name: StartAbilityDelayed
 * @tc.desc: Test StartAbilityDelayed with bundle not belonging to caller
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityDelayed_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    StartAbilityWrapParam param;
    param.want.SetBundle("com.example.nonexistent");
    auto result = abilityMs->StartAbilityDelayed(param);
    EXPECT_NE(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_002 end");
}

/**
 * @tc.number: StartAbilityDelayed_004
 * @tc.name: StartSelfUIAbilityByAppContext
 * @tc.desc: Test the entry is rejected on the service side when delayed process exit is not pending
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityDelayed_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_004 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = true;
    MyStatus::GetInstance().mockEnableAppMgr_ = true;
    MyStatus::GetInstance().mockDelayedExitEnabled_ = false;
    Want want;
    want.SetElementName("com.example.bundle", "MainAbility");
    auto result = abilityMs->StartSelfUIAbilityByAppContext(want);
    EXPECT_EQ(result, ERR_DELAYED_PROCESS_EXIT_NOT_PENDING);
    MyStatus::GetInstance().auIsSupportDelayedProcessExit_ = false;
    MyStatus::GetInstance().mockEnableAppMgr_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_004 end");
}

/**
 * @tc.number: StartAbilityDelayed_003
 * @tc.name: StartAbilityDelayed
 * @tc.desc: Test delayedStartPids_ does not leak across calls: after each call the pid must be
 *           removed, so a repeated call hits the original business error again instead of the
 *           re-entry guard error ERR_DELAYED_PROCESS_EXIT_HAS_OTHER_UIABILITY
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityDelayed_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().mockEnableAppMgr_ = true;
    MyStatus::GetInstance().mockDelayedExitEnabled_ = true;
    StartAbilityWrapParam param;
    param.want.SetBundle("com.example.nonexistent");
    auto first = abilityMs->StartAbilityDelayed(param);
    auto second = abilityMs->StartAbilityDelayed(param);
    EXPECT_NE(first, ERR_OK);
    EXPECT_EQ(second, first);
    EXPECT_NE(second, ERR_DELAYED_PROCESS_EXIT_HAS_OTHER_UIABILITY);
    MyStatus::GetInstance().mockEnableAppMgr_ = false;
    MyStatus::GetInstance().mockDelayedExitEnabled_ = false;
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityDelayed_003 end");
}
/**
 * @tc.number: StartAbilityByOEExt_001
 * @tc.name: StartAbilityByOEExt
 * @tc.desc: Test StartAbilityByOEExt when ValidateCaller returns CHECK_PERMISSION_FAILED
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityByOEExt_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityByOEExt_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    MyStatus::GetInstance().oeuValidateCallerResult_ = CHECK_PERMISSION_FAILED;
    Want want;
    want.SetElementName("com.test.bundle", "TestAbility");
    int32_t result = abilityMs->StartAbilityByOEExt(want, nullptr, 0, "");
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    MyStatus::GetInstance().oeuValidateCallerResult_ = ERR_OK;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityByOEExt_001 end");
}

/**
 * @tc.number: StartAbilityByOEExt_005
 * @tc.name: StartAbilityByOEExt
 * @tc.desc: Test StartAbilityByOEExt when ValidateCaller returns ERR_OK
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityByOEExt_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityByOEExt_005 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    MyStatus::GetInstance().oeuValidateCallerResult_ = ERR_OK;
    MyStatus::GetInstance().oeuValidateCallerUserId_ = 100;
    MyStatus::GetInstance().oeuValidateCallerHostBundleName_ = "com.test.host";
    Want want;
    want.SetElementName("com.test.bundle", "TestAbility");
    int32_t result = abilityMs->StartAbilityByOEExt(want, nullptr, 1000, "testFlag");
    EXPECT_NE(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityByOEExt_005 end");
}

/*
 * Feature: AbilityManagerService
 * Function: IsDmsSameAPP
 * FunctionPoints: AbilityManagerService IsDmsSameAPP
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, IsDmsSameAPP_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsDmsSameAPP_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    const std::string deviceName = "";
    const std::string abilityName = "EntryAbility";
    const std::string appName = "amstest";
    const std::string bundleName = "";
    const std::string moduleName = "entry";
    AbilityRequest abilityRequest = GenerateAbilityRequest(deviceName, abilityName, appName, bundleName, moduleName);
    EXPECT_FALSE(abilityMs->IsDmsSameAPP(abilityRequest));
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 5522;
    EXPECT_FALSE(abilityMs->IsDmsSameAPP(abilityRequest));
    abilityRequest.abilityInfo.bundleName = "testBundleName";
    EXPECT_FALSE(abilityMs->IsDmsSameAPP(abilityRequest));
    std::string AppId = "testAppId";
    abilityRequest.want.SetParam(DMS_CALLER_APP_ID, AppId);
    EXPECT_FALSE(abilityMs->IsDmsSameAPP(abilityRequest));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest IsDmsSameAPP_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: OnTaskFinished
 * SubFunction:
 * FunctionPoints: OnTaskFinished guard paths
 * EnvConditions: NA
 * CaseDescription: Verify the following:
 * 1. Empty taskId → early return without crash
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, OnTaskFinished_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnTaskFinished_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->OnTaskFinished("", 0);
    SUCCEED();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnTaskFinished_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: OnTaskFinished
 * SubFunction:
 * FunctionPoints: OnTaskFinished guard paths
 * EnvConditions: NA
 * CaseDescription: Verify the following:
 * 1. Non-empty taskId but subManagersHelper_ is null → manager not found, early return without crash
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, OnTaskFinished_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnTaskFinished_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->OnTaskFinished("testTaskId", 0);
    SUCCEED();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest OnTaskFinished_002 end");
}

/**
 * @tc.name: StartUIAbilityByPreInstall_TaskAttributionKeyRestored_0100
 * @tc.desc: Free-install completion restores the key from the task's original want.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartUIAbilityByPreInstall_TaskAttributionKeyRestored_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartUIAbilityByPreInstall_Restore begin");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    FreeInstallInfo taskInfo;
    taskInfo.isFreeInstallFinished = true;
    taskInfo.isInstalled = true;
    taskInfo.isStartUIAbilityBySCBCalled = true;
    taskInfo.want.SetElementName("", "com.test.preinstall", "MainAbility", "entry");
    taskInfo.want.SetParam(KEY_SESSION_ID, std::string("preinstall-restore-ut"));
    taskInfo.want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("task-preinstall-restore-ut"));

    // the SCB-held pre-start copy round-trips a stale value; the task want is authoritative
    sptr<SessionInfo> sessionInfo = new SessionInfo();
    sessionInfo->want = taskInfo.want;
    sessionInfo->want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("stale-window-value"));
    abilityMs->preStartSessionMap_["preinstall-restore-ut"] = sessionInfo;

    abilityMs->StartUIAbilityByPreInstall(taskInfo);
    EXPECT_TRUE(sessionInfo->want.HasParameter(Want::PARAM_RESV_AGENT_TASK_ID));
    EXPECT_EQ(sessionInfo->want.GetStringParam(Want::PARAM_RESV_AGENT_TASK_ID), "task-preinstall-restore-ut");

    // fail-closed: a key-free original strips a key the relay may have injected
    FreeInstallInfo cleanTask;
    cleanTask.isFreeInstallFinished = true;
    cleanTask.isInstalled = true;
    cleanTask.isStartUIAbilityBySCBCalled = true;
    cleanTask.want.SetElementName("", "com.test.preinstall", "MainAbility", "entry");
    cleanTask.want.SetParam(KEY_SESSION_ID, std::string("preinstall-restore-ut2"));
    sptr<SessionInfo> injectedSession = new SessionInfo();
    injectedSession->want = cleanTask.want;
    injectedSession->want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("injected-by-relay"));
    abilityMs->preStartSessionMap_["preinstall-restore-ut2"] = injectedSession;

    abilityMs->StartUIAbilityByPreInstall(cleanTask);
    EXPECT_FALSE(injectedSession->want.HasParameter(Want::PARAM_RESV_AGENT_TASK_ID));

    abilityMs->preStartSessionMap_.clear();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartUIAbilityByPreInstall_Restore end");
}

/**
 * @tc.name: StartUIAbilityBySCBDefault_NoStash_TaskKeyNotConsumed_0100
 * @tc.desc: A callback with no stash never consumes the window-returned task key;
 *           relays/replays die at this consumption-side normalization point.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartUIAbilityBySCBDefault_NoStash_TaskKeyNotConsumed_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartUIAbilityBySCBDefault_NoStash begin");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    sptr<SessionInfo> sessionInfo = new SessionInfo();
    sessionInfo->want.SetElementName("", "com.test.nostash", "MainAbility", "entry");
    sessionInfo->want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("task-relay-replay-ut"));
    sessionInfo->requestId = 424242; // no AbilitySessionInfo stashed for this callback

    AbilityRuntime::StartParamsBySCB params;
    bool isColdStart = false;
    abilityMs->StartUIAbilityBySCBDefault(sessionInfo, params, isColdStart);
    // no stash: the window-returned key is dropped before any downstream use
    EXPECT_FALSE(sessionInfo->want.HasParameter(Want::PARAM_RESV_AGENT_TASK_ID));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartUIAbilityBySCBDefault_NoStash end");
}

/*
 * @tc.name: StartAbilityInner_SCBReplay_TaskKeyNotDeclared_0100
 * @tc.desc: The SCB-originated StartAbility-family entry (isBySCB) replays the window-archived
 *           want of a specified session; that channel never declares task attribution, so the
 *           archived key is dropped at the entry (the stash armed downstream fails closed).
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityInner_SCBReplay_TaskKeyNotDeclared_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityInner_SCBReplay begin");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    // the wrap param StartSpecifiedAbilityBySCB builds: the want comes from the window archive
    // and may carry the task key of the first launch
    StartAbilityWrapParam param;
    param.want.SetElementName("", "com.test.scb.replay", "SpecifiedAbility", "entry");
    param.want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("task-scb-replay-ut"));
    param.isBySCB = true;

    // the outcome is irrelevant: the entry contract under test is the key normalization
    (void)abilityMs->StartAbilityInner(param);
    EXPECT_FALSE(param.want.HasParameter(Want::PARAM_RESV_AGENT_TASK_ID));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityInner_SCBReplay end");
}

/*
 * @tc.name: StartAbilityInner_NonSCB_TaskKeyKept_0100
 * @tc.desc: A normal (non-SCB) startAbility keeps the task key in the want: the creator's
 *           attribution declaration must survive the entry normalization.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, StartAbilityInner_NonSCB_TaskKeyKept_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityInner_NonSCB begin");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    StartAbilityWrapParam param;
    param.want.SetElementName("", "com.test.creator", "MainAbility", "entry");
    param.want.SetParam(Want::PARAM_RESV_AGENT_TASK_ID, std::string("task-creator-ut"));

    (void)abilityMs->StartAbilityInner(param);
    EXPECT_TRUE(param.want.HasParameter(Want::PARAM_RESV_AGENT_TASK_ID));
    EXPECT_EQ(param.want.GetStringParam(Want::PARAM_RESV_AGENT_TASK_ID), "task-creator-ut");
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest StartAbilityInner_NonSCB end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetUIExtensionRootHostInfoById_0100
 * Function: GetUIExtensionRootHostInfoById
 * SubFunction: NA
 * FunctionPoints: non-SA caller is rejected before any record lookup
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetUIExtensionRootHostInfoById_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0100 start");
    MyStatus::GetInstance().permPermission_ = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);

    UIExtensionHostInfo hostInfo;
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(0, hostInfo), ERR_PERMISSION_DENIED);
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(-1, hostInfo), ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetUIExtensionRootHostInfoById_0200
 * Function: GetUIExtensionRootHostInfoById
 * SubFunction: NA
 * FunctionPoints: SA caller with a negative record id is rejected as an invalid value
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetUIExtensionRootHostInfoById_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0200 start");
    MyStatus::GetInstance().permPermission_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);

    UIExtensionHostInfo hostInfo;
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(-1, hostInfo), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(INT32_MIN, hostInfo), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0200 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetUIExtensionRootHostInfoById_0300
 * Function: GetUIExtensionRootHostInfoById
 * SubFunction: NA
 * FunctionPoints: SA caller with no UIExtension manager registered returns ERR_INVALID_VALUE
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetUIExtensionRootHostInfoById_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0300 start");
    MyStatus::GetInstance().permPermission_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto helper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(helper, nullptr);
    abilityMs->subManagersHelper_ = helper;

    UIExtensionHostInfo hostInfo;
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(12025, hostInfo), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0300 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetUIExtensionRootHostInfoById_0400
 * Function: GetUIExtensionRootHostInfoById
 * SubFunction: NA
 * FunctionPoints: a manager without the requested record cannot resolve a host and returns ERR_INVALID_VALUE
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, GetUIExtensionRootHostInfoById_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0400 start");
    MyStatus::GetInstance().permPermission_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto helper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(helper, nullptr);
    auto connectManager = std::make_shared<UIExtensionAbilityManager>(0);
    ASSERT_NE(connectManager, nullptr);
    helper->uiExtensionAbilityManagers_.emplace(0, connectManager);
    abilityMs->subManagersHelper_ = helper;

    UIExtensionHostInfo hostInfo;
    EXPECT_EQ(abilityMs->GetUIExtensionRootHostInfoById(12025, hostInfo), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest GetUIExtensionRootHostInfoById_0400 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteUIAbilityForegroundIntentWithSpecifyTokenId_0100
 * Function: ExecuteUIAbilityForegroundIntentWithSpecifyTokenId
 * SubFunction: NA
 * FunctionPoints: a non-foundation caller is rejected by the UID guard
 */
HWTEST_F(AbilityManagerServiceFourteenthTest,
    ExecuteUIAbilityForegroundIntentWithSpecifyTokenId_0100, TestSize.Level1)
{
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    AppExecFwk::InsightIntentExecuteLiteParam param;
    EXPECT_EQ(abilityMs->ExecuteUIAbilityForegroundIntentWithSpecifyTokenId(want, nullptr, param, 0),
        CHECK_PERMISSION_FAILED);
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteUIAbilityForegroundIntentWithSpecifyTokenId_0200
 * Function: ExecuteUIAbilityForegroundIntentWithSpecifyTokenId
 * SubFunction: NA
 * FunctionPoints: a foundation caller without a caller token is rejected during prepare
 */
HWTEST_F(AbilityManagerServiceFourteenthTest,
    ExecuteUIAbilityForegroundIntentWithSpecifyTokenId_0200, TestSize.Level1)
{
    MyStatusGuard guard;
    MyStatus::GetInstance().ipcGetCallingUid_ = FOUNDATION_UID;
    MyStatus::GetInstance().perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    MyStatus::GetInstance().permPermission_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    AppExecFwk::InsightIntentExecuteLiteParam param;
    EXPECT_EQ(abilityMs->ExecuteUIAbilityForegroundIntentWithSpecifyTokenId(want, nullptr, param, 0),
        ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyInsightIntentExecute_0100
 * Function: NotifyInsightIntentExecute
 * SubFunction: NA
 * FunctionPoints: an unknown intent id is rejected
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyInsightIntentExecute_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    EXPECT_EQ(abilityMs->NotifyInsightIntentExecute(std::numeric_limits<uint64_t>::max(), nullptr),
        ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyInsightIntentExecute_0200
 * Function: NotifyInsightIntentExecute
 * SubFunction: NA
 * FunctionPoints: a caller bundle mismatch is rejected
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyInsightIntentExecute_0200, TestSize.Level1)
{
    MyStatusGuard guard;
    MyStatus::GetInstance().bundleNameForUid_ = "com.test.caller";
    MyStatus::GetInstance().getNameForUidRet_ = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    auto executeManager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(executeManager, nullptr);
    uint64_t intentId = 0;
    ASSERT_EQ(executeManager->RegisterExecuteRecord(1, nullptr, "com.test.target", ExecuteParam{}, intentId),
        ERR_OK);
    EXPECT_EQ(abilityMs->NotifyInsightIntentExecute(intentId, nullptr), CHECK_PERMISSION_FAILED);
    (void)executeManager->RemoveExecuteIntent(intentId);
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyInsightIntentExecute_0300
 * Function: NotifyInsightIntentExecute
 * SubFunction: NA
 * FunctionPoints: a matching caller bundle passes and updates the target pid
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyInsightIntentExecute_0300, TestSize.Level1)
{
    MyStatusGuard guard;
    MyStatus::GetInstance().ipcGetCallingUid_ = 1001;
    MyStatus::GetInstance().bundleNameForUid_ = "com.test.target";
    MyStatus::GetInstance().getNameForUidRet_ = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    auto executeManager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(executeManager, nullptr);
    uint64_t intentId = 0;
    ASSERT_EQ(executeManager->RegisterExecuteRecord(1, nullptr, "com.test.target", ExecuteParam{}, intentId),
        ERR_OK);
    EXPECT_EQ(abilityMs->NotifyInsightIntentExecute(intentId, nullptr), ERR_OK);
    (void)executeManager->RemoveExecuteIntent(intentId);
}

/*
 * Feature: AbilityManagerService
 * Name: RegisterWillInsightIntentExecuteCallback_0100
 * Function: RegisterWillInsightIntentExecuteCallback
 * SubFunction: NA
 * FunctionPoints: a null callback is rejected
 */
HWTEST_F(AbilityManagerServiceFourteenthTest,
    RegisterWillInsightIntentExecuteCallback_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    EXPECT_EQ(abilityMs->RegisterWillInsightIntentExecuteCallback(nullptr), ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Name: RegisterWillInsightIntentExecuteCallback_0200
 * Function: RegisterWillInsightIntentExecuteCallback
 * SubFunction: NA
 * FunctionPoints: a valid callback is registered and notified for the caller pid
 */
HWTEST_F(AbilityManagerServiceFourteenthTest,
    RegisterWillInsightIntentExecuteCallback_0200, TestSize.Level1)
{
    MyStatusGuard guard;
    MyStatus::GetInstance().ipcGetCallingUid_ = 1001;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto callback = sptr<MockWillExecuteCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);

    EXPECT_EQ(abilityMs->RegisterWillInsightIntentExecuteCallback(callback), ERR_OK);
    AppExecFwk::InsightIntentExecutionInfo info;
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()
        ->NotifyInsightIntentWillExecute(1001, info);
    EXPECT_EQ(callback->callCount_, 1);
    EXPECT_EQ(abilityMs->UnregisterWillInsightIntentExecuteCallback(), ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Name: UnregisterWillInsightIntentExecuteCallback_0100
 * Function: UnregisterWillInsightIntentExecuteCallback
 * SubFunction: NA
 * FunctionPoints: an unregistered callback is no longer notified
 */
HWTEST_F(AbilityManagerServiceFourteenthTest,
    UnregisterWillInsightIntentExecuteCallback_0100, TestSize.Level1)
{
    MyStatusGuard guard;
    MyStatus::GetInstance().ipcGetCallingUid_ = 1002;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto callback = sptr<MockWillExecuteCallback>::MakeSptr();
    ASSERT_NE(callback, nullptr);

    EXPECT_EQ(abilityMs->RegisterWillInsightIntentExecuteCallback(callback), ERR_OK);
    EXPECT_EQ(abilityMs->UnregisterWillInsightIntentExecuteCallback(), ERR_OK);
    AppExecFwk::InsightIntentExecutionInfo info;
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()
        ->NotifyInsightIntentWillExecute(1002, info);
    EXPECT_EQ(callback->callCount_, 0);
}

/*
 * @tc.name: NotifyStartKeepAliveProcess_001
 * @tc.desc: U0 does not hold keep-alive apps. A keep-alive app of U0 should be
 *           dropped as a defensive path, neither restarted immediately nor
 *           registered into the need-restart set.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyStartKeepAliveProcess_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartKeepAliveProcess_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    // The mocked parameter switch drives every system parameter gate in this
    // target; force it on so the entry gate of NotifyStartKeepAliveProcess opens.
    const bool beforeValue = MyStatus::GetInstance().paramGetBoolParameter_;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    AppExecFwk::BundleInfo bundleInfo;
    // userId = uid / BASE_USER_RANGE = 0.
    bundleInfo.uid = 100;
    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    bundleInfos.emplace_back(bundleInfo);
    // ARRANGE: drop leftover foreground/need-restart state so that the assertion
    // below only reflects this test's ACT, regardless of execution order.
    AbilityRuntime::UserController::GetInstance().ClearUserId(0);
    std::vector<AppExecFwk::BundleInfo> preClean;
    preClean.emplace_back(bundleInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(preClean);
    abilityMs->NotifyStartKeepAliveProcess(bundleInfos, -1);

    std::vector<AppExecFwk::BundleInfo> verifyInfos;
    verifyInfos.emplace_back(bundleInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyInfos);
    // U0 is dropped as a defensive path, so the uid must NOT stay in the need-restart set.
    EXPECT_TRUE(verifyInfos.empty());
    MyStatus::GetInstance().paramGetBoolParameter_ = beforeValue;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartKeepAliveProcess_001 end");
}

/*
 * @tc.name: NotifyStartKeepAliveProcess_002
 * @tc.desc: keep-alive app of a non-U0/U1 background user should be registered
 *           into the need-restart set and replayed once on user switch.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, NotifyStartKeepAliveProcess_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartKeepAliveProcess_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    // The mocked parameter switch drives every system parameter gate in this
    // target; force it on so the entry gate of NotifyStartKeepAliveProcess opens.
    const bool beforeValue = MyStatus::GetInstance().paramGetBoolParameter_;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    AppExecFwk::BundleInfo bundleInfo;
    // userId = uid / BASE_USER_RANGE = 100, neither U0/U1 nor an active user.
    bundleInfo.uid = 20000100;
    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    bundleInfos.emplace_back(bundleInfo);
    // ARRANGE: drop leftover foreground-user state and need-restart registrations
    // so that the assertion below only reflects this test's ACT, regardless of
    // execution order.
    AbilityRuntime::UserController::GetInstance().ClearUserId(100);
    AbilityRuntime::UserController::GetInstance().ClearUserId(0);
    std::vector<AppExecFwk::BundleInfo> preClean;
    preClean.emplace_back(bundleInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(preClean);
    abilityMs->NotifyStartKeepAliveProcess(bundleInfos, -1);

    std::vector<AppExecFwk::BundleInfo> verifyInfos;
    verifyInfos.emplace_back(bundleInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyInfos);
    // The uid was registered for delayed restart and is consumed once here.
    EXPECT_EQ(verifyInfos.size(), static_cast<size_t>(1));

    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyInfos);
    // The registration is consumed, the second filter should erase it.
    EXPECT_TRUE(verifyInfos.empty());
    MyStatus::GetInstance().paramGetBoolParameter_ = beforeValue;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest NotifyStartKeepAliveProcess_002 end");
}

/*
 * @tc.name: ClassifyNeedRestartBundleInfos_001
 * @tc.desc: classify drops the user 0 app as a defensive path, collects the
 *           user 1 app and the active-user app, and registers a non-U0/U1
 *           background user app for delayed restart.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ClassifyNeedRestartBundleInfos_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ClassifyNeedRestartBundleInfos_001 start");
    AppExecFwk::BundleInfo u0Info;
    // userId = uid / BASE_USER_RANGE = 0.
    u0Info.uid = 100;
    AppExecFwk::BundleInfo u1Info;
    // userId = uid / BASE_USER_RANGE = 1.
    u1Info.uid = 200001;
    AppExecFwk::BundleInfo activeUserInfo;
    // userId = uid / BASE_USER_RANGE = 2, set as the foreground user below.
    activeUserInfo.uid = 400001;
    AppExecFwk::BundleInfo backgroundInfo;
    // userId = uid / BASE_USER_RANGE = 300, neither U0/U1 nor an active user.
    backgroundInfo.uid = 60000100;

    // ARRANGE: drop leftover foreground-user state and need-restart registrations
    // so that the assertions below only reflect this test's ACT, regardless of
    // execution order.
    AbilityRuntime::UserController::GetInstance().ClearUserId(2);
    std::vector<AppExecFwk::BundleInfo> preClean;
    preClean.emplace_back(backgroundInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(preClean);
    AbilityRuntime::UserController::GetInstance().SetForegroundUserId(2, 0);

    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    bundleInfos.emplace_back(u0Info);
    bundleInfos.emplace_back(u1Info);
    bundleInfos.emplace_back(activeUserInfo);
    bundleInfos.emplace_back(backgroundInfo);
    std::map<int32_t, std::vector<AppExecFwk::BundleInfo>> bundleInfosMap;
    std::vector<AppExecFwk::BundleInfo> bundleInfosForU1;
    KeepAliveProcessManager::GetInstance().ClassifyNeedRestartBundleInfos(bundleInfos, bundleInfosMap,
        bundleInfosForU1);

    // User 1 is collected for the app service extension restart.
    EXPECT_EQ(bundleInfosForU1.size(), static_cast<size_t>(1));
    EXPECT_EQ(bundleInfosForU1[0].uid, 200001);
    // The active-user app is collected per user for the main element restart.
    EXPECT_EQ(bundleInfosMap.size(), static_cast<size_t>(1));
    EXPECT_NE(bundleInfosMap.find(2), bundleInfosMap.end());
    EXPECT_EQ(bundleInfosMap[2].size(), static_cast<size_t>(1));
    EXPECT_EQ(bundleInfosMap[2][0].uid, 400001);

    std::vector<AppExecFwk::BundleInfo> verifyU0;
    verifyU0.emplace_back(u0Info);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyU0);
    // The user 0 app was not registered for delayed restart.
    EXPECT_TRUE(verifyU0.empty());

    std::vector<AppExecFwk::BundleInfo> verifyBackground;
    verifyBackground.emplace_back(backgroundInfo);
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyBackground);
    // The background user app was registered for delayed restart and is consumed once here.
    EXPECT_EQ(verifyBackground.size(), static_cast<size_t>(1));
    KeepAliveProcessManager::GetInstance().FilterNeedRestartKeepAliveBundleInfos(verifyBackground);
    // The registration is consumed, the second filter should erase it.
    EXPECT_TRUE(verifyBackground.empty());

    AbilityRuntime::UserController::GetInstance().ClearUserId(2);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFourteenthTest ClassifyNeedRestartBundleInfos_001 end");
}

namespace {
// Caller uid differing from the mocked IPCSkeleton calling uid (1) and from the target app uid,
// so the caller is never treated as the same app.
constexpr int32_t DIFFERENT_APP_CALLER_UID = 100;

AbilityRequest MakeAppServiceExtensionRequest()
{
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.visible = true;
    abilityRequest.abilityInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "AppServiceExtension";
    abilityRequest.abilityInfo.type = AbilityType::EXTENSION;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::APP_SERVICE;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.appInfo.accessTokenId = 1;
    abilityRequest.uid = DIFFERENT_APP_CALLER_UID;
    return abilityRequest;
}
} // namespace

/*
 * Feature: AbilityManagerService
 * Name: CheckCallAppServiceExtensionPermission_001
 * Function: CheckCallAppServiceExtensionPermission
 * SubFunction: NA
 * FunctionPoints: preliminary instrumentation for impact-scope collection - the
 * SA caller blanket-pass is kept for compatibility even when the target app
 * lacks PERMISSION_SUPPORT_APP_SERVICE_EXTENSION; such a launch is only
 * reported through the existing START_ABILITY_OTHER_EXTENSION event (callee
 * observable), and the final fix approach is decided from the data
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckCallAppServiceExtensionPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.permPermission_ = 0; // pass the service-extension caller check
    status.permIsSACallByTokenId_ = 1;
    status.atkVerifyAccessToken_ = -1; // target permission denied, bypass is exposed and reported
    AbilityRequest abilityRequest = MakeAppServiceExtensionRequest();
    EXPECT_EQ(abilityMs_->CheckCallAppServiceExtensionPermission(abilityRequest, nullptr, false), ERR_OK);
    status.permIsSACallByTokenId_ = -1;
    status.atkVerifyAccessToken_ = -1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallAppServiceExtensionPermission_002
 * Function: CheckCallAppServiceExtensionPermission
 * SubFunction: NA
 * FunctionPoints: SA caller is allowed when the target app holds
 * PERMISSION_SUPPORT_APP_SERVICE_EXTENSION
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckCallAppServiceExtensionPermission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.permPermission_ = 0;
    status.permIsSACallByTokenId_ = 1;
    status.atkVerifyAccessToken_ = 0; // PERMISSION_GRANTED
    AbilityRequest abilityRequest = MakeAppServiceExtensionRequest();
    EXPECT_EQ(abilityMs_->CheckCallAppServiceExtensionPermission(abilityRequest, nullptr, false), ERR_OK);
    status.permIsSACallByTokenId_ = -1;
    status.atkVerifyAccessToken_ = -1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallAppServiceExtensionPermission_003
 * Function: CheckCallAppServiceExtensionPermission
 * SubFunction: NA
 * FunctionPoints: non-SA caller outside the appIdentifierAllowList is rejected on start
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckCallAppServiceExtensionPermission_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.permPermission_ = 0;
    status.permIsSACallByTokenId_ = 0;
    status.atkVerifyAccessToken_ = 0;
    AbilityRequest abilityRequest = MakeAppServiceExtensionRequest();
    EXPECT_EQ(abilityMs_->CheckCallAppServiceExtensionPermission(abilityRequest, nullptr, false),
        ERR_TARGET_NOT_IN_APP_IDENTIFIER_ALLOW_LIST);
    status.permIsSACallByTokenId_ = -1;
    status.atkVerifyAccessToken_ = -1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallAppServiceExtensionPermission_004
 * Function: CheckCallAppServiceExtensionPermission
 * SubFunction: NA
 * FunctionPoints: non-SA caller outside the appIdentifierAllowList gets
 * ERR_TARGET_NOT_STARTED on connect
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckCallAppServiceExtensionPermission_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.permPermission_ = 0;
    status.permIsSACallByTokenId_ = 0;
    status.atkVerifyAccessToken_ = 0;
    AbilityRequest abilityRequest = MakeAppServiceExtensionRequest();
    EXPECT_EQ(abilityMs_->CheckCallAppServiceExtensionPermission(abilityRequest, nullptr, true),
        ERR_TARGET_NOT_STARTED);
    status.permIsSACallByTokenId_ = -1;
    status.atkVerifyAccessToken_ = -1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckCallAppServiceExtensionPermission_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckSkillCrossUserPermission_001
 * Function: CheckSkillCrossUserPermission
 * SubFunction: NA
 * FunctionPoints: Skill cross-user permission gate and multi-user concurrency
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, CheckSkillCrossUserPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckSkillCrossUserPermission_001 start");
    auto skillMgr = DelayedSingleton<SkillExecuteManager>::GetInstance();
    EXPECT_NE(skillMgr, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    // climgr runs as the aimgr SA (uid 3092).
    constexpr int32_t climgrUid = 3092;
    constexpr int32_t callerUser = 100;
    constexpr int32_t targetUser = 101;
    constexpr uint32_t callerToken = 1;
    userController.ClearDisplayId(0);

    // A direct (non-climgr) caller must not be able to pick the target user.
    status.ipcGetCallingUid_ = 12345;
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(targetUser, callerUser, callerToken),
        CHECK_PERMISSION_FAILED);

    status.ipcGetCallingUid_ = climgrUid;
    // Targets that never need a cross-user permission: invalid, U0/U1 and the caller's own user.
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(INVALID_USER_ID, callerUser, callerToken), ERR_OK);
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(U0_USER_ID, callerUser, callerToken), ERR_OK);
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(U1_USER_ID, callerUser, callerToken), ERR_OK);
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(callerUser, callerUser, callerToken), ERR_OK);

    // Cross user without INTERACT: denied even for a foreground target.
    userController.SetForegroundUserId(targetUser, 0);
    status.permPermission_ = 0;
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(targetUser, callerUser, callerToken),
        CHECK_PERMISSION_FAILED);

    // Cross user with INTERACT but a background target: rejected by the concurrency policy.
    status.permPermission_ = 1;
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(callerUser, 0);
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(targetUser, callerUser, callerToken), ERR_CROSS_USER);

    // Cross user with INTERACT and a foreground target: allowed.
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(targetUser, 0);
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(targetUser, callerUser, callerToken), ERR_OK);

    // A U0/U1 caller may target the foreground user without INTERACT.
    status.permPermission_ = 0;
    EXPECT_EQ(skillMgr->CheckSkillCrossUserPermission(targetUser, U0_USER_ID, callerToken), ERR_OK);

    userController.ClearDisplayId(0);
    status.permPermission_ = 1;
    status.ipcGetCallingUid_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest CheckSkillCrossUserPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_UserId_001
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Target userId range validation and legacy fallback
 */
HWTEST_F(AbilityManagerServiceFourteenthTest, ExecuteInAppSkillWithTokenId_UserId_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest ExecuteInAppSkillWithTokenId_UserId_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    status.ipcGetCallingUid_ = 3092;

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";

    // Out-of-range target users are rejected before the skill query.
    request.userId = -5;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_INVALID_VALUE);
    request.userId = BASE_USER_RANGE;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_INVALID_VALUE);

    // -1 keeps the legacy behavior and a valid same-user target passes the cross-user gate;
    // both then fail on the unknown bundle.
    request.userId = INVALID_USER_ID;
    EXPECT_NE(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_OK);
    request.userId = 100;
    EXPECT_NE(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_OK);

    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFourteenthTest ExecuteInAppSkillWithTokenId_UserId_001 end");
}

} // namespace AAFwk
} // namespace OHOS
