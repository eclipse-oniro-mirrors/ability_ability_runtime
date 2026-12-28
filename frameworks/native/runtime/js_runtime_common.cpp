/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "js_runtime_common.h"

#include "connect_server_manager.h"
#include "hilog_tag_wrapper.h"
#include "js_environment.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr char ARK_DEBUGGER_LIB_PATH[] = "libark_inspector.z.so";
}
JsRuntimeCommon& JsRuntimeCommon::GetInstance()
{
    static JsRuntimeCommon JsRuntimeCommon;
    return JsRuntimeCommon;
}

JsRuntimeCommon::JsRuntimeCommon() {}

JsRuntimeCommon::~JsRuntimeCommon() {}

bool JsRuntimeCommon::IsDebugMode()
{
    return debugMode_.load();
}

bool JsRuntimeCommon::IsDebugApp()
{
    return debugApp_.load();
}

bool JsRuntimeCommon::IsNativeStart()
{
    return nativeStart_.load();
}

void JsRuntimeCommon::SetDebugMode(bool isDebugMode)
{
    debugMode_.store(isDebugMode);
}

void JsRuntimeCommon::SetDebugApp(bool isDebugApp)
{
    debugApp_.store(isDebugApp);
}

void JsRuntimeCommon::SetNativeStart(bool isNativeStart)
{
    nativeStart_.store(isNativeStart);
}

void JsRuntimeCommon::StartDebuggerModule(bool isDebugApp, bool isNativeStart)
{
    debugMode_.store(true);
    debugApp_.store(isDebugApp);
    nativeStart_.store(isNativeStart);
}

napi_status JsRuntimeCommon::StartDebugMode(NativeEngine* nativeEngine, const std::string& threadName)
{
    if (nativeEngine == nullptr) {
        TAG_LOGE(AAFwkTag::JSRUNTIME, "null nativeEngine");
        return napi_status::napi_invalid_arg;
    }
    auto arkNativeEngine = static_cast<NativeEngine*>(nativeEngine);
    auto instanceId = panda::DFXJSNApi::GetCurrentThreadId();
    TAG_LOGI(AAFwkTag::JSRUNTIME, "mode:%{public}d, app:%{public}d, id:%{public}d",
        IsDebugMode(), IsDebugApp(), instanceId);
    std::string instanceName = threadName + "_" + std::to_string(instanceId);
    // Step 1: register the instance map entry first, WITHOUT notifying the IDE.
    // Return value keeps AddInstance semantics: newly added AND IDE connected.
    bool willNotify = ConnectServerManager::Get().StoreInstanceForDebug(instanceId, instanceId, instanceName);
    bool isAddInstance = willNotify;
    if (IsNativeStart()) {
        TAG_LOGW(AAFwkTag::JSRUNTIME, "native start, skip addInstance");
        isAddInstance = false;
    }
    auto postTask = [nativeEngine](std::function<void()>&& callback) {
        nativeEngine->CallDebuggerPostTaskFunc(std::move(callback));
    };
    panda::JSNApi::DebugOption debugOption = {ARK_DEBUGGER_LIB_PATH, isAddInstance};
    auto vm = const_cast<EcmaVM*>(arkNativeEngine->GetEcmaVm());
    // Step 2: initialize the debugger (AddJsDebuggerManager / library handle / ProtocolHandler)
    // BEFORE the addInstance message leaves this process, so that an IDE connection triggered
    // by that message always finds the debugger ready.
    ConnectServerManager::Get().StoreDebuggerInfo(
        instanceId, reinterpret_cast<void*>(vm), debugOption, postTask, IsDebugApp());
    // Step 3: notify the IDE only after the debugger is ready. If the message could not be
    // sent (e.g. IDE disconnected in the window, or connect server unavailable), downgrade
    // the break flag so this thread will not wait forever in WaitForDebugger for an IDE
    // that never learned about this instance.
    if (willNotify) {
        if (!ConnectServerManager::Get().NotifyInstanceAdded(instanceId, instanceId, instanceName)) {
            debugOption.isDebugMode = false;
        }
    }
    // Step 4: NotifyDebugMode is an idempotent re-registration; when isAddInstance is true it
    // ends with WaitForDebugger, which blocks this thread until the IDE resumes it — safe
    // because the addInstance message was already sent in step 3.
    panda::JSNApi::NotifyDebugMode(instanceId, vm, debugOption, instanceId, postTask, IsDebugApp());
    return napi_status::napi_ok;
}

napi_status JsRuntimeCommon::StopDebugMode(NativeEngine* nativeEngine)
{
    if (nativeEngine == nullptr) {
        TAG_LOGE(AAFwkTag::JSRUNTIME, "null nativeEngine");
        return napi_status::napi_invalid_arg;
    }
    auto instanceId = panda::DFXJSNApi::GetCurrentThreadId();
    TAG_LOGI(AAFwkTag::JSRUNTIME, "stop id:%{public}d", instanceId);
    ConnectServerManager::Get().RemoveInstance(instanceId);
    auto arkNativeEngine = static_cast<NativeEngine*>(nativeEngine);
    auto vm = const_cast<EcmaVM*>(arkNativeEngine->GetEcmaVm());
    panda::JSNApi::StopDebugger(vm);
    return napi_status::napi_ok;
}
} // namespace AbilityRuntime
} // namespace OHOS
