/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License"),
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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <parcel.h>

#include "tool_info.h"

using namespace nlohmann::literals;
using namespace testing::ext;

namespace OHOS {
namespace CliTool {

class ToolInfoTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void ToolInfoTest::SetUpTestCase(void) {}
void ToolInfoTest::TearDownTestCase(void) {}
void ToolInfoTest::SetUp() {}
void ToolInfoTest::TearDown() {}

// ==================== ToolInfo Tests ====================

/**
 * @tc.name: ToolInfo_Marshalling_0100
 * @tc.desc: Test ToolInfo Marshalling
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Marshalling_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_0100 start";

    ToolInfo tool;
    tool.name = "test_tool";
    tool.version = "1.0.0";
    tool.description = "Test tool";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventSchemas = "{}";
    tool.eventTypes = {"stdout"};
    tool.hasSubCommand = false;

    Parcel parcel;
    bool ret = tool.Marshalling(parcel);

    EXPECT_TRUE(ret);

    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_0100 end";
}

/**
 * @tc.name: ToolInfo_Marshalling_0200
 * @tc.desc: Test ToolInfo Marshalling with subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Marshalling_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_0200 start";

    ToolInfo tool;
    tool.name = "test_tool_no_arg";
    tool.version = "2.0.0";
    tool.description = "Tool with subcommands";
    tool.executablePath = "/bin/test2";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventSchemas = "{}";
    tool.eventTypes = {};
    tool.hasSubCommand = true;
    SubCommandInfo subCmd;
    subCmd.description = "sub1";
    subCmd.inputSchema = "{}";
    subCmd.outputSchema = "{}";
    tool.subcommands["sub1"] = subCmd;

    Parcel parcel;
    bool ret = tool.Marshalling(parcel);

    EXPECT_TRUE(ret);

    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_0200 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_0100
 * @tc.desc: Test ToolInfo Unmarshalling
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0100 start";

    ToolInfo original;
    original.name = "original_tool";
    original.version = "3.0.0";
    original.description = "Original tool description";
    original.executablePath = "/usr/bin/original";
    original.requirePermissions = {"ohos.permission.CAMERA", "ohos.permission.MICROPHONE"};
    original.inputSchema = R"({"type": "object", "properties": {"input": {"type": "string"}}})";
    original.outputSchema = R"({"type": "string"})";
    original.eventSchemas = "{}";
    original.eventTypes = {"stdout", "stderr", "exit"};
    original.hasSubCommand = true;
    SubCommandInfo buildSubCmd;
    buildSubCmd.description = "Build subcommand";
    buildSubCmd.inputSchema = "{}";
    buildSubCmd.outputSchema = "{}";
    original.subcommands["build"] = buildSubCmd;

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->name, "original_tool");
    EXPECT_EQ(result->version, "3.0.0");
    EXPECT_EQ(result->requirePermissions.size(), 2u);
    EXPECT_TRUE(result->hasSubCommand);
    EXPECT_EQ(result->subcommands.size(), 1u);

    delete result;

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0100 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_0200
 * @tc.desc: Test ToolInfo Unmarshalling with simple data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0200 start";

    ToolInfo original;
    original.name = "simple_tool";
    original.version = "1.0.0";
    original.description = "Simple tool";
    original.executablePath = "/bin/simple";
    original.requirePermissions = {"ohos.permission.INTERNET"};
    original.inputSchema = "{}";
    original.outputSchema = "{}";
    original.eventSchemas = "{}";
    original.eventTypes = {};
    original.hasSubCommand = false;

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->name, "simple_tool");
    EXPECT_FALSE(result->hasSubCommand);

    delete result;

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0200 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_0300
 * @tc.desc: Test ToolInfo Unmarshalling fail with empty parcel
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0300 start";

    Parcel parcel;
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);

    EXPECT_EQ(result, nullptr);

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0300 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_0400
 * @tc.desc: Test ToolInfo Unmarshalling with full subcommands data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0400 start";

    ToolInfo original;
    original.name = "tool_with_full_subcommands";
    original.version = "1.0.0";
    original.description = "Tool with full subcommands";
    original.executablePath = "/bin/tool";
    original.hasSubCommand = true;

    SubCommandInfo subCmd;
    subCmd.description = "Full subcommand";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object", "properties": {"arg": {"type": "string"}}})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventTypes = {"stdout", "stderr"};
    subCmd.eventSchemas = R"({"stdout": {"type": "string"}})";

    original.subcommands["run"] = subCmd;

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->name, "tool_with_full_subcommands");
    EXPECT_TRUE(result->hasSubCommand);
    EXPECT_EQ(result->subcommands.size(), 1u);
    EXPECT_TRUE(result->subcommands.find("run") != result->subcommands.end());

    const auto &resultSubCmd = result->subcommands["run"];
    EXPECT_EQ(resultSubCmd.description, "Full subcommand");
    EXPECT_EQ(resultSubCmd.requirePermissions.size(), 1u);
    EXPECT_EQ(resultSubCmd.requirePermissions[0], "ohos.permission.INTERNET");
    EXPECT_EQ(nlohmann::json::parse(resultSubCmd.inputSchema),
        nlohmann::json::parse(R"({"type": "object", "properties": {"arg": {"type": "string"}}})"));
    EXPECT_EQ(nlohmann::json::parse(resultSubCmd.outputSchema), nlohmann::json::parse(R"({"type": "string"})"));
    EXPECT_EQ(resultSubCmd.eventTypes.size(), 2u);
    EXPECT_EQ(nlohmann::json::parse(resultSubCmd.eventSchemas),
        nlohmann::json::parse(R"({"stdout": {"type": "string"}})"));

    delete result;

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0400 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_0500
 * @tc.desc: Test ToolInfo Unmarshalling fails when serialized subcommand JSON is invalid
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0500 start";

    nlohmann::json invalidSubcommands = {
        {"bad", {
            {"description", ""},
            {"requirePermissions", nlohmann::json::array()},
            {"inputSchema", nlohmann::json::object()},
            {"outputSchema", nlohmann::json::object()}
        }}
    };

    Parcel parcel;
    ASSERT_TRUE(parcel.WriteString("tool"));
    ASSERT_TRUE(parcel.WriteString("1.0.0"));
    ASSERT_TRUE(parcel.WriteString("description"));
    ASSERT_TRUE(parcel.WriteString("/bin/tool"));
    ASSERT_TRUE(parcel.WriteStringVector({}));
    ASSERT_TRUE(parcel.WriteString("{}"));
    ASSERT_TRUE(parcel.WriteString("{}"));
    ASSERT_TRUE(parcel.WriteString(""));
    ASSERT_TRUE(parcel.WriteStringVector({}));
    ASSERT_TRUE(parcel.WriteBool(true));
    ASSERT_TRUE(parcel.WriteString(invalidSubcommands.dump()));
    parcel.RewindRead(0);

    EXPECT_EQ(ToolInfo::Unmarshalling(parcel), nullptr);

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_0500 end";
}

// ==================== ToolsRawData Tests ====================

/**
 * @tc.name: ToolsRawData_FromToolInfoVec_0100
 * @tc.desc: Test ToolsRawData FromToolInfoVec and ToToolInfoVec round trip
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_FromToolInfoVec_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_FromToolInfoVec_0100 start";

    std::vector<ToolInfo> tools;
    ToolInfo tool1;
    tool1.name = "ohos-test1";
    tool1.version = "1.0.0";
    tool1.description = "Test tool 1";
    tool1.executablePath = "/bin/test1";
    tool1.requirePermissions = {"ohos.permission.INTERNET"};
    tool1.inputSchema = R"({"type": "object"})";
    tool1.outputSchema = R"({"type": "string"})";
    tools.push_back(tool1);

    ToolInfo tool2;
    tool2.name = "ohos-test2";
    tool2.version = "2.0.0";
    tool2.description = "Test tool 2";
    tool2.executablePath = "/bin/test2";
    tool2.requirePermissions = {};
    tool2.inputSchema = "{}";
    tool2.outputSchema = "{}";
    tool2.hasSubCommand = true;
    SubCommandInfo subCmd;
    subCmd.description = "Sub command";
    subCmd.inputSchema = "{}";
    subCmd.outputSchema = "{}";
    tool2.subcommands["sub1"] = subCmd;
    tools.push_back(tool2);

    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(tools, rawData);

    EXPECT_NE(rawData.data, nullptr);
    EXPECT_GT(rawData.size, 0u);
    EXPECT_EQ(rawData.ownedData.size(), rawData.size);

    std::vector<ToolInfo> parsedTools;
    int32_t ret = ToolsRawData::ToToolInfoVec(rawData, parsedTools);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(parsedTools.size(), 2u);
    EXPECT_EQ(parsedTools[0].name, "ohos-test1");
    EXPECT_EQ(parsedTools[0].version, "1.0.0");
    EXPECT_EQ(parsedTools[1].name, "ohos-test2");
    EXPECT_EQ(parsedTools[1].subcommands.size(), 1u);

    GTEST_LOG_(INFO) << "ToolsRawData_FromToolInfoVec_0100 end";
}

/**
 * @tc.name: ToolsRawData_FromToolInfoVec_0200
 * @tc.desc: Test ToolsRawData with empty vector
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_FromToolInfoVec_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_FromToolInfoVec_0200 start";

    std::vector<ToolInfo> tools;
    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(tools, rawData);

    EXPECT_NE(rawData.data, nullptr);
    EXPECT_GT(rawData.size, 0u);

    std::vector<ToolInfo> parsedTools;
    int32_t ret = ToolsRawData::ToToolInfoVec(rawData, parsedTools);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(parsedTools.size(), 0u);

    GTEST_LOG_(INFO) << "ToolsRawData_FromToolInfoVec_0200 end";
}

/**
 * @tc.name: ToolsRawData_RawDataCpy_0100
 * @tc.desc: Test ToolsRawData RawDataCpy
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_RawDataCpy_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0100 start";

    std::string testData = "test data for copy";
    ToolsRawData rawData;
    rawData.size = testData.size();

    int32_t ret = rawData.RawDataCpy(testData.data());

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_NE(rawData.data, nullptr);
    EXPECT_TRUE(rawData.isMalloc);

    // Verify data content
    std::string copiedData(reinterpret_cast<const char*>(rawData.data), rawData.size);
    EXPECT_EQ(copiedData, testData);

    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0100 end";
}

/**
 * @tc.name: ToolsRawData_RawDataCpy_0200
 * @tc.desc: Test ToolsRawData RawDataCpy with null data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_RawDataCpy_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0200 start";

    ToolsRawData rawData;
    rawData.size = 10;

    int32_t ret = rawData.RawDataCpy(nullptr);

    EXPECT_NE(ret, ERR_OK);

    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0200 end";
}

/**
 * @tc.name: ToolsRawData_Destructor_0100
 * @tc.desc: Test ToolsRawData destructor properly frees memory
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_Destructor_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_Destructor_0100 start";

    {
        ToolsRawData rawData;
        std::string testData = "test data";
        rawData.size = testData.size();
        rawData.RawDataCpy(testData.data());
        EXPECT_TRUE(rawData.isMalloc);
        // Destructor should free the memory
    }

    // If we reach here without crash, the test passes
    EXPECT_TRUE(true);

    GTEST_LOG_(INFO) << "ToolsRawData_Destructor_0100 end";
}

/**
 * @tc.name: ToolsRawData_RawDataCpy_0300
 * @tc.desc: Test ToolsRawData RawDataCpy after FromToolInfoVec (isMalloc=false)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_RawDataCpy_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0300 start";

    // First, use FromToolInfoVec which sets isMalloc=false
    std::vector<ToolInfo> tools;
    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test tool";
    tool.executablePath = "/bin/test";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tools.push_back(tool);

    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(tools, rawData);
    EXPECT_FALSE(rawData.isMalloc);
    EXPECT_NE(rawData.data, nullptr);

    // Then call RawDataCpy, which should not free ownedData's internal buffer
    std::string newData = "new test data for copy";
    rawData.size = newData.size();
    int32_t ret = rawData.RawDataCpy(newData.data());

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(rawData.isMalloc);
    EXPECT_NE(rawData.data, nullptr);

    // Verify new data content
    std::string copiedData(reinterpret_cast<const char*>(rawData.data), rawData.size);
    EXPECT_EQ(copiedData, newData);

    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0300 end";
}

/**
 * @tc.name: ToolsRawData_RawDataCpy_0400
 * @tc.desc: Test ToolsRawData RawDataCpy replaces previous malloc data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_RawDataCpy_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0400 start";

    ToolsRawData rawData;

    // First allocation
    std::string testData1 = "first data";
    rawData.size = testData1.size();
    rawData.RawDataCpy(testData1.data());
    EXPECT_TRUE(rawData.isMalloc);

    // Second allocation should free the first
    std::string testData2 = "second data that is longer";
    rawData.size = testData2.size();
    int32_t ret = rawData.RawDataCpy(testData2.data());

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(rawData.isMalloc);

    // Verify new data content
    std::string copiedData(reinterpret_cast<const char*>(rawData.data), rawData.size);
    EXPECT_EQ(copiedData, testData2);

    GTEST_LOG_(INFO) << "ToolsRawData_RawDataCpy_0400 end";
}

/**
 * @tc.name: ToolsRawData_ToToolInfoVec_0300
 * @tc.desc: Test ToolsRawData ToToolInfoVec rejects oversized count, oversized item, and malformed JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_ToToolInfoVec_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_0300 start";

    auto fillRawData = [](const std::string &data, ToolsRawData &rawData) {
        rawData.ownedData = data;
        rawData.data = rawData.ownedData.data();
        rawData.size = rawData.ownedData.size();
        rawData.isMalloc = false;
    };

    uint32_t tooManyTools = 200001;
    std::string tooManyData(reinterpret_cast<const char*>(&tooManyTools), sizeof(tooManyTools));
    ToolsRawData tooManyRawData;
    fillRawData(tooManyData, tooManyRawData);
    std::vector<ToolInfo> parsedTools;
    EXPECT_NE(ToolsRawData::ToToolInfoVec(tooManyRawData, parsedTools), ERR_OK);

    uint32_t count = 1;
    uint32_t oversizedTool = 64;
    std::string oversizedData(reinterpret_cast<const char*>(&count), sizeof(count));
    oversizedData.append(reinterpret_cast<const char*>(&oversizedTool), sizeof(oversizedTool));
    oversizedData.append("{}");
    ToolsRawData oversizedRawData;
    fillRawData(oversizedData, oversizedRawData);
    parsedTools.clear();
    EXPECT_NE(ToolsRawData::ToToolInfoVec(oversizedRawData, parsedTools), ERR_OK);

    std::string invalidJson = "{invalid json}";
    uint32_t invalidJsonSize = invalidJson.size();
    std::string invalidJsonData(reinterpret_cast<const char*>(&count), sizeof(count));
    invalidJsonData.append(reinterpret_cast<const char*>(&invalidJsonSize), sizeof(invalidJsonSize));
    invalidJsonData.append(invalidJson);
    ToolsRawData invalidJsonRawData;
    fillRawData(invalidJsonData, invalidJsonRawData);
    parsedTools.clear();
    EXPECT_NE(ToolsRawData::ToToolInfoVec(invalidJsonRawData, parsedTools), ERR_OK);

    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_0300 end";
}

// ==================== ToolInfo ParseToJson Tests ====================

/**
 * @tc.name: ToolInfo_ParseToJson_0100
 * @tc.desc: Test ToolInfo ParseToJson with full data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0100 start";

    ToolInfo tool;
    tool.name = "json_tool";
    tool.version = "1.0.0";
    tool.description = "JSON test tool";
    tool.executablePath = "/bin/json";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = R"({"type": "string"})";
    tool.eventSchemas = R"({"stdout": {"type": "string"}})";
    tool.eventTypes = {"stdout", "stderr"};
    tool.hasSubCommand = false;

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "json_tool");
    EXPECT_EQ(json["version"], "1.0.0");
    EXPECT_EQ(json["description"], "JSON test tool");
    EXPECT_EQ(json["executablePath"], "/bin/json");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0200
 * @tc.desc: Test ToolInfo ParseToJson with minimal data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0200 start";

    ToolInfo tool;
    tool.name = "no_arg_tool";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "no_arg_tool");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0300
 * @tc.desc: Test ToolInfo ParseToJson with subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0300 start";

    ToolInfo tool;
    tool.name = "tool_with_subs";
    tool.hasSubCommand = true;

    SubCommandInfo subCmd;
    subCmd.description = "Test subcommand";
    subCmd.inputSchema = R"({"type": "object"})";
    tool.subcommands["sub1"] = subCmd;

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("subcommands"));
    EXPECT_TRUE(json["subcommands"].contains("sub1"));
    EXPECT_EQ(json["subcommands"]["sub1"]["description"], "Test subcommand");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0300 end";
}

// ==================== ToolInfo ParseFromJson Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_0100
 * @tc.desc: Test ToolInfo ParseFromJson with full data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-parsed_tool",
        "version": "2.0.0",
        "description": "Parsed from JSON",
        "executablePath": "/bin/parsed",
        "requirePermissions": ["ohos.permission.CAMERA"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "array"},
        "eventSchemas": {"exit": {"type": "number"}},
        "eventTypes": ["stdout", "exit"],
        "hasSubCommand": false
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.name, "ohos-parsed_tool");
    EXPECT_EQ(tool.version, "2.0.0");
    EXPECT_EQ(tool.description, "Parsed from JSON");
    EXPECT_EQ(tool.executablePath, "/bin/parsed");
    EXPECT_EQ(tool.requirePermissions.size(), 1u);
    EXPECT_FALSE(tool.hasSubCommand);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_0400
 * @tc.desc: Test ToolInfo ParseFromJson with subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0400 start";

    nlohmann::json json = R"({
        "name": "hms-tool_with_sub",
        "version": "1.0.0",
        "description": "Tool with subcommands",
        "executablePath": "/bin/tool",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Build the project",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            },
            "run": {
                "description": "Run the project",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_EQ(tool.name, "hms-tool_with_sub");
    EXPECT_TRUE(tool.hasSubCommand);
    EXPECT_EQ(tool.subcommands.size(), 2u);
    EXPECT_EQ(tool.subcommands["build"].description, "Build the project");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_0500
 * @tc.desc: Test ToolInfo ParseFromJson with empty JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0500 start";

    nlohmann::json json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);
    EXPECT_TRUE(tool.name.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0500 end";
}

// ==================== ToolInfo ParseFromJson/ParseToJson Round Trip Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_ParseToJson_RoundTrip_0100
 * @tc.desc: Test ToolInfo ParseFromJson and ParseToJson round trip
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_ParseToJson_RoundTrip_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_ParseToJson_RoundTrip_0100 start";

    nlohmann::json originalJson = R"({
        "name": "ohos-roundtrip_tool",
        "version": "3.0.0",
        "description": "Round trip test",
        "executablePath": "/bin/roundtrip",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.CAMERA"],
        "inputSchema": {"type": "object", "properties": {"input": {"type": "string"}}},
        "outputSchema": {"type": "array"},
        "eventSchemas": {"stdout": {"type": "string"}},
        "eventTypes": ["stdout", "stderr"],
        "hasSubCommand": true,
        "subcommands": {
            "sub1": {
                "description": "Sub 1",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(originalJson, tool);
    ASSERT_TRUE(result);
    nlohmann::json resultJson = tool.ParseToJson();

    EXPECT_EQ(resultJson["name"], originalJson["name"]);
    EXPECT_EQ(resultJson["version"], originalJson["version"]);
    EXPECT_EQ(resultJson["description"], originalJson["description"]);
    EXPECT_EQ(resultJson["executablePath"], originalJson["executablePath"]);
    EXPECT_EQ(resultJson["hasSubCommand"], originalJson["hasSubCommand"]);
    EXPECT_EQ(resultJson["eventTypes"], originalJson["eventTypes"]);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_ParseToJson_RoundTrip_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0500
 * @tc.desc: Test ToolInfo ParseToJson with invalid inputSchema JSON string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0500 start";

    ToolInfo tool;
    tool.name = "invalid_input_schema";
    tool.description = "Invalid inputSchema test";
    tool.inputSchema = "not a valid json";
    tool.outputSchema = R"({"type": "string"})";
    tool.eventSchemas = R"({"stdout": {"type": "string"}})";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "invalid_input_schema");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_EQ(json["inputSchema"], "not a valid json");
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json.contains("eventSchemas"));

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0700
 * @tc.desc: Test ToolInfo ParseToJson with invalid outputSchema JSON string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0700 start";

    ToolInfo tool;
    tool.name = "invalid_output_schema";
    tool.description = "Invalid outputSchema test";
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = "{broken json}";
    tool.eventSchemas = "{}";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "invalid_output_schema");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_EQ(json["outputSchema"], "{broken json}");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0700 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0600
 * @tc.desc: Test ToolInfo ParseToJson with invalid eventSchemas JSON string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0600 start";

    ToolInfo tool;
    tool.name = "invalid_event_schemas";
    tool.description = "Invalid eventSchemas test";
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = R"({"type": "string"})";
    tool.eventSchemas = "invalid event schemas";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "invalid_event_schemas");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_EQ(json["eventSchemas"], "invalid event schemas");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_0900
 * @tc.desc: Test ToolInfo ParseToJson with complex valid schemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0700 start";

    ToolInfo tool;
    tool.name = "complex_schemas";
    tool.description = "Complex schema test";
    tool.inputSchema = R"({
        "type": "object",
        "properties": {
            "command": {"type": "string", "enum": ["start", "stop", "restart"]},
            "options": {
                "type": "array",
                "items": {"type": "string"}
            },
            "config": {
                "type": "object",
                "properties": {
                    "debug": {"type": "boolean"},
                    "verbose": {"type": "boolean"}
                }
            }
        },
        "required": ["command"]
    })";
    tool.outputSchema = R"({
        "type": "object",
        "properties": {
            "success": {"type": "boolean"},
            "message": {"type": "string"},
            "data": {"type": "array", "items": {"type": "object"}}
        }
    })";
    tool.eventSchemas = R"({
        "stdout": {"type": "string", "description": "Standard output"},
        "stderr": {"type": "string", "description": "Standard error"},
        "exit": {"type": "number", "description": "Exit code"},
        "progress": {"type": "object", "properties": {"percent": {"type": "number"}}}
    })";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_TRUE(json["inputSchema"].contains("properties"));
    EXPECT_TRUE(json["inputSchema"]["properties"].contains("command"));
    EXPECT_TRUE(json["inputSchema"]["properties"]["command"].contains("enum"));

    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_TRUE(json["outputSchema"]["properties"].contains("success"));

    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_TRUE(json["eventSchemas"].is_object());
    EXPECT_TRUE(json["eventSchemas"].contains("stdout"));
    EXPECT_TRUE(json["eventSchemas"].contains("progress"));

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0900 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1000
 * @tc.desc: Test ToolInfo ParseToJson with all invalid schemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0800 start";

    ToolInfo tool;
    tool.name = "all_invalid_schemas";
    tool.description = "All invalid schemas test";
    tool.inputSchema = "invalid input";
    tool.outputSchema = "invalid output";
    tool.eventSchemas = "invalid events";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "all_invalid_schemas");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_EQ(json["inputSchema"], "invalid input");
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_EQ(json["outputSchema"], "invalid output");
    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_EQ(json["eventSchemas"], "invalid events");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1000 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1100
 * @tc.desc: Test ToolInfo ParseToJson with empty inputSchema
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1100 start";

    ToolInfo tool;
    tool.name = "empty_input_schema";
    tool.description = "Empty inputSchema test";
    tool.inputSchema = "";
    tool.outputSchema = R"({"type": "string"})";
    tool.eventSchemas = "{}";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "empty_input_schema");
    EXPECT_FALSE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1100 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1200
 * @tc.desc: Test ToolInfo ParseToJson with empty outputSchema
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1200 start";

    ToolInfo tool;
    tool.name = "empty_output_schema";
    tool.description = "Empty outputSchema test";
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = "";
    tool.eventSchemas = "{}";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "empty_output_schema");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_FALSE(json.contains("outputSchema"));

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1200 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1300
 * @tc.desc: Test ToolInfo ParseToJson with empty eventSchemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1300 start";

    ToolInfo tool;
    tool.name = "empty_event_schemas";
    tool.description = "Empty eventSchemas test";
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = R"({"type": "string"})";
    tool.eventSchemas = "";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_EQ(json["name"], "empty_event_schemas");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_FALSE(json.contains("eventSchemas"));

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1300 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1400
 * @tc.desc: Test ToolInfo ParseToJson with subcommands containing schemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1400 start";

    ToolInfo tool;
    tool.name = "tool_with_subcmd_schemas";
    tool.hasSubCommand = true;

    SubCommandInfo subCmd1;
    subCmd1.description = "Subcommand with valid schemas";
    subCmd1.inputSchema = R"({"type": "object", "properties": {"arg": {"type": "string"}}})";
    subCmd1.outputSchema = R"({"type": "number"})";
    subCmd1.eventSchemas = R"({"result": {"type": "string"}})";

    SubCommandInfo subCmd2;
    subCmd2.description = "Subcommand with invalid schemas";
    subCmd2.inputSchema = "invalid";
    subCmd2.outputSchema = "also invalid";
    subCmd2.eventSchemas = "invalid too";

    tool.subcommands["valid"] = subCmd1;
    tool.subcommands["invalid"] = subCmd2;

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("subcommands"));
    EXPECT_TRUE(json["subcommands"].contains("valid"));
    EXPECT_TRUE(json["subcommands"].contains("invalid"));

    EXPECT_TRUE(json["subcommands"]["valid"].contains("inputSchema"));
    EXPECT_TRUE(json["subcommands"]["valid"]["inputSchema"].is_object());
    EXPECT_TRUE(json["subcommands"]["valid"].contains("outputSchema"));
    EXPECT_TRUE(json["subcommands"]["valid"].contains("eventSchemas"));

    EXPECT_TRUE(json["subcommands"]["invalid"].contains("inputSchema"));
    EXPECT_EQ(json["subcommands"]["invalid"]["inputSchema"], "invalid");
    EXPECT_TRUE(json["subcommands"]["invalid"].contains("outputSchema"));
    EXPECT_EQ(json["subcommands"]["invalid"]["outputSchema"], "also invalid");
    EXPECT_TRUE(json["subcommands"]["invalid"].contains("eventSchemas"));
    EXPECT_EQ(json["subcommands"]["invalid"]["eventSchemas"], "invalid too");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1400 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_1500
 * @tc.desc: Test ToolInfo ParseToJson with primitive type schemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_1500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1500 start";

    ToolInfo tool;
    tool.name = "primitive_schemas";
    tool.description = "Primitive type schema test";
    tool.inputSchema = R"({"type": "string", "minLength": 1, "maxLength": 100})";
    tool.outputSchema = R"({"type": "number", "minimum": 0, "maximum": 100})";
    tool.eventSchemas = R"({"status": {"type": "boolean"}})";

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_EQ(json["inputSchema"]["type"], "string");
    EXPECT_TRUE(json["inputSchema"].contains("minLength"));

    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_EQ(json["outputSchema"]["type"], "number");
    EXPECT_TRUE(json["outputSchema"].contains("minimum"));

    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_EQ(json["eventSchemas"]["status"]["type"], "boolean");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_1500 end";
}

// ==================== ValidateName Tests ====================

/**
 * @tc.name: ToolInfo_ValidateName_0800
 * @tc.desc: Test ToolInfo ValidateName with valid ohos- prefix
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0800 start";

    EXPECT_TRUE(ToolInfo::ValidateName("ohos-ls"));
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-test"));
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-abc"));
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-1234567890123456"));  // 16 chars suffix
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-12345678901234567890123456789012"));  // 32 chars suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0800 end";
}

/**
 * @tc.name: ToolInfo_ValidateName_0200
 * @tc.desc: Test ToolInfo ValidateName with valid hms- prefix
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0200 start";

    EXPECT_TRUE(ToolInfo::ValidateName("hms-ls"));
    EXPECT_TRUE(ToolInfo::ValidateName("hms-test"));
    EXPECT_TRUE(ToolInfo::ValidateName("hms-abc"));
    EXPECT_TRUE(ToolInfo::ValidateName("hms-1234567890123456"));  // 16 chars suffix
    EXPECT_TRUE(ToolInfo::ValidateName("hms-12345678901234567890123456789012"));  // 32 chars suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0200 end";
}

/**
 * @tc.name: ToolInfo_ValidateName_0300
 * @tc.desc: Test ToolInfo ValidateName with invalid prefix
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0300 start";

    EXPECT_FALSE(ToolInfo::ValidateName("ls"));  // no prefix
    EXPECT_FALSE(ToolInfo::ValidateName("test-tool"));  // wrong prefix
    EXPECT_FALSE(ToolInfo::ValidateName("OHOS-ls"));  // uppercase prefix
    EXPECT_FALSE(ToolInfo::ValidateName("HMS-ls"));  // uppercase prefix
    EXPECT_FALSE(ToolInfo::ValidateName("ohos_ls"));  // underscore instead of dash
    EXPECT_FALSE(ToolInfo::ValidateName("hms_ls"));  // underscore instead of dash
    EXPECT_FALSE(ToolInfo::ValidateName("ohos"));  // no suffix
    EXPECT_FALSE(ToolInfo::ValidateName("hms"));  // no suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0300 end";
}

/**
 * @tc.name: ToolInfo_ValidateName_0400
 * @tc.desc: Test ToolInfo ValidateName with suffix exceeding 32 chars
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0400 start";

    EXPECT_FALSE(ToolInfo::ValidateName("ohos-123456789012345678901234567890123"));  // 33 chars suffix
    EXPECT_FALSE(ToolInfo::ValidateName("hms-abcdefghijklmnopabcdefghijklmnopq"));  // 33 chars suffix
    EXPECT_FALSE(ToolInfo::ValidateName("ohos-thisisaverylongtoolnameexceedinglimit"));  // long suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0400 end";
}

/**
 * @tc.name: ToolInfo_ValidateName_0500
 * @tc.desc: Test ToolInfo ValidateName with empty name
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0500 start";

    EXPECT_FALSE(ToolInfo::ValidateName(""));
    EXPECT_FALSE(ToolInfo::ValidateName("ohos-"));  // empty suffix
    EXPECT_FALSE(ToolInfo::ValidateName("hms-"));  // empty suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0500 end";
}

/**
 * @tc.name: ToolInfo_ValidateName_0600
 * @tc.desc: Test ToolInfo ValidateName with edge cases
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateName_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0600 start";

    // Valid edge cases
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-a"));  // 1 char suffix
    EXPECT_TRUE(ToolInfo::ValidateName("hms-x"));  // 1 char suffix
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-1234567890abcdef"));  // exactly 16 chars
    EXPECT_TRUE(ToolInfo::ValidateName("hms-abcdefghijklmnop"));  // exactly 16 chars
    EXPECT_TRUE(ToolInfo::ValidateName("ohos-12345678901234567890123456789012"));  // exactly 32 chars
    EXPECT_TRUE(ToolInfo::ValidateName("hms-abcdefghijklmnopabcdefghijklmnop"));  // exactly 32 chars

    // Invalid edge cases
    EXPECT_FALSE(ToolInfo::ValidateName("ohos-123456789012345678901234567890123"));  // 33 chars
    EXPECT_FALSE(ToolInfo::ValidateName("ohos-"));  // 0 chars suffix

    GTEST_LOG_(INFO) << "ToolInfo_ValidateName_0600 end";
}

// ==================== ValidateExecutablePath Tests ====================

/**
 * @tc.name: ToolInfo_ValidateExecutablePath_0300
 * @tc.desc: Test ToolInfo ValidateExecutablePath with valid absolute paths
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateExecutablePath_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateExecutablePath_0300 start";

    EXPECT_TRUE(ToolInfo::ValidateExecutablePath("/bin/ls"));
    EXPECT_TRUE(ToolInfo::ValidateExecutablePath("/usr/bin/test"));
    EXPECT_TRUE(ToolInfo::ValidateExecutablePath("/system/bin/tool"));
    EXPECT_TRUE(ToolInfo::ValidateExecutablePath("/"));
    EXPECT_TRUE(ToolInfo::ValidateExecutablePath("/a"));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateExecutablePath_0300 end";
}

/**
 * @tc.name: ToolInfo_ValidateExecutablePath_0200
 * @tc.desc: Test ToolInfo ValidateExecutablePath with invalid paths
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateExecutablePath_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateExecutablePath_0200 start";

    EXPECT_FALSE(ToolInfo::ValidateExecutablePath(""));  // empty
    EXPECT_FALSE(ToolInfo::ValidateExecutablePath("bin/ls"));  // relative path
    EXPECT_FALSE(ToolInfo::ValidateExecutablePath("./test"));  // relative path
    EXPECT_FALSE(ToolInfo::ValidateExecutablePath("../tool"));  // relative path
    EXPECT_FALSE(ToolInfo::ValidateExecutablePath("test"));  // no path

    GTEST_LOG_(INFO) << "ToolInfo_ValidateExecutablePath_0200 end";
}

// ==================== ValidateRequirePermissions Tests ====================

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0700
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with empty permissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0700 start";

    std::vector<std::string> permissions;
    EXPECT_TRUE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0700 end";
}

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0200
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with unique permissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0200 start";

    std::vector<std::string> permissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    EXPECT_TRUE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0200 end";
}

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0300
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with duplicate permissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0300 start";

    std::vector<std::string> permissions = {"ohos.permission.INTERNET", "ohos.permission.INTERNET"};
    EXPECT_FALSE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0300 end";
}

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0400
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with multiple duplicates
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0400 start";

    std::vector<std::string> permissions = {
        "ohos.permission.INTERNET",
        "ohos.permission.CAMERA",
        "ohos.permission.INTERNET",
        "ohos.permission.READ_STORAGE"
    };
    EXPECT_FALSE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0400 end";
}

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0500
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with single permission
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0500 start";

    std::vector<std::string> permissions = {"ohos.permission.INTERNET"};
    EXPECT_TRUE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0500 end";
}

/**
 * @tc.name: ToolInfo_ValidateRequirePermissions_0600
 * @tc.desc: Test ToolInfo ValidateRequirePermissions with many unique permissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateRequirePermissions_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0600 start";

    std::vector<std::string> permissions = {
        "ohos.permission.INTERNET",
        "ohos.permission.CAMERA",
        "ohos.permission.READ_STORAGE",
        "ohos.permission.WRITE_STORAGE",
        "ohos.permission.LOCATION"
    };
    EXPECT_TRUE(ToolInfo::ValidateRequirePermissions(permissions));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateRequirePermissions_0600 end";
}

// ==================== ValidateEventTypes Tests ====================

/**
 * @tc.name: ToolInfo_ValidateEventTypes_0600
 * @tc.desc: Test ToolInfo ValidateEventTypes with empty eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateEventTypes_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0600 start";

    std::vector<std::string> eventTypes;
    EXPECT_TRUE(ToolInfo::ValidateEventTypes(eventTypes));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0600 end";
}

/**
 * @tc.name: ToolInfo_ValidateEventTypes_0200
 * @tc.desc: Test ToolInfo ValidateEventTypes with unique eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateEventTypes_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0200 start";

    std::vector<std::string> eventTypes = {"stdout", "stderr", "exit"};
    EXPECT_TRUE(ToolInfo::ValidateEventTypes(eventTypes));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0200 end";
}

/**
 * @tc.name: ToolInfo_ValidateEventTypes_0300
 * @tc.desc: Test ToolInfo ValidateEventTypes with duplicate eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateEventTypes_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0300 start";

    std::vector<std::string> eventTypes = {"stdout", "stdout"};
    EXPECT_FALSE(ToolInfo::ValidateEventTypes(eventTypes));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0300 end";
}

/**
 * @tc.name: ToolInfo_ValidateEventTypes_0400
 * @tc.desc: Test ToolInfo ValidateEventTypes with multiple duplicates
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateEventTypes_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0400 start";

    std::vector<std::string> eventTypes = {"stdout", "stderr", "stdout", "exit"};
    EXPECT_FALSE(ToolInfo::ValidateEventTypes(eventTypes));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0400 end";
}

/**
 * @tc.name: ToolInfo_ValidateEventTypes_0500
 * @tc.desc: Test ToolInfo ValidateEventTypes with single eventType
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ValidateEventTypes_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0500 start";

    std::vector<std::string> eventTypes = {"stdout"};
    EXPECT_TRUE(ToolInfo::ValidateEventTypes(eventTypes));

    GTEST_LOG_(INFO) << "ToolInfo_ValidateEventTypes_0500 end";
}

// ==================== ParseFromJson EventTypes Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_EventTypes_0100
 * @tc.desc: Test ToolInfo ParseFromJson with duplicate eventTypes (now allowed)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventTypes_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "eventTypes": ["stdout", "stdout"]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    // After removing ValidateEventTypes call, duplicate eventTypes are now allowed
    ASSERT_TRUE(result);
    EXPECT_EQ(tool.eventTypes.size(), 2u);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventTypes_0200
 * @tc.desc: Test ToolInfo ParseFromJson with unique eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventTypes_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "eventTypes": ["stdout", "stderr", "exit"]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_EQ(tool.eventTypes.size(), 3u);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventTypes_0300
 * @tc.desc: Test ToolInfo ParseFromJson with empty eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventTypes_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "eventTypes": []
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_TRUE(tool.eventTypes.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventTypes_0400
 * @tc.desc: Test ToolInfo ParseFromJson with empty string in eventTypes (should be skipped)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventTypes_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "eventTypes": ["", "stdout", ""]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_EQ(tool.eventTypes.size(), 1u);
    EXPECT_EQ(tool.eventTypes[0], "stdout");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventTypes_0400 end";
}

// ==================== ParseFromJson RequirePermissions Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_RequirePermissions_0100
 * @tc.desc: Test ToolInfo ParseFromJson with duplicate requirePermissions (now allowed)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequirePermissions_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.INTERNET"],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    // After removing ValidateRequirePermissions call, duplicate permissions are now allowed
    ASSERT_TRUE(result);
    EXPECT_EQ(tool.requirePermissions.size(), 2u);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequirePermissions_0200
 * @tc.desc: Test ToolInfo ParseFromJson with unique requirePermissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequirePermissions_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.CAMERA"],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_EQ(tool.requirePermissions.size(), 2u);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequirePermissions_0300
 * @tc.desc: Test ToolInfo ParseFromJson with empty requirePermissions (valid)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequirePermissions_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.requirePermissions.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequirePermissions_0400
 * @tc.desc: Test ToolInfo ParseFromJson with empty string in requirePermissions (should be skipped)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequirePermissions_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["", "ohos.permission.INTERNET", ""],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_EQ(tool.requirePermissions.size(), 1u);
    EXPECT_EQ(tool.requirePermissions[0], "ohos.permission.INTERNET");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequirePermissions_0500
 * @tc.desc: Test ToolInfo ParseFromJson without requirePermissions field (should fail - required field)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequirePermissions_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequirePermissions_0500 end";
}

// ==================== ParseFromJson EventSchemas Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_EventSchemas_0100
 * @tc.desc: Test ToolInfo ParseFromJson without eventSchemas (valid)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventSchemas_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.eventSchemas.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventSchemas_0200
 * @tc.desc: Test ToolInfo ParseFromJson with valid eventSchemas object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventSchemas_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": {"stdout": {"type": "string"}}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.eventSchemas, R"({"stdout":{"type":"string"}})");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventSchemas_0300
 * @tc.desc: Test ToolInfo ParseFromJson with eventSchemas not object (should fail)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventSchemas_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": "not an object"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_EventSchemas_0400
 * @tc.desc: Test ToolInfo ParseFromJson with eventSchemas as array (should fail)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_EventSchemas_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": ["a", "b"]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_EventSchemas_0400 end";
}

// ==================== ParseFromJson InputSchema/OutputSchema Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0100
 * @tc.desc: Test ToolInfo ParseFromJson with inputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": "not an object",
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0200
 * @tc.desc: Test ToolInfo ParseFromJson with inputSchema as array
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": ["a", "b"],
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0300
 * @tc.desc: Test ToolInfo ParseFromJson with inputSchema as number
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": 123,
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0400
 * @tc.desc: Test ToolInfo ParseFromJson with valid inputSchema object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.inputSchema, R"({"type":"object"})");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0500
 * @tc.desc: Test ToolInfo ParseFromJson without inputSchema (should fail - required field)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0600
 * @tc.desc: Test ToolInfo ParseFromJson with outputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0600 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": "not an object"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0700
 * @tc.desc: Test ToolInfo ParseFromJson with outputSchema as array
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0700 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": ["a", "b"]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0700 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0800
 * @tc.desc: Test ToolInfo ParseFromJson with valid outputSchema object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0800 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.outputSchema, R"({"type":"string"})");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0800 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_0900
 * @tc.desc: Test ToolInfo ParseFromJson without outputSchema (should fail - required field)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0900 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_0900 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Schema_1000
 * @tc.desc: Test ToolInfo ParseFromJson with both valid schemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Schema_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_1000 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "array"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.inputSchema, R"({"type":"object"})");
    EXPECT_EQ(tool.outputSchema, R"({"type":"array"})");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Schema_1000 end";
}

// ==================== ParseFromJson Name Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_NameValidation_0100
 * @tc.desc: Test ToolInfo ParseFromJson with invalid name (no prefix)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_NameValidation_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0100 start";

    nlohmann::json json = R"({
        "name": "invalid_tool",
        "version": "1.0.0"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);
    EXPECT_TRUE(tool.name.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_NameValidation_0200
 * @tc.desc: Test ToolInfo ParseFromJson with invalid name (suffix too long - exceeds 32 chars)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_NameValidation_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-thisisaverylongtoolnameexceedinglimit",
        "version": "1.0.0"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_NameValidation_0300
 * @tc.desc: Test ToolInfo ParseFromJson without name field
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_NameValidation_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0300 start";

    nlohmann::json json = R"({
        "version": "1.0.0",
        "description": "Tool without name"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_NameValidation_0400
 * @tc.desc: Test ToolInfo ParseFromJson with name not string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_NameValidation_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0400 start";

    nlohmann::json json = R"({
        "name": 123,
        "version": "1.0.0"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_NameValidation_0400 end";
}

// ==================== ParseFromJson Required Fields Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0100
 * @tc.desc: Test ToolInfo ParseFromJson without version field
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "description": "Tool without version",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0200
 * @tc.desc: Test ToolInfo ParseFromJson with version not string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": 123,
        "description": "Tool",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0220
 * @tc.desc: Test ToolInfo ParseFromJson with empty version
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0220, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0220 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "",
        "description": "Tool",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0220 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0300
 * @tc.desc: Test ToolInfo ParseFromJson without description field
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0400
 * @tc.desc: Test ToolInfo ParseFromJson with description not string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": 123,
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0420
 * @tc.desc: Test ToolInfo ParseFromJson with empty description
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0420, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0420 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "",
        "executablePath": "/bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0420 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0500
 * @tc.desc: Test ToolInfo ParseFromJson without executablePath field
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Tool without path"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0600
 * @tc.desc: Test ToolInfo ParseFromJson with executablePath not string
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0600 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Tool",
        "executablePath": 123
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0700
 * @tc.desc: Test ToolInfo ParseFromJson with relative executablePath
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0700 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Tool",
        "executablePath": "bin/test"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0700 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0800
 * @tc.desc: Test ToolInfo ParseFromJson with empty executablePath
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0800 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Tool",
        "executablePath": ""
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0800 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_RequiredFields_0900
 * @tc.desc: Test ToolInfo ParseFromJson with all required fields valid
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_RequiredFields_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0900 start";

    nlohmann::json json = R"({
        "name": "ohos-testtool",
        "version": "1.0.0",
        "description": "A valid tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.name, "ohos-testtool");
    EXPECT_EQ(tool.version, "1.0.0");
    EXPECT_EQ(tool.description, "A valid tool");
    EXPECT_EQ(tool.executablePath, "/bin/test");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_RequiredFields_0900 end";
}

// ==================== Validate Tests ====================

/**
 * @tc.name: ToolInfo_Validate_0100
 * @tc.desc: Test ToolInfo::Validate with valid data
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0100 start";

    ToolInfo tool;
    tool.name = "ohos-valid_tool";
    tool.version = "1.0.0";
    tool.description = "A valid tool";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = R"({"type": "object"})";
    tool.outputSchema = R"({"type": "string"})";

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0100 end";
}

/**
 * @tc.name: ToolInfo_Validate_0200
 * @tc.desc: Test ToolInfo::Validate with invalid name
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0200 start";

    ToolInfo tool;
    tool.name = "invalid_name";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0200 end";
}

/**
 * @tc.name: ToolInfo_Validate_0300
 * @tc.desc: Test ToolInfo::Validate with empty version
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0300 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0300 end";
}

/**
 * @tc.name: ToolInfo_Validate_0400
 * @tc.desc: Test ToolInfo::Validate with empty description
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0400 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0400 end";
}

/**
 * @tc.name: ToolInfo_Validate_0500
 * @tc.desc: Test ToolInfo::Validate with invalid executablePath
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0500 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0500 end";
}

/**
 * @tc.name: ToolInfo_Validate_0550
 * @tc.desc: Test ToolInfo::Validate with empty requirePermissions (valid)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0550, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0550 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0550 end";
}

/**
 * @tc.name: ToolInfo_Validate_0600
 * @tc.desc: Test ToolInfo::Validate with duplicate requirePermissions (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0600 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_TRUE(ToolInfo::Validate(tool));  // duplicate permissions are now allowed

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0600 end";
}

/**
 * @tc.name: ToolInfo_Validate_0700
 * @tc.desc: Test ToolInfo::Validate with unique requirePermissions
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0700 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0700 end";
}

/**
 * @tc.name: ToolInfo_Validate_0800
 * @tc.desc: Test ToolInfo::Validate with empty inputSchema (should fail - required field)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0800 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0800 end";
}

/**
 * @tc.name: ToolInfo_Validate_0900
 * @tc.desc: Test ToolInfo::Validate with invalid inputSchema JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_0900 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "not valid json";
    tool.outputSchema = "{}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_0900 end";
}

/**
 * @tc.name: ToolInfo_Validate_1000
 * @tc.desc: Test ToolInfo::Validate with empty outputSchema (should fail - required field)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_1000 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_1000 end";
}

/**
 * @tc.name: ToolInfo_Validate_1100
 * @tc.desc: Test ToolInfo::Validate with invalid outputSchema JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_1100 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{invalid}";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_1100 end";
}

/**
 * @tc.name: ToolInfo_Validate_1700
 * @tc.desc: Test ToolInfo::Validate with duplicate eventTypes (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_1700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_1700 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventTypes = {"stdout", "stdout"};

    EXPECT_TRUE(ToolInfo::Validate(tool));  // duplicate eventTypes are now allowed

    GTEST_LOG_(INFO) << "ToolInfo_Validate_1700 end";
}

/**
 * @tc.name: ToolInfo_Validate_1800
 * @tc.desc: Test ToolInfo::Validate with unique eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_1800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_1800 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventTypes = {"stdout", "stderr", "exit"};

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_1800 end";
}

/**
 * @tc.name: ToolInfo_Validate_1900
 * @tc.desc: Test ToolInfo::Validate with invalid eventSchemas JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_1900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_1900 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventSchemas = "invalid json";

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_1900 end";
}

/**
 * @tc.name: ToolInfo_Validate_2000
 * @tc.desc: Test ToolInfo::Validate with valid eventSchemas
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2000 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.eventSchemas = R"({"stdout": {"type": "string"}})";

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2000 end";
}

/**
 * @tc.name: ToolInfo_Validate_2100
 * @tc.desc: Test ToolInfo::Validate with hasSubCommand true but empty subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2100 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = true;
    tool.subcommands = {};

    EXPECT_FALSE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2100 end";
}

/**
 * @tc.name: ToolInfo_Validate_2200
 * @tc.desc: Test ToolInfo::Validate with hasSubCommand true and non-empty subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2200 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = true;

    SubCommandInfo subCmd;
    subCmd.description = "Test subcommand";
    subCmd.inputSchema = "{}";
    subCmd.outputSchema = "{}";
    tool.subcommands["sub1"] = subCmd;

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2200 end";
}

/**
 * @tc.name: ToolInfo_Validate_2300
 * @tc.desc: Test ToolInfo::Validate with hasSubCommand false and empty subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2300 start";

    ToolInfo tool;
    tool.name = "ohos-test";
    tool.version = "1.0.0";
    tool.description = "Test";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = false;
    tool.subcommands = {};

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2300 end";
}

// ==================== ParseFromJson HasSubCommand Validation Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0100
 * @tc.desc: Test ToolInfo ParseFromJson with hasSubCommand not boolean (should fail)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "hasSubCommand": "true"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0200
 * @tc.desc: Test ToolInfo ParseFromJson with hasSubCommand false and subcommands present (ignored)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "hasSubCommand": false,
        "subcommands": {
            "sub1": {
                "description": "Subcommand 1",
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.hasSubCommand);
    EXPECT_TRUE(tool.subcommands.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0300
 * @tc.desc: Test ToolInfo ParseFromJson with hasSubCommand true but no subcommands (should fail)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "hasSubCommand": true
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0400
 * @tc.desc: Test ToolInfo ParseFromJson with hasSubCommand true but empty subcommands (should fail)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "hasSubCommand": true,
        "subcommands": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0500
 * @tc.desc: Test ToolInfo ParseFromJson with hasSubCommand true and valid subcommands
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Build subcommand",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.hasSubCommand);
    EXPECT_EQ(tool.subcommands.size(), 1u);
    EXPECT_TRUE(tool.subcommands.find("build") != tool.subcommands.end());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_HasSubCommand_0600
 * @tc.desc: Test ToolInfo ParseFromJson without hasSubCommand (default false)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_HasSubCommand_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0600 start";

    nlohmann::json json = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "Test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.hasSubCommand);
    EXPECT_TRUE(tool.subcommands.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_HasSubCommand_0600 end";
}

/**
 * @tc.name: ToolInfo_Validate_2400
 * @tc.desc: Test ToolInfo::Validate with all valid fields
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2400 start";

    ToolInfo tool;
    tool.name = "ohos-full_tool";
    tool.version = "2.0.0";
    tool.description = "Full valid tool";
    tool.executablePath = "/usr/bin/fulltool";
    tool.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    tool.inputSchema = R"({"type": "object", "properties": {"input": {"type": "string"}}})";
    tool.outputSchema = R"({"type": "array", "items": {"type": "string"}})";
    tool.eventTypes = {"stdout", "stderr", "exit"};
    tool.eventSchemas = R"({"stdout": {"type": "string"}, "exit": {"type": "number"}})";
    tool.hasSubCommand = false;

    EXPECT_TRUE(ToolInfo::Validate(tool));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2400 end";
}

// ==================== ParseFromJson Missing Field Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_0600
 * @tc.desc: Test ParseFromJson fails for each missing/wrong required field
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0600 start";

    auto validJson = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "test tool",
        "executablePath": "/bin/test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "object"}
    })"_json;

    // missing name
    auto missingName = validJson;
    missingName.erase("name");
    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingName, tool));

    // wrong type name
    auto wrongName = validJson;
    wrongName["name"] = 42;
    EXPECT_FALSE(ToolInfo::ParseFromJson(wrongName, tool));

    // invalid name (bad prefix)
    auto badName = validJson;
    badName["name"] = "no-prefix";
    EXPECT_FALSE(ToolInfo::ParseFromJson(badName, tool));

    // missing version
    auto missingVersion = validJson;
    missingVersion.erase("version");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingVersion, tool));

    // empty version
    auto emptyVersion = validJson;
    emptyVersion["version"] = "";
    EXPECT_FALSE(ToolInfo::ParseFromJson(emptyVersion, tool));

    // missing description
    auto missingDesc = validJson;
    missingDesc.erase("description");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingDesc, tool));

    // empty description
    auto emptyDesc = validJson;
    emptyDesc["description"] = "";
    EXPECT_FALSE(ToolInfo::ParseFromJson(emptyDesc, tool));

    // missing executablePath
    auto missingPath = validJson;
    missingPath.erase("executablePath");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingPath, tool));

    // relative path
    auto relPath = validJson;
    relPath["executablePath"] = "relative/path";
    EXPECT_FALSE(ToolInfo::ParseFromJson(relPath, tool));

    // missing requirePermissions
    auto missingPerms = validJson;
    missingPerms.erase("requirePermissions");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingPerms, tool));

    // non-array requirePermissions
    auto wrongPerms = validJson;
    wrongPerms["requirePermissions"] = "not-array";
    EXPECT_FALSE(ToolInfo::ParseFromJson(wrongPerms, tool));

    // non-string permission item
    auto badPermItem = validJson;
    badPermItem["requirePermissions"] = {42};
    EXPECT_FALSE(ToolInfo::ParseFromJson(badPermItem, tool));

    // empty permission entries skipped
    auto emptyPermEntry = validJson;
    emptyPermEntry["requirePermissions"] = {"", "ohos.permission.INTERNET"};
    EXPECT_TRUE(ToolInfo::ParseFromJson(emptyPermEntry, tool));
    EXPECT_EQ(tool.requirePermissions.size(), 1u);

    // missing inputSchema
    auto missingInput = validJson;
    missingInput.erase("inputSchema");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingInput, tool));

    // non-object inputSchema
    auto wrongInput = validJson;
    wrongInput["inputSchema"] = "not-object";
    EXPECT_FALSE(ToolInfo::ParseFromJson(wrongInput, tool));

    // missing outputSchema
    auto missingOutput = validJson;
    missingOutput.erase("outputSchema");
    EXPECT_FALSE(ToolInfo::ParseFromJson(missingOutput, tool));

    // non-object outputSchema
    auto wrongOutput = validJson;
    wrongOutput["outputSchema"] = 123;
    EXPECT_FALSE(ToolInfo::ParseFromJson(wrongOutput, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_0700
 * @tc.desc: Test ParseFromJson with optional fields and hasSubCommand branches
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0700 start";

    auto validJson = R"({
        "name": "ohos-test",
        "version": "1.0.0",
        "description": "test tool",
        "executablePath": "/bin/test",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "object"}
    })"_json;

    // non-object eventSchemas
    auto badEventSchemas = validJson;
    badEventSchemas["eventSchemas"] = "not-object";
    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(badEventSchemas, tool));

    // non-array eventTypes
    auto badEventTypes = validJson;
    badEventTypes["eventTypes"] = "not-array";
    EXPECT_FALSE(ToolInfo::ParseFromJson(badEventTypes, tool));

    // non-string event type item
    auto badEventTypeItem = validJson;
    badEventTypeItem["eventTypes"] = {42};
    EXPECT_FALSE(ToolInfo::ParseFromJson(badEventTypeItem, tool));

    // empty event type entries skipped
    auto emptyEventType = validJson;
    emptyEventType["eventTypes"] = {"", "exit"};
    EXPECT_TRUE(ToolInfo::ParseFromJson(emptyEventType, tool));
    EXPECT_EQ(tool.eventTypes.size(), 1u);

    // hasSubCommand non-bool
    auto badHasSub = validJson;
    badHasSub["hasSubCommand"] = "true";
    EXPECT_FALSE(ToolInfo::ParseFromJson(badHasSub, tool));

    // hasSubCommand true without subcommands
    auto noSubCmds = validJson;
    noSubCmds["hasSubCommand"] = true;
    EXPECT_FALSE(ToolInfo::ParseFromJson(noSubCmds, tool));

    // hasSubCommand true with empty subcommands object
    auto emptySubCmds = validJson;
    emptySubCmds["hasSubCommand"] = true;
    emptySubCmds["subcommands"] = nlohmann::json::object();
    EXPECT_FALSE(ToolInfo::ParseFromJson(emptySubCmds, tool));

    // hasSubCommand true with invalid subcommand body
    auto invalidSubCmdBody = validJson;
    invalidSubCmdBody["hasSubCommand"] = true;
    invalidSubCmdBody["subcommands"] = {{"sub1", {{"description", ""}}}};
    EXPECT_FALSE(ToolInfo::ParseFromJson(invalidSubCmdBody, tool));

    // hasSubCommand true with valid subcommand
    auto validSubCmd = validJson;
    validSubCmd["hasSubCommand"] = true;
    validSubCmd["subcommands"] = {{"sub1", {
        {"description", "a sub command"},
        {"requirePermissions", nlohmann::json::array()},
        {"inputSchema", {{"type", "object"}}},
        {"outputSchema", {{"type", "object"}}}
    }}};
    EXPECT_TRUE(ToolInfo::ParseFromJson(validSubCmd, tool));
    EXPECT_EQ(tool.subcommands.size(), 1u);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_0700 end";
}

// ==================== ToolInfo Visibility/SupportedDevices Tests (REQ 20260812019200) ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0100
 * @tc.desc: TC-1.1 (VM-8/AC-3.1) ParseFromJson with declared visibility=public and supportedDevices
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-public_tool",
        "version": "1.0.0",
        "description": "Public tool with device list",
        "executablePath": "/bin/public_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "public",
        "supportedDevices": ["default", "tablet"]
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.visibility, "public");
    ASSERT_EQ(tool.supportedDevices.size(), 2u);
    EXPECT_EQ(tool.supportedDevices[0], "default");
    EXPECT_EQ(tool.supportedDevices[1], "tablet");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0200
 * @tc.desc: TC-1.2 (AC-3.1/R-1) ParseFromJson with explicitly declared visibility=private
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-explicit_private",
        "version": "1.0.0",
        "description": "Explicitly private tool",
        "executablePath": "/bin/explicit_private",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "private"
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.visibility, "private");
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0300
 * @tc.desc: TC-1.3 (VM-9/AC-3.2/INV-6) ParseFromJson without new keys (KVStore old value form)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0300 start";

    // Value written by an earlier version: neither visibility nor supportedDevices present
    nlohmann::json json = R"({
        "name": "ohos-legacy_tool",
        "version": "1.0.0",
        "description": "Tool stored by an earlier version without new keys",
        "executablePath": "/bin/legacy_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.visibility, "private");
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0400
 * @tc.desc: TC-1.4 (VM-10/AC-3.3/R-7) ParseFromJson with invalid visibility string fails the
 *           parse (strict contract, aligned with the subcommand-level guard)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-invalid_visibility",
        "version": "1.0.0",
        "description": "Tool with invalid visibility value",
        "executablePath": "/bin/invalid_visibility",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "invalid"
    })"_json;

    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(json, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0500
 * @tc.desc: TC-1.5 (VM-10/R-1) ParseFromJson with "Public" is case-sensitive and fails the
 *           parse (only the exact "public" opens a tool)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-case_tool",
        "version": "1.0.0",
        "description": "Tool with case-mismatched visibility",
        "executablePath": "/bin/case_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "Public"
    })"_json;

    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(json, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Visibility_0600
 * @tc.desc: TC-1.6 (VM-10/R-7) ParseFromJson with non-string visibility fails the parse
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Visibility_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0600 start";

    auto baseJson = R"({
        "name": "ohos-type_tool",
        "version": "1.0.0",
        "description": "Tool with non-string visibility type",
        "executablePath": "/bin/type_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto numberJson = baseJson;
    numberJson["visibility"] = 123;
    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(numberJson, tool));

    auto boolJson = baseJson;
    boolJson["visibility"] = true;
    EXPECT_FALSE(ToolInfo::ParseFromJson(boolJson, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Visibility_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0100
 * @tc.desc: TC-1.7 (VM-9/AC-3.2) ParseFromJson with explicitly empty supportedDevices array
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-empty_devices",
        "version": "1.0.0",
        "description": "Tool with explicit empty device list",
        "executablePath": "/bin/empty_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "supportedDevices": []
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.supportedDevices.empty());
    EXPECT_EQ(tool.visibility, "private");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0200
 * @tc.desc: TC-1.8 (R-2/R-3) ParseFromJson with non-array supportedDevices falls back to empty
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0200 start";

    auto baseJson = R"({
        "name": "ohos-nonarray_devices",
        "version": "1.0.0",
        "description": "Tool with non-array supportedDevices",
        "executablePath": "/bin/nonarray_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto stringJson = baseJson;
    stringJson["supportedDevices"] = "default";
    ToolInfo tool;
    EXPECT_TRUE(ToolInfo::ParseFromJson(stringJson, tool));
    EXPECT_TRUE(tool.supportedDevices.empty());

    auto numberJson = baseJson;
    numberJson["supportedDevices"] = 123;
    EXPECT_TRUE(ToolInfo::ParseFromJson(numberJson, tool));
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0300
 * @tc.desc: TC-1.9 (R-2/R-3) ParseFromJson with non-string element falls back to empty array
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0300 start";

    auto baseJson = R"({
        "name": "ohos-mixed_devices",
        "version": "1.0.0",
        "description": "Tool with non-string device element",
        "executablePath": "/bin/mixed_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto mixedJson = baseJson;
    mixedJson["supportedDevices"] = {1, "default"};

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(mixedJson, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0400
 * @tc.desc: TC-1.14 (R-3) ParseFromJson with an oversized supportedDevices array (exceeds
 *           MAX_SUPPORTED_DEVICES_COUNT = 32 in tool_info.cpp) falls back to an empty array
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0400 start";

    auto baseJson = R"({
        "name": "ohos-oversized_devices",
        "version": "1.0.0",
        "description": "Tool with an oversized supportedDevices array",
        "executablePath": "/bin/oversized_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto oversizedJson = baseJson;
    auto devices = nlohmann::json::array();
    // MAX_SUPPORTED_DEVICES_COUNT is 32 (anonymous namespace in tool_info.cpp, not exported);
    // 33 valid string elements exceed the bound and must trigger the conservative fallback.
    for (int i = 0; i < 33; i++) {
        devices.push_back("default");
    }
    oversizedJson["supportedDevices"] = devices;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(oversizedJson, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0500
 * @tc.desc: TC-1.15 (R-3 boundary) ParseFromJson with exactly MAX_SUPPORTED_DEVICES_COUNT (32)
 *           elements is accepted (boundary is inclusive); duplicates inside the boundary-size
 *           array are deduplicated, keeping the first occurrence order
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0500 start";

    auto baseJson = R"({
        "name": "ohos-boundary_devices",
        "version": "1.0.0",
        "description": "Tool with a boundary-size supportedDevices array",
        "executablePath": "/bin/boundary_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto boundaryJson = baseJson;
    auto devices = nlohmann::json::array();
    // Exactly 32 elements equals MAX_SUPPORTED_DEVICES_COUNT and must be accepted; the
    // alternating values intentionally contain duplicates, which are deduplicated
    // (first occurrence order preserved).
    for (int i = 0; i < 16; i++) {
        devices.push_back("default");
        devices.push_back("tablet");
    }
    boundaryJson["supportedDevices"] = devices;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(boundaryJson, tool);

    EXPECT_TRUE(result);
    ASSERT_EQ(tool.supportedDevices.size(), 2u);
    EXPECT_EQ(tool.supportedDevices[0], "default");
    EXPECT_EQ(tool.supportedDevices[1], "tablet");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0600
 * @tc.desc: TC-1.16 (R-2/R-3) ParseFromJson with a device type of invalid format (a character
 *           outside letters/digits/underscores/hyphens) falls back to an empty array, even
 *           when other elements are valid
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0600 start";

    auto baseJson = R"({
        "name": "ohos-invalid_device_type",
        "version": "1.0.0",
        "description": "Tool with an invalid-format device type",
        "executablePath": "/bin/invalid_device_type",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    // "phone!" contains a character outside the allowed set (letters, digits, underscore
    // and hyphen only); one invalid item discards the whole array (conservative fallback).
    auto invalidJson = baseJson;
    invalidJson["supportedDevices"] = nlohmann::json::array({"default", "phone!", "tablet"});

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(invalidJson, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0700
 * @tc.desc: TC-1.17 (R-2) ParseFromJson deduplicates duplicate device types by exact string
 *           match, keeping the first occurrence order; "watch" and "wearable" are distinct
 *           strings and are not merged
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0700 start";

    auto baseJson = R"({
        "name": "ohos-dedup_devices",
        "version": "1.0.0",
        "description": "Tool with duplicate device types",
        "executablePath": "/bin/dedup_devices",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    // Duplicates collapse (first occurrence order preserved). "watch" and "wearable" are
    // distinct strings: plain string deduplication keeps both and never merges them
    // into one entry.
    auto dedupJson = baseJson;
    dedupJson["supportedDevices"] =
        nlohmann::json::array({"tablet", "watch", "default", "wearable", "tablet", "watch"});

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(dedupJson, tool);

    EXPECT_TRUE(result);
    ASSERT_EQ(tool.supportedDevices.size(), 4u);
    EXPECT_EQ(tool.supportedDevices[0], "tablet");
    EXPECT_EQ(tool.supportedDevices[1], "watch");
    EXPECT_EQ(tool.supportedDevices[2], "default");
    EXPECT_EQ(tool.supportedDevices[3], "wearable");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0700 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SupportedDevices_0800
 * @tc.desc: TC-1.18 (R-2 boundary) ParseFromJson accepts a 19-character device type (the
 *           length limit is exclusive) and falls back to an empty array for a
 *           20-character item or an empty string item
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SupportedDevices_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0800 start";

    auto baseJson = R"({
        "name": "ohos-format_boundary",
        "version": "1.0.0",
        "description": "Tool with boundary-length device types",
        "executablePath": "/bin/format_boundary",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    // The length limit is exclusive: 19 characters are accepted, while 20 characters and
    // the empty string are rejected (an empty device type identifier is meaningless).
    auto acceptedJson = baseJson;
    acceptedJson["supportedDevices"] = nlohmann::json::array({std::string(19, 'a')});
    ToolInfo accepted;
    EXPECT_TRUE(ToolInfo::ParseFromJson(acceptedJson, accepted));
    ASSERT_EQ(accepted.supportedDevices.size(), 1u);
    EXPECT_EQ(accepted.supportedDevices[0], std::string(19, 'a'));

    auto tooLongJson = baseJson;
    tooLongJson["supportedDevices"] = nlohmann::json::array({std::string(20, 'a')});
    ToolInfo tooLong;
    EXPECT_TRUE(ToolInfo::ParseFromJson(tooLongJson, tooLong));
    EXPECT_TRUE(tooLong.supportedDevices.empty());

    auto emptyItemJson = baseJson;
    emptyItemJson["supportedDevices"] = nlohmann::json::array({""});
    ToolInfo emptyItem;
    EXPECT_TRUE(ToolInfo::ParseFromJson(emptyItemJson, emptyItem));
    EXPECT_TRUE(emptyItem.supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SupportedDevices_0800 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_Visibility_0100
 * @tc.desc: TC-1.10 (VM-8/AC-3.1) ParseToJson emits visibility and supportedDevices keys with values
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_Visibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_Visibility_0100 start";

    ToolInfo tool;
    tool.name = "ohos-json_output";
    tool.version = "1.0.0";
    tool.description = "Tool with declared visibility and devices";
    tool.executablePath = "/bin/json_output";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.visibility = "public";
    tool.supportedDevices = {"default", "tablet"};

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("visibility"));
    EXPECT_EQ(json["visibility"], "public");
    EXPECT_TRUE(json.contains("supportedDevices"));
    ASSERT_EQ(json["supportedDevices"].size(), 2u);
    EXPECT_EQ(json["supportedDevices"][0], "default");
    EXPECT_EQ(json["supportedDevices"][1], "tablet");

    // Default values are emitted as well: KVStore value stays self-describing after reload
    ToolInfo defaultTool;
    defaultTool.name = "ohos-default_output";
    nlohmann::json defaultJson = defaultTool.ParseToJson();
    EXPECT_EQ(defaultJson["visibility"], "private");
    EXPECT_TRUE(defaultJson["supportedDevices"].is_array());
    EXPECT_TRUE(defaultJson["supportedDevices"].empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_Visibility_0100 end";
}

/**
 * @tc.name: ToolInfo_Visibility_RoundTripJson_0100
 * @tc.desc: TC-1.11 (VM-8/INV-1) JSON round trip preserves visibility and supportedDevices
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Visibility_RoundTripJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripJson_0100 start";

    nlohmann::json originalJson = R"({
        "name": "ohos-json_roundtrip",
        "version": "1.0.0",
        "description": "JSON round trip tool",
        "executablePath": "/bin/json_roundtrip",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "public",
        "supportedDevices": ["default", "tablet"]
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(originalJson, tool));
    nlohmann::json dumpedJson = tool.ParseToJson();
    EXPECT_EQ(dumpedJson["visibility"], "public");
    EXPECT_EQ(dumpedJson["supportedDevices"], originalJson["supportedDevices"]);

    ToolInfo reparsed;
    ASSERT_TRUE(ToolInfo::ParseFromJson(dumpedJson, reparsed));
    EXPECT_EQ(reparsed.visibility, "public");
    ASSERT_EQ(reparsed.supportedDevices.size(), 2u);
    EXPECT_EQ(reparsed.supportedDevices[0], "default");
    EXPECT_EQ(reparsed.supportedDevices[1], "tablet");

    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripJson_0100 end";
}

/**
 * @tc.name: ToolInfo_Visibility_RoundTripParcel_0100
 * @tc.desc: TC-1.12 (VM-8/OH-ARCH-IPC-SAF) Parcel round trip with declared and default values
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Visibility_RoundTripParcel_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripParcel_0100 start";

    // Group 1: declared values
    ToolInfo declared;
    declared.name = "ohos-parcel_tool";
    declared.version = "1.0.0";
    declared.description = "Parcel round trip tool";
    declared.executablePath = "/bin/parcel_tool";
    declared.inputSchema = "{}";
    declared.outputSchema = "{}";
    declared.visibility = "public";
    declared.supportedDevices = {"default", "tablet"};

    Parcel parcel;
    ASSERT_TRUE(declared.Marshalling(parcel));
    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->name, "ohos-parcel_tool");
    EXPECT_EQ(result->visibility, "public");
    ASSERT_EQ(result->supportedDevices.size(), 2u);
    EXPECT_EQ(result->supportedDevices[0], "default");
    EXPECT_EQ(result->supportedDevices[1], "tablet");
    delete result;

    // Group 2: default values
    ToolInfo defaults;
    defaults.name = "ohos-default_parcel";
    defaults.version = "1.0.0";
    defaults.description = "Parcel default values tool";
    defaults.executablePath = "/bin/default_parcel";
    defaults.inputSchema = "{}";
    defaults.outputSchema = "{}";

    Parcel defaultParcel;
    ASSERT_TRUE(defaults.Marshalling(defaultParcel));
    defaultParcel.RewindRead(0);
    ToolInfo *defaultResult = ToolInfo::Unmarshalling(defaultParcel);
    ASSERT_NE(defaultResult, nullptr);
    EXPECT_EQ(defaultResult->visibility, "private");
    EXPECT_TRUE(defaultResult->supportedDevices.empty());
    delete defaultResult;

    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripParcel_0100 end";
}

/**
 * @tc.name: ToolInfo_Visibility_RoundTripRawData_0100
 * @tc.desc: RawData round trip preserves new fields; legacy blob without new keys parses to defaults
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Visibility_RoundTripRawData_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripRawData_0100 start";

    // Round trip with declared values (SA packaging channel)
    ToolInfo tool;
    tool.name = "ohos-rawdata_tool";
    tool.version = "1.0.0";
    tool.description = "RawData round trip tool";
    tool.executablePath = "/bin/rawdata_tool";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.visibility = "public";
    tool.supportedDevices = {"default", "tablet"};

    std::vector<ToolInfo> original = {tool};
    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(original, rawData);
    std::vector<ToolInfo> parsed;
    EXPECT_EQ(ToolsRawData::ToToolInfoVec(rawData, parsed), ERR_OK);
    ASSERT_EQ(parsed.size(), 1u);
    EXPECT_EQ(parsed[0].visibility, "public");
    ASSERT_EQ(parsed[0].supportedDevices.size(), 2u);
    EXPECT_EQ(parsed[0].supportedDevices[0], "default");
    EXPECT_EQ(parsed[0].supportedDevices[1], "tablet");

    // Legacy blob written by an earlier version: item JSON carries no new keys (INV-6)
    nlohmann::json legacyJson = R"({
        "name": "ohos-legacy_rawdata",
        "version": "1.0.0",
        "description": "Legacy tool without new keys",
        "executablePath": "/bin/legacy_rawdata",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;
    std::string dumped = legacyJson.dump();
    uint32_t count = 1;
    uint32_t strLen = static_cast<uint32_t>(dumped.length());
    std::string blob(reinterpret_cast<const char *>(&count), sizeof(count));
    blob.append(reinterpret_cast<const char *>(&strLen), sizeof(strLen));
    blob.append(dumped);
    ToolsRawData legacyRawData;
    legacyRawData.ownedData = blob;
    legacyRawData.data = legacyRawData.ownedData.data();
    legacyRawData.size = legacyRawData.ownedData.size();
    legacyRawData.isMalloc = false;
    std::vector<ToolInfo> legacyTools;
    EXPECT_EQ(ToolsRawData::ToToolInfoVec(legacyRawData, legacyTools), ERR_OK);
    ASSERT_EQ(legacyTools.size(), 1u);
    EXPECT_EQ(legacyTools[0].visibility, "private");
    EXPECT_TRUE(legacyTools[0].supportedDevices.empty());

    GTEST_LOG_(INFO) << "ToolInfo_Visibility_RoundTripRawData_0100 end";
}

// ==================== SubCommandInfo Visibility Tests (REQ 20260812019200 v1.1) ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_SubCmdVisibility_0100
 * @tc.desc: TC-6.1 (VM-11/AC-3.4/INV-7) Subcommand visibility=public parses as declared
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SubCmdVisibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-subcmd_visibility_tool",
        "version": "1.0.0",
        "description": "Tool with subcommand visibility declarations",
        "executablePath": "/bin/subcmd_visibility_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Public build subcommand",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": "public"
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(json, tool));
    ASSERT_EQ(tool.subcommands.size(), 1u);
    EXPECT_EQ(tool.subcommands["build"].visibility, "public");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SubCmdVisibility_0200
 * @tc.desc: TC-6.2 (AC-3.4/R-9) Subcommand explicitly declared visibility=private (distinct from the
 *           missing-key default path)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SubCmdVisibility_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-subcmd_private_tool",
        "version": "1.0.0",
        "description": "Tool with explicitly private subcommand",
        "executablePath": "/bin/subcmd_private_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Explicitly private subcommand",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": "private"
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(json, tool));
    ASSERT_EQ(tool.subcommands.size(), 1u);
    EXPECT_EQ(tool.subcommands["build"].visibility, "private");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SubCmdVisibility_0300
 * @tc.desc: TC-6.3 (VM-11/AC-3.4/INV-7) Legacy subcommand entry without the visibility key parses
 *           to the default "private" without failing (KVStore old value form, no inheritance)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SubCmdVisibility_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0300 start";

    // Tool is public while its legacy subcommand entry carries no visibility key: the
    // subcommand stays private regardless of the tool-level declaration (no inheritance).
    nlohmann::json json = R"({
        "name": "ohos-subcmd_legacy_tool",
        "version": "1.0.0",
        "description": "Public tool with a legacy subcommand entry",
        "executablePath": "/bin/subcmd_legacy_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "visibility": "public",
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Legacy subcommand without visibility key",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(json, tool));
    EXPECT_EQ(tool.visibility, "public");
    ASSERT_EQ(tool.subcommands.size(), 1u);
    EXPECT_EQ(tool.subcommands["build"].visibility, "private");

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SubCmdVisibility_0400
 * @tc.desc: TC-6.4 (VM-11/AC-3.5) Invalid visibility string and non-string type fail the parse
 *           (strict value-domain contract, aligned with isLongRunningHint)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SubCmdVisibility_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0400 start";

    nlohmann::json invalidValueJson = R"({
        "name": "ohos-subcmd_invalid_visibility_tool",
        "version": "1.0.0",
        "description": "Tool with an invalid subcommand visibility value",
        "executablePath": "/bin/subcmd_invalid_visibility_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Subcommand with an invalid visibility value",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": "invalid"
            }
        }
    })"_json;
    ToolInfo invalidValueTool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(invalidValueJson, invalidValueTool));

    nlohmann::json invalidTypeJson = R"({
        "name": "ohos-subcmd_type_visibility_tool",
        "version": "1.0.0",
        "description": "Tool with a non-string subcommand visibility value",
        "executablePath": "/bin/subcmd_type_visibility_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Subcommand with a non-string visibility value",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": 123
            }
        }
    })"_json;
    ToolInfo invalidTypeTool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(invalidTypeJson, invalidTypeTool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_SubCmdVisibility_0500
 * @tc.desc: TC-6.5 (AC-3.5) Visibility matching is case sensitive: "Public" fails the parse
 *           (only the exact "public" opens a subcommand)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_SubCmdVisibility_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0500 start";

    nlohmann::json json = R"({
        "name": "ohos-subcmd_case_visibility_tool",
        "version": "1.0.0",
        "description": "Tool with a case-different subcommand visibility value",
        "executablePath": "/bin/subcmd_case_visibility_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Subcommand with case-different visibility value",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": "Public"
            }
        }
    })"_json;

    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(json, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_SubCmdVisibility_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_SubCmdVisibility_0100
 * @tc.desc: TC-6.6 (VM-11/AC-3.4) ParseToJson emits the subcommand visibility key with the declared
 *           value and with the "private" default
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_SubCmdVisibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_SubCmdVisibility_0100 start";

    ToolInfo tool;
    tool.name = "ohos-subcmd_json_output";
    tool.version = "1.0.0";
    tool.description = "Tool with subcommand visibility for JSON output";
    tool.executablePath = "/bin/subcmd_json_output";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = true;
    SubCommandInfo publicSub;
    publicSub.description = "public subcommand";
    publicSub.inputSchema = "{}";
    publicSub.outputSchema = "{}";
    publicSub.visibility = "public";
    tool.subcommands["build"] = publicSub;

    nlohmann::json json = tool.ParseToJson();
    ASSERT_TRUE(json.contains("subcommands"));
    ASSERT_TRUE(json["subcommands"].contains("build"));
    EXPECT_TRUE(json["subcommands"]["build"].contains("visibility"));
    EXPECT_EQ(json["subcommands"]["build"]["visibility"], "public");

    // Default values are emitted as well: KVStore value stays self-describing after reload
    SubCommandInfo defaultSub;
    defaultSub.description = "default subcommand";
    defaultSub.inputSchema = "{}";
    defaultSub.outputSchema = "{}";
    tool.subcommands.clear();
    tool.subcommands["run"] = defaultSub;
    nlohmann::json defaultJson = tool.ParseToJson();
    EXPECT_EQ(defaultJson["subcommands"]["run"]["visibility"], "private");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_SubCmdVisibility_0100 end";
}

/**
 * @tc.name: ToolInfo_SubCmdVisibility_RoundTripJson_0100
 * @tc.desc: TC-6.7 (VM-11/INV-7) JSON round trip (ParseToJson -> ParseFromJson) preserves the
 *           subcommand visibility value
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_SubCmdVisibility_RoundTripJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_SubCmdVisibility_RoundTripJson_0100 start";

    nlohmann::json originalJson = R"({
        "name": "ohos-subcmd_json_roundtrip",
        "version": "1.0.0",
        "description": "Subcommand visibility JSON round trip tool",
        "executablePath": "/bin/subcmd_json_roundtrip",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Public subcommand",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "visibility": "public"
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(originalJson, tool));
    nlohmann::json dumpedJson = tool.ParseToJson();
    EXPECT_EQ(dumpedJson["subcommands"]["build"]["visibility"], "public");

    ToolInfo reparsed;
    ASSERT_TRUE(ToolInfo::ParseFromJson(dumpedJson, reparsed));
    EXPECT_EQ(reparsed.subcommands["build"].visibility, "public");

    GTEST_LOG_(INFO) << "ToolInfo_SubCmdVisibility_RoundTripJson_0100 end";
}

/**
 * @tc.name: ToolInfo_SubCmdVisibility_RoundTripParcel_0100
 * @tc.desc: TC-6.8 (VM-11/OH-ARCH-IPC-SAF) Parcel round trip via the ToolInfo subcommandsJson
 *           channel preserves the subcommand visibility value (direct SubCommandInfo parcel
 *           tail coverage lives in sub_command_info_test)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_SubCmdVisibility_RoundTripParcel_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_SubCmdVisibility_RoundTripParcel_0100 start";

    ToolInfo tool;
    tool.name = "ohos-subcmd_parcel_tool";
    tool.version = "1.0.0";
    tool.description = "Subcommand visibility parcel round trip tool";
    tool.executablePath = "/bin/subcmd_parcel_tool";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = true;
    SubCommandInfo sub;
    sub.description = "public subcommand";
    sub.inputSchema = "{}";
    sub.outputSchema = "{}";
    sub.cancelable = true;
    sub.visibility = "public";
    tool.subcommands["build"] = sub;

    Parcel parcel;
    ASSERT_TRUE(tool.Marshalling(parcel));
    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    ASSERT_EQ(result->subcommands.size(), 1u);
    EXPECT_EQ(result->subcommands["build"].visibility, "public");
    EXPECT_TRUE(result->subcommands["build"].cancelable); // both fields ride the JSON-embedded channel
    delete result;

    GTEST_LOG_(INFO) << "ToolInfo_SubCmdVisibility_RoundTripParcel_0100 end";
}

/**
 * @tc.name: ToolInfo_Unmarshalling_InvalidVisibility_0100
 * @tc.desc: TC-1.19 (VM-10/AC-3.3/R-7) Unmarshalling rejects an out-of-domain visibility string
 *           carried in the parcel (the value-domain invariant holds at every ingestion
 *           boundary, mirroring the strict ParseFromJson contract)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Unmarshalling_InvalidVisibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_InvalidVisibility_0100 start";

    ToolInfo tool;
    tool.name = "ohos-invalid_parcel_visibility";
    tool.version = "1.0.0";
    tool.description = "Tool whose parcel payload carries an invalid visibility";
    tool.executablePath = "/bin/invalid_parcel_visibility";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.visibility = "garbage"; // crafted/buggy peer value: Marshalling writes it as-is

    Parcel parcel;
    ASSERT_TRUE(tool.Marshalling(parcel));
    parcel.RewindRead(0);
    EXPECT_EQ(ToolInfo::Unmarshalling(parcel), nullptr);

    GTEST_LOG_(INFO) << "ToolInfo_Unmarshalling_InvalidVisibility_0100 end";
}

// ==================== ParseToJson Schema String Tests ====================

/**
 * @tc.name: ToolInfo_ParseToJson_0800
 * @tc.desc: Test ParseToJson emits invalid schema as string and valid as JSON object
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0800 start";

    ToolInfo tool;
    tool.name = "ohos-schema_test";
    tool.inputSchema = "{not valid json}";
    tool.outputSchema = R"({"type":"object"})";
    tool.eventSchemas = "{also bad}";

    nlohmann::json json = tool.ParseToJson();
    EXPECT_EQ(json["inputSchema"], "{not valid json}");
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_EQ(json["eventSchemas"], "{also bad}");

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_0800 end";
}

// ==================== Validate Failure Branch Tests ====================

/**
 * @tc.name: ToolInfo_Validate_2500
 * @tc.desc: Test Validate rejects invalid name, empty version/description, bad path, bad schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Validate_2500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Validate_2500 start";

    auto valid = []() {
        ToolInfo tool;
        tool.name = "ohos-valid";
        tool.version = "1.0";
        tool.description = "desc";
        tool.executablePath = "/bin/v";
        tool.inputSchema = R"({"type":"object"})";
        tool.outputSchema = R"({"type":"object"})";
        tool.hasSubCommand = false;
        return tool;
    };

    auto badName = valid();
    badName.name = "no-prefix";
    EXPECT_FALSE(ToolInfo::Validate(badName));

    auto emptyVersion = valid();
    emptyVersion.version = "";
    EXPECT_FALSE(ToolInfo::Validate(emptyVersion));

    auto emptyDesc = valid();
    emptyDesc.description = "";
    EXPECT_FALSE(ToolInfo::Validate(emptyDesc));

    auto badPath = valid();
    badPath.executablePath = "relative";
    EXPECT_FALSE(ToolInfo::Validate(badPath));

    auto emptyInput = valid();
    emptyInput.inputSchema = "";
    EXPECT_FALSE(ToolInfo::Validate(emptyInput));

    auto badInput = valid();
    badInput.inputSchema = "{invalid}";
    EXPECT_FALSE(ToolInfo::Validate(badInput));

    auto emptyOutput = valid();
    emptyOutput.outputSchema = "";
    EXPECT_FALSE(ToolInfo::Validate(emptyOutput));

    auto badOutput = valid();
    badOutput.outputSchema = "{invalid}";
    EXPECT_FALSE(ToolInfo::Validate(badOutput));

    auto badEventSchemas = valid();
    badEventSchemas.eventSchemas = "{invalid}";
    EXPECT_FALSE(ToolInfo::Validate(badEventSchemas));

    auto hasSubNoCmds = valid();
    hasSubNoCmds.hasSubCommand = true;
    EXPECT_FALSE(ToolInfo::Validate(hasSubNoCmds));

    EXPECT_TRUE(ToolInfo::Validate(valid()));

    GTEST_LOG_(INFO) << "ToolInfo_Validate_2500 end";
}

// ==================== ToolsRawData Empty Data Tests ====================

/**
 * @tc.name: ToolsRawData_ToToolInfoVec_EmptyData_0100
 * @tc.desc: Test ToolsRawData ToToolInfoVec with null data returns empty list
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_ToToolInfoVec_EmptyData_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_EmptyData_0100 start";

    ToolsRawData rawData;
    rawData.data = nullptr;
    rawData.size = 0;

    std::vector<ToolInfo> tools;
    int32_t ret = ToolsRawData::ToToolInfoVec(rawData, tools);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(tools.size(), 0u);

    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_EmptyData_0100 end";
}

/**
 * @tc.name: ToolsRawData_ToToolInfoVec_EmptyData_0200
 * @tc.desc: Test ToolsRawData ToToolInfoVec with zero size returns empty list
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_ToToolInfoVec_EmptyData_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_EmptyData_0200 start";

    std::string dummyData = "dummy";
    ToolsRawData rawData;
    rawData.ownedData = dummyData;
    rawData.data = rawData.ownedData.data();
    rawData.size = 0;

    std::vector<ToolInfo> tools;
    int32_t ret = ToolsRawData::ToToolInfoVec(rawData, tools);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(tools.size(), 0u);

    GTEST_LOG_(INFO) << "ToolsRawData_ToToolInfoVec_EmptyData_0200 end";
}

// ==================== ToolsRawData Round Trip ====================

/**
 * @tc.name: ToolsRawData_RoundTrip_0100
 * @tc.desc: Test valid round trip through FromToolInfoVec and ToToolInfoVec
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolsRawData_RoundTrip_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolsRawData_RoundTrip_0100 start";

    ToolInfo tool;
    tool.name = "ohos-roundtrip";
    tool.version = "1.0.0";
    tool.description = "round trip test";
    tool.executablePath = "/bin/roundtrip";
    tool.inputSchema = R"({"type":"object"})";
    tool.outputSchema = R"({"type":"object"})";
    tool.hasSubCommand = false;

    std::vector<ToolInfo> original = {tool};
    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(original, rawData);

    std::vector<ToolInfo> parsed;
    EXPECT_EQ(ToolsRawData::ToToolInfoVec(rawData, parsed), ERR_OK);
    ASSERT_EQ(parsed.size(), 1u);
    EXPECT_EQ(parsed[0].name, "ohos-roundtrip");

    GTEST_LOG_(INFO) << "ToolsRawData_RoundTrip_0100 end";
}

// ==================== ToolInfo Cancelable Tests (REQ 20261029538734) ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0100
 * @tc.desc: TC-1 (AC-2.1/R-1) Only subcommand-level declarations: a declared subcommand
 *           keeps its own value, an undeclared one stays false (independent semantics,
 *           no tool-level inheritance)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0100 start";

    // Tool level is not declared; run declares true; version declares nothing.
    nlohmann::json json = R"({
        "name": "ohos-cancel_subonly",
        "version": "1.0.0",
        "description": "Only subcommands declare cancellation",
        "executablePath": "/bin/cancel_subonly",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Cancelable run",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"},
                "cancelable": true
            },
            "version": {
                "description": "Undeclared subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.cancelable);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    EXPECT_TRUE(tool.subcommands["run"].cancelable);
    EXPECT_FALSE(tool.subcommands["version"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0200
 * @tc.desc: TC-2 (AC-2.1/ADR-1) Only the tool level is declared true; undeclared subcommands
 *           stay false (declarations are independent, no backfill from the tool level)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-cancel_toolonly",
        "version": "1.0.0",
        "description": "Only the tool declares cancellation",
        "executablePath": "/bin/cancel_toolonly",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "cancelable": true,
        "subcommands": {
            "run": {
                "description": "Undeclared, does not inherit the tool level",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            },
            "install": {
                "description": "Undeclared, does not inherit the tool level",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.cancelable);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    EXPECT_FALSE(tool.subcommands["run"].cancelable);
    EXPECT_FALSE(tool.subcommands["install"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0300
 * @tc.desc: TC-3 (AC-2.1/spec rule 6) Declarations are independent of a tool-level true: a
 *           subcommand explicit false stays false, an undeclared sibling stays false too
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-cancel_overload",
        "version": "1.0.0",
        "description": "Subcommand declarations independent of the tool level",
        "executablePath": "/bin/cancel_overload",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "cancelable": true,
        "subcommands": {
            "run": {
                "description": "Explicitly not cancelable",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"},
                "cancelable": false
            },
            "version": {
                "description": "Undeclared, does not inherit the tool level",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.cancelable);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    EXPECT_FALSE(tool.subcommands["run"].cancelable);
    EXPECT_FALSE(tool.subcommands["version"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0400
 * @tc.desc: TC-4 (AC-2.1/ADR-1) A subcommand-level explicit true stands on its own next to a
 *           tool-level explicit false; an undeclared sibling stays false (no inheritance)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-cancel_subwins",
        "version": "1.0.0",
        "description": "Subcommand explicit true overrides a false tool level",
        "executablePath": "/bin/cancel_subwins",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "cancelable": false,
        "subcommands": {
            "run": {
                "description": "Explicitly cancelable",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"},
                "cancelable": true
            },
            "install": {
                "description": "Undeclared, stays false",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.cancelable);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    EXPECT_TRUE(tool.subcommands["run"].cancelable);
    EXPECT_FALSE(tool.subcommands["install"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0500
 * @tc.desc: TC-5 (R-2) ParseFromJson fails on a non-boolean tool-level cancelable (the
 *           build-time whitelist is the first gate, parsing is the second)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0500 start";

    auto baseJson = R"({
        "name": "ohos-cancel_badtool",
        "version": "1.0.0",
        "description": "Tool with a mistyped tool-level cancelable",
        "executablePath": "/bin/cancel_badtool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;

    auto stringJson = baseJson;
    stringJson["cancelable"] = "true";
    EXPECT_FALSE(ToolInfo::ParseFromJson(stringJson, tool));

    auto numberJson = baseJson;
    numberJson["cancelable"] = 1;
    EXPECT_FALSE(ToolInfo::ParseFromJson(numberJson, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0500 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0600
 * @tc.desc: TC-6 (R-2) ParseFromJson fails on a non-boolean subcommand-level cancelable;
 *           the failure propagates through the ToolInfo-level subcommand parse loop
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0600 start";

    auto baseJson = R"({
        "name": "ohos-cancel_badsub",
        "version": "1.0.0",
        "description": "Tool with a mistyped subcommand-level cancelable",
        "executablePath": "/bin/cancel_badsub",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Subcommand with a mistyped value",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"},
                "cancelable": "yes"
            }
        }
    })"_json;

    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(baseJson, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0600 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_Cancelable_0700
 * @tc.desc: TC-7 (AC-1.2/INV-2) Default false when the field is missing everywhere (config.json
 *           written before the field existed); a subcommandless tool defaults to false too
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_Cancelable_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0700 start";

    nlohmann::json json = R"({
        "name": "ohos-cancel_legacy",
        "version": "1.0.0",
        "description": "Legacy config value without the cancellation keys",
        "executablePath": "/bin/cancel_legacy",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Legacy subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.cancelable);
    ASSERT_EQ(tool.subcommands.size(), 1u);
    EXPECT_FALSE(tool.subcommands["run"].cancelable);

    // Subcommandless tools (no hasSubCommand section) default to false as well.
    nlohmann::json noSubJson = R"({
        "name": "ohos-cancel_nosub",
        "version": "1.0.0",
        "description": "Subcommandless legacy tool",
        "executablePath": "/bin/cancel_nosub",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo noSubTool;
    result = ToolInfo::ParseFromJson(noSubJson, noSubTool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(noSubTool.cancelable);
    EXPECT_TRUE(noSubTool.subcommands.empty());

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_Cancelable_0700 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_Cancelable_0100
 * @tc.desc: TC-8 (AC-2.1/INV-2) ParseToJson emits the key unconditionally with the declared
 *           value or the false default, and carries the subcommand declared value in the
 *           nested subcommands JSON
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_Cancelable_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_Cancelable_0100 start";

    ToolInfo declared;
    declared.name = "ohos-cancel_jsonout";
    declared.cancelable = true;
    declared.hasSubCommand = true;
    SubCommandInfo declaredSub;
    declaredSub.description = "Declared value";
    declaredSub.cancelable = true;
    declared.subcommands["run"] = declaredSub;

    nlohmann::json json = declared.ParseToJson();

    EXPECT_TRUE(json.contains("cancelable"));
    EXPECT_TRUE(json["cancelable"].is_boolean());
    EXPECT_EQ(json["cancelable"], true);
    EXPECT_TRUE(json["subcommands"]["run"].contains("cancelable"));
    EXPECT_EQ(json["subcommands"]["run"]["cancelable"], true);

    // Default values are emitted as well: the key never disappears from a stored value.
    ToolInfo defaults;
    defaults.name = "ohos-cancel_defaultout";

    nlohmann::json defaultsJson = defaults.ParseToJson();

    EXPECT_TRUE(defaultsJson.contains("cancelable"));
    EXPECT_TRUE(defaultsJson["cancelable"].is_boolean());
    EXPECT_EQ(defaultsJson["cancelable"], false);

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_Cancelable_0100 end";
}

/**
 * @tc.name: ToolInfo_Cancelable_RoundTripJson_0100
 * @tc.desc: TC-9 (AC-1.2/INV-2) KVStore legacy value round trip: a stored value without the
 *           keys parses back all-false; re-serializing adds the self-describing keys with
 *           false, and a second parse keeps the same values (no migration, no drift)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Cancelable_RoundTripJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripJson_0100 start";

    // Legacy KVStore value written by an earlier version: no cancelable keys at all.
    nlohmann::json legacyJson = R"({
        "name": "ohos-cancel_kvlegacy",
        "version": "1.0.0",
        "description": "Stored by an earlier version without the cancellation keys",
        "executablePath": "/bin/cancel_kvlegacy",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Legacy subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(legacyJson, tool));
    EXPECT_FALSE(tool.cancelable);
    EXPECT_FALSE(tool.subcommands["run"].cancelable);

    // Re-serializing makes the value self-describing: the new keys exist and are false.
    nlohmann::json dumpedJson = tool.ParseToJson();
    EXPECT_TRUE(dumpedJson.contains("cancelable"));
    EXPECT_EQ(dumpedJson["cancelable"], false);
    EXPECT_TRUE(dumpedJson["subcommands"]["run"].contains("cancelable"));
    EXPECT_EQ(dumpedJson["subcommands"]["run"]["cancelable"], false);

    // Parsing the new form yields the same values (stable across write/read cycles).
    ToolInfo reparsed;
    ASSERT_TRUE(ToolInfo::ParseFromJson(dumpedJson, reparsed));
    EXPECT_FALSE(reparsed.cancelable);
    EXPECT_FALSE(reparsed.subcommands["run"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripJson_0100 end";
}

/**
 * @tc.name: ToolInfo_Cancelable_RoundTripJson_0200
 * @tc.desc: TC-10 (AC-2.1/AC-2.2) JSON round trip keeps the declared values: the undeclared
 *           subcommand stays false next to a tool-level true (independent semantics), the
 *           explicit false stays false
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Cancelable_RoundTripJson_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripJson_0200 start";

    // Tool level true; run undeclared (stays false, no inheritance); install explicitly false.
    nlohmann::json originalJson = R"({
        "name": "ohos-cancel_effective",
        "version": "1.0.0",
        "description": "Declared-value round trip",
        "executablePath": "/bin/cancel_effective",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "cancelable": true,
        "subcommands": {
            "run": {
                "description": "Undeclared, does not inherit the tool level",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            },
            "install": {
                "description": "Explicitly not cancelable",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"},
                "cancelable": false
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(originalJson, tool));
    EXPECT_TRUE(tool.cancelable);
    EXPECT_FALSE(tool.subcommands["run"].cancelable);
    EXPECT_FALSE(tool.subcommands["install"].cancelable);

    // SubCommandInfo stores the declared value, so the serialized form carries it forward.
    nlohmann::json dumpedJson = tool.ParseToJson();
    EXPECT_EQ(dumpedJson["cancelable"], true);
    EXPECT_EQ(dumpedJson["subcommands"]["run"]["cancelable"], false);
    EXPECT_EQ(dumpedJson["subcommands"]["install"]["cancelable"], false);

    ToolInfo reparsed;
    ASSERT_TRUE(ToolInfo::ParseFromJson(dumpedJson, reparsed));
    EXPECT_TRUE(reparsed.cancelable);
    EXPECT_FALSE(reparsed.subcommands["run"].cancelable);
    EXPECT_FALSE(reparsed.subcommands["install"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripJson_0200 end";
}

/**
 * @tc.name: ToolInfo_Cancelable_RoundTripParcel_0100
 * @tc.desc: TC-11 (OH-ARCH-IPC-SAF/INV-2) Parcel round trip preserves the declared and
 *           default values; the new field rides at the tail of the stream, symmetric in
 *           Marshalling/Unmarshalling
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Cancelable_RoundTripParcel_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripParcel_0100 start";

    // Group 1: declared values survive the parcel round trip.
    ToolInfo declared;
    declared.name = "ohos-cancel_parcel";
    declared.version = "1.0.0";
    declared.description = "Parcel round trip with declared values";
    declared.executablePath = "/bin/cancel_parcel";
    declared.inputSchema = "{}";
    declared.outputSchema = "{}";
    declared.hasSubCommand = true;
    declared.cancelable = true;
    SubCommandInfo cancelableSub;
    cancelableSub.description = "Cancelable subcommand";
    cancelableSub.inputSchema = "{}";
    cancelableSub.outputSchema = "{}";
    cancelableSub.cancelable = true;
    declared.subcommands["run"] = cancelableSub;
    SubCommandInfo notCancelableSub;
    notCancelableSub.description = "Not cancelable subcommand";
    notCancelableSub.inputSchema = "{}";
    notCancelableSub.outputSchema = "{}";
    notCancelableSub.cancelable = false;
    declared.subcommands["install"] = notCancelableSub;

    Parcel parcel;
    ASSERT_TRUE(declared.Marshalling(parcel));
    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->name, "ohos-cancel_parcel");
    EXPECT_TRUE(result->cancelable);
    ASSERT_EQ(result->subcommands.size(), 2u);
    EXPECT_TRUE(result->subcommands["run"].cancelable);
    EXPECT_FALSE(result->subcommands["install"].cancelable);
    delete result;

    // Group 2: default values stay false through the parcel round trip.
    ToolInfo defaults;
    defaults.name = "ohos-cancel_default";
    defaults.version = "1.0.0";
    defaults.description = "Parcel round trip with default values";
    defaults.executablePath = "/bin/cancel_default";
    defaults.inputSchema = "{}";
    defaults.outputSchema = "{}";

    Parcel defaultsParcel;
    ASSERT_TRUE(defaults.Marshalling(defaultsParcel));
    defaultsParcel.RewindRead(0);
    ToolInfo *defaultsResult = ToolInfo::Unmarshalling(defaultsParcel);
    ASSERT_NE(defaultsResult, nullptr);
    EXPECT_FALSE(defaultsResult->cancelable);
    delete defaultsResult;

    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripParcel_0100 end";
}

/**
 * @tc.name: ToolInfo_Cancelable_RoundTripRawData_0100
 * @tc.desc: TC-12 (AC-2.1/INV-2) RawData round trip preserves the declared values (an
 *           undeclared subcommand stays false next to a tool-level true); a legacy blob
 *           without the keys parses back to the false defaults
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Cancelable_RoundTripRawData_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripRawData_0100 start";

    // Round trip with declared values (SA packaging channel).
    nlohmann::json originalJson = R"({
        "name": "ohos-cancel_rawdata",
        "version": "1.0.0",
        "description": "RawData round trip with declared values",
        "executablePath": "/bin/cancel_rawdata",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "cancelable": true,
        "subcommands": {
            "run": {
                "description": "Undeclared, does not inherit the tool level",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(originalJson, tool));
    EXPECT_FALSE(tool.subcommands["run"].cancelable);

    std::vector<ToolInfo> original = {tool};
    ToolsRawData rawData;
    ToolsRawData::FromToolInfoVec(original, rawData);

    std::vector<ToolInfo> parsed;
    EXPECT_EQ(ToolsRawData::ToToolInfoVec(rawData, parsed), ERR_OK);
    ASSERT_EQ(parsed.size(), 1u);
    EXPECT_TRUE(parsed[0].cancelable);
    ASSERT_EQ(parsed[0].subcommands.size(), 1u);
    EXPECT_FALSE(parsed[0].subcommands["run"].cancelable);

    // Legacy blob written by an earlier version: item JSON carries no new keys.
    nlohmann::json legacyJson = R"({
        "name": "ohos-cancel_rawlegacy",
        "version": "1.0.0",
        "description": "Legacy blob without the cancellation keys",
        "executablePath": "/bin/cancel_rawlegacy",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Legacy subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;
    std::string dumped = legacyJson.dump();
    uint32_t count = 1;
    uint32_t strLen = static_cast<uint32_t>(dumped.length());
    std::string blob(reinterpret_cast<const char *>(&count), sizeof(count));
    blob.append(reinterpret_cast<const char *>(&strLen), sizeof(strLen));
    blob.append(dumped);
    ToolsRawData legacyRawData;
    legacyRawData.ownedData = blob;
    legacyRawData.data = legacyRawData.ownedData.data();
    legacyRawData.size = legacyRawData.ownedData.size();
    legacyRawData.isMalloc = false;
    std::vector<ToolInfo> legacyTools;
    EXPECT_EQ(ToolsRawData::ToToolInfoVec(legacyRawData, legacyTools), ERR_OK);
    ASSERT_EQ(legacyTools.size(), 1u);
    EXPECT_FALSE(legacyTools[0].cancelable);
    ASSERT_EQ(legacyTools[0].subcommands.size(), 1u);
    EXPECT_FALSE(legacyTools[0].subcommands["run"].cancelable);

    GTEST_LOG_(INFO) << "ToolInfo_Cancelable_RoundTripRawData_0100 end";
}

// ==================== ToolInfo isLongRunningHint Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_0100
 * @tc.desc: TC (AC-1.1/VM-1) Tool-level isLongRunningHint declaration is parsed and exposed
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-long_tool",
        "version": "1.0.0",
        "description": "Long running tool",
        "executablePath": "/bin/long_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "isLongRunningHint": true
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_TRUE(tool.isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_0200
 * @tc.desc: TC (AC-1.2/VM-3/INV-1) Legacy config without isLongRunningHint loads as short-running
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-legacy_tool",
        "version": "1.0.0",
        "description": "Legacy tool without isLongRunningHint",
        "executablePath": "/bin/legacy_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_FALSE(tool.isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_0300
 * @tc.desc: TC (R-1) Non-boolean isLongRunningHint is rejected by ParseFromJson
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0300 start";

    auto baseJson = R"({
        "name": "ohos-bad_type_tool",
        "version": "1.0.0",
        "description": "Tool with non-boolean isLongRunningHint",
        "executablePath": "/bin/bad_type_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    auto stringJson = baseJson;
    stringJson["isLongRunningHint"] = "yes";
    ToolInfo tool;
    EXPECT_FALSE(ToolInfo::ParseFromJson(stringJson, tool));

    auto numberJson = baseJson;
    numberJson["isLongRunningHint"] = 1;
    EXPECT_FALSE(ToolInfo::ParseFromJson(numberJson, tool));

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0100
 * @tc.desc: TC (AC-2.1/VM-2) Only subcommand-level declaration: declared sub is true, undeclared is false
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-sub_only_tool",
        "version": "1.0.0",
        "description": "Only subcommand declares isLongRunningHint",
        "executablePath": "/bin/sub_only_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Run long task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "isLongRunningHint": true
            },
            "version": {
                "description": "Show version",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_FALSE(tool.isLongRunningHint);
    EXPECT_TRUE(tool.subcommands["run"].isLongRunningHint);
    EXPECT_FALSE(tool.subcommands["version"].isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0200
 * @tc.desc: TC (AC-2.3/VM-2) Tool-level declaration does not propagate: undeclared subcommands
 *           stay false (independent declarations, no inheritance)
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0200 start";

    nlohmann::json json = R"({
        "name": "ohos-tool_only_tool",
        "version": "1.0.0",
        "description": "Only tool declares isLongRunningHint",
        "executablePath": "/bin/tool_only_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "isLongRunningHint": true,
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Run task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            },
            "version": {
                "description": "Show version",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_TRUE(tool.isLongRunningHint);
    EXPECT_FALSE(tool.subcommands["run"].isLongRunningHint);
    EXPECT_FALSE(tool.subcommands["version"].isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0200 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0300
 * @tc.desc: TC (AC-2.2/VM-2) Independent declarations: subcommand-level false stays false
 *           alongside tool-level true
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0300 start";

    nlohmann::json json = R"({
        "name": "ohos-sub_override_tool",
        "version": "1.0.0",
        "description": "Independent subcommand false next to tool true",
        "executablePath": "/bin/sub_override_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "isLongRunningHint": true,
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Run task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "isLongRunningHint": false
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_TRUE(tool.isLongRunningHint);
    EXPECT_FALSE(tool.subcommands["run"].isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0300 end";
}

/**
 * @tc.name: ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0400
 * @tc.desc: TC (AC-2.2/VM-2) Independent declarations: subcommand-level true stays true
 *           alongside tool-level false
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0400 start";

    nlohmann::json json = R"({
        "name": "ohos-sub_true_tool",
        "version": "1.0.0",
        "description": "Independent subcommand true next to tool false",
        "executablePath": "/bin/sub_true_tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Run long task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "isLongRunningHint": true
            },
            "version": {
                "description": "Show version",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "isLongRunningHint": false
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    ASSERT_TRUE(result);
    EXPECT_FALSE(tool.isLongRunningHint);
    EXPECT_TRUE(tool.subcommands["run"].isLongRunningHint);
    EXPECT_FALSE(tool.subcommands["version"].isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseFromJson_IsLongRunningHint_Priority_0400 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_IsLongRunningHint_0100
 * @tc.desc: TC (VM-4/INV-3) isLongRunningHint survives a ParseToJson/ParseFromJson round trip,
 *           tool level keeps declaration value and subcommand level keeps its own value
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_IsLongRunningHint_0100 start";

    nlohmann::json json = R"({
        "name": "ohos-roundtrip_ltr",
        "version": "1.0.0",
        "description": "Round trip isLongRunningHint",
        "executablePath": "/bin/roundtrip_ltr",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "isLongRunningHint": true,
        "hasSubCommand": true,
        "subcommands": {
            "run": {
                "description": "Run task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {},
                "isLongRunningHint": false
            },
            "watch": {
                "description": "Watch task",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })"_json;

    ToolInfo tool;
    ASSERT_TRUE(ToolInfo::ParseFromJson(json, tool));
    // "watch" is undeclared and stays false (no inheritance from the tool-level true)
    EXPECT_FALSE(tool.subcommands["watch"].isLongRunningHint);

    nlohmann::json serialized = tool.ParseToJson();
    ASSERT_TRUE(serialized.contains("isLongRunningHint"));
    EXPECT_EQ(serialized["isLongRunningHint"], true);
    ASSERT_TRUE(serialized.contains("subcommands"));
    EXPECT_EQ(serialized["subcommands"]["run"]["isLongRunningHint"], false);
    EXPECT_EQ(serialized["subcommands"]["watch"]["isLongRunningHint"], false);

    ToolInfo reparsed;
    ASSERT_TRUE(ToolInfo::ParseFromJson(serialized, reparsed));
    EXPECT_TRUE(reparsed.isLongRunningHint);
    EXPECT_FALSE(reparsed.subcommands["run"].isLongRunningHint);
    EXPECT_FALSE(reparsed.subcommands["watch"].isLongRunningHint);

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_IsLongRunningHint_0100 end";
}

/**
 * @tc.name: ToolInfo_ParseToJson_IsLongRunningHint_0200
 * @tc.desc: TC (VM-4/INV-1) isLongRunningHint is unconditionally serialized as false by default
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_ParseToJson_IsLongRunningHint_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_IsLongRunningHint_0200 start";

    ToolInfo tool;
    tool.name = "ohos-default_ltr";
    tool.version = "1.0.0";
    tool.description = "Default short running";
    tool.executablePath = "/bin/default_ltr";
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";

    nlohmann::json serialized = tool.ParseToJson();

    ASSERT_TRUE(serialized.contains("isLongRunningHint"));
    EXPECT_EQ(serialized["isLongRunningHint"], false);

    GTEST_LOG_(INFO) << "ToolInfo_ParseToJson_IsLongRunningHint_0200 end";
}

/**
 * @tc.name: ToolInfo_Marshalling_IsLongRunningHint_0100
 * @tc.desc: TC (VM-4/INV-3) isLongRunningHint survives a Parcel Marshalling/Unmarshalling round trip
 * @tc.type: FUNC
 */
HWTEST_F(ToolInfoTest, ToolInfo_Marshalling_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_IsLongRunningHint_0100 start";

    ToolInfo original;
    original.name = "ohos-parcel_ltr";
    original.version = "1.0.0";
    original.description = "Parcel round trip isLongRunningHint";
    original.executablePath = "/bin/parcel_ltr";
    original.inputSchema = "{}";
    original.outputSchema = "{}";
    original.eventSchemas = "{}";
    original.isLongRunningHint = true;
    original.hasSubCommand = true;
    SubCommandInfo longSubCmd;
    longSubCmd.description = "Long subcommand";
    longSubCmd.inputSchema = "{}";
    longSubCmd.outputSchema = "{}";
    longSubCmd.isLongRunningHint = true;
    original.subcommands["run"] = longSubCmd;
    SubCommandInfo shortSubCmd;
    shortSubCmd.description = "Short subcommand";
    shortSubCmd.inputSchema = "{}";
    shortSubCmd.outputSchema = "{}";
    original.subcommands["version"] = shortSubCmd;

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    ToolInfo *result = ToolInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->isLongRunningHint);
    ASSERT_EQ(result->subcommands.size(), 2u);
    EXPECT_TRUE(result->subcommands["run"].isLongRunningHint);
    EXPECT_FALSE(result->subcommands["version"].isLongRunningHint);

    delete result;

    GTEST_LOG_(INFO) << "ToolInfo_Marshalling_IsLongRunningHint_0100 end";
}

} // namespace CliTool
} // namespace OHOS
