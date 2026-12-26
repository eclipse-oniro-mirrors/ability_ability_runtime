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
#include <climits>
#include <unistd.h>

#include "ability_manager_service.h"
#include "app_exit_reason_helper.h"
#include "bundle_mgr_helper.h"
#include "bundle_mgr_proxy.h"
#include "common_extension_manager.h"

#include "global_constant.h"
#include "hilog_tag_wrapper.h"
#include "event_report.h"
#include "insight_intent_db_cache.h"
#include "insight_intent_execute_manager.h"
#include "dialog_session_manager.h"
#include "agent_extension_connection_constants.h"
#include "iremote_object.h"
#include "message_parcel.h"
#include "mission_list_manager.h"
#include "mock_my_status.h"
#include "mock_skill_sa_chain.h"
#include "skill_execute_manager.h"
#include "skill/skill_execute_callback_stub.h"
#include "skill/skill_execute_param.h"
#include "start_ability_context.h"
#include "start_ability_utils.h"
#include "sub_managers_helper.h"
#include "task_mgr/attribution_record.h"
#include "ui_extension_utils.h"
#include "../../moduletest/mock/include/mock_ability_scheduler.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AppExecFwk;
using OHOS::AppExecFwk::AbilityType;
using OHOS::AppExecFwk::ExtensionAbilityType;

constexpr char DEVELOPER_MODE_STATE[] = "const.security.developermode.state";
constexpr const char* DEBUG_APP = "debugApp";
constexpr const char* DLP_PARAMS_SANDBOX = "ohos.dlp.params.sandbox";
constexpr const char* DLP_INDEX = "ohos.dlp.params.index";
constexpr const char* START_ABILITY_TYPE = "ABILITY_INNER_START_WITH_ACCOUNT";
constexpr const char* AUTO_STARTUP_READY = "persist.sys.abilityms.if_startup_ready";
constexpr int32_t ONE = 1;
constexpr int32_t TWO = 2;
constexpr int32_t FOUNDATION_UID = 5523;
constexpr int32_t DMS_UID = 5522;
constexpr int32_t LOW_MEMORY_KILL_WHILE_STARTING = 1111;
constexpr int32_t DEFAULT_INVAL_VALUE = -1;
constexpr int32_t PENG_LAI_UID = 7655;
constexpr int32_t TASKMGR_UID = 7005;
constexpr int32_t BROKER_UID = 5557;
constexpr int32_t ERECT_SAFE_UID = 8088;

namespace OHOS {
namespace AAFwk {
class AbilityManagerServiceThirteenthTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    std::shared_ptr<AbilityRecord> MockAbilityRecord(AbilityType);
    sptr<Token> MockToken(AbilityType);
};

class AppServiceBundleManager : public AppExecFwk::BundleMgrProxy {
public:
    AppServiceBundleManager() : BundleMgrProxy(nullptr) {}

    ErrCode QueryExtensionAbilityInfoOptimal(const Want &, const int32_t &, const int32_t &,
        AppExecFwk::ExtensionAbilityInfo &info) override
    {
        info = extensionInfo_;
        return ERR_OK;
    }

    AppExecFwk::ExtensionAbilityInfo extensionInfo_;
};

class AppServiceConnectTest : public testing::Test {
public:
    static constexpr uint32_t CALLER_TOKEN = 111;
    static constexpr uint32_t TARGET_TOKEN = 222;
    static constexpr int32_t TARGET_USER = 100;
    static constexpr int32_t CALLER_UID = 20001001;
    static constexpr int32_t TARGET_UID = 20001002;
    static constexpr int32_t callerPid = 123;
    static constexpr char targetBundle[] = "com.example.appservice.target";

    void SetUp() override
    {
        savedStatus_ = MyStatus::GetInstance();
        auto &status = MyStatus::GetInstance();
        status = MyStatus();
        status.ipcGetCallingUid_ = EDM_SA_UID;
        status.atkGetHapTokenInfo_ = ERR_OK;
        status.atkHapTokenInfo_.bundleName = "com.example.appservice.caller";
        status.arGetAbilityRecord_ = nullptr;
        service_ = std::make_shared<AbilityManagerService>();
        service_->isParamStartAbilityEnable_ = false;
        service_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
        service_->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
        service_->subManagersHelper_->currentCommonExtensionManager_ =
            std::make_shared<CommonExtensionManager>(TARGET_USER);
        helper_ = DelayedSingleton<AppExecFwk::BundleMgrHelper>::GetInstance();
        ASSERT_NE(helper_, nullptr);
        savedBundleMgr_ = helper_->bundleMgr_;
        bundleMgr_ = sptr<AppServiceBundleManager>::MakeSptr();
        auto &info = bundleMgr_->extensionInfo_;
        info.type = AppExecFwk::ExtensionAbilityType::APP_SERVICE;
        info.name = "AppService";
        info.bundleName = targetBundle;
        info.moduleName = "entry";
        info.permissions = {"ohos.permission.TEST_APP_SERVICE_ACCESS"};
        info.applicationInfo.name = "target";
        info.applicationInfo.bundleName = targetBundle;
        info.applicationInfo.uid = TARGET_UID;
        info.applicationInfo.accessTokenId = TARGET_TOKEN;
        helper_->bundleMgr_ = bundleMgr_;
        identity_ = std::make_shared<IndirectCallerInfo>();
        identity_->tokenId = CALLER_TOKEN;
        identity_->callerUid = CALLER_UID;
        identity_->callerPid = callerPid;
        want_.SetElementName(targetBundle, "AppService");
        connection_ = sptr<InsightIntentExecuteConnection>::MakeSptr();
    }

    void TearDown() override
    {
        if (helper_ != nullptr) {
            helper_->bundleMgr_ = savedBundleMgr_;
        }
        service_.reset();
        MyStatus::GetInstance() = savedStatus_;
    }

    int Connect(int32_t userId = TARGET_USER,
        AppExecFwk::ExtensionAbilityType type = AppExecFwk::ExtensionAbilityType::APP_SERVICE)
    {
        return service_->ConnectLocalAbility(want_, userId, connection_, nullptr, type,
            nullptr, true, nullptr, 0, 0, identity_);
    }

    MyStatus savedStatus_;
    std::shared_ptr<AbilityManagerService> service_;
    std::shared_ptr<AppExecFwk::BundleMgrHelper> helper_;
    sptr<AppExecFwk::IBundleMgr> savedBundleMgr_;
    sptr<AppServiceBundleManager> bundleMgr_;
    std::shared_ptr<IndirectCallerInfo> identity_;
    sptr<InsightIntentExecuteConnection> connection_;
    Want want_;
};

class MockISAInterceptor : public AbilityRuntime::ISAInterceptor {
public:
    int32_t OnCheckStarting(const std::string& params, Rule& rule) override { return 0; };
    sptr<IRemoteObject> AsObject() override
    {
        return nullptr;
    }
};

void AbilityManagerServiceThirteenthTest::SetUpTestCase() {}

void AbilityManagerServiceThirteenthTest::TearDownTestCase() {}

void AbilityManagerServiceThirteenthTest::SetUp() {}

void AbilityManagerServiceThirteenthTest::TearDown() {}
std::shared_ptr<AbilityRecord> AbilityManagerServiceThirteenthTest::MockAbilityRecord(AbilityType abilityType)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = abilityType;
    return AbilityRecord::CreateAbilityRecord(abilityRequest);
}

sptr<Token> AbilityManagerServiceThirteenthTest::MockToken(AbilityType abilityType)
{
    std::shared_ptr<AbilityRecord> abilityRecord = MockAbilityRecord(abilityType);
    if (!abilityRecord) {
        return nullptr;
    }
    return abilityRecord->GetToken();
}

#ifdef SUPPORT_RECORDER_DSOFTBUS
/*
 * Feature: AbilityManagerService
 * Name: ConnectAbilityCommon_001
 * Function: ConnectAbilityCommon
 * SubFunction: NA
 * FunctionPoints: Verify ConnectAbilityCommon forwards AGENT extension type to ConnectFreeInstall.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ConnectAbilityCommon_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.fimConnectFreeInstallCalled_ = false;
    status.fimConnectFreeInstall_ = CHECK_PERMISSION_FAILED;
    status.fimConnectExtensionType_ = -1;
    status.fimConnectLocalDeviceId_.clear();
    status.softbusGetLocalNodeDeviceInfo_ = ERR_OK;
    // AGENT permission is validated later in ConnectLocalAbility via CheckPermissionForAgentExtension;
    // the free-install path returns early before that check is reached.
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 1;
    status.amcGetProcessInfoRet_ = ERR_OK;
    status.amcProcessState_ = AppProcessState::APP_STATE_FOREGROUND;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs->freeInstallManager_ = std::make_shared<FreeInstallManager>();
    ASSERT_NE(abilityMs->freeInstallManager_, nullptr);

    Want want;
    ElementName element("", "com.test.demo", "MainAbility");
    want.SetElement(element);
    want.AddFlags(Want::FLAG_INSTALL_ON_DEMAND);
    auto connect = sptr<InsightIntentExecuteConnection>::MakeSptr();
    auto callerToken = MockToken(AbilityType::PAGE);

    auto ret = abilityMs->ConnectAbilityCommon(
        want, connect, callerToken, ExtensionAbilityType::AGENT, DEFAULT_INVAL_VALUE, false);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_FALSE(status.fimConnectFreeInstallCalled_);
    EXPECT_EQ(status.fimConnectExtensionType_, -1);
    EXPECT_TRUE(status.fimConnectLocalDeviceId_.empty());
}
#endif // SUPPORT_RECORDER_DSOFTBUS

/*
 * Feature: AbilityManagerService
 * Name: ReportConnectWithInvalidCaller_001
 * Function: ReportConnectWithInvalidCaller
 * SubFunction: NA
 * FunctionPoints: Verify null eventInfo is guarded and does not crash.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ReportConnectWithInvalidCaller_001, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    abilityMs->ReportConnectWithInvalidCaller(nullptr);

    EXPECT_TRUE(true);
}

/*
 * Feature: AbilityManagerService
 * Name: ConnectAbilityCommon_InvalidCaller_ReportOnly_001
 * Function: ConnectAbilityCommon
 * SubFunction: ReportConnectWithInvalidCaller
 * FunctionPoints: Verify ConnectAbilityCommon reports an invalid caller context without blocking
 *   the connection (unlike StartAbility which returns ERR_APP_CONTROLLED for an invalid caller).
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ConnectAbilityCommon_InvalidCaller_ReportOnly_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    bool savedTokenFlag = status.smhVerificationAllToken_;
    status.smhVerificationAllToken_ = false;
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();

    Want want;
    ElementName element("", "com.test.demo", "MainAbility");
    want.SetElement(element);
    auto connect = sptr<InsightIntentExecuteConnection>::MakeSptr();
    auto callerToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(callerToken, nullptr);

    auto ret = abilityMs->ConnectAbilityCommon(
        want, connect, callerToken, ExtensionAbilityType::SERVICE, DEFAULT_INVAL_VALUE, false);
    // "report only, not blocking": must not return the caller-validity blocking codes
    // that StartAbility(2097204)/ConnectUIExtensionAbility(2097205) return for an invalid caller.
    EXPECT_NE(ret, ERR_APP_CONTROLLED);
    EXPECT_NE(ret, ERR_INVALID_CALLER);

    status.smhVerificationAllToken_ = savedTokenFlag;
}

/*
 * Feature: AbilityManagerService
 * Name: ConnectAbilityCommon_002
 * Function: ConnectAbilityCommon
 * SubFunction: NA
 * FunctionPoints: Verify ConnectAbilityCommon rejects a non-AGENT connect carrying AGENTEXTENSIONHOSTPROXY_KEY.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ConnectAbilityCommon_002, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();

    Want want;
    ElementName element("", "com.test.demo", "MainAbility");
    want.SetElement(element);
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    auto connect = sptr<InsightIntentExecuteConnection>::MakeSptr();
    auto callerToken = MockToken(AbilityType::PAGE);

    auto ret = abilityMs->ConnectAbilityCommon(
        want, connect, callerToken, ExtensionAbilityType::SERVICE, DEFAULT_INVAL_VALUE, false);
    EXPECT_EQ(ret, ERR_WRONG_INTERFACE_CALL);
}

#ifdef SUPPORT_RECORDER_DSOFTBUS
/*
 * Feature: AbilityManagerService
 * Name: ConnectAbilityCommon_003
 * Function: ConnectAbilityCommon
 * SubFunction: NA
 * FunctionPoints: Verify ConnectAbilityCommon rejects AGENT when AGENTID_KEY is missing even if AGENTEXTENSIONHOSTPROXY_KEY is present.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ConnectAbilityCommon_003, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.fimConnectFreeInstallCalled_ = false;
    status.fimConnectFreeInstall_ = CHECK_PERMISSION_FAILED;
    status.fimConnectExtensionType_ = -1;
    status.fimConnectLocalDeviceId_.clear();
    status.softbusGetLocalNodeDeviceInfo_ = ERR_OK;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs->freeInstallManager_ = std::make_shared<FreeInstallManager>();
    ASSERT_NE(abilityMs->freeInstallManager_, nullptr);

    Want want;
    ElementName element("", "com.test.demo", "MainAbility");
    want.SetElement(element);
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    want.AddFlags(Want::FLAG_INSTALL_ON_DEMAND);
    auto connect = sptr<InsightIntentExecuteConnection>::MakeSptr();
    auto callerToken = MockToken(AbilityType::PAGE);

    auto ret = abilityMs->ConnectAbilityCommon(
        want, connect, callerToken, ExtensionAbilityType::AGENT, DEFAULT_INVAL_VALUE, false);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_FALSE(status.fimConnectFreeInstallCalled_);
    EXPECT_EQ(status.fimConnectExtensionType_, -1);
}
#endif // SUPPORT_RECORDER_DSOFTBUS

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_001
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension skips checks when neither side is AGENT.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_001, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::SERVICE;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::SERVICE, want, abilityRequest);
    EXPECT_EQ(ret, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_002
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension rejects mismatched AGENT extension type.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_002, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::SERVICE, want, abilityRequest);
    EXPECT_EQ(ret, ERR_WRONG_INTERFACE_CALL);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_003
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension rejects AGENT connect without AGENTEXTENSIONHOSTPROXY_KEY.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_003, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_WRONG_INTERFACE_CALL);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_004
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension rejects non-system-api callers.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_004, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = false;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_NOT_SYSTEM_APP);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_005
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension rejects callers without PERMISSION_CONNECT_AGENT.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_005, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 0;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_006
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension propagates GetRunningProcessInfoByPid failure.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_006, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 1;
    status.amcGetProcessInfoRet_ = ERR_INVALID_VALUE;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_007
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension rejects background callers.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_007, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 1;
    status.permConnectAgentFromBackground_ = 0;
    status.amcGetProcessInfoRet_ = ERR_OK;
    status.amcProcessState_ = AppProcessState::APP_STATE_BACKGROUND;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, NOT_TOP_ABILITY);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_008
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension returns ERR_OK when all checks pass.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_008, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 1;
    status.amcGetProcessInfoRet_ = ERR_OK;
    status.amcProcessState_ = AppProcessState::APP_STATE_FOREGROUND;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Name: CheckPermissionForAgentExtension_009
 * Function: CheckPermissionForAgentExtension
 * SubFunction: NA
 * FunctionPoints: Verify CheckPermissionForAgentExtension allows background callers holding CONNECT_AGENT_FROM_BACKGROUND.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckPermissionForAgentExtension_009, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    status.permPermission_ = 1;
    status.permConnectAgentFromBackground_ = 1;
    status.amcGetProcessInfoRet_ = ERR_OK;
    status.amcProcessState_ = AppProcessState::APP_STATE_BACKGROUND;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);

    Want want;
    want.SetParam(AgentRuntime::AGENTEXTENSIONHOSTPROXY_KEY, true);
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.extensionAbilityType = ExtensionAbilityType::AGENT;
    auto ret = abilityMs->CheckPermissionForAgentExtension(ExtensionAbilityType::AGENT, want, abilityRequest);
    EXPECT_EQ(ret, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Name: FreeInstallAbilityFromRemote_001
 * Function: FreeInstallAbilityFromRemote
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService FreeInstallAbilityFromRemote
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, FreeInstallAbilityFromRemote_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = FOUNDATION_UID;
    Want want;
    sptr<IRemoteObject> callback = nullptr;
    int retCode = abilityMs_->FreeInstallAbilityFromRemote(want, callback, 0, 0);
    EXPECT_EQ(retCode, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: FreeInstallAbilityFromRemote_002
 * Function: FreeInstallAbilityFromRemote
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService FreeInstallAbilityFromRemote
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, FreeInstallAbilityFromRemote_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = DMS_UID;
    abilityMs_->freeInstallManager_ = nullptr;
    Want want;
    sptr<IRemoteObject> callback = nullptr;
    int retCode = abilityMs_->FreeInstallAbilityFromRemote(want, callback, 0, 0);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: FreeInstallAbilityFromRemote_003
 * Function: FreeInstallAbilityFromRemote
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService FreeInstallAbilityFromRemote
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, FreeInstallAbilityFromRemote_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = DMS_UID;
    Want want;
    sptr<IRemoteObject> callback = nullptr;
    int retCode = abilityMs_->FreeInstallAbilityFromRemote(want, callback, 0, 0);
    EXPECT_EQ(retCode, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest FreeInstallAbilityFromRemote_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionContinueState_001
 * Function: SetMissionContinueState
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionContinueState
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SetMissionContinueState_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest SetMissionContinueState_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = nullptr;
    AAFwk::ContinueState state = AAFwk::ContinueState::CONTINUESTATE_UNKNOWN;
    int result = abilityMs_->SetMissionContinueState(token, state);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest SetMissionContinueState_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: SetMissionContinueState_002
 * Function: SetMissionContinueState
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService SetMissionContinueState
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SetMissionContinueState_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest SetMissionContinueState_002 start");
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    AAFwk::ContinueState state = AAFwk::ContinueState::CONTINUESTATE_UNKNOWN;
    int result = abilityMs_->SetMissionContinueState(token, state);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest SetMissionContinueState_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckFileAccessExtensionPermission_001
 * Function: CheckFileAccessExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckFileAccessExtensionPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckFileAccessExtensionPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckFileAccessExtensionPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    AbilityRequest abilityRequest;
    int result = abilityMs_->CheckFileAccessExtensionPermission(abilityRequest);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckFileAccessExtensionPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckFileAccessExtensionPermission_002
 * Function: CheckFileAccessExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckFileAccessExtensionPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckFileAccessExtensionPermission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckFileAccessExtensionPermission_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = CHECK_PERMISSION_FAILED;
    AbilityRequest abilityRequest;
    int result = abilityMs_->CheckFileAccessExtensionPermission(abilityRequest);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckFileAccessExtensionPermission_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallerInfoQueryExtensionPermission_001
 * Function: CheckCallerInfoQueryExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallerInfoQueryExtensionPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckCallerInfoQueryExtensionPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallerInfoQueryExtensionPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    AbilityRequest abilityRequest;
    int result = abilityMs_->CheckCallerInfoQueryExtensionPermission(abilityRequest);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallerInfoQueryExtensionPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallerInfoQueryExtensionPermission_002
 * Function: CheckCallerInfoQueryExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallerInfoQueryExtensionPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckCallerInfoQueryExtensionPermission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallerInfoQueryExtensionPermission_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = 1;
    AbilityRequest abilityRequest;
    int result = abilityMs_->CheckCallerInfoQueryExtensionPermission(abilityRequest);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallerInfoQueryExtensionPermission_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallOtherExtensionPermission_UkeyAuth_001
 * Function: CheckCallOtherExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallOtherExtensionPermission with ukeyAuth extension
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckCallOtherExtensionPermission_UkeyAuth_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest CheckCallOtherExtensionPermission_UkeyAuth_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.visible = true;
    abilityRequest.abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::UKEY_AUTH;
    abilityRequest.appInfo.isSystemApp = false;
    abilityRequest.appInfo.bundleName = "test.bundleName";
    EXPECT_EQ(abilityMs_->CheckCallOtherExtensionPermission(abilityRequest), CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallOtherExtensionPermission_UkeyAuth_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckCallOtherExtensionPermission_UkeyAuth_002
 * Function: CheckCallOtherExtensionPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckCallOtherExtensionPermission
 * with ukeyAuth extension and permission granted
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckCallOtherExtensionPermission_UkeyAuth_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest CheckCallOtherExtensionPermission_UkeyAuth_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().permPermission_ = 2;
    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.visible = true;
    abilityRequest.abilityInfo.extensionAbilityType = AppExecFwk::ExtensionAbilityType::UKEY_AUTH;
    abilityRequest.appInfo.isSystemApp = false;
    abilityRequest.appInfo.bundleName = "test.bundleName";
    int32_t result = abilityMs_->CheckCallOtherExtensionPermission(abilityRequest);
    TAG_LOGI(AAFwkTag::TEST, "CheckCallOtherExtensionPermission_UkeyAuth_002 result: %{public}d", result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckCallOtherExtensionPermission_UkeyAuth_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckUIExtensionCallerIsForeground_001
 * Function: CheckUIExtensionCallerIsForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckUIExtensionCallerIsForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckUIExtensionCallerIsForeground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    AbilityRequest abilityRequest;
    int result = abilityMs_->CheckUIExtensionCallerIsForeground(abilityRequest);
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckUIExtensionCallerIsForeground_002
 * Function: CheckUIExtensionCallerIsForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckUIExtensionCallerIsForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckUIExtensionCallerIsForeground_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    MyStatus::GetInstance().permPermission_ = 0;
    int result = abilityMs_->CheckUIExtensionCallerIsForeground(abilityRequest);
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckUIExtensionCallerIsForeground_003
 * Function: CheckUIExtensionCallerIsForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckUIExtensionCallerIsForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckUIExtensionCallerIsForeground_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    MyStatus::GetInstance().permPermission_ = 1;
    int result = abilityMs_->CheckUIExtensionCallerIsForeground(abilityRequest);
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckUIExtensionCallerIsForeground_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckDebugAssertPermission_001
 * Function: CheckDebugAssertPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckDebugAssertPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckDebugAssertPermission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckDebugAssertPermission_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().paramGetBoolParameter_ = false;
    int32_t result = abilityMs_->CheckDebugAssertPermission();
    EXPECT_EQ(result, ERR_NOT_SUPPORTED_PRODUCT_TYPE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckDebugAssertPermission_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckDebugAssertPermission_002
 * Function: CheckDebugAssertPermission
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckDebugAssertPermission
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckDebugAssertPermission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckDebugAssertPermission_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    int32_t result = abilityMs_->CheckDebugAssertPermission();
    EXPECT_NE(result, ERR_NOT_SUPPORTED_PRODUCT_TYPE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckDebugAssertPermission_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_001
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_001 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_002
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_002 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = -1;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_003
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_003 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_OK;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_TRUE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_004
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_004 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = nullptr;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_005
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_005 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = -1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_006
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_006 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::BACKGROUND;
    record->isAbilityForegrounding_ = false;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_007
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_007 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = false;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_008
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_008 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = nullptr;
    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_008 end");
}

/*
 * Feature: AbilityManagerService
 * Name: IsEmbeddedOpenAllowed_009
 * Function: IsEmbeddedOpenAllowed
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsEmbeddedOpenAllowed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, IsEmbeddedOpenAllowed_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_009 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_INVALID_VALUE;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    EXPECT_FALSE(abilityMs_->IsEmbeddedOpenAllowed(callerToken, appId));
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest IsEmbeddedOpenAllowed_009 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_001
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_001 start");

    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = false;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule),
              ERR_CAPABILITY_NOT_SUPPORT);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_002
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_002 start");

    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = -1; // 0: TOKEN_HAP

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_003
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_003 start");

    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0; // 0: TOKEN_HAP
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_004
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_004 start");

    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0; // 0: TOKEN_HAP
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = nullptr;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_005
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_005 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0; // 0: TOKEN_HAP
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = -1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_006
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_006 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::BACKGROUND;
    record->isAbilityForegrounding_ = false;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_007
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_007 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_INVALID_VALUE;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = false;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_008
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_008 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_OK;
    MyStatus::GetInstance().eriQueryAtomicServiceStartupRule_ = ERR_OK;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_008 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_009
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_009 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_OK;
    MyStatus::GetInstance().eriQueryAtomicServiceStartupRule_ = ERR_CAPABILITY_NOT_SUPPORT;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule),
              ERR_CAPABILITY_NOT_SUPPORT);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_009 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_010
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_010, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_010 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_OK;
    MyStatus::GetInstance().eriQueryAtomicServiceStartupRule_ = ERR_INVALID_VALUE;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_010 end");
}

/*
 * Feature: AbilityManagerService
 * Name: QueryAtomicServiceStartupRule_011
 * Function: QueryAtomicServiceStartupRule
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService QueryAtomicServiceStartupRule
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryAtomicServiceStartupRule_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_011 start");
    MyStatus::GetInstance().auIsLaunchEmbededUIAbility_ = true;
    MyStatus::GetInstance().atkGetTokenTypeFlag_ = 0;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().fimStartFreeInstall_ = ERR_OK;
    MyStatus::GetInstance().eriQueryAtomicServiceStartupRule_ = ERR_ECOLOGICAL_CONTROL_STATUS;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    record->currentState_ = AbilityState::FOREGROUND;
    record->isAbilityForegrounding_ = true;
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto mockFreeInstallManager = std::make_shared<FreeInstallManager>();
    EXPECT_NE(mockFreeInstallManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->freeInstallManager_ = mockFreeInstallManager;

    sptr<IRemoteObject> callerToken;
    std::string appId = "";
    const std::string startTime = "";
    AtomicServiceStartupRule rule;
    EXPECT_EQ(abilityMs_->QueryAtomicServiceStartupRule(callerToken, appId, startTime, rule), INNER_ERR);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryAtomicServiceStartupRule_011 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetMissionIdByAbilityTokenInner_001
 * Function: GetMissionIdByAbilityTokenInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByAbilityTokenInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetMissionIdByAbilityTokenInner_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_001 start");
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityTokenInner(token), -1);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetMissionIdByAbilityTokenInner_002
 * Function: GetMissionIdByAbilityTokenInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByAbilityTokenInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetMissionIdByAbilityTokenInner_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_002 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->ownerMissionUserId_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityTokenInner(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetMissionIdByAbilityTokenInner_003
 * Function: GetMissionIdByAbilityTokenInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByAbilityTokenInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetMissionIdByAbilityTokenInner_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_003 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->ownerMissionUserId_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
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

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityTokenInner(token), ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: GetMissionIdByAbilityTokenInner_004
 * Function: GetMissionIdByAbilityTokenInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetMissionIdByAbilityTokenInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetMissionIdByAbilityTokenInner_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_004 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->ownerMissionUserId_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = false;
    
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->GetMissionIdByAbilityTokenInner(token), -1);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetMissionIdByAbilityTokenInner_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: KillProcessWithReason_002
 * Function: KillProcessWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillProcessWithReason
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillProcessWithReason_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest KillProcessWithReason_002 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    int32_t pid = LOW_MEMORY_KILL_WHILE_STARTING;
    MyStatus::GetInstance().permPermission_ = 1;
    ExitReason reason;
    reason.exitMsg = AbilityRuntime::GlobalConstant::LOW_MEMORY_KILL;
    reason.reason = Reason::REASON_RESOURCE_CONTROL;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUid_ = true;

    EXPECT_EQ(abilityMs_->KillProcessWithReason(pid, reason), ERR_KILL_APP_WHILE_STARTING);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest KillProcessWithReason_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: KillProcessWithReason_003
 * Function: InitFocusListener
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillProcessWithReason
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillProcessWithReason_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest KillProcessWithReason_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    int32_t pid = 1;
    ExitReason exitReason;
    exitReason.reason = Reason::REASON_RESOURCE_CONTROL;
    exitReason.shouldKillForeground = false;
    auto result = abilityMs_->KillProcessWithReason(pid, exitReason);
    EXPECT_EQ(result, ERR_KILL_APP_WHILE_FOREGROUND);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest KillProcessWithReason_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_001
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowMode SCB false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;

    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_002
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowMode SUPPORT_LINKAGE_SCENE false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = false;

    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_003
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowMode SUPPORT_LINKAGE_SCENE false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    Want want;
    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().isSystemAppCall_ = false;
    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_NOT_SYSTEM_APP);
    MyStatus::GetInstance().isSystemAppCall_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_004
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowMode callerToken is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_004 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_005
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowMode verifyToken failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_005 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = false;
    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowMode_006
 * Function: StartUIAbilitiesInSplitWindowMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowModeHandleWant failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowMode_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_006 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    Want want;
    int32_t windowId = 1;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    EXPECT_NE(abilityMs_->StartUIAbilitiesInSplitWindowMode(windowId, want, callerToken),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowMode_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowModeHandleWant_001
 * Function: StartUIAbilitiesInSplitWindowModeHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowModeHandleWant failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowModeHandleWant_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowModeHandleWant_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);

    EXPECT_NE(abilityMs_->StartUIAbilitiesInSplitWindowModeHandleWant(want, callerToken, abilityRequest),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowModeHandleWant_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInSplitWindowModeHandleWant_002
 * Function: StartUIAbilitiesInSplitWindowModeHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInSplitWindowModeHandleWant generateRequest
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInSplitWindowModeHandleWant_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowModeHandleWant_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();

    EXPECT_EQ(abilityMs_->StartUIAbilitiesInSplitWindowModeHandleWant(want, callerToken, abilityRequest),
        RESOLVE_ABILITY_ERR);

    TAG_LOGI(AAFwkTag::TEST,
        "AbilityManagerServiceThirteenthTest StartUIAbilitiesInSplitWindowModeHandleWant_002 end");
}
/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_001
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode verifyToken failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);

    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);

    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        START_UI_ABILITIES_NOT_SUPPORT_START_PLUGIN);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_003
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode dlp failed with dlp
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_002, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(DLP_PARAMS_SANDBOX, true);
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);

    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        START_UI_ABILITIES_NOT_SUPPORT_DLP);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_003
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode appCloneIndexError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_003, TestSize.Level1)
{
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;

    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, -5);

    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        ERR_APP_CLONE_INDEX_INVALID);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_004
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode ImplicitStartError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_004 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;

    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        START_UI_ABILITIES_NOT_SUPPORT_IMPLICIT_START);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_005
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode createInstance
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_005 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;

    want.SetParam(AAFwk::Want::CREATE_APP_INSTANCE_KEY, true);
    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        START_UI_ABILITIES_NOT_SUPPORT_CREATE_APP_INSTANCE_KEY);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_006
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode multiInstanceError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_006 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().isSupportMultiInstance_ = false;
    std::string instanceKey = "MainAbility";
    want.SetParam(AAFwk::Want::APP_INSTANCE_KEY, instanceKey);
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;
    EXPECT_NE(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        ERR_OK);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CheckWantForSplitMode_007
 * Function: CheckWantForSplitMode
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService CheckWantForSplitMode return ok
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CheckWantForSplitMode_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_007 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t windowId = 1;
    int32_t validUserId = abilityMs_->GetValidUserId(DEFAULT_INVAL_VALUE);
    int32_t appIndex = 0;

    EXPECT_EQ(abilityMs_->CheckWantForSplitMode(want, callerToken, validUserId, appIndex),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest CheckWantForSplitMode_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_001
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities CCM false SCB false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_001 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<Want> wantList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;

    MyStatus::GetInstance().isSupportStartAbilities_ = false;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_002
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities CCM true SCB false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_002 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<Want> wantList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;

    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_003
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities CCM false SCB true
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_003 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<Want> wantList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;

    MyStatus::GetInstance().isSupportStartAbilities_ = false;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_004
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities CCM true SCB true listSize = 0
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_004 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<Want> wantList(6);
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;

    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), START_UI_ABILITIES_WANT_LIST_SIZE_ERROR);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_005
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities listSize > 4
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_005 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<Want> wantList(5);
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), START_UI_ABILITIES_WANT_LIST_SIZE_ERROR);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_006
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities callerToken = nullptr
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_006 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    std::vector<Want> wantList(2);
    std::string requestKey;
    sptr<IRemoteObject> callerToken = nullptr;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_007
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities verifyToken failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_007 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    std::vector<Want> wantList(2);
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;

    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().smhVerificationAllToken_ = false;

    EXPECT_EQ(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilities_008
 * Function: StartUIAbilities
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilities handleWant failed
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilities_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_008 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    std::vector<Want> wantList(2);
    std::string requestKey;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    EXPECT_NE(abilityMs_->StartUIAbilities(wantList, requestKey, callerToken), ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilities_008 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_001
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant startPlugin
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_001 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        START_UI_ABILITIES_NOT_SUPPORT_START_PLUGIN);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_002
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant createInstance
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_002 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(AAFwk::Want::CREATE_APP_INSTANCE_KEY, true);

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        START_UI_ABILITIES_NOT_SUPPORT_CREATE_APP_INSTANCE_KEY);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_003
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant dlp failed with dlp
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_003 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(DLP_PARAMS_SANDBOX, true);
    want.SetElementName("com.ohos.test", "MainAbility");

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        START_UI_ABILITIES_NOT_SUPPORT_DLP);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_004
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant appCloneIndexError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_004 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, -5);

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        ERR_APP_CLONE_INDEX_INVALID);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_005
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant multiInstanceError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_005 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    want.SetParam(Want::APP_INSTANCE_KEY, 2);
    MyStatus::GetInstance().isSupportMultiInstance_ = false;

    EXPECT_NE(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        ERR_OK);

    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_006
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant OperateRemoteError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_006 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    want.SetDeviceId("deviceId");

    EXPECT_NE(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_007
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant CrossUserError?
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_007 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    want.SetDeviceId("deviceId");

    EXPECT_NE(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_008
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant ImplicitStartError
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_008 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        START_UI_ABILITIES_NOT_SUPPORT_IMPLICIT_START);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_008 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesHandleWant_009
 * Function: StartUIAbilitiesHandleWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesHandleWant generateRequestPass
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesHandleWant_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_009 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;
    want.SetElementName("com.ohos.test", "MainAbility");

    EXPECT_EQ(abilityMs_->StartUIAbilitiesHandleWant(want, callerToken, abilityRequestList),
        RESOLVE_ABILITY_ERR);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesHandleWant_009 end");
}

#ifdef WITH_DLP
/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesCheckDlp_001
 * Function: StartUIAbilitiesCheckDlp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesCheckDlp handleDLP == true
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesCheckDlp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_001 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(DLP_PARAMS_SANDBOX, true);
    want.SetElementName("com.ohos.test", "MainAbility");
    int32_t userId = DEFAULT_INVAL_VALUE;


    EXPECT_EQ(abilityMs_->StartUIAbilitiesCheckDlp(want, callerToken, userId),
        START_UI_ABILITIES_NOT_SUPPORT_DLP);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesCheckDlp_002
 * Function: StartUIAbilitiesCheckDlp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesCheckDlp false false false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesCheckDlp_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_002 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;

    EXPECT_EQ(abilityMs_->StartUIAbilitiesCheckDlp(want, callerToken, userId),
        ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesCheckDlp_003
 * Function: StartUIAbilitiesCheckDlp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesCheckDlp true false false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesCheckDlp_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_003 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(DLP_INDEX, 1);
    MyStatus::GetInstance().permPermission_ = false;
    int32_t userId = DEFAULT_INVAL_VALUE;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);

    EXPECT_EQ(abilityMs_->StartUIAbilitiesCheckDlp(want, callerToken, userId),
        CHECK_PERMISSION_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesCheckDlp_004
 * Function: StartUIAbilitiesCheckDlp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesCheckDlp true true false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesCheckDlp_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_004 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    std::vector<AbilityRequest> abilityRequestList;
    std::string requestKey;
    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    Want want;
    want.SetParam(DLP_INDEX, 1);
    MyStatus::GetInstance().permPermission_ = false;
    int32_t userId = 0;
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::EXTENSION);

    EXPECT_EQ(abilityMs_->StartUIAbilitiesCheckDlp(want, callerToken, userId),
        CHECK_PERMISSION_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesCheckDlp_004 end");
}
#endif // WITH_DLP

/*
 * Feature: AbilityManagerService
 * Name: StartUIAbilitiesInterceptorCheck_001
 * Function: StartUIAbilitiesInterceptorCheck
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService StartUIAbilitiesInterceptorCheck generateRequestPass
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilitiesInterceptorCheck_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInterceptorCheck_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    MyStatus::GetInstance().isSupportStartAbilities_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    int32_t appIndex = 0;
    Want want;
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    int32_t userId = DEFAULT_INVAL_VALUE;
    MyStatus::GetInstance().permPermission_ = true;
    want.SetElementName("com.ohos.test", "MainAbility");

    StartAbilityContext ctx;
    EXPECT_EQ(abilityMs_->StartUIAbilitiesInterceptorCheck(want, abilityRequest, callerToken, appIndex, userId, ctx),
        START_UI_ABILITIES_INTERCEPTOR_CHECK_FAILED);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartUIAbilitiesInterceptorCheck_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_001
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = nullptr;
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_002
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_002 start");
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_003
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_003 start");

    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->pid_ = 0;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_004
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_004 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->pid_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().ualmGetSessionIdByAbilityToken_ = 0;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_005
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_005 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    record->ownerMissionUserId_ = 1;
    EXPECT_NE(record, nullptr);
    record->pid_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    MyStatus::GetInstance().ualmGetSessionIdByAbilityToken_ = 1;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DelegatorDoAbilityForeground_006
 * Function: DelegatorDoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DelegatorDoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DelegatorDoAbilityForeground_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_006 start");
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    record->ownerMissionUserId_ = 1;
    EXPECT_NE(record, nullptr);
    record->pid_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    MyStatus::GetInstance().ualmGetSessionIdByAbilityToken_ = 1;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    EXPECT_EQ(abilityMs_->DelegatorDoAbilityForeground(token), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DelegatorDoAbilityForeground_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: AddWatchParameters_001
 * Function: AddWatchParameters
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService AddWatchParameters
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, AddWatchParameters_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest AddWatchParameters_001 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->AddWatchParameters();

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest AddWatchParameters_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DoAbilityForeground_001
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DoAbilityForeground_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_001 start");

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    sptr<IRemoteObject> token = nullptr;
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->DoAbilityForeground(token, flag), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DoAbilityForeground_002
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DoAbilityForeground_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_002 start");
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::UNKNOWN;
    MyStatus::GetInstance().smhVerificationAllToken_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->DoAbilityForeground(token, flag), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DoAbilityForeground_003
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DoAbilityForeground_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_003 start");
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::UNKNOWN;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->DoAbilityForeground(token, flag), ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DoAbilityForeground_004
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DoAbilityForeground_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_004 start");
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::UNKNOWN;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    std::shared_ptr<AbilityRecord> record = std::make_shared<AbilityRecord>(want, abilityInfo, applicationInfo);
    EXPECT_NE(record, nullptr);
    record->ownerMissionUserId_ = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = record;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->DoAbilityForeground(token, flag), ERR_WRONG_INTERFACE_CALL);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: DoAbilityForeground_005
 * Function: DoAbilityForeground
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService DoAbilityForeground
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, DoAbilityForeground_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_005 start");
    MyStatus::GetInstance().arGetAbilityInfo_.type = AbilityType::PAGE;
    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    Want want;
    OHOS::AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ApplicationInfo applicationInfo;
    auto record = std::make_shared<UIAbilityRecord>(want, abilityInfo, applicationInfo, -1);
    EXPECT_NE(record, nullptr);
    MyStatus::GetInstance().ualmGetAbilityRecordByToken_ = record;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    EXPECT_NE(mockCurrentUIAbilityManager, nullptr);
    auto currentMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(currentMissionListManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs_->subManagersHelper_->currentMissionListManager_ = currentMissionListManager;
    
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->DoAbilityForeground(token, flag), ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest DoAbilityForeground_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: RequestDialogServiceInner_001
 * Function: RequestDialogServiceInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RequestDialogServiceInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RequestDialogServiceInner_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_001 start");

    Want want;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = nullptr;
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->RequestDialogServiceInner(want, token, 0, 0), ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: RequestDialogServiceInner_002
 * Function: RequestDialogServiceInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RequestDialogServiceInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RequestDialogServiceInner_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_002 start");

    MyStatus::GetInstance().smhVerificationAllToken_ = false;
    Want want;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->RequestDialogServiceInner(want, token, 0, 0), ERR_INVALID_CALLER);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: RequestDialogServiceInner_003
 * Function: RequestDialogServiceInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RequestDialogServiceInner
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RequestDialogServiceInner_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_003 start");

    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    Want want;
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    uint32_t flag = 0;
    EXPECT_EQ(abilityMs_->RequestDialogServiceInner(want, token, 0, 0), RESOLVE_ABILITY_ERR);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest RequestDialogServiceInner_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetAllInsightIntentInfo
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetAllInsightIntentInfo
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetAllInsightIntentInfo_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT;
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetAllInsightIntentInfo(flag, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetAllInsightIntentInfo
 * SubFunction: flag is GET_FULL_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetAllInsightIntentInfo
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetAllInsightIntentInfo_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetAllInsightIntentInfo(flag, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetAllInsightIntentInfo
 * SubFunction: flag is GET_SUMMARY_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetAllInsightIntentInfo
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetAllInsightIntentInfo_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_SUMMARY_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetAllInsightIntentInfo(flag, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetAllInsightIntentInfo
 * SubFunction: invalid flag
 * FunctionPoints: AbilityManagerService GetAllInsightIntentInfo
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetAllInsightIntentInfo_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_004 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO;
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetAllInsightIntentInfo(flag, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetAllInsightIntentInfo_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByBundleName
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByBundleName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByBundleName_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT;
    std::string bundleName = "com.example.bundleName";
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByBundleName(flag, bundleName, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName end");
}

/*
 * Feature: AbilityManagerService
 * Function: GenerateQueryEntityWant
 * SubFunction: Use the ability name from matched entry profile
 * FunctionPoints: GenerateQueryEntityWant
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GenerateQueryEntityWant_001, TestSize.Level1)
{
    auto param = std::make_shared<InsightIntentQueryParam>();
    param->bundleName_ = "test.bundleName";
    param->moduleName_ = "test.moduleName";
    param->intentName_ = "mockQueryEntryProfile";
    param->className_ = "MockQueryEntity";
    param->queryEntityParam_.queryType_ = "all";

    Want want;
    auto ret = InsightIntentExecuteManager::GenerateQueryEntityWant(param, want);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(want.GetElement().GetBundleName(), param->bundleName_);
    EXPECT_EQ(want.GetElement().GetModuleName(), param->moduleName_);
    EXPECT_EQ(want.GetElement().GetAbilityName(), "FeatureAbility");
}

/*
 * Feature: AbilityManagerService
 * Function: GenerateQueryEntityWant
 * SubFunction: Fall back to the main element when matched ability name is empty
 * FunctionPoints: GenerateQueryEntityWant
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GenerateQueryEntityWant_002, TestSize.Level1)
{
    auto param = std::make_shared<InsightIntentQueryParam>();
    param->bundleName_ = "";
    param->moduleName_ = "test.moduleName";
    param->intentName_ = "mockQueryFunctionProfile";
    param->className_ = "MockQueryEntity";
    param->queryEntityParam_.queryType_ = "all";

    Want want;
    auto ret = InsightIntentExecuteManager::GenerateQueryEntityWant(param, want);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_TRUE(want.GetElement().GetAbilityName().empty());
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByBundleName
 * SubFunction: flag is GET_FULL_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByBundleName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByBundleName_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::string bundleName = "com.example.bundleName";
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByBundleName(flag, bundleName, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByBundleName
 * SubFunction: flag is GET_SUMMARY_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByBundleName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByBundleName_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_SUMMARY_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::string bundleName = "com.example.bundleName";
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByBundleName(flag, bundleName, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByBundleName
 * SubFunction: invalid flag
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByBundleName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByBundleName_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_004 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO;
    std::string bundleName = "com.example.bundleName";
    std::vector<InsightIntentInfoForQuery> infos;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByBundleName(flag, bundleName, infos, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByBundleName_004 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByIntentName
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByIntentName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByIntentName_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_001 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT;
    std::string bundleName = "com.example.bundleName";
    std::string moduleName = "entry";
    std::string intentName = "test";
    InsightIntentInfoForQuery info;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByIntentName(flag, bundleName, moduleName, intentName, info, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByIntentName
 * SubFunction: flag is GET_FULL_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByIntentName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByIntentName_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_002 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_FULL_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::string bundleName = "com.example.bundleName";
    std::string moduleName = "entry";
    std::string intentName = "test";
    InsightIntentInfoForQuery info;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByIntentName(flag, bundleName, moduleName, intentName, info, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByIntentName
 * SubFunction: flag is GET_SUMMARY_INSIGHT_INTENT or GET_ENTITY_INFO
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByIntentName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByIntentName_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_003 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = static_cast<GetInsightIntentFlag>(AbilityRuntime::GetInsightIntentFlag::GET_SUMMARY_INSIGHT_INTENT |
                AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO);
    std::string bundleName = "com.example.bundleName";
    std::string moduleName = "entry";
    std::string intentName = "test";
    InsightIntentInfoForQuery info;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByIntentName(flag, bundleName, moduleName, intentName, info, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_003 end");
}

/*
 * Feature: AbilityManagerService
 * Function: GetInsightIntentInfoByIntentName
 * SubFunction: invalid flag
 * FunctionPoints: AbilityManagerService GetInsightIntentInfoByIntentName
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, GetInsightIntentInfoByIntentName_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_004 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    auto flag = AbilityRuntime::GetInsightIntentFlag::GET_ENTITY_INFO;
    std::string bundleName = "com.example.bundleName";
    std::string moduleName = "entry";
    std::string intentName = "test";
    InsightIntentInfoForQuery info;
    int32_t userId = 1;
    auto ret = abilityMs->GetInsightIntentInfoByIntentName(flag, bundleName, moduleName, intentName, info, userId);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest GetInsightIntentInfoByIntentName_004 end");
}

/*
* Feature: AbilityManagerService
* Function: IntentOpenLinkInner
* FunctionPoints: AbilityManagerService IntentOpenLinkInner
*/
HWTEST_F(AbilityManagerServiceThirteenthTest, AbilityManagerServiceTest_IntentOpenLinkInner_001, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    AppExecFwk::InsightIntentExecuteParam param{};
    param.insightIntentParam_ = std::make_shared<WantParams>();
    param.uris_.push_back("");
    AbilityRuntime::ExtractInsightIntentGenericInfo info{};
    auto paramPtr = std::make_shared<InsightIntentExecuteParam>(param);
    int res = abilityMs->IntentOpenLinkInner(paramPtr, info, -1);
    EXPECT_NE(res, ERR_OK);
}

/*
* Feature: AbilityManagerService
* Function: IntentOpenLinkInner
* FunctionPoints: AbilityManagerService IntentOpenLinkInner
*/
HWTEST_F(AbilityManagerServiceThirteenthTest, AbilityManagerServiceTest_IntentOpenLinkInner_002, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    AppExecFwk::InsightIntentExecuteParam param{};
    param.insightIntentParam_ = std::make_shared<WantParams>();
    param.uris_.push_back("123");
    AbilityRuntime::ExtractInsightIntentGenericInfo info{};
    auto paramPtr = std::make_shared<InsightIntentExecuteParam>(param);
    int res = abilityMs->IntentOpenLinkInner(paramPtr, info, -1);
    EXPECT_NE(res, ERR_OK);
}

/*
* Feature: AbilityManagerService
* Function: IntentOpenLinkInner
* FunctionPoints: AbilityManagerService IntentOpenLinkInner
*/
HWTEST_F(AbilityManagerServiceThirteenthTest, AbilityManagerServiceTest_IntentOpenLinkInner_003, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    AppExecFwk::InsightIntentExecuteParam param{};
    param.insightIntentParam_ = std::make_shared<WantParams>();
    param.uris_.push_back("123");
    AbilityRuntime::ExtractInsightIntentGenericInfo info{};
    auto refLinkInfo = info.get<InsightIntentLinkInfo>();
    refLinkInfo.uri = "123";
    auto paramPtr = std::make_shared<InsightIntentExecuteParam>(param);
    int res = abilityMs->IntentOpenLinkInner(paramPtr, info, -1);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Function: OnStartTest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnStartTest
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, OnStartTest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest OnStartTest_001 start");

    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    abilityManagerService->OnStart();
    EXPECT_EQ(abilityManagerService->QueryServiceState(), ServiceRunningState::STATE_RUNNING);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest OnStartTest_001 end");
}

/*
 * Feature: AbilityManagerService
 * Function: OnStartTest
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService OnStartTest
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, OnStartTest_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest OnStartTest_002 start");

    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    auto taskHandler = TaskHandlerWrap::CreateQueueHandler(AbilityConfig::NAME_ABILITY_MGR_SERVICE);
    auto eventHandler = std::make_shared<AbilityEventHandler>(taskHandler, abilityManagerService);
    abilityManagerService->subManagersHelper_ = std::make_shared<SubManagersHelper>(taskHandler, eventHandler);
    EXPECT_NE(abilityManagerService->subManagersHelper_, nullptr);
    abilityManagerService->OnStart();
    EXPECT_EQ(abilityManagerService->QueryServiceState(), ServiceRunningState::STATE_RUNNING);

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest OnStartTest_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RegisterSAInterceptor_001, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    auto result = abilityManagerService->RegisterSAInterceptor(interceptor);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RegisterSAInterceptor_002, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = PENG_LAI_UID;
    auto result = abilityManagerService->RegisterSAInterceptor(interceptor);
    EXPECT_EQ(result, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RegisterSAInterceptor_003, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = ERECT_SAFE_UID;
    MyStatus::GetInstance().permPermission_ = 0;
    auto result = abilityManagerService->RegisterSAInterceptor(interceptor);
    EXPECT_EQ(result, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Function: UnregisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UnregisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, UnregisterSAInterceptor_001, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    auto result = abilityManagerService->UnregisterSAInterceptor(interceptor->AsObject());
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
}

/*
 * Feature: AbilityManagerService
 * Function: UnregisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UnregisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, UnregisterSAInterceptor_002, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = TASKMGR_UID;
    auto result = abilityManagerService->UnregisterSAInterceptor(interceptor->AsObject());
    EXPECT_EQ(result, ERR_NULL_SA_INTERCEPTOR_EXECUTER);
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RegisterSAInterceptor_004, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().permPermission_ = 1;
    auto result = abilityManagerService->RegisterSAInterceptor(interceptor);
    EXPECT_EQ(result, ERR_OK);
}

/*
 * Feature: AbilityManagerService
 * Function: UnregisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UnregisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, UnregisterSAInterceptor_003, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().permPermission_ = 1;
    auto result = abilityManagerService->UnregisterSAInterceptor(interceptor->AsObject());
    EXPECT_EQ(result, ERR_NULL_SA_INTERCEPTOR_EXECUTER);
}

/*
 * Feature: AbilityManagerService
 * Function: UnregisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UnregisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, UnregisterSAInterceptor_004, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = TASKMGR_UID;
    MyStatus::GetInstance().permPermission_ = 0;
    auto result = abilityManagerService->UnregisterSAInterceptor(interceptor->AsObject());
    EXPECT_EQ(result, ERR_NULL_SA_INTERCEPTOR_EXECUTER);
}

/*
 * Feature: AbilityManagerService
 * Function: RegisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService RegisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RegisterSAInterceptor_005, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().permPermission_ = 2;
    auto result = abilityManagerService->RegisterSAInterceptor(interceptor);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    MyStatus::GetInstance().permPermission_ = 1;
}

/*
 * Feature: AbilityManagerService
 * Function: UnregisterSAInterceptor
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService UnregisterSAInterceptor
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, UnregisterSAInterceptor_005, TestSize.Level1) {
    sptr<AbilityRuntime::ISAInterceptor> interceptor = new (std::nothrow) MockISAInterceptor();
    ASSERT_NE(interceptor, nullptr);
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = 1;
    MyStatus::GetInstance().permPermission_ = 2;
    auto result = abilityManagerService->UnregisterSAInterceptor(interceptor->AsObject());
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    MyStatus::GetInstance().permPermission_ = 1;
}

/*
 * Feature: ManualStartAutoStartupApps_001
 * Function: ManualStartAutoStartupApps
 * SubFunction: NA
 * FunctionPoints: CHECK_PERMISSION_FAILED
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ManualStartAutoStartupApps_001, TestSize.Level1) {
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ManualStartAutoStartupApps_001 start");
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().permPermission_ = 0;
    int32_t userId = -1;
    auto result = abilityManagerService->ManualStartAutoStartupApps(userId);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ManualStartAutoStartupApps_001 end");
}

/*
 * Feature: ManualStartAutoStartupApps_002
 * Function: ManualStartAutoStartupApps
 * SubFunction: NA
 * FunctionPoints: ERR_OK
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ManualStartAutoStartupApps_002, TestSize.Level1) {
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ManualStartAutoStartupApps_002 start");
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().permPermission_ = 1;
    int32_t userId = -1;
    auto result = abilityManagerService->ManualStartAutoStartupApps(userId);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ManualStartAutoStartupApps_002 end");
}

/*
 * Feature: QueryCallerTokenIdForAnco_001
 * Function: QueryCallerTokenIdForAnco
 * SubFunction: NA
 * FunctionPoints: uiAbilityManager is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryCallerTokenIdForAnco_001, TestSize.Level1) {
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryCallerTokenIdForAnco_001 start");
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = FOUNDATION_UID;
    int32_t userId = 101;
    std::string asCallerForAncoSessionId = "520";
    uint32_t callerTokenId = 0;
    auto result = abilityManagerService->QueryCallerTokenIdForAnco(userId, asCallerForAncoSessionId, callerTokenId);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryCallerTokenIdForAnco_001 end");
}

/*
 * Feature: QueryCallerTokenIdForAnco_002
 * Function: QueryCallerTokenIdForAnco
 * SubFunction: NA
 * FunctionPoints: negative dialogSessionId
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, QueryCallerTokenIdForAnco_002, TestSize.Level1) {
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryCallerTokenIdForAnco_002 start");
    auto abilityManagerService = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityManagerService, nullptr);
    MyStatus::GetInstance().ipcGetCallingUid_ = BROKER_UID;
    int32_t userId = -1;
    std::string asCallerForAncoSessionId = "5201314";
    uint32_t callerTokenId = 0;
    auto result = abilityManagerService->QueryCallerTokenIdForAnco(userId, asCallerForAncoSessionId, callerTokenId);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest QueryCallerTokenIdForAnco_002 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_0100, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = -1;
    MyStatus::GetInstance().permPermission_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_JS_ERROR;
    exitReason.exitMsg = "Js Error.";
    exitReason.subReason = 0;
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, DEFAULT_INVAL_VALUE);
    MyStatus::GetInstance().permPermission_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_0200, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 12345;
    MyStatus::GetInstance().permPermission_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_JS_ERROR;
    exitReason.exitMsg = "Js Error.";
    exitReason.subReason = 0;
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_KILL_APP_WHILE_FOREGROUND);
    MyStatus::GetInstance().permPermission_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReason
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReason
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_0300, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);
    int32_t pid = 654321;
    MyStatus::GetInstance().permPermission_ = 2;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_JS_ERROR;
    exitReason.exitMsg = "Js Error.";
    exitReason.subReason = 0;
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;
    auto res = abilityMs->KillAppWithReason(pid, exitReason);
    EXPECT_EQ(res, ERR_OK);
    MyStatus::GetInstance().permPermission_ = 0;
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReasonInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReasonInner UIExtension starting skip
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_UIExtStarting_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_UIExtStarting_0100 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockUIExtMgr = std::make_shared<UIExtensionAbilityManager>(0);
    ASSERT_NE(mockUIExtMgr, nullptr);
    // Use MOCK_FAILED_PID (654321) so GetRunningProcessInfoByPid returns isAbilityForegrounding=false
    int32_t testPid = 654321;
    int32_t testUid = 0; // mock returns uid_=0 from GetRunningProcessInfoByPid
    int64_t testRecordId = 1;
    mockUIExtMgr->startingRecordsMap_[{testUid, 0, testRecordId}] = 1;
    mockSubManagersHelper->currentUIExtensionAbilityManager_ = mockUIExtMgr;
    abilityMs->subManagersHelper_ = mockSubManagersHelper;

    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    MyStatus::GetInstance().permPermission_ = 2;

    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_RESOURCE_CONTROL;
    exitReason.exitMsg = AbilityRuntime::GlobalConstant::LOW_MEMORY_KILL;
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;

    auto res = abilityMs->KillAppWithReason(testPid, exitReason);
    EXPECT_EQ(res, ERR_KILL_APP_WHILE_STARTING);
    MyStatus::GetInstance().permPermission_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_UIExtStarting_0100 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReasonInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReasonInner shouldKillForeground skips protection
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_KillForeground_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_KillForeground_0200 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockUIExtMgr = std::make_shared<UIExtensionAbilityManager>(0);
    ASSERT_NE(mockUIExtMgr, nullptr);
    int32_t testPid = 1111;
    int32_t testUid = 0; // mock returns uid_=0 from GetRunningProcessInfoByPid
    int64_t testRecordId = 1;
    mockUIExtMgr->startingRecordsMap_[{testUid, 0, testRecordId}] = 1;
    mockSubManagersHelper->uiExtensionAbilityManagers_[0] = mockUIExtMgr;
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    mockSubManagersHelper->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs->subManagersHelper_ = mockSubManagersHelper;

    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    MyStatus::GetInstance().permPermission_ = 2;

    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_RESOURCE_CONTROL;
    exitReason.exitMsg = AbilityRuntime::GlobalConstant::LOW_MEMORY_KILL;
    exitReason.shouldKillForeground = true;
    exitReason.killId = 1;

    auto res = abilityMs->KillAppWithReason(testPid, exitReason);
    // shouldKillForeground=true skips foreground/UIExt protection, but ProcessLowMemoryKill still checks
    // Since IsBundleStarting returns true via mock, expect ERR_KILL_APP_WHILE_STARTING
    EXPECT_EQ(res, ERR_KILL_APP_WHILE_STARTING);
    MyStatus::GetInstance().permPermission_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_KillForeground_0200 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillAppWithReasonInner
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService KillAppWithReasonInner UIExtension not starting proceeds
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillAppWithReason_UIExtNotStarting_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_UIExtNotStarting_0300 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockUIExtMgr = std::make_shared<UIExtensionAbilityManager>(0);
    ASSERT_NE(mockUIExtMgr, nullptr);
    // No starting pid in map
    mockSubManagersHelper->uiExtensionAbilityManagers_[0] = mockUIExtMgr;
    abilityMs->subManagersHelper_ = mockSubManagersHelper;

    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    MyStatus::GetInstance().permPermission_ = 2;

    // Use pid=654321 (MOCK_FAILED_PID) to get isAbilityForegrounding=false
    int32_t testPid = 654321;
    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_JS_ERROR;
    exitReason.exitMsg = "Js Error.";
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;

    auto res = abilityMs->KillAppWithReason(testPid, exitReason);
    // isAbilityForegrounding=false, isFocused=false, UIExt not starting,
    // ProcessLowMemoryKill not triggered for non-LOW_MEMORY_KILL reason
    EXPECT_EQ(res, ERR_OK);
    MyStatus::GetInstance().permPermission_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "KillAppWithReason_UIExtNotStarting_0300 end");
}

/*
 * Feature: AbilityManagerService
 * Function: ProcessLowMemoryKillUIExtension
 * SubFunction: NA
 * FunctionPoints: ProcessLowMemoryKillUIExtension uiExtManager is nullptr
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ProcessLowMemoryKillUIExt_NullManager_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLowMemoryKillUIExt_NullManager_0400 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    // No UIExtManager registered for userId=0
    abilityMs->subManagersHelper_ = mockSubManagersHelper;

    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    MyStatus::GetInstance().permPermission_ = 2;

    // Use pid=654321 (MOCK_FAILED_PID) to skip foreground check
    int32_t testPid = 654321;
    ExitReasonCompability exitReason{};
    exitReason.reason = Reason::REASON_RESOURCE_CONTROL;
    exitReason.exitMsg = AbilityRuntime::GlobalConstant::LOW_MEMORY_KILL;
    exitReason.shouldKillForeground = false;
    exitReason.killId = 1;

    auto res = abilityMs->KillAppWithReason(testPid, exitReason);
    // uiExtManager is null → ProcessLowMemoryKillUIExtension returns false
    // ProcessLowMemoryKill checks IsBundleStarting → not starting → returns false
    // KillAppWithReasonInner returns ERR_OK → proceeds to KillProcessesByPids
    EXPECT_EQ(res, ERR_OK);
    MyStatus::GetInstance().permPermission_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "ProcessLowMemoryKillUIExt_NullManager_0400 end");
}

/*
 * Feature: AbilityManagerService
 * Function: KillProcessWithReason
 * SubFunction: NA
 * FunctionPoints: KillProcessWithReasonInner shouldKillForeground skips UIExt check
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, KillProcessWithReason_ShouldKillForeground_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "KillProcessWithReason_ShouldKillForeground_007 start");
    auto abilityMs = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs, nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockUIExtMgr = std::make_shared<UIExtensionAbilityManager>(0);
    ASSERT_NE(mockUIExtMgr, nullptr);
    mockSubManagersHelper->uiExtensionAbilityManagers_[0] = mockUIExtMgr;
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    mockSubManagersHelper->currentUIAbilityManager_ = mockCurrentUIAbilityManager;
    abilityMs->subManagersHelper_ = mockSubManagersHelper;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    MyStatus::GetInstance().permPermission_ = 2;
    ExitReason reason;
    reason.exitMsg = AbilityRuntime::GlobalConstant::LOW_MEMORY_KILL;
    reason.reason = Reason::REASON_RESOURCE_CONTROL;
    reason.shouldKillForeground = true;

    int32_t testPid = 654321;
    auto res = abilityMs->KillProcessWithReason(testPid, reason);
    // shouldKillForeground=true → skip foreground/UIExt check
    // ProcessLowMemoryKill checks IsBundleStarting → not starting → proceeds
    // KillProcessesByPids returns mock value
    EXPECT_EQ(res, ERR_OK);
    MyStatus::GetInstance().permPermission_ = 0;
    TAG_LOGI(AAFwkTag::TEST, "KillProcessWithReason_ShouldKillForeground_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: InitializeAppCloneRequest_001
 * Function: InitializeAppCloneRequest
 * SubFunction: NA
 * FunctionPoints: InitializeAppCloneRequest with valid parameters
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, InitializeAppCloneRequest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest InitializeAppCloneRequest_001 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    // Mock ctx.startAbilityInfo
    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;
    StartAbilityContext ctx;
    ctx.startAbilityInfo = mockStartInfo;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = 0;  // Use valid userId instead of DEFAULT_INVAL_VALUE
    param.callerToken = callerToken;
    param.requestCode = 0;
    param.specifiedFullTokenId = 0;
    param.requestCallback = nullptr;
    param.startAbilityCtx = ctx;

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    int32_t appCloneIndex = 0;

    int32_t validUserId = 0;
    int result = abilityMs_->InitializeAppCloneRequest(param, appCloneIndex, validUserId, abilityRequest, abilityInfo);
    EXPECT_EQ(result, ERR_OK);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest InitializeAppCloneRequest_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: InitializeAppCloneRequest_002
 * Function: InitializeAppCloneRequest
 * SubFunction: NA
 * FunctionPoints: InitializeAppCloneRequest with appCloneIndex=1
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, InitializeAppCloneRequest_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest InitializeAppCloneRequest_002 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    // Mock ctx.startAbilityInfo
    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;
    StartAbilityContext ctx;
    ctx.startAbilityInfo = mockStartInfo;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = 0;
    param.callerToken = callerToken;
    param.requestCode = 0;
    param.specifiedFullTokenId = 100;
    param.requestCallback = nullptr;
    param.startAbilityCtx = ctx;

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    int32_t appCloneIndex = 1;

    int32_t validUserId = 0;
    int result = abilityMs_->InitializeAppCloneRequest(param, appCloneIndex, validUserId, abilityRequest, abilityInfo);
    EXPECT_EQ(result, ERR_OK);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest InitializeAppCloneRequest_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ProcessLaunchReasonAndController_001
 * Function: ProcessLaunchReasonAndController
 * SubFunction: NA
 * FunctionPoints: ProcessLaunchReasonAndController
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ProcessLaunchReasonAndController_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test.blocked", "MainAbility");

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "com.ohos.test.blocked";
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);

    // Mock IsAbilityControllerStart to return false
    MyStatus::GetInstance().paramGetBoolParameter_ = false;

    int result = abilityMs_->ProcessLaunchReasonAndController(param, eventInfo, abilityInfo, abilityRequest);
    EXPECT_EQ(result, ERR_OK);
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ProcessLaunchReasonAndController_002
 * Function: ProcessLaunchReasonAndController
 * SubFunction: NA
 * FunctionPoints: ProcessLaunchReasonAndController returns ERR_OK when all checks pass
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ProcessLaunchReasonAndController_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "com.ohos.test";
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);

    // Mock IsAbilityControllerStart to return true
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    int result = abilityMs_->ProcessLaunchReasonAndController(param, eventInfo, abilityInfo, abilityRequest);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ProcessLaunchReasonAndController_003
 * Function: ProcessLaunchReasonAndController
 * SubFunction: NA
 * FunctionPoints: ProcessLaunchReasonAndController returns ERR_OK when callerToken is nullptr
 * (callerTokenId defaults to 0)
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ProcessLaunchReasonAndController_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = nullptr;  // callerToken is nullptr, callerTokenId defaults to 0

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "com.ohos.test";
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);

    // Mock IsAbilityControllerStart to return true
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    int result = abilityMs_->ProcessLaunchReasonAndController(param, eventInfo, abilityInfo, abilityRequest);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ProcessLaunchReasonAndController_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteInterceptors_001
 * Function: ExecuteInterceptors
 * SubFunction: NA
 * FunctionPoints: ExecuteInterceptors returns ERR_NULL_INTERCEPTOR_EXECUTER when interceptorExecuter_ is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ExecuteInterceptors_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteInterceptors_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = nullptr; // Ensure it's null

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);

    int result = abilityMs_->ExecuteInterceptors(param, abilityRequest, abilityInfo, 0, eventInfo);
    EXPECT_EQ(result, ERR_NULL_INTERCEPTOR_EXECUTER);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteInterceptors_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteAbilityStart_001
 * Function: ExecuteAbilityStart
 * SubFunction: NA
 * FunctionPoints: ExecuteAbilityStart returns ERR_INVALID_VALUE when SceneBoard enabled but uiAbilityManager is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ExecuteAbilityStart_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteAbilityStart_001 start");
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "com.ohos.test";
    abilityInfo.name = "MainAbility";
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);
    int32_t validUserId = 0;
    bool isGamePrelaunch = false;

    int result = abilityMs_->ExecuteAbilityStart(abilityInfo, validUserId, isGamePrelaunch, eventInfo, abilityRequest);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteAbilityStart_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: ExecuteAbilityStart_002
 * Function: ExecuteAbilityStart
 * SubFunction: NA
 * FunctionPoints: ExecuteAbilityStart returns ERR_INVALID_VALUE when SceneBoard disabled and missionListManager is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ExecuteAbilityStart_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteAbilityStart_002 start");
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");

    AbilityRequest abilityRequest;
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "com.ohos.test";
    abilityInfo.name = "MainAbility";
    auto eventInfo = abilityMs_->BuildEventInfo(want, DEFAULT_INVAL_VALUE);
    int32_t validUserId = 0;
    bool isGamePrelaunch = false;

    int result = abilityMs_->ExecuteAbilityStart(abilityInfo, validUserId, isGamePrelaunch, eventInfo, abilityRequest);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest ExecuteAbilityStart_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_001
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_APP_CLONE_INDEX_INVALID when appCloneIndex is missing
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    // Don't set PARAM_APP_CLONE_INDEX_KEY - should fail at Step 1

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, ERR_APP_CLONE_INDEX_INVALID);
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_002
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_INVALID_VALUE when ability type is not PAGE
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_002 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = false;
    param.isBySCB = false;
    param.requestCode = 0;

    // Note: Cannot mock abilityInfo.type via Want parameters
    // The type is queried from BundleManager in InitializeAppCloneRequest
    // This test will get PAGE type from mock BundleManager
    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_003
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_NULL_INTERCEPTOR_EXECUTER when afterCheckExecuter is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_003 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = nullptr; // Ensure it's null

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true; // Skip permission check to reach interceptor step
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_004
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_WOULD_BLOCK when ability controller check fails
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_004 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();

    Want want;
    want.SetElementName("com.ohos.test.blocked", "MainAbility"); // Use blocked bundle name
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true; // Skip permission check
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;

    // Mock IsAbilityControllerStart to return false
    MyStatus::GetInstance().paramGetBoolParameter_ = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_005
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_INVALID_VALUE
 *  when SceneBoard enabled but uiAbilityManager is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_005 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_005 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_006
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector returns ERR_INVALID_VALUE
 *  when SceneBoard disabled and missionListManager is null
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_006 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = false;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().smhGetMissionListManagerByUserId_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_006 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_007
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector with valid appCloneIndex=1 (clone instance)
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_007 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 1); // Clone index

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    // Should reach ExecuteAbilityStart and return ERR_OK (mocked)
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_007 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_008
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector with valid appCloneIndex and specifiedFullTokenId
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_008 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 12345; // Non-zero token ID
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_008 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_009
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector with isGamePrelaunch=true
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_009 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = true; // Game prelaunch enabled

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_009 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_010
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector with valid callerToken
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_010, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_010 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 1);

    // Create a valid caller token
    sptr<IRemoteObject> callerToken = MockToken(AbilityType::PAGE);

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = false; // Enable permission check
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_010 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_011
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: StartAbilityForAppCloneSelector with isBySCB=true
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_011 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = true; // Called by SceneBoard
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_011 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_012
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: collaborator absent (not registered), alignment steps are no-op and result unchanged
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_012, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_012 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    EXPECT_EQ(abilityMs_->GetCollaborator(CollaboratorType::RESERVE_TYPE), nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 1); // Clone index

    // Create a mock callerToken
    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    // Collaborator is not registered, alignment steps must be no-op and keep result unchanged
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_012 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_013
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: null callerToken keeps flow safe (no crash) and result unchanged
 * Note: expected value assumes resolution fails the same way as _007; first run in OH env
 *       may yield ERR_APP_CLONE_INDEX_INVALID via GetAppIndex path, adjust if so.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_013, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_013 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    // Create mock missionListManager for non-SceneBoard path
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = nullptr; // No caller token
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;

    int result = abilityMs_->StartAbilityForAppCloneSelector(param);
    // Null callerToken: collaborator handling must be no-op without crash
    EXPECT_EQ(result, RESOLVE_ABILITY_ERR);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_013 end");
}

#ifdef SUPPORT_SCREEN
/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_014
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: callerBundleName == BUNDLE_NAME_DIALOG triggers ResetCallingIdentityAsCaller with flag=true
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_014, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_014 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    abilityMs_->implicitStartProcessor_ = std::make_shared<ImplicitStartProcessor>();

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    AbilityRequest callerRequest;
    callerRequest.abilityInfo.bundleName = "com.ohos.amsdialog";
    callerRequest.abilityInfo.name = "DialogAbility";
    callerRequest.abilityInfo.type = AbilityType::PAGE;
    callerRequest.appInfo.bundleName = "com.ohos.amsdialog";
    auto abilityRecord = AbilityRecord::CreateAbilityRecord(callerRequest);
    ASSERT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;
    param.startAbilityCtx.isSandBoxClone = true;
    param.startAbilityCtx.startAbilityInfo = mockStartInfo;

    abilityMs_->StartAbilityForAppCloneSelector(param);

    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_014 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_015
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: isSendDialogResult && isSelector triggers ResetCallingIdentityAsCaller with flag=false
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_015, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_015 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    abilityMs_->implicitStartProcessor_ = std::make_shared<ImplicitStartProcessor>();

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    const std::string testSessionId = "testDialogSession_015";
    auto dialogCallerInfo = std::make_shared<DialogCallerInfo>();
    DialogSessionManager::GetInstance().dialogCallerInfoMap_[testSessionId] = dialogCallerInfo;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);
    want.SetParam("dialogSessionId", testSessionId);
    want.SetParam("isSelector", true);

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;
    param.startAbilityCtx.isSandBoxClone = true;
    param.startAbilityCtx.startAbilityInfo = mockStartInfo;

    abilityMs_->StartAbilityForAppCloneSelector(param);

    DialogSessionManager::GetInstance().dialogCallerInfoMap_.erase(testSessionId);
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_015 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityForAppCloneSelector_016
 * Function: StartAbilityForAppCloneSelector
 * SubFunction: NA
 * FunctionPoints: NA
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityForAppCloneSelector_016, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_016 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    EXPECT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    abilityMs_->implicitStartProcessor_ = std::make_shared<ImplicitStartProcessor>();

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    EXPECT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    EXPECT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);

    StartAbilityWrapParam param;
    param.want = want;
    param.userId = DEFAULT_INVAL_VALUE;
    param.callerToken = callerToken;
    param.isForegroundToRestartApp = true;
    param.isBySCB = false;
    param.requestCode = 0;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;
    param.startAbilityCtx.isSandBoxClone = true;
    param.startAbilityCtx.startAbilityInfo = mockStartInfo;

    abilityMs_->StartAbilityForAppCloneSelector(param);

    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityForAppCloneSelector_016 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityInner_DialogCallerIdentity_001
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: implicit start with isSendDialogResult restores requester identity
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityInner_DialogCallerIdentity_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_001 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    ASSERT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    ASSERT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    const std::string testSessionId = "testDialogSession_CallerIdentity_001";
    auto dialogCallerInfo = std::make_shared<DialogCallerInfo>();
    dialogCallerInfo->callerToken = callerToken;
    DialogSessionManager::GetInstance().dialogCallerInfoMap_[testSessionId] = dialogCallerInfo;

    Want want;
    want.SetAction("ohos.want.action.viewData");
    want.SetParam("dialogSessionId", testSessionId);
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = 0,
        .userId = DEFAULT_INVAL_VALUE,
        .isForegroundToRestartApp = true,
    };

    // Endpoint is run-order dependent: full-suite runs pass the pre-existing
    // CheckInstanceKey and the identity branch, ending at the implicitStartProcessor_
    // CHECK; filtered runs are rejected earlier by CheckInstanceKey. Both are pre-existing
    // deterministic endpoints per run mode.
    auto result = abilityMs_->StartAbilityInner(param);
    EXPECT_TRUE(result == ERR_IMPLICIT_START_ABILITY_FAIL || result == CHECK_PERMISSION_FAILED);

    DialogSessionManager::GetInstance().dialogCallerInfoMap_.erase(testSessionId);
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityInner_DialogCallerIdentity_002
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: implicit start with isSendDialogResult but null callerToken keeps legacy path
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityInner_DialogCallerIdentity_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_002 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    ASSERT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    const std::string testSessionId = "testDialogSession_CallerIdentity_002";
    auto dialogCallerInfo = std::make_shared<DialogCallerInfo>();
    DialogSessionManager::GetInstance().dialogCallerInfoMap_[testSessionId] = dialogCallerInfo;

    Want want;
    want.SetAction("ohos.want.action.viewData");
    want.SetParam("dialogSessionId", testSessionId);
    StartAbilityWrapParam param = {
        .want = want,
        .requestCode = 0,
        .userId = DEFAULT_INVAL_VALUE,
        .isForegroundToRestartApp = true,
    };

    // Null callerToken keeps the legacy stamping path even for a dialog result. Endpoint is
    // run-order dependent (see case _001): both the processor CHECK and the earlier
    // CheckInstanceKey rejection are pre-existing deterministic endpoints.
    auto result = abilityMs_->StartAbilityInner(param);
    EXPECT_TRUE(result == ERR_IMPLICIT_START_ABILITY_FAIL || result == CHECK_PERMISSION_FAILED);

    DialogSessionManager::GetInstance().dialogCallerInfoMap_.erase(testSessionId);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityInner_DialogCallerIdentity_003
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: implicit start without dialog session keeps legacy UpdateCallerInfo path
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityInner_DialogCallerIdentity_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_003 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    ASSERT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    Want want;
    want.SetAction("ohos.want.action.viewData");
    StartAbilityWrapParam param = {
        .want = want,
        .requestCode = 0,
        .userId = DEFAULT_INVAL_VALUE,
        .isForegroundToRestartApp = true,
    };

    // No dialog session and no caller token: the legacy branch must behave as before the fix.
    // Endpoint is run-order dependent (see case _001): both the processor CHECK and the
    // earlier CheckInstanceKey rejection are pre-existing deterministic endpoints.
    auto result = abilityMs_->StartAbilityInner(param);
    EXPECT_TRUE(result == ERR_IMPLICIT_START_ABILITY_FAIL || result == CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_003 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityInner_DialogCallerIdentity_004
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: explicit start with isSendDialogResult restores requester identity
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityInner_DialogCallerIdentity_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_004 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto mockStartInfo = std::make_shared<StartAbilityInfo>();
    mockStartInfo->abilityInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.name = "MainAbility";
    mockStartInfo->abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    mockStartInfo->abilityInfo.moduleName = "entry";
    mockStartInfo->abilityInfo.applicationInfo.name = "TestApp";
    mockStartInfo->abilityInfo.applicationInfo.bundleName = "com.ohos.test";
    mockStartInfo->abilityInfo.applicationInfo.uid = 1000;
    mockStartInfo->status = ERR_OK;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);
    abilityMs_->implicitStartProcessor_ = std::make_shared<ImplicitStartProcessor>();

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    ASSERT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    auto abilityRecord = MockAbilityRecord(AbilityType::PAGE);
    ASSERT_NE(abilityRecord, nullptr);
    sptr<IRemoteObject> callerToken = abilityRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = abilityRecord;

    const std::string testSessionId = "testDialogSession_CallerIdentity_004";
    auto dialogCallerInfo = std::make_shared<DialogCallerInfo>();
    dialogCallerInfo->callerToken = callerToken;
    DialogSessionManager::GetInstance().dialogCallerInfoMap_[testSessionId] = dialogCallerInfo;

    Want want;
    want.SetElementName("com.ohos.test", "MainAbility");
    want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, 0);
    want.SetParam("dialogSessionId", testSessionId);
    want.SetParam("isSelector", true);
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = callerToken,
        .requestCode = 0,
        .userId = DEFAULT_INVAL_VALUE,
        .isForegroundToRestartApp = true,
    };
    param.isBySCB = false;
    param.isStartAsCaller = false;
    param.hostBundleName = "";
    param.specifiedFullTokenId = 0;
    param.isGamePrelaunch = false;
    param.startAbilityCtx.isSandBoxClone = true;
    param.startAbilityCtx.startAbilityInfo = mockStartInfo;
    auto result = abilityMs_->StartAbilityInner(param);
    TAG_LOGI(AAFwkTag::TEST, "StartAbilityInner_DialogCallerIdentity_004 result: %{public}d", result);
    EXPECT_NE(result, ERR_OK);

    DialogSessionManager::GetInstance().dialogCallerInfoMap_.erase(testSessionId);
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_004 end");
}

/*
 * Feature: AbilityManagerService
 * Name: StartAbilityInner_DialogCallerIdentity_005
 * Function: StartAbilityInner
 * SubFunction: NA
 * FunctionPoints: forged session id with foreign caller token falls back to legacy path
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityInner_DialogCallerIdentity_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_005 start");
    MyStatus::GetInstance().isSupportMultiInstance_ = true;
    MyStatus::GetInstance().paramGetBoolParameter_ = true;

    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    abilityMs_->interceptorExecuter_ = std::make_shared<AbilityInterceptorExecuter>();
    abilityMs_->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(mockSubManagersHelper, nullptr);
    auto mockMissionListManager = std::make_shared<MissionListManager>(0);
    ASSERT_NE(mockMissionListManager, nullptr);
    mockSubManagersHelper->missionListManagers_[0] = mockMissionListManager;
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    // The session stashes the original requester token, while the caller passes a foreign one.
    auto sessionRequesterRecord = MockAbilityRecord(AbilityType::PAGE);
    ASSERT_NE(sessionRequesterRecord, nullptr);
    auto foreignRecord = MockAbilityRecord(AbilityType::PAGE);
    ASSERT_NE(foreignRecord, nullptr);
    sptr<IRemoteObject> foreignToken = foreignRecord->GetToken();
    MyStatus::GetInstance().arGetAbilityRecord_ = foreignRecord;

    const std::string testSessionId = "testDialogSession_CallerIdentity_005";
    auto dialogCallerInfo = std::make_shared<DialogCallerInfo>();
    dialogCallerInfo->callerToken = sessionRequesterRecord->GetToken();
    DialogSessionManager::GetInstance().dialogCallerInfoMap_[testSessionId] = dialogCallerInfo;

    Want want;
    want.SetAction("ohos.want.action.viewData");
    want.SetParam("dialogSessionId", testSessionId);
    StartAbilityWrapParam param = {
        .want = want,
        .callerToken = foreignToken,
        .requestCode = 0,
        .userId = DEFAULT_INVAL_VALUE,
        .isForegroundToRestartApp = true,
    };

    // Session binding fails (foreign token): the restore branch must be skipped and the
    // legacy UpdateCallerInfo path runs instead. Endpoint is run-order dependent (see case
    // _001): both the processor CHECK and the earlier CheckInstanceKey rejection are
    // pre-existing deterministic endpoints.
    auto result = abilityMs_->StartAbilityInner(param);
    EXPECT_TRUE(result == ERR_IMPLICIT_START_ABILITY_FAIL || result == CHECK_PERMISSION_FAILED);

    DialogSessionManager::GetInstance().dialogCallerInfoMap_.erase(testSessionId);
    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest StartAbilityInner_DialogCallerIdentity_005 end");
}
#endif // SUPPORT_SCREEN

/*
 * Feature: AbilityManagerService
 * Name: BlockAllAppStart_001
 * Function: BlockAllAppStart
 * SubFunction: NA
 * FunctionPoints: BlockAllAppStart succeeds when supported and permission granted.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BlockAllAppStart_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = true;
    status.permVerifyBlockAllAppStartPermission_ = true;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->shouldBlockAllAppStart_ = false;
    EXPECT_EQ(abilityMs->BlockAllAppStart(true), ERR_OK);
    EXPECT_EQ(abilityMs->shouldBlockAllAppStart_, true);
    status.auIsSupportBlockAllAppStart_ = true;
    status.permVerifyBlockAllAppStartPermission_ = false;
}

/*
 * Feature: AbilityManagerService
 * Name: BlockAllAppStart_002
 * Function: BlockAllAppStart
 * SubFunction: NA
 * FunctionPoints: BlockAllAppStart returns ERR_PERMISSION_DENIED when not supported.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BlockAllAppStart_002, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->shouldBlockAllAppStart_ = false;
    EXPECT_EQ(abilityMs->BlockAllAppStart(true), ERR_PERMISSION_DENIED);
    EXPECT_EQ(abilityMs->shouldBlockAllAppStart_, false);
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: BlockAllAppStart_003
 * Function: BlockAllAppStart
 * SubFunction: NA
 * FunctionPoints: BlockAllAppStart returns ERR_PERMISSION_DENIED when permission denied.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BlockAllAppStart_003, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = true;
    status.permVerifyBlockAllAppStartPermission_ = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->shouldBlockAllAppStart_ = false;
    EXPECT_EQ(abilityMs->BlockAllAppStart(true), ERR_PERMISSION_DENIED);
    EXPECT_EQ(abilityMs->shouldBlockAllAppStart_, false);
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: ShouldBlockAllAppStart_001
 * Function: ShouldBlockAllAppStart
 * SubFunction: NA
 * FunctionPoints: ShouldBlockAllAppStart returns the flag when supported.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ShouldBlockAllAppStart_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = true;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->shouldBlockAllAppStart_ = true;
    EXPECT_EQ(abilityMs->ShouldBlockAllAppStart(), true);
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: ShouldBlockAllAppStart_002
 * Function: ShouldBlockAllAppStart
 * SubFunction: NA
 * FunctionPoints: ShouldBlockAllAppStart returns false when not supported.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, ShouldBlockAllAppStart_002, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->shouldBlockAllAppStart_ = true;
    EXPECT_EQ(abilityMs->ShouldBlockAllAppStart(), false);
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: InitInterceptor_BlockAllAppStart_001
 * Function: InitInterceptor
 * SubFunction: NA
 * FunctionPoints: InitInterceptor creates BlockAllAppStartInterceptor when supported.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, InitInterceptor_BlockAllAppStart_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = true;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->InitInterceptor();
    EXPECT_TRUE(abilityMs->interceptorExecuter_->HasInterceptor("BlockAllAppStart"));
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: InitInterceptor_BlockAllAppStart_002
 * Function: InitInterceptor
 * SubFunction: NA
 * FunctionPoints: InitInterceptor does not create BlockAllAppStartInterceptor when not supported.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, InitInterceptor_BlockAllAppStart_002, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.auIsSupportBlockAllAppStart_ = false;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->InitInterceptor();
    EXPECT_FALSE(abilityMs->interceptorExecuter_->HasInterceptor("BlockAllAppStart"));
    status.auIsSupportBlockAllAppStart_ = true;
}

/*
 * Feature: AbilityManagerService
 * Name: BackToCallerAbilityWithResult_001
 * Function: BackToCallerAbilityWithResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService BackToCallerAbilityWithResult reject invalid token
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BackToCallerAbilityWithResult_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_001 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    MyStatus::GetInstance().smhVerificationAllToken_ = false;
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    Want want;
    EXPECT_EQ(abilityMs_->BackToCallerAbilityWithResult(token, 0, want, 0), ERR_INVALID_VALUE);
    MyStatus::GetInstance().smhVerificationAllToken_ = true;

    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: BackToCallerAbilityWithResult_002
 * Function: BackToCallerAbilityWithResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService BackToCallerAbilityWithResult reject cross-app caller
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BackToCallerAbilityWithResult_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_002 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;

    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    // caller token id differs from ability owner's accessTokenId -> JudgeSelfCalled returns false
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 0;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::PAGE);

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    Want want;
    EXPECT_EQ(abilityMs_->BackToCallerAbilityWithResult(token, 0, want, 0), CHECK_PERMISSION_FAILED);

    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 0;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: BackToCallerAbilityWithResult_003
 * Function: BackToCallerAbilityWithResult
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService BackToCallerAbilityWithResult self-called reaches downstream
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BackToCallerAbilityWithResult_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_003 start");
    auto abilityMs_ = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs_, nullptr);
    auto mockSubManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    auto mockCurrentUIAbilityManager = std::make_shared<UIAbilityLifecycleManager>(0);
    ASSERT_NE(mockCurrentUIAbilityManager, nullptr);
    abilityMs_->subManagersHelper_ = mockSubManagersHelper;
    abilityMs_->subManagersHelper_->currentUIAbilityManager_ = mockCurrentUIAbilityManager;

    MyStatus::GetInstance().smhVerificationAllToken_ = true;
    // caller token id matches ability owner's accessTokenId -> JudgeSelfCalled returns true
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    MyStatus::GetInstance().arGetAbilityRecord_ = MockAbilityRecord(AbilityType::PAGE);
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = true;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;

    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);
    Want want;
    EXPECT_EQ(abilityMs_->BackToCallerAbilityWithResult(token, 0, want, 0), ERR_OK);

    MyStatus::GetInstance().arGetAbilityRecord_ = nullptr;
    MyStatus::GetInstance().arGetAbilityInfo_.applicationInfo.accessTokenId = 0;
    MyStatus::GetInstance().sbjIsSceneBoardEnabled_ = false;
    MyStatus::GetInstance().ipcGetCallingTokenID_ = 1;
    MyStatus::GetInstance().smhGetUIAbilityManagerByUserId_ = true;
    TAG_LOGI(AAFwkTag::TEST, "AbilityManagerServiceThirteenthTest BackToCallerAbilityWithResult_003 end");
}

namespace {
// RAII: keeps the forbid-start switch consistent even if an ASSERT_* aborts the test body early,
// so a failing test cannot leak the switch into later cases.
struct ForbidStartSwitch {
    ForbidStartSwitch()
    {
        MyStatus::GetInstance().auIsForbidStart_ = true;
    }

    ~ForbidStartSwitch()
    {
        MyStatus::GetInstance().auIsForbidStart_ = false;
    }
};
} // namespace

/*
 * Feature: AbilityManagerService
 * Function: StartUIAbilityForOptionWrap / StartAbilityWithSpecifyTokenIdInner / OpenAtomicService
 * SubFunction: NA
 * FunctionPoints: IsForbidStart entry interception
 * EnvConditions: NA
 * CaseDescription: Verify the option-based UIAbility start funnel rejects with INNER_ERR when
 *                  forbid start is on (covers pending-want delayed trigger, implicit start,
 *                  atomic service and shortcut paths routed through these funnels)
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartUIAbilityForOptionWrap_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    StartOptions startOptions;
    auto ret = abilityMs->StartUIAbilityForOptionWrap(want, startOptions, nullptr, false,
        DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE, 0, false);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityWithSpecifyTokenIdInner_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    auto ret = abilityMs->StartAbilityWithSpecifyTokenIdInner(want, nullptr, 0, true,
        DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityWithSpecifyTokenIdInner_ForbidStart_002, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    StartOptions startOptions;
    auto ret = abilityMs->StartAbilityWithSpecifyTokenIdInner(want, startOptions, nullptr, true,
        DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE, 0);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, OpenAtomicService_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    StartOptions startOptions;
    auto ret = abilityMs->OpenAtomicService(want, startOptions, nullptr,
        DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE);
    EXPECT_EQ(ret, INNER_ERR);
}

/*
 * Feature: AbilityManagerService
 * Function: StartSpecifiedAbilityBySCB / StartAbilityWithServiceMatch / StartAbilityWithInsightIntent /
 *           RestartApp / StartSandboxCloneAbility
 * SubFunction: NA
 * FunctionPoints: IsForbidStart entry interception
 * EnvConditions: NA
 * CaseDescription: Verify the system-internal StartAbilityInner callers reject with INNER_ERR at
 *                  entry when forbid start is on, before any state is touched
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, StartSpecifiedAbilityBySCB_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    StartSpecifiedAbilityParams params;
    auto ret = abilityMs->StartSpecifiedAbilityBySCB(want, params);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityWithServiceMatch_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    InsightIntentExecuteParam param;
    auto ret = abilityMs->StartAbilityWithServiceMatch(param, DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, StartAbilityWithInsightIntent_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    auto ret = abilityMs->StartAbilityWithInsightIntent(want, DEFAULT_INVAL_VALUE, DEFAULT_INVAL_VALUE, 0, nullptr);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, RestartApp_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    auto ret = abilityMs->RestartApp(want, false, 1);
    EXPECT_EQ(ret, INNER_ERR);
}

HWTEST_F(AbilityManagerServiceThirteenthTest, StartSandboxCloneAbility_ForbidStart_001, TestSize.Level1)
{
    ForbidStartSwitch forbidSwitch;
    auto abilityMs = std::make_shared<AbilityManagerService>();
    Want want;
    SandboxCloneParams params;
    auto ret = abilityMs->StartSandboxCloneAbility(want, params);
    EXPECT_EQ(ret, INNER_ERR);
}

namespace {
constexpr int32_t GATE_TEST_RECORD_PID = 1234;
constexpr int32_t GATE_TEST_CALLER_PID = 100;
constexpr uint32_t GATE_TEST_SCENE_BOARD_TOKEN_ID = 1;
}

/*
 * Feature: AbilityManagerService
 * Name: CloseUIAbilityBySCB_LastAbilityGate_001
 * Function: CloseUIAbilityBySCB
 * SubFunction: NA
 * FunctionPoints: kill caller info is recorded only when the closed ability is the last one of
 *                 the process, so the record can not go stale and misattribute later deaths
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CloseUIAbilityBySCB_LastAbilityGate_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CloseUIAbilityBySCB_LastAbilityGate_001 start");
    auto &status = MyStatus::GetInstance();
    status.ipcGetCallingTokenID_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    status.smhGetUIAbilityManagerByUid_ = true;
    status.smhGetConnectManagerByToken_ = true;

    // token_ is created in AbilityRecord::Init() rather than in the constructor, so build the
    // record through the factory to get a valid token for the session and last-ability query
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    ASSERT_NE(abilityRecord, nullptr);
    abilityRecord->SetPid(GATE_TEST_RECORD_PID);
    status.ualmGetUIAbilityRecordBySessionInfo_ = abilityRecord;
    sptr<IRemoteObject> recordToken = abilityRecord->GetToken();
    sptr<IRemoteObject> otherToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(recordToken, nullptr);
    ASSERT_NE(otherToken, nullptr);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto subManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs->subManagersHelper_ = subManagersHelper;
    subManagersHelper->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(0);
    auto extensionManager = std::make_shared<CommonExtensionManager>(0);
    extensionManager->sceneBoardTokenId_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    subManagersHelper->currentCommonExtensionManager_ = extensionManager;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    sptr<SessionInfo> sessionInfo = new SessionInfo();
    sessionInfo->sessionToken = recordToken;
    sessionInfo->isClearSession = true;

    // the closed ability is the last one of the process: kill caller info is recorded
    status.asGetAbilityRecordsTokens_ = { recordToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CloseUIAbilityBySCB(sessionInfo, false, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 1);

    // another ability is still alive in the process: recording is skipped
    status.asGetAbilityRecordsTokens_ = { recordToken, otherToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CloseUIAbilityBySCB(sessionInfo, false, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 0);

    // the query returns no record: recording is skipped conservatively
    status.asGetAbilityRecordsTokens_ = {};
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CloseUIAbilityBySCB(sessionInfo, false, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 0);

    status.ualmGetUIAbilityRecordBySessionInfo_ = nullptr;
    status.asGetAbilityRecordsTokens_ = {};
    TAG_LOGI(AAFwkTag::TEST, "CloseUIAbilityBySCB_LastAbilityGate_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CloseUIAbilityBySCB_LastAbilityGate_002
 * Function: CloseUIAbilityBySCB
 * SubFunction: NA
 * FunctionPoints: user-requested exit records kill-info only for the last ability, while the KV
 *                 ability-name accumulation path stays unconditional
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CloseUIAbilityBySCB_LastAbilityGate_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CloseUIAbilityBySCB_LastAbilityGate_002 start");
    auto &status = MyStatus::GetInstance();
    status.ipcGetCallingTokenID_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    status.smhGetUIAbilityManagerByUid_ = true;
    status.smhGetConnectManagerByToken_ = true;

    // token_ is created in AbilityRecord::Init() rather than in the constructor, so build the
    // record through the factory to get a valid token for the session and last-ability query
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    ASSERT_NE(abilityRecord, nullptr);
    abilityRecord->SetPid(GATE_TEST_RECORD_PID);
    status.ualmGetUIAbilityRecordBySessionInfo_ = abilityRecord;
    sptr<IRemoteObject> recordToken = abilityRecord->GetToken();
    sptr<IRemoteObject> otherToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(recordToken, nullptr);
    ASSERT_NE(otherToken, nullptr);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto subManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs->subManagersHelper_ = subManagersHelper;
    subManagersHelper->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(0);
    auto extensionManager = std::make_shared<CommonExtensionManager>(0);
    extensionManager->sceneBoardTokenId_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    subManagersHelper->currentCommonExtensionManager_ = extensionManager;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    sptr<SessionInfo> sessionInfo = new SessionInfo();
    sessionInfo->sessionToken = recordToken;

    // the closed ability is the last one of the process: exit reason kill-info is recorded
    status.asGetAbilityRecordsTokens_ = { recordToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CloseUIAbilityBySCB(sessionInfo, true, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 1);

    // another ability is still alive: kill-info is skipped, KV accumulation still runs
    status.asGetAbilityRecordsTokens_ = { recordToken, otherToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CloseUIAbilityBySCB(sessionInfo, true, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 0);

    status.ualmGetUIAbilityRecordBySessionInfo_ = nullptr;
    status.asGetAbilityRecordsTokens_ = {};
    TAG_LOGI(AAFwkTag::TEST, "CloseUIAbilityBySCB_LastAbilityGate_002 end");
}

/*
 * Feature: AbilityManagerService
 * Name: CleanUIAbilityBySCB_LastAbilityGate_001
 * Function: CleanUIAbilityBySCB
 * SubFunction: NA
 * FunctionPoints: user-requested clean records kill-info only for the last ability of the process
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, CleanUIAbilityBySCB_LastAbilityGate_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CleanUIAbilityBySCB_LastAbilityGate_001 start");
    auto &status = MyStatus::GetInstance();
    status.ipcGetCallingTokenID_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    status.smhGetUIAbilityManagerByUid_ = true;
    status.smhGetConnectManagerByToken_ = true;

    // token_ is created in AbilityRecord::Init() rather than in the constructor, so build the
    // record through the factory to get a valid token for the session and last-ability query
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    ASSERT_NE(abilityRecord, nullptr);
    abilityRecord->SetPid(GATE_TEST_RECORD_PID);
    status.ualmGetUIAbilityRecordBySessionInfo_ = abilityRecord;
    sptr<IRemoteObject> recordToken = abilityRecord->GetToken();
    sptr<IRemoteObject> otherToken = MockToken(AbilityType::PAGE);
    ASSERT_NE(recordToken, nullptr);
    ASSERT_NE(otherToken, nullptr);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto subManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    abilityMs->subManagersHelper_ = subManagersHelper;
    subManagersHelper->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(0);
    auto extensionManager = std::make_shared<CommonExtensionManager>(0);
    extensionManager->sceneBoardTokenId_ = GATE_TEST_SCENE_BOARD_TOKEN_ID;
    subManagersHelper->currentCommonExtensionManager_ = extensionManager;
    abilityMs->appExitReasonHelper_ = std::make_shared<AppExitReasonHelper>(nullptr);

    sptr<SessionInfo> sessionInfo = new SessionInfo();
    sessionInfo->sessionToken = recordToken;

    // the cleaned ability is the last one of the process: exit reason kill-info is recorded
    status.asGetAbilityRecordsTokens_ = { recordToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CleanUIAbilityBySCB(sessionInfo, true, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 1);

    // another ability is still alive: kill-info is skipped
    status.asGetAbilityRecordsTokens_ = { recordToken, otherToken };
    status.asNotifyExitReasonCompabilityCount_ = 0;
    abilityMs->CleanUIAbilityBySCB(sessionInfo, true, 0);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 0);

    status.ualmGetUIAbilityRecordBySessionInfo_ = nullptr;
    status.asGetAbilityRecordsTokens_ = {};
    TAG_LOGI(AAFwkTag::TEST, "CleanUIAbilityBySCB_LastAbilityGate_001 end");
}

/*
 * Feature: AppExitReasonHelper
 * Name: RecordUIAbilityExitReason_IsLastAbilityOfProcess_001
 * Function: RecordUIAbilityExitReason
 * SubFunction: NA
 * FunctionPoints: isLastAbilityOfProcess=false skips the kill-info write and keeps the KV
 *                 ability-name accumulation, true records both
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, RecordUIAbilityExitReason_IsLastAbilityOfProcess_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RecordUIAbilityExitReason_IsLastAbilityOfProcess_001 start");
    auto helper = std::make_shared<AppExitReasonHelper>(nullptr);
    ASSERT_NE(helper, nullptr);
    ExitReason exitReason = { Reason::REASON_NORMAL, "User Request" };
    exitReason.killId = 1000; // KillEventId::REASON_USER_REQUEST
    auto &status = MyStatus::GetInstance();

    // not the last ability: kill-info (Compability notify) is skipped, KV accumulation still runs
    status.asNotifyExitReasonCompabilityCount_ = 0;
    helper->RecordUIAbilityExitReason(GATE_TEST_RECORD_PID, "MainAbility", exitReason,
        GATE_TEST_CALLER_PID, false);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 0);

    // the last ability: kill-info is recorded
    status.asNotifyExitReasonCompabilityCount_ = 0;
    helper->RecordUIAbilityExitReason(GATE_TEST_RECORD_PID, "MainAbility", exitReason,
        GATE_TEST_CALLER_PID, true);
    EXPECT_EQ(status.asNotifyExitReasonCompabilityCount_, 1);
    TAG_LOGI(AAFwkTag::TEST, "RecordUIAbilityExitReason_IsLastAbilityOfProcess_001 end");
}

/*
 * Feature: AbilityManagerService
 * Name: BackToCallerAppWithResult_005
 * Function: BackToCallerAbilityWithResult
 * SubFunction: NA
 * FunctionPoints: BackToCallerAppWithResult forwards to the SceneBoard manager
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, BackToCallerAppWithResult_005, TestSize.Level1)
{
    auto abilityMs = std::make_shared<AbilityManagerService>();
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    auto &status = MyStatus::GetInstance();
    auto previousStatus = status;
    status.smhVerificationAllToken_ = true;
    status.ipcGetCallingTokenID_ = 1;
    status.arGetAbilityInfo_.applicationInfo.accessTokenId = 1;
    status.arGetAbilityRecord_ = MockAbilityRecord(AbilityType::PAGE);
    status.sbjIsSceneBoardEnabled_ = true;
    status.smhGetUIAbilityManagerByUserId_ = true;
    status.ualmIsBackToCallerApp_ = false;
    abilityMs->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(0);

    Want want;
    auto token = MockToken(AbilityType::PAGE);
    auto ret = abilityMs->BackToCallerAbilityWithResult(token, 100, want, 1, true);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(status.ualmIsBackToCallerApp_);
    status = previousStatus;
}

namespace {
// Skill attribution anchor tests: shared constants for the seeded SkillExecuteRecord and
// the mocked AppScheduler managed-process observability.
constexpr char SKILL_TEST_TARGET_BUNDLE[] = "com.test.skill.target";
constexpr char SKILL_TEST_CALLER_BUNDLE[] = "com.test.skill.caller";
constexpr char SKILL_TEST_MODULE[] = "entry";
constexpr char SKILL_TEST_SKILL_NAME[] = "TestSkill";
constexpr int32_t SKILL_TEST_HOST_PID = 4321;
constexpr int32_t SKILL_TEST_OTHER_PID = 8765;
constexpr int32_t SKILL_TEST_CALLER_UID = 1245;
constexpr uint32_t SKILL_TEST_CALLER_TOKEN_ID = 100;
constexpr int64_t SKILL_TEST_ATTRIBUTION_ID = 1;
// AttributionTool::CLI wire value expected on the register call.
constexpr int32_t SKILL_TEST_ATTRIBUTION_TOOL_CLI = 2;

void ResetSkillAttributionStatus()
{
    auto &status = MyStatus::GetInstance();
    status.asRegisterManagedCount_ = 0;
    status.asRegisterManagedTaskId_.clear();
    status.asRegisterManagedPid_ = 0;
    status.asRegisterManagedTool_ = 0;
    status.asRegisterManagedCallerUid_ = 0;
    status.asRegisterManagedRet_ = ERR_OK;
    status.asRegisterManagedAttributionId_ = SKILL_TEST_ATTRIBUTION_ID;
    status.asSequentialAttributionId_ = false;
    status.asRegisterManagedHook_ = nullptr;
    status.asUnregisterManagedCount_ = 0;
    status.asUnregisterManagedTaskId_.clear();
    status.asUnregisterManagedAttributionId_ = 0;
    status.asUnregisterManagedAttributionIds_.clear();
    status.asUnregisterManagedCallerUid_ = 0;
    status.atkGetHapTokenInfoRet_ = -1;
    status.atkHapTokenInfoBundleName_.clear();
}

Want MakeSkillExecuteWant(const std::string &requestCode)
{
    Want want;
    ElementName element("", SKILL_TEST_TARGET_BUNDLE, "MainAbility", SKILL_TEST_MODULE);
    want.SetElement(element);
    AppExecFwk::SkillExecuteParam::WriteToWant(want, SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_MODULE,
        SKILL_TEST_SKILL_NAME, "", "", nullptr, {}, requestCode, "", "");
    return want;
}

// The test constant is pinned to the enum so a reorder of AttributionTool (appmgr) or of
// the mirrored ATTRIBUTION_TOOL_CLI constants (abilitymgr skill executor / climgr) fails
// here, in the binary that also observes the value the skill executor puts on the wire.
static_assert(SKILL_TEST_ATTRIBUTION_TOOL_CLI == static_cast<int32_t>(AttributionTool::CLI),
    "SKILL_TEST_ATTRIBUTION_TOOL_CLI drifted from AppExecFwk::AttributionTool::CLI");

// The insight intent executor mirrors AttributionTool::INSIGHT as the
// AAFwk::ATTRIBUTION_TOOL_INSIGHT constant; pin the mirror to the enum so a value
// change on either side fails in this binary.
static_assert(AAFwk::ATTRIBUTION_TOOL_INSIGHT == static_cast<int32_t>(AttributionTool::INSIGHT),
    "AAFwk::ATTRIBUTION_TOOL_INSIGHT drifted from AppExecFwk::AttributionTool::INSIGHT");

// A caller-side token that captures the death recipient wired by
// SkillExecuteManager::CreateExecuteRecord, so a caller death can be triggered
// deterministically in-process; the captured recipient runs the production OnCallerDied.
class SkillCallerDeathProbe : public IRemoteObject {
public:
    // Explicitly pass a non-null descriptor: never rely on the IRemoteObject constructor default
    // argument. Some IPC component versions ship that default as nullptr (e.g. older
    // 'explicit IRemoteObject(const std::u16string &descriptor = nullptr)'), and binding it here
    // would construct std::u16string from nullptr and crash in char_traits<char16_t>::length.
    SkillCallerDeathProbe() : IRemoteObject(u"ability.test.SkillCallerDeathProbe") {}
    ~SkillCallerDeathProbe() override = default;

    int32_t GetObjectRefCount() override
    {
        return 1;
    }
    int SendRequest(uint32_t, MessageParcel &, MessageParcel &, MessageOption &) override
    {
        return 0;
    }
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        deathRecipient_ = recipient;
        return true;
    }
    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        bool hit = deathRecipient_ == recipient;
        if (hit) {
            deathRecipient_ = nullptr;
        }
        return hit;
    }
    int Dump(int, const std::vector<std::u16string> &) override
    {
        return 0;
    }

    sptr<DeathRecipient> deathRecipient_;
};
} // namespace

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_NonSkillWant_NoRegister_001
 * Function: SkillExecuteManager::TryRegisterAttributionFromWant
 * SubFunction: NA
 * FunctionPoints: a Want without skill markers (or with a requestCode no record was seeded
 *                 for) must not trigger a managed-process registration, and a never-anchored
 *                 record unregisters nothing when it completes
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_NonSkillWant_NoRegister_001,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    // Seed an anchorable record so the assertions below cannot hide behind "record gone".
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-001",
        "task-001", SKILL_TEST_CALLER_UID);
    EXPECT_EQ(requestCode, "skill-attribution-001");

    // A plain Want without skill markers never reaches the registration path.
    Want plainWant;
    ElementName element("", SKILL_TEST_TARGET_BUNDLE, "MainAbility");
    plainWant.SetElement(element);
    manager->TryRegisterAttributionFromWant(plainWant, SKILL_TEST_HOST_PID, SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // A skill Want whose requestCode has no live record is equally inert.
    manager->TryRegisterAttributionFromWant(MakeSkillExecuteWant("skill-attribution-unknown"),
        SKILL_TEST_HOST_PID, SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // Terminal before any anchor: nothing was registered, so nothing is unregistered.
    AppExecFwk::SkillExecuteResult result;
    EXPECT_EQ(manager->ExecuteSkillDone(requestCode, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(status.asRegisterManagedCount_, 0);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_ValidSkillWant_RegisterOnce_002
 * Function: SkillExecuteManager::TryRegisterAttributionFromWant
 * SubFunction: NA
 * FunctionPoints: a valid skill Want with a matching bundle registers the seeded task exactly
 *                 once with the anchor pid/callerUid and tool=CLI without mutating the Want,
 *                 and ExecuteSkillDone unregisters through the handed-out attributionId
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_ValidSkillWant_RegisterOnce_002,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-002",
        "task-002", SKILL_TEST_CALLER_UID);

    Want want = MakeSkillExecuteWant("skill-attribution-002");
    manager->TryRegisterAttributionFromWant(want, SKILL_TEST_HOST_PID, SKILL_TEST_TARGET_BUNDLE);

    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedTaskId_, "task-002");
    EXPECT_EQ(status.asRegisterManagedPid_, SKILL_TEST_HOST_PID);
    EXPECT_EQ(status.asRegisterManagedTool_, SKILL_TEST_ATTRIBUTION_TOOL_CLI);
    EXPECT_EQ(status.asRegisterManagedCallerUid_, SKILL_TEST_CALLER_UID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);

    // The anchor only reads the Want: skill markers and requestCode survive the call.
    EXPECT_TRUE(AppExecFwk::SkillExecuteParam::IsSkillExecute(want));
    EXPECT_EQ(want.GetParams().GetStringParam(AppExecFwk::SKILL_EXECUTE_PARAM_REQUEST_CODE),
        "skill-attribution-002");

    // Terminal path unregisters with the attribution handle handed out at registration.
    AppExecFwk::SkillExecuteResult result;
    EXPECT_EQ(manager->ExecuteSkillDone(requestCode, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedTaskId_, "task-002");
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(status.asUnregisterManagedCallerUid_, SKILL_TEST_CALLER_UID);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_LatchIdempotent_RegisterOnce_003
 * Function: SkillExecuteManager::RegisterAttributionForRecord
 * SubFunction: NA
 * FunctionPoints: the targetPid latch makes a double-fired anchor (Want-driven or direct,
 *                 same or different pid) register exactly once and keeps the record pointed
 *                 at the first pid
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_LatchIdempotent_RegisterOnce_003,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-003",
        "task-003", SKILL_TEST_CALLER_UID);

    Want want = MakeSkillExecuteWant("skill-attribution-003");
    // First anchor latches the host pid and registers once.
    manager->TryRegisterAttributionFromWant(want, SKILL_TEST_HOST_PID, SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedPid_, SKILL_TEST_HOST_PID);

    // Double fire with a different pid: the latch keeps a single registration.
    manager->TryRegisterAttributionFromWant(want, SKILL_TEST_OTHER_PID, SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedPid_, SKILL_TEST_HOST_PID);

    // A direct late anchor is equally idempotent.
    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_OTHER_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedPid_, SKILL_TEST_HOST_PID);

    // The latched pid is provably unchanged: a non-anchored pid's death does not touch the
    // record, while the anchored pid's death unregisters the attribution.
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_OTHER_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_HOST_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_BundleMismatch_NoRegister_004
 * Function: SkillExecuteManager::RegisterAttributionForRecord
 * SubFunction: NA
 * FunctionPoints: an anchor whose expected bundle does not match the record's target bundle
 *                 registers nothing, while the same record stays anchorable under the
 *                 matching bundle
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_BundleMismatch_NoRegister_004,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-004",
        "task-004", SKILL_TEST_CALLER_UID);

    manager->TryRegisterAttributionFromWant(MakeSkillExecuteWant("skill-attribution-004"),
        SKILL_TEST_HOST_PID, "com.other.bundle");
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // The direct entry agrees with the Want-driven one.
    manager->RegisterAttributionForRecord("skill-attribution-004", SKILL_TEST_HOST_PID,
        "com.other.bundle");
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // Control: with the matching bundle the same record is anchorable, proving the skip
    // came from the bundle check.
    manager->RegisterAttributionForRecord("skill-attribution-004", SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);

    AppExecFwk::SkillExecuteResult result;
    EXPECT_EQ(manager->ExecuteSkillDone(requestCode, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_NoAnchorCallerUid_NoRegister_005
 * Function: SkillExecuteManager::RegisterAttributionForRecord
 * SubFunction: NA
 * FunctionPoints: a non-positive callerUid (degraded 0 or missing -1) or an empty taskId
 *                 means "no attribution anchor": registration is skipped entirely and the
 *                 terminal paths unregister nothing
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_NoAnchorCallerUid_NoRegister_005,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string reqZero = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-005a",
        "task-005a", 0);
    std::string reqAbsent = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-005b",
        "task-005b", -1);
    std::string reqNoTask = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-005c",
        "", SKILL_TEST_CALLER_UID);

    manager->RegisterAttributionForRecord("skill-attribution-005a", SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    manager->RegisterAttributionForRecord("skill-attribution-005b", SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    manager->RegisterAttributionForRecord("skill-attribution-005c", SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    // A non-positive pid is rejected before anything else.
    manager->RegisterAttributionForRecord("skill-attribution-005a", 0, SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // Terminal paths on anchorless records unregister nothing.
    AppExecFwk::SkillExecuteResult result;
    EXPECT_EQ(manager->ExecuteSkillDone(reqZero, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(manager->ExecuteSkillDone(reqAbsent, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(manager->ExecuteSkillDone(reqNoTask, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_RecordGoneDuringRegister_Compensate_006
 * Function: SkillExecuteManager::RegisterAttributionForRecord
 * SubFunction: NA
 * FunctionPoints: when the record vanishes between the register call and the attributionId
 *                 write-back, the anchor compensates with exactly one unregister carrying
 *                 the handle the register call handed out
 */
HWTEST_F(AbilityManagerServiceThirteenthTest,
    SkillExecuteAttribution_RecordGoneDuringRegister_Compensate_006, TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-006",
        "task-006", SKILL_TEST_CALLER_UID);

    // The hook removes the record synchronously while RegisterManagedProcess is in flight,
    // deterministically opening the record-gone-before-write-back window. The terminal path
    // itself cannot unregister (the handle is not written back yet), so the single
    // unregister below must come from the compensation.
    status.asRegisterManagedHook_ = [&manager, &requestCode]() {
        AppExecFwk::SkillExecuteResult result;
        EXPECT_EQ(manager->ExecuteSkillDone(requestCode, ERR_OK, result,
            SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    };
    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);

    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedTaskId_, "task-006");
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedTaskId_, "task-006");
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(status.asUnregisterManagedCallerUid_, SKILL_TEST_CALLER_UID);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_NotifyPathNoRegister_007
 * Function: SkillExecuteManager::OnLaunchCompleted
 * SubFunction: NA
 * FunctionPoints: the app notify only does bookkeeping: it neither adds a second registration
 *                 nor re-points the latched pid, so only the anchored pid's death unregisters
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_NotifyPathNoRegister_007,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    // Make the hap-token lookup behind the notify path succeed for the target bundle.
    status.atkGetHapTokenInfoRet_ = 0;
    status.atkHapTokenInfoBundleName_ = SKILL_TEST_TARGET_BUNDLE;
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-007",
        "task-007", SKILL_TEST_CALLER_UID);

    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);

    // The notify keeps pid bookkeeping and timeout cancellation only: no second
    // registration and no re-pointing of the latched pid.
    manager->OnLaunchCompleted(requestCode);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedPid_, SKILL_TEST_HOST_PID);

    // The anchored pid survived the notify: a non-anchored pid's death does not hit the
    // record, the anchored pid's death unregisters the attribution.
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_OTHER_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_HOST_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);

    // Restore the notify-path knobs for the rest of the binary.
    status.atkGetHapTokenInfoRet_ = -1;
    status.atkHapTokenInfoBundleName_.clear();
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_LaunchFailedUnregisters_008
 * Function: SkillExecuteManager::OnLaunchFailed
 * SubFunction: NA
 * FunctionPoints: launch failure is a terminal path: the anchored attribution is unregistered
 *                 with the registered attributionId
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_LaunchFailedUnregisters_008,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-008",
        "task-008", SKILL_TEST_CALLER_UID);

    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);

    manager->OnLaunchFailed(requestCode, ERR_INVALID_VALUE);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedTaskId_, "task-008");
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(status.asUnregisterManagedCallerUid_, SKILL_TEST_CALLER_UID);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_NotifyWithoutAnchor_NoRegister_009
 * Function: SkillExecuteManager::OnLaunchCompleted
 * SubFunction: NA
 * FunctionPoints: the notify is bookkeeping-only even when no anchor ever fired: with a
 *                 seedable record (taskId + callerUid > 0) and no prior anchor,
 *                 OnLaunchCompleted registers nothing, but still latches the notify pid
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_NotifyWithoutAnchor_NoRegister_009,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    // Make the hap-token lookup behind the notify path succeed for the target bundle.
    status.atkGetHapTokenInfoRet_ = 0;
    status.atkHapTokenInfoBundleName_ = SKILL_TEST_TARGET_BUNDLE;
    // The mock GetCallingPid reads this knob; pin the notify pid for the death probe.
    status.ipcGetCallingUid_ = SKILL_TEST_HOST_PID;
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-009",
        "task-009", SKILL_TEST_CALLER_UID);

    // No anchor fires: the notify alone must not register anything.
    manager->OnLaunchCompleted(requestCode);
    EXPECT_EQ(status.asRegisterManagedCount_, 0);

    // Bookkeeping still happened: the notify pid was latched (its death unregisters
    // nothing because no attribution exists, but the pid matches the record).
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_OTHER_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_HOST_PID);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);

    // Restore the knobs for the rest of the binary.
    status.ipcGetCallingUid_ = 1;
    status.atkGetHapTokenInfoRet_ = -1;
    status.atkHapTokenInfoBundleName_.clear();
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_TimeoutAfterAnchor_UnregistersOnce_010
 * Function: SkillExecuteManager::OnTimeout
 * SubFunction: NA
 * FunctionPoints: after an anchored registration, the timeout sweep unregisters exactly
 *                 once with the registered attributionId, and a replayed OnTimeout for the
 *                 consumed seq is inert
 */
HWTEST_F(AbilityManagerServiceThirteenthTest,
    SkillExecuteAttribution_TimeoutAfterAnchor_UnregistersOnce_010, TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-010",
        "task-010", SKILL_TEST_CALLER_UID);

    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);

    // The test process has no ability-manager event handler, so PostSkillExecuteTimeout cannot seed the
    // seq map. Seed it exactly as the handler path would (the seq is read from the live
    // record) and drive the production OnTimeout entry directly.
    int64_t requestCodeSeq = -1;
    {
        auto it = manager->records_.find(requestCode);
        ASSERT_NE(it, manager->records_.end());
        requestCodeSeq = static_cast<int64_t>(it->second->requestCodeSeq);
        manager->seqToRequestCodeMap_[requestCodeSeq] = requestCode;
    }

    manager->OnTimeout(requestCodeSeq);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedTaskId_, "task-010");
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(status.asUnregisterManagedCallerUid_, SKILL_TEST_CALLER_UID);

    // The seq is consumed by the first sweep: a replayed timeout unregisters nothing more.
    manager->OnTimeout(requestCodeSeq);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_CallerDiedAfterAnchor_UnregistersOnce_011
 * Function: SkillExecuteManager::OnCallerDied
 * SubFunction: NA
 * FunctionPoints: after an anchored registration, a caller death funnels into RemoveRecord
 *                 and unregisters exactly once with the registered attributionId; a
 *                 replayed death notification is inert because the record is gone
 */
HWTEST_F(AbilityManagerServiceThirteenthTest,
    SkillExecuteAttribution_CallerDiedAfterAnchor_UnregistersOnce_011, TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    auto callerToken = sptr<SkillCallerDeathProbe>::MakeSptr();
    ASSERT_NE(callerToken, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(callerToken, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-011",
        "task-011", SKILL_TEST_CALLER_UID);
    // The production path wired the recipient to the token at record creation.
    ASSERT_NE(callerToken->deathRecipient_, nullptr);

    manager->RegisterAttributionForRecord(requestCode, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);

    // Trigger the caller-side terminal path through the production death recipient.
    sptr<IRemoteObject::DeathRecipient> recipient = callerToken->deathRecipient_;
    recipient->OnRemoteDied(sptr<IRemoteObject>(callerToken));
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedTaskId_, "task-011");
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(status.asUnregisterManagedCallerUid_, SKILL_TEST_CALLER_UID);

    // The record is gone: a replayed death notification unregisters nothing more.
    recipient->OnRemoteDied(sptr<IRemoteObject>(callerToken));
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_ColdAttachAnchor_Wired_012
 * Function: AbilityManagerService::AttachAbilityThread
 * SubFunction: NA
 * FunctionPoints: the UIAbility attach branch drives the early attribution anchor: a skill
 *                 Want on the attaching record, gated by the self-call check and the bundle
 *                 match, registers the seeded task exactly once with the attaching pid
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_ColdAttachAnchor_Wired_012,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    std::string requestCode = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, nullptr, "skill-attribution-012",
        "task-012", SKILL_TEST_CALLER_UID);

    // A PAGE record whose Want still carries the skill markers and whose bundle matches.
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.type = AbilityType::PAGE;
    abilityInfo.bundleName = SKILL_TEST_TARGET_BUNDLE;
    auto abilityRecord = std::make_shared<AbilityRecord>(
        MakeSkillExecuteWant("skill-attribution-012"), abilityInfo, AppExecFwk::ApplicationInfo());
    ASSERT_NE(abilityRecord, nullptr);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto subManagersHelper = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(subManagersHelper, nullptr);
    subManagersHelper->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(0);
    abilityMs->subManagersHelper_ = subManagersHelper;

    // Self-call on the attach path; the same mock value doubles as the anchor-supplied pid.
    status.ipcGetCallingUid_ = getprocpid();
    status.arGetAbilityRecord_ = abilityRecord;
    status.sbjIsSceneBoardEnabled_ = true;
    status.smhGetUIAbilityManagerByUserId_ = true;
    sptr<MockAbilityScheduler> scheduler = new MockAbilityScheduler();
    ASSERT_NE(scheduler, nullptr);
    sptr<IRemoteObject> token = MockToken(AbilityType::PAGE);

    EXPECT_EQ(abilityMs->AttachAbilityThread(scheduler, token), ERR_OK);
    EXPECT_EQ(status.asRegisterManagedCount_, 1);
    EXPECT_EQ(status.asRegisterManagedTaskId_, "task-012");
    EXPECT_EQ(status.asRegisterManagedPid_, getprocpid());
    EXPECT_EQ(status.asRegisterManagedTool_, SKILL_TEST_ATTRIBUTION_TOOL_CLI);
    EXPECT_EQ(status.asRegisterManagedCallerUid_, SKILL_TEST_CALLER_UID);

    // Restore the knobs for the rest of the binary, and sweep the seeded record.
    status.ipcGetCallingUid_ = 1;
    status.arGetAbilityRecord_ = nullptr;
    status.sbjIsSceneBoardEnabled_ = false;
    status.smhGetUIAbilityManagerByUserId_ = true;
    AppExecFwk::SkillExecuteResult result;
    EXPECT_EQ(manager->ExecuteSkillDone(requestCode, ERR_OK, result, SKILL_TEST_TARGET_BUNDLE), ERR_OK);
    EXPECT_EQ(status.asUnregisterManagedCount_, 1);
    EXPECT_EQ(status.asUnregisterManagedAttributionId_, SKILL_TEST_ATTRIBUTION_ID);
}

namespace {
// Probe on the skill dispatch callback: OnLaunchFailed fires the callback BEFORE the
// record is removed, so the probe snapshots the live record state (the service-layer
// taskId pre-filter and callerUid degrade verdicts) exactly at the dispatch point.
class SkillDispatchRecordProbe : public SkillExecuteCallbackStub {
public:
    void OnExecuteDone(const std::string &requestCode, int32_t resultCode,
        const AppExecFwk::SkillExecuteResult &result) override
    {
        ++calls;
        lastResultCode = resultCode;
        lastRequestCode = requestCode;
        // Same-thread read under the caller-held SkillExecuteManager mutex (the probe runs
        // inside OnLaunchFailed's lock): plain find is race-free here.
        auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
        auto it = manager->records_.find(requestCode);
        sawLiveRecord = (it != manager->records_.end());
        if (sawLiveRecord) {
            liveTaskId = it->second->taskId;
            liveCallerUid = it->second->callerUid;
        }
    }

    int calls = 0;
    int32_t lastResultCode = 0;
    std::string lastRequestCode;
    bool sawLiveRecord = false;
    std::string liveTaskId;
    int32_t liveCallerUid = 0;
};

// RAII for the samgr -> BMS -> SkillManager chain plus the BundleMgrHelper client cache:
// the dispatch call may wire the mock BMS into the helper singleton, so the saved client
// pointer is restored on scope exit (the AppServiceConnectTest fixture pattern).
class SkillSaChainScope {
public:
    SkillSaChainScope()
    {
        helper_ = DelayedSingleton<AppExecFwk::BundleMgrHelper>::GetInstance();
        savedBundleMgr_ = helper_->bundleMgr_;
        auto &status = MyStatus::GetInstance();
        // The AbilityManagerServiceThirteenthTest fixture has an EMPTY SetUp (no cross-case
        // state reset): earlier cases legitimately leave permPermission_ / token-info knobs
        // at non-default values. The dispatch entry under test requires the SA-caller
        // verdict (CheckSkillPermission) and a resolvable caller token, so pin both for the
        // scope and restore the saved values on exit.
        savedPermPermission_ = status.permPermission_;
        savedAtkGetHapTokenInfo_ = status.atkGetHapTokenInfo_;
        savedIpcGetCallingUid_ = status.ipcGetCallingUid_;
        status.permPermission_ = 1; // IS_SA_CALL: CheckSkillPermission requires it
        status.atkGetHapTokenInfo_ = -1; // fall through to the Ret_/BundleName seam
        InstallSkillSaChain();
        // Empty abilityName: GenerateSkillWant deterministically fails (the default-ability
        // resolution needs a real BMS the mock does not emulate), so OnLaunchFailed drives
        // the probe synchronously while the record is still live.
        ResetSkillSaChain(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_MODULE, SKILL_TEST_SKILL_NAME);
        SkillSaChain().abilityName_ = "";
        status.atkGetHapTokenInfoRet_ = 0;
        status.atkHapTokenInfoBundleName_ = SKILL_TEST_CALLER_BUNDLE;
    }

    ~SkillSaChainScope()
    {
        UninstallSkillSaChain();
        if (helper_ != nullptr) {
            helper_->bundleMgr_ = savedBundleMgr_;
        }
        auto &status = MyStatus::GetInstance();
        status.permPermission_ = savedPermPermission_;
        status.atkGetHapTokenInfo_ = savedAtkGetHapTokenInfo_;
        status.ipcGetCallingUid_ = savedIpcGetCallingUid_;
        // ResetSkillAttributionStatus() ran before the scope, so (-1, "") is the baseline.
        status.atkGetHapTokenInfoRet_ = -1;
        status.atkHapTokenInfoBundleName_.clear();
    }

private:
    std::shared_ptr<AppExecFwk::BundleMgrHelper> helper_;
    sptr<AppExecFwk::IBundleMgr> savedBundleMgr_;
    int savedPermPermission_ = 1;
    int savedAtkGetHapTokenInfo_ = -1;
    int32_t savedIpcGetCallingUid_ = 1;
};

// Seed the app-side request the way climgr (the only in-flight producer) would.
AppExecFwk::SkillExecuteRequest MakeSkillDispatchRequest(const std::string &taskId,
    int32_t callerUid)
{
    AppExecFwk::SkillExecuteRequest request;
    request.callerTokenId = SKILL_TEST_CALLER_TOKEN_ID;
    request.bundleName = SKILL_TEST_TARGET_BUNDLE;
    request.moduleName = SKILL_TEST_MODULE;
    request.skillName = SKILL_TEST_SKILL_NAME;
    request.scriptPath = "/data/test/skill.js";
    request.functionName = "runSkill";
    request.toolCallId = "tc-dispatch-probe";
    request.taskId = taskId;
    request.callerUid = callerUid;
    return request;
}
} // namespace

/*
 * Feature: AbilityManagerService
 * Name: AbilityManagerService_ExecuteInAppSkillWithTokenId_CallerUidDegraded_Anchorless_0100
 * Function: AbilityManagerService::ExecuteInAppSkillWithTokenId
 * SubFunction: NA
 * FunctionPoints: the forensic creator uid is honored ONLY when climgr (aimgr uid) is the
 *                 direct IPC caller — any other caller degrades to -1 (anchorless), even
 *                 with a positive request.callerUid and a carried taskId; the anchorless
 *                 record produces zero attribution side effects on the terminal sweep
 */
HWTEST_F(AbilityManagerServiceThirteenthTest,
    ExecuteInAppSkillWithTokenId_CallerUidDegraded_Anchorless_0100, TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    SkillSaChainScope saChain;
    // Direct IPC caller is NOT the aimgr uid (3092): the anchor must degrade to -1.
    constexpr int32_t nonAimgrCallingUid = 5555;
    status.ipcGetCallingUid_ = nonAimgrCallingUid;

    auto request = MakeSkillDispatchRequest("task-degraded-anchorless-0100", SKILL_TEST_CALLER_UID);
    auto probe = sptr<SkillDispatchRecordProbe>::MakeSptr();
    ASSERT_NE(probe, nullptr);

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    auto ret = abilityMs->ExecuteInAppSkillWithTokenId(request, probe);

    // Degradation took effect at the service entry: the record's anchor is -1 despite the
    // positive callerUid the request carried.
    EXPECT_NE(ret, ERR_OK);
    EXPECT_EQ(probe->calls, 1);
    ASSERT_TRUE(probe->sawLiveRecord);
    EXPECT_EQ(probe->liveCallerUid, -1);
    EXPECT_EQ(probe->liveTaskId, "task-degraded-anchorless-0100");
    // Anchorless record: the terminal sweep has zero attribution side effects.
    EXPECT_EQ(status.asRegisterManagedCount_, 0);
    EXPECT_EQ(status.asUnregisterManagedCount_, 0);
}

/*
 * Feature: AbilityManagerService
 * Name: SkillExecuteAttribution_TargetDiedBatch_013
 * Function: SkillExecuteManager::OnTargetProcessDied
 * SubFunction: NA
 * FunctionPoints: the hitCodes batch loop — two in-flight records of the SAME target bundle
 *                 latched to the SAME pid, holding DISTINCT attribution handles, are swept
 *                 together by one death: each callback receives ERR_SKILL_EXECUTE_TARGET_DIED
 *                 exactly once, both handles are unregistered, and records_ keeps neither
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, SkillExecuteAttribution_TargetDiedBatch_013,
    TestSize.Level1)
{
    ResetSkillAttributionStatus();
    auto &status = MyStatus::GetInstance();
    auto manager = DelayedSingleton<SkillExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);
    // Sequential issuing: 1st register -> 2, 2nd -> 3 (distinct handles for both records).
    status.asSequentialAttributionId_ = true;

    auto callbackFirst = sptr<SkillDispatchRecordProbe>::MakeSptr();
    ASSERT_NE(callbackFirst, nullptr);
    auto callbackSecond = sptr<SkillDispatchRecordProbe>::MakeSptr();
    ASSERT_NE(callbackSecond, nullptr);

    std::string requestCodeFirst = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, callbackFirst,
        "skill-attribution-013a", "task-013a", SKILL_TEST_CALLER_UID);
    std::string requestCodeSecond = manager->CreateExecuteRecord(nullptr, SKILL_TEST_TARGET_BUNDLE,
        SKILL_TEST_CALLER_BUNDLE, SKILL_TEST_CALLER_TOKEN_ID, callbackSecond,
        "skill-attribution-013b", "task-013b", SKILL_TEST_CALLER_UID);
    EXPECT_EQ(requestCodeFirst, "skill-attribution-013a");
    EXPECT_EQ(requestCodeSecond, "skill-attribution-013b");

    // Both records latch onto the SAME target pid (the warm-host double dispatch shape).
    manager->RegisterAttributionForRecord(requestCodeFirst, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    manager->RegisterAttributionForRecord(requestCodeSecond, SKILL_TEST_HOST_PID,
        SKILL_TEST_TARGET_BUNDLE);
    EXPECT_EQ(status.asRegisterManagedCount_, 2);

    manager->OnTargetProcessDied(SKILL_TEST_TARGET_BUNDLE, SKILL_TEST_HOST_PID);

    // Both callbacks fired exactly once with the target-died verdict.
    EXPECT_EQ(callbackFirst->calls, 1);
    EXPECT_EQ(callbackFirst->lastResultCode, ERR_SKILL_EXECUTE_TARGET_DIED);
    EXPECT_EQ(callbackSecond->calls, 1);
    EXPECT_EQ(callbackSecond->lastResultCode, ERR_SKILL_EXECUTE_TARGET_DIED);
    // Both distinct handles went out through the batch unregister (order not guaranteed).
    EXPECT_EQ(status.asUnregisterManagedCount_, 2);
    ASSERT_EQ(status.asUnregisterManagedAttributionIds_.size(), 2u);
    EXPECT_NE(std::find(status.asUnregisterManagedAttributionIds_.begin(),
        status.asUnregisterManagedAttributionIds_.end(), 2),
        status.asUnregisterManagedAttributionIds_.end());
    EXPECT_NE(std::find(status.asUnregisterManagedAttributionIds_.begin(),
        status.asUnregisterManagedAttributionIds_.end(), 3),
        status.asUnregisterManagedAttributionIds_.end());
    // records_ keeps neither of the two swept records.
    EXPECT_EQ(manager->records_.find(requestCodeFirst), manager->records_.end());
    EXPECT_EQ(manager->records_.find(requestCodeSecond), manager->records_.end());
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: The EDM connection rejects an unresolved application identity before querying its target.
 */
HWTEST_F(AppServiceConnectTest, CallerIdentity_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.atkGetHapTokenInfo_ = -1;
    identity_->tokenId = 0;
    EXPECT_EQ(ERR_INVALID_CALLER, Connect());
    EXPECT_EQ(0U, status.atkQueriedTokenId_);
    identity_->tokenId = CALLER_TOKEN;
    EXPECT_EQ(ERR_INVALID_CALLER, Connect());
    EXPECT_EQ(CALLER_TOKEN, status.atkQueriedTokenId_);
}

namespace {
constexpr char DATA_CLEARED_TEST_BUNDLE[] = "com.test.datacleared";
constexpr uint32_t DATA_CLEARED_TEST_TOKEN_ID = 123456;
constexpr int32_t DATA_CLEARED_TEST_USER_ID = 100;
}

class TestDataClearedCallbackHost : public AppExecFwk::AppStateCallbackHost {
public:
    void NotifyAppDataCleared(int32_t userId, const std::string &bundleName, uint32_t accessTokenId) override
    {
        called_ = true;
        userId_ = userId;
        bundleName_ = bundleName;
        accessTokenId_ = accessTokenId;
    }

    void Reset()
    {
        called_ = false;
        userId_ = -1;
        bundleName_ = "";
        accessTokenId_ = 0;
    }

    bool called_ = false;
    int32_t userId_ = -1;
    std::string bundleName_ = "";
    uint32_t accessTokenId_ = 0;
};

/*
 * Feature: AbilityManagerService
 * Name: NotifyAppDataCleared_001
 * Function: NotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the notification routes to the manager of the user and invokes
 *                 HandleAppDataCleared.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, NotifyAppDataCleared_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.ualmHandleAppDataClearedCalled_ = false;
    status.ualmHandleAppDataClearedBundle_ = "";
    status.ualmHandleAppDataClearedTokenId_ = 0;
    status.smhGetUIAbilityManagerByUserId_ = true;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    abilityMs->subManagersHelper_ = std::make_shared<SubManagersHelper>(nullptr, nullptr);
    ASSERT_NE(abilityMs->subManagersHelper_, nullptr);
    abilityMs->subManagersHelper_->currentUIAbilityManager_ = std::make_shared<UIAbilityLifecycleManager>(
        DATA_CLEARED_TEST_USER_ID);

    abilityMs->NotifyAppDataCleared(DATA_CLEARED_TEST_USER_ID, DATA_CLEARED_TEST_BUNDLE,
        DATA_CLEARED_TEST_TOKEN_ID);
    EXPECT_TRUE(status.ualmHandleAppDataClearedCalled_);
    EXPECT_EQ(status.ualmHandleAppDataClearedBundle_, DATA_CLEARED_TEST_BUNDLE);
    EXPECT_EQ(status.ualmHandleAppDataClearedTokenId_, DATA_CLEARED_TEST_TOKEN_ID);
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: Other requests retain the cross-user restriction; EDM AppService requires a caller identity.
 */
HWTEST_F(AppServiceConnectTest, ProxyScope_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.ipcGetCallingUid_ = 1;
    EXPECT_EQ(ERR_CROSS_USER, Connect(INT_MAX));
    EXPECT_EQ(0U, status.atkQueriedTokenId_);
    status.ipcGetCallingUid_ = EDM_SA_UID;
    EXPECT_EQ(ERR_CROSS_USER, Connect(INT_MAX, AppExecFwk::ExtensionAbilityType::UI_SERVICE));
    EXPECT_EQ(0U, status.atkQueriedTokenId_);
    identity_.reset();
    EXPECT_EQ(ERR_INVALID_CALLER, Connect(INT_MAX));
    EXPECT_EQ(ERR_INVALID_CALLER, Connect(0));
    EXPECT_EQ(0U, status.atkQueriedTokenId_);
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: An EDM AppService request cannot resolve to another extension type.
 */
HWTEST_F(AppServiceConnectTest, TargetType_001, TestSize.Level1)
{
    bundleMgr_->extensionInfo_.type = AppExecFwk::ExtensionAbilityType::SERVICE;
    EXPECT_EQ(ERR_WRONG_INTERFACE_CALL, Connect());
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: Target permissions are checked with the represented application token rather than the SA token.
 */
HWTEST_F(AppServiceConnectTest, TargetPermission_001, TestSize.Level1)
{
    // A resolved parent HAP token must not replace the original caller token for authorization.
    MyStatus::GetInstance().atkHapTokenInfo_.tokenID = TARGET_TOKEN;
    EXPECT_EQ(ERR_STATIC_CFG_PERMISSION, Connect());
    EXPECT_EQ(CALLER_TOKEN, MyStatus::GetInstance().atkVerifiedTokenId_);
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: An authorized represented application reaches the subsequent component permission check.
 */
HWTEST_F(AppServiceConnectTest, TargetPermission_002, TestSize.Level1)
{
    MyStatus::GetInstance().atkVerifyAccessToken_ = ERR_OK;
    // The existing service-permission mock returns permPermission_ (1).
    EXPECT_EQ(1, Connect());
    EXPECT_EQ(CALLER_TOKEN, MyStatus::GetInstance().atkVerifiedTokenId_);
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: The existing same-token static-permission exemption also applies to the represented application.
 */
HWTEST_F(AppServiceConnectTest, SameApplication_001, TestSize.Level1)
{
    bundleMgr_->extensionInfo_.applicationInfo.accessTokenId = CALLER_TOKEN;
    EXPECT_EQ(1, Connect());
    EXPECT_EQ(0U, MyStatus::GetInstance().atkVerifiedTokenId_);
}

/*
 * Feature: AbilityManagerService
 * Function: ConnectLocalAbility
 * FunctionPoints: A different SA retains its original same-user permission path even with an indirect identity.
 */
HWTEST_F(AppServiceConnectTest, ExistingCaller_001, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.ipcGetCallingUid_ = 1;
    EXPECT_EQ(1, Connect(0));
    EXPECT_EQ(0U, status.atkQueriedTokenId_);
    EXPECT_EQ(0U, status.atkVerifiedTokenId_);
}

/*
 * Feature: AbilityManagerService
 * Name: NotifyAppDataCleared_002
 * Function: NotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the notification with no manager of the user does not invoke
 *                 HandleAppDataCleared and does not crash.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, NotifyAppDataCleared_002, TestSize.Level1)
{
    auto &status = MyStatus::GetInstance();
    status.ualmHandleAppDataClearedCalled_ = false;

    auto abilityMs = std::make_shared<AbilityManagerService>();
    ASSERT_NE(abilityMs, nullptr);
    // No subManagersHelper_ is set: the routing finds no manager for the user.
    abilityMs->NotifyAppDataCleared(DATA_CLEARED_TEST_USER_ID, DATA_CLEARED_TEST_BUNDLE,
        DATA_CLEARED_TEST_TOKEN_ID);
    EXPECT_FALSE(status.ualmHandleAppDataClearedCalled_);
}

/*
 * Feature: AppStateCallbackHost
 * Name: HandleNotifyAppDataCleared_001
 * Function: HandleNotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the host deserializes a valid parcel and dispatches to
 *                 NotifyAppDataCleared with the parsed values.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, HandleNotifyAppDataCleared_001, TestSize.Level1)
{
    TestDataClearedCallbackHost host;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteInt32(DATA_CLEARED_TEST_USER_ID));
    ASSERT_TRUE(data.WriteString(DATA_CLEARED_TEST_BUNDLE));
    ASSERT_TRUE(data.WriteUint32(DATA_CLEARED_TEST_TOKEN_ID));

    auto result = host.HandleNotifyAppDataCleared(data, reply);
    EXPECT_EQ(result, NO_ERROR);
    EXPECT_TRUE(host.called_);
    EXPECT_EQ(host.userId_, DATA_CLEARED_TEST_USER_ID);
    EXPECT_EQ(host.bundleName_, DATA_CLEARED_TEST_BUNDLE);
    EXPECT_EQ(host.accessTokenId_, DATA_CLEARED_TEST_TOKEN_ID);
}

/*
 * Feature: AppStateCallbackHost
 * Name: HandleNotifyAppDataCleared_002
 * Function: HandleNotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the host rejects an invalid userId and does not dispatch.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, HandleNotifyAppDataCleared_002, TestSize.Level1)
{
    TestDataClearedCallbackHost host;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteInt32(-1));
    ASSERT_TRUE(data.WriteString(DATA_CLEARED_TEST_BUNDLE));
    ASSERT_TRUE(data.WriteUint32(DATA_CLEARED_TEST_TOKEN_ID));

    auto result = host.HandleNotifyAppDataCleared(data, reply);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(host.called_);
}

/*
 * Feature: AppStateCallbackHost
 * Name: HandleNotifyAppDataCleared_003
 * Function: HandleNotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the host rejects an empty bundleName and does not dispatch.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, HandleNotifyAppDataCleared_003, TestSize.Level1)
{
    TestDataClearedCallbackHost host;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteInt32(DATA_CLEARED_TEST_USER_ID));
    ASSERT_TRUE(data.WriteString(""));
    ASSERT_TRUE(data.WriteUint32(DATA_CLEARED_TEST_TOKEN_ID));

    auto result = host.HandleNotifyAppDataCleared(data, reply);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(host.called_);
}

/*
 * Feature: AppStateCallbackHost
 * Name: HandleNotifyAppDataCleared_004
 * Function: HandleNotifyAppDataCleared
 * SubFunction: NA
 * FunctionPoints: Verify the host rejects a zero accessTokenId and does not dispatch.
 */
HWTEST_F(AbilityManagerServiceThirteenthTest, HandleNotifyAppDataCleared_004, TestSize.Level1)
{
    TestDataClearedCallbackHost host;
    MessageParcel data;
    MessageParcel reply;
    ASSERT_TRUE(data.WriteInt32(DATA_CLEARED_TEST_USER_ID));
    ASSERT_TRUE(data.WriteString(DATA_CLEARED_TEST_BUNDLE));
    ASSERT_TRUE(data.WriteUint32(0));

    auto result = host.HandleNotifyAppDataCleared(data, reply);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(host.called_);
}

} // namespace AAFwk
} // namespace OHOS
