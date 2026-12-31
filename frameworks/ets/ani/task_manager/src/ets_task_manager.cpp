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

#include "ets_task_manager.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "ability_business_error.h"
#include "ability_context.h"
#include "ability_manager_errors.h"
#include "agent_extension_context.h"
#include "ani_base_context.h"
#include "ani_common_util.h"
#include "errors.h"
#include "ets_error_utils.h"
#include "hilog_tag_wrapper.h"
#include "ui_extension_context.h"
#include "appmgr/app_mgr_client.h"
#include "appmgr/agent_task_options.h"
#include "singleton.h"

namespace OHOS {
namespace TaskManagerEts {
namespace {
constexpr const char *TASK_MANAGER_SPACE_NAME = "@ohos.app.agent.taskManager.taskManager";

constexpr size_t TASK_ID_MIN_LEN = 1;
constexpr size_t TASK_ID_MAX_LEN = 256;
constexpr size_t TASK_TITLE_MAX_LEN = 256;
constexpr size_t TASK_DESCRIPTION_MAX_LEN = 1024;
constexpr size_t NATIVE_FUNCTION_COUNT = 5;

bool ConvertTaskId(ani_env *env, ani_string aniTaskId, std::string &taskId)
{
    if (!AppExecFwk::GetStdString(env, aniTaskId, taskId)) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "convert taskId failed");
        return false;
    }
    if (taskId.size() < TASK_ID_MIN_LEN || taskId.size() > TASK_ID_MAX_LEN) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "invalid taskId length: %{public}zu", taskId.size());
        return false;
    }
    return true;
}

// Same rule as the service-side IsAgentTaskTextValid (task_mgr/common.h); the NAPI
// layer carries its own copy too. maxLen bounds Unicode code points, counted as
// UTF-8 lead bytes; control characters are rejected because task text is logged
// verbatim.
bool IsAgentTaskTextValid(const std::string &text, size_t maxLen)
{
    if (text.size() > maxLen * 4) { // no valid code point is wider than 4 bytes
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

// Same gate as the NAPI layer: only a UIAbilityContext, UIExtensionContext or
// AgentExtensionContext is accepted. The context is not read beyond this check;
// the service attributes the task by caller identity.
bool IsAgentTaskContextValid(ani_env *env, ani_object aniContext)
{
    auto context = AbilityRuntime::GetStageModeContext(env, aniContext);
    if (context == nullptr) {
        return false;
    }
    return AbilityRuntime::Context::ConvertTo<AbilityRuntime::AbilityContext>(context) != nullptr ||
        AbilityRuntime::Context::ConvertTo<AbilityRuntime::UIExtensionContext>(context) != nullptr ||
        AbilityRuntime::Context::ConvertTo<AgentRuntime::AgentExtensionContext>(context) != nullptr;
}

// Reads the optional description of the createAgentTask options bag: an absent or
// undefined slot leaves the description empty.
bool ParseDescription(ani_env *env, ani_object options, std::string &description)
{
    return !AppExecFwk::IsExistsProperty(env, options, "description") ||
        AppExecFwk::GetStringProperty(env, options, "description", description);
}

// Parses the taskOptions object: timeout is optional and stays 0 = unspecified
// when absent. GetIntPropertyObject (ref + toInt) is the house pattern for
// optional numeric fields (cf. StartOptions flags); the int typing is
// compile-time enforced in static mode, only the range can still be violated.
bool ParseTaskOptions(ani_env *env, ani_object taskOptions, AppExecFwk::AgentTaskOptions &options)
{
    ani_int timeoutValue = 0;
    if (!AppExecFwk::GetIntPropertyObject(env, taskOptions, "timeout", timeoutValue)) {
        return true; // timeout absent: options.timeout stays 0, the system parameter window applies
    }
    if (timeoutValue < AppExecFwk::TASK_TIMEOUT_MIN_SECONDS ||
        timeoutValue > AppExecFwk::TASK_TIMEOUT_MAX_SECONDS) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "invalid timeout: %{public}d", timeoutValue);
        return false;
    }
    options.timeout = timeoutValue;
    return true;
}

void CallbackInvalidParam(ani_env *env, ani_object callback)
{
    AppExecFwk::AsyncCallback(env, callback,
        AbilityRuntime::EtsErrorUtil::CreateError(env,
            AbilityRuntime::AbilityErrorCode::ERROR_CODE_INVALID_PARAM), nullptr);
}

// Shared body of the id-only entry points (finishTask / startAgentTask /
// finishAgentTask): they differ only in the AppMgrClient method invoked.
void CallTaskMethod(ani_env *env, ani_string aniTaskId, ani_object callback, const char *name,
    int32_t (AppExecFwk::AppMgrClient::*method)(const std::string &))
{
    std::string taskId;
    if (!ConvertTaskId(env, aniTaskId, taskId)) {
        CallbackInvalidParam(env, callback);
        return;
    }
    auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
    if (appMgrClient == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "app mgr client is null");
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, AAFwk::INNER_ERR), nullptr);
        return;
    }
    int32_t ret = (appMgrClient.get()->*method)(taskId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "%{public}s failed: %{public}d", name, ret);
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ret), nullptr);
        return;
    }
    AppExecFwk::AsyncCallback(env, callback, AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ERR_OK),
        nullptr);
}
} // namespace

class EtsTaskManager final {
public:
    EtsTaskManager() = delete;
    ~EtsTaskManager() = delete;

    static void NativeStartTask(ani_env *env, ani_string aniTaskId, ani_object callback, ani_object taskOptions);

    static void NativeFinishTask(ani_env *env, ani_string aniTaskId, ani_object callback);

    static void NativeCreateAgentTask(ani_env *env, ani_object aniContext, ani_string aniTitle, ani_object callback,
        ani_object options);

    static void NativeStartAgentTask(ani_env *env, ani_string aniTaskId, ani_object callback);

    static void NativeFinishAgentTask(ani_env *env, ani_string aniTaskId, ani_object callback);
};

void EtsTaskManager::NativeStartTask(ani_env *env, ani_string aniTaskId, ani_object callback, ani_object taskOptions)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "called");
    if (env == nullptr || callback == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env or callback is null");
        return;
    }
    std::string taskId;
    AppExecFwk::AgentTaskOptions parsedOptions;
    ani_boolean isTaskOptionsUndefined = false;
    ani_status status = env->Reference_IsUndefined(taskOptions, &isTaskOptionsUndefined);
    if (status != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "Reference_IsUndefined status: %{public}d", status);
        CallbackInvalidParam(env, callback);
        return;
    }
    if (!ConvertTaskId(env, aniTaskId, taskId) ||
        (!isTaskOptionsUndefined && !ParseTaskOptions(env, taskOptions, parsedOptions))) {
        TAG_LOGW(AAFwkTag::ETSRUNTIME, "invalid startTask params");
        CallbackInvalidParam(env, callback);
        return;
    }
    auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
    if (appMgrClient == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "app mgr client is null");
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, AAFwk::INNER_ERR), nullptr);
        return;
    }
    int32_t ret = appMgrClient->StartTask(taskId, parsedOptions);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "startTask failed: %{public}d", ret);
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ret), nullptr);
        return;
    }
    AppExecFwk::AsyncCallback(env, callback, AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ERR_OK),
        nullptr);
}

void EtsTaskManager::NativeFinishTask(ani_env *env, ani_string aniTaskId, ani_object callback)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "called");
    if (env == nullptr || callback == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env or callback is null");
        return;
    }
    CallTaskMethod(env, aniTaskId, callback, "finishTask", &AppExecFwk::AppMgrClient::FinishTask);
}

void EtsTaskManager::NativeStartAgentTask(ani_env *env, ani_string aniTaskId, ani_object callback)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "called");
    if (env == nullptr || callback == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env or callback is null");
        return;
    }
    CallTaskMethod(env, aniTaskId, callback, "startAgentTask", &AppExecFwk::AppMgrClient::StartAgentTask);
}

void EtsTaskManager::NativeFinishAgentTask(ani_env *env, ani_string aniTaskId, ani_object callback)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "called");
    if (env == nullptr || callback == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env or callback is null");
        return;
    }
    CallTaskMethod(env, aniTaskId, callback, "finishAgentTask", &AppExecFwk::AppMgrClient::FinishAgentTask);
}

void EtsTaskManager::NativeCreateAgentTask(ani_env *env, ani_object aniContext, ani_string aniTitle,
    ani_object callback, ani_object options)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "called");
    if (env == nullptr || callback == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env or callback is null");
        return;
    }
    std::string title;
    std::string description;
    ani_boolean isOptionsUndefined = false;
    ani_status status = env->Reference_IsUndefined(options, &isOptionsUndefined);
    if (status != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "Reference_IsUndefined status: %{public}d", status);
        CallbackInvalidParam(env, callback);
        return;
    }
    if (!IsAgentTaskContextValid(env, aniContext) || !AppExecFwk::GetStdString(env, aniTitle, title) ||
        title.empty() || !IsAgentTaskTextValid(title, TASK_TITLE_MAX_LEN) ||
        (!isOptionsUndefined && !ParseDescription(env, options, description)) ||
        !IsAgentTaskTextValid(description, TASK_DESCRIPTION_MAX_LEN)) {
        TAG_LOGW(AAFwkTag::ETSRUNTIME, "invalid createAgentTask params");
        CallbackInvalidParam(env, callback);
        return;
    }
    auto appMgrClient = DelayedSingleton<AppExecFwk::AppMgrClient>::GetInstance();
    if (appMgrClient == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "app mgr client is null");
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, AAFwk::INNER_ERR), nullptr);
        return;
    }
    std::string localId;
    int32_t ret = appMgrClient->CreateAgentTask(title, description, localId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "createAgentTask failed: %{public}d", ret);
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ret), nullptr);
        return;
    }
    ani_string aniLocalId = AppExecFwk::GetAniString(env, localId);
    if (aniLocalId == nullptr) {
        // Reclaim the orphaned SUBMITTED record: without a localId the caller cannot
        // bind an AgentTask, so the ticket would otherwise leak.
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "createAgentTask localId string alloc failed, reclaiming");
        appMgrClient->FinishAgentTask(localId);
        AppExecFwk::AsyncCallback(env, callback,
            AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, AAFwk::INNER_ERR), nullptr);
        return;
    }
    // The generated localId rides back as the callback result; the caller wraps it
    // into the AgentTask context, so no managed object is built on this side.
    AppExecFwk::AsyncCallback(env, callback, AbilityRuntime::EtsErrorUtil::CreateErrorByNativeErr(env, ERR_OK),
        reinterpret_cast<ani_object>(aniLocalId));
}

void EtsTaskManagerRegistryInit(ani_env *env)
{
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "call");
    if (env == nullptr) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "env is null");
        return;
    }
    ani_status status = env->ResetError();
    if (status != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "ResetError failed status : %{public}d", status);
    }
    ani_namespace ns;
    status = env->FindNamespace(TASK_MANAGER_SPACE_NAME, &ns);
    if (status != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "FindNamespace taskManager failed status : %{public}d", status);
        return;
    }
    std::array<ani_native_function, NATIVE_FUNCTION_COUNT> kitFunctions = {
        ani_native_function{ "nativeStartTask", nullptr,
            reinterpret_cast<void *>(EtsTaskManager::NativeStartTask) },
        ani_native_function{ "nativeFinishTask", nullptr,
            reinterpret_cast<void *>(EtsTaskManager::NativeFinishTask) },
        ani_native_function{ "nativeCreateAgentTask", nullptr,
            reinterpret_cast<void *>(EtsTaskManager::NativeCreateAgentTask) },
        ani_native_function{ "nativeStartAgentTask", nullptr,
            reinterpret_cast<void *>(EtsTaskManager::NativeStartAgentTask) },
        ani_native_function{ "nativeFinishAgentTask", nullptr,
            reinterpret_cast<void *>(EtsTaskManager::NativeFinishAgentTask) },
    };
    status = env->Namespace_BindNativeFunctions(ns, kitFunctions.data(), kitFunctions.size());
    if (status != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "Namespace_BindNativeFunctions failed status : %{public}d", status);
    }
    if (env->ResetError() != ANI_OK) {
        TAG_LOGE(AAFwkTag::ETSRUNTIME, "ResetError failed");
    }
    TAG_LOGD(AAFwkTag::ETSRUNTIME, "end");
}
} // namespace TaskManagerEts
} // namespace OHOS

extern "C" {
ANI_EXPORT ani_status ANI_Constructor(ani_vm *vm, uint32_t *result)
{
    if (vm == nullptr || result == nullptr) {
        return ANI_INVALID_ARGS;
    }
    ani_env *env = nullptr;
    ani_status status = vm->GetEnv(ANI_VERSION_1, &env);
    if (status != ANI_OK) {
        return ANI_NOT_FOUND;
    }
    OHOS::TaskManagerEts::EtsTaskManagerRegistryInit(env);
    *result = ANI_VERSION_1;
    return ANI_OK;
}
} // extern "C"
