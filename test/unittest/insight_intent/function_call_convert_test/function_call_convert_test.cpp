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

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "extract_insight_intent_profile.h"
#include "function_call_convert.h"
#include "insight_intent_profile.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::CliTool;
using namespace OHOS::AbilityRuntime;

namespace {
InsightIntentInfo MakeConfigIntent(const std::string &bundle, const std::string &module,
    const std::string &intentName)
{
    InsightIntentInfo info;
    info.bundleName = bundle;
    info.moduleName = module;
    info.intentName = intentName;
    info.uiAbilityIntentInfo.abilityName = "MainAbility";
    return info;
}

ExtractInsightIntentInfo MakeLinkIntent(const std::string &bundle, const std::string &module,
    const std::string &intentName)
{
    ExtractInsightIntentInfo info;
    info.genericInfo.bundleName = bundle;
    info.genericInfo.moduleName = module;
    info.genericInfo.intentName = intentName;
    info.genericInfo.set<InsightIntentLinkInfo>();
    auto &link = info.genericInfo.get<InsightIntentLinkInfo>();
    link.uri = "example://test";
    link.parameters = R"({"type":"object"})";
    return info;
}

void SetLinkSchema(ExtractInsightIntentInfo &info, const std::string &schemaJson)
{
    auto &link = info.genericInfo.get<InsightIntentLinkInfo>();
    link.uri = "example://test";
    link.parameters = schemaJson;
}

constexpr size_t EXPECTED_FILTERED_ENTRIES = 3U;
constexpr size_t EXPECTED_SORTED_ENTRIES = 4U;
constexpr uint32_t TEST_VERSION_CODE = 100U;
constexpr int32_t TEST_USER_ID = 100;

std::string MakeDeepNestedSchema(int depth)
{
    std::string schema;
    for (int i = 0; i < depth; i++) {
        schema += R"({"nested":)";
    }
    schema += "null";
    for (int i = 0; i < depth; i++) {
        schema += "}";
    }
    return schema;
}
}

class FunctionCallConvertTest : public Test {};

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_EmptyInput_NoChange, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    EXPECT_TRUE(functions.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_EmptyIntentName_Skipped, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    configInfos.push_back(MakeConfigIntent("com.test", "module", ""));
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    EXPECT_TRUE(functions.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_ValidInput_FunctionInfoBuilt, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    auto info = MakeConfigIntent("com.test.demo", "entry", "QueryWeather");
    info.inputParams = {"city"};
    info.outputParams = {"temperature"};
    info.displayDescription = "query weather";
    configInfos.push_back(info);

    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_EQ(functions[0].functionName, "QueryWeather");
    EXPECT_EQ(functions[0].functionNamespace, "com.test.demo");
    EXPECT_EQ(functions[0].description, "query weather");
    EXPECT_EQ(functions[0].functionType, FunctionType::INTENT_FUNCTION);
    EXPECT_NE(functions[0].inputSchema.find("city"), std::string::npos);
    EXPECT_NE(functions[0].outputSchema.find("temperature"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_EmptyInput_NoChange, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    EXPECT_TRUE(functions.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_EmptyIntentName_Skipped, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    intentInfos.push_back(MakeLinkIntent("com.test", "module", ""));
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    EXPECT_TRUE(functions.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_LinkType_FunctionInfoBuilt, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    info.displayDescription = "open link";
    info.result = R"({"type":"object"})";
    intentInfos.push_back(info);

    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_EQ(functions[0].functionName, "OpenLink");
    EXPECT_EQ(functions[0].functionNamespace, "com.test.demo");
    EXPECT_EQ(functions[0].description, "open link");
    EXPECT_EQ(functions[0].functionType, FunctionType::INTENT_FUNCTION);
    EXPECT_FALSE(functions[0].inputSchema.empty());
}

HWTEST_F(FunctionCallConvertTest, BatchUpdateInsightIntentFunctions_EmptyBundleName_ReturnsFalse, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    std::vector<InsightIntentInfo> configInfos;
    EXPECT_FALSE(BatchUpdateInsightIntentFunctions(intentInfos, configInfos, "", 0, 100));
}

HWTEST_F(FunctionCallConvertTest, UnregisterInsightIntentFunctions_EmptyBundleName_ReturnsFalse, TestSize.Level1)
{
    EXPECT_FALSE(UnregisterInsightIntentFunctions("", 100));
}

HWTEST_F(FunctionCallConvertTest, BatchRegisterInsightIntentFunctions_EmptyFunctions_ReturnsTrue, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    std::vector<InsightIntentInfo> configInfos;
    std::unordered_map<std::string, uint32_t> bundleVersionMap;
    EXPECT_TRUE(BatchRegisterInsightIntentFunctions(intentInfos, configInfos, bundleVersionMap, 100));
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PropertiesIsString_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":"oops"})");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PropertiesIsNumber_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":123})");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PropertiesIsBool_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":true})");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PropertiesIsArray_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":["a","b"]})");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_InvalidJson_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({invalid json)");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_SchemaNotObject_NoCrash, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"([1,2,3])");
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_OverDepthLimit_ResetToEmpty, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, MakeDeepNestedSchema(101));
    intentInfos.push_back(info);
    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_NE(functions[0].inputSchema.find("ohos.insightIntent.options"), std::string::npos);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_ExportedMappedToVisible, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    auto info = MakeConfigIntent("com.test.demo", "entry", "QueryWeather");
    info.exported = true;
    configInfos.push_back(info);

    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_TRUE(functions[0].visible);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_DefaultVisibleFalse, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    configInfos.push_back(MakeConfigIntent("com.test.demo", "entry", "QueryWeather"));

    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_FALSE(functions[0].visible);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_ExportedMappedToVisible, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    info.exported = true;
    intentInfos.push_back(info);

    std::vector<FunctionInfo> functions;
    EXPECT_TRUE(ConvertFromExtractIntentInfo(intentInfos, functions));
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_TRUE(functions[0].visible);
}

namespace {
ExtractInsightIntentInfo MakeTypedGenericIntent(const std::string &bundle, const std::string &module,
    const std::string &intentName, InfoType type, const std::string &ability = "",
    const std::vector<AppExecFwk::ExecuteMode> &modes = {})
{
    ExtractInsightIntentInfo info;
    info.genericInfo.bundleName = bundle;
    info.genericInfo.moduleName = module;
    info.genericInfo.intentName = intentName;
    if (type == InfoType::Page) {
        info.genericInfo.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_PAGE;
        info.genericInfo.set<InsightIntentPageInfo>();
        auto &page = info.genericInfo.get<InsightIntentPageInfo>();
        page.uiAbility = ability;
        page.parameters = R"({"type":"object","properties":{"path":{"type":"string"}}})";
    } else if (type == InfoType::Entry) {
        info.genericInfo.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY;
        info.genericInfo.set<InsightIntentEntryInfo>();
        auto &entry = info.genericInfo.get<InsightIntentEntryInfo>();
        entry.abilityName = ability;
        entry.parameters = R"({"type":"object","properties":{"id":{"type":"string"}}})";
        for (auto mode : modes) {
            entry.executeMode.push_back(mode);
        }
    } else if (type == InfoType::Function) {
        info.genericInfo.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_FUNCTION;
        info.genericInfo.set<InsightIntentFunctionInfo>();
        auto &function = info.genericInfo.get<InsightIntentFunctionInfo>();
        function.parameters = R"({"type":"object","properties":{"amount":{"type":"number"}}})";
    } else if (type == InfoType::Form) {
        info.genericInfo.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_FORM;
        info.genericInfo.set<InsightIntentFormInfo>();
        auto &form = info.genericInfo.get<InsightIntentFormInfo>();
        form.abilityName = ability;
        form.parameters = R"({"type":"object","properties":{"formId":{"type":"string"}}})";
    } else if (type == InfoType::Link) {
        info.genericInfo.decoratorType = INSIGHT_INTENTS_DECORATOR_TYPE_LINK;
        info.genericInfo.set<InsightIntentLinkInfo>();
        auto &link = info.genericInfo.get<InsightIntentLinkInfo>();
        link.parameters = R"({"type":"object","properties":{"url":{"type":"string"}}})";
    }
    return info;
}
} // namespace

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PageType_0100, TestSize.Level1)
{
    auto info = MakeTypedGenericIntent("com.test.demo", "entry", "OpenPage", InfoType::Page, "PageAbility");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["properties"]["path"]["type"], "string");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["moduleName"]["default"], "entry");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["abilityName"]["default"],
        "PageAbility");
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_EntryType_0110, TestSize.Level1)
{
    auto info = MakeTypedGenericIntent("com.test.demo", "entry", "OpenEntry", InfoType::Entry, "EntryAbility");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["properties"]["id"]["type"], "string");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["abilityName"]["default"],
        "EntryAbility");
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_FunctionType_0120, TestSize.Level1)
{
    auto info = MakeTypedGenericIntent("com.test.demo", "entry", "RunFunction", InfoType::Function);
    info.result = R"({"type":"object","properties":{"ok":{"type":"boolean"}}})";
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["properties"]["amount"]["type"], "number");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["moduleName"]["default"], "entry");
    EXPECT_TRUE(schema["properties"]["ohos.insightIntent.options"]["properties"]["abilityName"]["default"].empty());
    EXPECT_EQ(functions[0].outputSchema, info.result);
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_FormType_0130, TestSize.Level1)
{
    auto info = MakeTypedGenericIntent("com.test.demo", "form", "OpenForm", InfoType::Form, "FormAbility");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["properties"]["formId"]["type"], "string");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["moduleName"]["default"], "form");
    EXPECT_EQ(schema["properties"]["ohos.insightIntent.options"]["properties"]["abilityName"]["default"],
        "FormAbility");
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_NoneType_0140, TestSize.Level1)
{
    auto info = MakeTypedGenericIntent("com.test.demo", "entry", "NoType", InfoType::None);
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_TRUE(schema.contains("properties"));
    EXPECT_TRUE(schema["properties"].contains("ohos.insightIntent.options"));
    EXPECT_TRUE(functions[0].outputSchema.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_InvalidSchemaBecomesObject_0150, TestSize.Level1)
{
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"array","properties":"bad"})");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["type"], "object");
    EXPECT_TRUE(schema["properties"].is_object());
    EXPECT_TRUE(schema["properties"].contains("ohos.insightIntent.options"));
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_PreservesExistingProperties_0160, TestSize.Level1)
{
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":{"city":{"type":"string"}}})");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_EQ(schema["properties"]["city"]["type"], "string");
    EXPECT_TRUE(schema["properties"].contains("ohos.insightIntent.options"));
}

HWTEST_F(FunctionCallConvertTest, ConvertFromExtractIntentInfo_EmptyPropertiesReplaced_0170, TestSize.Level1)
{
    auto info = MakeLinkIntent("com.test.demo", "entry", "OpenLink");
    SetLinkSchema(info, R"({"type":"object","properties":123})");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromExtractIntentInfo({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto schema = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(schema.is_discarded());
    EXPECT_TRUE(schema["properties"].is_object());
    EXPECT_TRUE(schema["properties"].contains("ohos.insightIntent.options"));
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_SchemaContainsParams_0180, TestSize.Level1)
{
    auto info = MakeConfigIntent("com.test.demo", "entry", "QueryWeather");
    info.inputParams = {"city", "date"};
    info.outputParams = {"temperature", "summary"};
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromConfigIntent({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto input = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(input.is_discarded());
    EXPECT_EQ(input["type"], "object");
    EXPECT_EQ(input["properties"]["city"]["type"], "string");
    EXPECT_EQ(input["properties"]["date"]["type"], "string");
    EXPECT_EQ(input["properties"]["ohos.insightIntent.options"]["properties"]["moduleName"]["default"], "entry");
    EXPECT_EQ(input["properties"]["ohos.insightIntent.options"]["properties"]["abilityName"]["default"],
        "MainAbility");
    auto output = nlohmann::json::parse(functions[0].outputSchema, nullptr, false);
    ASSERT_FALSE(output.is_discarded());
    EXPECT_EQ(output["properties"]["temperature"]["type"], "string");
    EXPECT_EQ(output["properties"]["summary"]["type"], "string");
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_NoParams_0190, TestSize.Level1)
{
    auto info = MakeConfigIntent("com.test.demo", "entry", "NoParams");
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromConfigIntent({info}, functions));
    ASSERT_EQ(functions.size(), 1U);
    auto input = nlohmann::json::parse(functions[0].inputSchema, nullptr, false);
    ASSERT_FALSE(input.is_discarded());
    EXPECT_TRUE(input["properties"].contains("ohos.insightIntent.options"));
    EXPECT_TRUE(functions[0].outputSchema.empty());
}

HWTEST_F(FunctionCallConvertTest, ConvertFromConfigIntent_MultipleAndEmpty_0200, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    configInfos.push_back(MakeConfigIntent("com.test.demo", "entry", ""));
    configInfos.push_back(MakeConfigIntent("com.test.demo", "entry", "First"));
    configInfos.push_back(MakeConfigIntent("com.test.demo", "entry", "Second"));
    std::vector<FunctionInfo> functions;

    EXPECT_TRUE(ConvertFromConfigIntent(configInfos, functions));
    ASSERT_EQ(functions.size(), 2U);
    EXPECT_EQ(functions[0].functionName, "First");
    EXPECT_EQ(functions[1].functionName, "Second");
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_DropsEmptyFields_0210, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    auto noIntent = MakeConfigIntent("com.test.demo", "entry", "");
    auto noModule = MakeConfigIntent("com.test.demo", "", "IgnoredItem");
    auto valid = MakeConfigIntent("com.test.demo", "entry", "Valid");
    valid.uiAbilityIntentInfo.supportExecuteMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    configInfos = {noIntent, noModule, valid};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    ASSERT_EQ(configInfos.size(), 1U);
    EXPECT_EQ(configInfos[0].intentName, "Valid");
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_BgUiAbilitySorted_0220, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    auto infoB = MakeConfigIntent("com.test.b", "moduleB", "IntentB");
    infoB.uiAbilityIntentInfo.supportExecuteMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    auto infoA = MakeConfigIntent("com.test.a", "moduleA", "IntentA");
    infoA.uiAbilityIntentInfo.supportExecuteMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    configInfos = {infoB, infoA};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    ASSERT_EQ(configInfos.size(), 2U);
    EXPECT_EQ(configInfos[0].moduleName, "moduleA");
    EXPECT_EQ(configInfos[1].moduleName, "moduleB");
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_FgUiAbilityRetained_0230, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    auto info = MakeConfigIntent("com.test.a", "moduleA", "FgIntent");
    info.uiAbilityIntentInfo.supportExecuteMode = {AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND};
    configInfos = {info};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    ASSERT_EQ(configInfos.size(), 1U);
    EXPECT_EQ(configInfos[0].intentName, "FgIntent");
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_ServiceExtensionRetained_0240, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    InsightIntentInfo info;
    info.bundleName = "com.test.a";
    info.moduleName = "moduleA";
    info.intentName = "SvcIntent";
    info.serviceExtensionIntentInfo.abilityName = "SvcAbility";
    configInfos = {info};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    ASSERT_EQ(configInfos.size(), 1U);
    EXPECT_EQ(configInfos[0].intentName, "SvcIntent");
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_UnsupportedDropped_0250, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    InsightIntentInfo noAbility;
    noAbility.bundleName = "com.test.a";
    noAbility.moduleName = "moduleA";
    noAbility.intentName = "NoAbility";
    InsightIntentInfo uiExtensionOnly;
    uiExtensionOnly.bundleName = "com.test.a";
    uiExtensionOnly.moduleName = "moduleA";
    uiExtensionOnly.intentName = "UiExtensionOnly";
    uiExtensionOnly.uiExtensionIntentInfo.abilityName = "UiExt";
    configInfos = {noAbility, uiExtensionOnly};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    EXPECT_TRUE(configInfos.empty());
}

HWTEST_F(FunctionCallConvertTest, FilterConfig_BgAndSePrecedenceSorting_0260, TestSize.Level1)
{
    std::vector<InsightIntentInfo> configInfos;
    InsightIntentInfo bg;
    bg.bundleName = "com.test.a";
    bg.moduleName = "sameModule";
    bg.intentName = "BgIntent";
    bg.uiAbilityIntentInfo.abilityName = "ZetaAbility";
    bg.uiAbilityIntentInfo.supportExecuteMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    InsightIntentInfo se;
    se.bundleName = "com.test.a";
    se.moduleName = "sameModule";
    se.intentName = "SeIntent";
    se.serviceExtensionIntentInfo.abilityName = "AlphaAbility";
    configInfos = {bg, se};

    IntentFilterUtil filter;
    filter.FilterConfig(configInfos);

    ASSERT_EQ(configInfos.size(), 2U);
    EXPECT_EQ(configInfos[0].intentName, "SeIntent");
    EXPECT_EQ(configInfos[1].intentName, "BgIntent");
}

HWTEST_F(FunctionCallConvertTest, FilterGeneric_BasicTypesAndUnsupported_0270, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "module1", "LinkIntent", InfoType::Link));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "module2", "PageIntent", InfoType::Page, "PageAbility"));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "module3", "FunctionIntent", InfoType::Function));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "module4", "FormIntent", InfoType::Form, "FormAbility"));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "module5", "NoneIntent", InfoType::None));

    IntentFilterUtil filter;
    filter.FilterGeneric(intentInfos);

    ASSERT_EQ(intentInfos.size(), EXPECTED_FILTERED_ENTRIES);
    EXPECT_EQ(intentInfos[0].genericInfo.moduleName, "module1");
    EXPECT_EQ(intentInfos[1].genericInfo.moduleName, "module2");
    EXPECT_EQ(intentInfos[2].genericInfo.moduleName, "module3");
}

HWTEST_F(FunctionCallConvertTest, FilterGeneric_EntryModesFiltered_0280, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "m1", "BgEntry", InfoType::Entry, "BgAbility",
        {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "m2", "SeEntry", InfoType::Entry, "SeAbility",
        {AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "m3", "FgEntry", InfoType::Entry, "FgAbility",
        {AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "m4", "UiExtEntry", InfoType::Entry, "UiAbility",
        {AppExecFwk::ExecuteMode::UI_EXTENSION_ABILITY}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "m5", "NoModeEntry", InfoType::Entry, "NoModeAbility"));

    IntentFilterUtil filter;
    filter.FilterGeneric(intentInfos);

    ASSERT_EQ(intentInfos.size(), EXPECTED_FILTERED_ENTRIES);
    EXPECT_EQ(intentInfos[0].genericInfo.moduleName, "m1");
    EXPECT_EQ(intentInfos[1].genericInfo.moduleName, "m2");
    EXPECT_EQ(intentInfos[2].genericInfo.moduleName, "m3");
}

HWTEST_F(FunctionCallConvertTest, FilterGeneric_DropsEmptyIntentOrModule_0290, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "entry", "", InfoType::Link));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "", "IgnoredItem", InfoType::Link));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "entry", "Valid", InfoType::Link));

    IntentFilterUtil filter;
    filter.FilterGeneric(intentInfos);

    ASSERT_EQ(intentInfos.size(), 1U);
    EXPECT_EQ(intentInfos[0].genericInfo.intentName, "Valid");
}

HWTEST_F(FunctionCallConvertTest, FilterGeneric_SortedByModuleAndAbility_0300, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos;
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "moduleB", "BEntry", InfoType::Entry, "Beta",
        {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "moduleA", "ZEntry", InfoType::Entry, "Zeta",
        {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "moduleA", "AEntry", InfoType::Entry, "Alpha",
        {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND}));
    intentInfos.emplace_back(MakeTypedGenericIntent("bundle", "moduleA", "LinkIntent", InfoType::Link));

    IntentFilterUtil filter;
    filter.FilterGeneric(intentInfos);

    ASSERT_EQ(intentInfos.size(), EXPECTED_SORTED_ENTRIES);
    EXPECT_EQ(intentInfos[0].genericInfo.intentName, "LinkIntent");
    EXPECT_EQ(intentInfos[1].genericInfo.intentName, "AEntry");
    EXPECT_EQ(intentInfos[2].genericInfo.intentName, "ZEntry");
    EXPECT_EQ(intentInfos.back().genericInfo.intentName, "BEntry");
}

HWTEST_F(FunctionCallConvertTest, RegisterInsightIntentFunctions_EmptyFunctions_0310, TestSize.Level1)
{
    EXPECT_TRUE(RegisterInsightIntentFunctions({}, {}, "com.test.bundle", TEST_VERSION_CODE, TEST_USER_ID));
}

HWTEST_F(FunctionCallConvertTest, BatchRegisterInsightIntentFunctions_EmptyAfterFilter_0320, TestSize.Level1)
{
    std::vector<ExtractInsightIntentInfo> intentInfos = {
        MakeTypedGenericIntent("bundle", "entry", "", InfoType::Link),
    };
    std::vector<InsightIntentInfo> configInfos = {MakeConfigIntent("bundle", "entry", "")};
    std::unordered_map<std::string, uint32_t> bundleVersionMap = {{"bundle", TEST_VERSION_CODE}};

    EXPECT_TRUE(BatchRegisterInsightIntentFunctions(intentInfos, configInfos, bundleVersionMap, TEST_USER_ID));
}
