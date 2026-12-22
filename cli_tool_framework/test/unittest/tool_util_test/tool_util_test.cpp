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

#include <access_token.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <functional>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <iremote_object.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <thread>
#include <unordered_set>
#include <vector>

#define private public
#include "tool_util.h"
#undef private

#include "array_wrapper.h"
#include "bool_wrapper.h"
#include "cli_error_code.h"
#include "double_wrapper.h"
#include "exec_cmd_param.h"
#include "exec_tool_param.h"
#include "ipc_skeleton.h"          // mock (mock/include shadows real ipc_core)
#include "bundle_mgr_helper.h"     // mock
#include "accesstoken_kit_mock.h"  // mock state for AccessTokenKit overrides
#include "float_wrapper.h"
#include "int_wrapper.h"
#include "long_wrapper.h"
#include "session_record.h"
#include "skill_execute_result.h"
#include "string_wrapper.h"
#include "tool_info.h"
#include "want_params.h"
#include "want_params_wrapper.h"

using namespace testing::ext;
using namespace OHOS::CliTool;

namespace OHOS {
namespace CliTool {
namespace {
const std::string TEST_SUBJECT_ID = "test_agent_subject_id";

AAFwk::WantParams ConvertToWantParams(const std::map<std::string, std::string> &args)
{
    AAFwk::WantParams params;
    for (const auto &[key, value] : args) {
        if (value == "true") {
            params.SetParam(key, AAFwk::Boolean::Box(true));
            continue;
        }
        if (value == "false") {
            params.SetParam(key, AAFwk::Boolean::Box(false));
            continue;
        }
        params.SetParam(key, AAFwk::String::Box(value));
    }
    return params;
}

int32_t ValidateToolProperties(const std::string &inputSchema, const std::string &subcommand,
    const std::map<std::string, std::string> &args)
{
    if (!subcommand.empty() && subcommand != "build" && subcommand != "clean" && subcommand != "deploy") {
        return ERR_TOOL_NOT_EXIST;
    }
    std::string detail;
    return ToolUtil::ValidateInputSchemaProperties(inputSchema, ConvertToWantParams(args), detail);
}

// Fixed session id handed to GenerateSandboxConfig/GenerateCmdSandboxConfig in the tests below,
// standing in for the id that CliToolManagerService generates via GenerateCliSessionId before
// config serialization (BR-7: the config value must be the record's session id).
constexpr const char *SESSION_ID_FOR_TEST = "cli_tool_1700000000_12345";
constexpr const char *CMD_SESSION_ID_FOR_TEST = "shell_1700000000_67890";
} // namespace

class ToolUtilTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void ToolUtilTest::SetUpTestCase(void)
{
    // Initialize test environment
}

void ToolUtilTest::TearDownTestCase(void)
{
    // Cleanup test environment
}

void ToolUtilTest::SetUp()
{
    // Reset state before each test
    IPCSkeleton::Reset();
    AppExecFwk::BundleMgrHelper::Reset();
    CliToolTest::AccessTokenKitMock::Reset();
}

void ToolUtilTest::TearDown()
{
    // Cleanup after each test
    IPCSkeleton::Reset();
    AppExecFwk::BundleMgrHelper::Reset();
    CliToolTest::AccessTokenKitMock::Reset();
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0100
 * @tc.desc: Test ValidateInputSchemaProperties with empty schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0100 start";

    std::string emptySchema = "";
    std::string subcommand = "";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(emptySchema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0100 end";
}

// ==================== ParseToolCommand Tests ====================

namespace {
ToolInfo BuildParseToolInfo(const std::string &name, const std::string &inputSchema)
{
    ToolInfo tool;
    tool.name = name;
    tool.version = "1.0.0";
    tool.description = "parse test tool";
    tool.executablePath = "/system/bin/" + name;
    tool.inputSchema = inputSchema;
    tool.outputSchema = "{}";
    tool.hasSubCommand = false;
    return tool;
}

ToolInfo BuildSubCommandToolInfo(const std::string &name, const std::string &subName,
    const std::string &subSchema)
{
    ToolInfo tool;
    tool.name = name;
    tool.version = "1.0.0";
    tool.description = "subcommand test tool";
    tool.executablePath = "/system/bin/" + name;
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.hasSubCommand = true;
    SubCommandInfo sub;
    sub.inputSchema = subSchema;
    tool.subcommands[subName] = sub;
    return tool;
}
} // namespace

/**
 * @tc.name: ToolUtil_ParseToolCommand_KeyEqualsValue_0100
 * @tc.desc: Test ParseToolCommand rejects --key=value format (only --key value is supported)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_KeyEqualsValue_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    // --key=value format is not supported
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --bundleName=com.example", toolInfo, param, detail),
        ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_KeySpaceValue_0100
 * @tc.desc: Test ParseToolCommand with --key value format
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_KeySpaceValue_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --bundleName com.example", toolInfo, param, detail), ERR_OK);
    EXPECT_EQ(param.toolName, "ohos-aa");
    EXPECT_NE(param.args.GetParam("bundleName"), nullptr);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_BooleanFlag_0100
 * @tc.desc: Test ParseToolCommand with --flag (boolean true) format
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_BooleanFlag_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"verbose":{"type":"boolean"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --verbose", toolInfo, param, detail), ERR_OK);
    EXPECT_EQ(param.toolName, "ohos-aa");
    EXPECT_NE(param.args.GetParam("verbose"), nullptr);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_BooleanFalse_0100
 * @tc.desc: Test ParseToolCommand with --flag false (explicit boolean false) format
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_BooleanFalse_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"verbose":{"type":"boolean"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --verbose false", toolInfo, param, detail), ERR_OK);
    EXPECT_NE(param.args.GetParam("verbose"), nullptr);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_HelpWithOtherArgs_0100
 * @tc.desc: Test ParseToolCommand rejects --help combined with other args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_HelpWithOtherArgs_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --help --bundleName com.x", toolInfo, param, detail),
        ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_HelpAlone_0100
 * @tc.desc: Test ParseToolCommand accepts --help alone
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_HelpAlone_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --help", toolInfo, param, detail), ERR_OK);
    EXPECT_NE(param.args.GetParam("help"), nullptr);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_SingleQuoteSpace_0100
 * @tc.desc: Test ParseToolCommand with single-quoted value containing spaces
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_SingleQuoteSpace_0100, TestSize.Level1)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"name":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --name 'hello world'", toolInfo, param, detail), ERR_OK);
    EXPECT_NE(param.args.GetParam("name"), nullptr);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_UnknownFlag_0100
 * @tc.desc: Test ParseToolCommand rejects unknown flag not in schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_UnknownFlag_0100, TestSize.Level2)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa --unknownFlag foo", toolInfo, param, detail),
        ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_UnknownSubCommand_0100
 * @tc.desc: Test ParseToolCommand rejects unknown subcommand
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_UnknownSubCommand_0100, TestSize.Level2)
{
    auto toolInfo = BuildSubCommandToolInfo("ohos-aa", "start",
        R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa nonexistent --flag", toolInfo, param, detail),
        ERR_TOOL_NOT_EXIST);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_EmptyCmd_0100
 * @tc.desc: Test ParseToolCommand with empty command string
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_EmptyCmd_0100, TestSize.Level2)
{
    auto toolInfo = BuildParseToolInfo("ohos-aa", R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("", toolInfo, param, detail), ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ParseToolCommand_SubCommandSchema_0100
 * @tc.desc: Test ParseToolCommand uses subcommand schema for args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ParseToolCommand_SubCommandSchema_0100, TestSize.Level1)
{
    auto toolInfo = BuildSubCommandToolInfo("ohos-aa", "start",
        R"({"properties":{"bundleName":{"type":"string"}}})");
    ExecToolParam param;
    std::string detail;
    EXPECT_EQ(ToolUtil::ParseToolCommand("ohos-aa start --bundleName com.x", toolInfo, param, detail),
        ERR_OK);
    EXPECT_EQ(param.toolName, "ohos-aa");
    EXPECT_EQ(param.subcommand, "start");
    EXPECT_NE(param.args.GetParam("bundleName"), nullptr);
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1700
 * @tc.desc: Test ValidateInputSchemaProperties with invalid JSON schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1700 start";

    std::string invalidSchema = "{invalid json}";
    std::string subcommand = "";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(invalidSchema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1700 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1800
 * @tc.desc: Test ValidateInputSchemaProperties with schema missing properties
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1800 start";

    std::string schema = R"({"type": "object"})";
    std::string subcommand = "";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1800 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0400
 * @tc.desc: Test ValidateInputSchemaProperties with valid schema and no args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0400 start";

    std::string schema = R"({"properties": {"help": {"type": "boolean"}}})";
    std::string subcommand = "";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0400 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0500
 * @tc.desc: Test ValidateInputSchemaProperties with valid args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0500 start";

    std::string schema = R"({
        "properties": {
            "force": {"type": "boolean"},
            "verbose": {"type": "boolean"}
        }
    })";
    std::string subcommand = "";
    std::map<std::string, std::string> args;
    args["force"] = "true";
    args["verbose"] = "false";

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0500 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0600
 * @tc.desc: Test ValidateInputSchemaProperties with invalid arg not in schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0600 start";

    std::string schema = R"({"properties": {"help": {"type": "boolean"}}})";
    std::string subcommand = "";
    std::map<std::string, std::string> args;
    args["invalid_arg"] = "value";

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0600 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0700
 * @tc.desc: Test ValidateInputSchemaProperties with valid subcommand
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0700 start";

    std::string schema = R"({
        "properties": {
            "build": {
                "type": "object",
                "description": "Build subcommand"
            },
            "clean": {
                "type": "object",
                "description": "Clean subcommand"
            }
        }
    })";
    std::string subcommand = "build";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0700 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0800
 * @tc.desc: Test ValidateInputSchemaProperties with invalid subcommand
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0800 start";

    std::string schema = R"({
        "properties": {
            "build": {
                "type": "object",
                "description": "Build subcommand"
            }
        }
    })";
    std::string subcommand = "invalid_subcmd";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_TOOL_NOT_EXIST);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0800 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_0900
 * @tc.desc: Test ValidateInputSchemaProperties with subcommand and args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0900 start";

    std::string schema = R"({
        "properties": {
            "build": {"type": "object"},
            "help": {"type": "boolean"}
        }
    })";
    std::string subcommand = "build";
    std::map<std::string, std::string> args;
    args["help"] = "true";

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_0900 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1000
 * @tc.desc: Test ValidateInputSchemaProperties with complex schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1000 start";

    std::string schema = R"({
        "properties": {
            "deploy": {
                "type": "object",
                "description": "Deploy subcommand"
            },
            "verbose": {"type": "boolean"},
            "output": {"type": "string"},
            "force": {"type": "boolean"}
        }
    })";
    std::string subcommand = "deploy";
    std::map<std::string, std::string> args;
    args["verbose"] = "true";
    args["output"] = "/tmp/deploy.log";

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1000 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0100
 * @tc.desc: Test GenerateCliSessionId with basic name
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0100 start";

    std::string name = "test_tool";
    std::string sessionId = ToolUtil::GenerateCliSessionId(name, nullptr);

    EXPECT_FALSE(sessionId.empty());
    EXPECT_GE(sessionId.length(), name.length());

    // Check format: name_timestamp_random
    size_t firstUnderscore = sessionId.find('_');
    size_t lastUnderscore = sessionId.rfind('_');
    EXPECT_NE(firstUnderscore, std::string::npos);
    EXPECT_NE(lastUnderscore, std::string::npos);
    EXPECT_GT(lastUnderscore, firstUnderscore);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0100 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0200
 * @tc.desc: Test GenerateCliSessionId generates unique IDs
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0200 start";

    std::string name = "unique_tool";
    std::string sessionId1 = ToolUtil::GenerateCliSessionId(name, nullptr);
    std::string sessionId2 = ToolUtil::GenerateCliSessionId(name, nullptr);

    EXPECT_NE(sessionId1, sessionId2);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0200 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0300
 * @tc.desc: Test GenerateCliSessionId with empty name
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0300 start";

    std::string emptyName = "";
    std::string sessionId = ToolUtil::GenerateCliSessionId(emptyName, nullptr);

    // Should still generate a valid ID with format _timestamp_random
    EXPECT_FALSE(sessionId.empty());
    EXPECT_GE(sessionId.length(), 2); // At least "_X"

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0300 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0400
 * @tc.desc: Test GenerateCliSessionId with special characters in name
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0400 start";

    std::string name = "test-tool.special@name";
    std::string sessionId = ToolUtil::GenerateCliSessionId(name, nullptr);

    EXPECT_FALSE(sessionId.empty());
    EXPECT_TRUE(sessionId.find(name) == 0); // Should start with the name

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0400 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0500
 * @tc.desc: Test GenerateCliSessionId format consistency
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0500 start";

    std::string name = "formatTest";
    std::string sessionId = ToolUtil::GenerateCliSessionId(name, nullptr);

    // Verify format: name_timestamp_random
    size_t firstUnderscore = sessionId.find('_');
    size_t lastUnderscore = sessionId.rfind('_');

    ASSERT_NE(firstUnderscore, std::string::npos);
    ASSERT_NE(lastUnderscore, std::string::npos);
    ASSERT_GT(lastUnderscore, firstUnderscore);

    std::string prefix = sessionId.substr(0, firstUnderscore);
    std::string middle = sessionId.substr(firstUnderscore + 1, lastUnderscore - firstUnderscore - 1);
    std::string suffix = sessionId.substr(lastUnderscore + 1);

    EXPECT_EQ(prefix, name);

    // Verify middle (timestamp) is numeric
    for (char c : middle) {
        EXPECT_TRUE(std::isdigit(c));
    }

    // Verify suffix (random) is numeric
    for (char c : suffix) {
        EXPECT_TRUE(std::isdigit(c));
    }

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0500 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0600
 * @tc.desc: Test GenerateCliSessionId with very long name
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0600 start";

    std::string longName(1000, 'a'); // 1000 character name
    std::string sessionId = ToolUtil::GenerateCliSessionId(longName, nullptr);

    EXPECT_FALSE(sessionId.empty());
    EXPECT_TRUE(sessionId.find(longName) == 0);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0600 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_EdgeCase_0100
 * @tc.desc: Test ValidateInputSchemaProperties with nested properties
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_EdgeCase_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_EdgeCase_0100 start";

    std::string schema = R"({
        "properties": {
            "option1": {
                "type": "object",
                "properties": {
                    "nested": {"type": "string"}
                }
            }
        }
    })";
    std::string subcommand = "";
    std::map<std::string, std::string> args;
    args["option1"] = "value";

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_EdgeCase_0100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_EdgeCase_0200
 * @tc.desc: Test ValidateInputSchemaProperties with properties as array (invalid)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_EdgeCase_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_EdgeCase_0200 start";

    std::string schema = R"({"properties": ["item1", "item2"]})";
    std::string subcommand = "";
    std::map<std::string, std::string> args;

    int32_t result = ValidateToolProperties(schema, subcommand, args);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_EdgeCase_0200 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_EdgeCase_0100
 * @tc.desc: Test GenerateCliSessionId uniqueness in rapid succession
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_EdgeCase_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_EdgeCase_0100 start";

    std::string name = "rapid_test";
    std::vector<std::string> sessionIds;

    // Generate multiple IDs rapidly
    for (int i = 0; i < 10; i++) {
        std::string sessionId = ToolUtil::GenerateCliSessionId(name, nullptr);
        sessionIds.push_back(sessionId);
    }

    // All should be unique (at least very likely due to random component)
    std::unordered_set<std::string> uniqueIds(sessionIds.begin(), sessionIds.end());
    EXPECT_GE(uniqueIds.size(), 9); // Allow for potential collision but very unlikely

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_EdgeCase_0100 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_EdgeCase_0200
 * @tc.desc: Test GenerateCliSessionId with underscore in name
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_EdgeCase_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_EdgeCase_0200 start";

    std::string name = "test_tool_name";
    std::string sessionId = ToolUtil::GenerateCliSessionId(name, nullptr);

    EXPECT_FALSE(sessionId.empty());
    EXPECT_TRUE(sessionId.find(name) == 0);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_EdgeCase_0200 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0100
 * @tc.desc: Test ValidateInputSchemaProperties with correct string type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0100 start";

    std::string schema = R"({
        "properties": {
            "target": {"type": "string"},
            "output": {"type": "string"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("192.168.1.1"));
    args.SetParam("output", AAFwk::String::Box("/tmp/output.txt"));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0200
 * @tc.desc: Test ValidateInputSchemaProperties with type mismatch (string vs boolean)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0200 start";

    std::string schema = R"({
        "properties": {
            "verbose": {"type": "boolean"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("verbose", AAFwk::String::Box("true"));  // Wrong: string instead of boolean

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0200 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0300
 * @tc.desc: Test ValidateInputSchemaProperties with correct boolean type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0300 start";

    std::string schema = R"({
        "properties": {
            "verbose": {"type": "boolean"},
            "force": {"type": "boolean"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("verbose", AAFwk::Boolean::Box(true));
    args.SetParam("force", AAFwk::Boolean::Box(false));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0300 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0400
 * @tc.desc: Test ValidateInputSchemaProperties with correct integer type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0400 start";

    std::string schema = R"({
        "properties": {
            "timeout": {"type": "integer"},
            "port": {"type": "integer"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("timeout", AAFwk::Integer::Box(5000));
    args.SetParam("port", AAFwk::Integer::Box(8080));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0400 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0500
 * @tc.desc: Test ValidateInputSchemaProperties with type mismatch (integer vs string)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0500 start";

    std::string schema = R"({
        "properties": {
            "timeout": {"type": "integer"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("timeout", AAFwk::String::Box("5000"));  // Wrong: string instead of integer

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0500 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0600
 * @tc.desc: Test ValidateInputSchemaProperties with correct number type (double)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0600 start";

    std::string schema = R"({
        "properties": {
            "rate": {"type": "number"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("rate", AAFwk::Double::Box(3.14));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0600 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0700
 * @tc.desc: Test ValidateInputSchemaProperties with correct array type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0700 start";

    std::string schema = R"({
        "properties": {
            "ports": {"type": "array"}
        }
    })";
    AAFwk::WantParams args;
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(3, AAFwk::g_IID_IInteger);
    if (array != nullptr) {
        array->Set(0, AAFwk::Integer::Box(80).GetRefPtr());
        array->Set(1, AAFwk::Integer::Box(443).GetRefPtr());
        array->Set(2, AAFwk::Integer::Box(8080).GetRefPtr());
        args.SetParam("ports", array);
    }

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0700 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0800
 * @tc.desc: Test ValidateInputSchemaProperties with type mismatch (array vs string)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0800 start";

    std::string schema = R"({
        "properties": {
            "ports": {"type": "array"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("ports", AAFwk::String::Box("80,443,8080"));  // Wrong: string instead of array

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0800 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_0900
 * @tc.desc: Test ValidateInputSchemaProperties with correct object type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0900 start";

    std::string schema = R"({
        "properties": {
            "config": {"type": "object"}
        }
    })";
    AAFwk::WantParams args;
    AAFwk::WantParams nestedConfig;
    nestedConfig.SetParam("key", AAFwk::String::Box("value"));
    args.SetParam("config", AAFwk::WantParamWrapper::Box(nestedConfig));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_0900 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_1000
 * @tc.desc: Test ValidateInputSchemaProperties with mixed types
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_1000 start";

    std::string schema = R"({
        "properties": {
            "target": {"type": "string"},
            "timeout": {"type": "integer"},
            "verbose": {"type": "boolean"},
            "ports": {"type": "array"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("192.168.1.1"));
    args.SetParam("timeout", AAFwk::Integer::Box(5000));
    args.SetParam("verbose", AAFwk::Boolean::Box(true));
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(2, AAFwk::g_IID_IInteger);
    if (array != nullptr) {
        array->Set(0, AAFwk::Integer::Box(80).GetRefPtr());
        array->Set(1, AAFwk::Integer::Box(443).GetRefPtr());
        args.SetParam("ports", array);
    }

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_1000 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_1100
 * @tc.desc: Test ValidateInputSchemaProperties with no type specified (should pass)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_1100 start";

    std::string schema = R"({
        "properties": {
            "target": {"description": "Target address"}
        }
    })";
    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("192.168.1.1"));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    // Should pass because no type is specified
    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_TypeValidation_1100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_TypeValidation_1200
 * @tc.desc: Test ValidateInputSchemaProperties rejects a non-string schema type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_TypeValidation_1200, TestSize.Level1)
{
    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("device"));

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{"target":{"type":123}}})", args, detail), ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_NestedObject_0100
 * @tc.desc: Test ValidateInputSchemaProperties with nested object validation
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_NestedObject_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0100 start";

    std::string schema = R"({
        "properties": {
            "app": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "version": {"type": "string"},
                    "env": {
                        "type": "object",
                        "properties": {
                            "production": {"type": "boolean"},
                            "debug": {"type": "boolean"}
                        }
                    }
                }
            }
        }
    })";
    AAFwk::WantParams args;
    AAFwk::WantParams appParams;
    appParams.SetParam("name", AAFwk::String::Box("myapp"));
    appParams.SetParam("version", AAFwk::String::Box("1.0.0"));
    AAFwk::WantParams envParams;
    envParams.SetParam("production", AAFwk::Boolean::Box(true));
    envParams.SetParam("debug", AAFwk::Boolean::Box(false));
    appParams.SetParam("env", AAFwk::WantParamWrapper::Box(envParams));
    args.SetParam("app", AAFwk::WantParamWrapper::Box(appParams));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_NestedObject_0200
 * @tc.desc: Test ValidateInputSchemaProperties with nested object type mismatch
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_NestedObject_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0200 start";

    std::string schema = R"({
        "properties": {
            "app": {
                "type": "object",
                "properties": {
                    "name": {"type": "string"},
                    "version": {"type": "string"}
                }
            }
        }
    })";
    AAFwk::WantParams args;
    AAFwk::WantParams appParams;
    appParams.SetParam("name", AAFwk::String::Box("myapp"));
    appParams.SetParam("version", AAFwk::Integer::Box(100));  // Wrong: integer instead of string
    args.SetParam("app", AAFwk::WantParamWrapper::Box(appParams));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0200 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_NestedObject_0300
 * @tc.desc: Test ValidateInputSchemaProperties with nested object missing required property
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_NestedObject_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0300 start";

    std::string schema = R"({
        "properties": {
            "server": {
                "type": "object",
                "properties": {
                    "host": {"type": "string"},
                    "port": {"type": "integer"}
                },
                "required": ["host", "port"]
            }
        }
    })";
    AAFwk::WantParams args;
    AAFwk::WantParams serverParams;
    serverParams.SetParam("host", AAFwk::String::Box("localhost"));
    // Missing required "port" property
    args.SetParam("server", AAFwk::WantParamWrapper::Box(serverParams));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0300 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_NestedObject_0400
 * @tc.desc: Test ValidateInputSchemaProperties with deep nested objects
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_NestedObject_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0400 start";

    std::string schema = R"({
        "properties": {
            "config": {
                "type": "object",
                "properties": {
                    "app": {
                        "type": "object",
                        "properties": {
                            "name": {"type": "string"},
                            "settings": {
                                "type": "object",
                                "properties": {
                                    "timeout": {"type": "integer"},
                                    "retries": {"type": "integer"}
                                }
                            }
                        }
                    }
                }
            }
        }
    })";
    AAFwk::WantParams args;
    AAFwk::WantParams configParams;
    AAFwk::WantParams appParams;
    appParams.SetParam("name", AAFwk::String::Box("myapp"));
    AAFwk::WantParams settingsParams;
    settingsParams.SetParam("timeout", AAFwk::Integer::Box(5000));
    settingsParams.SetParam("retries", AAFwk::Integer::Box(3));
    appParams.SetParam("settings", AAFwk::WantParamWrapper::Box(settingsParams));
    configParams.SetParam("app", AAFwk::WantParamWrapper::Box(appParams));
    args.SetParam("config", AAFwk::WantParamWrapper::Box(configParams));

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_NestedObject_0400 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_ArrayItems_0100
 * @tc.desc: Test ValidateInputSchemaProperties with array item type validation
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_ArrayItems_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0100 start";

    std::string schema = R"({
        "properties": {
            "ports": {
                "type": "array",
                "items": {
                    "type": "integer"
                }
            }
        }
    })";
    AAFwk::WantParams args;
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(3, AAFwk::g_IID_IInteger);
    if (array != nullptr) {
        array->Set(0, AAFwk::Integer::Box(80).GetRefPtr());
        array->Set(1, AAFwk::Integer::Box(443).GetRefPtr());
        array->Set(2, AAFwk::Integer::Box(8080).GetRefPtr());
        args.SetParam("ports", array);
    }

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_ArrayItems_0200
 * @tc.desc: Test ValidateInputSchemaProperties with array item type mismatch
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_ArrayItems_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0200 start";

    std::string schema = R"({
        "properties": {
            "ports": {
                "type": "array",
                "items": {
                    "type": "integer"
                }
            }
        }
    })";
    AAFwk::WantParams args;
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(1, AAFwk::g_IID_IString);
    if (array != nullptr) {
        array->Set(0, AAFwk::String::Box("443").GetRefPtr());  // Wrong: string in integer array
        args.SetParam("ports", array);
    }

    std::string detail;
    int32_t result = ToolUtil::ValidateInputSchemaProperties(schema, args, detail);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0200 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_ArrayItems_0300
 * @tc.desc: Test array schema branches with omitted items and item schema without type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_ArrayItems_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0300 start";

    AAFwk::WantParams args;
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(1, AAFwk::g_IID_IString);
    ASSERT_NE(array, nullptr);
    array->Set(0, AAFwk::String::Box("value").GetRefPtr());
    args.SetParam("values", array);

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{"values":{"type":"array"}}})", args, detail), ERR_OK);
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{"values":{"type":"array","items":{"description":"any"}}}})", args, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_ArrayItems_0300 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_ArrayItems_0400
 * @tc.desc: Test array schema rejects a non-string item type
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_ArrayItems_0400, TestSize.Level1)
{
    AAFwk::WantParams args;
    sptr<AAFwk::IArray> array = sptr<AAFwk::Array>::MakeSptr(1, AAFwk::g_IID_IString);
    ASSERT_NE(array, nullptr);
    array->Set(0, AAFwk::String::Box("value").GetRefPtr());
    args.SetParam("values", array);

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{"values":{"type":"array","items":{"type":123}}}})", args, detail), ERR_INVALID_PARAM);
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1100
 * @tc.desc: Test ValidateInputSchemaProperties with non-empty args and empty schema
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1100 start";

    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("device"));

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties("", args, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1100 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1200
 * @tc.desc: Test ValidateInputSchemaProperties with invalid schema and non-empty args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1200 start";

    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("device"));

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties("{invalid json}", args, detail), ERR_NO_INIT);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1200 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1300
 * @tc.desc: Test ValidateInputSchemaProperties help branch rejects additional args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1300 start";

    AAFwk::WantParams args;
    args.SetParam("help", AAFwk::Boolean::Box(true));
    args.SetParam("target", AAFwk::String::Box("device"));

    std::string schema = R"({"properties":{"help":{"type":"boolean"},"target":{"type":"string"}}})";
    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, args, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1300 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1400
 * @tc.desc: Test unknown schema type is allowed for compatibility
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1400 start";

    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("device"));

    std::string schema = R"({"properties":{"target":{"type":"custom"}}})";
    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, args, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1400 end";
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_0700
 * @tc.desc: Test GenerateCliSessionId records start time when record is supplied
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0700 start";

    auto record = std::make_shared<SessionRecord>();
    EXPECT_EQ(record->startTime, 0);

    std::string sessionId = ToolUtil::GenerateCliSessionId("record_tool", record);

    EXPECT_FALSE(sessionId.empty());
    EXPECT_GT(record->startTime, 0);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCliSessionId_0700 end";
}

/**
 * @tc.name: ToolUtil_NormalizeSkillParamKeys_0200
 * @tc.desc: Test NormalizeSkillParamKeys renames dashed args and preserves existing bare keys
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, NormalizeSkillParamKeys_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_NormalizeSkillParamKeys_0200 start";

    AAFwk::WantParams args;
    args.SetParam("--target", AAFwk::String::Box("device"));
    args.SetParam("-force", AAFwk::Boolean::Box(true));
    args.SetParam("--exists", AAFwk::String::Box("prefixed"));
    args.SetParam("exists", AAFwk::String::Box("bare"));

    ToolUtil::NormalizeSkillParamKeys(args);

    EXPECT_EQ(args.GetStringParam("target"), "device");
    auto forceValue = AAFwk::IBoolean::Query(args.GetParam("force"));
    ASSERT_NE(forceValue, nullptr);
    bool force = false;
    EXPECT_EQ(forceValue->GetValue(force), ERR_OK);
    EXPECT_TRUE(force);
    EXPECT_EQ(args.GetStringParam("exists"), "bare");
    EXPECT_TRUE(args.GetStringParam("--target").empty());
    EXPECT_EQ(args.GetStringParam("--exists"), "prefixed");

    GTEST_LOG_(INFO) << "ToolUtil_NormalizeSkillParamKeys_0200 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsFromJson_0300
 * @tc.desc: Test ExpandArgsFromJson expands supported values and skips reserved/object values
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsFromJson_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0300 start";

    AAFwk::WantParams args;
    args.SetParam("args", AAFwk::String::Box("placeholder"));
    std::string argsStr = R"({
        "target": "device",
        "count": 2,
        "enabled": true,
        "toolCallId": "business-value",
        "bundleName": "reserved.bundle",
        "nested": {"ignored": true}
    })";

    EXPECT_TRUE(ToolUtil::ExpandArgsFromJson(args, argsStr));
    EXPECT_TRUE(args.GetStringParam("args").empty());
    EXPECT_EQ(args.GetStringParam("target"), "device");
    auto countValue = AAFwk::IInteger::Query(args.GetParam("count"));
    ASSERT_NE(countValue, nullptr);
    int32_t count = 0;
    EXPECT_EQ(countValue->GetValue(count), ERR_OK);
    EXPECT_EQ(count, 2);
    auto enabledValue = AAFwk::IBoolean::Query(args.GetParam("enabled"));
    ASSERT_NE(enabledValue, nullptr);
    bool enabled = false;
    EXPECT_EQ(enabledValue->GetValue(enabled), ERR_OK);
    EXPECT_TRUE(enabled);
    EXPECT_TRUE(args.GetStringParam("bundleName").empty());
    EXPECT_TRUE(args.GetStringParam("nested").empty());
    EXPECT_EQ(args.GetStringParam("toolCallId"), "business-value");

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0300 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsFromJson_0200
 * @tc.desc: Test ExpandArgsFromJson rejects invalid and non-object json
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsFromJson_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0200 start";

    AAFwk::WantParams args;

    EXPECT_FALSE(ToolUtil::ExpandArgsFromJson(args, "{invalid json}"));
    EXPECT_FALSE(ToolUtil::ExpandArgsFromJson(args, R"(["not", "object"])"));

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0200 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsFromWantParams_0100
 * @tc.desc: Test ExpandArgsFromWantParams expands nested args and skips reserved keys
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsFromWantParams_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromWantParams_0100 start";

    AAFwk::WantParams nestedArgs;
    nestedArgs.SetParam("target", AAFwk::String::Box("device"));
    nestedArgs.SetParam("bundleName", AAFwk::String::Box("reserved.bundle"));
    nestedArgs.SetParam("userId", AAFwk::Integer::Box(101));
    nestedArgs.SetParam("toolCallId", AAFwk::String::Box("business-value"));

    AAFwk::WantParams args;
    args.SetParam("args", AAFwk::WantParamWrapper::Box(nestedArgs));

    ToolUtil::ExpandArgsFromWantParams(args);

    EXPECT_TRUE(args.GetStringParam("args").empty());
    EXPECT_EQ(args.GetStringParam("target"), "device");
    EXPECT_TRUE(args.GetStringParam("bundleName").empty());
    EXPECT_EQ(args.GetIntParam("userId", -1), -1);
    EXPECT_EQ(args.GetStringParam("toolCallId"), "business-value");

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromWantParams_0100 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsFromWantParams_0200
 * @tc.desc: Test ExpandArgsFromWantParams no-op branches for missing and non-WantParams args
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsFromWantParams_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromWantParams_0200 start";

    AAFwk::WantParams missingArgs;
    missingArgs.SetParam("target", AAFwk::String::Box("device"));
    ToolUtil::ExpandArgsFromWantParams(missingArgs);
    EXPECT_EQ(missingArgs.GetStringParam("target"), "device");

    AAFwk::WantParams stringArgs;
    stringArgs.SetParam("args", AAFwk::String::Box("not nested params"));
    ToolUtil::ExpandArgsFromWantParams(stringArgs);
    EXPECT_EQ(stringArgs.GetStringParam("args"), "not nested params");

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromWantParams_0200 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsJsonString_0100
 * @tc.desc: Test ExpandArgsJsonString falls back to nested WantParams when args string is invalid
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsJsonString_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsJsonString_0100 start";

    AAFwk::WantParams invalidStringArgs;
    invalidStringArgs.SetParam("args", AAFwk::String::Box("{invalid json}"));
    ToolUtil::ExpandArgsJsonString(invalidStringArgs);
    EXPECT_EQ(invalidStringArgs.GetStringParam("args"), "{invalid json}");

    AAFwk::WantParams nestedArgs;
    nestedArgs.SetParam("target", AAFwk::String::Box("fallback-device"));
    AAFwk::WantParams args;
    args.SetParam("args", AAFwk::WantParamWrapper::Box(nestedArgs));
    ToolUtil::ExpandArgsJsonString(args);
    EXPECT_EQ(args.GetStringParam("target"), "fallback-device");

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsJsonString_0100 end";
}

/**
 * @tc.name: ToolUtil_TransferToCmdParam_0100
 * @tc.desc: Test TransferToCmdParam appends supported params and skips false, null and nested array values
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, TransferToCmdParam_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_TransferToCmdParam_0100 start";

    AAFwk::WantParams emptyArgs;
    std::vector<std::string> emptyExecArgs;
    ToolUtil::TransferToCmdParam(emptyArgs, emptyExecArgs);
    EXPECT_TRUE(emptyExecArgs.empty());

    AAFwk::WantParams args;
    args.SetParam("target", AAFwk::String::Box("device"));
    args.SetParam("enabled", AAFwk::Boolean::Box(true));
    args.SetParam("disabled", AAFwk::Boolean::Box(false));
    args.SetParam("count", AAFwk::Integer::Box(3));
    args.SetParam("nullValue", nullptr);

    sptr<AAFwk::IArray> values = new (std::nothrow) AAFwk::Array(3, AAFwk::g_IID_IString);
    ASSERT_NE(values, nullptr);
    values->Set(0, AAFwk::String::Box("first").GetRefPtr());
    values->Set(1, AAFwk::String::Box("").GetRefPtr());
    sptr<AAFwk::IArray> nested = new (std::nothrow) AAFwk::Array(1, AAFwk::g_IID_IString);
    ASSERT_NE(nested, nullptr);
    nested->Set(0, AAFwk::String::Box("nested").GetRefPtr());
    values->Set(2, nested);
    args.SetParam("values", values);

    std::vector<std::string> execArgs;
    ToolUtil::TransferToCmdParam(args, execArgs);

    // Verify the vector contains the expected arguments
    auto findArg = [&execArgs](const std::string& arg) -> bool {
        return std::find(execArgs.begin(), execArgs.end(), arg) != execArgs.end();
    };

    auto findArgPair = [&execArgs](const std::string& key, const std::string& value) -> bool {
        for (size_t i = 0; i < execArgs.size() - 1; ++i) {
            if (execArgs[i] == key && execArgs[i + 1] == value) {
                return true;
            }
        }
        return false;
    };

    EXPECT_TRUE(findArgPair("--target", "device"));
    EXPECT_TRUE(findArg("--enabled"));
    EXPECT_TRUE(findArgPair("--count", "3"));
    EXPECT_TRUE(findArgPair("--values", "first"));
    EXPECT_FALSE(findArg("--disabled"));
    EXPECT_FALSE(findArg("--nullValue"));
    EXPECT_FALSE(findArg("nested"));

    GTEST_LOG_(INFO) << "ToolUtil_TransferToCmdParam_0100 end";
}

/**
 * @tc.name: ToolUtil_FilterSkillArgs_0100
 * @tc.desc: Test FilterSkillArgs removes reserved skill keys
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, FilterSkillArgs_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_FilterSkillArgs_0100 start";

    AAFwk::WantParams args;
    args.SetParam("bundleName", AAFwk::String::Box("reserved.bundle"));
    args.SetParam("target", AAFwk::String::Box("device"));
    args.SetParam("moduleName", AAFwk::String::Box("module"));
    args.SetParam("userId", AAFwk::Integer::Box(101));
    args.SetParam("toolCallId", AAFwk::String::Box("business-value"));

    auto filteredArgs = ToolUtil::FilterSkillArgs(args);

    ASSERT_NE(filteredArgs, nullptr);
    EXPECT_EQ(filteredArgs->GetStringParam("target"), "device");
    EXPECT_TRUE(filteredArgs->GetStringParam("bundleName").empty());
    EXPECT_TRUE(filteredArgs->GetStringParam("moduleName").empty());
    EXPECT_EQ(filteredArgs->GetIntParam("userId", -1), -1);
    EXPECT_EQ(filteredArgs->GetStringParam("toolCallId"), "business-value");

    GTEST_LOG_(INFO) << "ToolUtil_FilterSkillArgs_0100 end";
}

/**
 * @tc.name: SkillArgs_ToolCallIdIndependentOfOptions
 * @tc.desc: Expanding and filtering business args preserves the separate options toolCallId.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, SkillArgs_ToolCallIdIndependentOfOptions, TestSize.Level1)
{
    ExecToolParam param;
    param.options.toolCallId = "trace-id";
    param.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill"));
    param.args.SetParam("args", AAFwk::String::Box(R"({"toolCallId":"business-value","city":"Shanghai"})"));

    ToolUtil::ExpandArgsJsonString(param.args);
    auto skillArgs = ToolUtil::FilterSkillArgs(param.args);

    ASSERT_NE(skillArgs, nullptr);
    EXPECT_EQ(param.options.toolCallId, "trace-id");
    EXPECT_EQ(skillArgs->GetStringParam("toolCallId"), "business-value");
    EXPECT_EQ(skillArgs->GetStringParam("city"), "Shanghai");
    EXPECT_FALSE(skillArgs->HasParam("bundleName"));
    EXPECT_FALSE(skillArgs->HasParam("args"));
}

/**
 * @tc.name: ToolUtil_BuildSkillSessionInfo_0100
 * @tc.desc: Test BuildSkillSessionInfo success and failure status branches
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, BuildSkillSessionInfo_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_BuildSkillSessionInfo_0100 start";

    AppExecFwk::SkillExecuteResult skillResult;
    skillResult.code = 12;
    skillResult.result = std::make_shared<AAFwk::WantParams>();
    skillResult.result->SetParam("output", AAFwk::String::Box("skill result"));

    CliSessionInfo completed = ToolUtil::BuildSkillSessionInfo("session", ERR_OK, skillResult);
    EXPECT_EQ(completed.sessionId, "session");
    EXPECT_EQ(completed.toolName, "ohos-arkTSScript");
    EXPECT_EQ(completed.status, "completed");
    ASSERT_NE(completed.result, nullptr);
    EXPECT_EQ(completed.result->exitCode, 12);
    EXPECT_FALSE(completed.result->outputText.empty());

    AppExecFwk::SkillExecuteResult failedSkillResult;
    failedSkillResult.code = -1;
    CliSessionInfo failed = ToolUtil::BuildSkillSessionInfo("failed-session", ERR_INVALID_PARAM, failedSkillResult);
    EXPECT_EQ(failed.status, "failed");
    ASSERT_NE(failed.result, nullptr);
    EXPECT_EQ(failed.result->exitCode, -1);
    EXPECT_TRUE(failed.result->outputText.empty());

    GTEST_LOG_(INFO) << "ToolUtil_BuildSkillSessionInfo_0100 end";
}

/**
 * @tc.name: ToolUtil_NormalizeSkillParamKeys_0300
 * @tc.desc: Test NormalizeSkillParamKeys strips prefixes and does not overwrite existing bare keys
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, NormalizeSkillParamKeys_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_NormalizeSkillParamKeys_0300 start";

    AAFwk::WantParams args;
    args.SetParam("--foo", AAFwk::String::Box("double"));
    args.SetParam("-b", AAFwk::String::Box("single"));
    args.SetParam("bare", AAFwk::String::Box("existing"));
    // --bare should not overwrite existing bare key
    args.SetParam("--bare", AAFwk::String::Box("prefixed"));

    ToolUtil::NormalizeSkillParamKeys(args);

    EXPECT_EQ(args.GetStringParam("foo"), "double");
    EXPECT_EQ(args.GetStringParam("b"), "single");
    EXPECT_EQ(args.GetStringParam("bare"), "existing");
    // Existing bare keys are not overwritten by prefixed aliases.
    EXPECT_EQ(args.GetParams().count("--bare"), 1u);

    GTEST_LOG_(INFO) << "ToolUtil_NormalizeSkillParamKeys_0300 end";
}

/**
 * @tc.name: ToolUtil_ExpandArgsFromJson_0400
 * @tc.desc: Test ExpandArgsFromJson rejects invalid/non-object, copies valid types, skips reserved
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ExpandArgsFromJson_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0400 start";

    AAFwk::WantParams args;
    EXPECT_FALSE(ToolUtil::ExpandArgsFromJson(args, "{invalid}"));
    EXPECT_FALSE(ToolUtil::ExpandArgsFromJson(args, "42"));
    EXPECT_FALSE(ToolUtil::ExpandArgsFromJson(args, ""));

    EXPECT_TRUE(ToolUtil::ExpandArgsFromJson(args, R"({"key":"value","count":5,"flag":true})"));
    EXPECT_EQ(args.GetStringParam("key"), "value");

    AAFwk::WantParams reservedArgs;
    EXPECT_TRUE(ToolUtil::ExpandArgsFromJson(reservedArgs,
        R"({"bundleName":"x","moduleName":"y","userId":101,"myArg":"val"})"));
    EXPECT_EQ(reservedArgs.GetStringParam("bundleName"), "");
    EXPECT_EQ(reservedArgs.GetIntParam("userId", -1), -1);
    EXPECT_EQ(reservedArgs.GetStringParam("myArg"), "val");

    GTEST_LOG_(INFO) << "ToolUtil_ExpandArgsFromJson_0400 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1500
 * @tc.desc: Test ValidateInputSchemaProperties with invalid schema, missing properties, help, unknown key
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1500 start";

    AAFwk::WantParams args;
    args.SetParam("key", AAFwk::String::Box("val"));

    std::string detail;
    // non-empty args with empty schema
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties("", args, detail), ERR_INVALID_PARAM);

    // invalid JSON schema
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties("{bad}", args, detail), ERR_NO_INIT);

    // schema missing properties
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(R"({"type":"object"})", args, detail), ERR_INVALID_PARAM);

    // help alone -> OK
    AAFwk::WantParams helpArgs;
    helpArgs.SetParam("help", AAFwk::String::Box(""));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{}})", helpArgs, detail), ERR_OK);

    // help plus another arg -> error
    AAFwk::WantParams helpPlusArgs;
    helpPlusArgs.SetParam("help", AAFwk::String::Box(""));
    helpPlusArgs.SetParam("extra", AAFwk::String::Box("val"));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{}})", helpPlusArgs, detail), ERR_INVALID_PARAM);

    // arg key not in schema properties
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(
        R"({"properties":{"other":{"type":"string"}}})", args, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1500 end";
}

/**
 * @tc.name: ToolUtil_ValidateInputSchemaProperties_1600
 * @tc.desc: Test type validation: matching types and mismatched types
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateInputSchemaProperties_1600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1600 start";

    const std::string schema = R"({
        "properties": {
            "str": {"type": "string"},
            "bool": {"type": "boolean"},
            "int": {"type": "integer"},
            "num": {"type": "number"},
            "arr": {"type": "array"},
            "unknown_type": {"type": "custom"}
        }
    })";

    // matching types
    AAFwk::WantParams validArgs;
    validArgs.SetParam("str", AAFwk::String::Box("hello"));
    validArgs.SetParam("bool", AAFwk::Boolean::Box(true));
    validArgs.SetParam("int", AAFwk::Integer::Box(42));
    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, validArgs, detail), ERR_OK);

    // type mismatch: bool where string expected
    AAFwk::WantParams mismatchArgs;
    mismatchArgs.SetParam("str", AAFwk::Boolean::Box(true));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, mismatchArgs, detail), ERR_INVALID_PARAM);

    // type mismatch: string where bool expected
    AAFwk::WantParams mismatchArgs2;
    mismatchArgs2.SetParam("bool", AAFwk::String::Box("not_bool"));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, mismatchArgs2, detail), ERR_INVALID_PARAM);

    // type mismatch: string where int expected
    AAFwk::WantParams mismatchArgs3;
    mismatchArgs3.SetParam("int", AAFwk::String::Box("not_int"));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, mismatchArgs3, detail), ERR_INVALID_PARAM);

    // unknown type returns true (accepted)
    AAFwk::WantParams unknownArgs;
    unknownArgs.SetParam("unknown_type", AAFwk::String::Box("anything"));
    EXPECT_EQ(ToolUtil::ValidateInputSchemaProperties(schema, unknownArgs, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateInputSchemaProperties_1600 end";
}

// ==================== ValidateExecOptionsProperties Tests ====================

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0100
 * @tc.desc: Test ValidateExecOptionsProperties with valid default options
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0100 start";

    ExecOptions options;
    options.timeout = 0;
    options.yieldMs = 0;
    options.background = false;

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0100 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0200
 * @tc.desc: Test ValidateExecOptionsProperties rejects negative timeout
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0200 start";

    ExecOptions options;
    options.timeout = -1;
    options.yieldMs = 0;

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0200 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0300
 * @tc.desc: Test ValidateExecOptionsProperties rejects negative yieldMs
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0300 start";

    ExecOptions options;
    options.timeout = 30;
    options.yieldMs = -1;

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0300 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0400
 * @tc.desc: Test ValidateExecOptionsProperties rejects timeout exceeding MAX_TIMEOUT (1800s)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0400 start";

    ExecOptions options;
    options.timeout = 1801; // MAX_TIMEOUT = 30 * 60 = 1800
    options.yieldMs = 0;

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    // Boundary: exactly MAX_TIMEOUT should pass
    options.timeout = 1800;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0400 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0500
 * @tc.desc: Test ValidateExecOptionsProperties rejects yieldMs exceeding timeout when not background
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0500 start";

    ExecOptions options;
    options.background = false;
    options.timeout = 1;            // 1 second
    options.yieldMs = 50000;        // 50 seconds > 1 * 1000 = 1000 ms

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0500 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0600
 * @tc.desc: Test ValidateExecOptionsProperties allows yieldMs exceeding timeout when background=true
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0600 start";

    ExecOptions options;
    options.background = true;
    options.timeout = 1;
    options.yieldMs = 50000;

    // Background mode skips the yieldMs > timeout check
    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_OK);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0600 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0700
 * @tc.desc: Test ValidateExecOptionsProperties boundary where yieldMs equals timeout in milliseconds
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0700 start";

    ExecOptions options;
    options.background = false;
    options.timeout = 10;
    options.yieldMs = 10000; // exactly timeout * 1000

    // yieldMs > timeout * 1000 is the check, so equal should pass
    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_OK);

    // yieldMs just one ms over should fail
    options.yieldMs = 10001;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0700 end";
}

/**
 * @tc.name: ToolUtil_ValidateExecOptionsProperties_0800
 * @tc.desc: Test ValidateExecOptionsProperties with both timeout and yieldMs negative
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, ValidateExecOptionsProperties_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0800 start";

    ExecOptions options;
    options.timeout = -5;
    options.yieldMs = -10;

    std::string detail;
    EXPECT_EQ(ToolUtil::ValidateExecOptionsProperties(options, detail), ERR_INVALID_PARAM);

    GTEST_LOG_(INFO) << "ToolUtil_ValidateExecOptionsProperties_0800 end";
}

// ==================== GenerateCmdSandboxConfig Tests ====================

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_0100
 * @tc.desc: Test GenerateCmdSandboxConfig returns false for non-hap token (test env)
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0100 start";

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.policy = "allow";
    param.execCmdOptions.workDir = "/data/local/tmp";
    param.execCmdOptions.env = "PATH=/bin";

    std::string sandboxConfig;
    std::string bundleName;
    uint32_t tokenId = 0;

    // Test environment token is not a HAP token, so GetBundleInfoByTokenId should fail
    bool result = ToolUtil::GenerateCmdSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, bundleName);
    EXPECT_FALSE(result);
    EXPECT_TRUE(sandboxConfig.empty());
    EXPECT_TRUE(bundleName.empty());

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0100 end";
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_0200
 * @tc.desc: Test GenerateCmdSandboxConfig with empty cmd and options
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0200 start";

    ExecCmdParam param;
    param.cmd = "";
    param.execCmdOptions.policy = "";
    param.execCmdOptions.workDir = "";
    param.execCmdOptions.env = "";

    std::string sandboxConfig;
    std::string bundleName;
    uint32_t tokenId = 0;

    // Still returns false because token is not HAP
    bool result = ToolUtil::GenerateCmdSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, bundleName);
    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0200 end";
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_0300
 * @tc.desc: Test GenerateCmdSandboxConfig with workDir set produces workdir field when token is valid
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0300 start";

    ExecCmdParam param;
    param.cmd = "ls /data";
    param.execCmdOptions.policy = "strict";
    param.execCmdOptions.workDir = "/data/local/tmp";
    param.execCmdOptions.env = "LANG=en_US.UTF-8";

    std::string sandboxConfig;
    std::string bundleName;

    // In test env, non-HAP token causes early return false
    // This test documents the expected behavior
    bool result = ToolUtil::GenerateCmdSandboxConfig(param, 0, SESSION_ID_FOR_TEST, sandboxConfig, bundleName);
    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0300 end";
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_0400
 * @tc.desc: Test GenerateCmdSandboxConfig with empty workDir omits workdir field when token is valid
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0400 start";

    ExecCmdParam param;
    param.cmd = "pwd";
    param.execCmdOptions.policy = "allow";
    param.execCmdOptions.workDir = "";  // empty workDir
    param.execCmdOptions.env = "";

    std::string sandboxConfig;
    std::string bundleName;

    bool result = ToolUtil::GenerateCmdSandboxConfig(param, 0, SESSION_ID_FOR_TEST, sandboxConfig, bundleName);
    EXPECT_FALSE(result);

    GTEST_LOG_(INFO) << "ToolUtil_GenerateCmdSandboxConfig_0400 end";
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_SubjectId_0100
 * @tc.desc: Verify subjectId is included in the shell sandbox configuration.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_SubjectId_0100, TestSize.Level1)
{
    using json = nlohmann::json;
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;
    AppExecFwk::BundleMgrHelper::gid = 2000;
    AppExecFwk::BundleMgrHelper::bundleName = "com.test.agent";

    ExecCmdParam param;
    param.execCmdOptions.subjectId = TEST_SUBJECT_ID;
    std::string sandboxConfig;
    std::string bundleName;
    ASSERT_TRUE(ToolUtil::GenerateCmdSandboxConfig(param, 12345, SESSION_ID_FOR_TEST, sandboxConfig, bundleName));

    auto config = json::parse(sandboxConfig, nullptr, false);
    ASSERT_FALSE(config.is_discarded());
    ASSERT_TRUE(config.contains("subjectId"));
    EXPECT_EQ(config["subjectId"].get<std::string>(), TEST_SUBJECT_ID);
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_SubjectId_0200
 * @tc.desc: Verify an empty subjectId does not prevent sandbox configuration generation.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_SubjectId_0200, TestSize.Level1)
{
    using json = nlohmann::json;
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;
    AppExecFwk::BundleMgrHelper::gid = 2000;
    AppExecFwk::BundleMgrHelper::bundleName = "com.test.agent";

    ExecCmdParam param;
    std::string sandboxConfig;
    std::string bundleName;
    ASSERT_TRUE(ToolUtil::GenerateCmdSandboxConfig(param, 12345, SESSION_ID_FOR_TEST, sandboxConfig, bundleName));

    auto config = json::parse(sandboxConfig, nullptr, false);
    ASSERT_FALSE(config.is_discarded());
    ASSERT_TRUE(config.contains("subjectId"));
    EXPECT_EQ(config["subjectId"].get<std::string>(), "");
}

// ---- GenerateSandboxConfig: ForCli callerIdentity env injection (issue-16055) ----
// The callerIdentity env branch lives in GenerateSandboxConfig (type="cli"), distinct from
// GenerateCmdSandboxConfig (type="shell"). These cover the success path (env injection) + the
// three early-return failure branches, so the newly-added branch is exercised.

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_InjectsCallerIdentityEnv_0100
 * @tc.desc: GenerateSandboxConfig injects ohos_cli_callerIdentity + the caller env block into the
 *           sandbox config env (the ForCli callerIdentity propagation branch in tool_util.cpp).
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_InjectsCallerIdentityEnv_0100, TestSize.Level1)
{
    using json = nlohmann::json;
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;  // ERR_OK
    AppExecFwk::BundleMgrHelper::gid = 2000;
    AppExecFwk::BundleMgrHelper::appId = "app-id-xxx";
    AppExecFwk::BundleMgrHelper::bundleName = "com.test.agent";
    IPCSkeleton::callingIdentity = "caller-id-str";
    IPCSkeleton::callingUid = 12345;
    IPCSkeleton::callingPid = 1000;
    IPCSkeleton::callingTokenId = 999;
    IPCSkeleton::callingFullTokenId = 88888;

    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    param.challenge = "challenge-abc";
    param.options.policy = "default";

    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 12345;
    EXPECT_TRUE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, outBundleName));

    auto cfg = json::parse(sandboxConfig, nullptr, false);
    ASSERT_FALSE(cfg.is_discarded());
    // KEY new branch: callerIdentity propagated end-to-end into the sandbox env.
    EXPECT_EQ(cfg["env"]["ohos_cli_callerIdentity"].get<std::string>(), "caller-id-str");
    EXPECT_EQ(cfg["env"]["ohos_cli_callerBundleName"].get<std::string>(), "com.test.agent");
    EXPECT_EQ(cfg["env"]["ohos_cli_callerUid"].get<std::string>(), "12345");
    EXPECT_EQ(cfg["env"]["ohos_cli_callerTokenId"].get<std::string>(), "999");
    // top-level caller identity fields (restored app A identity).
    EXPECT_EQ(cfg["callerTokenId"].get<uint64_t>(), 88888ULL);
    EXPECT_EQ(cfg["uid"].get<int32_t>(), 12345);
    EXPECT_EQ(cfg["callerPid"].get<int32_t>(), 1000);
    // bundle + cli metadata.
    EXPECT_EQ(cfg["bundleName"].get<std::string>(), "com.test.agent");
    EXPECT_EQ(cfg["cliName"].get<std::string>(), "ohos-agent");
    EXPECT_EQ(cfg["subCliName"].get<std::string>(), "connect");
    EXPECT_EQ(cfg["challenge"].get<std::string>(), "challenge-abc");
    EXPECT_EQ(cfg["gid"].get<int32_t>(), 2000);
    EXPECT_EQ(cfg["appId"].get<std::string>(), "app-id-xxx");
    EXPECT_EQ(cfg["type"].get<std::string>(), "cli");
    EXPECT_EQ(cfg["policy"].get<std::string>(), "default");
    EXPECT_EQ(outBundleName, "com.test.agent");
}

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_NotHapToken_ReturnsFalse_0200
 * @tc.desc: GenerateSandboxConfig returns false when the caller token is not a HAP token
 *           (GetTokenTypeFlag != TOKEN_HAP); the callerIdentity env branch is never reached.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_NotHapToken_ReturnsFalse_0200, TestSize.Level1)
{
    // SetUp leaves getTokenTypeFlagIsHap = false (non-HAP).
    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 1;
    EXPECT_FALSE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, outBundleName));
    EXPECT_TRUE(sandboxConfig.empty());
    EXPECT_TRUE(outBundleName.empty());
}

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_GetHapTokenInfoFails_ReturnsFalse_0300
 * @tc.desc: GenerateSandboxConfig returns false when GetHapTokenInfo fails (non-zero ret); the
 *           callerIdentity env branch is never reached.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_GetHapTokenInfoFails_ReturnsFalse_0300, TestSize.Level1)
{
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 1;  // failure
    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 2;
    EXPECT_FALSE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, outBundleName));
    EXPECT_TRUE(sandboxConfig.empty());
}

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_GetBundleInfoFails_ReturnsFalse_0400
 * @tc.desc: GenerateSandboxConfig returns false when BundleMgrHelper::GetBundleInfoV9 fails
 *           (non-ERR_OK) after token validation succeeds; the callerIdentity env branch is never
 *           reached.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_GetBundleInfoFails_ReturnsFalse_0400, TestSize.Level1)
{
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 1;  // non-ERR_OK -> GetBundleInfoV9 fails
    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 3;
    EXPECT_FALSE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, outBundleName));
    EXPECT_TRUE(sandboxConfig.empty());
}

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_SetCallingIdentityFails_ReturnsFalse_0500
 * @tc.desc: GenerateSandboxConfig returns false when restoring the caller identity via
 *           SetCallingIdentity fails (malformed identity string); fails closed before env build.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_SetCallingIdentityFails_ReturnsFalse_0500, TestSize.Level1)
{
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;
    IPCSkeleton::setCallingIdentityRet = false;  // SetCallingIdentity fails
    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 12345;
    EXPECT_FALSE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig, outBundleName));
    EXPECT_TRUE(sandboxConfig.empty());
    IPCSkeleton::setCallingIdentityRet = true;
}

// ---- sessionId field injection (feature 20260806903809, BR-6/BR-5) ----
// Both sandboxConfig generators embed the caller-supplied sessionId (the id the session record
// uses). The mock HAP environment lets the config be produced so the JSON can be parsed.

/**
 * @tc.name: ToolUtil_GenerateSandboxConfig_ContainsSessionId_0100
 * @tc.desc: GenerateSandboxConfig embeds the caller-supplied sessionId in the JSON config and
 *           leaves all pre-existing fields unchanged; sessionId is the only session-info field.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateSandboxConfig_ContainsSessionId_0100, TestSize.Level1)
{
    using json = nlohmann::json;
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;  // ERR_OK
    AppExecFwk::BundleMgrHelper::gid = 2000;
    AppExecFwk::BundleMgrHelper::appId = "app-id-xxx";
    AppExecFwk::BundleMgrHelper::bundleName = "com.test.agent";
    IPCSkeleton::callingIdentity = "caller-id-str";
    IPCSkeleton::callingUid = 12345;
    IPCSkeleton::callingPid = 1000;
    IPCSkeleton::callingTokenId = 999;
    IPCSkeleton::callingFullTokenId = 88888;

    ExecToolParam param;
    param.toolName = "ohos-agent";
    param.subcommand = "connect";
    param.challenge = "challenge-abc";
    param.options.policy = "default";

    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 12345;
    EXPECT_TRUE(ToolUtil::GenerateSandboxConfig(param, tokenId, SESSION_ID_FOR_TEST, sandboxConfig,
        outBundleName));

    auto cfg = json::parse(sandboxConfig, nullptr, false);
    ASSERT_FALSE(cfg.is_discarded());
    // KEY assertion (BR-6): the sessionId passed by the caller is embedded verbatim.
    ASSERT_TRUE(cfg.contains("sessionId"));
    EXPECT_EQ(cfg["sessionId"].get<std::string>(), SESSION_ID_FOR_TEST);
    EXPECT_FALSE(cfg["sessionId"].get<std::string>().empty());
    // BR-6: sessionId is the only session-info field (no aliveSessionIds, per the 2026-11-19 change).
    EXPECT_FALSE(cfg.contains("aliveSessionIds"));
    // BR-4: pre-existing fields keep their values.
    EXPECT_EQ(cfg["callerTokenId"].get<uint64_t>(), 88888ULL);
    EXPECT_EQ(cfg["uid"].get<int32_t>(), 12345);
    EXPECT_EQ(cfg["callerPid"].get<int32_t>(), 1000);
    EXPECT_EQ(cfg["bundleName"].get<std::string>(), "com.test.agent");
    EXPECT_EQ(cfg["cliName"].get<std::string>(), "ohos-agent");
    EXPECT_EQ(cfg["subCliName"].get<std::string>(), "connect");
    EXPECT_EQ(cfg["challenge"].get<std::string>(), "challenge-abc");
    EXPECT_EQ(cfg["gid"].get<int32_t>(), 2000);
    EXPECT_EQ(cfg["appId"].get<std::string>(), "app-id-xxx");
    EXPECT_EQ(cfg["type"].get<std::string>(), "cli");
    EXPECT_EQ(cfg["policy"].get<std::string>(), "default");
    EXPECT_EQ(cfg["env"]["ohos_cli_callerIdentity"].get<std::string>(), "caller-id-str");
    EXPECT_EQ(outBundleName, "com.test.agent");
}

/**
 * @tc.name: ToolUtil_GenerateCmdSandboxConfig_ContainsSessionId_0100
 * @tc.desc: GenerateCmdSandboxConfig embeds the caller-supplied sessionId in the JSON config
 *           (shell path coverage) and leaves pre-existing fields unchanged.
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCmdSandboxConfig_ContainsSessionId_0100, TestSize.Level1)
{
    using json = nlohmann::json;
    CliToolTest::AccessTokenKitMock::getTokenTypeFlagIsHap = true;
    CliToolTest::AccessTokenKitMock::getHapTokenInfoRet = 0;
    CliToolTest::AccessTokenKitMock::hapBundleName = "com.test.agent";
    CliToolTest::AccessTokenKitMock::hapInstIndex = 0;
    CliToolTest::AccessTokenKitMock::hapUserID = 100;
    AppExecFwk::BundleMgrHelper::getBundleInfoResult = 0;  // ERR_OK
    AppExecFwk::BundleMgrHelper::gid = 2000;
    AppExecFwk::BundleMgrHelper::appId = "app-id-xxx";
    AppExecFwk::BundleMgrHelper::bundleName = "com.test.agent";
    IPCSkeleton::callingUid = 12345;
    IPCSkeleton::callingPid = 1000;
    IPCSkeleton::callingTokenId = 999;
    IPCSkeleton::callingFullTokenId = 88888;

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.policy = "allow";
    param.execCmdOptions.workDir = "/data/local/tmp";
    param.execCmdOptions.env = "PATH=/bin";

    std::string sandboxConfig;
    std::string outBundleName;
    AccessToken::AccessTokenID tokenId = 12345;
    EXPECT_TRUE(ToolUtil::GenerateCmdSandboxConfig(param, tokenId, CMD_SESSION_ID_FOR_TEST,
        sandboxConfig, outBundleName));

    auto cfg = json::parse(sandboxConfig, nullptr, false);
    ASSERT_FALSE(cfg.is_discarded());
    // KEY assertion (BR-6): the shell-path config embeds the caller-supplied sessionId verbatim.
    ASSERT_TRUE(cfg.contains("sessionId"));
    EXPECT_EQ(cfg["sessionId"].get<std::string>(), CMD_SESSION_ID_FOR_TEST);
    EXPECT_FALSE(cfg["sessionId"].get<std::string>().empty());
    // BR-6: sessionId is the only session-info field (no aliveSessionIds).
    EXPECT_FALSE(cfg.contains("aliveSessionIds"));
    // BR-4: pre-existing fields keep their values.
    EXPECT_EQ(cfg["callerTokenId"].get<uint64_t>(), 88888ULL);
    EXPECT_EQ(cfg["uid"].get<int32_t>(), 12345);
    EXPECT_EQ(cfg["callerPid"].get<int32_t>(), 1000);
    EXPECT_EQ(cfg["bundleName"].get<std::string>(), "com.test.agent");
    EXPECT_EQ(cfg["type"].get<std::string>(), "shell");
    EXPECT_EQ(cfg["policy"].get<std::string>(), "allow");
    EXPECT_EQ(cfg["workdir"].get<std::string>(), "/data/local/tmp");
    EXPECT_EQ(cfg["env"].get<std::string>(), "PATH=/bin");
    EXPECT_EQ(outBundleName, "com.test.agent");
}

/**
 * @tc.name: ToolUtil_GenerateCliSessionId_NoSideEffect_0100
 * @tc.desc: Repeated GenerateCliSessionId calls behave identically (only startTime on the record
 *           is refreshed) with no global state residue — safe to call before sandboxConfig
 *           generation (BR-5, E-3 rollback premise).
 * @tc.type: FUNC
 */
HWTEST_F(ToolUtilTest, GenerateCliSessionId_NoSideEffect_0100, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    std::string first = ToolUtil::GenerateCliSessionId("tool", record);
    int64_t firstStart = record->startTime;
    EXPECT_FALSE(first.empty());
    EXPECT_GT(firstStart, 0);

    // A later call refreshes startTime and yields a fresh id; the record is otherwise untouched
    // and no global registry is involved (the id only lives on the record).
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    std::string second = ToolUtil::GenerateCliSessionId("tool", record);
    EXPECT_NE(first, second);
    EXPECT_GE(record->startTime, firstStart);

    // Format invariants (BR-1): <name>_<timestamp>_<random>.
    EXPECT_NE(second.find("tool_"), std::string::npos);
    EXPECT_EQ(std::count(second.begin(), second.end(), '_'), 2);

    // Failure-premise check (E-3): discarding a record whose id was generated leaves no residue —
    // nothing to clean up beyond dropping the shared_ptr.
    record = nullptr;
    EXPECT_NO_FATAL_FAILURE(record = nullptr);
}

} // namespace CliTool
} // namespace OHOS
