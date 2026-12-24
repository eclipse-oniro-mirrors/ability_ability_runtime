/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
#include "app_mgr_util.h"
#include "server_constant.h"
#include "want_utils.h"
#include "hilog_tag_wrapper.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
constexpr uint32_t InitTargetType = 100;
class WantUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void WantUtilsTest::SetUpTestCase() {}

void WantUtilsTest::TearDownTestCase() {}

void WantUtilsTest::SetUp() {}

void WantUtilsTest::TearDown() {}

/*
 * Feature: WantUtilsTest
 * Function: ConvertToExplicitWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ConvertToExplicitWant
 */
HWTEST_F(WantUtilsTest, ConvertToExplicitWant_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_001 start");
    Want want;
    want.SetUri("a_short_atomic_service_uri");
    auto client = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance();
    EXPECT_NE(client, nullptr);
    AppDomainVerify::AppDomainVerifyMgrClient::convertResultCode_ = 0;
    AppDomainVerify::AppDomainVerifyMgrClient::
        convertTargetInfo_.targetWant.SetElementName("short_bundle", "short_ability");
    AppDomainVerify::AppDomainVerifyMgrClient::convertTargetInfo_.targetType = AppDomainVerify::TargetType::APP;
    uint32_t targetType = InitTargetType;
    auto errCode = WantUtils::ConvertToExplicitWant(want, targetType);
    auto bundle = want.GetElement().GetBundleName();
    auto ability = want.GetElement().GetAbilityName();
    EXPECT_EQ(errCode, 0);
    EXPECT_EQ(bundle, "short_bundle");
    EXPECT_EQ(ability, "short_ability");
    EXPECT_EQ(targetType, AppDomainVerify::TargetType::APP);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: ConvertToExplicitWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ConvertToExplicitWant
 */
HWTEST_F(WantUtilsTest, ConvertToExplicitWant_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_002 start");
    Want want;
    want.SetUri("a_short_atomic_service_uri");
    auto client = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance();
    EXPECT_NE(client, nullptr);
    uint32_t targetType = InitTargetType;
    AppDomainVerify::AppDomainVerifyMgrClient::convertResultCode_ = -1;
    auto errCode = WantUtils::ConvertToExplicitWant(want, targetType);
    EXPECT_EQ(errCode, -1);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: ConvertToExplicitWant
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService ConvertToExplicitWant
 */
HWTEST_F(WantUtilsTest, ConvertToExplicitWant_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_003 start");
    Want want;
    want.SetUri("a_short_atomic_service_uri");
    auto client = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance();
    EXPECT_NE(client, nullptr);
    uint32_t targetType = InitTargetType;
    AppDomainVerify::AppDomainVerifyMgrClient::convertResultCode_ = ERR_TIMED_OUT;
    auto errCode = WantUtils::ConvertToExplicitWant(want, targetType);
    EXPECT_EQ(errCode, ERR_TIMED_OUT);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest ConvertToExplicitWant_003 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsShortUrl
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsShortUrl
 */
HWTEST_F(WantUtilsTest, IsShortUrl_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsShortUrl_001 start");
    Want want;
    want.SetUri("not_a_short_atomic_service_uri");
    auto client = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance();
    EXPECT_NE(client, nullptr);
    AppDomainVerify::AppDomainVerifyMgrClient::isShortUrlFlag_ = false;
    auto result = WantUtils::IsShortUrl(want);
    EXPECT_EQ(result, false);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsShortUrl_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsShortUrl
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsShortUrl
 */
HWTEST_F(WantUtilsTest, IsShortUrl_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsShortUrl_002 start");
    Want want;
    want.SetUri("a_short_atomic_service_uri");
    auto client = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance();
    EXPECT_NE(client, nullptr);
    AppDomainVerify::AppDomainVerifyMgrClient::isShortUrlFlag_ = true;
    auto result = WantUtils::IsShortUrl(want);
    EXPECT_EQ(result, true);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsShortUrl_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: GetCallerBundleName
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService GetCallerBundleName
 */
HWTEST_F(WantUtilsTest, GetCallerBundleName_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest GetCallerBundleName_001 start");
    std::string callerBundleName;
    auto errCode = WantUtils::GetCallerBundleName(callerBundleName);
    EXPECT_NE(errCode, 0);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest GetCallerBundleName_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsAtomicService
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsAtomicService true
 */
HWTEST_F(WantUtilsTest, IsAtomicService_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsAtomicService_001 start");
    std::string callerBundleName;
    uint32_t targetType = 0;
    auto result = WantUtils::IsAtomicService(targetType);
    EXPECT_EQ(result, true);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsAtomicService_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsAtomicService
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsAtomicService false
 */
HWTEST_F(WantUtilsTest, IsAtomicService_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsAtomicService_002 start");
    std::string callerBundleName;
    uint32_t targetType = 1;
    auto result = WantUtils::IsAtomicService(targetType);
    EXPECT_EQ(result, false);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsAtomicService_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsNormalApp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsNormalApp true
 */
HWTEST_F(WantUtilsTest, IsNormalApp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsNormalApp_001 start");
    std::string callerBundleName;
    uint32_t targetType = 1;
    auto result = WantUtils::IsNormalApp(targetType);
    EXPECT_EQ(result, true);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsNormalApp_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: IsNormalApp
 * SubFunction: NA
 * FunctionPoints: AbilityManagerService IsNormalApp false
 */
HWTEST_F(WantUtilsTest, IsNormalApp_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsNormalApp_002 start");
    std::string callerBundleName;
    uint32_t targetType = 0;
    auto result = WantUtils::IsNormalApp(targetType);
    EXPECT_EQ(result, false);
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest IsNormalApp_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: RemoveInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils RemoveInvalidParam strips all server-side-only params
 */
HWTEST_F(WantUtilsTest, RemoveInvalidParam_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_001 start");
    Want want;
    want.SetParam("ability.params.picker.erms.policy", true);
    want.SetParam("component.startup.newRules", true);
    want.SetParam("ohos.ability.params.request.token", true);
    want.SetParam("ohos.ability.params.request.callback", true);
    want.SetParam("ohos.ability_runtime.reusing_window", true);
    want.SetParam("specifyTokenId", true);
    want.SetParam("ohos.aafwk.param.windowMode", true);
    // Internal auto-startup markers: forged copies die in the all-callers bucket.
    want.SetParam(AbilityRuntime::ServerConstant::HIDDEN_START_AUTOSTARTUP, true);
    want.SetParam(Want::PARAM_APP_AUTO_STARTUP_LAUNCH_REASON, true);
    WantUtils::RemoveInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("ability.params.picker.erms.policy"));
    EXPECT_FALSE(want.HasParameter("component.startup.newRules"));
    EXPECT_FALSE(want.HasParameter("ohos.ability.params.request.token"));
    EXPECT_FALSE(want.HasParameter("ohos.ability.params.request.callback"));
    EXPECT_FALSE(want.HasParameter("ohos.ability_runtime.reusing_window"));
    EXPECT_FALSE(want.HasParameter("specifyTokenId"));
    EXPECT_FALSE(want.HasParameter(AbilityRuntime::ServerConstant::HIDDEN_START_AUTOSTARTUP));
    EXPECT_FALSE(want.HasParameter(Want::PARAM_APP_AUTO_STARTUP_LAUNCH_REASON));
    EXPECT_TRUE(want.HasParameter("ohos.aafwk.param.windowMode"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: RemoveInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils RemoveInvalidParam on empty want does not crash
 */
HWTEST_F(WantUtilsTest, RemoveInvalidParam_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_002 start");
    Want want;
    WantUtils::RemoveInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("specifyTokenId"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: RemoveInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils RemoveInvalidParam strips single target param
 */
HWTEST_F(WantUtilsTest, RemoveInvalidParam_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_003 start");
    Want want;
    want.SetParam("specifyTokenId", true);
    EXPECT_TRUE(want.HasParameter("specifyTokenId"));
    WantUtils::RemoveInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("specifyTokenId"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_003 end");
}

/*
 * Feature: WantUtilsTest
 * Function: RemoveInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils RemoveInvalidParam does not strip third-party-only params
 */
HWTEST_F(WantUtilsTest, RemoveInvalidParam_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_004 start");
    Want want;
    want.SetParam("ancoPendingRequest", true);
    want.SetParam("isCallBySCB", true);
    want.SetParam("isShellCall", true);
    want.SetParam("coldStart", true);
    want.SetParam("ohos.multiwindow.suggestionSource", true);
    want.SetParam("ohos.ability.params.isSkipErmsFromSCB", true);
    WantUtils::RemoveInvalidParam(want);
    EXPECT_TRUE(want.HasParameter("ancoPendingRequest"));
    EXPECT_TRUE(want.HasParameter("isCallBySCB"));
    EXPECT_TRUE(want.HasParameter("isShellCall"));
    EXPECT_TRUE(want.HasParameter("coldStart"));
    EXPECT_TRUE(want.HasParameter("ohos.multiwindow.suggestionSource"));
    EXPECT_TRUE(want.HasParameter("ohos.ability.params.isSkipErmsFromSCB"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_004 end");
}

/*
 * Feature: WantUtilsTest
 * Function: Remove3rdInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils Remove3rdInvalidParam strips all third-party-only params
 */
HWTEST_F(WantUtilsTest, Remove3rdInvalidParam_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_001 start");
    Want want;
    want.SetParam("ancoPendingRequest", true);
    want.SetParam("com.ohos.param.sessionId", true);
    want.SetParam("dialogSessionId", true);
    want.SetParam("freeInstallFromRemote", true);
    want.SetParam("isCallBySCB", true);
    want.SetParam("isSelector", true);
    want.SetParam("isShellCall", true);
    want.SetParam("ohos.aafwk.param.callerToken", true);
    want.SetParam("ohos.abilityRuntime.pageConfig", true);
    want.SetParam("ohos.multiwindow.suggestionSource", true);
    want.SetParam("ohos.multiwindow.appLabel", true);
    want.SetParam("ohos.multiwindow.sourceBundleName", true);
    want.SetParam("ohos.multiwindow.sourceAbilityName", true);
    want.SetParam("coldStart", true);
    want.SetParam("com.ohos.param.isAppRunning", true);
    want.SetParam("ohos.ability.params.isSkipErmsFromSCB", true);
    want.SetParam("ohos.agentruntime.params.AgentExtensionHostProxy", true);
    want.SetParam("ohos.agentruntime.params.AgentId", true);
    want.SetParam("ohos.dlp.params.index", true);
    want.SetParam("ohos.dlp.params.securityFlag", true);
    want.SetParam("ohos.freeinstall.params.callingAppId", true);
    want.SetParam("ohos.freeinstall.params.callingBundleNames", true);
    want.SetParam("ohos.params.gamePrelaunch", true);
    want.SetParam("ohos.aafwk.param.windowMode", true);
    WantUtils::Remove3rdInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("ancoPendingRequest"));
    EXPECT_FALSE(want.HasParameter("com.ohos.param.sessionId"));
    EXPECT_FALSE(want.HasParameter("dialogSessionId"));
    EXPECT_FALSE(want.HasParameter("freeInstallFromRemote"));
    EXPECT_FALSE(want.HasParameter("isCallBySCB"));
    EXPECT_FALSE(want.HasParameter("isSelector"));
    EXPECT_FALSE(want.HasParameter("isShellCall"));
    EXPECT_FALSE(want.HasParameter("ohos.aafwk.param.callerToken"));
    EXPECT_FALSE(want.HasParameter("ohos.abilityRuntime.pageConfig"));
    EXPECT_FALSE(want.HasParameter("ohos.multiwindow.suggestionSource"));
    EXPECT_FALSE(want.HasParameter("ohos.multiwindow.appLabel"));
    EXPECT_FALSE(want.HasParameter("ohos.multiwindow.sourceBundleName"));
    EXPECT_FALSE(want.HasParameter("ohos.multiwindow.sourceAbilityName"));
    EXPECT_FALSE(want.HasParameter("coldStart"));
    EXPECT_FALSE(want.HasParameter("com.ohos.param.isAppRunning"));
    EXPECT_FALSE(want.HasParameter("ohos.ability.params.isSkipErmsFromSCB"));
    EXPECT_FALSE(want.HasParameter("ohos.agentruntime.params.AgentExtensionHostProxy"));
    EXPECT_FALSE(want.HasParameter("ohos.agentruntime.params.AgentId"));
    EXPECT_FALSE(want.HasParameter("ohos.dlp.params.index"));
    EXPECT_FALSE(want.HasParameter("ohos.dlp.params.securityFlag"));
    EXPECT_FALSE(want.HasParameter("ohos.freeinstall.params.callingAppId"));
    EXPECT_FALSE(want.HasParameter("ohos.freeinstall.params.callingBundleNames"));
    EXPECT_FALSE(want.HasParameter("ohos.params.gamePrelaunch"));
    EXPECT_TRUE(want.HasParameter("ohos.aafwk.param.windowMode"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_001 end");
}

/*
 * Feature: WantUtilsTest
 * Function: Remove3rdInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils Remove3rdInvalidParam on empty want does not crash
 */
HWTEST_F(WantUtilsTest, Remove3rdInvalidParam_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_002 start");
    Want want;
    WantUtils::Remove3rdInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("isCallBySCB"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_002 end");
}

/*
 * Feature: WantUtilsTest
 * Function: Remove3rdInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils Remove3rdInvalidParam strips single target param
 */
HWTEST_F(WantUtilsTest, Remove3rdInvalidParam_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_003 start");
    Want want;
    want.SetParam("isShellCall", true);
    EXPECT_TRUE(want.HasParameter("isShellCall"));
    WantUtils::Remove3rdInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("isShellCall"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_003 end");
}

/*
 * Feature: WantUtilsTest
 * Function: Remove3rdInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils Remove3rdInvalidParam does not strip unconditional params
 */
HWTEST_F(WantUtilsTest, Remove3rdInvalidParam_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_004 start");
    Want want;
    want.SetParam("ability.params.picker.erms.policy", true);
    want.SetParam("component.startup.newRules", true);
    want.SetParam("ohos.ability.params.request.token", true);
    want.SetParam("ohos.ability_runtime.reusing_window", true);
    want.SetParam("specifyTokenId", true);
    WantUtils::Remove3rdInvalidParam(want);
    EXPECT_TRUE(want.HasParameter("ability.params.picker.erms.policy"));
    EXPECT_TRUE(want.HasParameter("component.startup.newRules"));
    EXPECT_TRUE(want.HasParameter("ohos.ability.params.request.token"));
    EXPECT_TRUE(want.HasParameter("ohos.ability_runtime.reusing_window"));
    EXPECT_TRUE(want.HasParameter("specifyTokenId"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_004 end");
}
/*
 * Feature: WantUtilsTest
 * Function: RemoveInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils RemoveInvalidParam strips the start-with-wait
 *                 observer id regardless of caller identity, keeps internal markers
 *                 (third-party-only bucket)
 */
HWTEST_F(WantUtilsTest, RemoveInvalidParam_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_005 start");
    Want want;
    want.SetParam(Want::START_ABILITY_WITH_WAIT_OBSERVER_ID_KEY, 3);
    want.SetParam("queryWantFromErms", true);
    WantUtils::RemoveInvalidParam(want);
    EXPECT_FALSE(want.HasParameter(Want::START_ABILITY_WITH_WAIT_OBSERVER_ID_KEY));
    EXPECT_TRUE(want.HasParameter("queryWantFromErms"));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest RemoveInvalidParam_005 end");
}

/*
 * Feature: WantUtilsTest
 * Function: Remove3rdInvalidParam
 * SubFunction: NA
 * FunctionPoints: WantUtils Remove3rdInvalidParam strips internal markers,
 *                 scene correlation ids, assert-fault session id variants,
 *                 close-on-blur marker and atomic-service share router for
 *                 third-party callers
 */
HWTEST_F(WantUtilsTest, Remove3rdInvalidParam_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_005 start");
    Want want;
    want.SetParam("queryWantFromErms", true);
    want.SetParam("send_to_erms_embedded", 1);
    want.SetParam("send_to_erms_targetLinkFeature", std::string("feature"));
    want.SetParam("send_to_erms_targetLinkType", 1);
    want.SetParam(Want::PARAM_RESV_APP_REQUEST_ID, 100);
    want.SetParam(Want::PARAM_RESV_SCB_REQUEST_ID, 200);
    want.SetParam(Want::PARAM_ASSERT_FAULT_SESSION_ID, std::string("12345"));
    want.SetParam("supportCloseOnBlur", true);
    want.SetParam(Want::ATOMIC_SERVICE_SHARE_ROUTER, std::string("router"));
    WantUtils::Remove3rdInvalidParam(want);
    EXPECT_FALSE(want.HasParameter("queryWantFromErms"));
    EXPECT_FALSE(want.HasParameter("send_to_erms_embedded"));
    EXPECT_FALSE(want.HasParameter("send_to_erms_targetLinkFeature"));
    EXPECT_FALSE(want.HasParameter("send_to_erms_targetLinkType"));
    EXPECT_FALSE(want.HasParameter(Want::PARAM_RESV_APP_REQUEST_ID));
    EXPECT_FALSE(want.HasParameter(Want::PARAM_RESV_SCB_REQUEST_ID));
    EXPECT_FALSE(want.HasParameter(Want::PARAM_ASSERT_FAULT_SESSION_ID));
    EXPECT_FALSE(want.HasParameter("supportCloseOnBlur"));
    EXPECT_FALSE(want.HasParameter(Want::ATOMIC_SERVICE_SHARE_ROUTER));
    TAG_LOGI(AAFwkTag::TEST, "WantUtilsTest Remove3rdInvalidParam_005 end");
}
} // namespace AAFwk
} // namespace OHOS
