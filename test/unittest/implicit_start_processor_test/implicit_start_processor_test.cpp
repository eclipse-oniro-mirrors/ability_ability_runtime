/*
 * Copyright (c) 2021-2022 Huawei Device Co., Ltd.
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
#define protected public
#include "implicit_start_processor.h"
#include "operation.h"
#undef private
#undef protected
#include "ability_ecological_rule_mgr_service_param.h"
#include "hilog_tag_wrapper.h"
#include "parameters.h"
#include "mock_parameters.h"
#include "mock_app_utils_status.h"
#include "mock_bundle_mgr_helper_status.h"
#include "mock_multi_app_utils_status.h"
#include "permission_constants.h"
#include "permission_verification.h"
#include "ability_manager_service.h"
#include "utils/start_ability_utils.h"

using namespace OHOS;
using namespace testing;
using namespace testing::ext;
using namespace OHOS::AppExecFwk;
namespace {
constexpr const char* SUPPORT_ACTION_START_SELECTOR = "persist.sys.ability.support.action_start_selector";
const std::string PARAM_ABILITY_APPINFOS = "ohos.ability.params.appInfos";
const std::string OPEN_LINK_APP_LINKING_ONLY = "appLinkingOnly";
const int NFC_CALLER_UID = 1027;
const std::string BUNDLE_NAME = "test_bundle";
const std::string NAME = "test_name";
const size_t TRUSTLIST_MAX_SIZE = 50;
const std::string APP_LAUNCH_TRUSTLIST = "ohos.params.appLaunchTrustList";
const std::string SHOW_DEFAULT_PICKER_FLAG = "ohos.ability.params.showDefaultPicker";
const std::string DEFAULT_BUNDLE = "com.test.default";
const std::string OTHER_BUNDLE = "com.test.other";
}
namespace OHOS {
namespace AAFwk {

const size_t IDENTITY_LIST_MAX_SIZE = 10;
class ImplicitStartProcessorTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void ImplicitStartProcessorTest::SetUpTestCase(void)
{}
void ImplicitStartProcessorTest::TearDownTestCase(void)
{}
void ImplicitStartProcessorTest::SetUp()
{
    MockBundleMgrHelperStatus::Reset();
    MockMultiAppUtilsStatus::Reset();
    MockAppUtilsStatus::Reset();
    OHOS::system::ResetParameters();
    StartAbilityUtils::CloneAppIndexesResult().clear();
}
void ImplicitStartProcessorTest::TearDown()
{}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAbility; isAppCloneSelector = true
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", true);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 无trustlist; isAppCloneSelector = false
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_002 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    request.want.SetAction(mockAction);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_002 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 有trustlist; isAppCloneSelector = true; 不进入交集处理
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_003 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    std::vector<std::string> mockTrustlist = {
        "com.example.hmos.advisor",
        "com.example.hmos.calculator",
        "com.example.hmos.databackup",
    };
    request.want.SetAction(mockAction);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", true);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_003 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 有trustlist; SIZE超过50; isAppCloneSelector = false;
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_004 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    std::vector<std::string> mockTrustlist = {
        "aaa", "bbb", "ccc", "ddd", "eee",
        "anfa", "bfb", "cnc", "ddm", "mje",
        "asra", "btr", "chtc", "djy", "essse",
        "bfgb", "gbgbb", "nbbbh", "ttrtry", "eergrge",
        "aaqwea", "bqwebb", "ccretc", "ddfghd", "enghee",
        "aretgaa", "fgdbbb", "ccdfgc", "ddgegrd", "ebggggee",
        "allaa", "bllbb", "ccllc", "llddd", "ellee",
        "aapa", "bbpb", "cppcc", "ddpd", "epee",
        "aawsxca", "bbvvvb", "cbvcc", "dbvdd", "ebvee",
        "areaa", "bbreb", "crecc",
        "com.example.hmos.advisor",
        "com.example.hmos.calculator",
        "com.example.hmos.databackup",
    };
    request.want.SetAction(mockAction);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_004 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 有trustlist; 交集为0; isAppCloneSelector = false;
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_005 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    std::vector<std::string> mockTrustlist = {""};
    request.want.SetAction(mockAction);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_005 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 有trustlist; 交集为1; scheme 为 file;
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_006 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockUriString = "file://com.example.test/test.txt";
    std::string mockAction = "action.system.home";
    std::vector<std::string> mockTrustlist = {
        "com.example.hmos.advisor",
        "demo1",
    };
    request.want.SetUri(mockUriString);
    request.want.SetAction(mockAction);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_006 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 有trustlist; 非法输入
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_007 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    std::string mockTrustlist = "demo1";
    request.want.SetAction(mockAction);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    bool res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_007 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: 测试dialogAppInfos.size() == 0且设置了FLAG_START_WITHOUT_TIPS的场景
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_008 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    request.want.SetAction(mockAction);
    // Set FLAG_START_WITHOUT_TIPS flag to trigger the specific code path
    request.want.SetFlags(Want::FLAG_START_WITHOUT_TIPS);
    int32_t res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_EQ(res, ERR_IMPLICIT_START_ABILITY_FAIL);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_008 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbility
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor ImplicitStartAbility
 * EnvConditions: NA
 * CaseDescription: dialogAppInfos.size() == 0 and !IsSelectorDialogDefaultPossion()
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_009 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    int32_t userId = 0;
    std::string mockAction = "action.system.home";
    request.want.SetAction(mockAction);
    request.want.SetParam("isCreateAppGallerySelector", true);
    request.hideFailureTipDialog = false;

    int32_t res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_EQ(res, ERR_IMPLICIT_START_ABILITY_FAIL);

    request.hideFailureTipDialog = true;
    res = processor->ImplicitStartAbility(request, userId,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
    EXPECT_EQ(res, ERR_IMPLICIT_START_ABILITY_FAIL);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_009 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: scheme 为 file; early return; dialogAppInfos unchanged.
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::string mockUriString = "file://com.example.test/test.txt";
    std::vector<std::string> mockTrustlist = {
        "com.example.hmos.advisor",
        "demo1",
    };
    request.want.SetUri(mockUriString);
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    int32_t infosOldSize = static_cast<int32_t>(dialogAppInfos.size());
    TAG_LOGI(AAFwkTag::TEST, "infosOldSize: %{public}d", infosOldSize);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    EXPECT_EQ(dialogAppInfos.size(), static_cast<size_t>(infosOldSize));
    EXPECT_EQ(dialogAppInfos.front().bundleName, "demo1");
    EXPECT_EQ(dialogAppInfos.back().bundleName, "demo2");
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: trustlist 为非数组(string); GetStringArrayParam 为空; early return; unchanged.
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_002 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::string mockTrustlist = "demo1";
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    int32_t infosOldSize = static_cast<int32_t>(dialogAppInfos.size());
    TAG_LOGI(AAFwkTag::TEST, "infosOldSize: %{public}d", infosOldSize);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    EXPECT_EQ(dialogAppInfos.size(), static_cast<size_t>(infosOldSize));
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_002 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: trustlist size>50 (trimmed locally to 50); appIdentifier of demo1 matches the
 *                 first trustlist entry; intersection=1; dialogAppInfos filtered to [demo1].
 *                 The want param itself is NOT modified (resize is on a local copy).
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_003 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::vector<std::string> mockTrustlist;
    mockTrustlist.emplace_back("id_demo1");
    for (int i = 0; i < TRUSTLIST_MAX_SIZE; ++i) {
        mockTrustlist.emplace_back("junk_" + std::to_string(i));
    }
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo1"] = "id_demo1";
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo2"] = "id_demo2";

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    int32_t trustlistOldSize = static_cast<int32_t>(request.want.GetStringArrayParam(APP_LAUNCH_TRUSTLIST).size());
    TAG_LOGI(AAFwkTag::TEST, "trustlistOldSize: %{public}d", trustlistOldSize);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    int32_t trustlistNewSize = static_cast<int32_t>(request.want.GetStringArrayParam(APP_LAUNCH_TRUSTLIST).size());
    TAG_LOGI(AAFwkTag::TEST, "trustlistNewSize: %{public}d, infosNewSize: %{public}zu",
        trustlistNewSize, dialogAppInfos.size());

    EXPECT_EQ(trustlistNewSize, trustlistOldSize);
    ASSERT_EQ(dialogAppInfos.size(), 1);
    EXPECT_EQ(dialogAppInfos.front().bundleName, "demo1");
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_003 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: GetBundleInfo succeeds but no appIdentifier matches trustlist; intersection=0;
 *                 dialogAppInfos cleared.
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_004 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::vector<std::string> mockTrustlist = {
        "nonexistent_id",
    };
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo1"] = "id_demo1";
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo2"] = "id_demo2";

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    EXPECT_EQ(dialogAppInfos.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_004 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: intersection=1 (only demo1's appIdentifier matches); dialogAppInfos=[demo1].
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_005 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::vector<std::string> mockTrustlist = {
        "id_demo1",
    };
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo1"] = "id_demo1";
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo2"] = "id_demo2";

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    ASSERT_EQ(dialogAppInfos.size(), 1);
    EXPECT_EQ(dialogAppInfos.front().bundleName, "demo1");
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_005 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: TrustlistIntersectionProcess
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor TrustlistIntersectionProcess
 * EnvConditions: NA
 * CaseDescription: intersection=2 (>1); dialogAppInfos NOT modified (keeps full list).
 */
HWTEST_F(ImplicitStartProcessorTest, TrustlistIntersectionProcess_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_006 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    int32_t userId = 0;
    AbilityRequest request;
    std::vector<std::string> mockTrustlist = {
        "id_demo1",
        "id_demo2",
    };
    request.want.SetParam(APP_LAUNCH_TRUSTLIST, mockTrustlist);
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo1"] = "id_demo1";
    MockBundleMgrHelperStatus::bundleAppIdentifierMap_["demo2"] = "id_demo2";

    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo dialogAppInfo1;
    dialogAppInfo1.bundleName = "demo1";
    dialogAppInfos.emplace_back(dialogAppInfo1);
    DialogAppInfo dialogAppInfo2;
    dialogAppInfo2.bundleName = "demo2";
    dialogAppInfos.emplace_back(dialogAppInfo2);

    processor->TrustlistIntersectionProcess(request, dialogAppInfos, userId);

    EXPECT_EQ(dialogAppInfos.size(), 2);
    EXPECT_EQ(dialogAppInfos.front().bundleName, "demo1");
    EXPECT_EQ(dialogAppInfos.back().bundleName, "demo2");
    TAG_LOGI(AAFwkTag::TEST, "TrustlistIntersectionProcess_006 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: CheckImplicitStartExtensionIsValid
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor CheckImplicitStartExtensionIsValid
 * EnvConditions: NA
 * CaseDescription: Verify CheckImplicitStartExtensionIsValid
 */
HWTEST_F(ImplicitStartProcessorTest, CheckImplicitStartExtensionIsValid_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    ExtensionAbilityInfo extensionInfo;
    Want want;
    want.SetElementName("bundle", "");
    request.want = want;
    bool res = processor->CheckImplicitStartExtensionIsValid(request, extensionInfo);
    EXPECT_TRUE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: CheckImplicitStartExtensionIsValid
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor CheckImplicitStartExtensionIsValid
 * EnvConditions: NA
 * CaseDescription: Verify CheckImplicitStartExtensionIsValid
 */
HWTEST_F(ImplicitStartProcessorTest, CheckImplicitStartExtensionIsValid_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    ExtensionAbilityInfo extensionInfo;
    Want want;
    want.SetElementName("", "");
    request.want = want;
    extensionInfo.type = ExtensionAbilityType::WORK_SCHEDULER;
    bool res = processor->CheckImplicitStartExtensionIsValid(request, extensionInfo);
    EXPECT_FALSE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: CheckImplicitStartExtensionIsValid
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor CheckImplicitStartExtensionIsValid
 * EnvConditions: NA
 * CaseDescription: Verify CheckImplicitStartExtensionIsValid
 */
HWTEST_F(ImplicitStartProcessorTest, CheckImplicitStartExtensionIsValid_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    ExtensionAbilityInfo extensionInfo;
    Want want;
    want.SetElementName("", "");
    request.want = want;
    extensionInfo.type = ExtensionAbilityType::FORM;
    bool res = processor->CheckImplicitStartExtensionIsValid(request, extensionInfo);
    EXPECT_TRUE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbilityInner_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    AbilityRequest request;
    int32_t userId = 0;
    request.callType = AbilityCallType::START_OPTIONS_TYPE;
    bool res = processor->ImplicitStartAbilityInner(want, request, userId);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbilityInner_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    AbilityRequest request;
    int32_t userId = 0;
    request.callType = AbilityCallType::START_SETTINGS_TYPE;
    bool res = processor->ImplicitStartAbilityInner(want, request, userId);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbilityInner_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    AbilityRequest request;
    int32_t userId = 0;
    request.callType = AbilityCallType::START_EXTENSION_TYPE;
    bool res = processor->ImplicitStartAbilityInner(want, request, userId);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbilityInner_004, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    AbilityRequest request;
    int32_t userId = 0;
    request.callType = AbilityCallType::CALL_REQUEST_TYPE;
    bool res = processor->ImplicitStartAbilityInner(want, request, userId);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: CallStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor CallStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify CallStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, CallStartAbilityInner_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    int32_t userId = 0;
    Want want;
    AbilityRequest request;
    AbilityCallType callType = AbilityCallType::INVALID_TYPE;
    bool res = processor->CallStartAbilityInner(userId, want, request, callType);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: CallStartAbilityInner
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor CallStartAbilityInner
 * EnvConditions: NA
 * CaseDescription: Verify CallStartAbilityInner
 */
HWTEST_F(ImplicitStartProcessorTest, CallStartAbilityInner_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    int32_t userId = 0;
    Want want;
    AbilityRequest request;
    AbilityCallType callType = AbilityCallType::CALL_REQUEST_TYPE;
    bool res = processor->CallStartAbilityInner(userId, want, request, callType);
    EXPECT_NE(res, ERR_OK);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: SetTargetLinkInfo
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor SetTargetLinkInfo
 * EnvConditions: NA
 * CaseDescription: Verify SetTargetLinkInfo
 */
HWTEST_F(ImplicitStartProcessorTest, SetTargetLinkInfo_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::SkillUriForAbilityAndExtension> skillUri;
    AppExecFwk::SkillUriForAbilityAndExtension uri;
    uri.isMatch = true;
    uri.scheme = "https";
    skillUri.emplace_back(uri);
    Want want;
    want.SetParam("appLinkingOnly", true);
    processor->SetTargetLinkInfo(skillUri, want);
    int32_t targetLinkType = want.GetIntParam("send_to_erms_targetLinkType", 0);
    EXPECT_EQ(targetLinkType, 1);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: SetTargetLinkInfo
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor SetTargetLinkInfo
 * EnvConditions: NA
 * CaseDescription: Verify SetTargetLinkInfo
 */
HWTEST_F(ImplicitStartProcessorTest, SetTargetLinkInfo_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::SkillUriForAbilityAndExtension> skillUri;
    AppExecFwk::SkillUriForAbilityAndExtension uri;
    uri.isMatch = true;
    uri.scheme = "https";
    skillUri.emplace_back(uri);
    Want want;
    want.SetAction("ohos.want.action.viewData");
    processor->SetTargetLinkInfo(skillUri, want);
    int32_t targetLinkType = want.GetIntParam("send_to_erms_targetLinkType", 0);
    EXPECT_EQ(targetLinkType, 3);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: SetTargetLinkInfo
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor SetTargetLinkInfo
 * EnvConditions: NA
 * CaseDescription: Verify SetTargetLinkInfo
 */
HWTEST_F(ImplicitStartProcessorTest, SetTargetLinkInfo_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::SkillUriForAbilityAndExtension> skillUri;
    AppExecFwk::SkillUriForAbilityAndExtension uri;
    uri.isMatch = true;
    uri.scheme = "https";
    skillUri.emplace_back(uri);
    Want want;
    processor->SetTargetLinkInfo(skillUri, want);
    int32_t targetLinkType = want.GetIntParam("send_to_erms_targetLinkType", 0);
    EXPECT_EQ(targetLinkType, 2);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: MatchTypeAndUri
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor MatchTypeAndUri
 * EnvConditions: NA
 * CaseDescription: Verify MatchTypeAndUri
 */
HWTEST_F(ImplicitStartProcessorTest, MatchTypeAndUri_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    processor->MatchTypeAndUri(want);
    want.SetType("haha");
    EXPECT_EQ("haha", processor->MatchTypeAndUri(want));
    want.SetType("");
    want.SetUri("http://wwwsocom");
    EXPECT_EQ("", processor->MatchTypeAndUri(want));
    want.SetUri("http://www.so.com");
    processor->MatchTypeAndUri(want);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: OnlyKeepReserveApp
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor OnlyKeepReserveApp
 * EnvConditions: NA
 * CaseDescription: uriReservedFlag=false (default); early return; abilityInfos and
 *                 extensionAbInfos are unchanged.
 */
HWTEST_F(ImplicitStartProcessorTest, OnlyKeepReserveApp_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbInfos;
    AppExecFwk::ExtensionAbilityInfo extensionAbInfo;
    extensionAbInfos.push_back(extensionAbInfo);
    AppExecFwk::AbilityInfo abilityInfo;
    abilityInfo.bundleName = "haha";
    abilityInfos.push_back(abilityInfo);
    AbilityRequest abilityRequest;
    abilityRequest.uriReservedFlag = false;

    processor->OnlyKeepReserveApp(abilityInfos, extensionAbInfos, abilityRequest);

    EXPECT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().bundleName, "haha");
    EXPECT_EQ(extensionAbInfos.size(), 1);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: OnlyKeepReserveApp
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor OnlyKeepReserveApp
 * EnvConditions: NA
 * CaseDescription: Verify OnlyKeepReserveApp when uriReservedFlag is false
 */
HWTEST_F(ImplicitStartProcessorTest, OnlyKeepReserveApp_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbInfos;
    AppExecFwk::ExtensionAbilityInfo extensionAbInfo;
    extensionAbInfos.push_back(extensionAbInfo);
    AppExecFwk::AbilityInfo abilityInfo1;
    abilityInfo1.bundleName = "test1";
    abilityInfos.push_back(abilityInfo1);
    AppExecFwk::AbilityInfo abilityInfo2;
    abilityInfo2.bundleName = "test2";
    abilityInfos.push_back(abilityInfo2);
    int32_t originalAbilitySize = abilityInfos.size();
    int32_t originalExtensionSize = extensionAbInfos.size();
    AbilityRequest abilityRequest;
    abilityRequest.uriReservedFlag = false;
    abilityRequest.reservedBundleName = "test1";
    processor->OnlyKeepReserveApp(abilityInfos, extensionAbInfos, abilityRequest);
    EXPECT_EQ(abilityInfos.size(), originalAbilitySize);
    EXPECT_EQ(extensionAbInfos.size(), originalExtensionSize);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: OnlyKeepReserveApp
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor OnlyKeepReserveApp
 * EnvConditions: NA
 * CaseDescription: Verify OnlyKeepReserveApp when uriReservedFlag is true and extensionInfos is not empty
 */
HWTEST_F(ImplicitStartProcessorTest, OnlyKeepReserveApp_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbInfos;
    AppExecFwk::ExtensionAbilityInfo extensionAbInfo;
    extensionAbInfos.push_back(extensionAbInfo);
    extensionAbInfos.push_back(extensionAbInfo);
    AppExecFwk::AbilityInfo abilityInfo1;
    abilityInfo1.bundleName = "test1";
    abilityInfos.push_back(abilityInfo1);
    AbilityRequest abilityRequest;
    abilityRequest.uriReservedFlag = true;
    abilityRequest.reservedBundleName = "test1";
    int32_t originalExtensionSize = extensionAbInfos.size();
    EXPECT_GT(originalExtensionSize, 0);
    processor->OnlyKeepReserveApp(abilityInfos, extensionAbInfos, abilityRequest);
    EXPECT_EQ(extensionAbInfos.size(), 0);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: OnlyKeepReserveApp
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor OnlyKeepReserveApp
 * EnvConditions: NA
 * CaseDescription: Verify OnlyKeepReserveApp when uriReservedFlag is true and filtering abilityInfos
 */
HWTEST_F(ImplicitStartProcessorTest, OnlyKeepReserveApp_004, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbInfos;
    AppExecFwk::AbilityInfo abilityInfo1;
    abilityInfo1.bundleName = "test1";
    abilityInfos.push_back(abilityInfo1);
    AppExecFwk::AbilityInfo abilityInfo2;
    abilityInfo2.bundleName = "test2";
    abilityInfos.push_back(abilityInfo2);
    AppExecFwk::AbilityInfo abilityInfo3;
    abilityInfo3.bundleName = "test1";
    abilityInfos.push_back(abilityInfo3);
    int32_t originalAbilitySize = abilityInfos.size();
    EXPECT_EQ(originalAbilitySize, 3);
    AbilityRequest abilityRequest;
    abilityRequest.uriReservedFlag = true;
    abilityRequest.reservedBundleName = "test1";
    processor->OnlyKeepReserveApp(abilityInfos, extensionAbInfos, abilityRequest);
    EXPECT_EQ(abilityInfos.size(), 2);
    for (const auto& ability : abilityInfos) {
        EXPECT_EQ(ability.bundleName, "test1");
    }
}

/*
 * Feature: ImplicitStartProcessor
 * Function: OnlyKeepReserveApp
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor OnlyKeepReserveApp
 * EnvConditions: NA
 * CaseDescription: Verify OnlyKeepReserveApp when uriReservedFlag is true and filtering abilityInfos
 */
HWTEST_F(ImplicitStartProcessorTest, OnlyKeepReserveApp_005, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbInfos;
    AppExecFwk::AbilityInfo abilityInfo1;
    abilityInfo1.bundleName = "test1";
    abilityInfos.push_back(abilityInfo1);
    AppExecFwk::AbilityInfo abilityInfo2;
    abilityInfo2.bundleName = "test1";
    abilityInfos.push_back(abilityInfo2);
    int32_t originalAbilitySize = abilityInfos.size();
    EXPECT_EQ(originalAbilitySize, 2);
    AbilityRequest abilityRequest;
    abilityRequest.uriReservedFlag = true;
    abilityRequest.reservedBundleName = "test1";
    processor->OnlyKeepReserveApp(abilityInfos, extensionAbInfos, abilityRequest);
    EXPECT_EQ(abilityInfos.size(), 2);
    for (const auto& ability : abilityInfos) {
        EXPECT_EQ(ability.bundleName, "test1");
    }
}

/*
 * Feature: ImplicitStartProcessor
 * Function: GetDefaultAppProxy
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor GetDefaultAppProxy
 * EnvConditions: NA
 * CaseDescription: Verify GetDefaultAppProxy  etc.
 */
HWTEST_F(ImplicitStartProcessorTest, GetDefaultAppProxy_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    auto result = processor->GetDefaultAppProxy();
    EXPECT_EQ(result, nullptr);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FilterAbilityList
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor FilterAbilityList
 * EnvConditions: NA
 * CaseDescription: Verify FilterAbilityList  etc.
 */
HWTEST_F(ImplicitStartProcessorTest, FilterAbilityList_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    int32_t  userId = 100;
    auto result = processor->FilterAbilityList(want, abilityInfos, userId);
    EXPECT_EQ(result, true);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: AddIdentity
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor AddIdentity
 * EnvConditions: NA
 * CaseDescription: Verify AddIdentity  ResetCallingIdentityAsCaller AddAbilityInfoToDialogInfos etc.
 */
HWTEST_F(ImplicitStartProcessorTest, AddIdentity_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    int32_t  userId = 102;
    std::string  identity;
    processor->AddIdentity(userId, identity);
    processor->ResetCallingIdentityAsCaller(userId, true);
    AddInfoParam param;
    std::vector<DialogAppInfo> dialogAppInfos;
    param.isExtension = true;
    param.info.type = AbilityType::FORM;
    processor->AddAbilityInfoToDialogInfos(param, dialogAppInfos);
    param.isExtension = false;
    processor->AddAbilityInfoToDialogInfos(param, dialogAppInfos);
    EXPECT_TRUE(processor != nullptr);
}
/*
 * Feature: ImplicitStartProcessor
 * Function: AddIdentity
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor AddIdentity
 * EnvConditions: NA
 * CaseDescription: Verify AddIdentity when identityList_ is at max capacity.
 */
HWTEST_F(ImplicitStartProcessorTest, AddIdentity_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    for (size_t i = 0; i < IDENTITY_LIST_MAX_SIZE; i++) {
        int32_t tokenId = 100 + i;
        std::string identity = "identity_" + std::to_string(i);
        processor->AddIdentity(tokenId, identity);
    }
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
    int32_t newTokenId = 200;
    std::string newIdentity = "new_identity";
    processor->AddIdentity(newTokenId, newIdentity);
    EXPECT_EQ(processor->identityList_.size(), IDENTITY_LIST_MAX_SIZE);
    EXPECT_EQ(processor->identityList_.back().tokenId, newTokenId);
    EXPECT_NE(processor->identityList_.front().tokenId, 100);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: AddIdentity
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor AddIdentity
 * EnvConditions: NA
 * CaseDescription: Verify AddIdentity.
 */
HWTEST_F(ImplicitStartProcessorTest, AddIdentity_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    for (size_t i = 0; i < IDENTITY_LIST_MAX_SIZE; i++) {
        int32_t tokenId = 100 + i;
        std::string identity = "identity_" + std::to_string(i);
        processor->AddIdentity(tokenId, identity);
    }
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
    EXPECT_EQ(processor->identityList_.size(), IDENTITY_LIST_MAX_SIZE);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: IsExtensionInWhiteList
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor IsExtensionInWhiteList
 * EnvConditions: NA
 * CaseDescription: Verify IsExtensionInWhiteList.
 */
HWTEST_F(ImplicitStartProcessorTest, IsExtensionInWhiteList_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsExtensionInWhiteList_001 start");
    AppExecFwk::ExtensionAbilityType type = AppExecFwk::ExtensionAbilityType::FORM;
    auto processor = std::make_shared<ImplicitStartProcessor>();
    auto res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::INPUTMETHOD;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::WALLPAPER;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::WINDOW;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::THUMBNAIL;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::PREVIEW;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_TRUE(res);
    type = AppExecFwk::ExtensionAbilityType::DRIVER;
    res = processor->IsExtensionInWhiteList(type);
    EXPECT_FALSE(res);
    TAG_LOGI(AAFwkTag::TEST, "IsExtensionInWhiteList_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FindExtensionInfo
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor FindExtensionInfo
 * EnvConditions: NA
 * CaseDescription: Verify FindExtensionInfo.
 */
HWTEST_F(ImplicitStartProcessorTest, FindExtensionInfo_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FindExtensionInfo_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    int32_t flags = 0;
    int32_t userId = 100;
    int32_t appIndex = 0;
    AppExecFwk::AbilityInfo abilityInfo;
    OHOS::AppExecFwk::ElementName elementName("", "bundleName", "abilityName");
    want.SetElement(elementName);
    auto test = want.GetElement().GetBundleName();
    TAG_LOGI(AAFwkTag::TEST, "GetBundleName %{public}s", test.c_str());
    test = want.GetElement().GetAbilityName();
    TAG_LOGI(AAFwkTag::TEST, "GetAbilityName %{public}s", test.c_str());
    auto res = processor->FindExtensionInfo(elementName, flags, userId, appIndex, abilityInfo);
    EXPECT_EQ(res, RESOLVE_ABILITY_ERR);
    TAG_LOGI(AAFwkTag::TEST, "FindExtensionInfo_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: IsActionImplicitStart
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor IsActionImplicitStart
 * EnvConditions: NA
 * CaseDescription: Verify IsActionImplicitStart.
 */
HWTEST_F(ImplicitStartProcessorTest, IsActionImplicitStart_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsActionImplicitStart_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    Want want;
    system::SetParameter(SUPPORT_ACTION_START_SELECTOR, "false");
    bool findDeafultApp = true;
    auto res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_FALSE(res);
    system::SetParameter(SUPPORT_ACTION_START_SELECTOR, "true");
    res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_FALSE(res);
    findDeafultApp = false;
    res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_FALSE(res);
    OHOS::AAFwk::Operation operation;
    operation.abilityName_ = "abilityName";
    operation.bundleName_ = "bundleName";
    operation.moduleName_ = "moduleName";
    std::string uriString = "action:com.ix.hi";
    OHOS::Uri uri(uriString);
    operation.SetUri(uri);
    want.operation_ = operation;
    res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_FALSE(res);
    uri.uriString_ = "file";
    uri.scheme_ = "file";
    operation.SetUri(uri);
    want.operation_ = operation;
    res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_FALSE(res);
    OHOS::AppExecFwk::ElementName elementName("deviceId", "", "abilityName");
    want.SetElement(elementName);
    res = processor->IsActionImplicitStart(want, findDeafultApp);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "IsActionImplicitStart_001 end");
    system::SetParameter(SUPPORT_ACTION_START_SELECTOR, "false");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FindAbilityAppClone
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor FindAbilityAppClone
 * EnvConditions: NA
 * CaseDescription: Verify FindAbilityAppClone.
 */
HWTEST_F(ImplicitStartProcessorTest, FindAbilityAppClone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FindAbilityAppClone_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    bool res = processor->FindAbilityAppClone(abilityInfos);
    EXPECT_FALSE(res);
    AppExecFwk::AbilityInfo abilityInfo1;
    AppExecFwk::AbilityInfo abilityInfo2;
    abilityInfo1.bundleName = BUNDLE_NAME;
    abilityInfo1.name = NAME;
    abilityInfo2.bundleName = BUNDLE_NAME;
    abilityInfo2.name = NAME;
    abilityInfos.emplace_back(abilityInfo1);
    abilityInfos.emplace_back(abilityInfo2);
    res = processor->FindAbilityAppClone(abilityInfos);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "FindAbilityAppClone_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FindExtensionAppClone
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor FindExtensionAppClone
 * EnvConditions: NA
 * CaseDescription: Verify FindExtensionAppClone.
 */
HWTEST_F(ImplicitStartProcessorTest, FindExtensionAppClone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FindExtensionAppClone start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbilityInfos;
    bool res = processor->FindExtensionAppClone(extensionAbilityInfos);
    EXPECT_FALSE(res);
    AppExecFwk::ExtensionAbilityInfo extensionAbilityInfo1;
    AppExecFwk::ExtensionAbilityInfo extensionAbilityInfo2;
    extensionAbilityInfo1.bundleName = BUNDLE_NAME;
    extensionAbilityInfo1.name = NAME;
    extensionAbilityInfo2.bundleName = BUNDLE_NAME;
    extensionAbilityInfo2.name = NAME;
    extensionAbilityInfos.emplace_back(extensionAbilityInfo1);
    extensionAbilityInfos.emplace_back(extensionAbilityInfo2);
    res = processor->FindExtensionAppClone(extensionAbilityInfos);
    EXPECT_TRUE(res);
    TAG_LOGI(AAFwkTag::TEST, "FindExtensionAppClone end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FindAppClone
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor FindAppClone
 * EnvConditions: NA
 * CaseDescription: Verify FindAppClone.
 */
HWTEST_F(ImplicitStartProcessorTest, FindAppClone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FindAppClone_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionAbilityInfos;
    AppExecFwk::AbilityInfo abilityInfo1;
    AppExecFwk::AbilityInfo abilityInfo2;
    AppExecFwk::ExtensionAbilityInfo extensionAbilityInfo1;
    AppExecFwk::ExtensionAbilityInfo extensionAbilityInfo2;
    extensionAbilityInfo1.name = NAME;
    extensionAbilityInfo1.bundleName = BUNDLE_NAME;
    extensionAbilityInfo2.name = NAME;
    extensionAbilityInfo2.bundleName = BUNDLE_NAME;
    abilityInfo1.bundleName = BUNDLE_NAME;
    abilityInfo1.name = NAME;
    abilityInfo2.bundleName = BUNDLE_NAME;
    abilityInfo2.name = NAME;
    bool isAppCloneSelector = false;
    abilityInfos.emplace_back(abilityInfo1);
    extensionAbilityInfos.emplace_back(extensionAbilityInfo1);
    auto res = processor->FindAppClone(abilityInfos, extensionAbilityInfos, isAppCloneSelector);
    EXPECT_EQ(res, ERR_OK);
    abilityInfos.clear();
    extensionAbilityInfos.emplace_back(extensionAbilityInfo2);
    res = processor->FindAppClone(abilityInfos, extensionAbilityInfos, isAppCloneSelector);
    EXPECT_EQ(res, ERR_OK);
    extensionAbilityInfos.clear();
    abilityInfos.emplace_back(abilityInfo1);
    abilityInfos.emplace_back(abilityInfo2);
    res = processor->FindAppClone(abilityInfos, extensionAbilityInfos, isAppCloneSelector);
    EXPECT_EQ(res, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "FindAppClone_001 end");
}

#ifdef APP_DOMAIN_VERIFY_ENABLED
/*
 * Feature: ImplicitStartProcessor
 * Function: ImplicitStartAG
 * SubFunction: NA
 * FunctionPoints:ImplicitStartProcessor ImplicitStartAG
 * EnvConditions: NA
 * CaseDescription: Verify ImplicitStartAG.
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAG_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAG start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    int32_t userId = 100;
    AbilityRequest request;
    std::vector<DialogAppInfo> dialogAppInfos;
    GenerateRequestParam genReqParam;
    genReqParam.isMoreHapList = false;
    genReqParam.findDefaultApp = false;
    genReqParam.isAppCloneSelector = false;
    bool queryAGSuccess = true;
    auto ret = processor->ImplicitStartAG(userId, request, dialogAppInfos, genReqParam, queryAGSuccess);
    EXPECT_NE(ret, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAG end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG when OPEN_LINK_APP_LINKING_ONLY is false
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = false;
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_FALSE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG when appLinkingOnly is true
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = false;
    request.want.SetParam(OPEN_LINK_APP_LINKING_ONLY, true);
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_FALSE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG when linkUriScheme is not http/https
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_003, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = false;
    request.want.SetParam(OPEN_LINK_APP_LINKING_ONLY, false);
    OHOS::Uri uri("file://example.com/test.txt");
    request.want.SetUri(uri);
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_FALSE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG when applinkExist is true
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_004, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = true;
    request.want.SetParam(OPEN_LINK_APP_LINKING_ONLY, false);
    OHOS::Uri uri("https://example.com/test.html");
    request.want.SetUri(uri);
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_FALSE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG returns true when all conditions are met
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_005, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = false;
    request.want.SetParam(OPEN_LINK_APP_LINKING_ONLY, false);
    OHOS::Uri uri("https://example.com/test.html");
    request.want.SetUri(uri);
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_TRUE(res);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: NeedQueryFromAG
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor NeedQueryFromAG
 * EnvConditions: NA
 * CaseDescription: Verify NeedQueryFromAG with http scheme
 */
HWTEST_F(ImplicitStartProcessorTest, NeedQueryFromAG_006, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    bool applinkExist = false;
    request.want.SetParam(OPEN_LINK_APP_LINKING_ONLY, false);
    OHOS::Uri uri("http://example.com/test.html");
    request.want.SetUri(uri);
    auto res = processor->NeedQueryFromAG(request, applinkExist);
    EXPECT_TRUE(res);
}
#endif // APP_DOMAIN_VERIFY_ENABLED

/*
 * Feature: ImplicitStartProcessor
 * Function: ResetCallingIdentityAsCaller
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor ResetCallingIdentityAsCaller
 * EnvConditions: NA
 * CaseDescription: Verify ResetCallingIdentityAsCaller.
 */
HWTEST_F(ImplicitStartProcessorTest, ResetCallingIdentityAsCaller_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    for (size_t i = 0; i < IDENTITY_LIST_MAX_SIZE; i++) {
        int32_t tokenId = 100 + i;
        std::string identity = "identity_" + std::to_string(i);
        processor->AddIdentity(tokenId, identity);
    }
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
    int32_t newTokenId = 200;
    processor->ResetCallingIdentityAsCaller(newTokenId, false);
    EXPECT_EQ(processor->identityList_.size(), IDENTITY_LIST_MAX_SIZE);
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: RemoveIdentity
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor RemoveIdentity
 * EnvConditions: NA
 * CaseDescription: Verify RemoveIdentity.
 */
HWTEST_F(ImplicitStartProcessorTest, RemoveIdentity_001, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    for (size_t i = 0; i < IDENTITY_LIST_MAX_SIZE; i++) {
        int32_t tokenId = 100 + i;
        std::string identity = "identity_" + std::to_string(i);
        processor->AddIdentity(tokenId, identity);
    }
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
    int32_t newTokenId = 100;
    processor->RemoveIdentity(newTokenId);
    EXPECT_NE(processor->identityList_.size(), IDENTITY_LIST_MAX_SIZE);
    EXPECT_NE(processor->identityList_.front().tokenId, 100);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: RemoveIdentity
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor RemoveIdentity
 * EnvConditions: NA
 * CaseDescription: Verify RemoveIdentity.
 */
HWTEST_F(ImplicitStartProcessorTest, RemoveIdentity_002, TestSize.Level1)
{
    auto processor = std::make_shared<ImplicitStartProcessor>();
    for (size_t i = 0; i < IDENTITY_LIST_MAX_SIZE; i++) {
        int32_t tokenId = 100 + i;
        std::string identity = "identity_" + std::to_string(i);
        processor->AddIdentity(tokenId, identity);
    }
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
    int32_t newTokenId = 200;
    processor->RemoveIdentity(newTokenId);
    EXPECT_EQ(processor->identityList_.size(), IDENTITY_LIST_MAX_SIZE);
    EXPECT_EQ(processor->identityList_.front().tokenId, 100);
}

/*
 * Feature: ImplicitStartProcessor
 * Function: IsExistDefaultApp
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor IsExistDefaultApp
 * EnvConditions: NA
 * CaseDescription: Verify IsExistDefaultApp returns false when no default app proxy available.
 */
HWTEST_F(ImplicitStartProcessorTest, IsExistDefaultApp_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_001 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    bool result = processor->IsExistDefaultApp(0, ".pdf");
    EXPECT_FALSE(result);
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_001 end");
}

HWTEST_F(ImplicitStartProcessorTest, FilterClonesByPreferredIndex_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_007 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();

    std::vector<DialogAppInfo> emptyInfos;
    processor->FilterClonesByPreferredIndex(emptyInfos, 0);
    EXPECT_EQ(emptyInfos.size(), 0);

    std::vector<DialogAppInfo> singleInfo;
    DialogAppInfo info1;
    info1.bundleName = BUNDLE_NAME;
    info1.appIndex = 1;
    singleInfo.emplace_back(info1);
    processor->FilterClonesByPreferredIndex(singleInfo, 0);
    EXPECT_EQ(singleInfo.size(), 1);
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_007 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FilterClonesByPreferredIndex
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor FilterClonesByPreferredIndex
 * EnvConditions: NA
 * CaseDescription: Multiple apps matched → preferred clone filter is skipped entirely;
 *                 all candidates are retained regardless of preferred index config.
 */
HWTEST_F(ImplicitStartProcessorTest, FilterClonesByPreferredIndex_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_008 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo info1;
    info1.bundleName = "bundleA";
    info1.appIndex = 1;
    DialogAppInfo info2;
    info2.bundleName = "bundleA";
    info2.appIndex = 2;
    DialogAppInfo info3;
    info3.bundleName = "bundleA";
    info3.appIndex = 3;
    DialogAppInfo info4;
    info4.bundleName = "bundleB";
    info4.appIndex = 1;
    DialogAppInfo info5;
    info5.bundleName = "bundleB";
    info5.appIndex = 2;
    dialogAppInfos.emplace_back(info1);
    dialogAppInfos.emplace_back(info2);
    dialogAppInfos.emplace_back(info3);
    dialogAppInfos.emplace_back(info4);
    dialogAppInfos.emplace_back(info5);

    MockMultiAppUtilsStatus::preferredIndexMap_["bundleA"] = 2;
    processor->FilterClonesByPreferredIndex(dialogAppInfos, 0);

    EXPECT_EQ(dialogAppInfos.size(), 5);
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_008 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FilterClonesByPreferredIndex
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor FilterClonesByPreferredIndex
 * EnvConditions: NA
 * CaseDescription: preferred index configured but NOT present in candidates (clone uninstalled);
 *                 dialogAppInfos unchanged.
 */
HWTEST_F(ImplicitStartProcessorTest, FilterClonesByPreferredIndex_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_009 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo info1;
    info1.bundleName = "bundleA";
    info1.appIndex = 1;
    DialogAppInfo info2;
    info2.bundleName = "bundleA";
    info2.appIndex = 2;
    dialogAppInfos.emplace_back(info1);
    dialogAppInfos.emplace_back(info2);

    MockMultiAppUtilsStatus::preferredIndexMap_["bundleA"] = 99;
    processor->FilterClonesByPreferredIndex(dialogAppInfos, 0);

    EXPECT_EQ(dialogAppInfos.size(), 2);
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_009 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FilterClonesByPreferredIndex
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor FilterClonesByPreferredIndex
 * EnvConditions: NA
 * CaseDescription: Single ability with multiple clones, preferred index present and found
 *                 → reduces to the preferred clone only.
 */
HWTEST_F(ImplicitStartProcessorTest, FilterClonesByPreferredIndex_010, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_010 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<DialogAppInfo> dialogAppInfos;
    for (int i = 1; i <= 3; ++i) {
        DialogAppInfo info;
        info.bundleName = BUNDLE_NAME;
        info.appIndex = i;
        dialogAppInfos.emplace_back(info);
    }

    MockMultiAppUtilsStatus::preferredIndexMap_[BUNDLE_NAME] = 2;
    processor->FilterClonesByPreferredIndex(dialogAppInfos, 0);

    ASSERT_EQ(dialogAppInfos.size(), 1);
    EXPECT_EQ(dialogAppInfos.front().appIndex, 2);
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_010 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: FilterClonesByPreferredIndex
 * SubFunction: NA
 * FunctionPoints: ImplicitStartProcessor FilterClonesByPreferredIndex
 * EnvConditions: NA
 * CaseDescription: Same bundle but different abilities (different abilityName or moduleName)
 *                 → multiple triples detected → skip preferred clone filter entirely.
 */
HWTEST_F(ImplicitStartProcessorTest, FilterClonesByPreferredIndex_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_011 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    std::vector<DialogAppInfo> dialogAppInfos;
    DialogAppInfo info1;
    info1.bundleName = "bundleA";
    info1.moduleName = "module1";
    info1.abilityName = "abilityA";
    info1.appIndex = 1;
    DialogAppInfo info2;
    info2.bundleName = "bundleA";
    info2.moduleName = "module1";
    info2.abilityName = "abilityA";
    info2.appIndex = 2;
    DialogAppInfo info3;
    info3.bundleName = "bundleA";
    info3.moduleName = "module1";
    info3.abilityName = "abilityB";
    info3.appIndex = 1;
    DialogAppInfo info4;
    info4.bundleName = "bundleA";
    info4.moduleName = "module2";
    info4.abilityName = "abilityA";
    info4.appIndex = 1;
    dialogAppInfos.emplace_back(info1);
    dialogAppInfos.emplace_back(info2);
    dialogAppInfos.emplace_back(info3);
    dialogAppInfos.emplace_back(info4);

    MockMultiAppUtilsStatus::preferredIndexMap_["bundleA"] = 1;
    processor->FilterClonesByPreferredIndex(dialogAppInfos, 0);

    EXPECT_EQ(dialogAppInfos.size(), 4);
    TAG_LOGI(AAFwkTag::TEST, "FilterClonesByPreferredIndex_011 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: IsExistDefaultApp
 * CaseDescription: Verify IsExistDefaultApp returns true and outputs correct ability info.
 */
HWTEST_F(ImplicitStartProcessorTest, IsExistDefaultApp_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_002 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    MockBundleMgrHelperStatus::returnNullDefaultApp_ = false;
    MockBundleMgrHelperStatus::getDefaultAppRet_ = ERR_OK;
    AbilityInfo abilityInfo;
    abilityInfo.bundleName = BUNDLE_NAME;
    abilityInfo.appIndex = 2;
    MockBundleMgrHelperStatus::defaultBundleInfo_.abilityInfos.push_back(abilityInfo);

    bool result = processor->IsExistDefaultApp(0, ".pdf");
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_002 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: IsExistDefaultApp
 * CaseDescription: Verify IsExistDefaultApp returns true and outputs correct extension info.
 */
HWTEST_F(ImplicitStartProcessorTest, IsExistDefaultApp_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_003 start");
    auto processor = std::make_shared<ImplicitStartProcessor>();
    MockBundleMgrHelperStatus::returnNullDefaultApp_ = false;
    MockBundleMgrHelperStatus::getDefaultAppRet_ = ERR_OK;
    ExtensionAbilityInfo extensionInfo;
    extensionInfo.bundleName = BUNDLE_NAME;
    extensionInfo.appIndex = 3;
    MockBundleMgrHelperStatus::defaultBundleInfo_.extensionInfos.push_back(extensionInfo);

    bool result = processor->IsExistDefaultApp(0, ".pdf");
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "IsExistDefaultApp_003 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: APP_LINK + DEEP_LINK → DEEP_LINK removed, APP_LINK kept.
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_001 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info1;
    info1.name = "app_link_ability";
    info1.linkType = AppExecFwk::LinkType::APP_LINK;
    AbilityInfo info2;
    info2.name = "deep_link_ability";
    info2.linkType = AppExecFwk::LinkType::DEEP_LINK;
    abilityInfos.push_back(info1);
    abilityInfos.push_back(info2);

    AbilityRequest request;
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    ASSERT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().linkType, AppExecFwk::LinkType::APP_LINK);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: APP_LINK + DEFAULT_APP → DEFAULT_APP removed, APP_LINK kept.
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_002 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info1;
    info1.name = "app_link_ability";
    info1.linkType = AppExecFwk::LinkType::APP_LINK;
    AbilityInfo info2;
    info2.name = "default_app_ability";
    info2.linkType = AppExecFwk::LinkType::DEFAULT_APP;
    abilityInfos.push_back(info1);
    abilityInfos.push_back(info2);

    AbilityRequest request;
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    ASSERT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().linkType, AppExecFwk::LinkType::APP_LINK);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_002 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: Only DEFAULT_APP (no APP_LINK) → DEFAULT_APP kept (not deleted).
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_003 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info1;
    info1.name = "default_app_ability";
    info1.linkType = AppExecFwk::LinkType::DEFAULT_APP;
    AbilityInfo info2;
    info2.name = "deep_link_ability";
    info2.linkType = AppExecFwk::LinkType::DEEP_LINK;
    abilityInfos.push_back(info1);
    abilityInfos.push_back(info2);

    AbilityRequest request;
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    ASSERT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().linkType, AppExecFwk::LinkType::DEFAULT_APP);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_003 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: Empty input → no-op.
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_004 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityRequest request;
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    EXPECT_EQ(abilityInfos.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_004 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: preferDefaultBrowser=true + https scheme + APP_LINK present → only
 *                  DEFAULT_APP kept, APP_LINK/DEEP_LINK removed.
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_005 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info1;
    info1.name = "default_app_ability";
    info1.linkType = AppExecFwk::LinkType::DEFAULT_APP;
    AbilityInfo info2;
    info2.name = "app_link_ability";
    info2.linkType = AppExecFwk::LinkType::APP_LINK;
    AbilityInfo info3;
    info3.name = "deep_link_ability";
    info3.linkType = AppExecFwk::LinkType::DEEP_LINK;
    abilityInfos.push_back(info1);
    abilityInfos.push_back(info2);
    abilityInfos.push_back(info3);

    AbilityRequest request;
    request.want.SetUri("https://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    ASSERT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().linkType, AppExecFwk::LinkType::DEFAULT_APP);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_005 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ProcessLinkType
 * CaseDescription: preferDefaultBrowser=true but scheme is NOT http/https → fast-path
 *                  must NOT fire; normal filter keeps APP_LINK, drops DEFAULT_APP.
 */
HWTEST_F(ImplicitStartProcessorTest, ProcessLinkType_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_006 start");
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info1;
    info1.name = "default_app_ability";
    info1.linkType = AppExecFwk::LinkType::DEFAULT_APP;
    AbilityInfo info2;
    info2.name = "app_link_ability";
    info2.linkType = AppExecFwk::LinkType::APP_LINK;
    abilityInfos.push_back(info1);
    abilityInfos.push_back(info2);

    AbilityRequest request;
    request.want.SetUri("mailto:test@example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    // scheme is mailto (non-web) → guarantee: fast-path skipped, normal flow
    ImplicitStartProcessor::ProcessLinkType(abilityInfos, request);
    ASSERT_EQ(abilityInfos.size(), 1);
    EXPECT_EQ(abilityInfos.front().linkType, AppExecFwk::LinkType::APP_LINK);
    TAG_LOGI(AAFwkTag::TEST, "ProcessLinkType_006 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: preferDefaultBrowser=true + defaultAppExist=true + http scheme → true.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_001 start");
    AbilityRequest request;
    request.want.SetUri("http://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    EXPECT_TRUE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, true));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: preferDefaultBrowser=true + defaultAppExist=true + https scheme → true.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_002 start");
    AbilityRequest request;
    request.want.SetUri("https://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    EXPECT_TRUE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, true));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_002 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: preferDefaultBrowser=false → false even with default app and https scheme.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_003 start");
    AbilityRequest request;
    request.want.SetUri("https://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(false);
    EXPECT_FALSE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, true));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_003 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: defaultAppExist=false → false even with preferDefaultBrowser=true and https scheme.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_004 start");
    AbilityRequest request;
    request.want.SetUri("https://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    EXPECT_FALSE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, false));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_004 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: non-web scheme (ftp) → false even with preferDefaultBrowser=true and default app.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_005 start");
    AbilityRequest request;
    request.want.SetUri("ftp://www.example.com");
    request.startOptions.SetPreferDefaultBrowser(true);
    EXPECT_FALSE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, true));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_005 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: ShouldPreferDefaultBrowser
 * CaseDescription: empty URI (no scheme) → false even with preferDefaultBrowser=true and default app.
 */
HWTEST_F(ImplicitStartProcessorTest, ShouldPreferDefaultBrowser_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_006 start");
    AbilityRequest request;
    request.startOptions.SetPreferDefaultBrowser(true);
    EXPECT_FALSE(ImplicitStartProcessor::ShouldPreferDefaultBrowser(request, true));
    TAG_LOGI(AAFwkTag::TEST, "ShouldPreferDefaultBrowser_006 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: GenerateAbilityRequestByAction
 * FunctionPoints: showDefaultPicker=true retains all candidates for the selector
 * EnvConditions: default app exists; two candidates (one is the default)
 * CaseDescription: When the caller sets showDefaultPicker=true, all candidates should be
 *                  retained for the selector.
 */
HWTEST_F(ImplicitStartProcessorTest, GenerateAbilityRequestByAction_ShowDefaultPickerTrue_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "GenerateAbilityRequestByAction_ShowDefaultPickerTrue_001 start");
    // a default app exists for this type
    AbilityInfo defaultAbility;
    defaultAbility.bundleName = DEFAULT_BUNDLE;
    defaultAbility.appIndex = 0;
    BundleInfo defaultBundleInfo;
    defaultBundleInfo.abilityInfos.push_back(defaultAbility);
    MockBundleMgrHelperStatus::returnNullDefaultApp_ = false;
    MockBundleMgrHelperStatus::getDefaultAppRet_ = ERR_OK;
    MockBundleMgrHelperStatus::defaultBundleInfo_ = defaultBundleInfo;

    // two candidates match the implicit query: the default app and an alternative
    AbilityInfo info1;
    info1.bundleName = DEFAULT_BUNDLE;
    info1.appIndex = 0;
    info1.name = "MainAbility1";
    AbilityInfo info2;
    info2.bundleName = OTHER_BUNDLE;
    info2.appIndex = 0;
    info2.name = "MainAbility2";
    MockBundleMgrHelperStatus::implicitQueryInfosRet_ = true;
    MockBundleMgrHelperStatus::queryAbilityInfos_ = { info1, info2 };

    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    request.want.SetAction("ohos.want.action.viewData");
    request.want.SetParam(SHOW_DEFAULT_PICKER_FLAG, true);
    int32_t userId = 0;
    std::vector<DialogAppInfo> dialogAppInfos;
    GenerateRequestParam genReqParam;
    auto ret = processor->GenerateAbilityRequestByAction(userId, request, dialogAppInfos, genReqParam);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(dialogAppInfos.size(), 2);
    TAG_LOGI(AAFwkTag::TEST, "GenerateAbilityRequestByAction_ShowDefaultPickerTrue_001 end");
}

/*
 * Feature: ImplicitStartProcessor
 * Function: GenerateAbilityRequestByAction
 * FunctionPoints: default open (no showDefaultPicker) retains all candidates
 * EnvConditions: default app exists; two candidates (one is the default)
 * CaseDescription: Without showDefaultPicker, all candidates are retained for the selector;
 *                  multiple apps matched → no preferred clone filtering.
 */
HWTEST_F(ImplicitStartProcessorTest, GenerateAbilityRequestByAction_DefaultOpen_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "GenerateAbilityRequestByAction_DefaultOpen_001 start");
    AbilityInfo defaultAbility;
    defaultAbility.bundleName = DEFAULT_BUNDLE;
    defaultAbility.appIndex = 0;
    BundleInfo defaultBundleInfo;
    defaultBundleInfo.abilityInfos.push_back(defaultAbility);
    MockBundleMgrHelperStatus::returnNullDefaultApp_ = false;
    MockBundleMgrHelperStatus::getDefaultAppRet_ = ERR_OK;
    MockBundleMgrHelperStatus::defaultBundleInfo_ = defaultBundleInfo;

    AbilityInfo info1;
    info1.bundleName = DEFAULT_BUNDLE;
    info1.appIndex = 0;
    info1.name = "MainAbility1";
    AbilityInfo info2;
    info2.bundleName = OTHER_BUNDLE;
    info2.appIndex = 0;
    info2.name = "MainAbility2";
    MockBundleMgrHelperStatus::implicitQueryInfosRet_ = true;
    MockBundleMgrHelperStatus::queryAbilityInfos_ = { info1, info2 };

    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    request.want.SetAction("ohos.want.action.viewData");
    int32_t userId = 0;
    std::vector<DialogAppInfo> dialogAppInfos;
    GenerateRequestParam genReqParam;
    auto ret = processor->GenerateAbilityRequestByAction(userId, request, dialogAppInfos, genReqParam);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(dialogAppInfos.size(), 2);
    TAG_LOGI(AAFwkTag::TEST, "GenerateAbilityRequestByAction_DefaultOpen_001 end");
}
namespace {
int32_t RunImplicitStartWithCandidates(const std::vector<AppExecFwk::AbilityInfo> &candidates,
    uint32_t specifyTokenId,
    const std::vector<AppExecFwk::AbilityInfo> &moreHapListCandidates = {},
    int32_t candidateStaticCfgPermissionResult = AppExecFwk::Constants::PERMISSION_GRANTED)
{
    MockBundleMgrHelperStatus::implicitQueryInfosRet_ = true;
    MockBundleMgrHelperStatus::queryAbilityInfos_ = candidates;
    MockBundleMgrHelperStatus::implicitQueryCallCount_ = 0;
    MockBundleMgrHelperStatus::queryMoreHapListEnabled_ = !moreHapListCandidates.empty();
    MockBundleMgrHelperStatus::queryMoreHapListInfos_ = moreHapListCandidates;
    // The permission family pins the PC selector layout: the "more apps" wildcard
    // re-query and the second invisible-ability gate only run when the selector dialog
    // is not in the default (phone) position.
    MockAppUtilsStatus::isSelectorDialogDefaultPossion_ = false;
    PermissionVerification::verifyBackgroundCallPermissionRet_ = true;
    PermissionVerification::verifyCallingPermissionCount_ = 0;
    PermissionVerification::isSaCallByTokenIdRet_ = false;
    AbilityManagerService::candidateStaticCfgPermissionResult_ = candidateStaticCfgPermissionResult;
    AbilityManagerService::candidateStaticCfgPermissionCount_ = 0;
    AbilityManagerService::lastCandidateStaticCfgTokenId_ = 0;
    AbilityManagerService::startAbilityInnerCount_ = 0;
    AbilityManagerService::lastStartAbilityInnerBundleName_.clear();
    AbilityManagerService::lastStartAbilityInnerAbilityName_.clear();
    auto processor = std::make_shared<ImplicitStartProcessor>();
    AbilityRequest request;
    request.want.SetAction("ohos.want.action.sendData");
    request.specifyTokenId = specifyTokenId;
    return processor->ImplicitStartAbility(request, 100,
        AbilityWindowConfiguration::MULTI_WINDOW_DISPLAY_UNDEFINED, "", false);
}

void ExpectGateCalledWith(uint32_t specifyTokenId, int32_t expectedCount = 1)
{
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, expectedCount);
    EXPECT_EQ(PermissionVerification::lastPermissionName_,
        PermissionConstants::PERMISSION_START_INVISIBLE_ABILITY);
    EXPECT_EQ(PermissionVerification::lastSpecifyTokenId_, specifyTokenId);
}

AppExecFwk::AbilityInfo MakeCandidateInfo(const std::string &bundleName, bool visible, uint32_t accessTokenId = 0)
{
    AppExecFwk::AbilityInfo info;
    info.bundleName = bundleName;
    info.name = "MainAbility";
    info.visible = visible;
    info.applicationInfo.accessTokenId = accessTokenId;
    return info;
}
}

/**
 * @tc.name: ImplicitStartAbility_Permission_001
 * @tc.desc: single invisible candidate without permission is erased on the primary list and
 *           on the PC "more apps" re-query, and the empty list falls through to the
 *           no-candidate dialog path
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_001 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", false) }, 1);
    // The erased-to-empty list flows to the no-candidate dialog path, not a permission failure.
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    // The PC "more apps" re-query echoes the invisible candidate, so the gate filters both
    // lists and the permission is verified once per list.
    ExpectGateCalledWith(1, 2);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_001 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_002
 * @tc.desc: single invisible candidate with permission is allowed
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_002 start");
    PermissionVerification::verifyCallingPermissionRet_ = true;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", false) }, 1);
    ExpectGateCalledWith(1);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_002 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_003
 * @tc.desc: single visible candidate without permission is allowed (check only guards invisible)
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_003 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", true) }, 1);
    // Permission is verified once up front; a visible candidate is never erased.
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, 1);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_003 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_004
 * @tc.desc: no specifyTokenId skips the invisible-ability permission check
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_004 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", false) }, 0);
    // No specifyTokenId short-circuits the gate before the permission call.
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, 0);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_004 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_005
 * @tc.desc: all invisible candidates without permission are erased on the primary list and
 *           on the PC "more apps" re-query, and the empty list falls through to the
 *           no-candidate dialog path
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_005 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates(
        { MakeCandidateInfo("com.test.implicit", false), MakeCandidateInfo("com.test.other", false) }, 1);
    // The erased-to-empty list flows to the no-candidate dialog path, not a permission failure.
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    // The PC "more apps" re-query echoes both invisible candidates, so the gate filters both
    // lists; the permission is verified once per list regardless of candidate count.
    ExpectGateCalledWith(1, 2);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_005 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_006
 * @tc.desc: invisible candidates are erased while visible candidates remain startable
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_006 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates(
        { MakeCandidateInfo("com.test.implicit", false), MakeCandidateInfo("com.test.other", true) }, 1);
    ExpectGateCalledWith(1);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    // The surviving visible candidate is the one finally started.
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 1);
    EXPECT_EQ(AbilityManagerService::lastStartAbilityInnerBundleName_, "com.test.other");
    EXPECT_EQ(AbilityManagerService::lastStartAbilityInnerAbilityName_, "MainAbility");
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_006 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_007
 * @tc.desc: empty candidate list with specifyTokenId skips the gate instead of being rejected
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_007 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({}, 1);
    // Guards the !dialogAppInfos.empty() design: a legitimately empty candidate list flows to
    // the no-candidate dialog path, never a permission failure, and never triggers the gate.
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, 0);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_007 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_008
 * @tc.desc: multiple invisible candidates with permission are all kept startable
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_008 start");
    PermissionVerification::verifyCallingPermissionRet_ = true;
    auto ret = RunImplicitStartWithCandidates(
        { MakeCandidateInfo("com.test.implicit", false), MakeCandidateInfo("com.test.other", false) }, 1);
    // Permission granted (verified once): no candidate is erased, so the start is not rejected.
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, 1);
    EXPECT_EQ(PermissionVerification::lastPermissionName_,
        PermissionConstants::PERMISSION_START_INVISIBLE_ABILITY);
    EXPECT_EQ(PermissionVerification::lastSpecifyTokenId_, 1);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_008 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_009
 * @tc.desc: on PC, a visible candidate from the "more apps" re-query survives the
 *           invisible-ability gate and the list reaches the PC selector
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_009 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", false) }, 1,
        { MakeCandidateInfo("com.test.visible", true) });
    // The invisible primary candidate is erased; the visible "more apps" candidate survives
    // the gate, so the non-empty list reaches the PC selector start instead of the tips dialog.
    EXPECT_EQ(ret, ERR_OK);
    ExpectGateCalledWith(1, 2);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_009 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_010
 * @tc.desc: on PC, a caller holding the permission keeps invisible "more apps" candidates
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_010, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_010 start");
    PermissionVerification::verifyCallingPermissionRet_ = true;
    auto ret = RunImplicitStartWithCandidates({}, 1, { MakeCandidateInfo("com.test.implicit", false) });
    // The empty primary list reaches the "more apps" re-query; the permission is granted, so
    // the invisible candidate is kept and the PC selector start proceeds.
    EXPECT_EQ(ret, ERR_OK);
    ExpectGateCalledWith(1);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_010 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_011
 * @tc.desc: on PC, a start without specifyTokenId skips the invisible-ability gate on both
 *           the primary list and the "more apps" re-query (baseline: the selector may show
 *           invisible apps; the final start is still guarded by the caller permission check)
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_011 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({}, 0, { MakeCandidateInfo("com.test.implicit", false) });
    // No specifyTokenId: both gates are skipped, no permission verification happens, and the
    // invisible "more apps" candidate is shown in the PC selector (documented baseline).
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(PermissionVerification::verifyCallingPermissionCount_, 0);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_011 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_012
 * @tc.desc: an invisible candidate of the proxied app itself is exempt from erasure
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_012, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_012 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({
        MakeCandidateInfo("com.test.implicit", false),
        MakeCandidateInfo("com.test.self", false, 1)
    }, 1);
    // The candidate whose accessTokenId equals specifyTokenId mirrors the downstream
    // JudgeStartInvisibleAbility same-token exemption: it is kept and finally started.
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    ExpectGateCalledWith(1);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 1);
    EXPECT_EQ(AbilityManagerService::lastStartAbilityInnerBundleName_, "com.test.self");
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_012 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_013
 * @tc.desc: a different accessTokenId (e.g. another clone instance) is not exempt
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_013, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_013 start");
    PermissionVerification::verifyCallingPermissionRet_ = false;
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.clone", false, 2) }, 1);
    // Only exact token equality is exempt: a same-bundle/different-token candidate is still
    // erased on both the primary list and the PC "more apps" re-query.
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    ExpectGateCalledWith(1, 2);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_013 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_014
 * @tc.desc: a visible candidate whose static config is denied to the proxied application is erased
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_014, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_014 start");
    // The result is passed to the helper: it resets every piece of mock state, so a value set
    // before the call would be overwritten with PERMISSION_GRANTED.
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", true, 2) }, 1, {},
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    // The check is evaluated against the application on whose behalf the start is performed, and
    // runs on the primary list and on the PC "more apps" re-query.
    EXPECT_EQ(AbilityManagerService::candidateStaticCfgPermissionCount_, 2);
    EXPECT_EQ(AbilityManagerService::lastCandidateStaticCfgTokenId_, 1);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_014 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_015
 * @tc.desc: a candidate allowed by the static config check is kept and finally started
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_015, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_015 start");
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", true, 2) }, 1);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_EQ(AbilityManagerService::candidateStaticCfgPermissionCount_, 1);
    EXPECT_EQ(AbilityManagerService::lastCandidateStaticCfgTokenId_, 1);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 1);
    EXPECT_EQ(AbilityManagerService::lastStartAbilityInnerBundleName_, "com.test.implicit");
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_015 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_016
 * @tc.desc: a candidate of the proxied application itself is exempt from the static config erasure
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_016, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_016 start");
    // A denied result makes the exemption observable: the candidate is kept although the check
    // would deny it, because the check is never called for the proxied application itself.
    auto ret = RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.self", true, 1) }, 1, {},
        AppExecFwk::Constants::PERMISSION_NOT_GRANTED);
    EXPECT_NE(ret, CHECK_PERMISSION_FAILED);
    EXPECT_EQ(AbilityManagerService::candidateStaticCfgPermissionCount_, 0);
    EXPECT_EQ(AbilityManagerService::startAbilityInnerCount_, 1);
    EXPECT_EQ(AbilityManagerService::lastStartAbilityInnerBundleName_, "com.test.self");
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_016 end");
}

/**
 * @tc.name: ImplicitStartAbility_Permission_017
 * @tc.desc: the static config fields are only requested from BMS when the start is performed on behalf
 *           of another application
 */
HWTEST_F(ImplicitStartProcessorTest, ImplicitStartAbility_Permission_017, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_017 start");
    constexpr int32_t proxyFlags = static_cast<int32_t>(AppExecFwk::AbilityInfoFlag::GET_ABILITY_INFO_WITH_PERMISSION) |
        static_cast<int32_t>(AppExecFwk::AbilityInfoFlag::GET_ABILITY_INFO_WITH_SKILL);
    RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", true, 2) }, 1);
    EXPECT_EQ(MockBundleMgrHelperStatus::lastImplicitQueryFlags_ & proxyFlags, proxyFlags);

    RunImplicitStartWithCandidates({ MakeCandidateInfo("com.test.implicit", true, 2) }, 0);
    EXPECT_EQ(MockBundleMgrHelperStatus::lastImplicitQueryFlags_ & proxyFlags, 0);
    TAG_LOGI(AAFwkTag::TEST, "ImplicitStartAbility_Permission_017 end");
}
}  // namespace AAFwk
}  // namespace OHOS
