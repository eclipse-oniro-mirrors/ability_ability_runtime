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

#include "sub_command_info.h"

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace CliTool {

bool SubCommandInfo::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteString(description)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write description");
        return false;
    }
    if (!parcel.WriteStringVector(requirePermissions)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write requirePermissions");
        return false;
    }
    if (!parcel.WriteString(inputSchema)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write inputSchema");
        return false;
    }
    if (!parcel.WriteString(outputSchema)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write outputSchema");
        return false;
    }
    if (!parcel.WriteStringVector(eventTypes)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write eventTypes");
        return false;
    }
    if (!parcel.WriteString(eventSchemas)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write eventSchemas");
        return false;
    }
    // New field appended at the tail of the parcel stream for IPC compatibility
    // (OH-ARCH-IPC-SAF): existing field order stays untouched.
    if (!parcel.WriteBool(isLongRunningHint)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write isLongRunningHint");
        return false;
    }
    if (!parcel.WriteBool(cancelable)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write cancelable");
        return false;
    }
    // Tail-appended field (after cancelable) for IPC compatibility (OH-ARCH-IPC-SAF).
    if (!parcel.WriteString(visibility)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to write visibility");
        return false;
    }
    return true;
}

namespace {
// Reads the fields appended at the tail of the SubCommandInfo parcel stream
// (isLongRunningHint, cancelable, visibility, in Marshalling order) and validates the
// visibility value domain: the invariant is enforced at every ingestion boundary, so
// a crafted or buggy peer value is rejected here just like ParseFromJson rejects
// invalid JSON declarations. Extracted from Unmarshalling to keep that function
// within the code style function-length limit; behavior and logs are unchanged.
bool ReadTailFields(Parcel &parcel, SubCommandInfo *subCmd)
{
    // Symmetric with Marshalling: the new field is read at the tail of the stream.
    if (!parcel.ReadBool(subCmd->isLongRunningHint)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read isLongRunningHint");
        return false;
    }
    if (!parcel.ReadBool(subCmd->cancelable)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read cancelable");
        return false;
    }
    // Symmetric with Marshalling: the tail field is read after cancelable.
    if (!parcel.ReadString(subCmd->visibility)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read visibility");
        return false;
    }
    if (subCmd->visibility != TOOL_VISIBILITY_PUBLIC && subCmd->visibility != TOOL_VISIBILITY_PRIVATE) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Unmarshalling failed: unknown visibility of subcommand");
        return false;
    }
    return true;
}
} // namespace

SubCommandInfo *SubCommandInfo::Unmarshalling(Parcel &parcel)
{
    auto *subCmd = new (std::nothrow) SubCommandInfo();
    if (subCmd == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to allocate SubCommandInfo");
        return nullptr;
    }

    if (!parcel.ReadString(subCmd->description)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read description");
        delete subCmd;
        return nullptr;
    }
    if (!parcel.ReadStringVector(&subCmd->requirePermissions)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read requirePermissions");
        delete subCmd;
        return nullptr;
    }
    if (!parcel.ReadString(subCmd->inputSchema)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read inputSchema");
        delete subCmd;
        return nullptr;
    }
    if (!parcel.ReadString(subCmd->outputSchema)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read outputSchema");
        delete subCmd;
        return nullptr;
    }
    if (!parcel.ReadStringVector(&subCmd->eventTypes)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read eventTypes");
        delete subCmd;
        return nullptr;
    }
    if (!parcel.ReadString(subCmd->eventSchemas)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to read eventSchemas");
        delete subCmd;
        return nullptr;
    }
    // The tail fields (and the visibility value-domain guard) live in ReadTailFields.
    if (!ReadTailFields(parcel, subCmd)) {
        delete subCmd;
        return nullptr;
    }

    return subCmd;
}

bool SubCommandInfo::ParseFromJson(const nlohmann::json &json, SubCommandInfo &subCmd)
{
    // description is required and must be non-empty
    if (!json.contains("description") || !json["description"].is_string()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: description is missing or not a string");
        return false;
    }
    std::string description = json["description"];
    if (description.empty()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: description is empty");
        return false;
    }
    subCmd.description = description;

    // requirePermissions is required and must be array
    if (!json.contains("requirePermissions") || !json["requirePermissions"].is_array()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: requirePermissions is missing or not an array");
        return false;
    }
    for (const auto &perm : json["requirePermissions"]) {
        if (!perm.is_string()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: requirePermissions contains non-string item");
            return false;
        }
        std::string permStr = perm;
        if (!permStr.empty()) {
            subCmd.requirePermissions.push_back(std::move(permStr));
        }
    }

    // inputSchema is required and must be JSON object
    if (!json.contains("inputSchema") || !json["inputSchema"].is_object()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: inputSchema is missing or not a JSON object");
        return false;
    }
    subCmd.inputSchema = json["inputSchema"].dump();

    // outputSchema is required and must be JSON object
    if (!json.contains("outputSchema") || !json["outputSchema"].is_object()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: outputSchema is missing or not a JSON object");
        return false;
    }
    subCmd.outputSchema = json["outputSchema"].dump();

    // eventTypes is optional, but if present must be array of strings
    if (json.contains("eventTypes")) {
        if (!json["eventTypes"].is_array()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: eventTypes is not an array");
            return false;
        }
        for (const auto &evt : json["eventTypes"]) {
            if (!evt.is_string()) {
                TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: eventTypes contains non-string item");
                return false;
            }
            std::string evtStr = evt;
            if (!evtStr.empty()) {
                subCmd.eventTypes.push_back(std::move(evtStr));
            }
        }
    }

    // eventSchemas is optional, but if present must be JSON object
    if (json.contains("eventSchemas")) {
        if (!json["eventSchemas"].is_object()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: eventSchemas is not a JSON object");
            return false;
        }
        subCmd.eventSchemas = json["eventSchemas"].dump();
    }

    // cancelable is optional and defaults to false; the declaration is this subcommand's
    // own and never inherits the tool-level flag (independent semantics, no backfill).
    if (json.contains("cancelable")) {
        if (!json["cancelable"].is_boolean()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: cancelable is not a boolean");
            return false;
        }
        subCmd.cancelable = json["cancelable"];
    }

    // isLongRunningHint is optional; when absent it stays false (short-running by default).
    // Independent of the tool-level declaration: no inheritance is applied.
    if (json.contains("isLongRunningHint")) {
        if (!json["isLongRunningHint"].is_boolean()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: isLongRunningHint is not a boolean");
            return false;
        }
        subCmd.isLongRunningHint = json["isLongRunningHint"];
    }

    // visibility is optional; when absent it stays "private" (no inheritance of the
    // tool-level value). A declared value must be exactly "public" or "private"; anything
    // else fails the parse (strict contract, aligned with the isLongRunningHint guard above).
    if (json.contains("visibility")) {
        const nlohmann::json &visibilityJson = json["visibility"];
        if (!visibilityJson.is_string()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: visibility of subcommand is not a string");
            return false;
        }
        const std::string visibility = visibilityJson.get<std::string>();
        if (visibility != TOOL_VISIBILITY_PUBLIC && visibility != TOOL_VISIBILITY_PRIVATE) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "ParseFromJson failed: unknown visibility of subcommand");
            return false;
        }
        subCmd.visibility = visibility;
    }

    return true;
}

nlohmann::json SubCommandInfo::ParseToJson() const
{
    nlohmann::json json;

    json["description"] = description;
    json["requirePermissions"] = requirePermissions;
    if (!inputSchema.empty()) {
        nlohmann::json inputSchemaJson = nlohmann::json::parse(inputSchema, nullptr, false);
        if (!inputSchemaJson.is_discarded()) {
            json["inputSchema"] = inputSchemaJson;
        } else {
            json["inputSchema"] = inputSchema;
        }
    }
    if (!outputSchema.empty()) {
        nlohmann::json outputSchemaJson = nlohmann::json::parse(outputSchema, nullptr, false);
        if (!outputSchemaJson.is_discarded()) {
            json["outputSchema"] = outputSchemaJson;
        } else {
            json["outputSchema"] = outputSchema;
        }
    }
    json["eventTypes"] = eventTypes;
    if (!eventSchemas.empty()) {
        nlohmann::json eventSchemasJson = nlohmann::json::parse(eventSchemas, nullptr, false);
        if (!eventSchemasJson.is_discarded()) {
            json["eventSchemas"] = eventSchemasJson;
        } else {
            json["eventSchemas"] = eventSchemas;
        }
    }
    // The key is written unconditionally so a KVStore value stays self-describing: legacy
    // data without this key parses back with the false default, no migration needed.
    json["cancelable"] = cancelable;
    json["isLongRunningHint"] = isLongRunningHint;
    // The key is written unconditionally so a KVStore value stays self-describing: legacy
    // data without this key parses back with the "private" default, no migration needed.
    json["visibility"] = visibility;

    return json;
}

bool SubCommandInfo::Validate(const SubCommandInfo &subCmd)
{
    // description is required and must be non-empty
    if (subCmd.description.empty()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: description is empty");
        return false;
    }

    // inputSchema is required and must be valid JSON object
    if (subCmd.inputSchema.empty()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: inputSchema is empty");
        return false;
    }
    nlohmann::json inputSchemaJson = nlohmann::json::parse(subCmd.inputSchema, nullptr, false);
    if (inputSchemaJson.is_discarded() || !inputSchemaJson.is_object()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: inputSchema is not a valid JSON object");
        return false;
    }

    // outputSchema is required and must be valid JSON object
    if (subCmd.outputSchema.empty()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: outputSchema is empty");
        return false;
    }
    nlohmann::json outputSchemaJson = nlohmann::json::parse(subCmd.outputSchema, nullptr, false);
    if (outputSchemaJson.is_discarded() || !outputSchemaJson.is_object()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: outputSchema is not a valid JSON object");
        return false;
    }

    // eventSchemas: if not empty, must be valid JSON object
    if (!subCmd.eventSchemas.empty()) {
        nlohmann::json eventSchemasJson = nlohmann::json::parse(subCmd.eventSchemas, nullptr, false);
        if (eventSchemasJson.is_discarded() || !eventSchemasJson.is_object()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Validate failed: eventSchemas is not a valid JSON object");
            return false;
        }
    }

    return true;
}

} // namespace CliTool
} // namespace OHOS
