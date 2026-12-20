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

#include "js_cli_manager.h"

#include <cstdint>
#include <iomanip>
#include <mutex>
#include <set>
#include <sstream>
#include <string>

#include "cli_error_code.h"
#include "cli_manager_error_utils.h"
#include "cli_session_info.h"
#include "cli_tool_mgr_client.h"
#include "exec_cmd_param.h"
#include "exec_result.h"
#include "hilog_tag_wrapper.h"
#include "js_cli_event_handler_manager.h"
#include "js_cli_hook.h"
#include "js_cli_manager_utils.h"
#include "js_cli_session_event_callback.h"
#include "js_error_utils.h"
#include "napi_common_util.h"
#include "napi_common_want.h"

using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace CliTool {
namespace {
constexpr int32_t INDEX_ZERO = 0;
constexpr int32_t INDEX_ONE = 1;
constexpr int32_t INDEX_TWO = 2;
constexpr int32_t INDEX_THREE = 3;
constexpr int32_t INDEX_FOUR = 4;
// CancellationSignal enum values, aligned with Linux signal numbers and the
// @ohos.app.cli.cliManager.d.ts CancellationSignal contract.
constexpr int32_t CANCEL_SIGNAL_SIGINT = 2;
constexpr int32_t CANCEL_SIGNAL_SIGTERM = 15;
constexpr int32_t SKILL_ARG_ORDINAL_WIDTH = 3;
constexpr size_t DOUBLE_DASH_PREFIX_LEN = 2;
constexpr const char *SKILL_TOOL_NAME = "ohos-arkTSScript";

bool IsReservedSkillKey(const std::string &key)
{
    static const std::set<std::string> RESERVED = {
        "bundleName", "moduleName", "skillName", "scriptPath", "functionName", "userId"
    };
    return RESERVED.count(key) > 0;
}

std::string NormalizeSkillKey(const std::string &key)
{
    if (key.rfind("--", 0) == 0) {
        return key.substr(DOUBLE_DASH_PREFIX_LEN);
    }
    if (!key.empty() && key[0] == '-') {
        return key.substr(1);
    }
    return key;
}

std::string FormatSkillArgKey(int32_t ordinal)
{
    std::ostringstream oss;
    oss << "arg_" << std::setw(SKILL_ARG_ORDINAL_WIDTH) << std::setfill('0') << ordinal;
    return oss.str();
}

// 展开嵌套 args 对象：按插入序把非保留 key 重命名为 arg_001/arg_002/...
void FlattenNestedArgs(napi_env env, napi_value argsObj, napi_value ordered, int32_t &ordinal)
{
    napi_value argsNameList = nullptr;
    uint32_t argsCount = 0;
    if (napi_get_property_names(env, argsObj, &argsNameList) != napi_ok ||
        napi_get_array_length(env, argsNameList, &argsCount) != napi_ok) {
        return;
    }
    for (uint32_t j = 0; j < argsCount; j++) {
        napi_value argName = nullptr;
        if (napi_get_element(env, argsNameList, j, &argName) != napi_ok) {
            continue;
        }
        std::string argRawKey = AppExecFwk::UnwrapStringFromJS(env, argName);
        std::string argKey = NormalizeSkillKey(argRawKey);
        if (argKey.empty() || IsReservedSkillKey(argKey)) {
            continue;
        }
        napi_value argValue = nullptr;
        napi_get_named_property(env, argsObj, argRawKey.c_str(), &argValue);
        std::string orderedKey = FormatSkillArgKey(ordinal++);
        napi_set_named_property(env, ordered, orderedKey.c_str(), argValue);
    }
}

// 保序重排 skill args 对象：控制 key 保留原名，嵌套 args 对象按插入序
// 展开重命名为 arg_001/arg_002/...，避免 UnwrapWantParams 递归转 std::map 丢序。
napi_value ReorderSkillArgs(napi_env env, napi_value obj)
{
    napi_value ordered = nullptr;
    napi_create_object(env, &ordered);

    napi_value nameList = nullptr;
    uint32_t count = 0;
    if (napi_get_property_names(env, obj, &nameList) != napi_ok ||
        napi_get_array_length(env, nameList, &count) != napi_ok) {
        return ordered;
    }

    int32_t ordinal = 1;
    for (uint32_t i = 0; i < count; i++) {
        napi_value name = nullptr;
        if (napi_get_element(env, nameList, i, &name) != napi_ok) {
            continue;
        }
        std::string rawKey = AppExecFwk::UnwrapStringFromJS(env, name);
        std::string key = NormalizeSkillKey(rawKey);
        if (key.empty()) {
            continue;
        }
        napi_value value = nullptr;
        napi_get_named_property(env, obj, rawKey.c_str(), &value);
        if (key == "args") {
            napi_valuetype argsType = napi_undefined;
            napi_typeof(env, value, &argsType);
            if (argsType == napi_object) {
                FlattenNestedArgs(env, value, ordered, ordinal);
                continue;
            }
        }
        napi_set_named_property(env, ordered, key.c_str(), value);
    }
    return ordered;
}

int32_t DispatchCliTool(const ExecToolParam &param, napi_env env,
    std::shared_ptr<NapiAsyncTask> asyncTask)
{
    CliToolMGRClient::ExecToolReplyCallback replyCallback =
        [env, asyncTask](int32_t resultCode, const CliSessionInfo &session) {
            JsCliEventHandlerManager::GetInstance().PostTask(
                [env, asyncTask, resultCode, session]() {
                    HandleScope handleScope(env);
                    if (resultCode != ERR_OK) {
                        asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, resultCode));
                        return;
                    }
                    napi_value jsSession = CreateJsCliSessionInfo(env, session);
                    if (jsSession == nullptr) {
                        asyncTask->Reject(env, CreateJsUndefined(env));
                        return;
                    }
                    asyncTask->ResolveWithNoError(env, jsSession);
                });
        };
    return CliToolMGRClient::GetInstance().ExecTool(param, replyCallback);
}

int32_t DispatchCliCmd(const ExecCmdParam &param, napi_env env,
    std::shared_ptr<NapiAsyncTask> asyncTask,
    std::shared_ptr<JsCliSessionEventCallbackImpl> callback)
{
    CliToolMGRClient::ExecToolReplyCallback replyCallback =
        [env, asyncTask](int32_t resultCode, const CliSessionInfo &session) {
            JsCliEventHandlerManager::GetInstance().PostTask(
                [env, asyncTask, resultCode, session]() {
                    HandleScope handleScope(env);
                    if (resultCode != ERR_OK) {
                        asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, resultCode));
                        return;
                    }
                    napi_value jsSession = CreateJsCliSessionInfo(env, session);
                    if (jsSession == nullptr) {
                        asyncTask->Reject(env, CreateJsUndefined(env));
                        return;
                    }
                    asyncTask->ResolveWithNoError(env, jsSession);
                });
        };
    return CliToolMGRClient::GetInstance().ExecCmd(param, replyCallback, callback);
}
} // namespace

void JSCliManager::Finalizer(napi_env env, void *data, void *hint)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::Finalizer is called");
    std::unique_ptr<JSCliManager>(static_cast<JSCliManager*>(data));
}

napi_value JSCliManager::ExecTool(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnExecTool);
}

napi_value JSCliManager::ExecCmd(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnExecCmd);
}

napi_value JSCliManager::SubscribeSession(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnSubscribeSession);
}

napi_value JSCliManager::ClearSession(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnClearSession);
}

napi_value JSCliManager::CancelSession(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnCancelSession);
}

napi_value JSCliManager::QuerySession(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnQuerySession);
}

napi_value JSCliManager::SendMessage(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnSendMessage);
}

napi_value JSCliManager::GetToolInfoByName(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnGetToolInfoByName);
}

napi_value JSCliManager::QueryToolSummaries(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnQueryToolSummaries);
}

napi_value JSCliManager::QueryTools(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnQueryTools);
}

napi_value JSCliManager::OnExecTool(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnExecTool called");
    HandleEscape handleEscape(env);
    if (argc < INDEX_FOUR) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    ExecToolParam param;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], param.toolName) || param.toolName.empty()) {
        ThrowInvalidParamError(env, "Tool toolName is required");
        return CreateJsUndefined(env);
    }

    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ONE], param.subcommand)) {
        ThrowInvalidParamError(env, "Tool subcommand is required");
        return CreateJsUndefined(env);
    }

    napi_value skillArgsValue = argv[INDEX_TWO];
    if (param.toolName == SKILL_TOOL_NAME) {
        skillArgsValue = ReorderSkillArgs(env, argv[INDEX_TWO]);
    }
    if (!AppExecFwk::UnwrapWantParams(env, skillArgsValue, param.args)) {
        ThrowInvalidParamError(env, "Tool args is required");
        return CreateJsUndefined(env);
    }

    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_THREE], param.challenge) || param.challenge.empty()) {
        ThrowInvalidParamError(env, "Tool challenge is required");
        return CreateJsUndefined(env);
    }

    if (argc > INDEX_FOUR && argv[INDEX_FOUR] != nullptr) {
        std::string optionsMsg;
        if (!UnwrapExecOptions(env, argv[INDEX_FOUR], param.options, optionsMsg)) {
            ThrowInvalidParamError(env, optionsMsg.empty() ? "Tool options is required" : optionsMsg.c_str());
            return CreateJsUndefined(env);
        }
    }

    napi_value result = nullptr;
    auto uasyncTask = CreateAsyncTaskWithLastParam(env, nullptr, nullptr, nullptr, &result);
    std::shared_ptr<NapiAsyncTask> asyncTask = std::move(uasyncTask);

    int32_t errCode = DispatchCliTool(param, env, asyncTask);
    if (errCode != ERR_OK) {
        asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, errCode));
    }
    return handleEscape.Escape(result);
}

napi_value JSCliManager::OnExecCmd(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnExecCmd called");
    HandleEscape handleEscape(env);
    if (argc < INDEX_ONE) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    ExecCmdParam param;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], param.cmd) || param.cmd.empty()) {
        ThrowInvalidParamError(env, "cmd is required");
        return CreateJsUndefined(env);
    }

    // Parse optional execCmdOptions (argv[1])
    std::shared_ptr<JsCliSessionEventCallbackImpl> callback = nullptr;
    if (argc > INDEX_ONE && argv[INDEX_ONE] != nullptr) {
        napi_valuetype valueType = napi_undefined;
        napi_status status = napi_typeof(env, argv[INDEX_ONE], &valueType);
        if (status == napi_ok && valueType == napi_object) {
            // Parse the rest of the options into param
            std::string cmdOptionsMsg;
            if (!UnwrapExecCmdParam(env, argv[INDEX_ONE], param, callback, cmdOptionsMsg)) {
                ThrowInvalidParamError(env, cmdOptionsMsg.empty() ? "Invalid ExecCmdOptions" : cmdOptionsMsg.c_str());
                return CreateJsUndefined(env);
            }
        }
    }

    napi_value result = nullptr;
    auto uasyncTask = CreateAsyncTaskWithLastParam(env, nullptr, nullptr, nullptr, &result);
    std::shared_ptr<NapiAsyncTask> asyncTask = std::move(uasyncTask);

    int32_t errCode = DispatchCliCmd(param, env, asyncTask, callback);
    if (errCode != ERR_OK) {
        asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, errCode));
    }
    return handleEscape.Escape(result);
}

napi_value JSCliManager::OnSubscribeSession(napi_env env, size_t argc, napi_value *argv)
{
    HandleEscape handleEscape(env);
    if (argc < INDEX_TWO) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    std::string sessionId;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], sessionId) || sessionId.empty()) {
        ThrowInvalidParamError(env, "sessionId is required");
        return CreateJsUndefined(env);
    }
    if (!IsValidToolEventCallback(env, argv[INDEX_ONE])) {
        ThrowInvalidParamError(env, "tool event callback is required");
        return CreateJsUndefined(env);
    }

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    auto callback = std::make_shared<JsCliSessionEventCallbackImpl>(env, argv[INDEX_ONE]);
    if (callback == nullptr || !callback->IsValid()) {
        ThrowInvalidParamError(env, "callback must be a function");
        return CreateJsUndefined(env);
    }
    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, callback, sessionId]() {
        std::string subscriptionId;
        *innerErrCode = CliToolMGRClient::GetInstance().SubscribeSession(sessionId, callback, subscriptionId);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env,
        NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }
        task.ResolveWithNoError(env, CreateJsUndefined(env));
    };

    napi_value result = nullptr;
    NapiAsyncTask::Schedule("JSCliManager::OnSubscribeSession", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

napi_value JSCliManager::OnClearSession(napi_env env, size_t argc, napi_value *argv)
{
    HandleEscape handleEscape(env);
    if (argc < INDEX_ONE) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    std::string sessionId;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], sessionId) || sessionId.empty()) {
        ThrowInvalidParamError(env, "sessionId is required");
        return CreateJsUndefined(env);
    }

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, sessionId]() {
        *innerErrCode = CliToolMGRClient::GetInstance().ClearSession(sessionId);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
        int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }
        task.ResolveWithNoError(env, CreateJsUndefined(env));
    };

    napi_value result = nullptr;
    NapiAsyncTask::Schedule("JSCliManager::OnClearSession", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

napi_value JSCliManager::OnCancelSession(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnCancelSession called");
    HandleEscape handleEscape(env);
    if (argc < INDEX_ONE) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    std::string sessionId;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], sessionId) || sessionId.empty()) {
        ThrowInvalidParamError(env, "sessionId is required");
        return CreateJsUndefined(env);
    }

    // Optional signal: only members of CancellationSignal (SIGINT/SIGTERM) are accepted;
    // absent, undefined, or null falls back to SIGINT. Non-numbers and values outside
    // the whitelist are rejected with a parameter error before any client call, so no
    // signal is ever sent.
    int32_t signal = CANCEL_SIGNAL_SIGINT;
    if (argc > INDEX_ONE && argv[INDEX_ONE] != nullptr) {
        napi_valuetype valueType = napi_undefined;
        if (napi_typeof(env, argv[INDEX_ONE], &valueType) == napi_ok &&
            valueType != napi_undefined && valueType != napi_null) {
            // Standard int32 unwrap (same conversion semantics as every other NAPI
            // interface in this framework); the {SIGINT, SIGTERM} whitelist below is
            // the fast-fail guard, the service-side whitelist remains authoritative.
            int32_t parsed = 0;
            if (!AppExecFwk::UnwrapInt32FromJS2(env, argv[INDEX_ONE], parsed) ||
                (parsed != CANCEL_SIGNAL_SIGINT && parsed != CANCEL_SIGNAL_SIGTERM)) {
                ThrowInvalidParamError(env, "signal must be a member of CancellationSignal");
                return CreateJsUndefined(env);
            }
            signal = parsed;
        }
    }

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, sessionId, signal]() {
        *innerErrCode = CliToolMGRClient::GetInstance().CancelSession(sessionId, signal);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
        int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }
        task.ResolveWithNoError(env, CreateJsUndefined(env));
    };

    napi_value result = nullptr;
    NapiAsyncTask::Schedule("JSCliManager::OnCancelSession", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

napi_value JSCliManager::OnSendMessage(napi_env env, size_t argc, napi_value *argv)
{
    HandleEscape handleEscape(env);
    if (argc < INDEX_TWO) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::string sessionId;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], sessionId) || sessionId.empty()) {
        ThrowInvalidParamError(env, "sessionId is required");
        return CreateJsUndefined(env);
    }

    std::string inputText;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ONE], inputText)) {
        ThrowInvalidParamError(env, "inputText is required");
        return CreateJsUndefined(env);
    }

    napi_value asyncResult = nullptr;
    napi_value lastParam = nullptr;
    std::unique_ptr<NapiAsyncTask> uasyncTask =
        CreateAsyncTaskWithLastParam(env, lastParam, nullptr, nullptr, &asyncResult);
    std::shared_ptr<NapiAsyncTask> asyncTask = std::move(uasyncTask);

    CliToolMGRClient::EventReplyCallback replyCallback = [env, asyncTask](int32_t resultCode) {
        JsCliEventHandlerManager::GetInstance().PostTask([env, asyncTask, resultCode]() {
            HandleScope handleScope(env);
            if (resultCode != ERR_OK) {
                asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, resultCode));
                return;
            }
            asyncTask->ResolveWithNoError(env, CreateJsUndefined(env));
        });
    };
    int32_t errCode = CliToolMGRClient::GetInstance().SendMessage(sessionId, inputText, replyCallback);
    if (errCode != ERR_OK) {
        asyncTask->Reject(env, CreateCliJsErrorByNativeErr(env, errCode));
    }
    return handleEscape.Escape(asyncResult);
}

napi_value JSCliManager::OnQuerySession(napi_env env, size_t argc, napi_value *argv)
{
    HandleEscape handleEscape(env);
    if (argc < INDEX_ONE) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }

    std::string sessionId;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], sessionId) || sessionId.empty()) {
        ThrowInvalidParamError(env, "sessionId is required");
        return CreateJsUndefined(env);
    }

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    auto session = std::make_shared<CliSessionInfo>();
    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, sessionId, session]() {
        *innerErrCode = CliToolMGRClient::GetInstance().QuerySession(sessionId, *session);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode, session](
        napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }
        napi_value jsSession = CreateJsCliSessionInfo(env, *session);
        if (jsSession == nullptr) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Fail to create js CliSessionInfo");
            task.Reject(env, CreateJsUndefined(env));
            return;
        }
        task.ResolveWithNoError(env, jsSession);
    };
    napi_value asyncResult = nullptr;
    NapiAsyncTask::Schedule("JSCliManager::OnQuerySession", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &asyncResult));
    return handleEscape.Escape(asyncResult);
}

napi_value JSCliManager::OnGetToolInfoByName(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnGetToolInfoByName called");
    HandleEscape handleEscape(env);
    if (argc < INDEX_ONE) {
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::string toolName;
    if (!AppExecFwk::UnwrapStringFromJS2(env, argv[INDEX_ZERO], toolName) || toolName.empty()) {
        ThrowInvalidParamError(env, "Tool name is required");
        return CreateJsUndefined(env);
    }

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    auto tool = std::make_shared<ToolInfo>();

    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, toolName, tool]() {
        *innerErrCode = CliToolMGRClient::GetInstance().GetToolInfoByName(toolName, *tool);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode, tool](
        napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "GetToolInfoByName error: %{public}d", *innerErrCode);
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }

        napi_value jsTool = CreateJsToolInfo(env, *tool);
        if (jsTool == nullptr) {
            task.Reject(env, CreateJsUndefined(env));
            return;
        }

        task.ResolveWithNoError(env, jsTool);
    };

    napi_value asyncResult = nullptr;
    NapiAsyncTask::Schedule("JsCliManager::OnGetToolInfoByName", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &asyncResult));
    return handleEscape.Escape(asyncResult);
}

napi_value JSCliManager::OnQueryToolSummaries(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnQueryToolSummaries called");
    HandleEscape handleEscape(env);

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    auto summaries = std::make_shared<std::vector<ToolSummary>>();

    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, summaries]() {
        *innerErrCode = CliToolMGRClient::GetInstance().GetAllToolSummaries(*summaries);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode, summaries](
        napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "QueryToolSummaries error: %{public}d", *innerErrCode);
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }

        napi_value jsArray = nullptr;
        napi_status napiStatus = napi_create_array(env, &jsArray);
        if (napiStatus != napi_ok) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_create_array failed, %{public}d", napiStatus);
            task.Reject(env, CreateCliJsErrorByNativeErr(env, ERR_INNER_PARAM_INVALID));
            return;
        }
        for (size_t i = 0; i < summaries->size(); i++) {
            napi_value jsSummary = CreateJsToolSummary(env, (*summaries)[i]);
            if (jsSummary != nullptr) {
                napi_set_element(env, jsArray, i, jsSummary);
            }
        }
        task.ResolveWithNoError(env, jsArray);
    };

    napi_value asyncResult = nullptr;
    NapiAsyncTask::Schedule("JsCliManager::OnQueryToolSummaries", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &asyncResult));
    return handleEscape.Escape(asyncResult);
}

napi_value JSCliManager::OnQueryTools(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManager::OnQueryTools called");
    HandleEscape handleEscape(env);

    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    auto tools = std::make_shared<std::vector<ToolInfo>>();

    NapiAsyncTask::ExecuteCallback execute = [innerErrCode, tools]() {
        *innerErrCode = CliToolMGRClient::GetInstance().GetAllToolInfos(*tools);
    };

    NapiAsyncTask::CompleteCallback complete = [innerErrCode, tools](
        napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode != ERR_OK) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "QueryTools error: %{public}d", *innerErrCode);
            task.Reject(env, CreateCliJsErrorByNativeErr(env, *innerErrCode));
            return;
        }

        napi_value jsArray = nullptr;
        napi_status napiStatus = napi_create_array(env, &jsArray);
        if (napiStatus != napi_ok) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_create_array failed, %{public}d", napiStatus);
            task.Reject(env, CreateCliJsErrorByNativeErr(env, ERR_INNER_PARAM_INVALID));
            return;
        }
        for (size_t i = 0; i < tools->size(); i++) {
            napi_value jsTool = CreateJsToolInfo(env, (*tools)[i]);
            if (jsTool != nullptr) {
                napi_set_element(env, jsArray, i, jsTool);
            }
        }
        task.ResolveWithNoError(env, jsArray);
    };

    napi_value asyncResult = nullptr;
    NapiAsyncTask::Schedule("JsCliManager::OnQueryTools", env,
        CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &asyncResult));
    return handleEscape.Escape(asyncResult);
}

napi_value JSCliManager::RegisterCliHook(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnRegisterCliHook);
}

napi_value JSCliManager::UnregisterCliHook(napi_env env, napi_callback_info info)
{
    GET_CB_INFO_AND_CALL(env, info, JSCliManager, OnUnregisterCliHook);
}

namespace {
sptr<JsCliHook> g_cliHookStub = nullptr;
std::mutex g_cliHookMutex;

void CleanupCliHookOnEnvDestroy(void* data)
{
    auto* envPtr = static_cast<napi_env*>(data);
    if (envPtr == nullptr) {
        return;
    }
    napi_env hookEnv = *envPtr;
    delete envPtr;

    sptr<JsCliHook> stub;
    {
        std::lock_guard<std::mutex> lock(g_cliHookMutex);
        if (g_cliHookStub == nullptr || !g_cliHookStub->IsSameEnv(hookEnv)) {
            return;
        }
        stub = g_cliHookStub;
        g_cliHookStub = nullptr;
    }
    TAG_LOGI(AAFwkTag::CLI_TOOL, "CleanupCliHookOnEnvDestroy: auto unregister on env destroy");
    stub->ReleaseResources();
    CliToolMGRClient::GetInstance().UnregisterCliHook(stub);
}

bool ValidateCliHookObject(napi_env env, napi_value obj, uint32_t &activeMethods)
{
    activeMethods = 0;
    napi_valuetype type = napi_undefined;
    napi_typeof(env, obj, &type);
    if (type != napi_object) {
        return false;
    }
    static const struct {
        const char* name;
        uint32_t bit;
    } methodBits[] = {
        {"onBeforeCallTool",  0x01},
        {"onAfterCallTool",   0x02},
        {"onBeforeCallCmd",   0x04},
        {"onAfterCallCmd",    0x08},
    };
    for (auto& m : methodBits) {
        napi_value fn = nullptr;
        napi_get_named_property(env, obj, m.name, &fn);
        napi_typeof(env, fn, &type);
        if (type == napi_function) {
            activeMethods |= m.bit;
        }
    }
    return activeMethods != 0; // 0 means no valid methods found — reject at NAPI layer
}
} // namespace

napi_value JSCliManager::OnRegisterCliHook(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGI(AAFwkTag::CLI_TOOL, "JSCliManager::OnRegisterCliHook called");
    HandleEscape handleEscape(env);
    napi_deferred deferred = nullptr;
    napi_value promise = nullptr;
    napi_create_promise(env, &deferred, &promise);

    if (argc < INDEX_ONE) {
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_INVALID_PARAM));
        return handleEscape.Escape(promise);
    }

    uint32_t activeMethods = 0;
    if (!ValidateCliHookObject(env, argv[0], activeMethods)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "OnRegisterCliHook: invalid hook object");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_INVALID_PARAM));
        return handleEscape.Escape(promise);
    }

    std::lock_guard<std::mutex> lock(g_cliHookMutex);
    if (g_cliHookStub != nullptr) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "OnRegisterCliHook: cliHook stub already exists");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_HOOK_ALREADY_REGISTERED));
        return handleEscape.Escape(promise);
    }

    auto stub = sptr<JsCliHook>(new JsCliHook(env, argv[0]));
    if (!stub->IsValid()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "OnRegisterCliHook: JsCliHook init failed");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_NO_INIT));
        return handleEscape.Escape(promise);
    }
    ErrCode ret = CliToolMGRClient::GetInstance().RegisterCliHook(stub, static_cast<int32_t>(activeMethods));
    if (ret == ERR_OK) {
        g_cliHookStub = stub;
        napi_add_env_cleanup_hook(env, &CleanupCliHookOnEnvDestroy, new napi_env(env));
        napi_resolve_deferred(env, deferred, CreateJsUndefined(env));
    } else {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "RegisterCliHook failed: %{public}d", ret);
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ret));
    }
    return handleEscape.Escape(promise);
}

napi_value JSCliManager::OnUnregisterCliHook(napi_env env, size_t argc, napi_value *argv)
{
    TAG_LOGI(AAFwkTag::CLI_TOOL, "JSCliManager::OnUnregisterCliHook called");
    HandleEscape handleEscape(env);

    napi_deferred deferred = nullptr;
    napi_value promise = nullptr;
    napi_create_promise(env, &deferred, &promise);

    if (argc < INDEX_ONE) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "OnUnregisterCliHook: missing hook argument");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_INVALID_PARAM));
        return handleEscape.Escape(promise);
    }

    std::lock_guard<std::mutex> lock(g_cliHookMutex);
    if (g_cliHookStub == nullptr) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "OnUnregisterCliHook: no cliHook stub registered");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_HOOK_NOT_REGISTERED));
        return handleEscape.Escape(promise);
    }

    if (!g_cliHookStub->IsSameEnv(env)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "OnUnregisterCliHook: cross-thread unregister not supported");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_INVALID_PARAM));
        return handleEscape.Escape(promise);
    }

    napi_value storedObj = nullptr;
    napi_get_reference_value(env, g_cliHookStub->GetCallbackRef(), &storedObj);
    bool same = false;
    napi_strict_equals(env, argv[0], storedObj, &same);
    if (!same) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "OnUnregisterCliHook: hook object does not match registered one");
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ERR_INVALID_PARAM));
        return handleEscape.Escape(promise);
    }

    auto stub = g_cliHookStub;
    ErrCode ret = CliToolMGRClient::GetInstance().UnregisterCliHook(stub);
    if (ret == ERR_OK || ret == GET_CLI_TOOL_MGR_SERVICE_FAILED || ret == ERR_HOOK_NOT_REGISTERED) {
        if (ret != ERR_OK) {
            TAG_LOGW(AAFwkTag::CLI_TOOL, "OnUnregisterCliHook: ret=%{public}d, cleanup local stub", ret);
        }
        stub->ReleaseResources();
        g_cliHookStub = nullptr;
        napi_resolve_deferred(env, deferred, CreateJsUndefined(env));
    } else {
        napi_reject_deferred(env, deferred, CreateCliJsErrorByNativeErr(env, ret));
    }
    return handleEscape.Escape(promise);
}

napi_value CreateJsCancellationSignal(napi_env env)
{
    napi_value objValue = nullptr;
    napi_status createStatus = napi_create_object(env, &objValue);
    if (createStatus != napi_ok || objValue == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_create_object failed, %{public}d", createStatus);
        return nullptr;
    }

    napi_value sigintValue = CreateJsValue(env, CANCEL_SIGNAL_SIGINT);
    napi_value sigtermValue = CreateJsValue(env, CANCEL_SIGNAL_SIGTERM);
    if (sigintValue == nullptr || sigtermValue == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "CreateJsValue failed");
        return nullptr;
    }
    napi_status setStatus = napi_set_named_property(env, objValue, "SIGINT", sigintValue);
    if (setStatus != napi_ok) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_set_named_property SIGINT failed");
        return nullptr;
    }
    setStatus = napi_set_named_property(env, objValue, "SIGTERM", sigtermValue);
    if (setStatus != napi_ok) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_set_named_property SIGTERM failed");
        return nullptr;
    }

    return objValue;
}

napi_value JSCliManagerInit(napi_env env, napi_value exportObj)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "Init JSCliManager");

    if (env == nullptr || exportObj == nullptr) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "Null env or exportObj");
        return nullptr;
    }

    std::unique_ptr<JSCliManager> jsCliManager = std::make_unique<JSCliManager>();
    napi_wrap(env, exportObj, jsCliManager.release(), JSCliManager::Finalizer, nullptr, nullptr);

    const char *moduleName = "CliManager";
    BindNativeFunction(env, exportObj, "execTool", moduleName, JSCliManager::ExecTool);
    BindNativeFunction(env, exportObj, "execCmd", moduleName, JSCliManager::ExecCmd);
    BindNativeFunction(env, exportObj, "subscribeSession", moduleName, JSCliManager::SubscribeSession);
    BindNativeFunction(env, exportObj, "clearSession", moduleName, JSCliManager::ClearSession);
    BindNativeFunction(env, exportObj, "cancelSession", moduleName, JSCliManager::CancelSession);
    BindNativeFunction(env, exportObj, "querySession", moduleName, JSCliManager::QuerySession);
    BindNativeFunction(env, exportObj, "sendMessage", moduleName, JSCliManager::SendMessage);
    BindNativeFunction(env, exportObj, "getToolInfoByName", moduleName, JSCliManager::GetToolInfoByName);
    BindNativeFunction(env, exportObj, "queryToolSummaries", moduleName, JSCliManager::QueryToolSummaries);
    BindNativeFunction(env, exportObj, "queryTools", moduleName, JSCliManager::QueryTools);
    BindNativeFunction(env, exportObj, "registerCliHook", moduleName, JSCliManager::RegisterCliHook);
    BindNativeFunction(env, exportObj, "unregisterCliHook", moduleName, JSCliManager::UnregisterCliHook);

    napi_value sessionStatus = CreateJsSessionStatus(env);
    if (sessionStatus == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "CreateJsSessionStatus failed");
        return CreateJsUndefined(env);
    }
    if (napi_set_named_property(env, exportObj, "SessionStatus", sessionStatus) != napi_ok) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_set_named_property SessionStatus failed");
    }

    napi_value cancellationSignal = CreateJsCancellationSignal(env);
    if (cancellationSignal == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "CreateJsCancellationSignal failed");
        return CreateJsUndefined(env);
    }
    if (napi_set_named_property(env, exportObj, "CancellationSignal", cancellationSignal) != napi_ok) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "napi_set_named_property CancellationSignal failed");
    }

    TAG_LOGD(AAFwkTag::CLI_TOOL, "JSCliManagerInit end");
    return CreateJsUndefined(env);
}

} // namespace CliTool
} // namespace OHOS
