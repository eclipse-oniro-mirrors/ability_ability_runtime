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

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ability_manager_errors.h"
#include "array_wrapper.h"
#include "extract_insight_intent_profile.h"
#include "insight_intent_execute_param.h"
#include "insight_intent_param_parser.h"
#include "integer_wrapper.h"
#include "string_wrapper.h"
#include "want.h"
#include "want_params.h"
#include "want_params_wrapper.h"

using namespace testing;
using namespace OHOS;
using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;

namespace {
constexpr int32_t TEST_CALLER_USER_ID = 100;
constexpr int32_t TEST_OTHER_USER_ID = 101;
constexpr int32_t TEST_OPTION_FLAGS = 7;

ExtractInsightIntentGenericInfo MakeBgUiAbilityCandidate(const std::string &bundle,
    const std::string &module, const std::string &intentName, const std::string &ability)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY;
    info.set<InsightIntentEntryInfo>();
    auto &entry = info.get<InsightIntentEntryInfo>();
    entry.abilityName = ability;
    entry.executeMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    return info;
}

ExtractInsightIntentGenericInfo MakeFgUiAbilityCandidate(const std::string &bundle,
    const std::string &module, const std::string &intentName, const std::string &ability)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY;
    info.set<InsightIntentEntryInfo>();
    auto &entry = info.get<InsightIntentEntryInfo>();
    entry.abilityName = ability;
    entry.executeMode = {AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND};
    return info;
}

ExtractInsightIntentGenericInfo MakeMultiModeEntryCandidate(const std::string &bundle,
    const std::string &module, const std::string &intentName, const std::string &ability,
    const std::vector<AppExecFwk::ExecuteMode> &modes)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY;
    info.set<InsightIntentEntryInfo>();
    auto &entry = info.get<InsightIntentEntryInfo>();
    entry.abilityName = ability;
    entry.executeMode = modes;
    return info;
}
} // namespace

class InsightIntentParamParserTest : public Test {};

HWTEST_F(InsightIntentParamParserTest, Build_EmptyBundleName_ReturnsInvalidValue, TestSize.Level1)
{
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("", "sampleInsight", wantParam, {}, 0, out);
    EXPECT_NE(ret, 0);
}

HWTEST_F(InsightIntentParamParserTest, Build_EmptyIntentName_ReturnsInvalidValue, TestSize.Level1)
{
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "", wantParam, {}, 0, out);
    EXPECT_NE(ret, 0);
}

HWTEST_F(InsightIntentParamParserTest, Build_NoCandidate_ReturnsInvalidValue, TestSize.Level1)
{
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "sampleInsight", wantParam, {}, 0, out);
    EXPECT_NE(ret, 0);
}

HWTEST_F(InsightIntentParamParserTest, Build_AllFgCandidates_ReturnsInvalidValue, TestSize.Level1)
{
    std::vector<ExtractInsightIntentGenericInfo> candidates = {
        MakeFgUiAbilityCandidate("bundle", "entry", "sampleInsight", "MainAbility"),
    };
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "sampleInsight", wantParam, candidates, 0, out);
    EXPECT_NE(ret, 0);
}

HWTEST_F(InsightIntentParamParserTest, Build_SingleBgUiAbilityCandidate_ReturnsParam, TestSize.Level1)
{
    const std::string expectedModule = "entry";
    const std::string expectedAbility = "BgAbility";
    std::vector<ExtractInsightIntentGenericInfo> candidates = {
        MakeBgUiAbilityCandidate("bundle", expectedModule, "sampleInsight", expectedAbility),
    };
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "sampleInsight", wantParam, candidates, 0, out);
    EXPECT_EQ(ret, 0);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->moduleName_, expectedModule);
    EXPECT_EQ(out.param->abilityName_, expectedAbility);
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
    EXPECT_FALSE(out.ignoreAbilityName);
    EXPECT_FALSE(out.openLinkExecuteFlag);
}

HWTEST_F(InsightIntentParamParserTest, Build_FunctionManagerToolCallId_CleansMetadata, TestSize.Level1)
{
    std::vector<ExtractInsightIntentGenericInfo> candidates = {
        MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility"),
    };
    WantParams wantParam;
    wantParam.SetParam(OHOS::AppExecFwk::INSIGHT_INTENT_TOOL_CALL_ID, String::Box("tc-fm"));
    wantParam.SetParam("toolCallId", String::Box("business-value"));
    wantParam.SetParam("city", String::Box("Shanghai"));
    wantParam.SetParam(OHOS::AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_ID, String::Box("caller-supplied"));

    // Match the InsightIntent metadata cleanup performed by PrepareFunctionCallParam.
    Want cleanedWant;
    cleanedWant.SetParams(wantParam);
    ASSERT_TRUE(OHOS::AppExecFwk::InsightIntentExecuteParam::RemoveInsightIntent(cleanedWant));
    EXPECT_FALSE(cleanedWant.HasParameter(OHOS::AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_ID));
    EXPECT_FALSE(cleanedWant.HasParameter(OHOS::AppExecFwk::INSIGHT_INTENT_TOOL_CALL_ID));
    EXPECT_EQ(wantParam.GetStringParam(OHOS::AppExecFwk::INSIGHT_INTENT_TOOL_CALL_ID), "tc-fm");

    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;
    ASSERT_EQ(parser.Build("bundle", "sampleInsight", cleanedWant.GetParams(), candidates, 0, out), 0);
    ASSERT_NE(out.param, nullptr);
    ASSERT_NE(out.param->insightIntentParam_, nullptr);
    EXPECT_TRUE(out.param->toolCallId_.empty());
    EXPECT_FALSE(out.param->insightIntentParam_->HasParam(OHOS::AppExecFwk::INSIGHT_INTENT_TOOL_CALL_ID));
    EXPECT_EQ(out.param->insightIntentParam_->GetStringParam("toolCallId"), "business-value");
    EXPECT_EQ(out.param->insightIntentParam_->GetStringParam("city"), "Shanghai");
}

HWTEST_F(InsightIntentParamParserTest, Build_MultiModeEntryWithBg_PrefersBg, TestSize.Level1)
{
    std::vector<ExtractInsightIntentGenericInfo> candidates = {
        MakeMultiModeEntryCandidate("bundle", "entry", "sampleInsight", "MainAbility",
            {AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND}),
    };
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "sampleInsight", wantParam, candidates, 0, out);
    EXPECT_EQ(ret, 0);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_MultiModeEntryWithoutBg_FallsBackToFront, TestSize.Level1)
{
    std::vector<ExtractInsightIntentGenericInfo> candidates = {
        MakeMultiModeEntryCandidate("bundle", "entry", "sampleInsight", "MainAbility",
            {AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND, AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY}),
    };
    InsightIntentParamParser parser;
    WantParams wantParam;
    InsightIntentParamParser::ParseResult out;
    auto ret = parser.Build("bundle", "sampleInsight", wantParam, candidates, 0, out);
    EXPECT_EQ(ret, 0);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
}

namespace {
ExtractInsightIntentGenericInfo MakePageCandidate(const std::string &bundle, const std::string &module,
    const std::string &intentName, const std::string &ability)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_PAGE;
    info.set<InsightIntentPageInfo>();
    auto &page = info.get<InsightIntentPageInfo>();
    page.uiAbility = ability;
    page.pagePath = "pages/Index";
    return info;
}

ExtractInsightIntentGenericInfo MakeFunctionCandidate(const std::string &bundle, const std::string &module,
    const std::string &intentName)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_FUNCTION;
    info.set<InsightIntentFunctionInfo>();
    auto &function = info.get<InsightIntentFunctionInfo>();
    function.functionName = intentName;
    return info;
}

ExtractInsightIntentGenericInfo MakeLinkCandidate(const std::string &bundle, const std::string &module,
    const std::string &intentName)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_LINK;
    info.set<InsightIntentLinkInfo>();
    auto &link = info.get<InsightIntentLinkInfo>();
    link.uri = "https://example.test";
    return info;
}

ExtractInsightIntentGenericInfo MakeFormCandidate(const std::string &bundle, const std::string &module,
    const std::string &intentName)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_FORM;
    info.set<InsightIntentFormInfo>();
    info.get<InsightIntentFormInfo>().abilityName = "FormAbility";
    return info;
}

WantParams WrapOptions(const WantParams &options)
{
    WantParams wantParams;
    wantParams.SetParam("ohos.insightIntent.options", WantParamWrapper::Box(options));
    return wantParams;
}
} // namespace

HWTEST_F(InsightIntentParamParserTest, Build_OptionsOverrideAllFields_001, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams options;
    options.SetParam("moduleName", String::Box("optionModule"));
    options.SetParam("abilityName", String::Box("OptionAbility"));
    options.SetParam("executeMode", String::Box("foreground"));
    sptr<IArray> uris = sptr<Array>::MakeSptr(2, g_IID_IString);
    ASSERT_NE(uris, nullptr);
    uris->Set(0, String::Box("uri://first"));
    uris->Set(1, String::Box("uri://second"));
    options.SetParam("uris", uris);
    options.SetParam("flags", Integer::Box(TEST_OPTION_FLAGS));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->moduleName_, "optionModule");
    EXPECT_EQ(out.param->abilityName_, "OptionAbility");
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
    ASSERT_EQ(out.param->uris_.size(), 2U);
    EXPECT_EQ(out.param->uris_[0], "uri://first");
    EXPECT_EQ(out.param->uris_[1], "uri://second");
    EXPECT_EQ(out.param->flags_, TEST_OPTION_FLAGS);
    EXPECT_EQ(out.param->userId_, TEST_CALLER_USER_ID);
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsExecuteModeAliases_002, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    const std::vector<std::pair<std::string, int32_t>> cases = {
        {"foreground", AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND},
        {"background", AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND},
        {"uiextension", AppExecFwk::ExecuteMode::UI_EXTENSION_ABILITY},
        {"serviceextension", AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY},
        {"UI_ABILITY_FOREGROUND", AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND},
        {"UI_ABILITY_BACKGROUND", AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND},
        {"UI_EXTENSION_ABILITY", AppExecFwk::ExecuteMode::UI_EXTENSION_ABILITY},
        {"SERVICE_EXTENSION_ABILITY", AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY},
    };
    for (const auto &item : cases) {
        WantParams options;
        options.SetParam("executeMode", String::Box(item.first));
        InsightIntentParamParser parser;
        InsightIntentParamParser::ParseResult out;
        auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);
        EXPECT_EQ(ret, ERR_OK);
        ASSERT_NE(out.param, nullptr);
        EXPECT_EQ(out.param->executeMode_, item.second) << "mode=" << item.first;
    }
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsUnknownModeFallsBack_003, TestSize.Level1)
{
    auto candidate = MakeMultiModeEntryCandidate("bundle", "entry", "sampleInsight", "BgAbility",
        {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND});
    WantParams options;
    options.SetParam("executeMode", String::Box("unknown-mode"));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsEmptyStringsFallback_004, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams options;
    options.SetParam("moduleName", String::Box(""));
    options.SetParam("abilityName", String::Box(""));
    options.SetParam("executeMode", String::Box(""));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->moduleName_, "entry");
    EXPECT_EQ(out.param->abilityName_, "BgAbility");
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsInvalidUrisIgnored_005, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams stringUriOptions;
    stringUriOptions.SetParam("uris", String::Box("not-an-array"));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;
    EXPECT_EQ(parser.Build("bundle", "sampleInsight", WrapOptions(stringUriOptions), {candidate},
        TEST_CALLER_USER_ID, out), ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.param->uris_.empty());

    WantParams emptyArrayOptions;
    sptr<IArray> emptyUris = sptr<Array>::MakeSptr(0, g_IID_IString);
    emptyArrayOptions.SetParam("uris", emptyUris);
    out = InsightIntentParamParser::ParseResult();
    EXPECT_EQ(parser.Build("bundle", "sampleInsight", WrapOptions(emptyArrayOptions), {candidate},
        TEST_CALLER_USER_ID, out), ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.param->uris_.empty());
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsNonStringArrayIgnored_006, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams options;
    sptr<IArray> intUris = sptr<Array>::MakeSptr(1, g_IID_IInteger);
    ASSERT_NE(intUris, nullptr);
    intUris->Set(0, Integer::Box(1));
    options.SetParam("uris", intUris);
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.param->uris_.empty());
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsFlagsMissingDefaultZero_007, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->flags_, 0);
}

HWTEST_F(InsightIntentParamParserTest, Build_LinkCandidateFlags_008, TestSize.Level1)
{
    auto candidate = MakeLinkCandidate("bundle", "entry", "OpenLink");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "OpenLink", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.ignoreAbilityName);
    EXPECT_TRUE(out.openLinkExecuteFlag);
    EXPECT_TRUE(out.param->abilityName_.empty());
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_PageCandidateUsesUiAbility_009, TestSize.Level1)
{
    auto candidate = MakePageCandidate("bundle", "entry", "OpenPage", "PageAbility");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "OpenPage", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.ignoreAbilityName);
    EXPECT_FALSE(out.openLinkExecuteFlag);
    EXPECT_EQ(out.param->abilityName_, "PageAbility");
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_FunctionCandidateUsesBackgroundMode_010, TestSize.Level1)
{
    auto candidate = MakeFunctionCandidate("bundle", "entry", "RunFunction");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "RunFunction", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_TRUE(out.ignoreAbilityName);
    EXPECT_FALSE(out.openLinkExecuteFlag);
    EXPECT_TRUE(out.param->abilityName_.empty());
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_FormCandidateDropped_011, TestSize.Level1)
{
    auto candidate = MakeFormCandidate("bundle", "entry", "OpenForm");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "OpenForm", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_NE(ret, ERR_OK);
    EXPECT_EQ(out.param, nullptr);
}

HWTEST_F(InsightIntentParamParserTest, Build_UiExtensionOnlyEntryDropped_012, TestSize.Level1)
{
    auto candidate = MakeMultiModeEntryCandidate("bundle", "entry", "entryIntent", "ExtAbility",
        {AppExecFwk::ExecuteMode::UI_EXTENSION_ABILITY});
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "entryIntent", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_NE(ret, ERR_OK);
    EXPECT_EQ(out.param, nullptr);
}

HWTEST_F(InsightIntentParamParserTest, Build_FgEntryAccepted_013, TestSize.Level1)
{
    auto candidate = MakeFgUiAbilityCandidate("bundle", "entry", "entryIntent", "FgAbility");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "entryIntent", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_FALSE(out.ignoreAbilityName);
    EXPECT_FALSE(out.openLinkExecuteFlag);
    EXPECT_EQ(out.param->abilityName_, "FgAbility");
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
}

HWTEST_F(InsightIntentParamParserTest, Build_ServiceExtensionEntryMode_014, TestSize.Level1)
{
    auto candidate = MakeMultiModeEntryCandidate("bundle", "entry", "entryIntent", "SvcAbility",
        {AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY});
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "entryIntent", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->executeMode_, AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY);
    EXPECT_EQ(out.param->abilityName_, "SvcAbility");
}

HWTEST_F(InsightIntentParamParserTest, Build_EntryWithoutExecuteModeDropped_015, TestSize.Level1)
{
    auto candidate = MakeMultiModeEntryCandidate("bundle", "entry", "entryIntent", "NoModeAbility", {});
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "entryIntent", WantParams(), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_NE(ret, ERR_OK);
    EXPECT_EQ(out.param, nullptr);
}

HWTEST_F(InsightIntentParamParserTest, Build_SortedCandidatesLastWins_016, TestSize.Level1)
{
    auto candidateA = MakeBgUiAbilityCandidate("bundle", "moduleA", "sampleInsight", "AbilityA");
    auto candidateB = MakeBgUiAbilityCandidate("bundle", "moduleB", "sampleInsight", "AbilityB");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WantParams(), {candidateB, candidateA},
        TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.matchedInfo.moduleName, "moduleB");
    EXPECT_EQ(out.param->moduleName_, "moduleB");
    EXPECT_EQ(out.param->abilityName_, "AbilityB");
}

HWTEST_F(InsightIntentParamParserTest, Build_SameModuleAbilitySorted_017, TestSize.Level1)
{
    auto candidateAlpha = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "AlphaAbility");
    auto candidateZeta = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "ZetaAbility");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WantParams(), {candidateZeta, candidateAlpha},
        TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->abilityName_, "ZetaAbility");
}

HWTEST_F(InsightIntentParamParserTest, Build_InvalidCandidatesFiltered_018, TestSize.Level1)
{
    auto invalidModule = MakeBgUiAbilityCandidate("bundle", "", "sampleInsight", "InvalidAbility");
    auto invalidIntent = MakeBgUiAbilityCandidate("bundle", "entry", "", "AnotherAbility");
    auto valid = MakeBgUiAbilityCandidate("bundle", "validModule", "sampleInsight", "ValidAbility");
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WantParams(), {invalidModule, invalidIntent, valid},
        TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.matchedInfo.moduleName, "validModule");
    EXPECT_EQ(out.param->abilityName_, "ValidAbility");
}

HWTEST_F(InsightIntentParamParserTest, Build_EntryAbilityOverride_019, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams options;
    options.SetParam("abilityName", String::Box("OverrideAbility"));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", WrapOptions(options), {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->abilityName_, "OverrideAbility");
}

HWTEST_F(InsightIntentParamParserTest, Build_OptionsWrongTypeIgnored_020, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams wantParam;
    wantParam.SetParam("ohos.insightIntent.options", String::Box("wrong-type"));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", wantParam, {candidate}, TEST_CALLER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->moduleName_, "entry");
    EXPECT_EQ(out.param->abilityName_, "BgAbility");
}

HWTEST_F(InsightIntentParamParserTest, Build_ResultCopiesCallerUserAndParams_021, TestSize.Level1)
{
    auto candidate = MakeBgUiAbilityCandidate("bundle", "entry", "sampleInsight", "BgAbility");
    WantParams wantParam;
    wantParam.SetParam("city", String::Box("Shanghai"));
    InsightIntentParamParser parser;
    InsightIntentParamParser::ParseResult out;

    auto ret = parser.Build("bundle", "sampleInsight", wantParam, {candidate}, TEST_OTHER_USER_ID, out);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(out.param, nullptr);
    EXPECT_EQ(out.param->bundleName_, "bundle");
    EXPECT_EQ(out.param->insightIntentName_, "sampleInsight");
    EXPECT_EQ(out.param->userId_, TEST_OTHER_USER_ID);
    EXPECT_EQ(out.param->displayId_, AppExecFwk::INVALID_DISPLAY_ID);
    ASSERT_NE(out.param->insightIntentParam_, nullptr);
    EXPECT_EQ(out.param->insightIntentParam_->GetStringParam("city"), "Shanghai");
}
