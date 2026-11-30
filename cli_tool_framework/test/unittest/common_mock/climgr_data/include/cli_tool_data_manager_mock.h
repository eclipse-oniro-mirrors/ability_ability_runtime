/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 */

#ifndef OHOS_ABILITY_RUNTIME_CLI_TOOL_DATA_MANAGER_COMMON_MOCK_H
#define OHOS_ABILITY_RUNTIME_CLI_TOOL_DATA_MANAGER_COMMON_MOCK_H

#include <cstdint>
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
    // Query-path fixtures (REQ 20260812019200): defaults keep the historical behavior
    // (GetAllTools -> empty + ERR_OK; GetToolByName fills visibility="private").
    static int32_t getAllToolsResult;
    static std::vector<ToolInfo> allTools;
    static std::string toolVisibility;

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
