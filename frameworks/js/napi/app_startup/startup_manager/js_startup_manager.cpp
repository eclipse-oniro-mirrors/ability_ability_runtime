/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "js_startup_manager.h"

#include "ability_runtime_error_util.h"
#include "ability_stage_context.h"
#include "event_report.h"
#include "hilog_tag_wrapper.h"
#include "js_startup_config.h"
#include "js_startup_task_result.h"
#include "napi/native_api.h"
#include "startup_manager.h"
#include "js_error_utils.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr int32_t INDEX_ZERO = 0;
constexpr int32_t INDEX_ONE = 1;
constexpr int32_t INDEX_TWO = 2;
constexpr size_t ARGC_ONE = 1;
constexpr size_t ARGC_TWO = 2;
constexpr size_t ARGC_THREE = 3;
} // namespace
void JsStartupManager::Finalizer(napi_env env, void *data, void *hint)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    std::unique_ptr<JsStartupManager>(static_cast<JsStartupManager *>(data));
}

napi_value JsStartupManager::Run(napi_env env, napi_callback_info info)
{
    GET_NAPI_INFO_AND_CALL(env, info, JsStartupManager, OnRun);
}

napi_value JsStartupManager::RemoveAllResult(napi_env env, napi_callback_info info)
{
    GET_NAPI_INFO_AND_CALL(env, info, JsStartupManager, OnRemoveAllResult);
}

napi_value JsStartupManager::GetResult(napi_env env, napi_callback_info info)
{
    GET_NAPI_INFO_AND_CALL(env, info, JsStartupManager, OnGetResult);
}

napi_value JsStartupManager::IsInitialized(napi_env env, napi_callback_info info)
{
    GET_NAPI_INFO_AND_CALL(env, info, JsStartupManager, OnIsInitialized);
}

napi_value JsStartupManager::RemoveResult(napi_env env, napi_callback_info info)
{
    GET_NAPI_INFO_AND_CALL(env, info, JsStartupManager, OnRemoveResult);
}

napi_value JsStartupManager::OnRun(napi_env env, NapiCallbackInfo &info)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    if (info.argc < ARGC_ONE) {
        TAG_LOGE(AAFwkTag::STARTUP, "invalid argc");
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::shared_ptr<StartupTaskManager> startupTaskManager = nullptr;
    int32_t result = RunStartupTask(env, info, startupTaskManager);
    if (result != ERR_OK) {
        bool hasPendingException = false;
        napi_is_exception_pending(env, &hasPendingException);
        if (!hasPendingException) {
            // keep any pending original exception (it propagates to js); only throw
            // when nothing else will surface the failure
            AbilityRuntimeErrorUtil::Throw(env, result, StartupUtils::GetErrorMessage(result));
        }
        return CreateJsUndefined(env);
    }
    napi_value promise = nullptr;
    napi_deferred nativeDeferred = nullptr;
    napi_status promiseStatus = napi_create_promise(env, &nativeDeferred, &promise);
    if (promiseStatus != napi_ok || promise == nullptr || nativeDeferred == nullptr) {
        bool hasPendingException = false;
        napi_is_exception_pending(env, &hasPendingException);
        if (!hasPendingException) {
            // engine-level failure without a pending original exception: the only signal
            // is this throw; otherwise the original error propagates to js as is
            TAG_LOGE(AAFwkTag::STARTUP, "OnRun: create promise failed, status:%{public}d, err:%{public}d",
                static_cast<int32_t>(promiseStatus), static_cast<int32_t>(ERR_STARTUP_INTERNAL_ERROR));
            AbilityRuntimeErrorUtil::Throw(env, ERR_STARTUP_INTERNAL_ERROR,
                StartupUtils::GetErrorMessage(ERR_STARTUP_INTERNAL_ERROR));
        }
        return CreateJsUndefined(env);
    }
    auto callback = std::make_shared<OnCompletedCallback>(
        [env, nativeDeferred](const std::shared_ptr<StartupTaskResult> &result) {
            HandleScope handleScope(env);
            if (result == nullptr || result->GetResultCode() != ERR_OK) {
                napi_value error = JsStartupConfig::BuildResult(env, result);
                napi_reject_deferred(env, nativeDeferred, error);
                return;
            }
            napi_value resolution = JsStartupConfig::BuildResult(env, result);
            napi_resolve_deferred(env, nativeDeferred, resolution);
            return;
        });
    const auto timeoutCallback = []() {
        auto startupManager = DelayedSingleton<StartupManager>::GetInstance();
        if (startupManager == nullptr) {
            TAG_LOGE(AAFwkTag::STARTUP, "null startupManager");
            return;
        }
        AAFwk::EventInfo eventInfo;
        eventInfo.errCode = ERR_STARTUP_TIMEOUT;
        eventInfo.errMsg = "Manual task timeout.";
        eventInfo.bundleName = startupManager->GetBundleName();
        eventInfo.appIndex = startupManager->GetAppIndex();
        eventInfo.userId = startupManager->GetUid() / AppExecFwk::Constants::BASE_USER_RANGE;
        AAFwk::EventReport::SendAppStartupErrorEvent(
            AAFwk::EventName::APP_STARTUP_ERROR, HISYSEVENT_FAULT, eventInfo);
    };
    startupTaskManager->SetTimeoutCallback(timeoutCallback);
    result = startupTaskManager->Run(callback);
    if (result != ERR_OK) {
        if (!callback->IsCalled()) {
            AbilityRuntimeErrorUtil::Throw(env, result, StartupUtils::GetErrorMessage(result));
            return CreateJsUndefined(env);
        }
    }
    return promise;
}

napi_value JsStartupManager::OnRemoveAllResult(napi_env env, NapiCallbackInfo &info)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    DelayedSingleton<StartupManager>::GetInstance()->RemoveAllResult();
    return CreateJsUndefined(env);
}

napi_value JsStartupManager::OnGetResult(napi_env env, NapiCallbackInfo &info)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    if (info.argc < ARGC_ONE) {
        TAG_LOGE(AAFwkTag::STARTUP, "invalid argc");
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::string startupTask;
    if (!ConvertFromJsValue(env, info.argv[INDEX_ZERO], startupTask)) {
        TAG_LOGE(AAFwkTag::STARTUP, "convert failed");
        ThrowInvalidParamError(env, "Parameter error: Failed to convert startupTask, must be a string.");
        return CreateJsUndefined(env);
    }

    std::shared_ptr<StartupTaskResult> result;
    int32_t res = DelayedSingleton<StartupManager>::GetInstance()->GetResult(startupTask, result);
    if (res != ERR_OK || result == nullptr || result->GetResultCode() != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "get %{public}s result failed", startupTask.c_str());
        ThrowInvalidParamError(env, "Parameter error: Failed to get result.");
        return CreateJsUndefined(env);
    }
    if (result->GetResultType() != StartupTaskResult::ResultType::JS &&
        result->GetResultType() != StartupTaskResult::ResultType::ETS) {
        TAG_LOGE(AAFwkTag::STARTUP, "invalid result type: %{public}s", startupTask.c_str());
        return CreateJsUndefined(env);
    }
    std::shared_ptr<JsStartupTaskResult> jsResult = std::static_pointer_cast<JsStartupTaskResult>(result);
    if (jsResult == nullptr) {
        TAG_LOGE(AAFwkTag::STARTUP, "null jsResult: %{public}s", startupTask.c_str());
        ThrowInvalidParamError(env, "Parameter error: Failed to convert to js result.");
        return CreateJsUndefined(env);
    }
    std::shared_ptr<NativeReference> jsResultRef = jsResult->GetJsStartupResultRef();
    if (jsResultRef == nullptr) {
        return CreateJsUndefined(env);
    }
    return jsResultRef->GetNapiValue();
}

napi_value JsStartupManager::OnIsInitialized(napi_env env, NapiCallbackInfo &info)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    if (info.argc < ARGC_ONE) {
        TAG_LOGE(AAFwkTag::STARTUP, "invalid argc");
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::string startupTask;
    if (!ConvertFromJsValue(env, info.argv[INDEX_ZERO], startupTask)) {
        TAG_LOGE(AAFwkTag::STARTUP, "convert failed");
        ThrowInvalidParamError(env, "Parameter error: Failed to convert startupTask,"
            "must be a string or startupTask name is not matched.");
        return CreateJsUndefined(env);
    }

    bool isInitialized = false;
    int32_t res = DelayedSingleton<StartupManager>::GetInstance()->IsInitialized(startupTask, isInitialized);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "get %{public}s if initialized failed:%{public}d", startupTask.c_str(), res);
        ThrowInvalidParamError(env, "Parameter error: Startup manager not initialized.");
        return CreateJsUndefined(env);
    }
    return CreateJsValue(env, isInitialized);
}

napi_value JsStartupManager::OnRemoveResult(napi_env env, NapiCallbackInfo &info)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    if (info.argc < ARGC_ONE) {
        TAG_LOGE(AAFwkTag::STARTUP, "invalid argc");
        ThrowTooFewParametersError(env);
        return CreateJsUndefined(env);
    }
    std::string startupTask;
    if (!ConvertFromJsValue(env, info.argv[INDEX_ZERO], startupTask)) {
        TAG_LOGE(AAFwkTag::STARTUP, "convert failed");
        ThrowInvalidParamError(env, "Parameter error: Failed to convert startupTask,"
            "must be a string or startupTask name is not matched.");
        return CreateJsUndefined(env);
    }

    int32_t res = DelayedSingleton<StartupManager>::GetInstance()->RemoveResult(startupTask);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "remove %{public}s result failed:%{public}d", startupTask.c_str(), res);
        ThrowInvalidParamError(env, "Parameter error: Failed to remove result.");
        return CreateJsUndefined(env);
    }
    return CreateJsUndefined(env);
}

napi_value JsStartupManagerInit(napi_env env, napi_value exportObj)
{
    TAG_LOGD(AAFwkTag::STARTUP, "called");
    if (env == nullptr || exportObj == nullptr) {
        TAG_LOGE(AAFwkTag::STARTUP, "null env or exportObj");
        return nullptr;
    }

    auto jsStartupManager = std::make_unique<JsStartupManager>();
    napi_wrap(env, exportObj, jsStartupManager.release(), JsStartupManager::Finalizer, nullptr, nullptr);

    const char *moduleName = "JsStartupManager";
    BindNativeFunction(env, exportObj, "run", moduleName, JsStartupManager::Run);
    BindNativeFunction(env, exportObj, "removeAllStartupTaskResults", moduleName, JsStartupManager::RemoveAllResult);
    BindNativeFunction(env, exportObj, "getStartupTaskResult", moduleName, JsStartupManager::GetResult);
    BindNativeFunction(env, exportObj, "isStartupTaskInitialized", moduleName, JsStartupManager::IsInitialized);
    BindNativeFunction(env, exportObj, "removeStartupTaskResult", moduleName, JsStartupManager::RemoveResult);
    return CreateJsUndefined(env);
}

int32_t JsStartupManager::GetDependencies(napi_env env, napi_value value, std::vector<std::string> &dependencies)
{
    bool isArray;
    napi_is_array(env, value, &isArray);
    if (!isArray) {
        TAG_LOGE(AAFwkTag::STARTUP, "value not array");
        ThrowInvalidParamError(env, "Parameter error: StartupTasks must be a Array.");
        return ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER;
    }

    uint32_t arrayLength = 0;
    napi_get_array_length(env, value, &arrayLength);

    for (size_t i = 0; i < arrayLength; i++) {
        napi_value napiDep;
        napi_get_element(env, value, i, &napiDep);

        napi_valuetype valueType = napi_undefined;
        napi_typeof(env, napiDep, &valueType);
        if (valueType != napi_string) {
            TAG_LOGE(AAFwkTag::STARTUP, "element not string");
            ThrowInvalidParamError(env, "Parameter error: StartupTasks element must be a string.");
            return ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER;
        }

        std::string startupTask;
        if (!ConvertFromJsValue(env, napiDep, startupTask)) {
            TAG_LOGE(AAFwkTag::STARTUP, "convert failed");
            ThrowInvalidParamError(env, "Parameter error: Convert startupTask name failed. Please check it.");
            return ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER;
        }
        dependencies.push_back(startupTask);
    }
    return ERR_OK;
}

int32_t JsStartupManager::GetConfig(napi_env env, napi_value value, std::shared_ptr<StartupConfig> &config)
{
    std::shared_ptr<JsStartupConfig> startupConfig = std::make_shared<JsStartupConfig>(env);
    if (startupConfig == nullptr) {
        TAG_LOGE(AAFwkTag::STARTUP, "null startupConfig");
        return ERR_STARTUP_INTERNAL_ERROR;
    }
    if (startupConfig->Init(value) != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "init config failed");
        bool hasPendingException = false;
        napi_is_exception_pending(env, &hasPendingException);
        if (!hasPendingException) {
            // no original exception pending: report the parameter error; otherwise the
            // original error (e.g. from a throwing getter) propagates to js as is
            ThrowInvalidParamError(env, "Parameter error: Failed to init config, must be a StartupConfig.");
        }
        return ERR_STARTUP_INVALID_VALUE;
    }
    config = startupConfig;
    return ERR_OK;
}

int32_t JsStartupManager::GetAbilityStageContextRef(napi_env env, napi_value value,
    std::shared_ptr<NativeReference> &context)
{
    if (value == nullptr || env == nullptr) {
        TAG_LOGE(AAFwkTag::STARTUP, "null env or value");
        return ERR_STARTUP_INTERNAL_ERROR;
    }
    napi_ref resultRef = nullptr;
    napi_create_reference(env, value, 1, &resultRef);
    context = std::unique_ptr<NativeReference>(reinterpret_cast<NativeReference*>(resultRef));
    return ERR_OK;
}

int32_t JsStartupManager::RunStartupTask(napi_env env, NapiCallbackInfo &info,
    std::shared_ptr<StartupTaskManager> &startupTaskManager)
{
    std::vector<std::string> dependencies;
    if (GetDependencies(env, info.argv[INDEX_ZERO], dependencies) != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "get dependencies failed");
        return ERR_STARTUP_INVALID_VALUE;
    }
    std::shared_ptr<StartupConfig> config;
    if (info.argc >= ARGC_TWO) {
        const int32_t configArgIndex = info.argc == ARGC_TWO ? INDEX_ONE : INDEX_TWO;
        int32_t result = GetConfig(env, info.argv[configArgIndex], config);
        if (result != ERR_OK) {
            TAG_LOGE(AAFwkTag::STARTUP, "failed to get config: %{public}d", result);
            return result;
        }
    }
    bool supportFeatureModule = info.argc >= ARGC_THREE;
    int32_t result = DelayedSingleton<StartupManager>::GetInstance()->BuildAppStartupTaskManager(dependencies,
        startupTaskManager, supportFeatureModule);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "build manager failed: %{public}d", result);
        return result;
    }
    if (startupTaskManager == nullptr) {
        TAG_LOGE(AAFwkTag::STARTUP, "null startupTaskMgr");
        return ERR_STARTUP_INTERNAL_ERROR;
    }
    if (info.argc >= ARGC_THREE) {
        std::shared_ptr<NativeReference> context;
        result = GetAbilityStageContextRef(env, info.argv[ARGC_ONE], context);
        if (result != ERR_OK) {
            return result;
        }
        if (context == nullptr) {
            TAG_LOGE(AAFwkTag::STARTUP, "null context");
            return ERR_STARTUP_INTERNAL_ERROR;
        }
        startupTaskManager->UpdateStartupTaskContextRef(context, true);
    }

    result = startupTaskManager->Prepare();
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::STARTUP, "prepare startup failed: %{public}d", result);
        return result;
    }
    if (config != nullptr) {
        startupTaskManager->SetConfig(config);
    }
    return ERR_OK;
}
} // namespace AbilityRuntime
} // namespace OHOS
