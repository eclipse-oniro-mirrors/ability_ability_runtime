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
#include <cstdint>
#include <memory>

#include <gtest/gtest.h>
#include "ability_manager_errors.h"
#include "ability_manager_service.h"
#include "hilog_tag_wrapper.h"
#include "mock_my_status.h"
#include "user_controller/user_controller.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace AAFwk {
class AbilityManagerSkillTargetUserTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override {}
    void TearDown() override {}
};

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_CallerU0U1Foreground_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Non-SA callers are rejected up front; U0/U1 callers with a foreground
 * target pass the cross-user gate and non-foreground targets hit the concurrency policy
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_CallerU0U1Foreground_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_CallerU0U1Foreground_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = U0_USER_ID;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 0;
    userController.ClearDisplayId(0);

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";
    request.userId = 101;

    // A non-SA direct caller is rejected before any token or bundle query (anti-enumeration).
    userController.SetForegroundUserId(101, 0);
    status.atkHapTokenInfo_.userID = U0_USER_ID;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);

    // A U0/U1 caller with a foreground target passes the gate and then fails on the unknown bundle.
    status.permPermission_ = 1;
    userController.SetForegroundUserId(101, 0);
    status.atkHapTokenInfo_.userID = U0_USER_ID;
    auto ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);
    status.atkHapTokenInfo_.userID = U1_USER_ID;
    ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);

    // A U0/U1 caller with a non-foreground target is rejected by the concurrency policy.
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(100, 0);
    status.atkHapTokenInfo_.userID = U0_USER_ID;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_CROSS_USER);
    status.atkHapTokenInfo_.userID = U1_USER_ID;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_CROSS_USER);

    userController.ClearDisplayId(0);
    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_CallerU0U1Foreground_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_NonClimgrAndExempt_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Non-SA callers are rejected up front; non-climgr callers are rejected
 * before target exemptions and the same-user short-circuit
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_NonClimgrAndExempt_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_NonClimgrAndExempt_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    userController.ClearDisplayId(0);

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";

    // A non-SA direct caller is rejected before any token or bundle query (anti-enumeration).
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 0;
    request.userId = 101;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);

    // Non-climgr caller is rejected before target exemptions and the same-user short-circuit.
    status.ipcGetCallingUid_ = 12345;
    status.permPermission_ = 1;
    request.userId = 101;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), CHECK_PERMISSION_FAILED);
    request.userId = U0_USER_ID;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), CHECK_PERMISSION_FAILED);
    request.userId = 100;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), CHECK_PERMISSION_FAILED);

    // A U0/U1 target or the same-user target passes the gate and then fails on the unknown bundle.
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 1;
    for (int32_t targetUser : {U0_USER_ID, U1_USER_ID, 100}) {
        request.userId = targetUser;
        auto ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
        EXPECT_NE(ret, ERR_OK);
        EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
        EXPECT_NE(ret, ERR_CROSS_USER);
    }

    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_NonClimgrAndExempt_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_InteractAndConcurrency_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Non-SA callers are rejected up front; cross-user callers need INTERACT
 * and a target satisfying the concurrency policy
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_InteractAndConcurrency_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_InteractAndConcurrency_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    status.ipcGetCallingUid_ = 3092;
    userController.ClearDisplayId(0);

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";
    request.userId = 101;

    // A non-SA direct caller is rejected before any token or bundle query (anti-enumeration).
    status.permPermission_ = 0;
    userController.SetForegroundUserId(101, 0);
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);

    // With INTERACT, a foreground target passes and a non-foreground target hits the concurrency policy.
    status.permPermission_ = 1;
    userController.SetForegroundUserId(101, 0);
    auto ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(100, 0);
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_CROSS_USER);

    userController.ClearDisplayId(0);
    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_InteractAndConcurrency_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_UserId_Denied_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Non-SA callers are rejected up front; non-climgr callers and
 * cross-user callers without INTERACT are denied
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_UserId_Denied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Denied_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";
    request.userId = 101;

    // A non-climgr caller is rejected even for an exempt target user.
    status.ipcGetCallingUid_ = 12345;
    status.permPermission_ = 1;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), CHECK_PERMISSION_FAILED);
    request.userId = U0_USER_ID;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), CHECK_PERMISSION_FAILED);

    // A non-SA climgr call is rejected before any token or bundle query (anti-enumeration).
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 0;
    request.userId = 101;
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(101, 0);
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(100, 0);
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);

    userController.ClearDisplayId(0);
    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Denied_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_UserId_Bypass_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Exempt targets, same-user target and legacy -1 bypass the cross-user gate
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_UserId_Bypass_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Bypass_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";

    // U0/U1 targets and the same-user target pass the gate without INTERACT.
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 1;
    for (int32_t targetUser : {U0_USER_ID, U1_USER_ID, 100}) {
        request.userId = targetUser;
        auto ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
        EXPECT_NE(ret, ERR_OK);
        EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
        EXPECT_NE(ret, ERR_CROSS_USER);
    }

    // Legacy -1 does not invoke the cross-user gate, so a non-climgr uid is not rejected.
    status.ipcGetCallingUid_ = 12345;
    request.userId = INVALID_USER_ID;
    auto ret = abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);

    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Bypass_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInAppSkillWithTokenId_UserId_Bounds_0100
 * Function: ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: Target user range is enforced before the cross-user permission gate
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, ExecuteInAppSkillWithTokenId_UserId_Bounds_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Bounds_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 1;

    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = 1;
    request.bundleName = "com.example.not.exist";
    request.moduleName = "entry";
    request.skillName = "demoSkill";

    // Out-of-range target users are rejected before the cross-user gate.
    request.userId = INVALID_USER_ID - 1;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_INVALID_VALUE);
    request.userId = BASE_USER_RANGE;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_INVALID_VALUE);

    // The max valid target passes the range check; a non-SA caller is rejected up front
    // before the range check and the cross-user gate (anti-enumeration).
    status.permPermission_ = 0;
    request.userId = BASE_USER_RANGE - 1;
    EXPECT_EQ(abilityMs_->ExecuteInAppSkillWithTokenId(request, nullptr), ERR_NOT_SYSTEM_APP);

    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest ExecuteInAppSkillWithTokenId_UserId_Bounds_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QuerySkillType_TargetUserGate_0100
 * Function: QuerySkillType
 * SubFunction: NA
 * FunctionPoints: Target-user query requires climgr caller and applies the cross-user gate
 */
HWTEST_F(AbilityManagerSkillTargetUserTest, QuerySkillType_TargetUserGate_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest QuerySkillType_TargetUserGate_0100 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto &status = MyStatus::GetInstance();
    auto &userController = AbilityRuntime::UserController::GetInstance();
    status.atkGetHapTokenInfo_ = 0;
    status.atkHapTokenInfo_.userID = 100;
    status.atkHapTokenInfo_.bundleName = "com.example.skill.host";
    status.ipcGetCallingUid_ = 12345;
    status.permPermission_ = 1;
    int32_t skillType = -1;

    EXPECT_EQ(abilityMs_->QuerySkillType("bundle", "module", "skill", BASE_USER_RANGE, 1, skillType),
        ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->QuerySkillType("bundle", "module", "skill", 101, 1, skillType),
        CHECK_PERMISSION_FAILED);

    status.ipcGetCallingUid_ = 3092;
    status.permPermission_ = 0;
    EXPECT_EQ(abilityMs_->QuerySkillType("bundle", "module", "skill", 101, 1, skillType),
        CHECK_PERMISSION_FAILED);

    status.permPermission_ = 1;
    userController.ClearDisplayId(0);
    userController.SetForegroundUserId(100, 0);
    EXPECT_EQ(abilityMs_->QuerySkillType("bundle", "module", "skill", 101, 1, skillType), ERR_CROSS_USER);

    auto ret = abilityMs_->QuerySkillType("bundle", "module", "skill", 100, 1, skillType);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);

    status.ipcGetCallingUid_ = 1;
    EXPECT_EQ(abilityMs_->QuerySkillType("bundle", "module", "skill", INVALID_USER_ID, 0, skillType),
        CHECK_PERMISSION_FAILED);

    status.ipcGetCallingUid_ = 3092;
    ret = abilityMs_->QuerySkillType("bundle", "module", "skill", INVALID_USER_ID, 1, skillType);
    EXPECT_NE(ret, ERR_OK);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_NE(ret, ERR_CROSS_USER);

    userController.ClearDisplayId(0);
    status.atkGetHapTokenInfo_ = -1;
    status.ipcGetCallingUid_ = 1;
    status.permPermission_ = 1;
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerSkillTargetUserTest QuerySkillType_TargetUserGate_0100 end");
}
} // namespace AAFwk
} // namespace OHOS
