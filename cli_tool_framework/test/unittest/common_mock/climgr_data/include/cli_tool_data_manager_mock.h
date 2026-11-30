/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef OHOS_ABILITY_RUNTIME_CLI_TOOL_DATA_MANAGER_COMMON_MOCK_H
#define OHOS_ABILITY_RUNTIME_CLI_TOOL_DATA_MANAGER_COMMON_MOCK_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "tool_info.h"

#include "function_info.h"

namespace OHOS {
namespace CliTool {
class CliToolDataManagerMock {
public:
    static int32_t getToolByNameResult;
    // Last name GetToolByName was queried with: lets tests assert the exact lookup key
    // (e.g. trailing-whitespace trimming) instead of only the return value.
    static std::string lastQueriedName;
    static bool toolHasSubCommand;
    static bool toolIsLockScreenExecEnabled;
    // Cooperative-cancel fixtures (REQ 20261029538734): GetToolByName exposes these as the
    // independent tool-level and sub-command-level declarations; default false keeps the
    // historical behavior (undeclared means false, no inheritance).
    static bool toolCancelable;
    static bool subCommandCancelable;
    static bool toolIsLongRunningHint;
    static std::string subCommandName;
    static std::vector<std::string> toolPermissions;
    static std::vector<std::string> subCommandPermissions;
    static bool subCommandIsLongRunningHint;
    // Subcommand-visibility fixtures (REQ 20260812019200 v1.1): subCommandVisibility controls
    // the single mock subcommand (default "private" keeps the historical behavior);
    // extraSubCommandVisibilities appends additional subcommands (name -> visibility) for
    // mixed-visibility scenarios and defaults to empty.
    static std::string subCommandVisibility;
    static std::map<std::string, std::string> extraSubCommandVisibilities;
    // Query-path fixtures (REQ 20260812019200): defaults keep the historical behavior
    // (GetAllTools -> empty + ERR_OK; GetToolByName fills visibility="private").
    static int32_t getAllToolsResult;
    static std::vector<ToolInfo> allTools;
    static std::string toolVisibility;
    // Contradictory-state fixture (REQ 20260812019200 v1.1, TC-7.8): when true, GetToolByName
    // fills the subcommands map even though toolHasSubCommand is false, i.e. it produces the
    // (hasSubCommand=false, non-empty map) state that only a buggy data source can emit. Used
    // to verify that the post-filter recompute only narrows the declared flag and never
    // flips it to true. Default false keeps the historical well-formed behavior.
    static bool subCommandIgnoreFlag;

    static void Reset();
};

class CliFunctionDataManagerMock {
public:
    static int32_t registerFunctionResult;
    static int32_t unregisterFunctionResult;
    static int32_t getFunctionResult;
    static int32_t getAllFunctionsResult;
    static int32_t unregisterByNamespaceResult;
    static int32_t resetNamespaceFunctionsResult;
    static int32_t resetNamespaceFunctionsSuccessCount;
    static std::vector<FunctionInfo> mockFunctions;
    static FunctionInfo mockFunctionInfo;

    static void Reset();
};
} // namespace CliTool
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_CLI_TOOL_DATA_MANAGER_COMMON_MOCK_H
