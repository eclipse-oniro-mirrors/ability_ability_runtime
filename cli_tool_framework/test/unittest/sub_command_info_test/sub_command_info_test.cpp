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
#include <parcel.h>

#include "sub_command_info.h"

using namespace testing::ext;

namespace OHOS {
namespace CliTool {

class SubCommandInfoTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void SubCommandInfoTest::SetUpTestCase(void) {}
void SubCommandInfoTest::TearDownTestCase(void) {}
void SubCommandInfoTest::SetUp() {}
void SubCommandInfoTest::TearDown() {}

/**
 * @tc.name: SubCommandInfo_Marshalling_0100
 * @tc.desc: Test SubCommandInfo Marshalling with full data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Marshalling_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0100 start";

    SubCommandInfo subCmd;
    subCmd.description = "Test subcommand";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "{}";
    subCmd.outputSchema = "{}";
    subCmd.eventTypes = {"stdout", "stderr"};
    subCmd.eventSchemas = "{}";

    Parcel parcel;
    bool ret = subCmd.Marshalling(parcel);

    EXPECT_TRUE(ret);

    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Marshalling_0200
 * @tc.desc: Test SubCommandInfo Marshalling with empty data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Marshalling_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0200 start";

    SubCommandInfo subCmd;
    subCmd.description = "Test subcommand with empty data";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "";
    subCmd.outputSchema = "";
    subCmd.eventTypes = {};
    subCmd.eventSchemas = "";

    Parcel parcel;
    bool ret = subCmd.Marshalling(parcel);

    EXPECT_TRUE(ret);

    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0200 end";
}

/**
 * @tc.name: SubCommandInfo_Marshalling_0300
 * @tc.desc: Test SubCommandInfo Marshalling with multiple permissions
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Marshalling_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0300 start";

    SubCommandInfo subCmd;
    subCmd.description = "Test with multiple permissions";
    subCmd.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA", "ohos.permission.READ_STORAGE"};
    subCmd.inputSchema = R"({"type": "object", "properties": {"input": {"type": "string"}}})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventTypes = {"stdout", "stderr", "exit"};
    subCmd.eventSchemas = R"({"stdout": {"type": "string"}, "stderr": {"type": "string"}})";

    Parcel parcel;
    bool ret = subCmd.Marshalling(parcel);

    EXPECT_TRUE(ret);

    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_0300 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0100
 * @tc.desc: Test SubCommandInfo Unmarshalling with full data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0100 start";

    SubCommandInfo original;
    original.description = "Original subcommand";
    original.requirePermissions = {"ohos.permission.READ_STORAGE"};
    original.inputSchema = R"({"type": "object"})";
    original.outputSchema = R"({"type": "string"})";
    original.eventTypes = {"exit"};
    original.eventSchemas = R"({"exit": {"type": "object"}})";

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->description, "Original subcommand");
    EXPECT_EQ(result->requirePermissions.size(), 1u);

    delete result;

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0200
 * @tc.desc: Test SubCommandInfo Unmarshalling with empty data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0200 start";

    SubCommandInfo original;
    original.description = "Empty data";
    original.requirePermissions = {"ohos.permission.INTERNET"};
    original.inputSchema = "";
    original.outputSchema = "";
    original.eventTypes = {};
    original.eventSchemas = "";

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->description, "Empty data");

    delete result;

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0200 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0300
 * @tc.desc: Test SubCommandInfo Unmarshalling fail with empty parcel
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0300 start";

    Parcel parcel;
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    EXPECT_EQ(result, nullptr);

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0300 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0350
 * @tc.desc: Test SubCommandInfo Unmarshalling fails when requirePermissions is missing
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0350, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0350 start";

    Parcel parcel;
    ASSERT_TRUE(parcel.WriteString("partial subcommand"));
    parcel.RewindRead(0);

    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    EXPECT_EQ(result, nullptr);

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0350 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0360
 * @tc.desc: Test SubCommandInfo Unmarshalling fails when eventSchemas is missing
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0360, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0360 start";

    Parcel parcel;
    ASSERT_TRUE(parcel.WriteString("partial subcommand"));
    ASSERT_TRUE(parcel.WriteStringVector({"ohos.permission.INTERNET"}));
    ASSERT_TRUE(parcel.WriteString("{}"));
    ASSERT_TRUE(parcel.WriteString("{}"));
    ASSERT_TRUE(parcel.WriteStringVector({"stdout"}));
    parcel.RewindRead(0);

    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    EXPECT_EQ(result, nullptr);

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0360 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0370
 * @tc.desc: Test SubCommandInfo Unmarshalling fails on intermediate missing fields
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0370, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0370 start";

    Parcel missingInputSchemaParcel;
    ASSERT_TRUE(missingInputSchemaParcel.WriteString("partial subcommand"));
    ASSERT_TRUE(missingInputSchemaParcel.WriteStringVector({"ohos.permission.INTERNET"}));
    missingInputSchemaParcel.RewindRead(0);
    EXPECT_EQ(SubCommandInfo::Unmarshalling(missingInputSchemaParcel), nullptr);

    Parcel missingOutputSchemaParcel;
    ASSERT_TRUE(missingOutputSchemaParcel.WriteString("partial subcommand"));
    ASSERT_TRUE(missingOutputSchemaParcel.WriteStringVector({"ohos.permission.INTERNET"}));
    ASSERT_TRUE(missingOutputSchemaParcel.WriteString("{}"));
    missingOutputSchemaParcel.RewindRead(0);
    EXPECT_EQ(SubCommandInfo::Unmarshalling(missingOutputSchemaParcel), nullptr);

    Parcel missingEventTypesParcel;
    ASSERT_TRUE(missingEventTypesParcel.WriteString("partial subcommand"));
    ASSERT_TRUE(missingEventTypesParcel.WriteStringVector({"ohos.permission.INTERNET"}));
    ASSERT_TRUE(missingEventTypesParcel.WriteString("{}"));
    ASSERT_TRUE(missingEventTypesParcel.WriteString("{}"));
    missingEventTypesParcel.RewindRead(0);
    EXPECT_EQ(SubCommandInfo::Unmarshalling(missingEventTypesParcel), nullptr);

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0370 end";
}

/**
 * @tc.name: SubCommandInfo_Unmarshalling_0400
 * @tc.desc: Test SubCommandInfo Unmarshalling with full data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Unmarshalling_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0400 start";

    SubCommandInfo original;
    original.description = "Full test subcommand";
    original.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    original.inputSchema =
        R"({"type": "object", "properties": {"arg1": {"type": "string"}, "arg2": {"type": "number"}}})";
    original.outputSchema = R"({"type": "object", "properties": {"result": {"type": "string"}}})";
    original.eventTypes = {"stdout", "stderr", "exit", "error"};
    original.eventSchemas =
        R"({"stdout": {"type": "string"}, "stderr": {"type": "string"}, "exit": {"type": "number"}})";

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->description, "Full test subcommand");
    EXPECT_EQ(result->requirePermissions.size(), 2u);
    EXPECT_EQ(result->requirePermissions[0], "ohos.permission.INTERNET");
    EXPECT_EQ(result->requirePermissions[1], "ohos.permission.CAMERA");
    EXPECT_EQ(result->eventTypes.size(), 4u);

    delete result;

    GTEST_LOG_(INFO) << "SubCommandInfo_Unmarshalling_0400 end";
}

/**
 * @tc.name: SubCommandInfo_Marshalling_Unmarshalling_RoundTrip_0100
 * @tc.desc: Test SubCommandInfo Marshalling and Unmarshalling round trip
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Marshalling_Unmarshalling_RoundTrip_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_Unmarshalling_RoundTrip_0100 start";

    SubCommandInfo original;
    original.description = "Round trip test";
    original.requirePermissions = {"ohos.permission.WRITE_STORAGE"};
    original.inputSchema = R"({"type": "object"})";
    original.outputSchema = R"({"type": "array"})";
    original.eventTypes = {"event1", "event2"};
    original.eventSchemas = R"({"event1": {}, "event2": {}})";

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->description, original.description);
    EXPECT_EQ(result->requirePermissions, original.requirePermissions);
    EXPECT_EQ(result->inputSchema, original.inputSchema);
    EXPECT_EQ(result->outputSchema, original.outputSchema);
    EXPECT_EQ(result->eventTypes, original.eventTypes);
    EXPECT_EQ(result->eventSchemas, original.eventSchemas);

    delete result;

    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_Unmarshalling_RoundTrip_0100 end";
}

/**
 * @tc.name: SubCommandInfo_DefaultConstructor_0100
 * @tc.desc: Test SubCommandInfo default constructor
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_DefaultConstructor_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_DefaultConstructor_0100 start";

    SubCommandInfo subCmd;

    EXPECT_TRUE(subCmd.description.empty());
    EXPECT_TRUE(subCmd.requirePermissions.empty());
    EXPECT_TRUE(subCmd.inputSchema.empty());
    EXPECT_TRUE(subCmd.outputSchema.empty());
    EXPECT_TRUE(subCmd.eventTypes.empty());
    EXPECT_TRUE(subCmd.eventSchemas.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_DefaultConstructor_0100 end";
}

// ==================== ParseFromJson Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_0100
 * @tc.desc: Test SubCommandInfo ParseFromJson with full data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0100 start";

    nlohmann::json json = R"({
        "description": "Test subcommand from JSON",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.CAMERA"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", "stderr"],
        "eventSchemas": {"stdout": {"type": "string"}}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.description, "Test subcommand from JSON");
    EXPECT_EQ(subCmd.requirePermissions.size(), 2u);
    EXPECT_EQ(subCmd.requirePermissions[0], "ohos.permission.INTERNET");
    EXPECT_EQ(subCmd.requirePermissions[1], "ohos.permission.CAMERA");
    EXPECT_FALSE(subCmd.inputSchema.empty());
    EXPECT_FALSE(subCmd.outputSchema.empty());
    EXPECT_EQ(subCmd.eventTypes.size(), 2u);
    EXPECT_FALSE(subCmd.eventSchemas.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_0200
 * @tc.desc: Test SubCommandInfo ParseFromJson with empty JSON (required fields missing)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0200 start";

    nlohmann::json json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // required fields missing

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_0300
 * @tc.desc: Test SubCommandInfo ParseFromJson with minimal required data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0300 start";

    nlohmann::json json = R"({
        "description": "Minimal required data",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {},
        "outputSchema": {}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.description, "Minimal required data");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0300 end";
}

// ==================== ParseToJson Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseToJson_1300
 * @tc.desc: Test SubCommandInfo ParseToJson with full data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_1300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1300 start";

    SubCommandInfo subCmd;
    subCmd.description = "Test to JSON";
    subCmd.requirePermissions = {"ohos.permission.READ_STORAGE"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventTypes = {"event1"};
    subCmd.eventSchemas = R"({"event1": {"type": "object"}})";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Test to JSON");
    EXPECT_EQ(json["requirePermissions"].size(), 1u);
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_EQ(json["inputSchema"]["type"], "object");
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_EQ(json["outputSchema"]["type"], "string");
    EXPECT_EQ(json["eventTypes"].size(), 1u);
    EXPECT_TRUE(json["eventSchemas"].is_object());
    EXPECT_EQ(json["eventSchemas"]["event1"]["type"], "object");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1300 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0200
 * @tc.desc: Test SubCommandInfo ParseToJson with empty data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0200 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty data to JSON";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "";
    subCmd.outputSchema = "";
    subCmd.eventTypes = {};
    subCmd.eventSchemas = "";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Empty data to JSON");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0300
 * @tc.desc: Test SubCommandInfo ParseToJson with default values
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0300 start";

    SubCommandInfo subCmd;

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_TRUE(json.contains("description"));
    EXPECT_TRUE(json["description"].is_string());
    EXPECT_TRUE(json["description"].get<std::string>().empty());
    EXPECT_TRUE(json.contains("requirePermissions"));
    EXPECT_TRUE(json["requirePermissions"].is_array());
    EXPECT_TRUE(json["requirePermissions"].empty());
    EXPECT_FALSE(json.contains("inputSchema"));
    EXPECT_FALSE(json.contains("outputSchema"));
    EXPECT_TRUE(json.contains("eventTypes"));
    EXPECT_TRUE(json["eventTypes"].is_array());
    EXPECT_TRUE(json["eventTypes"].empty());
    EXPECT_FALSE(json.contains("eventSchemas"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0300 end";
}

// ==================== ParseFromJson/ParseToJson Round Trip Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_ParseToJson_RoundTrip_0100
 * @tc.desc: Test SubCommandInfo ParseFromJson and ParseToJson round trip
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_ParseToJson_RoundTrip_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_ParseToJson_RoundTrip_0100 start";

    nlohmann::json originalJson = R"({
        "description": "Round trip test",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object", "properties": {"input": {"type": "string"}}},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", "stderr", "exit"],
        "eventSchemas": {"stdout": {"type": "string"}, "exit": {"type": "number"}}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(originalJson, subCmd);
    EXPECT_TRUE(result);
    nlohmann::json resultJson = subCmd.ParseToJson();

    EXPECT_EQ(resultJson["description"], originalJson["description"]);
    EXPECT_EQ(resultJson["requirePermissions"], originalJson["requirePermissions"]);
    EXPECT_EQ(resultJson["eventTypes"], originalJson["eventTypes"]);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_ParseToJson_RoundTrip_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0400
 * @tc.desc: Test SubCommandInfo ParseToJson with invalid inputSchema JSON string
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0400 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid inputSchema test";
    subCmd.inputSchema = "invalid json string";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = R"({"event1": {"type": "object"}})";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Invalid inputSchema test");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_EQ(json["inputSchema"], "invalid json string");
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_EQ(json["outputSchema"]["type"], "string");
    EXPECT_TRUE(json.contains("eventSchemas"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0400 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0500
 * @tc.desc: Test SubCommandInfo ParseToJson with invalid outputSchema JSON string
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0500 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid outputSchema test";
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = "{invalid json}";
    subCmd.eventSchemas = "{}";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Invalid outputSchema test");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_EQ(json["inputSchema"]["type"], "object");
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_EQ(json["outputSchema"], "{invalid json}");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0500 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0600
 * @tc.desc: Test SubCommandInfo ParseToJson with invalid eventSchemas JSON string
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0600 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid eventSchemas test";
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = "not a valid json";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Invalid eventSchemas test");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_EQ(json["eventSchemas"], "not a valid json");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0600 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0700
 * @tc.desc: Test SubCommandInfo ParseToJson with complex valid inputSchema
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0700 start";

    SubCommandInfo subCmd;
    subCmd.description = "Complex schema test";
    subCmd.inputSchema = R"({
        "type": "object",
        "properties": {
            "name": {"type": "string", "description": "User name"},
            "age": {"type": "number", "minimum": 0},
            "address": {
                "type": "object",
                "properties": {
                    "city": {"type": "string"},
                    "country": {"type": "string"}
                },
                "required": ["city"]
            }
        },
        "required": ["name"]
    })";
    subCmd.outputSchema = R"({"type": "array", "items": {"type": "string"}})";
    subCmd.eventSchemas = R"({
        "stdout": {"type": "string"},
        "stderr": {"type": "string"},
        "exit": {"type": "number"}
    })";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_TRUE(json["inputSchema"].contains("properties"));
    EXPECT_TRUE(json["inputSchema"]["properties"].contains("name"));
    EXPECT_TRUE(json["inputSchema"]["properties"].contains("address"));

    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_EQ(json["outputSchema"]["type"], "array");

    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_TRUE(json["eventSchemas"].is_object());
    EXPECT_TRUE(json["eventSchemas"].contains("stdout"));
    EXPECT_TRUE(json["eventSchemas"].contains("exit"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0700 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0800
 * @tc.desc: Test SubCommandInfo ParseToJson with all invalid schemas
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0800 start";

    SubCommandInfo subCmd;
    subCmd.description = "All invalid schemas";
    subCmd.inputSchema = "invalid";
    subCmd.outputSchema = "also invalid";
    subCmd.eventSchemas = "invalid too";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "All invalid schemas");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_EQ(json["inputSchema"], "invalid");
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_EQ(json["outputSchema"], "also invalid");
    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_EQ(json["eventSchemas"], "invalid too");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0800 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_0900
 * @tc.desc: Test SubCommandInfo ParseToJson with empty inputSchema
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0900 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty inputSchema test";
    subCmd.inputSchema = "";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = "{}";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Empty inputSchema test");
    EXPECT_FALSE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_0900 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_1000
 * @tc.desc: Test SubCommandInfo ParseToJson with empty outputSchema
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1000 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty outputSchema test";
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = "";
    subCmd.eventSchemas = "{}";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Empty outputSchema test");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_FALSE(json.contains("outputSchema"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1000 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_1100
 * @tc.desc: Test SubCommandInfo ParseToJson with empty eventSchemas
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1100 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty eventSchemas test";
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = "";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_EQ(json["description"], "Empty eventSchemas test");
    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_FALSE(json.contains("eventSchemas"));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_1200
 * @tc.desc: Test SubCommandInfo ParseToJson with array type schemas
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_1200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1200 start";

    SubCommandInfo subCmd;
    subCmd.description = "Array schema test";
    subCmd.inputSchema = R"({"type": "array", "items": {"type": "number"}})";
    subCmd.outputSchema = R"({"type": "array", "items": {"type": "object"}})";
    subCmd.eventSchemas = R"({"events": {"type": "array"}})";

    nlohmann::json json = subCmd.ParseToJson();

    EXPECT_TRUE(json.contains("inputSchema"));
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_EQ(json["inputSchema"]["type"], "array");

    EXPECT_TRUE(json.contains("outputSchema"));
    EXPECT_TRUE(json["outputSchema"].is_object());
    EXPECT_EQ(json["outputSchema"]["type"], "array");

    EXPECT_TRUE(json.contains("eventSchemas"));
    EXPECT_TRUE(json["eventSchemas"].is_object());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1200 end";
}

// ==================== ParseFromJson Validation Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0100
 * @tc.desc: Test SubCommandInfo ParseFromJson with empty description (description is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0100 start";

    nlohmann::json json = R"({
        "description": "",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // description must be non-empty

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0200
 * @tc.desc: Test SubCommandInfo ParseFromJson without description (description is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0200 start";

    nlohmann::json json = R"({
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // description is required

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0300
 * @tc.desc: Test SubCommandInfo ParseFromJson with duplicate requirePermissions (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0300 start";

    nlohmann::json json = R"({
        "description": "Duplicate permissions",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);  // duplicate permissions are now allowed

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0300 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0400
 * @tc.desc: Test SubCommandInfo ParseFromJson with non-string requirePermissions
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0400 start";

    nlohmann::json json = R"({
        "description": "Non-string permission",
        "requirePermissions": ["ohos.permission.INTERNET", 123],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // all permissions must be strings

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0400 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0401
 * @tc.desc: Test SubCommandInfo ParseFromJson with empty string in requirePermissions (empty strings are skipped)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0401, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0401 start";

    nlohmann::json json = R"({
        "description": "Empty string permission",
        "requirePermissions": ["ohos.permission.INTERNET", "", "ohos.permission.CAMERA"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);  // empty strings are skipped
    EXPECT_EQ(subCmd.requirePermissions.size(), 2u);  // only non-empty permissions stored
    EXPECT_EQ(subCmd.requirePermissions[0], "ohos.permission.INTERNET");
    EXPECT_EQ(subCmd.requirePermissions[1], "ohos.permission.CAMERA");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0401 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0500
 * @tc.desc: Test SubCommandInfo ParseFromJson with requirePermissions not array
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0500 start";

    nlohmann::json json = R"({
        "description": "Permissions not array",
        "requirePermissions": "ohos.permission.INTERNET",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // requirePermissions must be array

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0500 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0600
 * @tc.desc: Test SubCommandInfo ParseFromJson without inputSchema (inputSchema is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0600 start";

    nlohmann::json json = R"({
        "description": "No inputSchema",
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // inputSchema is required

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0600 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0700
 * @tc.desc: Test SubCommandInfo ParseFromJson with inputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0700 start";

    nlohmann::json json = R"({
        "description": "inputSchema not object",
        "inputSchema": "not an object",
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // inputSchema must be object

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0700 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0800
 * @tc.desc: Test SubCommandInfo ParseFromJson without outputSchema (outputSchema is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0800 start";

    nlohmann::json json = R"({
        "description": "No outputSchema",
        "inputSchema": {"type": "object"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // outputSchema is required

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0800 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_0900
 * @tc.desc: Test SubCommandInfo ParseFromJson with outputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0900 start";

    nlohmann::json json = R"({
        "description": "outputSchema not object",
        "inputSchema": {"type": "object"},
        "outputSchema": 123
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // outputSchema must be object

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_0900 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1000
 * @tc.desc: Test SubCommandInfo ParseFromJson with duplicate eventTypes (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1000 start";

    nlohmann::json json = R"({
        "description": "Duplicate eventTypes",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", "stdout"]
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);  // duplicate eventTypes are now allowed

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1000 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1100
 * @tc.desc: Test SubCommandInfo ParseFromJson with non-string eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1100 start";

    nlohmann::json json = R"({
        "description": "Non-string eventType",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", 123]
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // all eventTypes must be strings

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1101
 * @tc.desc: Test SubCommandInfo ParseFromJson with empty string in eventTypes (empty strings are skipped)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1101, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1101 start";

    nlohmann::json json = R"({
        "description": "Empty string eventType",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", "", "stderr"]
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    ASSERT_TRUE(result);  // empty strings are skipped
    EXPECT_EQ(subCmd.eventTypes.size(), 2u);  // only non-empty eventTypes stored
    EXPECT_EQ(subCmd.eventTypes[0], "stdout");
    EXPECT_EQ(subCmd.eventTypes[1], "stderr");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1101 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1200
 * @tc.desc: Test SubCommandInfo ParseFromJson with eventTypes not array
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1200 start";

    nlohmann::json json = R"({
        "description": "eventTypes not array",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": "stdout"
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // eventTypes must be array

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1300
 * @tc.desc: Test SubCommandInfo ParseFromJson with eventSchemas not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1300 start";

    nlohmann::json json = R"({
        "description": "eventSchemas not object",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": "not an object"
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // eventSchemas must be object

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1300 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1400
 * @tc.desc: Test SubCommandInfo ParseFromJson without requirePermissions (requirePermissions is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1400 start";

    nlohmann::json json = R"({
        "description": "No requirePermissions",
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_FALSE(result);  // requirePermissions is required

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1400 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1401
 * @tc.desc: Test SubCommandInfo ParseFromJson with empty requirePermissions array (valid)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1401, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1401 start";

    nlohmann::json json = R"({
        "description": "Empty requirePermissions",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);  // empty requirePermissions array is valid
    EXPECT_TRUE(subCmd.requirePermissions.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1401 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1402
 * @tc.desc: Test SubCommandInfo ParseFromJson with valid minimal data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1402, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1402 start";

    nlohmann::json json = R"({
        "description": "Minimal valid subcommand",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.description, "Minimal valid subcommand");
    EXPECT_EQ(subCmd.requirePermissions.size(), 1u);
    EXPECT_TRUE(subCmd.eventTypes.empty());
    EXPECT_TRUE(subCmd.eventSchemas.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1402 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1500
 * @tc.desc: Test SubCommandInfo ParseFromJson with unique requirePermissions
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1500 start";

    nlohmann::json json = R"({
        "description": "Unique permissions",
        "requirePermissions": ["ohos.permission.INTERNET", "ohos.permission.CAMERA", "ohos.permission.READ_STORAGE"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.requirePermissions.size(), 3u);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1500 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1600
 * @tc.desc: Test SubCommandInfo ParseFromJson with unique eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1600 start";

    nlohmann::json json = R"({
        "description": "Unique eventTypes",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventTypes": ["stdout", "stderr", "exit"]
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.eventTypes.size(), 3u);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1600 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Validation_1700
 * @tc.desc: Test SubCommandInfo ParseFromJson with valid eventSchemas object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Validation_1700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1700 start";

    nlohmann::json json = R"({
        "description": "Valid eventSchemas",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "eventSchemas": {"stdout": {"type": "string"}, "exit": {"type": "number"}}
    })"_json;

    SubCommandInfo subCmd;
    bool result = SubCommandInfo::ParseFromJson(json, subCmd);

    EXPECT_TRUE(result);
    EXPECT_FALSE(subCmd.eventSchemas.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Validation_1700 end";
}

// ==================== Validate Tests ====================

/**
 * @tc.name: SubCommandInfo_Validate_0100
 * @tc.desc: Test SubCommandInfo::Validate with valid data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0100 start";

    SubCommandInfo subCmd;
    subCmd.description = "Valid subcommand";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0200
 * @tc.desc: Test SubCommandInfo::Validate with empty description
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0200 start";

    SubCommandInfo subCmd;
    subCmd.description = "";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0200 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0250
 * @tc.desc: Test SubCommandInfo::Validate with empty requirePermissions (valid)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0250, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0250 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty requirePermissions";
    subCmd.requirePermissions = {};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));  // empty requirePermissions is valid

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0250 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0300
 * @tc.desc: Test SubCommandInfo::Validate with duplicate requirePermissions (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0300 start";

    SubCommandInfo subCmd;
    subCmd.description = "Duplicate permissions";
    subCmd.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));  // duplicate permissions are now allowed

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0300 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0400
 * @tc.desc: Test SubCommandInfo::Validate with unique requirePermissions
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0400 start";

    SubCommandInfo subCmd;
    subCmd.description = "Unique permissions";
    subCmd.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0400 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0500
 * @tc.desc: Test SubCommandInfo::Validate with empty inputSchema (inputSchema is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0500 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty inputSchema";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));  // inputSchema is required

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0500 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0600
 * @tc.desc: Test SubCommandInfo::Validate with invalid inputSchema JSON
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0600 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid inputSchema";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "not a valid json";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0600 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0700
 * @tc.desc: Test SubCommandInfo::Validate with inputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0700 start";

    SubCommandInfo subCmd;
    subCmd.description = "inputSchema not object";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"("just a string")";
    subCmd.outputSchema = R"({"type": "string"})";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0700 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0800
 * @tc.desc: Test SubCommandInfo::Validate with empty outputSchema (outputSchema is required)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0800 start";

    SubCommandInfo subCmd;
    subCmd.description = "Empty outputSchema";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = "";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));  // outputSchema is required

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0800 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_0900
 * @tc.desc: Test SubCommandInfo::Validate with invalid outputSchema JSON
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0900 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid outputSchema";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = "{invalid json}";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_0900 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1000
 * @tc.desc: Test SubCommandInfo::Validate with outputSchema not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1000, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1000 start";

    SubCommandInfo subCmd;
    subCmd.description = "outputSchema not object";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = "123";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1000 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1100
 * @tc.desc: Test SubCommandInfo::Validate with duplicate eventTypes (duplicates are allowed)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1100 start";

    SubCommandInfo subCmd;
    subCmd.description = "Duplicate eventTypes";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventTypes = {"stdout", "stdout"};

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));  // duplicate eventTypes are now allowed

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1100 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1200
 * @tc.desc: Test SubCommandInfo::Validate with unique eventTypes
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1200 start";

    SubCommandInfo subCmd;
    subCmd.description = "Unique eventTypes";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventTypes = {"stdout", "stderr", "exit"};

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1200 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1300
 * @tc.desc: Test SubCommandInfo::Validate with invalid eventSchemas JSON
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1300 start";

    SubCommandInfo subCmd;
    subCmd.description = "Invalid eventSchemas";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = "not a valid json";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1300 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1400
 * @tc.desc: Test SubCommandInfo::Validate with eventSchemas not object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1400 start";

    SubCommandInfo subCmd;
    subCmd.description = "eventSchemas not object";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = R"("just a string")";

    EXPECT_FALSE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1400 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1500
 * @tc.desc: Test SubCommandInfo::Validate with valid eventSchemas object
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1500, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1500 start";

    SubCommandInfo subCmd;
    subCmd.description = "Valid eventSchemas";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = R"({"type": "object"})";
    subCmd.outputSchema = R"({"type": "string"})";
    subCmd.eventSchemas = R"({"stdout": {"type": "string"}})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1500 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1600
 * @tc.desc: Test SubCommandInfo::Validate with all valid fields
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1600, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1600 start";

    SubCommandInfo subCmd;
    subCmd.description = "All valid fields";
    subCmd.requirePermissions = {"ohos.permission.INTERNET", "ohos.permission.CAMERA"};
    subCmd.inputSchema = R"({"type": "object", "properties": {"input": {"type": "string"}}})";
    subCmd.outputSchema = R"({"type": "array", "items": {"type": "string"}})";
    subCmd.eventTypes = {"stdout", "stderr", "exit"};
    subCmd.eventSchemas = R"({"stdout": {"type": "string"}, "exit": {"type": "number"}})";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1600 end";
}

/**
 * @tc.name: SubCommandInfo_Validate_1700
 * @tc.desc: Test SubCommandInfo::Validate with minimal valid data
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1700, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1700 start";

    SubCommandInfo subCmd;
    subCmd.description = "Minimal";
    subCmd.requirePermissions = {"ohos.permission.INTERNET"};
    subCmd.inputSchema = "{}";
    subCmd.outputSchema = "{}";

    EXPECT_TRUE(SubCommandInfo::Validate(subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1700 end";
}

// ==================== ParseFromJson Missing/Wrong Field Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_0180
 * @tc.desc: Test ParseFromJson fails for each missing/wrong required field
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_0180, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0180 start";

    auto validJson = R"({
        "description": "test sub",
        "requirePermissions": ["ohos.permission.INTERNET"],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "object"}
    })"_json;

    // missing description
    auto missingDesc = validJson;
    missingDesc.erase("description");
    SubCommandInfo subCmd;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(missingDesc, subCmd));

    // wrong type description
    auto wrongDesc = validJson;
    wrongDesc["description"] = 42;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(wrongDesc, subCmd));

    // empty description
    auto emptyDesc = validJson;
    emptyDesc["description"] = "";
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(emptyDesc, subCmd));

    // missing requirePermissions
    auto missingPerms = validJson;
    missingPerms.erase("requirePermissions");
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(missingPerms, subCmd));

    // non-array requirePermissions
    auto wrongPerms = validJson;
    wrongPerms["requirePermissions"] = "not-array";
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(wrongPerms, subCmd));

    // non-string permission item
    auto badPerm = validJson;
    badPerm["requirePermissions"] = {42};
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(badPerm, subCmd));

    // empty permission entries skipped
    auto emptyPerm = validJson;
    emptyPerm["requirePermissions"] = {"", "ohos.permission.INTERNET"};
    EXPECT_TRUE(SubCommandInfo::ParseFromJson(emptyPerm, subCmd));
    EXPECT_EQ(subCmd.requirePermissions.size(), 1u);

    // missing inputSchema
    auto missingInput = validJson;
    missingInput.erase("inputSchema");
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(missingInput, subCmd));

    // non-object inputSchema
    auto wrongInput = validJson;
    wrongInput["inputSchema"] = "string";
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(wrongInput, subCmd));

    // missing outputSchema
    auto missingOutput = validJson;
    missingOutput.erase("outputSchema");
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(missingOutput, subCmd));

    // non-object outputSchema
    auto wrongOutput = validJson;
    wrongOutput["outputSchema"] = 123;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(wrongOutput, subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0180 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_0190
 * @tc.desc: Test ParseFromJson optional eventTypes and eventSchemas branches
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_0190, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0190 start";

    auto validJson = R"({
        "description": "test sub",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "object"}
    })"_json;

    // non-array eventTypes
    auto badEventTypes = validJson;
    badEventTypes["eventTypes"] = "not-array";
    SubCommandInfo subCmd;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(badEventTypes, subCmd));

    // non-string event type
    auto badEventItem = validJson;
    badEventItem["eventTypes"] = {42};
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(badEventItem, subCmd));

    // empty event type entries skipped
    auto emptyEvent = validJson;
    emptyEvent["eventTypes"] = {"", "exit"};
    EXPECT_TRUE(SubCommandInfo::ParseFromJson(emptyEvent, subCmd));
    EXPECT_EQ(subCmd.eventTypes.size(), 1u);

    // non-object eventSchemas
    auto badEventSchemas = validJson;
    badEventSchemas["eventSchemas"] = "not-object";
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(badEventSchemas, subCmd));

    // valid optional fields
    auto withOptional = validJson;
    withOptional["eventTypes"] = {"stdout"};
    withOptional["eventSchemas"] = {{"stdout", {{"type", "string"}}}};
    subCmd = SubCommandInfo();
    EXPECT_TRUE(SubCommandInfo::ParseFromJson(withOptional, subCmd));
    EXPECT_EQ(subCmd.eventTypes.size(), 1u);
    EXPECT_FALSE(subCmd.eventSchemas.empty());

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_0190 end";
}

// ==================== ParseToJson Schema String Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseToJson_1400
 * @tc.desc: Test ParseToJson emits valid schema as JSON, invalid as string
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_1400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1400 start";

    SubCommandInfo subCmd;
    subCmd.description = "test";
    subCmd.inputSchema = R"({"type":"object"})";
    subCmd.outputSchema = "{invalid}";
    subCmd.eventSchemas = "{also-bad}";

    nlohmann::json json = subCmd.ParseToJson();
    EXPECT_TRUE(json["inputSchema"].is_object());
    EXPECT_EQ(json["outputSchema"], "{invalid}");
    EXPECT_EQ(json["eventSchemas"], "{also-bad}");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_1400 end";
}

// ==================== Validate Failure Branch Tests ====================

/**
 * @tc.name: SubCommandInfo_Validate_1800
 * @tc.desc: Test Validate rejects empty/invalid schemas and eventSchemas
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Validate_1800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1800 start";

    auto valid = []() {
        SubCommandInfo subCmd;
        subCmd.description = "desc";
        subCmd.inputSchema = R"({"type":"object"})";
        subCmd.outputSchema = R"({"type":"object"})";
        return subCmd;
    };

    // empty description
    auto emptyDesc = valid();
    emptyDesc.description = "";
    EXPECT_FALSE(SubCommandInfo::Validate(emptyDesc));

    // empty inputSchema
    auto emptyInput = valid();
    emptyInput.inputSchema = "";
    EXPECT_FALSE(SubCommandInfo::Validate(emptyInput));

    // invalid inputSchema JSON
    auto badInput = valid();
    badInput.inputSchema = "{bad}";
    EXPECT_FALSE(SubCommandInfo::Validate(badInput));

    // non-object inputSchema
    auto nonObjInput = valid();
    nonObjInput.inputSchema = R"("not-object")";
    EXPECT_FALSE(SubCommandInfo::Validate(nonObjInput));

    // empty outputSchema
    auto emptyOutput = valid();
    emptyOutput.outputSchema = "";
    EXPECT_FALSE(SubCommandInfo::Validate(emptyOutput));

    // invalid outputSchema JSON
    auto badOutput = valid();
    badOutput.outputSchema = "{bad}";
    EXPECT_FALSE(SubCommandInfo::Validate(badOutput));

    // non-object outputSchema
    auto nonObjOutput = valid();
    nonObjOutput.outputSchema = "42";
    EXPECT_FALSE(SubCommandInfo::Validate(nonObjOutput));

    // invalid eventSchemas
    auto badEventSchemas = valid();
    badEventSchemas.eventSchemas = "{invalid}";
    EXPECT_FALSE(SubCommandInfo::Validate(badEventSchemas));

    // non-object eventSchemas
    auto nonObjEvent = valid();
    nonObjEvent.eventSchemas = R"("string")";
    EXPECT_FALSE(SubCommandInfo::Validate(nonObjEvent));

    // valid with empty eventSchemas (accepted)
    auto noEvent = valid();
    noEvent.eventSchemas = "";
    EXPECT_TRUE(SubCommandInfo::Validate(noEvent));

    // valid with proper eventSchemas
    auto withEvent = valid();
    withEvent.eventSchemas = R"({"stdout":{"type":"string"}})";
    EXPECT_TRUE(SubCommandInfo::Validate(withEvent));

    GTEST_LOG_(INFO) << "SubCommandInfo_Validate_1800 end";
}

// ==================== SubCommandInfo Cancelable Tests (REQ 20261029538734) ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Cancelable_0100
 * @tc.desc: TC-1 (AC-2.1/R-1) ParseFromJson reads an explicit subcommand-level declaration,
 *           both true and false
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Cancelable_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0100 start";

    nlohmann::json declaredTrue = R"({
        "description": "Subcommand declaring cancellation support",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "cancelable": true
    })"_json;

    SubCommandInfo supportsSubCmd;
    bool result = SubCommandInfo::ParseFromJson(declaredTrue, supportsSubCmd);

    EXPECT_TRUE(result);
    EXPECT_TRUE(supportsSubCmd.cancelable);

    nlohmann::json declaredFalse = R"({
        "description": "Subcommand explicitly rejecting cancellation",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "cancelable": false
    })"_json;

    SubCommandInfo rejectsSubCmd;
    result = SubCommandInfo::ParseFromJson(declaredFalse, rejectsSubCmd);

    EXPECT_TRUE(result);
    EXPECT_FALSE(rejectsSubCmd.cancelable);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Cancelable_0200
 * @tc.desc: TC-2 (AC-2.2/INV-2) ParseFromJson without cancelable keeps the false default;
 *           the missing key is not an error for a legacy config value
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Cancelable_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0200 start";

    // Legacy value form: a config.json written before the field existed carries no key.
    nlohmann::json legacyJson = R"({
        "description": "Legacy subcommand without cancelable",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    EXPECT_FALSE(subCmd.cancelable);
    bool result = SubCommandInfo::ParseFromJson(legacyJson, subCmd);

    EXPECT_TRUE(result);
    EXPECT_FALSE(subCmd.cancelable);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Cancelable_0300
 * @tc.desc: TC-3 (R-2) ParseFromJson rejects a non-boolean cancelable (only boolean values
 *           are accepted; the build-time whitelist is the first gate, parsing is the second)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Cancelable_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0300 start";

    auto baseJson = R"({
        "description": "Subcommand with mistyped cancelable",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;

    auto stringJson = baseJson;
    stringJson["cancelable"] = "true";
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(stringJson, subCmd));

    auto numberJson = baseJson;
    numberJson["cancelable"] = 1;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(numberJson, subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Cancelable_0300 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_Cancelable_0100
 * @tc.desc: TC-4 (AC-2.1/INV-2) ParseToJson emits the cancelable key unconditionally, with
 *           the declared value or the false default, so a stored value stays self-describing
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_Cancelable_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_Cancelable_0100 start";

    SubCommandInfo declared;
    declared.description = "Declared subcommand";
    declared.cancelable = true;

    nlohmann::json declaredJson = declared.ParseToJson();

    EXPECT_TRUE(declaredJson.contains("cancelable"));
    EXPECT_TRUE(declaredJson["cancelable"].is_boolean());
    EXPECT_EQ(declaredJson["cancelable"], true);

    // Default-constructed value: the key is still present with the false default.
    SubCommandInfo defaults;
    EXPECT_FALSE(defaults.cancelable);

    nlohmann::json defaultsJson = defaults.ParseToJson();

    EXPECT_TRUE(defaultsJson.contains("cancelable"));
    EXPECT_TRUE(defaultsJson["cancelable"].is_boolean());
    EXPECT_EQ(defaultsJson["cancelable"], false);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_Cancelable_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Cancelable_RoundTripParcel_0100
 * @tc.desc: TC-5 (OH-ARCH-IPC-SAF/INV-2) Marshalling/Unmarshalling round trip preserves the
 *           declared value and the false default (the new field rides at the tail of the stream)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Cancelable_RoundTripParcel_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Cancelable_RoundTripParcel_0100 start";

    // Group 1: declared value survives the parcel round trip.
    SubCommandInfo declared;
    declared.description = "Declared subcommand";
    declared.cancelable = true;

    Parcel parcel;
    ASSERT_TRUE(declared.Marshalling(parcel));
    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->cancelable);
    delete result;

    // Group 2: default value stays false through the parcel round trip.
    SubCommandInfo defaults;
    defaults.description = "Default subcommand";

    Parcel defaultsParcel;
    ASSERT_TRUE(defaults.Marshalling(defaultsParcel));
    defaultsParcel.RewindRead(0);
    SubCommandInfo *defaultsResult = SubCommandInfo::Unmarshalling(defaultsParcel);
    ASSERT_NE(defaultsResult, nullptr);
    EXPECT_FALSE(defaultsResult->cancelable);
    delete defaultsResult;

    GTEST_LOG_(INFO) << "SubCommandInfo_Cancelable_RoundTripParcel_0100 end";
}

// ==================== SubCommandInfo isLongRunningHint Tests ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_IsLongRunningHint_0100
 * @tc.desc: TC (AC-2.1/VM-2) Subcommand-level isLongRunningHint declaration is parsed; absent stays false
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_IsLongRunningHint_0100 start";

    nlohmann::json longJson = R"({
        "description": "Long running subcommand",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "isLongRunningHint": true
    })"_json;

    SubCommandInfo longSubCmd;
    ASSERT_TRUE(SubCommandInfo::ParseFromJson(longJson, longSubCmd));
    EXPECT_TRUE(longSubCmd.isLongRunningHint);

    nlohmann::json defaultJson = R"({
        "description": "Default short running subcommand",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo defaultSubCmd;
    ASSERT_TRUE(SubCommandInfo::ParseFromJson(defaultJson, defaultSubCmd));
    EXPECT_FALSE(defaultSubCmd.isLongRunningHint);

    nlohmann::json explicitFalseJson = R"({
        "description": "Explicit false subcommand",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "isLongRunningHint": false
    })"_json;

    SubCommandInfo explicitFalseSubCmd;
    ASSERT_TRUE(SubCommandInfo::ParseFromJson(explicitFalseJson, explicitFalseSubCmd));
    EXPECT_FALSE(explicitFalseSubCmd.isLongRunningHint);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_IsLongRunningHint_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_IsLongRunningHint_0200
 * @tc.desc: TC (R-1) Non-boolean isLongRunningHint is rejected by ParseFromJson
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_IsLongRunningHint_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_IsLongRunningHint_0200 start";

    nlohmann::json json = R"({
        "description": "Bad type subcommand",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "isLongRunningHint": "yes"
    })"_json;

    SubCommandInfo subCmd;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(json, subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_IsLongRunningHint_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_IsLongRunningHint_0100
 * @tc.desc: TC (VM-4/INV-3) isLongRunningHint is unconditionally serialized (true and false)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_IsLongRunningHint_0100 start";

    SubCommandInfo longSubCmd;
    longSubCmd.description = "Long subcommand";
    longSubCmd.inputSchema = "{}";
    longSubCmd.outputSchema = "{}";
    longSubCmd.isLongRunningHint = true;

    nlohmann::json longJson = longSubCmd.ParseToJson();
    ASSERT_TRUE(longJson.contains("isLongRunningHint"));
    EXPECT_EQ(longJson["isLongRunningHint"], true);

    SubCommandInfo shortSubCmd;
    shortSubCmd.description = "Short subcommand";
    shortSubCmd.inputSchema = "{}";
    shortSubCmd.outputSchema = "{}";

    nlohmann::json shortJson = shortSubCmd.ParseToJson();
    ASSERT_TRUE(shortJson.contains("isLongRunningHint"));
    EXPECT_EQ(shortJson["isLongRunningHint"], false);

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_IsLongRunningHint_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Marshalling_Unmarshalling_IsLongRunningHint_0100
 * @tc.desc: TC (VM-4/INV-1/INV-3) isLongRunningHint survives a Parcel round trip, default reads false
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Marshalling_Unmarshalling_IsLongRunningHint_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_Unmarshalling_IsLongRunningHint_0100 start";

    SubCommandInfo original;
    original.description = "Parcel long running subcommand";
    original.requirePermissions = {"ohos.permission.INTERNET"};
    original.inputSchema = R"({"type": "object"})";
    original.outputSchema = R"({"type": "string"})";
    original.isLongRunningHint = true;

    Parcel parcel;
    ASSERT_TRUE(original.Marshalling(parcel));

    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);

    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->isLongRunningHint);

    delete result;

    SubCommandInfo defaultSubCmd;
    defaultSubCmd.description = "Parcel default subcommand";
    defaultSubCmd.inputSchema = "{}";
    defaultSubCmd.outputSchema = "{}";

    Parcel defaultParcel;
    ASSERT_TRUE(defaultSubCmd.Marshalling(defaultParcel));

    defaultParcel.RewindRead(0);
    SubCommandInfo *defaultResult = SubCommandInfo::Unmarshalling(defaultParcel);

    ASSERT_NE(defaultResult, nullptr);
    EXPECT_FALSE(defaultResult->isLongRunningHint);

    delete defaultResult;

    GTEST_LOG_(INFO) << "SubCommandInfo_Marshalling_Unmarshalling_IsLongRunningHint_0100 end";
}

// ==================== SubCommandInfo Visibility Tests (REQ 20260812019200 v1.1) ====================

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Visibility_0100
 * @tc.desc: TC-6.9 (AC-3.4/R-9) ParseFromJson reads an explicit subcommand-level declaration,
 *           both public and private; the value is the subcommand's own and never inherits the
 *           tool-level flag
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Visibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0100 start";

    nlohmann::json declaredPublic = R"({
        "description": "Subcommand declaring public visibility",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "visibility": "public"
    })"_json;

    SubCommandInfo openSubCmd;
    bool result = SubCommandInfo::ParseFromJson(declaredPublic, openSubCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(openSubCmd.visibility, "public");

    nlohmann::json declaredPrivate = R"({
        "description": "Subcommand declaring private visibility",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"},
        "visibility": "private"
    })"_json;

    SubCommandInfo closedSubCmd;
    result = SubCommandInfo::ParseFromJson(declaredPrivate, closedSubCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(closedSubCmd.visibility, "private");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0100 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Visibility_0200
 * @tc.desc: TC-6.10 (AC-3.4/R-9) ParseFromJson without visibility keeps the private default;
 *           the missing key is not an error for a legacy config value
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Visibility_0200, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0200 start";

    // Legacy value form: a config.json written before the field existed carries no key.
    nlohmann::json legacyJson = R"({
        "description": "Legacy subcommand without visibility",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;
    EXPECT_EQ(subCmd.visibility, "private");
    bool result = SubCommandInfo::ParseFromJson(legacyJson, subCmd);

    EXPECT_TRUE(result);
    EXPECT_EQ(subCmd.visibility, "private");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0200 end";
}

/**
 * @tc.name: SubCommandInfo_ParseFromJson_Visibility_0300
 * @tc.desc: TC-6.11 (AC-3.5) a non-string type, an unknown string, or a case-different value
 *           fails the parse (strict value-domain contract, aligned with isLongRunningHint)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseFromJson_Visibility_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0300 start";

    auto baseJson = R"({
        "description": "Subcommand with a bad visibility declaration",
        "requirePermissions": [],
        "inputSchema": {"type": "object"},
        "outputSchema": {"type": "string"}
    })"_json;

    SubCommandInfo subCmd;

    auto numberJson = baseJson;
    numberJson["visibility"] = 1;
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(numberJson, subCmd));

    auto unknownJson = baseJson;
    unknownJson["visibility"] = "Public"; // case-sensitive: only the exact string opens
    EXPECT_FALSE(SubCommandInfo::ParseFromJson(unknownJson, subCmd));

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseFromJson_Visibility_0300 end";
}

/**
 * @tc.name: SubCommandInfo_ParseToJson_Visibility_0100
 * @tc.desc: TC-6.12 (AC-3.4) ParseToJson emits the visibility key unconditionally, with the
 *           declared value or the private default, so a stored value stays self-describing
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_ParseToJson_Visibility_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_Visibility_0100 start";

    SubCommandInfo declared;
    declared.description = "Declared subcommand";
    declared.visibility = "public";

    nlohmann::json declaredJson = declared.ParseToJson();

    EXPECT_TRUE(declaredJson.contains("visibility"));
    EXPECT_TRUE(declaredJson["visibility"].is_string());
    EXPECT_EQ(declaredJson["visibility"], "public");

    // Default-constructed value: the key is still present with the private default.
    SubCommandInfo defaults;
    EXPECT_EQ(defaults.visibility, "private");

    nlohmann::json defaultsJson = defaults.ParseToJson();

    EXPECT_TRUE(defaultsJson.contains("visibility"));
    EXPECT_TRUE(defaultsJson["visibility"].is_string());
    EXPECT_EQ(defaultsJson["visibility"], "private");

    GTEST_LOG_(INFO) << "SubCommandInfo_ParseToJson_Visibility_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Visibility_RoundTripParcel_0100
 * @tc.desc: TC-6.13 (OH-ARCH-IPC-SAF/R-9) Marshalling/Unmarshalling round trip preserves the
 *           declared value and the private default (the field rides at the tail of the stream
 *           after cancelable)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Visibility_RoundTripParcel_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Visibility_RoundTripParcel_0100 start";

    // Group 1: declared value survives the parcel round trip.
    SubCommandInfo declared;
    declared.description = "Declared subcommand";
    declared.visibility = "public";

    Parcel parcel;
    ASSERT_TRUE(declared.Marshalling(parcel));
    parcel.RewindRead(0);
    SubCommandInfo *result = SubCommandInfo::Unmarshalling(parcel);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->visibility, "public");
    delete result;

    // Group 2: default value stays private through the parcel round trip.
    SubCommandInfo defaults;
    defaults.description = "Default subcommand";

    Parcel defaultsParcel;
    ASSERT_TRUE(defaults.Marshalling(defaultsParcel));
    defaultsParcel.RewindRead(0);
    SubCommandInfo *defaultsResult = SubCommandInfo::Unmarshalling(defaultsParcel);
    ASSERT_NE(defaultsResult, nullptr);
    EXPECT_EQ(defaultsResult->visibility, "private");
    delete defaultsResult;

    GTEST_LOG_(INFO) << "SubCommandInfo_Visibility_RoundTripParcel_0100 end";
}

/**
 * @tc.name: SubCommandInfo_Visibility_UnmarshallingInvalid_0100
 * @tc.desc: TC-6.14 (VM-11/AC-3.5/R-9) Unmarshalling rejects an out-of-domain visibility string
 *           carried in the parcel tail (the value-domain invariant holds at every ingestion
 *           boundary, mirroring the strict ParseFromJson contract)
 * @tc.type: FUNC
 */
HWTEST_F(SubCommandInfoTest, SubCommandInfo_Visibility_UnmarshallingInvalid_0100, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "SubCommandInfo_Visibility_UnmarshallingInvalid_0100 start";

    // A crafted or buggy peer can write any string into the tail field: Marshalling
    // carries it as-is, so the read side must enforce the domain.
    SubCommandInfo crafted;
    crafted.description = "Subcommand with a bad parcel visibility";
    crafted.inputSchema = "{}";
    crafted.outputSchema = "{}";
    crafted.visibility = "garbage";

    Parcel parcel;
    ASSERT_TRUE(crafted.Marshalling(parcel));
    parcel.RewindRead(0);
    EXPECT_EQ(SubCommandInfo::Unmarshalling(parcel), nullptr);

    GTEST_LOG_(INFO) << "SubCommandInfo_Visibility_UnmarshallingInvalid_0100 end";
}

} // namespace CliTool
} // namespace OHOS
