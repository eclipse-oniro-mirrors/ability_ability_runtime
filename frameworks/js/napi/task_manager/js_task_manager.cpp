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
        return true; // omitted slot: the system parameter window applies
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
bool IsAgentTaskTextValid(const std::string &text, size_t maxLen)
{
    if (text.size() > maxLen) {
        return false;
    }
    for (char c : text) {
        if (static_cast<unsigned char>(c) < 0x20 || c == static_cast<char>(0x7f)) {
            return false;
        }
    }
    return true;
}

// Guards against a JS string with an embedded U+0000, which the shared
// ConvertFromJsValue silently truncates before validation.
bool ConvertTextFromJsValue(napi_env env, napi_value jsValue, std::string &value)
{
    if (!ConvertFromJsValue(env, jsValue, value)) {
        return false;
    }
    size_t byteLen = 0;
    return napi_get_value_string_utf8(env, jsValue, nullptr, 0, &byteLen) == napi_ok &&
        byteLen == value.size();
}

// Parses the optional createAgentTask options bag: only description is read,
// and absent or undefined slots are tolerated at every level.
bool ParseAgentTaskDescription(napi_env env, napi_value jsOptions, std::string &description,
    std::string &errMsg)
{
    napi_valuetype optionsType = napi_undefined;
    napi_typeof(env, jsOptions, &optionsType);
    if (optionsType == napi_undefined) {
        return true; // options slot omitted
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
        return true; // declared but undefined: treated as absent
    }
    if (descriptionType != napi_string || !ConvertTextFromJsValue(env, jsDescription, description) ||
        !IsAgentTaskTextValid(description, TASK_DESCRIPTION_MAX_LEN)) {
        TAG_LOGW(AAFwkTag::JSNAPI, "description parse failed");
        errMsg = "description must be a string of 0~1024 characters";
        return false;
    }
    return true;
}

// The AgentTask context methods are bound to the task's localId at creation.
// getLocalId is this side's identity accessor; start/finish forward the localId
// through the dedicated agent-task channel (StartAgentTask/FinishAgentTask IPC),
// whose service side re-checks creator ownership and maps its own error codes.
napi_value GetLocalId(napi_env env, napi_callback_info info)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    HandleEscape handleEscape(env);
    void *data = nullptr;
    napi_get_cb_info(env, info, nullptr, nullptr, nullptr, &data);
    auto *localId = static_cast<std::string *>(data);
    if (localId == nullptr) {
        TAG_LOGW(AAFwkTag::JSNAPI, "null bound localId");
        ThrowInvalidParamError(env, "getLocalId must be invoked on the AgentTask context");
        return handleEscape.Escape(CreateJsUndefined(env));
    }
    return handleEscape.Escape(CreateJsValue(env, *localId));
}

napi_value StartAgentTask(napi_env env, napi_callback_info info)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    HandleEscape handleEscape(env);
    // argc is in/out: the argv capacity in, the actual count out (as in GET_NAPI_INFO_AND_CALL).
    size_t argc = ARGC_ONE;
    napi_value argv[ARGC_ONE] = { nullptr };
    void *data = nullptr;
    napi_get_cb_info(env, info, &argc, argv, nullptr, &data);
    auto *localId = static_cast<std::string *>(data);
    if (localId == nullptr) {
        TAG_LOGW(AAFwkTag::JSNAPI, "null bound localId");
        ThrowInvalidParamError(env, "startAgentTask must be invoked on the AgentTask context");
        return handleEscape.Escape(CreateJsUndefined(env));
    }
    napi_value lastParam = (argc >= ARGC_ONE) ? argv[INDEX_ZERO] : nullptr;
    auto taskId = std::make_shared<std::string>(*localId);
    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [taskId, innerErrCode]() {
        auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
        if (appMgrClient == nullptr) {
            *innerErrCode = AAFwk::INNER_ERR;
            return;
        }
        *innerErrCode = appMgrClient->StartAgentTask(*taskId);
    };
    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
        int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode == ERR_OK) {
            task.ResolveWithNoError(env, CreateJsUndefined(env));
            return;
        }
        TAG_LOGE(AAFwkTag::JSNAPI, "startAgentTask failed %{public}d", *innerErrCode);
        task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
    };
    napi_value result = nullptr;
    NapiAsyncTask::Schedule("JsTaskManager::StartAgentTask", env,
        CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

napi_value FinishAgentTask(napi_env env, napi_callback_info info)
{
    TAG_LOGD(AAFwkTag::JSNAPI, "called");
    HandleEscape handleEscape(env);
    // argc is in/out: the argv capacity in, the actual count out (as in GET_NAPI_INFO_AND_CALL).
    size_t argc = ARGC_TWO;
    napi_value argv[ARGC_TWO] = { nullptr, nullptr };
    void *data = nullptr;
    napi_get_cb_info(env, info, &argc, argv, nullptr, &data);
    auto *localId = static_cast<std::string *>(data);
    if (localId == nullptr) {
        TAG_LOGW(AAFwkTag::JSNAPI, "null bound localId");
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
    napi_value lastParam = (argc >= ARGC_TWO) ? argv[INDEX_ONE] :
        ((argc >= ARGC_ONE) ? argv[INDEX_ZERO] : nullptr);
    auto taskId = std::make_shared<std::string>(*localId);
    auto innerErrCode = std::make_shared<int32_t>(ERR_OK);
    NapiAsyncTask::ExecuteCallback execute = [taskId, reason, innerErrCode]() {
        auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
        if (appMgrClient == nullptr) {
            *innerErrCode = AAFwk::INNER_ERR;
            return;
        }
        *innerErrCode = appMgrClient->FinishAgentTask(*taskId, reason);
    };
    NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
        int32_t status) {
        HandleScope handleScope(env);
        if (*innerErrCode == ERR_OK) {
            task.ResolveWithNoError(env, CreateJsUndefined(env));
            return;
        }
        TAG_LOGE(AAFwkTag::JSNAPI, "finishAgentTask failed %{public}d", *innerErrCode);
        task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
    };
    napi_value result = nullptr;
    NapiAsyncTask::Schedule("JsTaskManager::FinishAgentTask", env,
        CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
    return handleEscape.Escape(result);
}

void FinalizeBoundLocalId(napi_env env, void *data, void *hint)
{
    delete static_cast<std::string *>(data);
}

// Binds one context method to the task localId; the heap copy lives as long as
// the function object (each method owns its own copy, so destructured calls are safe).
napi_value CreateLifecycleMethod(napi_env env, const char *name, napi_callback callback,
    const std::string &localId)
{
    auto *bound = new (std::nothrow) std::string(localId);
    napi_value method = nullptr;
    napi_create_function(env, name, NAPI_AUTO_LENGTH, callback, bound, &method);
    if (bound == nullptr || method == nullptr) {
        // delete nullptr is a no-op; on create failure nothing owns bound yet.
        delete bound;
        return method;
    }
    napi_add_finalizer(env, method, bound, FinalizeBoundLocalId, nullptr, nullptr);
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
        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
            int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::JSNAPI, "startTask failed %{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule("JsTaskManager::OnStartTask", env,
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
        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask &task,
            int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::JSNAPI, "finishTask failed %{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule("JsTaskManager::OnFinishTask", env,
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
        // Type-safe UI-family gate: the payload comes from napi_unwrap of a real
        // context object, so only UIAbilityContext/UIExtensionContext pass.
        auto context = GetStageModeContext(env, info.argv[INDEX_ZERO]);
        if (context == nullptr || (Context::ConvertTo<AbilityContext>(context) == nullptr &&
            Context::ConvertTo<UIExtensionContext>(context) == nullptr)) {
            TAG_LOGW(AAFwkTag::JSNAPI, "context parse failed");
            ThrowInvalidParamError(env,
                "Parse param context failed, must be a UIAbilityContext or a UIExtensionContext.");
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
        NapiAsyncTask::CompleteCallback complete =
            [title, description, innerErrCode, innerLocalId](napi_env env, NapiAsyncTask &task,
            int32_t status) {
            HandleScope handleScope(env);
            if (*innerErrCode != ERR_OK) {
                TAG_LOGE(AAFwkTag::JSNAPI, "createAgentTask failed %{public}d", *innerErrCode);
                task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
                return;
            }
            napi_value agentTask = nullptr;
            napi_create_object(env, &agentTask);
            napi_set_named_property(env, agentTask, "localId", CreateJsValue(env, *innerLocalId));
            napi_set_named_property(env, agentTask, "title", CreateJsValue(env, title));
            if (!description.empty()) {
                napi_set_named_property(env, agentTask, "description", CreateJsValue(env, description));
            }
            napi_value jsStatus = nullptr;
            napi_create_object(env, &jsStatus);
            napi_set_named_property(env, jsStatus, "state",
                CreateJsValue(env, static_cast<int32_t>(AppExecFwk::AgentTaskStatus::TASK_STATE_SUBMITTED)));
            napi_set_named_property(env, agentTask, "status", jsStatus);
            napi_value context = nullptr;
            napi_create_object(env, &context);
            napi_set_named_property(env, context, "getLocalId",
                CreateLifecycleMethod(env, "getLocalId", GetLocalId, *innerLocalId));
            napi_set_named_property(env, context, "startAgentTask",
                CreateLifecycleMethod(env, "startAgentTask", StartAgentTask, *innerLocalId));
            napi_set_named_property(env, context, "finishAgentTask",
                CreateLifecycleMethod(env, "finishAgentTask", FinishAgentTask, *innerLocalId));
            napi_set_named_property(env, agentTask, "context", context);
            TAG_LOGD(AAFwkTag::JSNAPI, "createAgentTask resolved, localId: %{public}s",
                innerLocalId->c_str());
            task.ResolveWithNoError(env, agentTask);
        };
        napi_value result = nullptr;
        NapiAsyncTask::Schedule("JsTaskManager::OnCreateAgentTask", env,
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
    return exportObj;
}
}  // namespace AbilityRuntime
}  // namespace OHOS
