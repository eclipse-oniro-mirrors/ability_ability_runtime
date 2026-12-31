/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

#include <deque>
#include <functional>
#include <queue>
#include <utility>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "mock_my_flag.h"
#include "mock_task_handler_wrap.h"
#include "server_constant.h"

#include "direct_boot_test_support.h"
#include "ffrt.h"

#define private public
#define protected public
#include "ability_auto_startup_data_manager.h"
#include "ability_auto_startup_service.h"
#include "ability_manager_event_subscriber.h"
#include "ability_manager_service.h"
#include "sub_managers_helper.h"
#include "ui_ability_lifecycle_manager.h"
#include "ability_connect_manager.h"
#include "utils/update_caller_info_util.h"
#include "ui_extension_ability_manager.h"
#include "common_extension_manager.h"
#include "ability_connection.h"
#include "ability_scheduler.h"
#include "ability_start_setting.h"
#include "skill/skill_execute_param.h"
#include "app_utils.h"
#include "bundle_mgr_helper.h"
#include "recovery_param.h"
#undef private
#undef protected
#include "ability_manager_errors.h"
#include "ability_config.h"
#include "connection_observer_errors.h"
#include "appexecfwk_errors.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent_execute_manager.h"
#include "insight_intent_execute_param.h"
#include "mock_ability_connect_callback.h"
#include "mock_ability_controller.h"
#include "mock_ability_manager_collaborator.h"
#include "mock_ability_token.h"
#include "mock_app_debug_listener_stub.h"
#include "mock_prepare_terminate_callback.h"
#include "mock_sa_call.h"
#include "scene_board_judgement.h"
#include "session/host/include/session.h"
#include "start_ability_utils.h"
#include "string_wrapper.h"
#include "utils/window_options_utils.h"
#include "sandbox_clone_params.h"
#include "global_constant.h"
#include "app_mgr_stub.h"
#include "mock_app_mgr_service.h"
#include "mock_bundle_manager_service.h"
#include "interceptor/ability_interceptor_executer.h"
#include "utils/ability_permission_util.h"
#include "pending_want_record.h"
#include "want_sender_interface.h"
#include "user_controller/user_controller.h"

#define private public
#include "utils/app_mgr_util.h"
#undef private

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AppExecFwk;
using namespace OHOS::AbilityRuntime;
using OHOS::AppExecFwk::AbilityType;
using OHOS::AppExecFwk::ExtensionAbilityType;
namespace OHOS {
namespace AAFwk {
void SetLocalDebugOtherAppsCall(bool value);
void SetCustomSandboxCall(bool value);
namespace {
const int32_t USER_ID_U100 = 100;
const int32_t APP_MEMORY_SIZE = 512;
const std::string COMPONENT_STARTUP_NEW_RULES = "component.startup.newRules";
}  // namespace
namespace {
constexpr int32_t OTHER_USER = 101;
constexpr uint64_t OTHER_DISPLAY = 1;
constexpr size_t MAX_TEST_TASKS = 64;
constexpr int32_t TEST_RETRY_COUNT = 2;
using UserLockStatus = UserController::UserLockStatus;

class RootSceneToken : public IRemoteStub<IAbilityToken> {};

class RecordingAbilityManager : public AbilityManagerService {
public:
    int StartAbility(const Want &want, int32_t userId, int requestCode, uint64_t specifiedFullTokenId) override
    {
        launched.push_back(want.GetElement().GetBundleName());
        launchUsers.push_back(userId);
        return failedBundle == launched.back() ? INNER_ERR : ERR_OK;
    }

    std::vector<std::string> launched;
    std::vector<int32_t> launchUsers;
    std::string failedBundle;
};

class StartAbilityFlagInterceptor : public IAbilityInterceptor {
public:
    struct RecordedParam {
        bool isDirectBootStartup;
        int32_t requestCode;
        int32_t userId;
    };

    ErrCode DoProcess(AbilityInterceptorParam &param) override
    {
        params.push_back({param.isDirectBootStartup, param.requestCode, param.userId});
        return handler ? handler(param) : ERR_BLOCK_START_FIRST_BOOT_SCREEN_UNLOCK;
    }

    std::function<ErrCode(AbilityInterceptorParam &)> handler;
    std::vector<RecordedParam> params;
};

class StartAbilityFlagTestContext {
public:
    explicit StartAbilityFlagTestContext(
        std::shared_ptr<AbilityManagerService> abilityManager = std::make_shared<AbilityManagerService>())
        : oldBundleMgr_(DelayedSingleton<BundleMgrHelper>::GetInstance()->bundleMgr_),
          oldFlag_(MyFlag::flag_),
          oldAnimationLoaded_(AppUtils::GetInstance().isStartOptionsWithAnimation_.isLoaded),
          oldAnimationValue_(AppUtils::GetInstance().isStartOptionsWithAnimation_.value),
          selfStartGuard_(IPCSkeleton::GetCallingPid(), 0)
    {
        MyFlag::flag_ = MyFlag::IS_SA_CALL;
        auto &animation = AppUtils::GetInstance().isStartOptionsWithAnimation_;
        animation.isLoaded = true;
        animation.value = true;
        sptr<NiceMock<MockBundleManagerService>> bundleMgr = new NiceMock<MockBundleManagerService>();
        ON_CALL(*bundleMgr, QueryAbilityInfo(_, _, _, _))
            .WillByDefault([](const Want &want, int32_t, int32_t userId, AbilityInfo &abilityInfo) {
                abilityInfo.name = want.GetAbilityNameRef();
                abilityInfo.bundleName = want.GetBundleNameRef();
                abilityInfo.moduleName = "entry";
                abilityInfo.type = AbilityType::PAGE;
                abilityInfo.visible = true;
                abilityInfo.applicationInfo.name = abilityInfo.bundleName;
                abilityInfo.applicationInfo.bundleName = abilityInfo.bundleName;
                abilityInfo.applicationInfo.uid = userId * AppExecFwk::Constants::BASE_USER_RANGE;
                return true;
            });
        DelayedSingleton<BundleMgrHelper>::GetInstance()->bundleMgr_ = bundleMgr;
        abilityManager_ = std::move(abilityManager);
        interceptor_ = std::make_shared<StartAbilityFlagInterceptor>();
        abilityManager_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
        abilityManager_->interceptorExecuter_->AddInterceptor("startAbilityFlag", interceptor_);
        want_.SetElementName("com.example.directboot", "MainAbility");
    }

    ~StartAbilityFlagTestContext()
    {
        abilityManager_.reset();
        DelayedSingleton<BundleMgrHelper>::GetInstance()->bundleMgr_ = oldBundleMgr_;
        MyFlag::flag_ = oldFlag_;
        auto &animation = AppUtils::GetInstance().isStartOptionsWithAnimation_;
        animation.isLoaded = oldAnimationLoaded_;
        animation.value = oldAnimationValue_;
    }

    std::shared_ptr<AbilityManagerService> abilityManager_;
    std::shared_ptr<StartAbilityFlagInterceptor> interceptor_;
    Want want_;

private:
    sptr<IBundleMgr> oldBundleMgr_;
    int oldFlag_;
    bool oldAnimationLoaded_;
    bool oldAnimationValue_;
    StartSelfUIAbilityRecordGuard selfStartGuard_;
};

class HiddenStartWithoutStatusBarContext {
public:
    HiddenStartWithoutStatusBarContext()
        : abilityManager_(DelayedSingleton<AbilityManagerService>::GetInstance()),
          oldSubManagersHelper_(abilityManager_->subManagersHelper_)
    {
        abilityManager_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    }

    ~HiddenStartWithoutStatusBarContext()
    {
        abilityManager_->subManagersHelper_ = oldSubManagersHelper_;
    }

private:
    std::shared_ptr<AbilityManagerService> abilityManager_;
    std::shared_ptr<SubManagersHelper> oldSubManagersHelper_;
};
} // namespace

class DirectBootTestContext : public DirectBootServiceTestContext {
public:
    DirectBootTestContext()
    {
        auto &controller = UserController::GetInstance();
        oldStatus_ = controller.GetUserLockStatus(DIRECT_BOOT_TEST_USER);
        oldOtherStatus_ = controller.GetUserLockStatus(OTHER_USER);
        oldForeground_ = controller.GetForegroundUserId(ServerConstant::DEFAULT_DISPLAY_ID);
        oldOtherDisplayExists_ = controller.IsExistDisplayId(OTHER_DISPLAY);
        oldOtherForeground_ = controller.GetForegroundUserId(OTHER_DISPLAY);
        controller.DeleteUserLockStatus(DIRECT_BOOT_TEST_USER);
        controller.DeleteUserLockStatus(OTHER_USER);
        controller.SetUserLockStatus(DIRECT_BOOT_TEST_USER, UserLockStatus::USER_LOCKED);
        controller.SetUserLockStatus(OTHER_USER, UserLockStatus::USER_LOCKED);
        controller.SetForegroundUserId(DIRECT_BOOT_TEST_USER, ServerConstant::DEFAULT_DISPLAY_ID);
        controller.SetForegroundUserId(OTHER_USER, OTHER_DISPLAY);
        Rosen::SessionInfo sessionInfo;
        sptr<Rosen::ISession> session = new Rosen::Session(sessionInfo);
        rootSession_ = session->AsObject();
        abilityManager_ = std::make_shared<RecordingAbilityManager>();
        startAbilityContext_ = std::make_unique<StartAbilityFlagTestContext>(abilityManager_);
        startAbilityContext_->abilityManager_.reset();
        std::weak_ptr<RecordingAbilityManager> manager = abilityManager_;
        startAbilityContext_->interceptor_->handler = [manager](AbilityInterceptorParam &param) {
            EXPECT_TRUE(param.isDirectBootStartup);
            auto abilityManager = manager.lock();
            return abilityManager ? abilityManager->StartAbility(param.want, param.userId, param.requestCode, 0) :
                ERR_INVALID_VALUE;
        };
        abilityManager_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
        for (int32_t userId : {0, DIRECT_BOOT_TEST_USER, OTHER_USER}) {
            auto uiManager = std::make_shared<UIAbilityLifecycleManager>(userId);
            uiManager->rootSceneSession_ = rootSession_;
            abilityManager_->subManagersHelper_->uiAbilityManagers_[userId] = uiManager;
        }
        abilityManager_->abilityAutoStartupService_ = service_;
        handler_ = std::make_shared<NiceMock<AppExecFwk::MockTaskHandlerWrap>>();
        ON_CALL(*handler_, SubmitTaskInner(_, _)).WillByDefault(
            [this](std::function<void()> &&task, const TaskAttribute &) {
                tasks_.push_back(std::move(task));
                return std::shared_ptr<InnerTaskHandle>();
            });
        abilityManager_->taskHandler_ = handler_;
        auto &events = AbilityEventMapManager::GetInstance();
        oldPending_ = events.IsPendingUser(DIRECT_BOOT_TEST_USER);
        events.RemovePendingUserId(DIRECT_BOOT_TEST_USER);
    }

    ~DirectBootTestContext()
    {
        tasks_.clear();
        ffrt::wait();
        abilityManager_.reset();
        startAbilityContext_.reset();
        handler_.reset();
        auto &controller = UserController::GetInstance();
        RestoreStatus(DIRECT_BOOT_TEST_USER, oldStatus_);
        RestoreStatus(OTHER_USER, oldOtherStatus_);
        controller.SetForegroundUserId(oldForeground_, ServerConstant::DEFAULT_DISPLAY_ID);
        if (oldOtherDisplayExists_) {
            controller.SetForegroundUserId(oldOtherForeground_, OTHER_DISPLAY);
        } else {
            controller.ClearDisplayId(OTHER_DISPLAY);
        }
        auto &events = AbilityEventMapManager::GetInstance();
        events.RemovePendingUserId(DIRECT_BOOT_TEST_USER);
        if (oldPending_) {
            events.AddPendingUserId(DIRECT_BOOT_TEST_USER);
        }
    }

public:
    void RestoreStatus(int32_t userId, UserLockStatus status)
    {
        auto &controller = UserController::GetInstance();
        controller.DeleteUserLockStatus(userId);
        if (status != UserLockStatus::USER_LOCK_STATUS_BUTT) {
            controller.SetUserLockStatus(userId, status);
        }
    }

    void DrainTasks()
    {
        size_t count = 0;
        while (!tasks_.empty() && count++ < MAX_TEST_TASKS) {
            auto task = std::move(tasks_.front());
            tasks_.pop_front();
            task();
        }
        EXPECT_TRUE(tasks_.empty()) << "startup queue did not terminate";
    }

    void StartQueue(const std::vector<AutoStartupInfo> &infos)
    {
        std::queue<AutoStartupInfo> queue;
        for (const auto &info : infos) {
            queue.push(info);
        }
        abilityManager_->StartAutoStartupApps(std::move(queue), DIRECT_BOOT_TEST_USER);
    }

    void PrepareSceneBoard()
    {
        int32_t userId = GetDirectBootTestState().callingUid / AppExecFwk::Constants::BASE_USER_RANGE;
        auto connect = std::make_shared<CommonExtensionManager>(userId);
        connect->sceneBoardTokenId_ = DIRECT_BOOT_TEST_CALLER_TOKEN;
        abilityManager_->subManagersHelper_->commonExtensionManagers_[userId] = connect;
    }

    sptr<IRemoteObject> rootSession_;
    std::shared_ptr<RecordingAbilityManager> abilityManager_;
    std::shared_ptr<NiceMock<AppExecFwk::MockTaskHandlerWrap>> handler_;
    std::deque<std::function<void()>> tasks_;
    UserLockStatus oldStatus_;
    UserLockStatus oldOtherStatus_;
    int32_t oldForeground_ = 0;
    int32_t oldOtherForeground_ = 0;
    bool oldOtherDisplayExists_ = false;
    bool oldPending_ = false;
    std::unique_ptr<StartAbilityFlagTestContext> startAbilityContext_;
};

class AbilityManagerServiceFirstTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    std::shared_ptr<AbilityRecord> MockAbilityRecord(AbilityType);
    sptr<Token> MockToken(AbilityType);
    sptr<SessionInfo> MockSessionInfo(int32_t persistentId);

public:
    AbilityRequest abilityRequest_{};
    Want want_{};
};

std::shared_ptr<AbilityRecord> AbilityManagerServiceFirstTest::MockAbilityRecord(AbilityType abilityType)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = abilityType;
    return AbilityRecord::CreateAbilityRecord(abilityRequest);
}

sptr<Token> AbilityManagerServiceFirstTest::MockToken(AbilityType abilityType)
{
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(abilityType);
    if (!abilityRecord) {
        return nullptr;
    }
    return abilityRecord->GetToken();
}

sptr<SessionInfo> AbilityManagerServiceFirstTest::MockSessionInfo(int32_t persistentId)
{
    sptr<SessionInfo> sessionInfo = new (std::nothrow) SessionInfo();
    if (!sessionInfo) {
        TAG_LOGE(AAFwkTag::TEST, "sessionInfo is nullptr");
        return nullptr;
    }
    sessionInfo->persistentId = persistentId;
    return sessionInfo;
}

void AbilityManagerServiceFirstTest::SetUpTestCase() {}

void AbilityManagerServiceFirstTest::TearDownTestCase() {}

void AbilityManagerServiceFirstTest::SetUp() {}

void AbilityManagerServiceFirstTest::TearDown() {}

/*
 * Feature: AbilityManagerService
 * Function: StartExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartExtensionAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartExtensionAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    auto ret = abilityMs_->StartExtensionAbility(want, nullptr, 0, ExtensionAbilityType::SERVICE);
    EXPECT_EQ(ret, CHECK_PERMISSION_FAILED);

    ret = abilityMs_->StartExtensionAbility(want, MockToken(AbilityType::PAGE), 100, ExtensionAbilityType::SERVICE);
    EXPECT_EQ(ret, CHECK_PERMISSION_FAILED);

    ret = abilityMs_->StartExtensionAbility(want, MockToken(AbilityType::PAGE), -1, ExtensionAbilityType::SERVICE);
    EXPECT_EQ(ret, CHECK_PERMISSION_FAILED);

    ret = abilityMs_->StartExtensionAbility(want, nullptr, 100, ExtensionAbilityType::SERVICE);
    EXPECT_EQ(ret, CHECK_PERMISSION_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckOptExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckOptExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckOptExtensionAbility_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckOptExtensionAbility_001 start");
    abilityRequest_.abilityInfo.type = AbilityType::PAGE;
    auto ret = abilityMs_->CheckOptExtensionAbility(want_, abilityRequest_, 100, ExtensionAbilityType::FORM);
    EXPECT_EQ(ret, ERR_WRONG_INTERFACE_CALL);

    abilityRequest_.abilityInfo.type = AbilityType::EXTENSION;
    abilityRequest_.abilityInfo.extensionAbilityType = ExtensionAbilityType::SERVICE;
    ret = abilityMs_->CheckOptExtensionAbility(want_, abilityRequest_, 100, ExtensionAbilityType::FORM);
    EXPECT_EQ(ret, ERR_WRONG_INTERFACE_CALL);

    abilityRequest_.abilityInfo.type = AbilityType::EXTENSION;
    abilityRequest_.abilityInfo.extensionAbilityType = ExtensionAbilityType::SERVICE;
    MyFlag::flag_ = 0;
    abilityMs_->CheckOptExtensionAbility(want_, abilityRequest_, 100, ExtensionAbilityType::SERVICE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckOptExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckCallAbilityPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallAbilityPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckCallAbilityPermission_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_001 start");
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::APP_SERVICE;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    Want want;
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    AbilityRequest abilityRequest;
    abilityRequest.callerToken = abilityRecord->GetToken();
    EXPECT_TRUE(abilityMs_->startUpNewRule_);
    abilityMs_->startUpNewRule_ = false;
    abilityRequest.abilityInfo.visible = true;
    MyFlag::flag_ = CHECK_PERMISSION_FAILED;
    EXPECT_EQ(abilityMs_->CheckCallAbilityPermission(abilityRequest, false), CHECK_PERMISSION_FAILED);

    abilityMs_->startUpNewRule_ = true;
    MyFlag::flag_ = CHECK_PERMISSION_FAILED;
    EXPECT_EQ(abilityMs_->CheckCallAbilityPermission(abilityRequest, false), CHECK_PERMISSION_FAILED);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckCallServicePermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallServicePermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckCallServicePermission_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallServicePermission_001 start");
    AbilityRequest request;
    abilityMs_->startUpNewRule_ = false;
    EXPECT_FALSE(abilityMs_->startUpNewRule_);
    request.abilityInfo.visible = true;
    // IsShellCall
    MyFlag::flag_ = 2;
    EXPECT_EQ(abilityMs_->CheckCallServicePermission(request), ERR_OK);

    abilityMs_->startUpNewRule_ = true;
    request.abilityInfo.isStageBasedModel = false;
    EXPECT_EQ(abilityMs_->CheckCallServicePermission(request), ERR_OK);

    request.abilityInfo.isStageBasedModel = true;
    request.abilityInfo.extensionAbilityType = ExtensionAbilityType::SERVICE;
    EXPECT_EQ(abilityMs_->CheckCallServicePermission(request), ERR_OK);

    request.abilityInfo.extensionAbilityType = ExtensionAbilityType::DATASHARE;
    EXPECT_EQ(abilityMs_->CheckCallServicePermission(request), ERR_OK);

    request.abilityInfo.extensionAbilityType = ExtensionAbilityType::FILESHARE;
    EXPECT_EQ(abilityMs_->CheckCallServicePermission(request), ERR_OK);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallServicePermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckStartByCallPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckStartByCallPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStartByCallPermission_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckStartByCallPermission_002 start");
    abilityRequest_.abilityInfo.type = AbilityType::PAGE;
    // IsShellCall
    MyFlag::flag_ = 2;
    EXPECT_EQ(abilityMs_->CheckStartByCallPermission(abilityRequest_), ERR_OK);

    abilityRequest_.abilityInfo.type = AbilityType::DATA;
    EXPECT_EQ(abilityMs_->CheckStartByCallPermission(abilityRequest_), RESOLVE_CALL_ABILITY_TYPE_ERR);
    MyFlag::flag_ = 0;

    abilityRequest_.abilityInfo.type = AbilityType::PAGE;
    MyFlag::isWithNative_ = true;
    EXPECT_EQ(abilityMs_->CheckStartByCallPermission(abilityRequest_), RESOLVE_CALL_ABILITY_TYPE_ERR);
    MyFlag::isWithNative_ = false;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckStartByCallPermission_002 end");
}

#ifdef WITH_DLP
/*
 * Feature: AbilityManagerService
 * Function: GetDlpConnectionInfos
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetDlpConnectionInfos
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetDlpConnectionInfos_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetDlpConnectionInfos_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    std::vector<AbilityRuntime::DlpConnectionInfo> infos;
    EXPECT_EQ(abilityMs_->GetDlpConnectionInfos(infos), CHECK_PERMISSION_FAILED);

    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->GetDlpConnectionInfos(infos), ERR_OK);

    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetDlpConnectionInfos_001 end");
}
#endif // WITH_DLP

/*
 * Feature: AbilityManagerService
 * Function: KillProcessForPermissionUpdate
 * SubFunction: NA
 * FunctionPoints: no PERMISSION_KILL_APP_PROCESSES permission
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillProcessForPermissionUpdate_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFirstTest KillProcessForPermissionUpdate_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    uint32_t accessTokenId = 1;
    EXPECT_EQ(abilityMs_->KillProcessForPermissionUpdate(accessTokenId), ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFirstTest KillProcessForPermissionUpdate_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillProcessForPermissionUpdate
 * SubFunction: NA
 * FunctionPoints: has PERMISSION_KILL_APP_PROCESSES permission
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillProcessForPermissionUpdate_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceFirstTest KillProcessForPermissionUpdate_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_NE(abilityMs_, nullptr);
    uint32_t accessTokenId = 1;
    AAFwk::IsMockSaCall::IsMockKillAppProcessesPermission();
    TAG_LOGI(AAFwkTag::TEST, "MockKillAppProcessesPermission");
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->KillProcessForPermissionUpdate(accessTokenId), ERR_OK);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcessForPermissionUpdate_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSnapshotHandler
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSnapshotHandler
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterSnapshotHandler_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RegisterSnapshotHandler_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_EQ(abilityMs_->RegisterSnapshotHandler(nullptr), CHECK_PERMISSION_FAILED);

    auto temp = abilityMs_->subManagersHelper_->currentMissionListManager_;
    abilityMs_->subManagersHelper_->currentMissionListManager_.reset();
    EXPECT_EQ(abilityMs_->RegisterSnapshotHandler(nullptr), CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RegisterSnapshotHandler_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetMissionSnapshot
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionSnapshot
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetMissionSnapshot_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionSnapshot_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    MissionSnapshot missionSnapshot;
    EXPECT_EQ(abilityMs_->GetMissionSnapshot("", 1, missionSnapshot, true), CHECK_PERMISSION_FAILED);

    MyFlag::flag_ = 1;
    auto temp = abilityMs_->subManagersHelper_->currentMissionListManager_;
    abilityMs_->subManagersHelper_->currentMissionListManager_.reset();
    EXPECT_EQ(abilityMs_->GetMissionSnapshot("", 1, missionSnapshot, true), INNER_ERR);
    abilityMs_->subManagersHelper_->currentMissionListManager_ = temp;

    EXPECT_EQ(abilityMs_->GetMissionSnapshot("", 1, missionSnapshot, true), INNER_ERR);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionSnapshot_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: SetAbilityController
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetAbilityController
 */
HWTEST_F(AbilityManagerServiceFirstTest, SetAbilityController_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest SetAbilityController_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->SetAbilityController(nullptr, true), CHECK_PERMISSION_FAILED);

    auto temp1 = abilityMs_->abilityController_;
    auto temp2 = abilityMs_->controllerIsAStabilityTest_;
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->SetAbilityController(nullptr, true), ERR_OK);
    abilityMs_->abilityController_ = temp1;
    abilityMs_->controllerIsAStabilityTest_ = temp2;
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest SetAbilityController_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckStaticCfgPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckStaticCfgPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckStaticCfgPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_GRANTED);

    MyFlag::flag_ = 0;
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_GRANTED);

    abilityRequest.abilityInfo.applicationInfo.accessTokenId = 0;
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1), ERR_OK);

    // abilityInfo.permissions is empty
    abilityRequest.abilityInfo.applicationInfo.accessTokenId = -1;
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_GRANTED);

    // abilityInfo.permissions is not empty
    abilityRequest.abilityInfo.permissions.push_back("test1");
    abilityRequest.abilityInfo.permissions.push_back("test2");
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);

    abilityRequest.abilityInfo.type = AbilityType::EXTENSION;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::DATASHARE;
    abilityRequest.abilityInfo.readPermission = "test";
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);

    abilityRequest.abilityInfo.readPermission.clear();
    abilityRequest.abilityInfo.writePermission = "test";
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1),
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);

    Skill skill;
    skill.permissions.push_back("test");
    abilityRequest.abilityInfo.skills.push_back(skill);
    EXPECT_EQ(abilityMs_->CheckStaticCfgPermission(abilityRequest, false, -1, false, false, true),
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckStaticCfgPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: AddStartControlParam
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AddStartControlParam
 */
HWTEST_F(AbilityManagerServiceFirstTest, AddStartControlParam_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest AddStartControlParam_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->AddStartControlParam(want, nullptr), ERR_OK);

    MyFlag::flag_ = 2;
    EXPECT_EQ(abilityMs_->AddStartControlParam(want, nullptr), ERR_OK);

    MyFlag::flag_ = 0;
    EXPECT_EQ(abilityMs_->AddStartControlParam(want, nullptr), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest AddStartControlParam_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopServiceAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopServiceAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopServiceAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->StopServiceAbility(want, 100), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopExtensionAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, nullptr, USER_ID_U100, ExtensionAbilityType::SERVICE),
        CHECK_PERMISSION_FAILED);

    auto callerToken = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, callerToken, USER_ID_U100, ExtensionAbilityType::SERVICE),
        CHECK_PERMISSION_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: TerminateAbilityWithFlag
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateAbilityWithFlag
 */
HWTEST_F(AbilityManagerServiceFirstTest, TerminateAbilityWithFlag_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest TerminateAbilityWithFlag_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want* resultWant = nullptr;
    EXPECT_EQ(abilityMs_->TerminateAbilityWithFlag(nullptr, 1, resultWant, true), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->TerminateAbilityWithFlag(MockToken(AbilityType::PAGE), 1, resultWant, true),
        ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest TerminateAbilityWithFlag_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartRemoteAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartRemoteAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartRemoteAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    Want want;
    // AddStartControlParam
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->StartRemoteAbility(want, 1, 1, callerToken), ERR_ADD_START_CONTROL_PARAM_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartRemoteAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartRemoteAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartRemoteAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    Want want;
    // AddStartControlParam
    EXPECT_EQ(abilityMs_->StartRemoteAbility(want, 1, 1, nullptr), ERR_ADD_START_CONTROL_PARAM_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartRemoteAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartRemoteAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartRemoteAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    Want want;
    MyFlag::flag_ = 1;
    unsigned int flag = 0x00000800;
    want.SetFlags(flag);
    auto temp = abilityMs_->freeInstallManager_;
    abilityMs_->freeInstallManager_.reset();
    EXPECT_EQ(abilityMs_->StartRemoteAbility(want, 1, 1, nullptr), ERR_NULL_FREE_INSTALL_MANAGER);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartRemoteAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartRemoteAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartRemoteAbility_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    Want want;
    want.SetFlags(0);
    want.SetParam("ohos.aafwk.param.startAbilityForResult", true);
    EXPECT_EQ(abilityMs_->StartRemoteAbility(want, 1, 1, nullptr), ERR_INVALID_MISSION_ID);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartRemoteAbility_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: MinimizeAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService MinimizeAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, MinimizeAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->MinimizeAbility(nullptr, true), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->MinimizeAbility(MockToken(AbilityType::PAGE), true), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: MinimizeUIAbilityBySCB
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService MinimizeUIAbilityBySCB
 */
HWTEST_F(AbilityManagerServiceFirstTest, MinimizeUIAbilityBySCB_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIAbilityBySCB_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_EQ(abilityMs_->MinimizeUIAbilityBySCB(nullptr), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIAbilityBySCB_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: MinimizeUIAbilityBySCB
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService MinimizeUIAbilityBySCB
 */
HWTEST_F(AbilityManagerServiceFirstTest, MinimizeUIAbilityBySCB_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIAbilityBySCB_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo = new (std::nothrow) SessionInfo();
    EXPECT_EQ(abilityMs_->MinimizeUIAbilityBySCB(sessionInfo), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIAbilityBySCB_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetMissionIdByToken
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByToken
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetMissionIdByToken_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionIdByToken_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->GetMissionIdByToken(nullptr), ERR_INVALID_VALUE);
    OHOS::sptr<IRemoteObject> token = sptr<IRemoteObject>(new (std::nothrow) MockAbilityToken());
    EXPECT_EQ(abilityMs_->GetMissionIdByToken(token), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionIdByToken_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ScheduleConnectAbilityDone
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ScheduleConnectAbilityDone
 */
HWTEST_F(AbilityManagerServiceFirstTest, ScheduleConnectAbilityDone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ScheduleConnectAbilityDone_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->ScheduleConnectAbilityDone(nullptr, nullptr), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->ScheduleConnectAbilityDone(MockToken(AbilityType::PAGE), nullptr), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ScheduleConnectAbilityDone_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ScheduleCommandAbilityDone
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ScheduleCommandAbilityDone
 */
HWTEST_F(AbilityManagerServiceFirstTest, ScheduleCommandAbilityDone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ScheduleCommandAbilityDone_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->ScheduleCommandAbilityDone(nullptr), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->ScheduleCommandAbilityDone(MockToken(AbilityType::PAGE)), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ScheduleCommandAbilityDone_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: OnAbilityRequestDone
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnAbilityRequestDone
 */
HWTEST_F(AbilityManagerServiceFirstTest, OnAbilityRequestDone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest OnAbilityRequestDone_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->OnAbilityRequestDone(nullptr, 1);
    abilityMs_->OnAbilityRequestDone(MockToken(AbilityType::DATA), 1);
    abilityMs_->OnAbilityRequestDone(MockToken(AbilityType::UNKNOWN), 1);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest OnAbilityRequestDone_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: OnAbilityRequestDone
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnAbilityRequestDone
 */
HWTEST_F(AbilityManagerServiceFirstTest, OnAbilityRequestDone_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest OnAbilityRequestDone_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    Want want;
    AppExecFwk::AbilityInfo abilityInfo;
    AppExecFwk::ApplicationInfo applicationInfo;
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    auto token = abilityRecord->token_;
    const_cast<AbilityInfo&>(abilityRecord->GetAbilityInfo()).type = AppExecFwk::AbilityType::DATA;
    abilityMs->OnAbilityRequestDone(token, 0);
    const_cast<AbilityInfo&>(abilityRecord->GetAbilityInfo()).type = AppExecFwk::AbilityType::SERVICE;
    abilityMs->OnAbilityRequestDone(token, 0);
    const_cast<AbilityInfo&>(abilityRecord->GetAbilityInfo()).type = AppExecFwk::AbilityType::UNKNOWN;
    abilityMs->OnAbilityRequestDone(token, 0);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest OnAbilityRequestDone_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetMissionIdByAbilityToken
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByAbilityToken
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetMissionIdByAbilityToken_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionIdByAbilityToken_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityToken(nullptr), -1);

    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityToken(MockToken(AbilityType::PAGE)), -1);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GetMissionIdByAbilityToken_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: EnableRecoverAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService EnableRecoverAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, EnableRecoverAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest EnableRecoverAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->EnableRecoverAbility(nullptr);
    abilityMs_->EnableRecoverAbility(MockToken(AbilityType::PAGE));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest EnableRecoverAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUserTest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUserTest
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUserTest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->StartUserTest(want, nullptr), ERR_INVALID_VALUE);

    sptr<IRemoteObject> observer = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->StartUserTest(want, nullptr), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUserTest with invalid userId parameter
 * SubFunction: ParseAndValidateUserId
 * FunctionPoints: AbilityManagerService StartUserTest with invalid userId format
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUserTest_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    want.SetParam("-b", std::string("com.example.test"));
    want.SetParam("-u", std::string("invalid"));  // Invalid userId format

    sptr<IRemoteObject> observer = MockToken(AbilityType::PAGE);
    // Invalid userId format should return ERR_INVALID_VALUE
    EXPECT_EQ(abilityMs_->StartUserTest(want, observer), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUserTest with empty userId parameter
 * SubFunction: ParseAndValidateUserId
 * FunctionPoints: Privileged caller with empty userId uses caller's userId, expect
 * GET_BUNDLE_INFO_FAILED since bundle is not installed
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUserTest_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    int oldFlag = MyFlag::flag_;
    MyFlag::flag_ = MyFlag::IS_SA_CALL;
    Want want;
    want.SetParam("-b", std::string("com.example.test"));
    want.SetParam("-u", std::string(""));  // Empty userId

    sptr<IRemoteObject> observer = MockToken(AbilityType::PAGE);
    // Empty userId should use caller's userId, expect GET_BUNDLE_INFO_FAILED since bundle is not installed
    EXPECT_EQ(abilityMs_->StartUserTest(want, observer), GET_BUNDLE_INFO_FAILED);
    MyFlag::flag_ = oldFlag;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUserTest with negative userId parameter
 * SubFunction: ParseAndValidateUserId
 * FunctionPoints: AbilityManagerService StartUserTest with negative userId
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUserTest_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    want.SetParam("-b", std::string("com.example.test"));
    want.SetParam("-u", std::string("-1"));  // Negative userId

    sptr<IRemoteObject> observer = MockToken(AbilityType::PAGE);
    // Negative userId -1 should be parsed successfully but IsForegroundUser will fail
    // Expect INVALID_USERID_VALUE since -1 is not a foreground user
    EXPECT_EQ(abilityMs_->StartUserTest(want, observer), INVALID_USERID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUserTest from a non-privileged caller
 * SubFunction: NA
 * FunctionPoints: Non-privileged callers are rejected up front with a uniform error for
 * both an installed and an unknown bundle (anti-enumeration); a shell caller passes the
 * gate and reaches the bundle query
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUserTest_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_005 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    int oldFlag = MyFlag::flag_;
    MyFlag::flag_ = 0;  // Not an SA and not a shell call.
    Want want;
    want.SetParam("-b", std::string("com.example.test"));

    sptr<IRemoteObject> observer = MockToken(AbilityType::PAGE);
    // Non-privileged callers are rejected before any token or bundle query (anti-enumeration).
    EXPECT_EQ(abilityMs_->StartUserTest(want, observer), CHECK_PERMISSION_FAILED);
    Want wantUnknown;
    wantUnknown.SetParam("-b", std::string("com.not.exist.probe"));
    EXPECT_EQ(abilityMs_->StartUserTest(wantUnknown, observer), CHECK_PERMISSION_FAILED);

    // A shell caller passes the gate and then fails on the unknown bundle.
    MyFlag::flag_ = MyFlag::IS_SHELL_CALL;
    EXPECT_EQ(abilityMs_->StartUserTest(wantUnknown, observer), GET_BUNDLE_INFO_FAILED);
    MyFlag::flag_ = oldFlag;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartUserTest_005 end");
}

/*
 * Feature: AbilityManagerService
 * Function: FinishUserTest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService FinishUserTest
 */
HWTEST_F(AbilityManagerServiceFirstTest, FinishUserTest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest FinishUserTest_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->FinishUserTest("", 1, ""), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->FinishUserTest("", 1, "test"), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest FinishUserTest_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceFirstTest, DelegatorDoAbilityForeground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorDoAbilityForeground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(nullptr), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(MockToken(AbilityType::PAGE)), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorDoAbilityForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: DelegatorDoAbilityBackground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityBackground
 */
HWTEST_F(AbilityManagerServiceFirstTest, DelegatorDoAbilityBackground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorDoAbilityBackground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        EXPECT_EQ(abilityMs_->DelegatorDoAbilityBackground(nullptr), ERR_INVALID_VALUE);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorDoAbilityBackground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceFirstTest, DoAbilityForeground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DoAbilityForeground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->DoAbilityForeground(nullptr, 1), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->DoAbilityForeground(MockToken(AbilityType::PAGE), 1), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DoAbilityForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: DoAbilityBackground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityBackground
 */
HWTEST_F(AbilityManagerServiceFirstTest, DoAbilityBackground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DoAbilityBackground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->DoAbilityBackground(nullptr, 1), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->DoAbilityBackground(MockToken(AbilityType::PAGE), 1), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DoAbilityBackground_001 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_MoveUIAbilityToBackground_0100
 * @tc.desc: Test the state of MoveUIAbilityToBackground
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, MoveUIAbilityToBackground_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MoveUIAbilityToBackground_0100 start");
    if (AppUtils::GetInstance().EnableMoveUIAbilityToBackgroundApi()) {
        auto abilityMs_ = std::make_shared<AbilityManagerService>();
        auto token = MockToken(AbilityType::PAGE);
        EXPECT_EQ(abilityMs_->MoveUIAbilityToBackground(token), ERR_INVALID_VALUE);
    }
}

/*
 * Feature: AbilityManagerService
 * Function: IsAbilityControllerStart
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsAbilityControllerStart
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsAbilityControllerStart_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsAbilityControllerStart_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    auto temp = abilityMs_->abilityController_;
    abilityMs_->abilityController_ = nullptr;
    EXPECT_TRUE(abilityMs_->IsAbilityControllerStart(want, "test"));

    abilityMs_->abilityController_ = temp;
    abilityMs_->controllerIsAStabilityTest_ = false;
    EXPECT_TRUE(abilityMs_->IsAbilityControllerStart(want, "test"));

    abilityMs_->controllerIsAStabilityTest_ = true;
    auto temp2 = abilityMs_->abilityController_;
    auto mockAbilityController = new MockAbilityController();
    abilityMs_->abilityController_ = mockAbilityController;
    EXPECT_CALL(*mockAbilityController, AllowAbilityStart(_, _)).Times(1).WillOnce(Return(false));
    EXPECT_FALSE(abilityMs_->IsAbilityControllerStart(want, "test"));
    abilityMs_->abilityController_ = temp2;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsAbilityControllerStart_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: IsAbilityControllerForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsAbilityControllerForeground
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsAbilityControllerForeground_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    auto temp = abilityMs_->abilityController_;
    abilityMs_->abilityController_ = nullptr;
    EXPECT_TRUE(abilityMs_->IsAbilityControllerForeground("test"));

    abilityMs_->abilityController_ = temp;
    abilityMs_->controllerIsAStabilityTest_ = false;
    EXPECT_TRUE(abilityMs_->IsAbilityControllerForeground("test"));

    abilityMs_->controllerIsAStabilityTest_ = true;
    auto temp2 = abilityMs_->abilityController_;
    auto mockAbilityController = new MockAbilityController();
    abilityMs_->abilityController_ = mockAbilityController;
    EXPECT_CALL(*mockAbilityController, AllowAbilityBackground(_)).Times(1).WillOnce(Return(false));
    EXPECT_FALSE(abilityMs_->IsAbilityControllerForeground("test"));
    abilityMs_->abilityController_ = temp2;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsAbilityControllerForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: DelegatorMoveMissionToFront
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorMoveMissionToFront
 */
HWTEST_F(AbilityManagerServiceFirstTest, DelegatorMoveMissionToFront_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorMoveMissionToFront_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    auto temp = abilityMs_->subManagersHelper_->currentMissionListManager_;
    abilityMs_->subManagersHelper_->currentMissionListManager_.reset();
    EXPECT_EQ(abilityMs_->DelegatorMoveMissionToFront(1), ERR_NO_INIT);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest DelegatorMoveMissionToFront_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: IsCallFromBackground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsCallFromBackground
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsCallFromBackground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsCallFromBackground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    AbilityRequest abilityRequest;
    bool isBackgroundCall = true;

    // IsSACall
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_OK);

    // IsShellCall
    MyFlag::flag_ = 2;
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_OK);

    // IsStartFreeInstall
    unsigned int flag = 0x00000800;
    abilityRequest.want.SetFlags(flag);
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_OK);

    // set abilityRequest.callerToken and abilityRequest.want
    MyFlag::flag_ = 0;
    abilityRequest.callerToken = nullptr;
    abilityRequest.want.SetFlags(0);
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_INVALID_VALUE);

    abilityRequest.callerToken = MockToken(AbilityType::PAGE);
    abilityRequest.want.SetParam("isDelegatorCall", true);
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_INVALID_VALUE);

    abilityRequest.callerToken = nullptr;
    abilityRequest.want.SetParam("isDelegatorCall", true);
    EXPECT_EQ(abilityMs_->IsCallFromBackground(abilityRequest, isBackgroundCall, false), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsCallFromBackground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartUIExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUIExtensionAbility_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->StartUIExtensionAbility(nullptr, 100),
        ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Function: StartUIExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartUIExtensionAbility_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->StartUIExtensionAbility(MockSessionInfo(0), USER_ID_U100), CHECK_PERMISSION_FAILED);
}

/*
 * Feature: AbilityManagerService
 * Function: TerminateUIExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService TerminateUIExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, TerminateUIExtensionAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest TerminateUIExtensionAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want* resultWant = nullptr;
    EXPECT_EQ(abilityMs_->TerminateUIExtensionAbility(nullptr, 1, resultWant), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->TerminateUIExtensionAbility(MockSessionInfo(0), 1, resultWant), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest TerminateUIExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: MinimizeUIExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService MinimizeUIExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, MinimizeUIExtensionAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIExtensionAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->MinimizeUIExtensionAbility(nullptr, true), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->MinimizeUIExtensionAbility(nullptr, false), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->MinimizeUIExtensionAbility(MockSessionInfo(0), true), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->MinimizeUIExtensionAbility(MockSessionInfo(0), false), ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest MinimizeUIExtensionAbility_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopExtensionAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want{};
    ElementName element("device", "com.ix.hiservcie", "ServiceAbility", "entry");
    want.SetElement(element);
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->appIndex_ = -1;
    abilityRecord->abilityInfo_.applicationInfo.bundleName = "com.ix.hiservcie";
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, abilityRecord->GetToken(), -1, ExtensionAbilityType::SERVICE),
        CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopExtensionAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want{};
    ElementName element("device", "com.ix.hiservcie", "ServiceAbility", "entry");
    want.SetElement(element);
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->appIndex_ = -1;
    abilityRecord->abilityInfo_.applicationInfo.bundleName = "com.ix.hiservcie";
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, abilityRecord->GetToken(), -1, ExtensionAbilityType::SERVICE),
        RESOLVE_ABILITY_ERR);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopExtensionAbility_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want{};
    ElementName element("", "com.ix.hiservcie", "ServiceAbility", "entry");
    want.SetElement(element);
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->appIndex_ = -1;
    abilityRecord->abilityInfo_.applicationInfo.bundleName = "com.ix.hiservcie";
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, nullptr, -1, ExtensionAbilityType::SERVICE),
        RESOLVE_ABILITY_ERR);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StopExtensionAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StopExtensionAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopExtensionAbility_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_005 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want{};
    ElementName element("", "com.ix.hiservcie", "ServiceAbility", "entry");
    want.SetElement(element);
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->appIndex_ = -1;
    abilityRecord->abilityInfo_.applicationInfo.bundleName = "com.ix.hiservcie";
    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->StopExtensionAbility(want, abilityRecord->GetToken(), -1, ExtensionAbilityType::SERVICE),
        RESOLVE_ABILITY_ERR);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopExtensionAbility_005 end");
}

/*
 * Feature: AbilityManagerService
 * Function: RecordAppExitReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RecordAppExitReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordAppExitReason_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RecordAppExitReason_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        ExitReason exitReason = { REASON_JS_ERROR, "Js Error." };
        EXPECT_EQ(abilityMs_->RecordAppExitReason(exitReason), ERR_NULL_OBJECT);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RecordAppExitReason_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: RecordProcessExitReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RecordProcessExitReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordProcessExitReason_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RecordProcessExitReason_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    int32_t pid = 1;
    ExitReason exitReason = { REASON_JS_ERROR, "Js Error." };
    EXPECT_EQ(abilityMs_->RecordProcessExitReason(pid, exitReason), ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RecordProcessExitReason_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ForceExitApp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ForceExitApp
 */
HWTEST_F(AbilityManagerServiceFirstTest, ForceExitApp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceExitApp_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    int32_t pid = 0;
    ExitReason exitReason = { REASON_JS_ERROR, "Js Error." };
    EXPECT_EQ(abilityMs_->ForceExitApp(pid, exitReason), ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceExitApp_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: UpgradeApp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UpgradeApp
 */
HWTEST_F(AbilityManagerServiceFirstTest, UpgradeApp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UpgradeApp_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    std::string bundleName = "";
    int32_t uid = 1;
    std::string exitMsg = "App upgrade.";
    int32_t appIndex = 0;
    EXPECT_EQ(abilityMs_->UpgradeApp(bundleName, uid, exitMsg, appIndex), CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UpgradeApp_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ScheduleCommandAbilityDone
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ScheduleCommandAbilityDone
 * @tc.require: AR000I7F9D
 */
HWTEST_F(AbilityManagerServiceFirstTest, ScheduleCommandAbilityWindowDone_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    sptr<SessionInfo> session = new (std::nothrow) SessionInfo();
    EXPECT_EQ(abilityMs_->ScheduleCommandAbilityWindowDone(
        nullptr, session, WIN_CMD_FOREGROUND, ABILITY_CMD_FOREGROUND), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs_->ScheduleCommandAbilityWindowDone(
        MockToken(AbilityType::EXTENSION), session, WIN_CMD_FOREGROUND, ABILITY_CMD_FOREGROUND), ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 0, selfFreeInstallEnable = 0 (callerToken = nullptr)
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = { want };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    EXPECT_EQ(RESOLVE_ABILITY_ERR, result);
    abilityMs_->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 0, selfFreeInstallEnable = 0 (ModuleName = "")
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    const int32_t userId = -1;
    const int requestCode = 0;
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = requestCode,
        .userId = userId,
    };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    abilityMs_->OnStop();
    EXPECT_EQ(RESOLVE_ABILITY_ERR, result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 0, selfFreeInstallEnable = 0 (BundleName != callerBundlerName)
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    Want want;
    ElementName element("", "com.test.demo1", "MainAbility", "Entry");
    want.SetElement(element);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    const int32_t userId = -1;
    const int requestCode = 0;
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = requestCode,
        .userId = userId,
    };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    abilityMs_->OnStop();
    EXPECT_EQ(RESOLVE_ABILITY_ERR, result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 0, selfFreeInstallEnable = 1 (Ability not exist)
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility1", "Entry");
    want.SetElement(element);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    const int32_t userId = -1;
    const int requestCode = 0;
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = requestCode,
        .userId = userId,
    };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    abilityMs_->OnStop();
    EXPECT_EQ(RESOLVE_ABILITY_ERR, result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 0, selfFreeInstallEnable = 1
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_005 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->freeInstallManager_ = std::make_shared<FreeInstallManager>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "Entry");
    want.SetElement(element);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->abilityInfo_.bundleName = "com.test.demo";
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    const int32_t userId = -1;
    const int requestCode = 0;
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = requestCode,
        .userId = userId,
    };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    abilityMs_->OnStop();
    EXPECT_EQ(RESOLVE_ABILITY_ERR, result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_005 end");
}

/*
 * Feature: AbilityManagerService
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartAbilityInner
 * CaseDescription:
 * IsStartFreeInstall = 1, selfFreeInstallEnable = 0
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityInnerFreeInstall_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_006 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->freeInstallManager_ = std::make_shared<FreeInstallManager>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility");
    want.SetElement(element);
    want.SetFlags(Want::FLAG_INSTALL_ON_DEMAND);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityRecord->abilityInfo_.bundleName = "com.test.demo";
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    const int32_t userId = -1;
    const int requestCode = 0;
    MyFlag::flag_ = 1;
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = requestCode,
        .userId = userId,
    };
    auto result = abilityMs_->StartAbilityInner(param);
    MyFlag::flag_ = 0;
    abilityMs_->OnStop();
    EXPECT_EQ(ERR_OK, result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityInnerFreeInstall_006 end");
}

/*
 * Feature: AbilityManagerService
 * Function: AppRecoverKill
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AppRecoverKill
 * @tc.require: AR000I7F9D
 */
HWTEST_F(AbilityManagerServiceFirstTest, AppRecoverKill_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    pid_t pid = 8145;
    abilityMs_->AppRecoverKill(pid, StateReason::CPP_CRASH);
    abilityMs_->AppRecoverKill(pid, StateReason::JS_ERROR);
    abilityMs_->AppRecoverKill(pid, StateReason::LIFECYCLE);
    abilityMs_->AppRecoverKill(pid, StateReason::APP_FREEZE);
    EXPECT_TRUE(abilityMs_ != nullptr);
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterIAbilityManagerCollaborator
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterIAbilityManagerCollaborator
 * @tc.require: issueI7LF4X
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterIAbilityManagerCollaborator_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    sptr<IAbilityManagerCollaborator> broker = new (std::nothrow) MockAbilityManagerCollaborator();
    int32_t type = CollaboratorType::RESERVE_TYPE;
    int32_t res = abilityMs_->RegisterIAbilityManagerCollaborator(type, broker);
    EXPECT_EQ(res, CHECK_PERMISSION_FAILED);
    EXPECT_EQ(abilityMs_->collaboratorMap_.size(), 0);

    auto broker1 = abilityMs_->GetCollaborator(type);
    EXPECT_EQ(broker1, nullptr);

    res = abilityMs_->UnregisterIAbilityManagerCollaborator(type);
    EXPECT_EQ(res, CHECK_PERMISSION_FAILED);
    EXPECT_EQ(abilityMs_->collaboratorMap_.size(), 0);
}

/*
 * Feature: AbilityManagerService
 * Function: GetAbilityManagerCollaborator
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetAbilityManagerCollaborator
 * @tc.require: issueI7LF4X
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetAbilityManagerCollaborator_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    auto broker = abilityMs_->GetAbilityManagerCollaborator();
    EXPECT_EQ(broker, nullptr);
}

/*
 * Feature: AbilityManagerService
 * Function: SetLockedState
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetLockedState
 */
HWTEST_F(AbilityManagerServiceFirstTest, SetLockedState_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityMs_->SetLockedState(1, true);
}

/*
 * Feature: AbilityManagerService
 * Function: VerifyAccountPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService VerifyAccountPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, VerifyAccountPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest VerifyAccountPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs_->VerifyAccountPermission(-1), ERR_OK);
    EXPECT_EQ(abilityMs_->VerifyAccountPermission(0), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest VerifyAccountPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectRemoteAbility
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ConnectRemoteAbility
 */
HWTEST_F(AbilityManagerServiceFirstTest, ConnectRemoteAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ConnectRemoteAbility_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs_->ConnectRemoteAbility(want, nullptr, nullptr), ERR_INVALID_VALUE);

    MyFlag::flag_ = 1;
    EXPECT_EQ(abilityMs_->ConnectRemoteAbility(want, nullptr, nullptr), ERR_NULL_OBJECT);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ConnectRemoteAbility_001 end");
}

/**
 * @tc.name: RegisterAppDebugListener_001
 * @tc.desc: Test the state of RegisterAppDebugListener
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterAppDebugListener_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<AppExecFwk::MockAppDebugListenerStub> listener;
    auto result = abilityMs_->RegisterAppDebugListener(listener);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: UnregisterAppDebugListener_001
 * @tc.desc: Test the state of UnregisterAppDebugListener
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UnregisterAppDebugListener_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<AppExecFwk::MockAppDebugListenerStub> listener;
    auto result = abilityMs_->UnregisterAppDebugListener(listener);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: AttachAppDebug_001
 * @tc.desc: Test the state of AttachAppDebug
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, AttachAppDebug_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    std::string bundleName;
    abilityMs_->AttachAppDebug(bundleName, false);
    EXPECT_NE(abilityMs_, nullptr);
}

/**
 * @tc.name: IsAllowAttachOrDetachAppDebug
 * @tc.desc: Test the state of IsAllowAttachOrDetachAppDebug
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsAllowAttachOrDetachAppDebug, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::string bundleName = "testName";
    AppExecFwk::ApplicationInfo applicationInfo;
    applicationInfo.bundleName = bundleName;
    applicationInfo.appProvisionType = AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG;
    EXPECT_TRUE(abilityMs_->IsAllowAttachOrDetachAppDebug(applicationInfo));
    applicationInfo.appProvisionType = AppExecFwk::Constants::APP_PROVISION_TYPE_RELEASE;
    EXPECT_FALSE(abilityMs_->IsAllowAttachOrDetachAppDebug(applicationInfo));
    auto &appUtils = AAFwk::AppUtils::GetInstance();
    appUtils.isSupportAllowDebugPermission_.isLoaded = true;
    appUtils.isSupportAllowDebugPermission_.value = true;
    EXPECT_FALSE(abilityMs_->IsAllowAttachOrDetachAppDebug(applicationInfo));
}

/**
 * @tc.name: DetachAppDebug_001
 * @tc.desc: Test the state of DetachAppDebug
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, DetachAppDebug_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::string bundleName;
    auto result = abilityMs_->DetachAppDebug(bundleName, false);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: GetForegroundUIAbilities_001
 * @tc.desc: Test function GetForegroundUIAbilities when dosen't have permission.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetForegroundUIAbilities_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    std::vector<AppExecFwk::AbilityStateData> list;
    auto res = abilityMs_->GetForegroundUIAbilities(list);
    EXPECT_EQ(res, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_RegisterAutoStartupSystemCallback_0100
 * @tc.desc: Test the state of RegisterAutoStartupSystemCallback
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterAutoStartupSystemCallback_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    sptr<IRemoteObject> callback = nullptr;
    auto result = abilityMs_->RegisterAutoStartupSystemCallback(callback);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_RegisterAutoStartupSystemCallback_0200
 * @tc.desc: Test the state of RegisterAutoStartupSystemCallback
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterAutoStartupSystemCallback_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    sptr<IRemoteObject> callback = nullptr;
    auto result = abilityMs_->RegisterAutoStartupSystemCallback(callback);
    EXPECT_NE(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UnregisterAutoStartupSystemCallback_0100
 * @tc.desc: Test the state of UnregisterAutoStartupSystemCallback
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UnregisterAutoStartupSystemCallback_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    sptr<IRemoteObject> callback = nullptr;
    auto result = abilityMs_->UnregisterAutoStartupSystemCallback(callback);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UnregisterAutoStartupSystemCallback_0200
 * @tc.desc: Test the state of UnregisterAutoStartupSystemCallback
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UnregisterAutoStartupSystemCallback_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    sptr<IRemoteObject> callback = nullptr;
    auto result = abilityMs_->UnregisterAutoStartupSystemCallback(callback);
    EXPECT_NE(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_SetApplicationAutoStartup_0100
 * @tc.desc: Test the state of SetApplicationAutoStartup
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, SetApplicationAutoStartup_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    AutoStartupInfo info;
    auto result = abilityMs_->SetApplicationAutoStartup(info);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_SetApplicationAutoStartup_0200
 * @tc.desc: Test the state of SetApplicationAutoStartup
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, SetApplicationAutoStartup_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    AutoStartupInfo info;
    auto result = abilityMs_->SetApplicationAutoStartup(info);
    EXPECT_NE(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CancelApplicationAutoStartup_0100
 * @tc.desc: Test the state of CancelApplicationAutoStartup
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CancelApplicationAutoStartup_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    AutoStartupInfo info;
    auto result = abilityMs_->CancelApplicationAutoStartup(info);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CancelApplicationAutoStartup_0200
 * @tc.desc: Test the state of CancelApplicationAutoStartup
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CancelApplicationAutoStartup_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    AutoStartupInfo info;
    auto result = abilityMs_->CancelApplicationAutoStartup(info);
    EXPECT_NE(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_QueryAllAutoStartupApplications_0100
 * @tc.desc: Test the state of QueryAllAutoStartupApplications
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, QueryAllAutoStartupApplications_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    std::vector<AutoStartupInfo> infoList;
    auto result = abilityMs_->QueryAllAutoStartupApplications(infoList);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_QueryAllAutoStartupApplications_0200
 * @tc.desc: Test the state of QueryAllAutoStartupApplications
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, QueryAllAutoStartupApplications_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    std::vector<AutoStartupInfo> infoList;
    auto result = abilityMs_->QueryAllAutoStartupApplications(infoList);
    EXPECT_NE(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_GetAutoStartupStatusForSelf_0100
 * @tc.desc: Test the state of GetAutoStartupStatusForSelf
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetAutoStartupStatusForSelf_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = nullptr;
    bool isAutoStartEnabled = false;
    auto result = abilityMs_->GetAutoStartupStatusForSelf(isAutoStartEnabled);
    EXPECT_EQ(result, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_GetAutoStartupStatusForSelf_0200
 * @tc.desc: Test the state of GetAutoStartupStatusForSelf
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetAutoStartupStatusForSelf_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    abilityMs_->abilityAutoStartupService_ = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();
    EXPECT_NE(abilityMs_->abilityAutoStartupService_, nullptr);
    bool isAutoStartEnabled = false;
    auto result = abilityMs_->GetAutoStartupStatusForSelf(isAutoStartEnabled);
    EXPECT_NE(result, ERR_NO_INIT);
}

/*
 * Feature: AbilityManagerService
 * Function: GenerateEmbeddableUIAbilityRequest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GenerateEmbeddableUIAbilityRequest
 */
HWTEST_F(AbilityManagerServiceFirstTest, GenerateEmbeddableUIAbilityRequest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GenerateEmbeddableUIAbilityRequest_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    want.SetParam("ohos.extra.param.key.startupMode", 1);
    AbilityRequest request;
    auto res = abilityMs_->GenerateEmbeddableUIAbilityRequest(want, request, nullptr, USER_ID_U100);
    EXPECT_EQ(res, RESOLVE_ABILITY_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GenerateEmbeddableUIAbilityRequest_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GenerateEmbeddableUIAbilityRequest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GenerateEmbeddableUIAbilityRequest
 */
HWTEST_F(AbilityManagerServiceFirstTest, GenerateEmbeddableUIAbilityRequest_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GenerateEmbeddableUIAbilityRequest_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    AbilityRequest request;
    auto res = abilityMs_->GenerateEmbeddableUIAbilityRequest(want, request, nullptr, USER_ID_U100);
    EXPECT_EQ(res, RESOLVE_ABILITY_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest GenerateEmbeddableUIAbilityRequest_002 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ReleaseAbilityTokenMap_0100
 * @tc.desc: Test the state of ReleaseAbilityTokenMap
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ReleaseAbilityTokenMap_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReleaseAbilityTokenMap_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityMs->callStubTokenMap_ = {};
    abilityMs->callStubTokenMap_[abilityRecord->GetToken()] = abilityRecord->GetToken();
    EXPECT_EQ(abilityMs->callStubTokenMap_.size(), 1);
    abilityMs->ReleaseAbilityTokenMap(nullptr);
    EXPECT_EQ(abilityMs->callStubTokenMap_.size(), 1);
    abilityMs->ReleaseAbilityTokenMap(abilityRecord->GetToken());
    EXPECT_EQ(abilityMs->callStubTokenMap_.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReleaseAbilityTokenMap_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallApp_0100
 * @tc.desc: Test the state of UninstallApp
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallApp_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallApp_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto result = abilityMs->UninstallApp("test", USER_ID_U100);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallApp_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallApp_0200
 * @tc.desc: Test the state of UninstallApp
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallApp_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallApp_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    const int32_t index = 0;
    auto result = abilityMs->UninstallApp("test", USER_ID_U100, index);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallApp_0200 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallAppInner_0100
 * @tc.desc: Test the state of UninstallAppInner
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallAppInner_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    std::string bundleName = "";
    int32_t uid = 1;
    std::string exitMsg = "App upgrade.";
    int32_t appIndex = 0;
    auto result = abilityMs->UninstallAppInner(bundleName, uid, appIndex, true, exitMsg);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallAppInner_0200
 * @tc.desc: Test the state of UninstallAppInner
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallAppInner_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    std::string bundleName = "";
    int32_t uid = 1;
    std::string exitMsg = "App upgrade.";
    int32_t appIndex = 0;
    auto result = abilityMs->UninstallAppInner(bundleName, uid, appIndex, false, exitMsg);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0200 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallAppInner_0300
 * @tc.desc: Test the state of UninstallAppInner
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallAppInner_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0300 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    std::string bundleName = "";
    int32_t uid = 1;
    std::string exitMsg = "App upgrade.";
    int32_t appIndex = 0;
    auto result = abilityMs->UninstallAppInner(bundleName, uid, appIndex, false, exitMsg);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0300 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_UninstallAppInner_0400
 * @tc.desc: Test the state of UninstallAppInner
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, UninstallAppInner_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0400 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    std::string bundleName = "";
    int32_t uid = 20000;
    std::string exitMsg = "App upgrade.";
    int32_t appIndex = 0;
    auto result = abilityMs->UninstallAppInner(bundleName, uid, appIndex, false, exitMsg);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest UninstallAppInner_0400 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_PreLoadAppDataAbilities_0100
 * @tc.desc: Test the state of PreLoadAppDataAbilities
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, PreLoadAppDataAbilities_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest PreLoadAppDataAbilities_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs->PreLoadAppDataAbilities("", USER_ID_U100), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs->PreLoadAppDataAbilities("test", USER_ID_U100), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest PreLoadAppDataAbilities_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_PreLoadAppDataAbilitiesTask_0100
 * @tc.desc: Test the state of PreLoadAppDataAbilitiesTask
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, PreLoadAppDataAbilitiesTask_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest PreLoadAppDataAbilitiesTask_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    abilityMs->PreLoadAppDataAbilitiesTask("", USER_ID_U100);
    EXPECT_EQ(abilityMs->subManagersHelper_, nullptr);
    auto taskHandler = TaskHandlerWrap::CreateQueueHandler(AbilityConfig::NAME_ABILITY_MGR_SERVICE);
    auto eventHandler = std::make_shared<AbilityEventHandler>(taskHandler, abilityMs);
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(taskHandler, eventHandler);
    auto manager = std::make_shared<DataAbilityManager>();
    abilityMs->subManagersHelper_->dataAbilityManagers_.emplace(USER_ID_U100, manager);
    abilityMs->PreLoadAppDataAbilitiesTask("test", USER_ID_U100);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest PreLoadAppDataAbilitiesTask_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_IsSystemUiApp_0100
 * @tc.desc: Test the state of IsSystemUiApp
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsSystemUiApp_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsSystemUiApp_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = AbilityConfig::SYSTEM_UI_NAVIGATION_BAR;
    EXPECT_EQ(abilityMs->IsSystemUiApp(abilityInfo), false);
    abilityInfo.bundleName = AbilityConfig::SYSTEM_UI_BUNDLE_NAME;
    abilityInfo.name = "";
    EXPECT_EQ(abilityMs->IsSystemUiApp(abilityInfo), false);
    abilityInfo.name = AbilityConfig::SYSTEM_UI_ABILITY_NAME;
    EXPECT_EQ(abilityMs->IsSystemUiApp(abilityInfo), true);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsSystemUiApp_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_IsSystemUI_0100
 * @tc.desc: Test the state of IsSystemUI
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsSystemUI_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsSystemUI_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs->IsSystemUI(""), false);
    EXPECT_EQ(abilityMs->IsSystemUI(AbilityConfig::SYSTEM_UI_BUNDLE_NAME), true);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest IsSystemUI_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_HandleActiveTimeOut_0100
 * @tc.desc: Test the state of HandleActiveTimeOut
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, HandleActiveTimeOut_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest HandleActiveTimeOut_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityMs->HandleActiveTimeOut(abilityRecord->GetAbilityRecordId());
    EXPECT_EQ(abilityMs->subManagersHelper_, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest HandleActiveTimeOut_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_HandleInactiveTimeOut_0100
 * @tc.desc: Test the state of HandleInactiveTimeOut
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, HandleInactiveTimeOut_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest HandleInactiveTimeOut_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    abilityMs->HandleInactiveTimeOut(abilityRecord->GetAbilityRecordId());
    EXPECT_EQ(abilityMs->subManagersHelper_, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest HandleInactiveTimeOut_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_JudgeMultiUserConcurrency_0001
 * @tc.desc: Test the state of JudgeMultiUserConcurrency
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, JudgeMultiUserConcurrency_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();

    int32_t userId = 0;
    bool ret = abilityMs->JudgeMultiUserConcurrency(userId);
    EXPECT_EQ(ret, true);

    userId = 10;
    ret = abilityMs->JudgeMultiUserConcurrency(userId);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermissionForAbility_0001
 * @tc.desc: Test the state of CheckStaticCfgPermissionForAbility
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermissionForAbility_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.permissions.clear();
    uint32_t tokenId = 1;

    int ret = abilityMs->CheckStaticCfgPermissionForAbility(abilityInfo, tokenId);
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);

    abilityInfo.permissions.push_back("test1");
    tokenId = 0;
    ret = abilityMs->CheckStaticCfgPermissionForAbility(abilityInfo, tokenId);
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_NOT_GRANTED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckOneSkillPermission_0001
 * @tc.desc: Test the state of CheckOneSkillPermission
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckOneSkillPermission_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::Skill skill;
    uint32_t tokenId = 1;

    bool ret = abilityMs->CheckOneSkillPermission(skill, tokenId);
    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermissionForSkill_0001
 * @tc.desc: Test the state of CheckStaticCfgPermissionForSkill
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermissionForSkill_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    uint32_t tokenId = 1;
    abilityRequest.abilityInfo.permissions.push_back("test1");
    int ret = abilityMs->CheckStaticCfgPermissionForSkill(abilityRequest, tokenId);
    EXPECT_NE(ret, AppExecFwk::Constants::PERMISSION_GRANTED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermission_0001
 * @tc.desc: Test the state of CheckStaticCfgPermission
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermission_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    bool isStartAsCaller = false;
    uint32_t callerTokenId = 0;
    bool isData = false;
    bool isSaCall = false;
    bool isImplicit = false;
    abilityRequest.abilityInfo.permissions.push_back("test1");
    MyFlag::flag_ = MyFlag::IS_SA_CALL;
    isSaCall = true;
    int ret = abilityMs->CheckStaticCfgPermission(
        abilityRequest, isStartAsCaller, callerTokenId, isData, isSaCall, isImplicit);
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);

    abilityRequest.abilityInfo.applicationInfo.accessTokenId = 1;
    callerTokenId = 1;

    ret = abilityMs->CheckStaticCfgPermission(
        abilityRequest, isStartAsCaller, callerTokenId, isData, isSaCall, isImplicit);
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);
    MyFlag::flag_ = 0;
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermission_0002
 * @tc.desc: Test the state of CheckStaticCfgPermission
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermission_0002, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    bool isStartAsCaller = false;
    uint32_t callerTokenId = 0;
    bool isData = false;
    bool isSaCall = false;
    bool isImplicit = false;
    abilityRequest.abilityInfo.permissions.push_back("test.permission");

    abilityRequest.specifiedFullTokenId = 1000001;
    MyFlag::flag_ = 1;
    int ret = abilityMs->CheckStaticCfgPermission(
        abilityRequest, isStartAsCaller, callerTokenId, isData, isSaCall, isImplicit);
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermission_SkillCaller_0001
 * @tc.desc: Test CheckStaticCfgPermission with skill callerTokenId skips SA shortcut
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermission_SkillCaller_0001, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.permissions.push_back("test.permission");
    abilityRequest.skillCallerTokenId = 100;
    MyFlag::flag_ = MyFlag::IS_SA_CALL;
    int ret = abilityMs->CheckStaticCfgPermission(
        abilityRequest, false, 0, false, false, false);
    // SA call still skips permission check, skillCallerTokenId used for tokenId selection
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);
    MyFlag::flag_ = 0;
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckStaticCfgPermission_SkillCaller_0002
 * @tc.desc: Test CheckStaticCfgPermission with skill callerTokenId uses caller tokenId
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckStaticCfgPermission_SkillCaller_0002, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    AppExecFwk::AbilityRequest abilityRequest;
    uint32_t callerTokenId = 100;
    abilityRequest.skillCallerTokenId = callerTokenId;
    abilityRequest.abilityInfo.applicationInfo.accessTokenId = callerTokenId;
    MyFlag::flag_ = 0;
    int ret = abilityMs->CheckStaticCfgPermission(
        abilityRequest, false, 0, false, false, false);
    // Same accessTokenId should be granted
    EXPECT_EQ(ret, AppExecFwk::Constants::PERMISSION_GRANTED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CheckPermissionForUIService_0001
 * @tc.desc: Test the state of CheckPermissionForUIService
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckPermissionForUIService_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    Want want {};
    AbilityRequest abilityRequest;

    int ret = abilityMs->CheckPermissionForUIService(AppExecFwk::ExtensionAbilityType::SERVICE, want, abilityRequest);
    EXPECT_EQ(ret, ERR_OK);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_IsNeedTimeoutForTest_0001
 * @tc.desc: Test the state of IsNeedTimeoutForTest
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsNeedTimeoutForTest_0001, TestSize.Level1)
{
    std::shared_ptr<AbilityManagerService> abilityMs = std::make_shared<AbilityManagerService>();
    std::string abilityName;
    std::string state;

    bool ret = abilityMs->IsNeedTimeoutForTest(abilityName, state);
    EXPECT_EQ(ret, false);

    abilityName = "testAbilityName";
    state = "testState";
    abilityMs->timeoutMap_.insert(std::make_pair(state, abilityName));
    ret = abilityMs->IsNeedTimeoutForTest(abilityName, state);
    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_IsAbilityControllerStart_0100
 * @tc.desc: Test IsAbilityControllerStart.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsAbilityControllerStart_0100, TestSize.Level1)
{
    Want want;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    auto res = abilityMs_->IsAbilityControllerStart(want);
    EXPECT_EQ(res, true);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ExecuteInsightIntentDone_0100
 * @tc.desc: Test ExecuteInsightIntentDone when abilityRecord is nullptr.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ExecuteInsightIntentDone_0100, TestSize.Level1)
{
    OHOS::sptr<IRemoteObject> token = sptr<IRemoteObject>(new (std::nothrow) MockAbilityToken());
    uint64_t intentId = 0;
    InsightIntentExecuteResult result;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->ExecuteInsightIntentDone(token, intentId, result);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ExecuteInsightIntentDone_0200
 * @tc.desc: Test ExecuteInsightIntentDone when GetBundleName failed.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ExecuteInsightIntentDone_0200, TestSize.Level1)
{
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::DATA;
    abilityRequest.abilityInfo.bundleName = "";
    abilityRequest.abilityInfo.name = "name";
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);

    auto setId = abilityRecord->GetApplicationInfo().accessTokenId;
    sptr<IRemoteObject> token = abilityRecord->GetToken();
    uint64_t intentId = 0;
    InsightIntentExecuteResult result;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->ExecuteInsightIntentDone(token, intentId, result);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_SetApplicationAutoStartupByEDM_0100
 * @tc.desc: Test SetApplicationAutoStartupByEDM.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, SetApplicationAutoStartupByEDM_0100, TestSize.Level1)
{
    AutoStartupInfo info;
    bool flag = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->SetApplicationAutoStartupByEDM(info, flag);
    EXPECT_EQ(res, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CancelApplicationAutoStartupByEDM_0100
 * @tc.desc: Test CancelApplicationAutoStartupByEDM.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CancelApplicationAutoStartupByEDM_0100, TestSize.Level1)
{
    AutoStartupInfo info;
    bool flag = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->CancelApplicationAutoStartupByEDM(info, flag);
    EXPECT_EQ(res, ERR_NO_INIT);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_NotifyConfigurationChange_0100
 * @tc.desc: Test NotifyConfigurationChange.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, NotifyConfigurationChange_0100, TestSize.Level1)
{
    AppExecFwk::Configuration config;
    int32_t userId = 100;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    abilityMs->NotifyConfigurationChange(config, userId);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_NotifyStartResidentProcess_0100
 * @tc.desc: Test NotifyStartResidentProcess.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, NotifyStartResidentProcess_0100, TestSize.Level1)
{
    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    abilityMs->NotifyStartResidentProcess(bundleInfos);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_RecordAppExitSignalReason_0100
 * @tc.desc: Test RecordAppExitSignalReason.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordAppExitSignalReason_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 12345;
    int32_t uid = 1000;
    int32_t signal = 9;
    std::string bundleName = "com.example.test";
    abilityMs->RecordAppExitSignalReason(pid, uid, signal, bundleName);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_NotifyStartKeepAliveProcess_0100
 * @tc.desc: Test NotifyStartKeepAliveProcess.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, NotifyStartKeepAliveProcess_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest NotifyStartKeepAliveProcess_0100 start");
    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    abilityMs->NotifyStartKeepAliveProcess(bundleInfos);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest NotifyStartKeepAliveProcess_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_NotifyStartKeepAliveProcess_0200
 * @tc.desc: Test NotifyStartKeepAliveProcess.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, NotifyStartKeepAliveProcess_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest NotifyStartKeepAliveProcess_0200 start");
    std::vector<AppExecFwk::BundleInfo> bundleInfos;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    pid_t diedPid = 1;
    abilityMs->NotifyStartKeepAliveProcess(bundleInfos, diedPid);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest NotifyStartKeepAliveProcess_0200 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_OnAppRemoteDied_0100
 * @tc.desc: Test OnAppRemoteDied.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, OnAppRemoteDied_0100, TestSize.Level1)
{
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.bundleName = "bundleName";
    abilityRequest.abilityInfo.name = "name";
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    auto Token = abilityRecord->GetToken();
    std::vector<sptr<IRemoteObject>> abilityTokens;
    abilityTokens.emplace_back(Token);
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    abilityMs->OnAppRemoteDied(abilityTokens);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_OpenFile_0100
 * @tc.desc: Test OpenFile.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, OpenFile_0100, TestSize.Level1)
{
    const Uri uri("test_open_file");
    uint32_t flag = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->OpenFile(uri, flag);
    int32_t expectRes = -1;
    EXPECT_EQ(res, expectRes);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_GetDialogSessionInfo_0100
 * @tc.desc: Test GetDialogSessionInfo.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetDialogSessionInfo_0100, TestSize.Level1)
{
    std::string dialogSessionId;
    sptr<DialogSessionInfo> dialogSessionInfo;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->GetDialogSessionInfo(dialogSessionId, dialogSessionInfo);
    EXPECT_EQ(res, INNER_ERR);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StopServiceAbility_002
 * @tc.desc: Test the state of StopServiceAbility
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopServiceAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_002 start");
    MyFlag::flag_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    EXPECT_EQ(abilityMs->StopServiceAbility(want, USER_ID_U100), ERR_CROSS_USER);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_002 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StopServiceAbility_003
 * @tc.desc: Test the state of StopServiceAbility
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StopServiceAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_003 start");
    MyFlag::flag_ = 1;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    const int32_t index = -1;
    const int32_t userId = -1;
    Want want;
    want.SetBundle("com.example.abilityManagerServiceTest");
    want.SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, index);
    EXPECT_EQ(abilityMs->StopServiceAbility(want, userId), ERR_APP_CLONE_INDEX_INVALID);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StopServiceAbility_003 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_KillProcess_0100
 * @tc.desc: Test the state of KillProcess
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillProcess_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcess_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto resultFunction = abilityMs->KillProcess("test");
    EXPECT_EQ(resultFunction, GET_BUNDLE_INFO_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcess_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_KillProcessWithUserId_0100
 * @tc.desc: Test KillProcessWithUserId when caller is local debug, should bypass permission check
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillProcessWithUserId_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcessWithUserId_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    MyFlag::flag_ = 0;
    SetLocalDebugOtherAppsCall(true);

    auto result = abilityMs->KillProcess("test");
    EXPECT_NE(result, ERR_PERMISSION_DENIED);

    SetLocalDebugOtherAppsCall(false);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcessWithUserId_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_KillProcessWithUserId_0200
 * @tc.desc: Test KillProcessWithUserId when caller is custom sandbox, should bypass permission check
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillProcessWithUserId_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcessWithUserId_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    MyFlag::flag_ = 0;
    SetCustomSandboxCall(true);

    auto result = abilityMs->KillProcess("test");
    EXPECT_NE(result, ERR_PERMISSION_DENIED);

    SetCustomSandboxCall(false);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest KillProcessWithUserId_0200 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ForceStopProcess_0100
 * @tc.desc: Test ForceStopProcess is denied when caller is not shell and holds no debug tool permission.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ForceStopProcess_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0100 start");
    MyFlag::flag_ = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs->ForceStopProcess("test", "aa force-stop", -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1), ERR_PERMISSION_DENIED);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ForceStopProcess_0101
 * @tc.desc: Test ForceStopProcess is admitted for shell callers and rejects an empty bundle name.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ForceStopProcess_0101, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0101 start");
    MyFlag::flag_ = MyFlag::IS_SHELL_CALL;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_EQ(abilityMs->ForceStopProcess("", "aa force-stop", -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1), ERR_INVALID_VALUE);
    EXPECT_EQ(abilityMs->ForceStopProcess("test", "aa force-stop", -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1), GET_BUNDLE_INFO_FAILED);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0101 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ForceStopProcess_0102
 * @tc.desc: Test ForceStopProcess is admitted for local debug tool callers in developer mode.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ForceStopProcess_0102, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0102 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    MyFlag::flag_ = 0;
    SetLocalDebugOtherAppsCall(true);
    EXPECT_EQ(abilityMs->ForceStopProcess("test", "aa force-stop", -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1), GET_BUNDLE_INFO_FAILED);
    SetLocalDebugOtherAppsCall(false);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0102 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ForceStopProcess_0103
 * @tc.desc: Test ForceStopProcess is admitted for custom sandbox tool callers in developer mode.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ForceStopProcess_0103, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0103 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    MyFlag::flag_ = 0;
    SetCustomSandboxCall(true);
    EXPECT_EQ(abilityMs->ForceStopProcess("test", "aa force-stop", -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1), GET_BUNDLE_INFO_FAILED);
    SetCustomSandboxCall(false);
    MyFlag::flag_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ForceStopProcess_0103 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_CollectForceStopProcessInfos_0100
 * @tc.desc: Test CollectForceStopProcessInfos forwards the user id to appmgr and returns the
 *           queried process list for an explicit origin user.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, CollectForceStopProcessInfos_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CollectForceStopProcessInfos_0100 start");
    auto mockAppMgr = sptr<AppExecFwk::MockAppMgrService>::MakeSptr();
    ASSERT_NE(mockAppMgr, nullptr);
    std::vector<AppExecFwk::RunningProcessInfo> preset;
    AppExecFwk::RunningProcessInfo info;
    info.pid_ = 1234;
    preset.emplace_back(info);
    EXPECT_CALL(*mockAppMgr, GetRunningProcessInformation(::testing::_, 100, ::testing::_))
        .Times(1)
        .WillOnce(::testing::DoAll(::testing::SetArgReferee<2>(preset),
            ::testing::Return(ERR_OK)));
    AppMgrUtil::appMgr_ = mockAppMgr;
    auto list = AppExitReasonHelper::CollectForceStopProcessInfos("bundle", 100, 100);
    AppMgrUtil::appMgr_ = nullptr;
    EXPECT_EQ(list.size(), static_cast<size_t>(1));
    ASSERT_FALSE(list.empty());
    EXPECT_EQ(list[0].pid_, 1234);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CollectForceStopProcessInfos_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ReportForceStopKillIdForPid_0100
 * @tc.desc: Test ReportForceStopKillIdForPid filter branches: non-positive pid and recordPid
 *           mismatch return without any record or stamp.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ReportForceStopKillIdForPid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReportForceStopKillIdForPid_0100 start");
    auto helper = std::make_shared<AppExitReasonHelper>(nullptr);
    ASSERT_NE(helper, nullptr);
    helper->ReportForceStopKillIdForPid(-1, "bundle", 0, -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1, false);
    helper->ReportForceStopKillIdForPid(1234, "bundle", 0, 9999,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1, true);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReportForceStopKillIdForPid_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ReportForceStopKillId_0100
 * @tc.desc: Test ReportForceStopKillId returns when no running process of the bundle is found.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ReportForceStopKillId_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReportForceStopKillId_0100 start");
    auto mockAppMgr = sptr<AppExecFwk::MockAppMgrService>::MakeSptr();
    ASSERT_NE(mockAppMgr, nullptr);
    EXPECT_CALL(*mockAppMgr, GetRunningProcessInformation(::testing::_, ::testing::_, ::testing::_))
        .Times(1)
        .WillOnce(::testing::Return(ERR_OK));
    AppMgrUtil::appMgr_ = mockAppMgr;
    auto helper = std::make_shared<AppExitReasonHelper>(nullptr);
    ASSERT_NE(helper, nullptr);
    helper->ReportForceStopKillId("bundle", 0, 100, 100, -1,
        static_cast<int32_t>(Reason::REASON_UNKNOWN), -1);
    AppMgrUtil::appMgr_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ReportForceStopKillId_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ExecuteIntent_0100
 * @tc.desc: Test ExecuteIntent without permission.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ExecuteIntent_0100, TestSize.Level1)
{
    uint64_t key = 0;
    sptr<IRemoteObject> callerToken;
    InsightIntentExecuteParam param;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    abilityMs->ExecuteIntent(key, callerToken, param);
    EXPECT_TRUE(abilityMs != nullptr);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_IsAbilityStarted_0100
 * @tc.desc: Test  when missionListMgr is nullptr and IsSceneBoardEnabled return false.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsAbilityStarted_0100, TestSize.Level1)
{
    AppExecFwk::AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> targetRecord = MockAbilityRecord(AbilityType::PAGE);
    int32_t oriValidUserId = 0;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->IsAbilityStarted(abilityRequest, targetRecord, oriValidUserId);
    EXPECT_EQ(res, false);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_HasStartedAbility_0100
 * @tc.desc: Test HasStartedAbility when missionListMgr is nullptr and IsSceneBoardEnabled return false.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, HasStartedAbility_0100, TestSize.Level1)
{
    AppExecFwk::AbilityRequest abilityRequest;
    int32_t oriValidUserId = 0;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->HasStartedAbility(abilityRequest, oriValidUserId);
    EXPECT_EQ(res, false);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_OnExecuteIntent_0100
 * @tc.desc: Test OnExecuteIntent.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, OnExecuteIntent_0100, TestSize.Level1)
{
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> targetRecord = nullptr;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->OnExecuteIntent(abilityRequest, targetRecord);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_OnExecuteIntent_0200
 * @tc.desc: Test OnExecuteIntent.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, OnExecuteIntent_0200, TestSize.Level1)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "data.client.bundle";
    abilityRequest.abilityInfo.name = "ClientAbility";
    abilityRequest.abilityInfo.type = AbilityType::DATA;

    std::shared_ptr<AbilityRecord> targetRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);

    OHOS::sptr<IAbilityScheduler> scheduler = new AbilityScheduler();
    targetRecord->SetScheduler(scheduler);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->OnExecuteIntent(abilityRequest, targetRecord);
    EXPECT_EQ(res, ERR_OK);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithInsightIntent_0100
 * @tc.desc: Test StartAbilityWithInsightIntent.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithInsightIntent_0100, TestSize.Level1)
{
    Want want;
    int32_t userId = 1;
    int requestCode = 0;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->StartAbilityWithInsightIntent(want, userId, requestCode);
    EXPECT_EQ(res, ERR_INVALID_CALLER);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartExtensionAbilityWithInsightIntent_0100
 * @tc.desc: Test StartExtensionAbilityWithInsightIntent.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartExtensionAbilityWithInsightIntent_0100, TestSize.Level1)
{
    Want want;
    AppExecFwk::ExtensionAbilityType extensionType = AppExecFwk::ExtensionAbilityType::UNSPECIFIED;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->StartExtensionAbilityWithInsightIntent(want, extensionType);
    EXPECT_EQ(res, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityByCallWithInsightIntent_0100
 * @tc.desc: Test StartAbilityByCallWithInsightIntent.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityByCallWithInsightIntent_0100, TestSize.Level1)
{
    Want want;
    InsightIntentExecuteParam param;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::PAGE);
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto res = abilityMs->StartAbilityByCallWithInsightIntent(want, callerToken, param);
    EXPECT_EQ(res, RESOLVE_ABILITY_ERR);
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0100
 * @tc.desc: StartAbility with a valid ohos.aafwk.param.toolCallId, schedule result is the same as baseline.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    const int32_t userId = 1; // U1_USER_ID, not a cross user call
    const int requestCode = 0;
    const uint64_t specifiedFullTokenId = 0;
    MyFlag::flag_ = 1;
    auto baselineResult = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    // valid toolCallId: only [A-Za-z0-9_-], length 1~256
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("valid-toolCallId_001"));
    auto result = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    // boundary: 256 chars is still valid
    want.SetParam("ohos.aafwk.param.toolCallId", std::string(256, 'a'));
    auto boundaryResult = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    MyFlag::flag_ = 0;
    // The target bundle "com.test.demo" cannot be resolved in this UT environment (no bundle manager
    // mock is linked for this target and the bundle is not installed), so every call below fails
    // deterministically at the same point (GenerateAbilityRequest -> StartAbilityInfo creation)
    // with RESOLVE_ABILITY_ERR, before the interceptor chain is reached.
    // Semantic under test: the StartAbility(Want, userId, requestCode, specifiedFullTokenId) overload
    // passively ignores ohos.aafwk.param.toolCallId, so a valid toolCallId must not change the result.
    EXPECT_EQ(baselineResult, RESOLVE_ABILITY_ERR);
    EXPECT_EQ(result, baselineResult);
    EXPECT_EQ(boundaryResult, baselineResult);
    abilityMs->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0100 end");
}

HWTEST_F(AbilityManagerServiceFirstTest, StartAbility_DefaultDirectBootStartupFalse, TestSize.Level1)
{
    StartAbilityFlagTestContext context;

    EXPECT_EQ(context.abilityManager_->StartAbility(context.want_, 1, 42, uint64_t{0}),
        ERR_BLOCK_START_FIRST_BOOT_SCREEN_UNLOCK);
    ASSERT_EQ(context.interceptor_->params.size(), 1);
    EXPECT_FALSE(context.interceptor_->params.front().isDirectBootStartup);
    EXPECT_EQ(context.interceptor_->params.front().requestCode, 42);
    EXPECT_EQ(context.interceptor_->params.front().userId, 1);
}

HWTEST_F(AbilityManagerServiceFirstTest, StartAbility_WantCannotEnableDirectBootStartup, TestSize.Level1)
{
    StartAbilityFlagTestContext context;
    context.want_.SetParam("isDirectBootStartup", true);
    context.want_.SetParam("isDirectBoot", true);

    EXPECT_EQ(context.abilityManager_->StartAbility(context.want_, 1, 42, uint64_t{0}),
        ERR_BLOCK_START_FIRST_BOOT_SCREEN_UNLOCK);
    ASSERT_EQ(context.interceptor_->params.size(), 1);
    EXPECT_FALSE(context.interceptor_->params.front().isDirectBootStartup);
}

HWTEST_F(AbilityManagerServiceFirstTest, StartAbility_ExplicitDirectBootStartupForwarded, TestSize.Level1)
{
    StartAbilityFlagTestContext context;
    for (bool isDirectBootStartup : {false, true}) {
        SCOPED_TRACE(isDirectBootStartup);
        context.interceptor_->params.clear();

        EXPECT_EQ(context.abilityManager_->StartAbility(context.want_, 1, 42, uint64_t{0}, isDirectBootStartup),
            ERR_BLOCK_START_FIRST_BOOT_SCREEN_UNLOCK);
        ASSERT_EQ(context.interceptor_->params.size(), 1);
        EXPECT_EQ(context.interceptor_->params.front().isDirectBootStartup, isDirectBootStartup);
        EXPECT_EQ(context.interceptor_->params.front().requestCode, 42);
        EXPECT_EQ(context.interceptor_->params.front().userId, 1);
    }
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0200
 * @tc.desc: StartAbility with an illegal char in ohos.aafwk.param.toolCallId, silently ignored and schedule result
 *           is the same as baseline.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    const int32_t userId = 1; // U1_USER_ID, not a cross user call
    const int requestCode = 0;
    const uint64_t specifiedFullTokenId = 0;
    MyFlag::flag_ = 1;
    auto baselineResult = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    // invalid toolCallId: contains illegal chars, should be silently ignored
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("bad id!@#$"));
    auto result = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    MyFlag::flag_ = 0;
    // See StartAbilityWithToolCallId_0100: both calls fail identically at Want resolution with
    // RESOLVE_ABILITY_ERR. An illegal-char toolCallId must be silently ignored (same result as baseline).
    EXPECT_EQ(baselineResult, RESOLVE_ABILITY_ERR);
    EXPECT_EQ(result, baselineResult);
    abilityMs->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0200 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0300
 * @tc.desc: StartAbility with an over-length (more than 256) ohos.aafwk.param.toolCallId, silently ignored and
 *           schedule result is the same as baseline.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0300 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    const int32_t userId = 1; // U1_USER_ID, not a cross user call
    const int requestCode = 0;
    const uint64_t specifiedFullTokenId = 0;
    MyFlag::flag_ = 1;
    auto baselineResult = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    // invalid toolCallId: length is 257 (> 256), should be silently ignored
    want.SetParam("ohos.aafwk.param.toolCallId", std::string(257, 'a'));
    auto result = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    MyFlag::flag_ = 0;
    // See StartAbilityWithToolCallId_0100: both calls fail identically at Want resolution with
    // RESOLVE_ABILITY_ERR. An over-length (257 > 256) toolCallId must be silently ignored.
    EXPECT_EQ(baselineResult, RESOLVE_ABILITY_ERR);
    EXPECT_EQ(result, baselineResult);
    abilityMs->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0300 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0400
 * @tc.desc: StartAbility with an empty ohos.aafwk.param.toolCallId (not provided), schedule result is the same as
 *           baseline.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0400 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    const int32_t userId = 1; // U1_USER_ID, not a cross user call
    const int requestCode = 0;
    const uint64_t specifiedFullTokenId = 0;
    MyFlag::flag_ = 1;
    auto baselineResult = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    // empty toolCallId means not provided, should be skipped
    want.SetParam("ohos.aafwk.param.toolCallId", std::string(""));
    auto result = abilityMs->StartAbility(want, userId, requestCode, specifiedFullTokenId);
    MyFlag::flag_ = 0;
    // See StartAbilityWithToolCallId_0100: both calls fail identically at Want resolution with
    // RESOLVE_ABILITY_ERR. An empty toolCallId means "not provided" and must be skipped.
    EXPECT_EQ(baselineResult, RESOLVE_ABILITY_ERR);
    EXPECT_EQ(result, baselineResult);
    abilityMs->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0400 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0500
 * @tc.desc: The reserved param is stripped at the unified cleanup point (ClearProtectedWantParam,
 *           reached via every UpdateCallerInfo* entry on every start-scheduling chain), so the
 *           app side (onCreate/onNewWant etc.) never sees it, whatever value it carried.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0500 start");
    // UpdateCallerInfo(want, nullptr) is the real shell-call path (no caller token) and funnels
    // through ClearProtectedWantParam, the single cleanup point shared by all start entries.
    Want want;
    ElementName element("", "com.test.demo", "MainAbility", "");
    want.SetElement(element);
    // valid value: logged, then stripped
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("valid-toolCallId_001"));
    UpdateCallerInfoUtil::GetInstance().UpdateCallerInfo(want, nullptr);
    EXPECT_FALSE(want.HasParameter("ohos.aafwk.param.toolCallId"));
    // empty value: not logged, still stripped
    want.SetParam("ohos.aafwk.param.toolCallId", std::string(""));
    UpdateCallerInfoUtil::GetInstance().UpdateCallerInfo(want, nullptr);
    EXPECT_FALSE(want.HasParameter("ohos.aafwk.param.toolCallId"));
    // invalid value: not logged, but still stripped
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("bad id!"));
    UpdateCallerInfoUtil::GetInstance().UpdateCallerInfo(want, nullptr);
    EXPECT_FALSE(want.HasParameter("ohos.aafwk.param.toolCallId"));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0500 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_StartAbilityWithToolCallId_0600
 * @tc.desc: The sandbox-clone start entry is scheduling-neutral for the reserved param: the return
 *           value is identical with/without it, and the cleanup itself is guaranteed downstream
 *           at the unified ClearProtectedWantParam point every scheduling chain funnels through.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityWithToolCallId_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0600 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    SandboxCloneParams params;
    params.callerBundleName = "com.caller.bundle";
    params.callerUid = 1000;
    params.callerTokenId = 1;
    params.sandBoxCloneIndex = 2000;
    // baseline: no reserved param
    Want baselineWant;
    auto baselineResult = abilityMs->StartSandboxCloneAbility(baselineWant, params);
    // with the reserved param (valid / empty / invalid): identical scheduling outcome
    Want want;
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("valid-toolCallId_001"));
    auto validResult = abilityMs->StartSandboxCloneAbility(want, params);
    want.SetParam("ohos.aafwk.param.toolCallId", std::string(""));
    auto emptyResult = abilityMs->StartSandboxCloneAbility(want, params);
    want.SetParam("ohos.aafwk.param.toolCallId", std::string("bad id!"));
    auto invalidResult = abilityMs->StartSandboxCloneAbility(want, params);
    EXPECT_EQ(validResult, baselineResult);
    EXPECT_EQ(emptyResult, baselineResult);
    EXPECT_EQ(invalidResult, baselineResult);
    abilityMs->OnStop();
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest StartAbilityWithToolCallId_0600 end");
}

/*
 * Feature: AbilityManagerService
 * Name: RevokeDelegator_001
 * Function: RevokeDelegator
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RevokeDelegator
 */
HWTEST_F(AbilityManagerServiceFirstTest, RevokeDelegator_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RevokeDelegator_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    auto retCode = abilityMs->RevokeDelegator(nullptr);
    if (!Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        EXPECT_EQ(retCode, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);
    } else {
        EXPECT_EQ(retCode, AAFwk::ERR_NO_PERMISSION_CALLER);
    }
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest RevokeDelegator_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckCallAbilityPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallAbilityPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckCallAbilityPermission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::APP_SERVICE;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    Want want;
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    AbilityRequest abilityRequest;
    abilityRequest.callerToken = abilityRecord->GetToken();
    EXPECT_EQ(abilityMs_->CheckCallAbilityPermission(abilityRequest, false), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillAppWithReason_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 1;
    ExitReasonCompability exitReason;
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    MyFlag::flag_ = 2;
    res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillAppWithReason_0200, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 1;
    ExitReasonCompability exitReason;
    MyFlag::flag_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    exitReason.reason = static_cast<Reason>(-1);
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.killId = 1;
    res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.reason = Reason::REASON_JS_ERROR;
    res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_NAME_NOT_FOUND);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillAppWithReason_0300, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = -1;
    ExitReasonCompability exitReason;
    MyFlag::flag_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    exitReason.reason = static_cast<Reason>(11);
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.killId = 50;
    res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.reason = Reason::REASON_JS_ERROR;
    res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillBundleWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillBundleWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillBundleWithReason_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    std::string bundleName = "test";
    int32_t userId = 0;
    int32_t appIndex = 0;
    ExitReasonCompability exitReason;
    auto res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
    MyFlag::flag_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    MyFlag::flag_ = 0;
}

/*
 * Feature: KillBundleWithReason
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillBundleWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillBundleWithReason_0200, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    std::string bundleName = "test";
    int32_t userId = 0;
    int32_t appIndex = 0;
    ExitReasonCompability exitReason;
    MyFlag::flag_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    exitReason.reason = static_cast<Reason>(-1);
    auto res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.killId = 1;
    res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    exitReason.reason = Reason::REASON_JS_ERROR;
    res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, GET_BUNDLE_INFO_FAILED);
    MyFlag::flag_ = 0;
}

/*
 * Feature: KillBundleWithReason
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillBundleWithReason
 */
HWTEST_F(AbilityManagerServiceFirstTest, KillBundleWithReason_0300, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    std::string bundleName = "";
    int32_t userId = -1;
    int32_t appIndex = 0;
    ExitReasonCompability exitReason;
    MyFlag::flag_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    exitReason.reason = static_cast<Reason>(11);
    auto res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
    exitReason.killId = 50;
    res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
    exitReason.reason = Reason::REASON_JS_ERROR;
    res = abilityMs->KillBundleWithReason(bundleName, userId, appIndex, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: RecordAppWithReason
 * SubFunction: NA
 * FunctionPoints: SA/Shell call keeps the input pid, invalid exit reason -> ERR_INVALID_VALUE
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordAppWithReason_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 1234;
    int32_t uid = 1000;
    MyFlag::flag_ = 2;
    ExitReasonCompability exitReason;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    auto res = abilityMs->RecordAppWithReason(pid, uid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: RecordAppWithReason
 * SubFunction: NA
 * FunctionPoints: SA/Shell call with NO_PID, invalid exit reason -> ERR_INVALID_VALUE
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordAppWithReason_0200, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = -1;
    int32_t uid = 1000;
    MyFlag::flag_ = 2;
    ExitReasonCompability exitReason;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    exitReason.reason = static_cast<Reason>(11);
    auto res = abilityMs->RecordAppWithReason(pid, uid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    MyFlag::flag_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: RecordAppWithReason
 * SubFunction: NA
 * FunctionPoints: non-SA uid match -> ERR_INVALID_VALUE; uid mismatch -> ERR_PERMISSION_DENIED
 */
HWTEST_F(AbilityManagerServiceFirstTest, RecordAppWithReason_0300, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    MyFlag::flag_ = 0;
    ExitReasonCompability exitReason;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    int32_t pid = IPCSkeleton::GetCallingPid();
    int32_t uid = IPCSkeleton::GetCallingUid();
    auto res = abilityMs->RecordAppWithReason(pid, uid, exitReason);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    uid += 1;
    res = abilityMs->RecordAppWithReason(pid, uid, exitReason);
    EXPECT_EQ(res, ERR_PERMISSION_DENIED);
}

/*
 * Feature: AbilityManagerService
 * Function: CheckCallAbilityPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallAbilityPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckCallAbilityPermission_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::APP_SERVICE;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    Want want;
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    AbilityRequest abilityRequest;
    abilityRequest.callerToken = nullptr;
    EXPECT_NE(abilityMs_->CheckCallAbilityPermission(abilityRequest, false), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: CheckCallAbilityPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallAbilityPermission
 */
HWTEST_F(AbilityManagerServiceFirstTest, CheckCallAbilityPermission_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::UI_SERVICE;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    Want want;
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    AbilityRequest abilityRequest;
    abilityRequest.callerToken = abilityRecord->GetToken();
    EXPECT_EQ(abilityMs_->CheckCallAbilityPermission(abilityRequest, false), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest CheckCallAbilityPermission_004 end");
}

/**
 * @tc.name: StartSelfUIAbilityInChildProcess_0100
 * @tc.desc: Test StartSelfUIAbilityInChildProcess with device not supported
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSelfUIAbilityInChildProcess_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    Want want;
    want.SetElementName("com.test.bundle", "TestAbility");
    std::string specifiedFlag = "testFlag";
    sptr<IRemoteObject> callerToken = nullptr;
    AppUtils::GetInstance().isSupportNativeUIAbility_.isLoaded = true;
    AppUtils::GetInstance().isSupportNativeUIAbility_.value = false;
    auto res = abilityMs_->StartSelfUIAbilityInChildProcess(want, specifiedFlag, callerToken);
    EXPECT_EQ(res, ERR_CAPABILITY_NOT_SUPPORT);
}

/**
 * @tc.name: StartSelfUIAbilityInChildProcess_0200
 * @tc.desc: Test StartSelfUIAbilityInChildProcess with null callerToken
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSelfUIAbilityInChildProcess_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    Want want;
    want.SetElementName("com.test.bundle", "TestAbility");
    std::string specifiedFlag = "testFlag";
    sptr<IRemoteObject> callerToken = nullptr;
    AppUtils::GetInstance().isSupportNativeUIAbility_.isLoaded = true;
    AppUtils::GetInstance().isSupportNativeUIAbility_.value = true;
    auto res = abilityMs_->StartSelfUIAbilityInChildProcess(want, specifiedFlag, callerToken);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
}

/**
 * @tc.name: StartSelfUIAbilityInChildProcess_0300
 * @tc.desc: Test StartSelfUIAbilityInChildProcess with empty specifiedFlag
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSelfUIAbilityInChildProcess_0300, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    Want want;
    std::string specifiedFlag = "";
    AppExecFwk::AbilityInfo abilityInfo;
    AppExecFwk::ApplicationInfo applicationInfo;
    applicationInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    sptr<IRemoteObject> callerToken = abilityRecord->token_;
    AppUtils::GetInstance().isSupportNativeUIAbility_.isLoaded = true;
    AppUtils::GetInstance().isSupportNativeUIAbility_.value = true;
    auto res = abilityMs_->StartSelfUIAbilityInChildProcess(want, specifiedFlag, callerToken);
    EXPECT_EQ(res, START_UI_ABILITIES_NOT_SUPPORT_IMPLICIT_START);
}

/**
 * @tc.name: StartSelfUIAbilityInChildProcess_0400
 * @tc.desc: Test StartSelfUIAbilityInChildProcess with valid want
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSelfUIAbilityInChildProcess_0400, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    Want want;
    want.SetElementName("com.test.bundle", "TestAbility");
    want.SetParam("testParam", std::string("testValue"));
    std::string specifiedFlag = "testFlag";
    AppExecFwk::AbilityInfo abilityInfo;
    AppExecFwk::ApplicationInfo applicationInfo;
    applicationInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    abilityRecord->Init(AbilityRequest());
    sptr<IRemoteObject> callerToken = abilityRecord->token_;
    AppUtils::GetInstance().isSupportNativeUIAbility_.isLoaded = true;
    AppUtils::GetInstance().isSupportNativeUIAbility_.value = true;
    auto res = abilityMs_->StartSelfUIAbilityInChildProcess(want, specifiedFlag, callerToken);
    EXPECT_EQ(res, ERROR_UIABILITY_NOT_BELONG_TO_CALLER);
}

/**
 * @tc.name: GetCreatorBundleNameForSandboxClone_0100
 * @tc.desc: Test GetCreatorBundleNameForSandboxClone with permission and input creator bundle name
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetCreatorBundleNameForSandboxClone_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    std::string inputCreatorBundleName = "com.creator.bundle";
    std::string callerBundleName = "com.caller.bundle";
    uint32_t callerTokenId = 1;
    int32_t errCode = ERR_OK;

    // Mock permission check - assuming no permission by default
    std::string result = abilityMs_->GetCreatorBundleNameForSandboxClone(
        inputCreatorBundleName, callerBundleName, callerTokenId, errCode);

    // Without permission, should use caller bundle name
    EXPECT_EQ(result, callerBundleName);
    EXPECT_EQ(errCode, ERR_OK);
}

/**
 * @tc.name: GetCreatorBundleNameForSandboxClone_0200
 * @tc.desc: Test GetCreatorBundleNameForSandboxClone with empty input creator bundle name
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetCreatorBundleNameForSandboxClone_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    std::string inputCreatorBundleName;
    std::string callerBundleName = "com.caller.bundle";
    uint32_t callerTokenId = 1;
    int32_t errCode = ERR_OK;

    std::string result = abilityMs_->GetCreatorBundleNameForSandboxClone(
        inputCreatorBundleName, callerBundleName, callerTokenId, errCode);

    EXPECT_EQ(result, callerBundleName);
    EXPECT_EQ(errCode, ERR_OK);
}

/**
 * @tc.name: GetCreatorBundleNameForSandboxClone_0300
 * @tc.desc: Test GetCreatorBundleNameForSandboxClone with empty caller bundle name (error case)
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetCreatorBundleNameForSandboxClone_0300, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    std::string inputCreatorBundleName;
    std::string callerBundleName = "";
    uint32_t callerTokenId = 1;
    int32_t errCode = ERR_OK;

    std::string result = abilityMs_->GetCreatorBundleNameForSandboxClone(
        inputCreatorBundleName, callerBundleName, callerTokenId, errCode);

    EXPECT_TRUE(result.empty());
    EXPECT_EQ(errCode, ERR_INVALID_VALUE);
}

/**
 * @tc.name: GetCreatorBundleNameForSandboxClone_0400
 * @tc.desc: Test GetCreatorBundleNameForSandboxClone with input creator bundle name and no permission
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, GetCreatorBundleNameForSandboxClone_0400, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    std::string inputCreatorBundleName = "com.creator.bundle";
    std::string callerBundleName = "com.caller.bundle";
    uint32_t callerTokenId = 1;
    int32_t errCode = ERR_OK;

    std::string result = abilityMs_->GetCreatorBundleNameForSandboxClone(
        inputCreatorBundleName, callerBundleName, callerTokenId, errCode);

    // Without permission, should use caller bundle name, not the input creator bundle name
    EXPECT_EQ(result, callerBundleName);
    EXPECT_EQ(errCode, ERR_OK);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0100
 * @tc.desc: Test ProcessSandboxCloneLaunch with null sandboxCloneParams
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    std::shared_ptr<SandboxCloneParams> sandboxCloneParams = nullptr;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_TRUE(abilityInfo.bundleName.empty());
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0200
 * @tc.desc: Test ProcessSandboxCloneLaunch with sandboxCloneParams but no SANDBOX_CLONE_INDEX parameter
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "com.caller.bundle";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    // sandBoxCloneIndex defaults to 0 (not in [2000,3000]) → invalid.
    EXPECT_EQ(result, ERR_SANDBOX_CLONE_INDEX_INVALID);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0300
 * @tc.desc: Test ProcessSandboxCloneLaunch with invalid sandboxCloneIndex (below minimum)
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0300, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "com.caller.bundle";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    sandboxCloneParams->sandBoxCloneIndex = 1999;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    EXPECT_EQ(result, ERR_SANDBOX_CLONE_INDEX_INVALID);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0400
 * @tc.desc: Test ProcessSandboxCloneLaunch with invalid sandboxCloneIndex (above maximum)
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0400, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "com.caller.bundle";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    sandboxCloneParams->sandBoxCloneIndex = 3001;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    EXPECT_EQ(result, ERR_SANDBOX_CLONE_INDEX_INVALID);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0500
 * @tc.desc: Test ProcessSandboxCloneLaunch with empty caller bundle name
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0500, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.target.bundle", "TestAbility", "entry");
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    sandboxCloneParams->sandBoxCloneIndex = 2000;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    // Should fail due to empty caller bundle name
    EXPECT_EQ(result, ERR_INVALID_VALUE);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0600
 * @tc.desc: Test ProcessSandboxCloneLaunch with negative sandboxCloneIndex
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0600, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "com.caller.bundle";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    sandboxCloneParams->sandBoxCloneIndex = -1;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    EXPECT_EQ(result, ERR_SANDBOX_CLONE_INDEX_INVALID);
}

/**
 * @tc.name: ProcessSandboxCloneLaunch_0700
 * @tc.desc: Test ProcessSandboxCloneLaunch with sandboxCloneIndex = 0
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ProcessSandboxCloneLaunch_0700, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    auto sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    sandboxCloneParams->callerBundleName = "com.caller.bundle";
    sandboxCloneParams->callerUid = 1000;
    sandboxCloneParams->callerTokenId = 1;
    sandboxCloneParams->sandBoxCloneIndex = 0;
    int32_t userId = 100;
    AppExecFwk::AbilityInfo abilityInfo;

    int32_t result = abilityMs_->ProcessSandboxCloneLaunch(
        want, sandboxCloneParams, userId, abilityInfo);

    // sandBoxCloneIndex = 0 (not in [2000,3000]) → invalid.
    EXPECT_EQ(result, ERR_SANDBOX_CLONE_INDEX_INVALID);
}

/**
 * @tc.name: StartAbilityForOptionInner_SandboxClone_002
 * @tc.desc: Test StartAbilityForOptionInner with PARAM_APP_CLONE_INDEX_KEY=2000 (sandbox clone index)
 *           and null callerToken. Null callerToken means callerRecord is nullptr.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityForOptionInner_SandboxClone_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    MyFlag::flag_ = 1;

    Want want;
    // 2000 is a sandbox clone index (range [2000, 3000]), not a valid app clone index (range [0, 1000]).
    want.SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, 2000);
    StartOptions startOptions;
    const sptr<IRemoteObject> callerToken = nullptr;
    int32_t userId = 0;
    int requestCode = 0;
    bool isStartAsCaller = false;
    uint32_t specifyTokenId = 0;
    bool isImplicit = false;

    auto result = abilityMs_->StartAbilityForOptionInner(want, startOptions, callerToken, false, userId, requestCode,
        isStartAsCaller, specifyTokenId, isImplicit);
    EXPECT_EQ(result, ERR_APP_CLONE_INDEX_INVALID);
    MyFlag::flag_ = 0;
}

/**
 * @tc.name: StartAbilityForOptionInner_SandboxClone_003
 * @tc.desc: Test StartAbilityForOptionInner with non-null unverified callerToken. The
 *           VerificationAllToken gate (before the sandbox clone block) returns false because
 *           subManagersHelper_ is null in a fresh service → ERR_INVALID_CALLER. Confirms the
 *           sandbox clone adaptation does not bypass the existing token verification gate.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityForOptionInner_SandboxClone_003, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    MyFlag::flag_ = 1;

    Want want;
    StartOptions startOptions;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(callerToken, nullptr);
    int32_t userId = 0;
    int requestCode = 0;
    bool isStartAsCaller = false;
    uint32_t specifyTokenId = 0;
    bool isImplicit = false;

    auto result = abilityMs_->StartAbilityForOptionInner(want, startOptions, callerToken, false, userId, requestCode,
        isStartAsCaller, specifyTokenId, isImplicit);
    EXPECT_EQ(result, ERR_INVALID_CALLER);
    MyFlag::flag_ = 0;
}

/**
 * @tc.name: StartAbilityForOptionInner_SandboxClone_004
 * @tc.desc: Test StartAbilityForOptionInner non-sandbox path with interceptor set and implicit
 *           start. Confirms the sandbox clone adaptation does not interfere with the implicit
 *           start path when no sandbox clone is involved, and isWebSandBoxClone is set false.
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartAbilityForOptionInner_SandboxClone_004, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    MyFlag::flag_ = 1;

    Want want;
    StartOptions startOptions;
    const sptr<IRemoteObject> callerToken = nullptr;
    int32_t userId = 0;
    int requestCode = 0;
    bool isStartAsCaller = false;
    uint32_t specifyTokenId = 0;
    bool isImplicit = true;

    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();

    auto result = abilityMs_->StartAbilityForOptionInner(want, startOptions, callerToken, false, userId, requestCode,
        isStartAsCaller, specifyTokenId, isImplicit);
    EXPECT_EQ(result, ERR_IMPLICIT_START_ABILITY_FAIL);
    MyFlag::flag_ = 0;
}

/**
 * @tc.name: StartSandboxCloneAbility_0100
 * @tc.desc: Test StartSandboxCloneAbility with valid parameters but no CLI tool token
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSandboxCloneAbility_0100, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    SandboxCloneParams params;
    params.callerBundleName = "com.caller.bundle";
    params.callerUid = 1000;
    params.callerTokenId = 1;
    params.sandBoxCloneIndex = 2000;

    int32_t result = abilityMs_->StartSandboxCloneAbility(want, params);

    // Should fail due to no CLI tool token
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
}

/**
 * @tc.name: StartSandboxCloneAbility_0200
 * @tc.desc: Test StartSandboxCloneAbility without sandBoxCloneIndex in params
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSandboxCloneAbility_0200, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    SandboxCloneParams params;
    params.callerBundleName = "com.caller.bundle";
    params.callerUid = 1000;
    params.callerTokenId = 1;

    int32_t result = abilityMs_->StartSandboxCloneAbility(want, params);

    // Should fail due to no CLI tool token
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
}

/**
 * @tc.name: StartSandboxCloneAbility_0300
 * @tc.desc: Test StartSandboxCloneAbility with invalid sandboxCloneIndex
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, StartSandboxCloneAbility_0300, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);

    Want want;
    SandboxCloneParams params;
    params.callerBundleName = "com.caller.bundle";
    params.callerUid = 1000;
    params.callerTokenId = 1;
    params.sandBoxCloneIndex = 1999;

    int32_t result = abilityMs_->StartSandboxCloneAbility(want, params);

    // Should fail due to no CLI tool token (even before index validation)
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
}

/**
 * @tc.name: IsWebSandBoxClone_0100
 * @tc.desc: Test isWebSandBoxClone functionality through AbilityRequest
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsWebSandBoxClone_0100, TestSize.Level1)
{
    // Test the isWebSandBoxClone flag in AbilityRequest
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = true;

    EXPECT_TRUE(abilityRequest.isWebSandBoxClone);
}

/**
 * @tc.name: IsWebSandBoxClone_0200
 * @tc.desc: Test isWebSandBoxClone set to false
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsWebSandBoxClone_0200, TestSize.Level1)
{
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = false;

    EXPECT_FALSE(abilityRequest.isWebSandBoxClone);
}

namespace {
// In-process mock for AppMgrClient, injected via AppScheduler::appMgrClient_ (reachable because the
// test TU uses `#define private public`). Overrides the AppMs call the parent-resolution path makes.
class MockAppMgrClient : public AppMgrClient {
public:
    int32_t GetRunningProcessInfoByChildProcessPid(const pid_t childPid,
        RunningProcessInfo &info) const override
    {
        if (MyFlag::mockParentHas_) {
            info.bundleNames.emplace_back("parent");
            info.state_ = static_cast<AppProcessState>(MyFlag::mockParentState_);
            info.accessTokenId_ = MyFlag::mockParentAccessTokenId_;
        }
        return 0;
    }
};
} // namespace

static void ResetUnknownCallerBgMock()
{
    MyFlag::flag_ = 0;
    MyFlag::mockParentHas_ = false;
    MyFlag::mockParentState_ = 0;
    MyFlag::mockParentAccessTokenId_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: ResolveUnknownCallerBackgroundCall
 * SubFunction: NA
 * FunctionPoints: resolve background-start permission for an unknown caller process
 */
HWTEST_F(AbilityManagerServiceFirstTest, ResolveUnknownCallerBackgroundCall_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_001 start");
    // Calling token itself holds the permission -> allow early.
    ResetUnknownCallerBgMock();
    MyFlag::flag_ = 1; // VerifyCallingPermission returns true
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    bool isBackgroundCall = true;
    EXPECT_EQ(abilityMs_->ResolveUnknownCallerBackgroundCall(1234, isBackgroundCall), ERR_OK);
    EXPECT_FALSE(isBackgroundCall);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ResolveUnknownCallerBackgroundCall
 * SubFunction: NA
 * FunctionPoints: reject when caller has no permission and no resolvable parent/host
 */
HWTEST_F(AbilityManagerServiceFirstTest, ResolveUnknownCallerBackgroundCall_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_002 start");
    // No permission, no parent (AppMs unavailable), no host (GetHostTokenId fails) -> reject.
    ResetUnknownCallerBgMock();
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    bool isBackgroundCall = true;
    EXPECT_EQ(abilityMs_->ResolveUnknownCallerBackgroundCall(1234, isBackgroundCall), ERR_INVALID_VALUE);
    EXPECT_TRUE(isBackgroundCall); // untouched on reject
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_002 end");
}


/*
 * Feature: AbilityManagerService
 * Function: ResolveUnknownCallerBackgroundCall
 * SubFunction: NA
 * FunctionPoints: parent process resolved and is foreground -> allow
 */
HWTEST_F(AbilityManagerServiceFirstTest, ResolveUnknownCallerBackgroundCall_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_005 start");
    // Calling token lacks the permission, but the parent (main) app process resolved via AppMs is
    // foreground -> allow.
    ResetUnknownCallerBgMock();
    MyFlag::mockParentHas_ = true;
    MyFlag::mockParentState_ = static_cast<int>(AppProcessState::APP_STATE_FOREGROUND);
    MyFlag::mockParentAccessTokenId_ = 9999;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    auto appScheduler = DelayedSingleton<AppScheduler>::GetInstance();
    ASSERT_NE(appScheduler, nullptr);
    appScheduler->appMgrClient_ = std::make_unique<MockAppMgrClient>();
    bool isBackgroundCall = true;
    EXPECT_EQ(abilityMs_->ResolveUnknownCallerBackgroundCall(1234, isBackgroundCall), ERR_OK);
    EXPECT_FALSE(isBackgroundCall);
    appScheduler->appMgrClient_ = std::make_unique<AppMgrClient>(); // restore real client
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolveUnknownCallerBackgroundCall_005 end");
}

namespace {
std::shared_ptr<UIAbilityRecord> MakeForegroundTestRecord(int32_t pid, AbilityState state)
{
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    if (abilityRecord != nullptr) {
        abilityRecord->SetPid(pid);
        abilityRecord->SetAbilityState(state);
    }
    return abilityRecord;
}
} // namespace

/*
 * Feature: AbilityManagerService
 * Function: IsProcessHasForegroundAbility
 * FunctionPoints: SceneBoard mode checks whether the calling pid itself holds a foreground UIAbility.
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsProcessHasForegroundAbility_001, TestSize.Level1)
{
    DirectBootTestContext context;
    constexpr int32_t testPid = 4321;
    int32_t testUid = DIRECT_BOOT_TEST_USER * AppExecFwk::Constants::BASE_USER_RANGE;
    auto manager = context.abilityManager_->subManagersHelper_->uiAbilityManagers_.at(DIRECT_BOOT_TEST_USER);
    ASSERT_NE(manager, nullptr);
    auto abilityRecord = MakeForegroundTestRecord(testPid, AbilityState::FOREGROUND);
    ASSERT_NE(abilityRecord, nullptr);
    manager->sessionAbilityMap_.emplace(1, abilityRecord);

    EXPECT_TRUE(context.abilityManager_->IsProcessHasForegroundAbility(testPid, testUid));
    EXPECT_FALSE(context.abilityManager_->IsProcessHasForegroundAbility(testPid + 1, testUid));

    abilityRecord->SetAbilityState(AbilityState::BACKGROUND);
    EXPECT_FALSE(context.abilityManager_->IsProcessHasForegroundAbility(testPid, testUid));
}

/*
 * Feature: AbilityManagerService
 * Function: IsProcessHasForegroundAbility
 * FunctionPoints: MissionList mode is simplified to the pre-hap-token dominate-screen result.
 */
HWTEST_F(AbilityManagerServiceFirstTest, IsProcessHasForegroundAbility_002, TestSize.Level1)
{
    DirectBootTestState oldState = GetDirectBootTestState();
    GetDirectBootTestState().active = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_FALSE(abilityMs->IsProcessHasForegroundAbility(4321, 0));
    GetDirectBootTestState() = oldState;
}

/*
 * Feature: AbilityManagerService
 * Name: BlockAllAppStart_NotSupported_001
 * Function: BlockAllAppStart
 * FunctionPoints: BlockAllAppStart returns ERR_PERMISSION_DENIED when not supported.
 */
HWTEST_F(AbilityManagerServiceFirstTest, BlockAllAppStart_NotSupported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = false;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    EXPECT_EQ(abilityMs_->BlockAllAppStart(true), ERR_PERMISSION_DENIED);
    cfg.value = false;
    cfg.isLoaded = false;
}

/*
 * Feature: AbilityManagerService
 * Name: BlockAllAppStart_Supported_001
 * Function: BlockAllAppStart
 * FunctionPoints: BlockAllAppStart succeeds when supported and permission granted.
 */
HWTEST_F(AbilityManagerServiceFirstTest, BlockAllAppStart_Supported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = true;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->shouldBlockAllAppStart_ = false;
    EXPECT_EQ(abilityMs_->BlockAllAppStart(true), ERR_OK);
    EXPECT_EQ(abilityMs_->shouldBlockAllAppStart_, true);
    cfg.value = false;
    cfg.isLoaded = false;
}

/*
 * Feature: AbilityManagerService
 * Name: ShouldBlockAllAppStart_NotSupported_001
 * Function: ShouldBlockAllAppStart
 * FunctionPoints: ShouldBlockAllAppStart returns false when not supported.
 */
HWTEST_F(AbilityManagerServiceFirstTest, ShouldBlockAllAppStart_NotSupported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = false;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    EXPECT_EQ(abilityMs_->ShouldBlockAllAppStart(), false);
    cfg.value = false;
    cfg.isLoaded = false;
}

/*
 * Feature: AbilityManagerService
 * Name: ShouldBlockAllAppStart_Supported_001
 * Function: ShouldBlockAllAppStart
 * FunctionPoints: ShouldBlockAllAppStart returns the flag when supported.
 */
HWTEST_F(AbilityManagerServiceFirstTest, ShouldBlockAllAppStart_Supported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = true;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->shouldBlockAllAppStart_ = true;
    EXPECT_EQ(abilityMs_->ShouldBlockAllAppStart(), true);
    cfg.value = false;
    cfg.isLoaded = false;
}

/*
 * Feature: AbilityManagerService
 * Name: InitInterceptor_BlockAllAppStart_NotSupported_001
 * Function: InitInterceptor
 * FunctionPoints: InitInterceptor does not create BlockAllAppStartInterceptor when not supported.
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitInterceptor_BlockAllAppStart_NotSupported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = false;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->InitInterceptor();
    EXPECT_FALSE(abilityMs_->interceptorExecuter_->HasInterceptor("BlockAllAppStart"));
    cfg.value = false;
    cfg.isLoaded = false;
}

/*
 * Feature: AbilityManagerService
 * Name: InitInterceptor_BlockAllAppStart_Supported_001
 * Function: InitInterceptor
 * FunctionPoints: InitInterceptor creates BlockAllAppStartInterceptor when supported.
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitInterceptor_BlockAllAppStart_Supported_001, TestSize.Level1)
{
    auto &cfg = AppUtils::GetInstance().isSupportBlockAllAppStart_;
    cfg.value = true;
    cfg.isLoaded = true;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->InitInterceptor();
    EXPECT_TRUE(abilityMs_->interceptorExecuter_->HasInterceptor("BlockAllAppStart"));
    cfg.value = false;
    cfg.isLoaded = false;
}

namespace {
// IWantSender whose AsObject() returns null, to hit the "obj null" branch of RegisterWantAgentHolder.
class MockIWantSenderNullObj : public IWantSender {
public:
    sptr<IRemoteObject> AsObject() override
    {
        return nullptr;
    }
};

// MockAppMgrService subclass that records/controls RegisterApplicationStateObserver result.
class MockAppMgrServiceForWantAgent : public AppExecFwk::MockAppMgrService {
public:
    int32_t RegisterApplicationStateObserver(const sptr<AppExecFwk::IApplicationStateObserver> &observer,
        const std::vector<std::string> &bundleNameList = {}) override
    {
        registerCount_++;
        registeredObserver_ = observer;
        return registerResult_;
    }
    int32_t registerResult_ = 0;
    int32_t registerCount_ = 0;
    sptr<AppExecFwk::IApplicationStateObserver> registeredObserver_ = nullptr;
};
} // namespace

/*
 * Feature: AbilityManagerService
 * Function: RegisterWantAgentHolder
 * SubFunction: NA
 * FunctionPoints: RegisterWantAgentHolder handles null target
 * @tc.name: RegisterWantAgentHolder_001
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterWantAgentHolder_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    EXPECT_NO_FATAL_FAILURE(abilityMs_->RegisterWantAgentHolder(nullptr));
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterWantAgentHolder
 * SubFunction: NA
 * FunctionPoints: RegisterWantAgentHolder marks shared for a local record
 * @tc.name: RegisterWantAgentHolder_002
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterWantAgentHolder_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    sptr<PendingWantRecord> record = new (std::nothrow) PendingWantRecord();
    ASSERT_NE(record, nullptr);
    record->SetCreatorPid(-1);
    sptr<IWantSender> target = record;
    abilityMs_->RegisterWantAgentHolder(target);
    EXPECT_TRUE(record->GetShared());
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterWantAgentHolder
 * SubFunction: NA
 * FunctionPoints: RegisterWantAgentHolder returns when AsObject is null
 * @tc.name: RegisterWantAgentHolder_003
 */
HWTEST_F(AbilityManagerServiceFirstTest, RegisterWantAgentHolder_003, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    sptr<IWantSender> target = new (std::nothrow) MockIWantSenderNullObj();
    ASSERT_NE(target, nullptr);
    EXPECT_NO_FATAL_FAILURE(abilityMs_->RegisterWantAgentHolder(target));
}

/*
 * Feature: AbilityManagerService
 * Function: InitWantAgentAppStateObserver
 * SubFunction: NA
 * FunctionPoints: AppMgr unavailable, observer stays null
 * @tc.name: InitWantAgentAppStateObserver_001
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitWantAgentAppStateObserver_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    AppMgrUtil::appMgr_ = nullptr;
    abilityMs_->InitWantAgentAppStateObserver();
    EXPECT_EQ(abilityMs_->wantAgentAppStateObserver_, nullptr);
    AppMgrUtil::appMgr_ = nullptr;
}

/*
 * Feature: AbilityManagerService
 * Function: InitWantAgentAppStateObserver
 * SubFunction: NA
 * FunctionPoints: register success, observer created
 * @tc.name: InitWantAgentAppStateObserver_002
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitWantAgentAppStateObserver_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockAppMgr = sptr<MockAppMgrServiceForWantAgent>::MakeSptr();
    ASSERT_NE(mockAppMgr, nullptr);
    mockAppMgr->registerResult_ = 0;
    AppMgrUtil::appMgr_ = mockAppMgr;
    abilityMs_->InitWantAgentAppStateObserver();
    EXPECT_NE(abilityMs_->wantAgentAppStateObserver_, nullptr);
    EXPECT_EQ(mockAppMgr->registerCount_, 1);
    AppMgrUtil::appMgr_ = nullptr;
}

/*
 * Feature: AbilityManagerService
 * Function: InitWantAgentAppStateObserver
 * SubFunction: NA
 * FunctionPoints: register fails, observer reset to null
 * @tc.name: InitWantAgentAppStateObserver_003
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitWantAgentAppStateObserver_003, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockAppMgr = sptr<MockAppMgrServiceForWantAgent>::MakeSptr();
    ASSERT_NE(mockAppMgr, nullptr);
    mockAppMgr->registerResult_ = ERR_INVALID_VALUE;
    AppMgrUtil::appMgr_ = mockAppMgr;
    abilityMs_->InitWantAgentAppStateObserver();
    EXPECT_EQ(abilityMs_->wantAgentAppStateObserver_, nullptr);
    AppMgrUtil::appMgr_ = nullptr;
}

/*
 * Feature: AbilityManagerService
 * Function: InitWantAgentAppStateObserver
 * SubFunction: NA
 * FunctionPoints: idempotent, second call does not re-register
 * @tc.name: InitWantAgentAppStateObserver_004
 */
HWTEST_F(AbilityManagerServiceFirstTest, InitWantAgentAppStateObserver_004, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockAppMgr = sptr<MockAppMgrServiceForWantAgent>::MakeSptr();
    ASSERT_NE(mockAppMgr, nullptr);
    mockAppMgr->registerResult_ = 0;
    AppMgrUtil::appMgr_ = mockAppMgr;
    abilityMs_->InitWantAgentAppStateObserver();
    abilityMs_->InitWantAgentAppStateObserver();
    EXPECT_NE(abilityMs_->wantAgentAppStateObserver_, nullptr);
    EXPECT_EQ(mockAppMgr->registerCount_, 1);
    AppMgrUtil::appMgr_ = nullptr;
}

/*
 * Feature: AbilityManagerService
 * Function: HandleWantAgentAppDied
 * SubFunction: NA
 * FunctionPoints: subManagersHelper_ is null, return directly
 * @tc.name: HandleWantAgentAppDied_001
 */
HWTEST_F(AbilityManagerServiceFirstTest, HandleWantAgentAppDied_001, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    EXPECT_NO_FATAL_FAILURE(abilityMs_->HandleWantAgentAppDied("com.test.bundle", 100));
}

/*
 * Feature: SubManagersHelper
 * Function: HandlePendingWantDeathCleanup
 * SubFunction: NA
 * FunctionPoints: empty pendingWantManagers_, no crash
 * @tc.name: HandlePendingWantDeathCleanup_001
 */
HWTEST_F(AbilityManagerServiceFirstTest, HandlePendingWantDeathCleanup_001, TestSize.Level1)
{
    auto helper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(helper, nullptr);
    EXPECT_NO_FATAL_FAILURE(helper->HandlePendingWantDeathCleanup("com.test.bundle", 100));
}

/*
 * Feature: SubManagersHelper
 * Function: HandlePendingWantDeathCleanup
 * SubFunction: NA
 * FunctionPoints: iterate managers (null skipped), call DeleteUnsharedRecordsOnDeath
 * @tc.name: HandlePendingWantDeathCleanup_002
 */
HWTEST_F(AbilityManagerServiceFirstTest, HandlePendingWantDeathCleanup_002, TestSize.Level1)
{
    auto helper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(helper, nullptr);
    helper->pendingWantManagers_[0] = nullptr;
    helper->pendingWantManagers_[1] = std::make_shared<PendingWantManager>();
    EXPECT_NO_FATAL_FAILURE(helper->HandlePendingWantDeathCleanup("com.test.bundle", 100));
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ResolvePickerByTargetType_0100
 * @tc.desc: Test ResolvePickerByTargetType with targetType not in pickerMap
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ResolvePickerByTargetType_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolvePickerByTargetType_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    sptr<SessionInfo> sessionInfo = new (std::nothrow) SessionInfo();
    ASSERT_NE(sessionInfo, nullptr);
    std::string targetType = "invalid_target_type_for_test";
    int32_t userId = USER_ID_U100;
    auto ret = abilityMs->ResolvePickerByTargetType(sessionInfo, targetType, userId);
    EXPECT_EQ(ret, ERR_INVALID_EXTENSION_TYPE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolvePickerByTargetType_0100 end");
}

/**
 * @tc.name: AbilityManagerServiceFirstTest_ResolvePickerByTargetType_0200
 * @tc.desc: Test ResolvePickerByTargetType with targetType in pickerMap but bms unavailable
 * @tc.type: FUNC
 */
HWTEST_F(AbilityManagerServiceFirstTest, ResolvePickerByTargetType_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolvePickerByTargetType_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    std::string targetType = "test_picker_type";
    auto& pickerMap = AmsConfigurationParameter::GetInstance().picker_;
    pickerMap[targetType] = "picker_test";
    sptr<SessionInfo> sessionInfo = new (std::nothrow) SessionInfo();
    ASSERT_NE(sessionInfo, nullptr);
    int32_t userId = USER_ID_U100;
    auto ret = abilityMs->ResolvePickerByTargetType(sessionInfo, targetType, userId);
    EXPECT_EQ(ret, ABILITY_SERVICE_NOT_CONNECTED);
    pickerMap.erase(targetType);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceFirstTest ResolvePickerByTargetType_0200 end");
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_DirectBootAdmissionSkipsAfterUnlockGates, TestSize.Level1)
{
    DirectBootTestContext context;
    GetDirectBootTestState().ready = false;
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, true));
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, false));
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, true, false));
    GetDirectBootTestState().ready = true;
    EXPECT_TRUE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, true));
    EXPECT_TRUE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, true, false));
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, false));
    context.service_->AddHandledAutoStartupUsers(DIRECT_BOOT_TEST_USER);
    AbilityEventMapManager::GetInstance().AddPendingUserId(DIRECT_BOOT_TEST_USER);
    EXPECT_TRUE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, true));
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, false));
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DEFAULT_INVAL_VALUE, false, true));
    context.abilityManager_->abilityAutoStartupService_.reset();
    EXPECT_FALSE(context.abilityManager_->IsAutoStartupAllowed(DIRECT_BOOT_TEST_USER, false, true));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_MixedModesDoNotConsumeAfterUnlockStartup, TestSize.Level1)
{
    DirectBootTestContext context;
    context.Register(context.Target("direct.first"));
    context.Register(context.Target("afterUnlock", false));
    context.Register(context.Target("direct.second"));
    auto &events = AbilityEventMapManager::GetInstance();
    events.AddPendingUserId(DIRECT_BOOT_TEST_USER);
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.first", "direct.second"}));
    EXPECT_TRUE(events.IsPendingUser(DIRECT_BOOT_TEST_USER));
    EXPECT_FALSE(context.service_->FindHandledAutoStartupUsers(DIRECT_BOOT_TEST_USER));
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, false);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched,
        (std::vector<std::string>{"direct.first", "direct.second", "afterUnlock"}));
    EXPECT_FALSE(events.IsPendingUser(DIRECT_BOOT_TEST_USER));
    EXPECT_TRUE(context.service_->FindHandledAutoStartupUsers(DIRECT_BOOT_TEST_USER));
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, true, false);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched,
        (std::vector<std::string>{"direct.first", "direct.second", "afterUnlock", "afterUnlock"}));
    EXPECT_TRUE(context.service_->FindHandledAutoStartupUsers(DIRECT_BOOT_TEST_USER));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_TenTargetsAreLaunchedSequentially, TestSize.Level1)
{
    DirectBootTestContext context;
    std::vector<std::string> expected;
    for (size_t index = 0; index < 10; ++index) {
        expected.push_back("direct.queue" + std::to_string(index));
        context.Register(context.Target(expected.back()));
    }
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    ASSERT_EQ(context.abilityManager_->launched.size(), 1);
    EXPECT_EQ(context.abilityManager_->launched.front(), expected.front());
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, expected);
    EXPECT_EQ(context.abilityManager_->launchUsers, std::vector<int32_t>(10, DIRECT_BOOT_TEST_USER));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_HiddenUIStartupTakesPriorityAndRetries, TestSize.Level1)
{
    DirectBootTestContext context;
    HiddenStartWithoutStatusBarContext hiddenStartContext;
    auto hidden = context.Target("direct.hidden");
    hidden.isHiddenStart = true;
    hidden.retryCount = TEST_RETRY_COUNT;
    auto following = context.Target("direct.following");
    EXPECT_FALSE(DelayedSingleton<AbilityManagerService>::GetInstance()->IsSupportStatusBarByUserId(
        DIRECT_BOOT_TEST_USER));
    EXPECT_CALL(*context.handler_, SubmitTaskInner(_, _)).Times(AnyNumber());
    EXPECT_CALL(*context.handler_, SubmitTaskInner(_, Field(&TaskAttribute::taskName_, "StartAutoStartupApps")))
        .Times(TEST_RETRY_COUNT + 2);

    context.StartQueue({hidden, following});
    EXPECT_TRUE(context.abilityManager_->launched.empty());
    context.DrainTasks();

    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{following.bundleName}));
    EXPECT_EQ(context.abilityManager_->launchUsers, (std::vector<int32_t>{DIRECT_BOOT_TEST_USER}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_NonUIQueueItemsUseOrdinaryStartup, TestSize.Level1)
{
    DirectBootTestContext context;
    std::vector<AutoStartupInfo> infos;
    std::vector<std::string> expected;
    for (bool hidden : {false, true}) {
        for (bool directBoot : {false, true}) {
            auto info = context.Target("direct.nonui" + std::to_string(infos.size()), directBoot);
            info.abilityTypeName = AbilityRuntime::EXTENSION_TYPE_SERVICE_EXTENSION;
            info.isHiddenStart = hidden;
            infos.push_back(info);
            expected.push_back(info.bundleName);
        }
    }

    context.StartQueue(infos);
    context.DrainTasks();

    EXPECT_EQ(context.abilityManager_->launched, expected);
    EXPECT_EQ(context.abilityManager_->launchUsers, std::vector<int32_t>(infos.size(), DIRECT_BOOT_TEST_USER));
    EXPECT_TRUE(context.startAbilityContext_->interceptor_->params.empty());
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_RetryIsBoundedAndDoesNotRepeatSuccessfulItem, TestSize.Level1)
{
    DirectBootTestContext context;
    auto failing = context.Target("direct.failure");
    auto valid = context.Target("direct.success");
    failing.retryCount = TEST_RETRY_COUNT;
    context.Register(failing);
    context.Register(valid);
    context.abilityManager_->failedBundle = failing.bundleName;
    context.StartQueue({failing, valid});
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched,
        (std::vector<std::string>{"direct.failure", "direct.success", "direct.failure", "direct.failure"}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_UnlockDoesNotCancelQueuedRequests, TestSize.Level1)
{
    DirectBootTestContext context;
    auto first = context.Target("direct.before");
    auto next = context.Target("direct.after");
    context.Register(first);
    context.Register(next);
    context.StartQueue({first, next});
    UserController::GetInstance().SetUserLockStatus(DIRECT_BOOT_TEST_USER, UserLockStatus::USER_UNLOCKED);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.before", "direct.after"}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_SceneBoardRejectsInvalidSessionOrHandler, TestSize.Level1)
{
    DirectBootTestContext context;
    context.PrepareSceneBoard();
    auto manager = context.abilityManager_->subManagersHelper_->uiAbilityManagers_.at(DIRECT_BOOT_TEST_USER);
    manager->SetRootSceneSession(context.rootSession_);
    context.abilityManager_->SetRootSceneSession(nullptr);
    EXPECT_TRUE(context.tasks_.empty());
    EXPECT_EQ(manager->GetRootSceneSession(), context.rootSession_);
    sptr<IRemoteObject> invalidSession = new RootSceneToken();
    context.abilityManager_->SetRootSceneSession(invalidSession);
    EXPECT_TRUE(context.tasks_.empty());
    EXPECT_EQ(manager->GetRootSceneSession(), context.rootSession_);
    context.abilityManager_->taskHandler_.reset();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    EXPECT_TRUE(context.tasks_.empty());
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_SceneBoardDoesNotCheckDeviceType, TestSize.Level1)
{
    DirectBootTestContext context;
    context.PrepareSceneBoard();
    for (const auto &device : {"default", "2in1"}) {
        GetDirectBootTestState().deviceType = device;
        context.abilityManager_->SetRootSceneSession(context.rootSession_);
        EXPECT_EQ(context.tasks_.size(), 1);
        context.DrainTasks();
    }
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_SceneBoardDoesNotRemapUserZero, TestSize.Level1)
{
    DirectBootTestContext context;
    context.Register(context.Target("direct.foreground"));
    auto info = context.Target("direct.caller");
    info.userId = 0;
    info.setterUserId = 0;
    GetDirectBootTestState().targets.at(info.bundleName).userId = 0;
    context.Register(info);
    GetDirectBootTestState().callingUid = 0;
    context.PrepareSceneBoard();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    ASSERT_EQ(context.tasks_.size(), 1);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.caller"}));
    EXPECT_EQ(context.abilityManager_->launchUsers, (std::vector<int32_t>{0}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_SceneBoardUsesCallingUserWithoutAccountLookup, TestSize.Level1)
{
    DirectBootTestContext context;
    context.Register(context.Target("direct.foreground"));
    auto info = context.Target("direct.caller");
    info.userId = OTHER_USER;
    info.setterUserId = OTHER_USER;
    GetDirectBootTestState().targets.at(info.bundleName).userId = OTHER_USER;
    context.Register(info);
    GetDirectBootTestState().callingUid = OTHER_USER * 200000 + 12345;
    context.PrepareSceneBoard();
    auto foregroundManager = std::make_shared<UIAbilityLifecycleManager>(DIRECT_BOOT_TEST_USER);
    context.abilityManager_->subManagersHelper_->uiAbilityManagers_[DIRECT_BOOT_TEST_USER] = foregroundManager;
    GetDirectBootTestState().accountCalls = 0;
    GetDirectBootTestState().accountFailureCall = 1;
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    EXPECT_EQ(GetDirectBootTestState().accountCalls, 0);
    EXPECT_EQ(foregroundManager->GetRootSceneSession(), nullptr);
    EXPECT_EQ(context.abilityManager_->subManagersHelper_->uiAbilityManagers_.at(OTHER_USER)->GetRootSceneSession(),
        context.rootSession_);
    ASSERT_EQ(context.tasks_.size(), 1);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.caller"}));
    EXPECT_EQ(context.abilityManager_->launchUsers, (std::vector<int32_t>{OTHER_USER}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_SceneBoardRejectsMissingCallingUserManager, TestSize.Level1)
{
    DirectBootTestContext context;
    context.PrepareSceneBoard();
    context.abilityManager_->subManagersHelper_->uiAbilityManagers_.clear();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    EXPECT_TRUE(context.tasks_.empty());
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_RepeatedSceneBoardReadySchedulesAgain, TestSize.Level1)
{
    DirectBootTestContext context;
    context.Register(context.Target("direct.scb"));
    context.PrepareSceneBoard();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    context.DrainTasks();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.scb", "direct.scb"}));
    UserController::GetInstance().SetUserLockStatus(DIRECT_BOOT_TEST_USER, UserLockStatus::USER_UNLOCKED);
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.scb", "direct.scb", "direct.scb"}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_QueuedSceneBoardTaskDoesNotRetainDestroyedService, TestSize.Level1)
{
    DirectBootTestContext context;
    context.PrepareSceneBoard();
    context.abilityManager_->SetRootSceneSession(context.rootSession_);
    ASSERT_EQ(context.tasks_.size(), 1);
    std::weak_ptr<RecordingAbilityManager> weak = context.abilityManager_;
    context.abilityManager_.reset();
    EXPECT_TRUE(weak.expired());
    context.DrainTasks();
    EXPECT_EQ(GetDirectBootTestState().tokenQueries, 0);
}
HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_CancelAfterQueryDoesNotChangeQueuedSnapshot, TestSize.Level1)
{
    DirectBootTestContext context;
    auto first = context.Target("direct.first");
    auto next = context.Target("direct.next");
    context.Register(first);
    context.Register(next);
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    ASSERT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.first"}));
    ASSERT_EQ(context.service_->InnerCancelApplicationAutoStartup(next), ERR_OK);
    ASSERT_EQ(context.store_->entries.size(), 1);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.first", "direct.next"}));
    context.abilityManager_->launched.clear();
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{"direct.first"}));
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_QueryFailureDoesNotLaunch, TestSize.Level1)
{
    DirectBootTestContext context;
    context.Register(context.Target("direct.query"));
    context.store_->readResult = DistributedKv::Status::ERROR;
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    EXPECT_TRUE(context.abilityManager_->launched.empty());
    EXPECT_TRUE(context.tasks_.empty());
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_MissingHandlerDoesNotLaunch, TestSize.Level1)
{
    DirectBootTestContext context;
    auto info = context.Target("direct.handler");
    context.Register(info);
    context.abilityManager_->taskHandler_.reset();
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    context.StartQueue({info});
    EXPECT_TRUE(context.abilityManager_->launched.empty());
    EXPECT_TRUE(context.tasks_.empty());
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_QueriesOnlyLaunchTargetsForTheSelectedUser, TestSize.Level1)
{
    DirectBootTestContext context;
    auto first = context.Target("direct.user100");
    auto other = context.Target("direct.user101");
    other.userId = OTHER_USER;
    other.setterUserId = OTHER_USER;
    GetDirectBootTestState().targets[other.bundleName].userId = OTHER_USER;
    context.Register(first);
    context.Register(other);
    context.abilityManager_->StartAutoStartupApps(DIRECT_BOOT_TEST_USER, false, true);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{first.bundleName}));
    context.abilityManager_->StartAutoStartupApps(OTHER_USER, false, true);
    context.DrainTasks();
    EXPECT_EQ(context.abilityManager_->launched, (std::vector<std::string>{first.bundleName, other.bundleName}));
    EXPECT_EQ(context.abilityManager_->launchUsers, (std::vector<int32_t>{DIRECT_BOOT_TEST_USER, OTHER_USER}));
}

namespace {
class DirectBootKillClient : public AppMgrClient {
public:
    MOCK_METHOD(AppMgrResultCode, KillApplication,
        (const std::string &, bool, int32_t, const std::string &, int32_t), (override));
};

class DirectBootKillContext : public DirectBootTestContext {
public:
    DirectBootKillContext()
    {
        auto scheduler = DelayedSingleton<AppScheduler>::GetInstance();
        oldClient_ = std::move(scheduler->appMgrClient_);
        auto client = std::make_unique<StrictMock<DirectBootKillClient>>();
        client_ = client.get();
        scheduler->appMgrClient_ = std::move(client);
        abilityManager_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    }

    ~DirectBootKillContext()
    {
        DelayedSingleton<AppScheduler>::GetInstance()->appMgrClient_ = std::move(oldClient_);
    }

    std::shared_ptr<AbilityRecord> SceneBoardRecord()
    {
        AbilityRequest request;
        request.abilityInfo.bundleName = AbilityConfig::SCENEBOARD_BUNDLE_NAME;
        request.abilityInfo.name = AbilityConfig::SCENEBOARD_ABILITY_NAME;
        request.abilityInfo.type = AbilityType::EXTENSION;
        auto record = AbilityRecord::CreateAbilityRecord(request);
        if (record != nullptr) {
            record->SetOwnerMissionUserId(DIRECT_BOOT_TEST_USER);
        }
        return record;
    }

    StrictMock<DirectBootKillClient> *client_ = nullptr;
    std::unique_ptr<AppMgrClient> oldClient_;
};
} // namespace

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbDeathKillsOnlyEnabledDirectBootApps, TestSize.Level1)
{
    DirectBootKillContext context;
    context.Register(context.Target("direct.app"));
    context.Register(context.Target("normal.app", false));
    context.Register(context.Target("disabled.app"), false);
    auto other = context.Target("other.user");
    other.userId = OTHER_USER;
    context.Register(other);
    auto record = context.SceneBoardRecord();
    ASSERT_NE(record, nullptr);
    ASSERT_TRUE(record->IsSceneBoard());
    EXPECT_CALL(*context.client_, KillApplication("direct.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    context.abilityManager_->OnAbilityDied(record);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_OtherAbilityDeathDoesNotKillApps, TestSize.Level1)
{
    DirectBootKillContext context;
    context.Register(context.Target("direct.app"));
    auto record = MockAbilityRecord(AbilityType::EXTENSION);
    ASSERT_NE(record, nullptr);
    record->SetOwnerMissionUserId(DIRECT_BOOT_TEST_USER);
    EXPECT_CALL(*context.client_, KillApplication(_, _, _, _, _)).Times(0);
    context.abilityManager_->OnAbilityDied(nullptr);
    context.abilityManager_->OnAbilityDied(record);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupDeduplicatesAppsAndSeparatesClones, TestSize.Level1)
{
    DirectBootKillContext context;
    auto first = context.Target("direct.app");
    context.Register(first);
    auto second = first;
    second.abilityName = "SecondAbility";
    context.Register(second);
    auto clone = first;
    clone.appCloneIndex = 1;
    context.Register(clone);
    EXPECT_CALL(*context.client_, KillApplication("direct.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    EXPECT_CALL(*context.client_, KillApplication("direct.app", false, 1,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupContinuesAfterKillFailure, TestSize.Level1)
{
    DirectBootKillContext context;
    context.Register(context.Target("first.app"));
    context.Register(context.Target("second.app"));
    InSequence sequence;
    EXPECT_CALL(*context.client_, KillApplication("first.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(ERROR_KILL_APPLICATION));
    EXPECT_CALL(*context.client_, KillApplication("second.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupDoesNotChangeRegistrationAfterUnlock, TestSize.Level1)
{
    DirectBootKillContext context;
    context.Register(context.Target("direct.app"));
    auto entries = context.store_->entries;
    auto writes = context.store_->writes;
    UserController::GetInstance().DeleteUserLockStatus(DIRECT_BOOT_TEST_USER);
    UserController::GetInstance().SetUserLockStatus(DIRECT_BOOT_TEST_USER, UserLockStatus::USER_UNLOCKED);
    EXPECT_CALL(*context.client_, KillApplication("direct.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
    EXPECT_EQ(context.store_->writes, writes);
    ASSERT_EQ(context.store_->entries.size(), entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        EXPECT_EQ(context.store_->entries[i].key.ToString(), entries[i].key.ToString());
        EXPECT_EQ(context.store_->entries[i].value.ToString(), entries[i].value.ToString());
    }
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupInvalidContextDoesNotKillApps, TestSize.Level1)
{
    DirectBootKillContext context;
    context.Register(context.Target("direct.app"));
    EXPECT_CALL(*context.client_, KillApplication(_, _, _, _, _)).Times(0);
    context.abilityManager_->KillDirectBootApps(-1);
    context.store_->readResult = DistributedKv::Status::ERROR;
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
    context.abilityManager_->abilityAutoStartupService_.reset();
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupUsesExecutionUserForSharedRecords, TestSize.Level1)
{
    DirectBootKillContext context;
    auto info = context.Target("shared.app");
    info.userId = 0;
    context.Register(info);
    EXPECT_CALL(*context.client_, KillApplication("shared.app", false, 0,
        "SceneBoardDiedDirectBoot", DIRECT_BOOT_TEST_USER)).WillOnce(Return(RESULT_OK));
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
}

HWTEST_F(AbilityManagerServiceFirstTest, DirectBoot_ScbCleanupSkipsInvalidAppIdentity, TestSize.Level1)
{
    DirectBootKillContext context;
    auto info = context.Target("invalid.app");
    info.appCloneIndex = -1;
    context.Register(info);
    info.appCloneIndex = AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX + 1;
    context.Register(info);
    info.appCloneIndex = 0;
    info.bundleName.clear();
    context.Register(info);
    EXPECT_CALL(*context.client_, KillApplication(_, _, _, _, _)).Times(0);
    context.abilityManager_->KillDirectBootApps(DIRECT_BOOT_TEST_USER);
}

} // namespace AAFwk
} // namespace OHOS
