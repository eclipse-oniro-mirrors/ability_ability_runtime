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

#include "js_task_manager.h"

#include <cmath>
#include <cstddef>
#include <memory>
#include <new>
#include <string>

#include "ability_context.h"
#include "agent_extension_context.h"
#include "ability_manager_errors.h"
#include "errors.h"
#include "hilog_tag_wrapper.h"
#include "js_error_utils.h"
#include "js_runtime_utils.h"
#include "napi_base_context.h"
#include "appmgr/app_mgr_client.h"
#include "appmgr/agent_task_options.h"
#include "singleton.h"
#include "ui_extension_context.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr size_t TASK_ID_MIN_LEN = 1;
constexpr size_t TASK_ID_MAX_LEN = 256;
constexpr size_t TASK_TITLE_MAX_LEN = 256;
constexpr size_t TASK_DESCRIPTION_MAX_LEN = 1024;
constexpr size_t TASK_REASON_MAX_LEN = 1024;
constexpr size_t INDEX_ZERO = 0;
constexpr size_t INDEX_ONE = 1;
constexpr size_t INDEX_TWO = 2;
constexpr size_t INDEX_THREE = 3;
constexpr size_t ARGC_ONE = 1;
constexpr size_t ARGC_TWO = 2;
constexpr size_t ARGC_THREE = 3;
constexpr size_t ARGC_FOUR = 4;

// Parses the optional taskOptions argument: timeout is an optional integer in
// [1, 86400] seconds and stays 0 = unspecified when absent.
bool ParseTaskOptions(napi_env env, napi_value jsTaskOptions, AppExecFwk::AgentTaskOptions &options,
                      std::string &errMsg)
{
    napi_valuetype taskOptionsType = napi_undefined;
    napi_typeof(env, jsTaskOptions, &taskOptionsType);
    if (taskOptionsType == napi_undefined) {
        return true;  // omitted slot: the system parameter window applies
    }
    if (taskOptionsType != napi_object) {
        TAG_LOGW(AAFwkTag::JSNAPI, "taskOptions parse failed");
        errMsg = "taskOptions must be an object";
        return false;
    }
    bool hasTimeout = false;
    napi_has_named_property(env, jsTaskOptions, "timeout", &hasTimeout);
    if (!hasTimeout) {
        return true;
    }
    napi_value jsTimeout = nullptr;
    napi_get_named_property(env, jsTaskOptions, "timeout", &jsTimeout);
    napi_valuetype timeoutType = napi_undefined;
    napi_typeof(env, jsTimeout, &timeoutType);
    if (timeoutType == napi_undefined) {
        return true;
    }
    double timeoutValue = 0.0;
    // Read the double first: NaN, non-integers and out-of-range values are all
    // rejected here instead of being silently truncated by an int getter.
    if (timeoutType != napi_number || napi_get_value_double(env, jsTimeout, &timeoutValue) != napi_ok ||
        std::isnan(timeoutValue) || timeoutValue < AppExecFwk::TASK_TIMEOUT_MIN_SECONDS ||
        timeoutValue > AppExecFwk::TASK_TIMEOUT_MAX_SECONDS || timeoutValue != std::floor(timeoutValue)) {
        TAG_LOGW(AAFwkTag::JSNAPI, "timeout parse failed");
        errMsg = "timeout must be an integer within [1, 86400]";
        return false;
    }
    options.timeout = static_cast<int32_t>(timeoutValue);
    return true;
}

// Same rule as the service-side IsAgentTaskTextValid (task_mgr/common.h); the two
// layers carry their own copies, mirroring the taskId validation pattern.
// maxLen bounds Unicode code points, not bytes: CJK/emoji input is not penalized
// vs ASCII. maxLen * 4 — no UTF-8 code point is wider than 4 bytes, so a longer
// byte size cannot fit and is rejected without a scan.
// c < 0x20 || c == 0x7f — rejects every control character (U+0000..U+001F, tab and
// newline included) plus DEL: task text is logged verbatim, control characters
// would allow log injection.
// (c & 0xC0) != 0x80 — a UTF-8 continuation byte is 10xxxxxx, every other byte
// value starts a code point: this is the lead-byte test that counts code points.
bool IsAgentTaskTextValid(const std::string &text, size_t maxLen)
{
    if (text.size() > maxLen * 4) {
        return false;
    }
    size_t codePoints = 0;
    for (char ch : text) {
        auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7f) {
            return false;
        }
        if ((c & 0xC0) != 0x80 && ++codePoints > maxLen) {
            return false;
        }
    }
    return true;
}

// Guards against a JS string with an embedded U+0000. The shared
// ConvertFromJsValue copies only up to the first NUL (std::string treats it as
// the terminator), so the value reaching IsAgentTaskTextValid would be the
// truncated prefix and the rejected tail would go unchecked. With a null buffer
// napi_get_value_string_utf8 reports the full byte length without copying; a
// mismatch against the converted size exposes the embedded NUL.
bool ConvertTextFromJsValue(napi_env env, napi_value jsValue, std::string &value)
{
    if (!ConvertFromJsValue(env, jsValue, value)) {
        return false;
    }
    size_t byteLen = 0;
    return napi_get_value_string_utf8(env, jsValue, nullptr, 0, &byteLen) == napi_ok && byteLen == value.size();
}

// Parses the optional createAgentTask options bag: only description is read,
// and absent or undefined slots are tolerated at every level.
bool ParseAgentTaskDescription(napi_env env, napi_value jsOptions, std::string &description, std::string &errMsg)
{
    napi_valuetype optionsType = napi_undefined;
    napi_typeof(env, jsOptions, &optionsType);
    if (optionsType == napi_undefined) {
        return true;  // options slot omitted
    }
    if (optionsType != napi_object) {
        TAG_LOGW(AAFwkTag::JSNAPI, "options parse failed");
        errMsg = "options must be an object";
        return false;
    }
    bool hasDescription = false;
    napi_has_named_property(env, jsOptions, "description", &hasDescription);
    if (!hasDescription) {
        return true;
    }
    napi_value jsDescription = nullptr;
    napi_get_named_property(env, jsOptions, "description", &jsDescription);
    napi_valuetype descriptionType = napi_undefined;
    napi_typeof(env, jsDescription, &descriptionType);
    if (descriptionType == napi_undefined) {
        return true;  // declared but undefined: treated as absent
    }
    if (descriptionType != napi_string || !ConvertTextFromJsValue(env, jsDescription, description) ||
        !IsAgentTaskTextValid(description, TASK_DESCRIPTION_MAX_LEN)) {
        TAG_LOGW(AAFwkTag::JSNAPI, "description parse failed");
        errMsg = "description must be a string of 0~1024 characters";
        return false;
    }
    return true;
}

// The AgentTask context carries one C-side AgentTaskHandle bound with napi_wrap:
// when the JS object is collected (developer-dropped tasks included) the
// finalizer releases the handle, so the JS and C lifetimes stay paired.
// start/finish forward the localId through the dedicated agent-task channel
// (StartAgentTask/FinishAgentTask IPC), whose service side re-checks creator
// ownership and maps its own error codes.
struct AgentTaskHandle {
    std::string localId;
};

void FinalizeAgentTaskHandle(napi_env env, void *data, void *hint)
{
    delete static_cast<AgentTaskHandle *>(data);
}

// Reads the handle wrapped on the method's receiver (`this`). Methods are shared
// static callbacks: identity rides the receiver, so a destructured call that
// loses the receiver is rejected here.
AgentTaskHandle *UnwrapAgentTaskHandle(napi_env env, napi_value jsThis)
{
    AgentTaskHandle *handle = nullptr;
    if (napi_unwrap(env, jsThis, reinterpret_cast<void **>(&handle)) != napi_ok) {
        return nullptr;
    }
    return handle;
}

napi_value StartAgentTask(napi_env env, napi_callback_info info)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    HandleEscape handleEscape(env);
    // argc is in/out: the argv capacity in, the actual count out (as in GET_NAPI_INFO_AND_CALL).
    size_t argc = ARGC_ONE;
    napi_value argv[ARGC_ONE] = {nullptr};
    napi_value jsThis = nullptr;
    napi_get_cb_info(env, info, &argc, argv, &jsThis, nullptr);
    auto *handle = UnwrapAgentTaskHandle(env, jsThis);
    if (handle == nullptr) {
        TAG_LOGW(AAFwkTag::JSNAPI, "unbound agent task context");
        ThrowInvalidParamError(env, "startAgentTask must be invoked on the AgentTask context");
        return handleEscape.Escape(CreateJsUndefined(env));
    }
    napi_value lastParam = (argc >= ARGC_ONE) ? argv[INDEX_ZERO] : nullptr;
    auto taskId = std::make_shared<std::string>(handle->localId);
    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [taskId, innerErrCode]() {
        auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
        if (appMgrClient == nullptr) {
            *innerErrCode = AAFwk::INNER_ERR;
            return;
        }
        *innerErrCode = appMgrClient->StartAgentTask(*taskId);
    };
    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode == ERR_OK) {
            task.ResolveWithNoError(env, CreateJsUndefined(env));
            return;
        }
        TAG_LOGE(AAFwkTag::JSNAPI, "startAgentTask failed %{public}d", *innerErrCode);
        task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
    };
    napi_value result = nullptr;
    NapiAsyncTask::Schedule(
        "JsTaskManager::StartAgentTask", env,
        CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

napi_value FinishAgentTask(napi_env env, napi_callback_info info)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    HandleEscape handleEscape(env);
    // argc is in/out: the argv capacity in, the actual count out (as in GET_NAPI_INFO_AND_CALL).
    size_t argc = ARGC_TWO;
    napi_value argv[ARGC_TWO] = {nullptr, nullptr};
    napi_value jsThis = nullptr;
    napi_get_cb_info(env, info, &argc, argv, &jsThis, nullptr);
    auto *handle = UnwrapAgentTaskHandle(env, jsThis);
    if (handle == nullptr) {
        TAG_LOGW(AAFwkTag::JSNAPI, "unbound agent task context");
        ThrowInvalidParamError(env, "finishAgentTask must be invoked on the AgentTask context");
        return handleEscape.Escape(CreateJsUndefined(env));
    }
    std::string reason;
    if (argc >= ARGC_ONE) {
        napi_valuetype reasonType = napi_undefined;
        napi_typeof(env, argv[INDEX_ZERO], &reasonType);
        if (reasonType == napi_string) {
            if (!ConvertTextFromJsValue(env, argv[INDEX_ZERO], reason) ||
                !IsAgentTaskTextValid(reason, TASK_REASON_MAX_LEN)) {
                TAG_LOGW(AAFwkTag::JSNAPI, "reason parse failed");
                ThrowInvalidParamError(env, "reason must be a string of 0~1024 characters");
                return handleEscape.Escape(CreateJsUndefined(env));
            }
        } else if (reasonType != napi_undefined && reasonType != napi_function) {
            // A non-string first slot only makes sense as the callback; anything
            // else violates the reason?: string contract.
            TAG_LOGW(AAFwkTag::JSNAPI, "reason parse failed");
            ThrowInvalidParamError(env, "reason must be a string of 0~1024 characters");
            return handleEscape.Escape(CreateJsUndefined(env));
        }
    }
    // callback is argv[1] with a reason, argv[0] without; the async-task helper
    // falls back to a promise when the slot is not a function.
    napi_value lastParam = (argc >= ARGC_TWO) ? argv[INDEX_ONE] : ((argc >= ARGC_ONE) ? argv[INDEX_ZERO] : nullptr);
    auto taskId = std::make_shared<std::string>(handle->localId);
    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [taskId, reason, innerErrCode]() {
        auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
        if (appMgrClient == nullptr) {
            *innerErrCode = AAFwk::INNER_ERR;
            return;
        }
        *innerErrCode = appMgrClient->FinishAgentTask(*taskId, reason);
    };
    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task, int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode == ERR_OK) {
            task.ResolveWithNoError(env, CreateJsUndefined(env));
            return;
        }
        TAG_LOGE(AAFwkTag::JSNAPI, "finishAgentTask failed %{public}d", *innerErrCode);
        task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
    };
    napi_value result = nullptr;
    NapiAsyncTask::Schedule(
        "JsTaskManager::FinishAgentTask", env,
        CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

// Creates one shared static context method: the per-task identity rides the
// napi_wrap on the receiver object, so the function itself carries no data.
napi_value CreateContextMethod(napi_env env, const char *name, napi_callback callback)
{
    napi_value method = nullptr;
    napi_create_function(env, name, NAPI_AUTO_LENGTH, callback, nullptr, &method);
    return method;
}

class JsTaskManager final {
public:
    JsTaskManager() = default;
    ~JsTaskManager() = default;

    static void Finalizer(napi_env env, void *data, void *hint)
    {
        TAG_LOGD(AAFwkTag::JSNAPI, "finalizer");
        delete reinterpret_cast<JsTaskManager *>(data);
    }

    static napi_value StartTask(napi_env env, napi_callback_info info)
    {
        GET_NAPI_INFO_AND_CALL(env, info, JsTaskManager, OnStartTask);
    }

    static napi_value FinishTask(napi_env env, napi_callback_info info)
    {
        GET_NAPI_INFO_AND_CALL(env, info, JsTaskManager, OnFinishTask);
    }

    static napi_value CreateAgentTask(napi_env env, napi_callback_info info)
    {
        GET_NAPI_INFO_AND_CALL(env, info, JsTaskManager, OnCreateAgentTask);
    }

    static napi_value IsAgentTaskSupported(napi_env env, napi_callback_info info)
    {
        GET_NAPI_INFO_AND_CALL(env, info, JsTaskManager, OnIsAgentTaskSupported);
    }

private:
    napi_value OnStartTask(napi_env env, NapiCallbackInfo &info)
    {
        TAG_LOGD(AAFwkTag::JSNAPI, "called");
        HandleEscape handleEscape(env);
        if (info.argc < ARGC_ONE) {
            TAG_LOGW(AAFwkTag::JSNAPI, "not enough params");
            ThrowTooFewParametersError(env);
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        std::string taskId;
        if (!ConvertFromJsValue(env, info.argv[INDEX_ZERO], taskId) || taskId.size() < TASK_ID_MIN_LEN ||
            taskId.size() > TASK_ID_MAX_LEN) {
            TAG_LOGW(AAFwkTag::JSNAPI, "taskId parse failed");
            ThrowInvalidParamError(env, "taskId must be a string of 1~256 characters");
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        AppExecFwk::AgentTaskOptions taskOptions;
        if (info.argc >= ARGC_TWO) {
            std::string errMsg;
            if (!ParseTaskOptions(env, info.argv[INDEX_ONE], taskOptions, errMsg)) {
                ThrowInvalidParamError(env, errMsg);
                return handleEscape.Escape(CreateJsUndefined(env));
            }
        }
        napi_value lastParam = (info.argc >= ARGC_THREE) ? info.argv[INDEX_TWO] : nullptr;
        auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [taskId, taskOptions, innerErrCode]() {
            auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
            if (appMgrClient == nullptr) {
                *innerErrCode = AAFwk::INNER_ERR;
                return;
            }
            *innerErrCode = appMgrClient->StartTask(taskId, taskOptions);
        };
        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::JSNAPI, "startTask failed %{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule(
            "JsTaskManager::OnStartTask", env,
            CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return handleEscape.Escape(result);
    }

    napi_value OnFinishTask(napi_env env, NapiCallbackInfo &info)
    {
        TAG_LOGD(AAFwkTag::JSNAPI, "called");
        HandleEscape handleEscape(env);
        if (info.argc < ARGC_ONE) {
            TAG_LOGW(AAFwkTag::JSNAPI, "not enough params");
            ThrowTooFewParametersError(env);
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        std::string taskId;
        if (!ConvertFromJsValue(env, info.argv[INDEX_ZERO], taskId) || taskId.size() < TASK_ID_MIN_LEN ||
            taskId.size() > TASK_ID_MAX_LEN) {
            TAG_LOGW(AAFwkTag::JSNAPI, "taskId parse failed");
            ThrowInvalidParamError(env, "taskId must be a string of 1~256 characters");
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        napi_value lastParam = (info.argc >= ARGC_TWO) ? info.argv[INDEX_ONE] : nullptr;
        auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [taskId, innerErrCode]() {
            auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
            if (appMgrClient == nullptr) {
                *innerErrCode = AAFwk::INNER_ERR;
                return;
            }
            *innerErrCode = appMgrClient->FinishTask(taskId);
        };
        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::JSNAPI, "finishTask failed %{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule(
            "JsTaskManager::OnFinishTask", env,
            CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return handleEscape.Escape(result);
    }

    napi_value OnCreateAgentTask(napi_env env, NapiCallbackInfo &info)
    {
        TAG_LOGD(AAFwkTag::JSNAPI, "called");
        HandleEscape handleEscape(env);
        if (info.argc < ARGC_TWO) {
            TAG_LOGW(AAFwkTag::JSNAPI, "not enough params");
            ThrowTooFewParametersError(env);
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        // Type-safe gate: the payload comes from napi_unwrap of a real context
        // object, so only UIAbilityContext/UIExtensionContext/AgentExtensionContext pass.
        auto context = GetStageModeContext(env, info.argv[INDEX_ZERO]);
        if (context == nullptr || (Context::ConvertTo<AbilityContext>(context) == nullptr &&
                                   Context::ConvertTo<UIExtensionContext>(context) == nullptr &&
                                   Context::ConvertTo<AgentRuntime::AgentExtensionContext>(context) == nullptr)) {
            TAG_LOGW(AAFwkTag::JSNAPI, "context parse failed");
            ThrowInvalidParamError(env,
                                   "Parse param context failed, must be a UIAbilityContext, a UIExtensionContext "
                                   "or an AgentExtensionContext.");
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        std::string title;
        if (!ConvertTextFromJsValue(env, info.argv[INDEX_ONE], title) || title.empty() ||
            !IsAgentTaskTextValid(title, TASK_TITLE_MAX_LEN)) {
            TAG_LOGW(AAFwkTag::JSNAPI, "title parse failed");
            ThrowInvalidParamError(env, "title must be a non-empty string of 1~256 characters");
            return handleEscape.Escape(CreateJsUndefined(env));
        }
        std::string description;
        if (info.argc >= ARGC_THREE) {
            std::string errMsg;
            if (!ParseAgentTaskDescription(env, info.argv[INDEX_TWO], description, errMsg)) {
                ThrowInvalidParamError(env, errMsg);
                return handleEscape.Escape(CreateJsUndefined(env));
            }
        }
        napi_value lastParam = (info.argc >= ARGC_FOUR) ? info.argv[INDEX_THREE] : nullptr;
        auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
        auto innerLocalId = std::make_shared<std::string>();
        NapiAsyncTask::ExecuteCallback execute = [title, description, innerErrCode, innerLocalId]() {
            auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
            if (appMgrClient == nullptr) {
                *innerErrCode = AAFwk::INNER_ERR;
                return;
            }
            *innerErrCode = appMgrClient->CreateAgentTask(title, description, *innerLocalId);
        };
        NapiAsyncTask::CompleteCallback complete = [title, description, innerErrCode,
                                                    innerLocalId](napi_env env, NapiAsyncTask &task, int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode != ERR_OK) {
                TAG_LOGE(AAFwkTag::JSNAPI, "createAgentTask failed %{public}d", *innerErrCode);
                task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
                return;
            }
            napi_value agentTask = nullptr;
            napi_create_object(env, &agentTask);
            napi_set_named_property(env, agentTask, "title", CreateJsValue(env, title));
            if (!description.empty()) {
                napi_set_named_property(env, agentTask, "description", CreateJsValue(env, description));
            }
            napi_value context = nullptr;
            napi_create_object(env, &context);
            auto *handle = new (std::nothrow) AgentTaskHandle();
            if (handle != nullptr) {
                handle->localId = *innerLocalId;
            }
            // On wrap failure the finalizer never runs: free the handle here.
            if (handle == nullptr ||
                napi_wrap(env, context, handle, FinalizeAgentTaskHandle, nullptr, nullptr) != napi_ok) {
                delete handle;
                task.Reject(env, CreateJsErrorByNativeErr(env, AAFwk::INNER_ERR));
                return;
            }
            napi_value startAgentTaskMethod = CreateContextMethod(env, "startAgentTask", StartAgentTask);
            if (startAgentTaskMethod == nullptr) {
                task.Reject(env, CreateJsErrorByNativeErr(env, AAFwk::INNER_ERR));
                return;
            }
            napi_set_named_property(env, context, "startAgentTask", startAgentTaskMethod);
            napi_value finishAgentTaskMethod = CreateContextMethod(env, "finishAgentTask", FinishAgentTask);
            if (finishAgentTaskMethod == nullptr) {
                task.Reject(env, CreateJsErrorByNativeErr(env, AAFwk::INNER_ERR));
                return;
            }
            napi_set_named_property(env, context, "finishAgentTask", finishAgentTaskMethod);
            napi_set_named_property(env, agentTask, "context", context);
            TAG_LOGD(AAFwkTag::JSNAPI, "createAgentTask resolved, localId: %{private}s", innerLocalId->c_str());
            task.ResolveWithNoError(env, agentTask);
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule(
            "JsTaskManager::OnCreateAgentTask", env,
            CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return handleEscape.Escape(result);
    }

    napi_value OnIsAgentTaskSupported(napi_env env, NapiCallbackInfo &info)
    {
        TAG_LOGD(AAFwkTag::JSNAPI, "called");
        HandleEscape handleEscape(env);
        napi_value lastParam = (info.argc >= ARGC_ONE) ? info.argv[INDEX_ZERO] : nullptr;
        auto supported = std::make_shared<bool>(false);
        auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [supported, innerErrCode]() {
            auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
            if (appMgrClient == nullptr) {
                *innerErrCode = AAFwk::INNER_ERR;
                return;
            }
            *innerErrCode = appMgrClient->IsAgentTaskSupported(*supported);
        };
        NapiAsyncTask::CompleteCallback complete = [supported, innerErrCode](napi_env env, NapiAsyncTask &task,
                                                                             int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                napi_value result = nullptr;
                napi_get_boolean(env, *supported, &result);
                task.ResolveWithNoError(env, result);
                return;
            }
            TAG_LOGE(AAFwkTag::JSNAPI, "isAgentTaskSupported failed %{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule(
            "JsTaskManager::OnIsAgentTaskSupported", env,
            CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return handleEscape.Escape(result);
    }
};
}  // namespace

napi_value TaskManagerInit(napi_env env, napi_value exportObj)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    std::unique_ptr<JsTaskManager> jsTaskManager = std::make_unique<JsTaskManager>();
    napi_wrap(env, exportObj, jsTaskManager.release(), JsTaskManager::Finalizer, nullptr, nullptr);

    const char *moduleName = "JsTaskManager";
    BindNativeFunction(env, exportObj, "startTask", moduleName, JsTaskManager::StartTask);
    BindNativeFunction(env, exportObj, "finishTask", moduleName, JsTaskManager::FinishTask);
    BindNativeFunction(env, exportObj, "createAgentTask", moduleName, JsTaskManager::CreateAgentTask);
    BindNativeFunction(env, exportObj, "isAgentTaskSupported", moduleName, JsTaskManager::IsAgentTaskSupported);
    return exportObj;
}
}  // namespace AbilityRuntime
}  // namespace OHOS
