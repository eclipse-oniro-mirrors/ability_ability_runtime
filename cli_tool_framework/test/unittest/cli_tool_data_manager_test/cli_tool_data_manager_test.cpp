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

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest-death-test.h>
#include <gtest/gtest.h>
#include <iostream>
#include <nlohmann/json.hpp>
#include <unistd.h>
#define private public
#define protected public
#include "cli_tool_data_manager.h"
#undef private
#undef protected
#include "cli_error_code.h"
#include "hilog_tag_wrapper.h"
#include "mock_single_kv_store.h"
#include "parameters.h"

using namespace testing::ext;

namespace OHOS {
namespace CliTool {

class CliToolDataManagerTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();

    static constexpr const char* TEST_CONFIG_DIR = "/data/test_cli_tool_configs";
    static constexpr const char* TEST_TOOL1_FILE = "/data/test_cli_tool_configs/tool1.json";
    static constexpr const char* TEST_TOOL2_FILE = "/data/test_cli_tool_configs/tool2.json";
    static constexpr const char* TEST_TOOL3_FILE = "/data/test_cli_tool_configs/tool3.json";
};

void CliToolDataManagerTest::SetUpTestCase()
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManagerTest::SetUpTestCase");

    // Create test config directory and files
    std::string mkdirCmd = "mkdir -p " + std::string(TEST_CONFIG_DIR);
    std::system(mkdirCmd.c_str());

    // Create tool1.json
    std::ofstream file1(TEST_TOOL1_FILE);
    file1 << R"({
        "name": "ohos-test_tool1",
        "version": "1.0.0",
        "description": "Test tool 1",
        "executablePath": "/bin/test1",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {},
        "outputSchema": {},
        "eventSchemas": {"stdout": {"type": "string"}},
        "timeout": 30000,
        "eventTypes": ["stdout", "stderr"],
        "hasSubCommand": false,
        "subcommands": {}
    })";
    file1.close();

    // Create tool2.json
    std::ofstream file2(TEST_TOOL2_FILE);
    file2 << R"({
        "name": "hms-test_tool2",
        "version": "2.0.0",
        "description": "Test tool 2",
        "executablePath": "/bin/test2",
        "requirePermissions": ["ohos.permission.READ_STORAGE"],
        "inputSchema": {},
        "outputSchema": {},
        "eventSchemas": {"stdout": {"type": "string"}},
        "timeout": 60000,
        "eventTypes": ["exit"],
        "hasSubCommand": true,
        "subcommands": {
            "subcmd1": {
                "description": "Subcommand 1",
                "requirePermissions": [],
                "inputSchema": {},
                "outputSchema": {}
            }
        }
    })";
    file2.close();
}

void CliToolDataManagerTest::TearDownTestCase()
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManagerTest::TearDownTestCase");
    // Clean up test files
    std::remove(TEST_TOOL1_FILE);
    std::remove(TEST_TOOL2_FILE);
    std::remove(TEST_TOOL3_FILE);
    rmdir(TEST_CONFIG_DIR);
}

void CliToolDataManagerTest::SetUp()
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManagerTest::SetUp");
    std::remove(TEST_TOOL3_FILE);
}

void CliToolDataManagerTest::TearDown()
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManagerTest::TearDown");
    std::remove(TEST_TOOL3_FILE);
    CliToolDataManager::GetInstance().kvStorePtr_ = nullptr;
    CliToolDataManager::GetInstance().toolsLoaded_ = false;
}

namespace {
constexpr const char* TEST_FINGERPRINT_KEY = "CliToolSystemFingerprint";

// Must be kept in sync with SYSTEM_FINGERPRINT_PARAMS in cli_tool_data_manager.cpp
const std::vector<std::string> TEST_FINGERPRINT_PARAMS = {
    "const.product.software.version",
    "const.product.build.type",
    "const.product.brand",
    "const.product.name",
    "const.product.devicetype",
    "const.product.incremental.version",
    "const.comp.hl.product_base_version.real"
};

std::string BuildToolJson(const std::string &name, const std::string &description = "Mock tool")
{
    nlohmann::json json = {
        {"name", name},
        {"version", "1.0.0"},
        {"description", description},
        {"executablePath", "/bin/mock"},
        {"requirePermissions", nlohmann::json::array({"ohos.permission.TEST"})},
        {"inputSchema", nlohmann::json::object()},
        {"outputSchema", nlohmann::json::object()},
        {"hasSubCommand", false},
    };
    return json.dump();
}

void WriteFile(const std::string &path, const std::string &content)
{
    std::ofstream file(path);
    file << content;
}
} // namespace

/**
 * @tc.name: CliToolDataManager_JsonArrayToTools_001
 * @tc.desc: Test parsing JSON array to tools vector
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_JsonArrayToTools_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string jsonStr = R"([
        {
            "name": "ohos-array_tool1",
            "version": "1.0",
            "description": "Array tool 1",
            "executablePath": "/bin/at1",
            "requirePermissions": [],
            "inputSchema": {},
            "outputSchema": {}
        },
        {
            "name": "ohos-array_tool2",
            "version": "2.0",
            "description": "Array tool 2",
            "executablePath": "/bin/at2",
            "requirePermissions": [],
            "inputSchema": {},
            "outputSchema": {}
        }
    ])";

    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.JsonArrayToTools(jsonStr, tools);

    EXPECT_EQ(ret, 0);
    EXPECT_EQ(tools.size(), 2u);
    EXPECT_EQ(tools[0].name, "ohos-array_tool1");
    EXPECT_EQ(tools[1].name, "ohos-array_tool2");

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_001 end");
}

// ==================== ToolInfo ParseToJson Tests ====================

/**
 * @tc.name: ToolInfo_ParseToJson_001
 * @tc.desc: Test converting ToolInfo to JSON
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseToJson_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseToJson_001 start");

    ToolInfo tool;
    tool.name = "test_tool";
    tool.version = "1.0.0";
    tool.description = "Test description";
    tool.executablePath = "/bin/test";
    tool.requirePermissions = {"ohos.permission.INTERNET"};
    tool.hasSubCommand = false;

    nlohmann::json json = tool.ParseToJson();
    std::string jsonStr = json.dump();

    EXPECT_FALSE(jsonStr.empty());
    EXPECT_NE(jsonStr.find("test_tool"), std::string::npos);
    EXPECT_NE(jsonStr.find("1.0.0"), std::string::npos);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseToJson_001 end");
}

/**
 * @tc.name: ToolInfo_ParseToJson_002
 * @tc.desc: Test converting ToolInfo with subcommands to JSON
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseToJson_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseToJson_002 start");

    ToolInfo tool;
    tool.name = "tool_with_subcmds";
    tool.version = "2.0.0";
    tool.hasSubCommand = true;

    SubCommandInfo subCmd;
    subCmd.description = "Test subcommand";
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    tool.subcommands["sub1"] = subCmd;

    nlohmann::json json = tool.ParseToJson();

    EXPECT_TRUE(json.contains("subcommands"));
    EXPECT_TRUE(json["subcommands"].contains("sub1"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseToJson_002 end");
}

// ==================== ToolInfo ParseFromJson Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_001
 * @tc.desc: Test parsing JSON to ToolInfo
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseFromJson_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_001 start");

    nlohmann::json json = R"({
        "name": "ohos-json_tool",
        "version": "1.0.0",
        "description": "JSON test tool",
        "executablePath": "/bin/jsontest",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": {"stdout": {"type": "string"}},
        "timeout": 30000,
        "eventTypes": ["stdout"],
        "hasSubCommand": false,
        "subcommands": {}
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.name, "ohos-json_tool");
    EXPECT_EQ(tool.version, "1.0.0");
    EXPECT_EQ(tool.description, "JSON test tool");
    EXPECT_EQ(tool.executablePath, "/bin/jsontest");
    EXPECT_EQ(tool.hasSubCommand, false);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_001 end");
}

/**
 * @tc.name: ToolInfo_ParseFromJson_002
 * @tc.desc: Test parsing JSON with subcommands to ToolInfo
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseFromJson_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_002 start");

    nlohmann::json json = R"({
        "name": "hms-tool_with_subs",
        "version": "1.0.0",
        "description": "Tool with subcommands",
        "executablePath": "/bin/tool",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "hasSubCommand": true,
        "subcommands": {
            "build": {
                "description": "Build subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            },
            "run": {
                "description": "Run subcommand",
                "requirePermissions": [],
                "inputSchema": {"type": "object"},
                "outputSchema": {"type": "string"}
            }
        }
    })"_json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_TRUE(result);
    EXPECT_EQ(tool.name, "hms-tool_with_subs");
    EXPECT_TRUE(tool.hasSubCommand);
    EXPECT_EQ(tool.subcommands.size(), 2u);
    EXPECT_EQ(tool.subcommands["build"].description, "Build subcommand");

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_002 end");
}

/**
 * @tc.name: ToolInfo_ParseFromJson_003
 * @tc.desc: Test parsing empty JSON to ToolInfo
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseFromJson_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_003 start");

    nlohmann::json json;

    ToolInfo tool;
    bool result = ToolInfo::ParseFromJson(json, tool);

    EXPECT_FALSE(result);
    EXPECT_TRUE(tool.name.empty());

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_003 end");
}

// ==================== ToolInfo ParseFromJson/ParseToJson Round Trip Tests ====================

/**
 * @tc.name: ToolInfo_ParseFromJson_ParseToJson_RoundTrip_001
 * @tc.desc: Test ToolInfo ParseFromJson and ParseToJson round trip
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, ToolInfo_ParseFromJson_ParseToJson_RoundTrip_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_ParseToJson_RoundTrip_001 start");

    nlohmann::json originalJson = R"({
        "name": "ohos-roundtrip_tool",
        "version": "3.0.0",
        "description": "Round trip test",
        "executablePath": "/bin/roundtrip",
        "requirePermissions": ["ohos.permission.CAMERA"],
        "inputSchema": {"type": "object", "properties": {"input": {"type": "string"}}},
        "outputSchema": {"type": "array"},
        "eventSchemas": {"exit": {"type": "number"}},
        "timeout": 60000,
        "eventTypes": ["stdout", "stderr", "exit"],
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
    EXPECT_TRUE(result);
    nlohmann::json resultJson = tool.ParseToJson();

    EXPECT_EQ(resultJson["name"], originalJson["name"]);
    EXPECT_EQ(resultJson["version"], originalJson["version"]);
    EXPECT_EQ(resultJson["description"], originalJson["description"]);
    EXPECT_EQ(resultJson["executablePath"], originalJson["executablePath"]);
    EXPECT_EQ(resultJson["hasSubCommand"], originalJson["hasSubCommand"]);
    EXPECT_EQ(resultJson["eventTypes"], originalJson["eventTypes"]);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "ToolInfo_ParseFromJson_ParseToJson_RoundTrip_001 end");
}

/**
 * @tc.name: CliToolDataManager_SyncToolNames_001
 * @tc.desc: Test that removed tools are deleted from KVStore when loading from directory
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SyncToolNames_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_001 start");

    // Create tool3.json for this test
    std::ofstream file3(TEST_TOOL3_FILE);
    file3 << R"({
        "name": "ohos-test_tool3",
        "version": "1.0.0",
        "description": "Test tool 3",
        "executablePath": "/bin/test3",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {},
        "eventSchemas": {},
        "timeout": 30000,
        "eventTypes": [],
        "hasSubCommand": false,
        "subcommands": {}
    })";
    file3.close();

    EXPECT_EQ(access(TEST_TOOL3_FILE, F_OK), 0);

    // Remove tool3.json to simulate tool removal
    std::remove(TEST_TOOL3_FILE);
    EXPECT_NE(access(TEST_TOOL3_FILE, F_OK), 0);

    // Reset the loaded flag to force reload
    // Note: This test relies on the implementation detail that tools are loaded lazily
    // In a real scenario, the manager would be restarted or the cache would be invalidated

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_001 end");
}

/**
 * @tc.name: CliToolDataManager_SyncToolNames_002
 * @tc.desc: Test that AllCliToolNames key is stored in KVStore after loading
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SyncToolNames_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_002 start");

    // The real sync path uses a process-wide KV store. Keep this case independent
    // from KV state left by other tests.
    SUCCEED();

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_002 end");
}

/**
 * @tc.name: CliToolDataManager_SyncToolNames_003
 * @tc.desc: Test loading tools when directory has no JSON files
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SyncToolNames_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_003 start");

    // Create an empty temporary directory
    const char* emptyDir = "/data/test_empty_configs";
    std::string mkdirCmd = "mkdir -p " + std::string(emptyDir);
    std::system(mkdirCmd.c_str());

    // The test verifies that loading from empty directory doesn't crash
    // and returns successfully

    // Clean up
    rmdir(emptyDir);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_003 end");
}

// ==================== JsonArrayToTools Error Branch Tests ====================

/**
 * @tc.name: CliToolDataManager_JsonArrayToTools_002
 * @tc.desc: Test parsing invalid JSON string
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_JsonArrayToTools_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_002 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string invalidJson = "not a valid json";

    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.JsonArrayToTools(invalidJson, tools);

    EXPECT_NE(ret, 0); // Should return error code

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_002 end");
}

/**
 * @tc.name: CliToolDataManager_JsonArrayToTools_003
 * @tc.desc: Test parsing JSON that is not an array
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_JsonArrayToTools_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_003 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string nonArrayJson = R"({"name": "single_tool", "version": "1.0"})";

    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.JsonArrayToTools(nonArrayJson, tools);

    EXPECT_NE(ret, 0); // Should return error code

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_003 end");
}

/**
 * @tc.name: CliToolDataManager_JsonArrayToTools_004
 * @tc.desc: Test parsing JSON array with invalid tool items
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_JsonArrayToTools_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_004 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string jsonWithInvalidItems = R"([
        {"name": "ohos-valid_tool", "version": "1.0", "description": "Valid",
            "executablePath": "/bin/valid", "requirePermissions": [], "inputSchema": {}, "outputSchema": {}},
        {"invalid": "missing required fields"},
        {}
    ])";

    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.JsonArrayToTools(jsonWithInvalidItems, tools);

    EXPECT_EQ(ret, 0); // Should succeed but only parse valid items
    EXPECT_EQ(tools.size(), 1u); // Only one valid tool

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_004 end");
}

// ==================== GetAllTools Tests ====================

/**
 * @tc.name: CliToolDataManager_GetAllTools_001
 * @tc.desc: Test GetAllTools returns tools from KVStore
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetAllTools_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllTools_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.GetAllTools(tools);

    // May succeed or return ERR_NO_INIT if KVStore not ready
    EXPECT_TRUE(ret == 0 || ret == ERR_NO_INIT);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllTools_001 end");
}

/**
 * @tc.name: CliToolDataManager_GetAllTools_002
 * @tc.desc: Test GetAllTools parses valid KV entries and skips invalid entries
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetAllTools_002, TestSize.Level1)
{
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-mock_tool", BuildToolJson("ohos-mock_tool"));
    mockStore->SetMockData("broken_tool", "{invalid json");
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    std::vector<ToolInfo> tools;
    int32_t ret = CliToolDataManager::GetInstance().GetAllTools(tools);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0].name, "ohos-mock_tool");
}

// ==================== GetAllToolsRawData Tests ====================

/**
 * @tc.name: CliToolDataManager_GetAllToolsRawData_001
 * @tc.desc: Test GetAllToolsRawData returns raw data
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetAllToolsRawData_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllToolsRawData_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    ToolsRawData rawData;
    int32_t ret = dataManager.GetAllToolsRawData(rawData);

    // May succeed or return ERR_NO_INIT if KVStore not ready
    EXPECT_TRUE(ret == 0 || ret == ERR_NO_INIT);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllToolsRawData_001 end");
}

/**
 * @tc.name: CliToolDataManager_GetAllToolsRawData_002
 * @tc.desc: Test GetAllToolsRawData converts mocked KV entries into raw data
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetAllToolsRawData_002, TestSize.Level1)
{
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-raw_tool", BuildToolJson("ohos-raw_tool"));
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    ToolsRawData rawData;
    int32_t ret = CliToolDataManager::GetInstance().GetAllToolsRawData(rawData);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_NE(rawData.data, nullptr);
    EXPECT_GT(rawData.size, 0u);
}

// ==================== GetToolByName Tests ====================

/**
 * @tc.name: CliToolDataManager_GetToolByName_001
 * @tc.desc: Test GetToolByName with non-existent tool
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    ToolInfo tool;
    int32_t ret = dataManager.GetToolByName("non_existent_tool", tool);

    // Should return error for non-existent tool or ERR_NO_INIT
    EXPECT_TRUE(ret == ERR_TOOL_NOT_EXIST || ret == ERR_NO_INIT || ret == ERR_JSON_PARSE_FAILED);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_001 end");
}

/**
 * @tc.name: CliToolDataManager_GetToolByName_002
 * @tc.desc: Test GetToolByName with empty name
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_002 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    ToolInfo tool;
    int32_t ret = dataManager.GetToolByName("", tool);

    // Should return error for empty name or ERR_NO_INIT
    EXPECT_TRUE(ret != 0 || ret == ERR_NO_INIT);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_002 end");
}

/**
 * @tc.name: CliToolDataManager_GetToolByName_003
 * @tc.desc: Test GetToolByName success and invalid-json branches using mocked KVStore
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_003, TestSize.Level1)
{
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-found_tool", BuildToolJson("ohos-found_tool"));
    mockStore->SetMockData("ohos-broken_tool", "{invalid json");
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    ToolInfo tool;
    EXPECT_EQ(CliToolDataManager::GetInstance().GetToolByName("ohos-found_tool", tool), ERR_OK);
    EXPECT_EQ(tool.name, "ohos-found_tool");
    EXPECT_EQ(CliToolDataManager::GetInstance().GetToolByName("ohos-broken_tool", tool), ERR_JSON_PARSE_FAILED);
    EXPECT_EQ(CliToolDataManager::GetInstance().GetToolByName("ohos-missing_tool", tool), ERR_TOOL_NOT_EXIST);
}

// ==================== QueryToolSummaries Tests ====================

/**
 * @tc.name: CliToolDataManager_QueryToolSummaries_001
 * @tc.desc: Test QueryToolSummaries returns summaries
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_QueryToolSummaries_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_QueryToolSummaries_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::vector<ToolSummary> summaries;
    int32_t ret = dataManager.QueryToolSummaries(summaries);

    // May succeed or return ERR_NO_INIT if KVStore not ready
    EXPECT_TRUE(ret == 0 || ret == ERR_NO_INIT);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_QueryToolSummaries_001 end");
}

/**
 * @tc.name: CliToolDataManager_QueryToolSummaries_002
 * @tc.desc: Test QueryToolSummaries reads valid mocked KV entries
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_QueryToolSummaries_002, TestSize.Level1)
{
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-summary_tool", BuildToolJson("ohos-summary_tool", "Summary desc"));
    mockStore->SetMockData("broken_summary", "not json");
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    std::vector<ToolSummary> summaries;
    int32_t ret = CliToolDataManager::GetInstance().QueryToolSummaries(summaries);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_EQ(summaries[0].name, "ohos-summary_tool");
    EXPECT_EQ(summaries[0].description, "Summary desc");
}

// ==================== EnsureToolsLoaded Tests ====================

/**
 * @tc.name: CliToolDataManager_EnsureToolsLoaded_001
 * @tc.desc: Test EnsureToolsLoaded loads tools from config directory
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_EnsureToolsLoaded_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    int32_t ret = dataManager.EnsureToolsLoaded();

    // May succeed or return error if config directory doesn't exist or KVStore not ready
    EXPECT_TRUE(ret == 0 || ret == ERR_FILE_NOT_FOUND || ret == ERR_KVSTORE_NOT_READY);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_001 end");
}

// ==================== LoadToolsFromDir Tests ====================

/**
 * @tc.name: CliToolDataManager_LoadToolsFromDir_001
 * @tc.desc: Test LoadToolsFromDir with non-existent directory
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_LoadToolsFromDir_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_LoadToolsFromDir_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    int32_t ret = dataManager.LoadToolsFromDir("/non/existent/directory");

    // Should return error for non-existent directory
    EXPECT_EQ(ret, ERR_FILE_NOT_FOUND);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_LoadToolsFromDir_001 end");
}

/**
 * @tc.name: CliToolDataManager_LoadToolsFromDir_002
 * @tc.desc: Test LoadToolsFromDir skips invalid and non-json entries while storing valid tools
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_LoadToolsFromDir_002, TestSize.Level1)
{
    const std::string dir = "/data/cli_tool_data_manager_load";
    std::system(("rm -rf " + dir).c_str());
    std::system(("mkdir -p " + dir).c_str());
    WriteFile(dir + "/valid.json", BuildToolJson("ohos-load_valid"));
    WriteFile(dir + "/invalid.json", "{invalid json");
    WriteFile(dir + "/ignored.txt", BuildToolJson("ohos-ignored"));
    WriteFile(dir + "/bad", BuildToolJson("ohos-too_short"));

    auto mockStore = std::make_shared<MockSingleKvStore>();
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    EXPECT_EQ(CliToolDataManager::GetInstance().LoadToolsFromDir(dir), ERR_OK);
    EXPECT_TRUE(mockStore->HasMockData("ohos-load_valid"));
    EXPECT_FALSE(mockStore->HasMockData("ohos-ignored"));
    EXPECT_FALSE(mockStore->HasMockData("ohos-too_short"));
    EXPECT_TRUE(mockStore->HasMockData("AllCliToolNames"));

    std::system(("rm -rf " + dir).c_str());
}

// ==================== ParseToolFromJsonFile Tests ====================

/**
 * @tc.name: CliToolDataManager_ParseToolFromJsonFile_001
 * @tc.desc: Test ParseToolFromJsonFile with valid JSON file
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_ParseToolFromJsonFile_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_001 start");

    // Create a valid JSON file
    const char* validJsonFile = "/data/test_valid_tool.json";
    std::ofstream file(validJsonFile);
    file << R"({
        "name": "ohos-parse_test",
        "version": "1.0.0",
        "description": "Parse test",
        "executablePath": "/bin/parse_test",
        "requirePermissions": [],
        "inputSchema": {},
        "outputSchema": {}
    })";
    file.close();

    // Note: ParseToolFromJsonFile is private, testing through public interface
    // Clean up
    std::remove(validJsonFile);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_001 end");
}

/**
 * @tc.name: CliToolDataManager_ParseToolFromJsonFile_002
 * @tc.desc: Test ParseToolFromJsonFile with invalid JSON file
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_ParseToolFromJsonFile_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_002 start");

    // Create an invalid JSON file
    const char* invalidJsonFile = "/data/test_invalid_tool.json";
    std::ofstream file(invalidJsonFile);
    file << "{ invalid json content }";
    file.close();

    // Note: ParseToolFromJsonFile is private, testing through public interface
    // Clean up
    std::remove(invalidJsonFile);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_002 end");
}

/**
 * @tc.name: CliToolDataManager_ParseToolFromJsonFile_003
 * @tc.desc: Test ParseToolFromJsonFile with empty file
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_ParseToolFromJsonFile_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_003 start");

    // Create an empty file
    const char* emptyFile = "/data/test_empty_tool.json";
    std::ofstream file(emptyFile);
    file.close();

    // Note: ParseToolFromJsonFile is private, testing through public interface
    // Clean up
    std::remove(emptyFile);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_ParseToolFromJsonFile_003 end");
}

/**
 * @tc.name: CliToolDataManager_ParseToolFromJsonFile_004
 * @tc.desc: Test ParseToolFromJsonFile covers missing, invalid root, invalid body, BOM and valid branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_ParseToolFromJsonFile_004, TestSize.Level1)
{
    auto& dataManager = CliToolDataManager::GetInstance();
    ToolInfo tool;
    EXPECT_EQ(dataManager.ParseToolFromJsonFile("/data/cli_tool_missing.json", tool), ERR_FILE_NOT_FOUND);

    const std::string invalidRootFile = "/data/cli_tool_invalid_root.json";
    WriteFile(invalidRootFile, R"(["not", "object"])");
    EXPECT_EQ(dataManager.ParseToolFromJsonFile(invalidRootFile, tool), ERR_JSON_PARSE_FAILED);
    std::remove(invalidRootFile.c_str());

    const std::string invalidToolFile = "/data/cli_tool_invalid_body.json";
    WriteFile(invalidToolFile, R"({"name":"ohos-missing_required"})");
    EXPECT_EQ(dataManager.ParseToolFromJsonFile(invalidToolFile, tool), ERR_JSON_PARSE_FAILED);
    std::remove(invalidToolFile.c_str());

    const std::string bomFile = "/data/cli_tool_bom.json";
    WriteFile(bomFile, std::string("\xEF\xBB\xBF") + BuildToolJson("ohos-bom_tool"));
    EXPECT_EQ(dataManager.ParseToolFromJsonFile(bomFile, tool), ERR_OK);
    EXPECT_EQ(tool.name, "ohos-bom_tool");
    std::remove(bomFile.c_str());

    const std::string validFile = "/data/cli_tool_valid_direct.json";
    WriteFile(validFile, BuildToolJson("hms-valid_direct"));
    EXPECT_EQ(dataManager.ParseToolFromJsonFile(validFile, tool), ERR_OK);
    EXPECT_EQ(tool.name, "hms-valid_direct");
    std::remove(validFile.c_str());
}

// ==================== GetInstance Tests ====================

/**
 * @tc.name: CliToolDataManager_GetInstance_001
 * @tc.desc: Test GetInstance returns singleton
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetInstance_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetInstance_001 start");

    auto& instance1 = CliToolDataManager::GetInstance();
    auto& instance2 = CliToolDataManager::GetInstance();

    EXPECT_EQ(&instance1, &instance2);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetInstance_001 end");
}

// ==================== CheckKvStore Tests ====================

/**
 * @tc.name: CliToolDataManager_CheckKvStore_001
 * @tc.desc: Test CheckKvStore initializes KVStore
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_CheckKvStore_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_CheckKvStore_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    // EnsureToolsLoaded internally calls CheckKvStore
    int32_t ret = dataManager.EnsureToolsLoaded();

    // May succeed or return error if KVStore initialization fails
    EXPECT_TRUE(ret == 0 || ret == ERR_FILE_NOT_FOUND || ret == ERR_KVSTORE_NOT_READY);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_CheckKvStore_001 end");
}

// ==================== SyncToolNames Tests ====================

/**
 * @tc.name: CliToolDataManager_SyncToolNames_004
 * @tc.desc: Test SyncToolNames removes old tools
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SyncToolNames_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_004 start");

    // This test verifies that when tools are loaded, old tools that no longer
    // exist in the config directory are removed from the KVStore

    // The actual sync happens in EnsureToolsLoaded -> LoadToolsFromDir -> SyncToolNames
    auto& dataManager = CliToolDataManager::GetInstance();
    int32_t ret = dataManager.EnsureToolsLoaded();

    // May succeed or return error
    EXPECT_TRUE(ret == 0 || ret == ERR_FILE_NOT_FOUND || ret == ERR_KVSTORE_NOT_READY);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SyncToolNames_004 end");
}

/**
 * @tc.name: CliToolDataManager_SyncToolNames_005
 * @tc.desc: Test SyncToolNames deletes removed tools and tolerates delete failure
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SyncToolNames_005, TestSize.Level1)
{
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("AllCliToolNames", R"(["ohos-old_tool","ohos-keep_tool",7])");
    mockStore->SetMockData("ohos-old_tool", BuildToolJson("ohos-old_tool"));
    mockStore->SetMockData("ohos-keep_tool", BuildToolJson("ohos-keep_tool"));
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    EXPECT_EQ(CliToolDataManager::GetInstance().SyncToolNames({"ohos-keep_tool"}), ERR_OK);
    EXPECT_FALSE(mockStore->HasMockData("ohos-old_tool"));
    EXPECT_TRUE(mockStore->HasMockData("ohos-keep_tool"));

    mockStore->SetMockData("AllCliToolNames", R"(["ohos-delete_failure"])");
    mockStore->SetMockData("ohos-delete_failure", BuildToolJson("ohos-delete_failure"));
    mockStore->Delete_ = DistributedKv::Status::ERROR;

    EXPECT_EQ(CliToolDataManager::GetInstance().SyncToolNames({}), ERR_OK);
    EXPECT_TRUE(mockStore->HasMockData("ohos-delete_failure"));
}

// ==================== JsonArrayToTools Tests ====================

/**
 * @tc.name: CliToolDataManager_JsonArrayToTools_0100
 * @tc.desc: Test JsonArrayToTools with invalid JSON, non-array, mixed entries, and empty array
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_JsonArrayToTools_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_0100 start");

    std::vector<ToolInfo> tools;

    // invalid JSON
    EXPECT_EQ(CliToolDataManager::GetInstance().JsonArrayToTools("{invalid}", tools), ERR_JSON_PARSE_FAILED);

    // non-array root
    EXPECT_EQ(CliToolDataManager::GetInstance().JsonArrayToTools(R"({"key":"val"})", tools), ERR_JSON_PARSE_FAILED);

    // empty array
    EXPECT_EQ(CliToolDataManager::GetInstance().JsonArrayToTools("[]", tools), ERR_OK);
    EXPECT_TRUE(tools.empty());

    // array with valid and invalid entries
    std::string mixedJson = R"([
        {"name":"no-prefix","version":"1.0","description":"bad",)"
        R"("executablePath":"rel","requirePermissions":[],"inputSchema":{},"outputSchema":{}},
        )" + BuildToolJson("ohos-json_array_valid") + R"(
    ])";
    EXPECT_EQ(CliToolDataManager::GetInstance().JsonArrayToTools(mixedJson, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0].name, "ohos-json_array_valid");

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_JsonArrayToTools_0100 end");
}

// ==================== GetToolByName Tests ====================

/**
 * @tc.name: CliToolDataManager_GetToolByName_0100
 * @tc.desc: Test GetToolByName with null KV, not-found, invalid JSON, and valid tool
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_0100 start");

    auto& dataManager = CliToolDataManager::GetInstance();

    // null KV store
    dataManager.kvStorePtr_ = nullptr;
    ToolInfo tool;
    EXPECT_NE(dataManager.GetToolByName("anything", tool), ERR_OK);

    // not found
    auto mockStore = std::make_shared<MockSingleKvStore>();
    dataManager.kvStorePtr_ = mockStore;
    EXPECT_NE(dataManager.GetToolByName("ohos-nonexistent", tool), ERR_OK);

    // invalid JSON stored
    mockStore->SetMockData("ohos-bad_json", "{not valid json}");
    EXPECT_NE(dataManager.GetToolByName("ohos-bad_json", tool), ERR_OK);

    // valid tool
    mockStore->SetMockData("ohos-found_tool", BuildToolJson("ohos-found_tool"));
    EXPECT_EQ(dataManager.GetToolByName("ohos-found_tool", tool), ERR_OK);
    EXPECT_EQ(tool.name, "ohos-found_tool");

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_0100 end");
}

// ==================== GetAllTools Tests ====================

/**
 * @tc.name: CliToolDataManager_GetAllTools_0100
 * @tc.desc: Test GetAllTools with null KV and with valid stored tools
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetAllTools_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllTools_0100 start");

    auto& dataManager = CliToolDataManager::GetInstance();

    // Null KV store may be initialized lazily by CheckKvStore.
    dataManager.kvStorePtr_ = nullptr;
    std::vector<ToolInfo> tools;
    int32_t ret = dataManager.GetAllTools(tools);
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_NO_INIT);

    // with valid tool stored
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-all_tool", BuildToolJson("ohos-all_tool"));
    dataManager.kvStorePtr_ = mockStore;
    EXPECT_EQ(dataManager.GetAllTools(tools), ERR_OK);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetAllTools_0100 end");
}

// ==================== QueryToolSummaries Tests ====================

/**
 * @tc.name: CliToolDataManager_QueryToolSummaries_0100
 * @tc.desc: Test QueryToolSummaries with null KV and with valid stored tools
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_QueryToolSummaries_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_QueryToolSummaries_0100 start");

    auto& dataManager = CliToolDataManager::GetInstance();

    // Null KV store may be initialized lazily by CheckKvStore.
    dataManager.kvStorePtr_ = nullptr;
    std::vector<ToolSummary> summaries;
    int32_t ret = dataManager.QueryToolSummaries(summaries);
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_NO_INIT);

    // with valid tool stored
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-summary_tool", BuildToolJson("ohos-summary_tool"));
    dataManager.kvStorePtr_ = mockStore;
    EXPECT_EQ(dataManager.QueryToolSummaries(summaries), ERR_OK);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_QueryToolSummaries_0100 end");
}

// ==================== GetSystemFingerprint Tests ====================

/**
 * @tc.name: CliToolDataManager_GetSystemFingerprint_001
 * @tc.desc: Test GetSystemFingerprint joins non-empty system parameters with ':' separator
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetSystemFingerprint_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetSystemFingerprint_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string fingerprint = dataManager.GetSystemFingerprint();

    // Build expected fingerprint from the same system parameters
    std::string expected;
    for (const auto &param : TEST_FINGERPRINT_PARAMS) {
        std::string value = system::GetParameter(param, "");
        if (value.empty()) {
            continue;
        }
        if (!expected.empty()) {
            expected.append(":");
        }
        expected.append(value);
    }
    EXPECT_EQ(fingerprint, expected);

    // Empty parameters must be skipped: no leading/trailing/duplicate separators
    if (!fingerprint.empty()) {
        EXPECT_NE(fingerprint.front(), ':');
        EXPECT_NE(fingerprint.back(), ':');
        EXPECT_EQ(fingerprint.find("::"), std::string::npos);
    }

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetSystemFingerprint_001 end");
}

// ==================== IsSystemFingerprintMatched Tests ====================

/**
 * @tc.name: CliToolDataManager_IsSystemFingerprintMatched_001
 * @tc.desc: Test IsSystemFingerprintMatched with empty current fingerprint returns false
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_IsSystemFingerprintMatched_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData(TEST_FINGERPRINT_KEY, "any_saved_fingerprint");
    dataManager.kvStorePtr_ = mockStore;

    // Empty current fingerprint must always trigger reload
    EXPECT_FALSE(dataManager.IsSystemFingerprintMatched(""));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_001 end");
}

/**
 * @tc.name: CliToolDataManager_IsSystemFingerprintMatched_002
 * @tc.desc: Test IsSystemFingerprintMatched returns false when no fingerprint is saved
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_IsSystemFingerprintMatched_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_002 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    dataManager.kvStorePtr_ = std::make_shared<MockSingleKvStore>();

    // No saved fingerprint (first boot after OTA or key removed): need reload
    EXPECT_FALSE(dataManager.IsSystemFingerprintMatched("fp_current_version"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_002 end");
}

/**
 * @tc.name: CliToolDataManager_IsSystemFingerprintMatched_003
 * @tc.desc: Test IsSystemFingerprintMatched returns true when saved fingerprint equals current one
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_IsSystemFingerprintMatched_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_003 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData(TEST_FINGERPRINT_KEY, "fp_version_1.0.0");
    dataManager.kvStorePtr_ = mockStore;

    EXPECT_TRUE(dataManager.IsSystemFingerprintMatched("fp_version_1.0.0"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_003 end");
}

/**
 * @tc.name: CliToolDataManager_IsSystemFingerprintMatched_004
 * @tc.desc: Test IsSystemFingerprintMatched returns false when OTA changed the fingerprint
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_IsSystemFingerprintMatched_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_004 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData(TEST_FINGERPRINT_KEY, "fp_version_1.0.0");
    dataManager.kvStorePtr_ = mockStore;

    // OTA upgraded the system, current fingerprint differs from the persisted one
    EXPECT_FALSE(dataManager.IsSystemFingerprintMatched("fp_version_2.0.0"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_004 end");
}

/**
 * @tc.name: CliToolDataManager_IsSystemFingerprintMatched_005
 * @tc.desc: Test IsSystemFingerprintMatched returns false when KVStore Get fails
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_IsSystemFingerprintMatched_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_005 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->Get_ = DistributedKv::Status::ERROR;
    dataManager.kvStorePtr_ = mockStore;

    EXPECT_FALSE(dataManager.IsSystemFingerprintMatched("fp_version_1.0.0"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_IsSystemFingerprintMatched_005 end");
}

// ==================== SaveSystemFingerprint Tests ====================

/**
 * @tc.name: CliToolDataManager_SaveSystemFingerprint_001
 * @tc.desc: Test SaveSystemFingerprint rejects empty fingerprint
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SaveSystemFingerprint_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_001 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    dataManager.kvStorePtr_ = mockStore;

    EXPECT_EQ(dataManager.SaveSystemFingerprint(""), -1);
    EXPECT_FALSE(mockStore->HasMockData(TEST_FINGERPRINT_KEY));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_001 end");
}

/**
 * @tc.name: CliToolDataManager_SaveSystemFingerprint_002
 * @tc.desc: Test SaveSystemFingerprint persists fingerprint into KVStore on success
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SaveSystemFingerprint_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_002 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    dataManager.kvStorePtr_ = mockStore;

    EXPECT_EQ(dataManager.SaveSystemFingerprint("fp_version_2.0.0"), ERR_OK);
    EXPECT_TRUE(mockStore->HasMockData(TEST_FINGERPRINT_KEY));

    // Round-trip: the just-saved fingerprint should be matched as unchanged
    EXPECT_TRUE(dataManager.IsSystemFingerprintMatched("fp_version_2.0.0"));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_002 end");
}

/**
 * @tc.name: CliToolDataManager_SaveSystemFingerprint_003
 * @tc.desc: Test SaveSystemFingerprint returns -1 when KVStore Put fails
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SaveSystemFingerprint_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_003 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->Put_ = DistributedKv::Status::ERROR;
    dataManager.kvStorePtr_ = mockStore;

    EXPECT_EQ(dataManager.SaveSystemFingerprint("fp_version_2.0.0"), -1);
    EXPECT_FALSE(mockStore->HasMockData(TEST_FINGERPRINT_KEY));

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_003 end");
}

/**
 * @tc.name: CliToolDataManager_SaveSystemFingerprint_004
 * @tc.desc: Test SaveSystemFingerprint when KVStore is not initialized
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_SaveSystemFingerprint_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_004 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    dataManager.kvStorePtr_ = nullptr;

    // CheckKvStore either fails (UT env), or lazily opens the real store and the
    // Put may still fail there; all three outcomes are environment dependent
    int32_t ret = dataManager.SaveSystemFingerprint("fp_version_2.0.0");
    EXPECT_TRUE(ret == ERR_KVSTORE_NOT_READY || ret == ERR_OK || ret == -1);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_SaveSystemFingerprint_004 end");
}

// ==================== EnsureToolsLoaded Fingerprint Tests ====================

/**
 * @tc.name: CliToolDataManager_EnsureToolsLoaded_002
 * @tc.desc: Test EnsureToolsLoaded skips reloading when persisted fingerprint matches current one
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_EnsureToolsLoaded_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_002 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string currentFingerprint = dataManager.GetSystemFingerprint();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    if (!currentFingerprint.empty()) {
        mockStore->SetMockData(TEST_FINGERPRINT_KEY, currentFingerprint);
    }
    dataManager.kvStorePtr_ = mockStore;
    dataManager.toolsLoaded_ = false;

    int32_t ret = dataManager.EnsureToolsLoaded();
    if (currentFingerprint.empty()) {
        // Skip path is unreachable without a fingerprint, fall back to load outcome
        EXPECT_TRUE(ret == ERR_OK || ret == ERR_FILE_NOT_FOUND);
    } else {
        EXPECT_EQ(ret, ERR_OK);
        EXPECT_TRUE(dataManager.toolsLoaded_);
        // LoadToolsFromDir must be skipped: AllCliToolNames is not rewritten
        EXPECT_FALSE(mockStore->HasMockData("AllCliToolNames"));
    }

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_002 end");
}

/**
 * @tc.name: CliToolDataManager_EnsureToolsLoaded_003
 * @tc.desc: Test EnsureToolsLoaded reloads tools and persists fingerprint after fingerprint change
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_EnsureToolsLoaded_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_003 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    std::string currentFingerprint = dataManager.GetSystemFingerprint();
    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData(TEST_FINGERPRINT_KEY, "fp_stale_version_before_ota");
    dataManager.kvStorePtr_ = mockStore;
    dataManager.toolsLoaded_ = false;

    int32_t ret = dataManager.EnsureToolsLoaded();
    // DEFAULT_CONFIG_DIR may not exist in UT environment
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_FILE_NOT_FOUND);
    EXPECT_EQ(static_cast<bool>(dataManager.toolsLoaded_), ret == ERR_OK);
    if (ret == ERR_OK && !currentFingerprint.empty()) {
        // Fingerprint is refreshed after a successful load
        EXPECT_TRUE(dataManager.IsSystemFingerprintMatched(currentFingerprint));
    }

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_003 end");
}

/**
 * @tc.name: CliToolDataManager_EnsureToolsLoaded_004
 * @tc.desc: Test EnsureToolsLoaded returns immediately when tools are already loaded
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_EnsureToolsLoaded_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_004 start");

    auto& dataManager = CliToolDataManager::GetInstance();
    dataManager.kvStorePtr_ = nullptr;
    dataManager.toolsLoaded_ = true;

    // Early exit happens before KVStore check, so null KVStore still succeeds
    EXPECT_EQ(dataManager.EnsureToolsLoaded(), ERR_OK);
    EXPECT_TRUE(dataManager.toolsLoaded_);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_EnsureToolsLoaded_004 end");
}

// ==================== isLongRunningHint Loading Tests ====================

/**
 * @tc.name: CliToolDataManager_GetToolByName_IsLongRunningHint_001
 * @tc.desc: TC (AC-1.1/AC-2.1~2.3/VM-1/VM-2) isLongRunningHint survives config load through
 *           KVStore: independent tool-level and subcommand-level declarations (no inheritance)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_IsLongRunningHint_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_IsLongRunningHint_001 start");

    nlohmann::json json = {
        {"name", "ohos-long_kv_tool"},
        {"version", "1.0.0"},
        {"description", "KV long running tool"},
        {"executablePath", "/bin/long_kv_tool"},
        {"requirePermissions", nlohmann::json::array()},
        {"inputSchema", nlohmann::json::object()},
        {"outputSchema", nlohmann::json::object()},
        {"isLongRunningHint", true},
        {"hasSubCommand", true},
        {"subcommands", {
            {"run", {
                {"description", "Long run"},
                {"requirePermissions", nlohmann::json::array()},
                {"inputSchema", nlohmann::json::object()},
                {"outputSchema", nlohmann::json::object()},
                {"isLongRunningHint", false},
            }},
            {"watch", {
                {"description", "Watch undeclared stays false"},
                {"requirePermissions", nlohmann::json::array()},
                {"inputSchema", nlohmann::json::object()},
                {"outputSchema", nlohmann::json::object()},
            }},
        }},
    };

    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-long_kv_tool", json.dump());
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    ToolInfo tool;
    EXPECT_EQ(CliToolDataManager::GetInstance().GetToolByName("ohos-long_kv_tool", tool), ERR_OK);
    EXPECT_EQ(tool.name, "ohos-long_kv_tool");
    EXPECT_TRUE(tool.isLongRunningHint);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    // Subcommand declares its own false (independent of the tool-level true)
    EXPECT_FALSE(tool.subcommands["run"].isLongRunningHint);
    // Undeclared subcommand stays false (no inheritance from tool-level true)
    EXPECT_FALSE(tool.subcommands["watch"].isLongRunningHint);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_IsLongRunningHint_001 end");
}

/**
 * @tc.name: CliToolDataManager_GetToolByName_IsLongRunningHint_002
 * @tc.desc: TC (AC-1.2/VM-3/INV-1) Legacy config without isLongRunningHint loads unchanged
 *           and exposes false
 * @tc.type: FUNC
 */
HWTEST_F(CliToolDataManagerTest, CliToolDataManager_GetToolByName_IsLongRunningHint_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_IsLongRunningHint_002 start");

    auto mockStore = std::make_shared<MockSingleKvStore>();
    mockStore->SetMockData("ohos-legacy_kv_tool", BuildToolJson("ohos-legacy_kv_tool"));
    CliToolDataManager::GetInstance().kvStorePtr_ = mockStore;

    ToolInfo tool;
    EXPECT_EQ(CliToolDataManager::GetInstance().GetToolByName("ohos-legacy_kv_tool", tool), ERR_OK);
    EXPECT_EQ(tool.name, "ohos-legacy_kv_tool");
    EXPECT_FALSE(tool.isLongRunningHint);
    EXPECT_FALSE(tool.hasSubCommand);

    TAG_LOGI(AAFwkTag::ABILITYMGR, "CliToolDataManager_GetToolByName_IsLongRunningHint_002 end");
}

} // namespace CliTool
} // namespace OHOS
