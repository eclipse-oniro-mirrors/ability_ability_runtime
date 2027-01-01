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

#include "ets_launch_service_manager.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <unistd.h>

#include "ability_business_error.h"
#include "ability_manager_errors.h"
#include "ani_common_util.h"
#include "ani_enum_convert.h"
#include "daemon_service_manager_client.h"
#include "errors.h"
#include "ets_error_utils.h"
#include "ani_task.h"
#include "event_handler.h"
#include "hilog_tag_wrapper.h"
#include "launch_service_connection.h"
#include "launch_service_connection_manager.h"
#include "launch_service_info.h"
#include "remote_object_taihe_ani.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr const char *MANAGER_NAMESPACE = "@ohos.app.ability.launchServiceManager.launchServiceManager";
constexpr const char *DESCRIPTOR_CLASS = "application.LaunchServiceDescriptor.LaunchServiceDescriptorInner";
constexpr const char *INFORMATION_CLASS = "application.LaunchServiceInformation.LaunchServiceInformationInner";
constexpr const char *OBSERVER_CLASS = "application.LaunchServiceObserver.LaunchServiceObserver";
constexpr const char *CALLBACK_CLASS = "application.LaunchServiceConnectCallback.LaunchServiceConnectCallback";
constexpr const char *STATE_DATA_CLASS = "application.LaunchServiceStateData.LaunchServiceStateDataInner";
constexpr const char *PROCESS_STATE_DATA_CLASS =
    "application.LaunchServiceProcessStateData.LaunchServiceProcessStateDataInner";
constexpr const char *SERVICE_STATE_ENUM =
    "@ohos.app.ability.launchServiceManager.launchServiceManager.LaunchServiceState";
constexpr const char *PROCESS_STATE_ENUM =
    "@ohos.app.ability.launchServiceManager.launchServiceManager.LaunchServiceProcessState";
constexpr const char *SERVICE_TYPE_ENUM =
    "@ohos.app.ability.launchServiceManager.launchServiceManager.LaunchServiceType";
constexpr int32_t CONNECTION_ERROR = 16000050;
constexpr int32_t ARGC_ONE = 1;
constexpr int32_t ARGC_TWO = 2;
constexpr const char *REGISTER_DAEMON_PERMISSION = "ohos.permission.REGISTER_DAEMON_SERVICE";
constexpr const char *USE_DAEMON_PERMISSION = "ohos.permission.USE_DAEMON_SERVICE";
constexpr const char *MANAGE_DAEMON_PERMISSION = "ohos.permission.MANAGE_DAEMON_SERVICE";
constexpr const char *SET_ENABLE_SIGNATURE =
    "C{std.core.String}iizC{escompat.Uint8Array}C{utils.AbilityUtils.AsyncCallbackWrapper}:";
constexpr const char *DESCRIPTOR_CALL_SIGNATURE =
    "C{application.LaunchServiceDescriptor.LaunchServiceDescriptor}"
    "C{utils.AbilityUtils.AsyncCallbackWrapper}:";
constexpr const char *CONNECT_SERVICE_SIGNATURE =
    "C{application.LaunchServiceDescriptor.LaunchServiceDescriptor}"
    "C{application.LaunchServiceConnectCallback.LaunchServiceConnectCallback}:i";
constexpr const char *DISCONNECT_SERVICE_SIGNATURE = "iC{utils.AbilityUtils.AsyncCallbackWrapper}:";
std::atomic<uint32_t> g_nextObserverId{0};

bool GetUint8Array(ani_env *env, ani_object array, std::vector<uint8_t> &result)
{
    ani_ref buffer = nullptr;
    ani_int byteLength = 0;
    ani_int byteOffset = 0;
    if (env->Object_GetFieldByName_Ref(array, "buffer", &buffer) != ANI_OK || buffer == nullptr ||
        env->Object_GetFieldByName_Int(array, "byteLengthInt", &byteLength) != ANI_OK ||
        env->Object_GetFieldByName_Int(array, "byteOffsetInt", &byteOffset) != ANI_OK || byteLength < 0 ||
        byteOffset < 0) {
        return false;
    }
    void *data = nullptr;
    size_t bufferLength = 0;
    if (env->ArrayBuffer_GetInfo(static_cast<ani_arraybuffer>(buffer), &data, &bufferLength) != ANI_OK) {
        return false;
    }
    const size_t length = static_cast<size_t>(byteLength);
    const size_t offset = static_cast<size_t>(byteOffset);
    if (offset > bufferLength || length > bufferLength - offset || (length > 0 && data == nullptr)) {
        return false;
    }
    if (length == 0) {
        result.clear();
        return true;
    }
    auto *bytes = static_cast<uint8_t *>(data) + offset;
    result.assign(bytes, bytes + length);
    return true;
}

ani_object NewObject(ani_env *env, const char *className)
{
    ani_class cls = nullptr;
    ani_method ctor = nullptr;
    ani_object object = nullptr;
    if (env->FindClass(className, &cls) != ANI_OK || cls == nullptr ||
        env->Class_FindMethod(cls, "<ctor>", ":", &ctor) != ANI_OK || ctor == nullptr ||
        env->Object_New(cls, ctor, &object) != ANI_OK) {
        return nullptr;
    }
    return object;
}

bool GetOptionalInt(ani_env *env, ani_object object, const char *name, int32_t &value)
{
    ani_ref ref = nullptr;
    ani_boolean isUndefined = false;
    if (env->Object_GetPropertyByName_Ref(object, name, &ref) != ANI_OK ||
        env->Reference_IsUndefined(ref, &isUndefined) != ANI_OK) {
        return false;
    }
    return isUndefined || AppExecFwk::GetIntPropertyObject(env, object, name, value);
}

bool UnwrapDescriptor(ani_env *env, ani_object object, LaunchServiceDescriptor &descriptor)
{
    return object != nullptr &&
        AppExecFwk::GetStringProperty(env, object, "bundleName", descriptor.bundleName) &&
        AppExecFwk::GetStringProperty(env, object, "moduleName", descriptor.moduleName) &&
        AppExecFwk::GetStringProperty(env, object, "serviceName", descriptor.serviceName) &&
        GetOptionalInt(env, object, "userId", descriptor.userId) &&
        GetOptionalInt(env, object, "appIndex", descriptor.appIndex);
}

ani_boolean CheckToken(ani_env *env, ani_object token)
{
    std::vector<uint8_t> bytes;
    if (GetUint8Array(env, token, bytes)) {
        return ANI_TRUE;
    }
    // Let the ETS caller create the parameter error instead of propagating a conversion exception.
    if (env->ResetError() != ANI_OK) {
        TAG_LOGE(AAFwkTag::ANI, "reset token conversion error failed");
    }
    return ANI_FALSE;
}

ani_object CreateDescriptor(ani_env *env, const LaunchServiceDescriptor &descriptor)
{
    ani_object object = NewObject(env, DESCRIPTOR_CLASS);
    if (object == nullptr ||
        env->Object_SetPropertyByName_Ref(object, "bundleName", AppExecFwk::GetAniString(env, descriptor.bundleName)) !=
        ANI_OK ||
        env->Object_SetPropertyByName_Ref(object, "moduleName", AppExecFwk::GetAniString(env, descriptor.moduleName)) !=
        ANI_OK ||
        env->Object_SetPropertyByName_Ref(
            object, "serviceName", AppExecFwk::GetAniString(env, descriptor.serviceName)) != ANI_OK) {
        return nullptr;
    }
    if (!AppExecFwk::SetIntPropertyObject(env, object, "userId", descriptor.userId)) {
        return nullptr;
    }
    if (!AppExecFwk::SetIntPropertyObject(env, object, "appIndex", descriptor.appIndex)) {
        return nullptr;
    }
    return object;
}

bool SetStateProperty(ani_env *env, ani_object object, const char *enumName, int32_t state)
{
    ani_enum_item stateItem{};
    if (!AAFwk::AniEnumConvertUtil::EnumConvert_NativeToEts(env, enumName, state, stateItem)) {
        return false;
    }
    return env->Object_SetPropertyByName_Ref(object, "state", stateItem) == ANI_OK;
}

bool SetTypeProperty(ani_env *env, ani_object object, int32_t type)
{
    ani_enum_item typeItem{};
    if (!AAFwk::AniEnumConvertUtil::EnumConvert_NativeToEts(env, SERVICE_TYPE_ENUM, type, typeItem)) {
        return false;
    }
    return env->Object_SetPropertyByName_Ref(object, "type", typeItem) == ANI_OK;
}

ani_object CreateInformation(ani_env *env, const LaunchServiceInformation &information)
{
    ani_object object = NewObject(env, INFORMATION_CLASS);
    ani_object descriptor = CreateDescriptor(env, information.descriptor);
    if (object == nullptr || descriptor == nullptr ||
        env->Object_SetPropertyByName_Ref(object, "descriptor", descriptor) != ANI_OK ||
        !SetStateProperty(env, object, SERVICE_STATE_ENUM, static_cast<int32_t>(information.state)) ||
        env->Object_SetPropertyByName_Int(object, "pid", information.pid) != ANI_OK ||
        !SetTypeProperty(env, object, static_cast<int32_t>(information.type))) {
        return nullptr;
    }
    return object;
}

ani_object CreateInformationArray(ani_env *env, const std::vector<LaunchServiceInformation> &informations)
{
    ani_object array = nullptr;
    if (!AppExecFwk::CreateArrayObject(env, array, informations.size())) {
        return nullptr;
    }
    for (size_t index = 0; index < informations.size(); ++index) {
        ani_object information = CreateInformation(env, informations[index]);
        if (information == nullptr ||
            env->Object_CallMethodByName_Void(array, "$_set", "iY:", static_cast<ani_int>(index), information) !=
            ANI_OK) {
            return nullptr;
        }
    }
    return array;
}

class EtsLaunchServiceObserver final : public LaunchServiceObserverStub {
public:
    explicit EtsLaunchServiceObserver(ani_vm *vm) : vm_(vm)
    {
    }

    int32_t AddObserver(ani_env *env, ani_object observer)
    {
        ani_ref observerRef = nullptr;
        if (env->GlobalReference_Create(observer, &observerRef) != ANI_OK || observerRef == nullptr) {
            return 0;
        }
        std::lock_guard<std::mutex> lock(observerMutex_);
        const int32_t observerId = AllocateObserverIdLocked();
        if (observerId <= 0) {
            env->GlobalReference_Delete(observerRef);
            return 0;
        }
        observers_.emplace(observerId, observerRef);
        return observerId;
    }

    bool HasObserver(int32_t observerId)
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        return observers_.find(observerId) != observers_.end();
    }

    size_t GetObserverCount()
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        return observers_.size();
    }

    void RemoveObserver(ani_env *env, int32_t observerId)
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        auto it = observers_.find(observerId);
        if (it != observers_.end()) {
            env->GlobalReference_Delete(it->second);
            observers_.erase(it);
        }
    }

    void WaitForCallbacks()
    {
        std::lock_guard<std::recursive_mutex> lock(callbackMutex_);
    }

    bool IsEmpty()
    {
        std::lock_guard<std::mutex> lock(observerMutex_);
        return observers_.empty();
    }

    void Disable(ani_env *env)
    {
        std::lock_guard<std::recursive_mutex> callbackLock(callbackMutex_);
        active_.store(false);
        std::lock_guard<std::mutex> lock(observerMutex_);
        if (env != nullptr) {
            for (const auto &item : observers_) {
                env->GlobalReference_Delete(item.second);
            }
        }
        observers_.clear();
    }

    void OnLaunchServiceStatusChanged(const LaunchServiceStateData &stateData) override
    {
        if (!active_.load()) {
            return;
        }
        PostTask([weak = wptr<EtsLaunchServiceObserver>(this), stateData]() {
            auto self = weak.promote();
            if (self != nullptr) {
                self->HandleStatusChanged(stateData);
            }
        });
    }

    void OnLaunchServiceProcessStateChanged(const LaunchServiceProcessStateData &processStateData) override
    {
        if (!active_.load()) {
            return;
        }
        PostTask([weak = wptr<EtsLaunchServiceObserver>(this), processStateData]() {
            auto self = weak.promote();
            if (self != nullptr) {
                self->HandleProcessStateChanged(processStateData);
            }
        });
    }

private:
    int32_t AllocateObserverIdLocked()
    {
        for (size_t count = 0; count <= observers_.size(); ++count) {
            const uint32_t serial = g_nextObserverId.fetch_add(1, std::memory_order_relaxed);
            const int32_t candidate =
                static_cast<int32_t>(serial % static_cast<uint32_t>(std::numeric_limits<int32_t>::max())) + 1;
            if (observers_.find(candidate) == observers_.end()) {
                return candidate;
            }
        }
        return 0;
    }

    void PostTask(std::function<void()> task)
    {
        if (AniTask::AniSendEvent(std::move(task)) != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "send launch service observer event failed");
        }
    }

    void CallObserver(ani_env *env, ani_object observer, const char *methodName, ani_object data)
    {
        ani_class cls = nullptr;
        ani_method method = nullptr;
        auto status = env->FindClass(OBSERVER_CLASS, &cls);
        if (status != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "find launch service observer failed: %{public}d", status);
            return;
        }
        status = env->Class_FindMethod(cls, methodName, nullptr, &method);
        if (status != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "find observer method %{public}s failed: %{public}d", methodName, status);
            return;
        }
        env->ResetError();
        status = env->Object_CallMethod_Void(observer, method, data);
        if (status != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "call observer method %{public}s failed: %{public}d", methodName, status);
        }
    }

    ani_env *GetEnv(bool &attached)
    {
        return AppExecFwk::AttachAniEnv(vm_, attached);
    }

    void NotifyObservers(ani_env *env, const char *method, ani_object data)
    {
        std::vector<std::pair<int32_t, ani_ref>> observers;
        {
            std::lock_guard<std::mutex> lock(observerMutex_);
            if (!active_.load()) {
                return;
            }
            observers.reserve(observers_.size());
            for (const auto &item : observers_) {
                ani_ref ref = nullptr;
                if (env->GlobalReference_Create(item.second, &ref) != ANI_OK || ref == nullptr) {
                    TAG_LOGE(AAFwkTag::ANI, "create observer snapshot reference failed");
                    continue;
                }
                observers.emplace_back(item.first, ref);
            }
        }
        for (const auto &observer : observers) {
            if (active_.load() && HasObserver(observer.first)) {
                CallObserver(env, static_cast<ani_object>(observer.second), method, data);
            }
            env->GlobalReference_Delete(observer.second);
        }
    }

    void HandleStatusChanged(const LaunchServiceStateData &stateData)
    {
        std::lock_guard<std::recursive_mutex> callbackLock(callbackMutex_);
        if (!active_.load()) {
            return;
        }
        bool attached = false;
        ani_env *env = GetEnv(attached);
        if (env == nullptr) {
            return;
        }
        ani_object data = NewObject(env, STATE_DATA_CLASS);
        ani_object descriptor = CreateDescriptor(env, stateData.descriptor);
        ani_object dataArray = nullptr;
        if (data != nullptr && descriptor != nullptr &&
            env->Object_SetPropertyByName_Ref(data, "descriptor", descriptor) == ANI_OK &&
            env->Object_SetPropertyByName_Boolean(
                data, "registered", stateData.state != LaunchServiceState::NOT_REGISTERED) == ANI_OK &&
            SetTypeProperty(env, data, static_cast<int32_t>(stateData.type)) &&
            AppExecFwk::CreateArrayObject(env, dataArray, 1) &&
            env->Object_CallMethodByName_Void(dataArray, "$_set", "iY:", 0, data) == ANI_OK) {
            NotifyObservers(env, "onLaunchServiceRegisteredChanged", dataArray);
        } else {
            TAG_LOGE(AAFwkTag::ANI, "create launch service registration event failed");
        }
        AppExecFwk::DetachAniEnv(vm_, attached);
    }

    void HandleProcessStateChanged(const LaunchServiceProcessStateData &processStateData)
    {
        std::lock_guard<std::recursive_mutex> callbackLock(callbackMutex_);
        if (!active_.load()) {
            return;
        }
        bool attached = false;
        ani_env *env = GetEnv(attached);
        if (env == nullptr) {
            return;
        }
        ani_object data = NewObject(env, PROCESS_STATE_DATA_CLASS);
        ani_object descriptor = CreateDescriptor(env, processStateData.descriptor);
        if (data != nullptr && descriptor != nullptr &&
            env->Object_SetPropertyByName_Ref(data, "descriptor", descriptor) == ANI_OK &&
            env->Object_SetPropertyByName_Int(data, "pid", processStateData.pid) == ANI_OK &&
            SetStateProperty(env, data, PROCESS_STATE_ENUM, static_cast<int32_t>(processStateData.state)) &&
            SetTypeProperty(env, data, static_cast<int32_t>(processStateData.type))) {
            NotifyObservers(env, "onLaunchServiceProcessStateChanged", data);
        } else {
            TAG_LOGE(AAFwkTag::ANI, "create launch service process event failed");
        }
        AppExecFwk::DetachAniEnv(vm_, attached);
    }

    ani_vm *vm_ = nullptr;
    std::atomic_bool active_ = true;
    std::recursive_mutex callbackMutex_;
    std::mutex observerMutex_;
    std::map<int32_t, ani_ref> observers_;
};

class EtsLaunchServiceConnectCallback final : public ILaunchServiceConnectCallback {
public:
    explicit EtsLaunchServiceConnectCallback(ani_vm *vm) : vm_(vm) {}

    bool Initialize(ani_env *env, ani_object callback)
    {
        ani_ref ref = nullptr;
        if (env->GlobalReference_Create(callback, &ref) != ANI_OK || ref == nullptr) {
            return false;
        }
        callbackRef_ = ref;
        return true;
    }

    void Disable()
    {
        active_.store(false);
    }

    void Release(ani_env *env)
    {
        active_.store(false);
        ani_ref ref = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ref = callbackRef_;
            callbackRef_ = nullptr;
        }
        if (env != nullptr && ref != nullptr) {
            env->GlobalReference_Delete(ref);
        }
    }

    void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> remote) override
    {
        if (!active_.load()) {
            return;
        }
        PostTask([weak = wptr<EtsLaunchServiceConnectCallback>(this), descriptor, remote]() {
            auto self = weak.promote();
            if (self != nullptr) {
                self->HandleOnConnect(descriptor, remote);
            }
        });
    }

    void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) override
    {
        if (!active_.load()) {
            return;
        }
        // Exactly-once: local and server death notifications may race; only the first delivers.
        bool expected = false;
        if (!disconnectNotified_.compare_exchange_strong(expected, true)) {
            return;
        }
        PostTask([weak = wptr<EtsLaunchServiceConnectCallback>(this), descriptor]() {
            auto self = weak.promote();
            if (self != nullptr) {
                self->HandleOnDisconnect(descriptor);
            }
        });
    }

    void OnFailed(int32_t code) override
    {
        if (!active_.load()) {
            return;
        }
        PostTask([weak = wptr<EtsLaunchServiceConnectCallback>(this), code]() {
            auto self = weak.promote();
            if (self != nullptr) {
                self->HandleOnFailed(code);
            }
        });
    }

    // Synchronously invokes the ets onFailed callback; the caller must be on the ANI thread.
    void CallJsFailed(int32_t code)
    {
        HandleOnFailed(code);
    }

private:
    void PostTask(std::function<void()> task)
    {
        if (AniTask::AniSendEvent(std::move(task)) != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "send launch service connect callback event failed");
        }
    }

    ani_env *GetEnv(bool &attached)
    {
        return AppExecFwk::AttachAniEnv(vm_, attached);
    }

    ani_ref CallbackRef()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return callbackRef_;
    }

    void CallCallbackMethod(ani_env *env, const char *methodName, int32_t argc, ani_ref *argv)
    {
        ani_ref self = CallbackRef();
        if (env == nullptr || self == nullptr) {
            return;
        }
        ani_object object = reinterpret_cast<ani_object>(self);
        ani_ref funRef = nullptr;
        if (env->Object_GetPropertyByName_Ref(object, methodName, &funRef) == ANI_OK &&
            AppExecFwk::IsValidProperty(env, funRef)) {
            ani_ref result = nullptr;
            ani_status status = env->FunctionalObject_Call(
                reinterpret_cast<ani_fn_object>(funRef), argc, argv, &result);
            if (status != ANI_OK) {
                TAG_LOGE(AAFwkTag::ANI, "call connect callback %{public}s failed: %{public}d", methodName, status);
            }
            return;
        }
        ani_class cls = nullptr;
        ani_method method = nullptr;
        if (env->FindClass(CALLBACK_CLASS, &cls) != ANI_OK || cls == nullptr ||
            env->Class_FindMethod(cls, methodName, nullptr, &method) != ANI_OK || method == nullptr) {
            TAG_LOGE(AAFwkTag::ANI, "get connect callback %{public}s failed", methodName);
            return;
        }
        env->ResetError();
        ani_status status = argc == ARGC_TWO ?
            env->Object_CallMethod_Void(object, method, argv[0], argv[1]) :
            env->Object_CallMethod_Void(object, method, argv[0]);
        if (status != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "call connect callback %{public}s failed: %{public}d", methodName, status);
        }
    }

    void HandleOnConnect(const LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> remote)
    {
        if (!active_.load()) {
            return;
        }
        bool attached = false;
        ani_env *env = GetEnv(attached);
        if (env == nullptr) {
            return;
        }
        ani_object descriptorObj = CreateDescriptor(env, descriptor);
        ani_object remoteObj = remote == nullptr ? nullptr : ANI_ohos_rpc_CreateJsRemoteObject(env, remote);
        if (descriptorObj != nullptr && remoteObj != nullptr) {
            std::vector<ani_ref> argv = {
                reinterpret_cast<ani_ref>(descriptorObj),
                reinterpret_cast<ani_ref>(remoteObj),
            };
            CallCallbackMethod(env, "onConnect", ARGC_TWO, argv.data());
        } else {
            TAG_LOGE(AAFwkTag::ANI, "create launch service connect event failed");
        }
        AppExecFwk::DetachAniEnv(vm_, attached);
    }

    void HandleOnDisconnect(const LaunchServiceDescriptor &descriptor)
    {
        if (!active_.load()) {
            return;
        }
        bool attached = false;
        ani_env *env = GetEnv(attached);
        if (env == nullptr) {
            return;
        }
        ani_object descriptorObj = CreateDescriptor(env, descriptor);
        if (descriptorObj != nullptr) {
            std::vector<ani_ref> argv = { reinterpret_cast<ani_ref>(descriptorObj) };
            CallCallbackMethod(env, "onDisconnect", ARGC_ONE, argv.data());
        }
        AppExecFwk::DetachAniEnv(vm_, attached);
    }

    // onFailed declares a primitive int parameter, so the error code must be marshaled
    // differently on the two delivery paths: FunctionalObject_Call (object-literal callbacks)
    // dispatches through unsafeCall, which unboxes a boxed Int object for the primitive
    // parameter; the variadic Object_CallMethod_Void (class-implemented callbacks) consumes
    // the argument slot with va_arg(int32_t) per the method signature, so only the raw ani_int
    // value is valid there; passing the boxed Int reference would deliver the object reference
    // bits to the application instead of the error code.
    void CallOnFailed(ani_env *env, int32_t jsErrorCode)
    {
        ani_ref self = CallbackRef();
        if (env == nullptr || self == nullptr) {
            return;
        }
        ani_object object = reinterpret_cast<ani_object>(self);
        ani_ref funRef = nullptr;
        if (env->Object_GetPropertyByName_Ref(object, "onFailed", &funRef) == ANI_OK &&
            AppExecFwk::IsValidProperty(env, funRef)) {
            ani_object codeObj = AppExecFwk::CreateInt(env, static_cast<ani_int>(jsErrorCode));
            if (codeObj == nullptr) {
                return;
            }
            std::vector<ani_ref> argv = { reinterpret_cast<ani_ref>(codeObj) };
            ani_ref result = nullptr;
            ani_status status = env->FunctionalObject_Call(
                reinterpret_cast<ani_fn_object>(funRef), ARGC_ONE, argv.data(), &result);
            if (status != ANI_OK) {
                TAG_LOGE(AAFwkTag::ANI, "call connect callback onFailed failed: %{public}d", status);
            }
            return;
        }
        ani_class cls = nullptr;
        ani_method method = nullptr;
        if (env->FindClass(CALLBACK_CLASS, &cls) != ANI_OK || cls == nullptr ||
            env->Class_FindMethod(cls, "onFailed", nullptr, &method) != ANI_OK || method == nullptr) {
            TAG_LOGE(AAFwkTag::ANI, "get connect callback onFailed failed");
            return;
        }
        env->ResetError();
        const ani_int errorCodeValue = static_cast<ani_int>(jsErrorCode);
        ani_status status = env->Object_CallMethod_Void(object, method, errorCodeValue);
        if (status != ANI_OK) {
            TAG_LOGE(AAFwkTag::ANI, "call connect callback onFailed failed: %{public}d", status);
        }
    }

    void HandleOnFailed(int32_t code)
    {
        if (!active_.load()) {
            return;
        }
        bool attached = false;
        ani_env *env = GetEnv(attached);
        if (env == nullptr) {
            return;
        }
        CallOnFailed(env, static_cast<int32_t>(GetJsErrorCodeByNativeError(code)));
        AppExecFwk::DetachAniEnv(vm_, attached);
    }

    ani_vm *vm_ = nullptr;
    std::atomic_bool active_ = true;
    // OnDisconnect exactly-once guard.
    std::atomic_bool disconnectNotified_ = false;
    std::mutex mutex_;
    ani_ref callbackRef_ = nullptr;
};

std::mutex g_connectMutex;
std::map<ani_vm *, std::map<int64_t, std::pair<LaunchServiceDescriptor, sptr<EtsLaunchServiceConnectCallback>>>>
    g_connectCallbacks;

void RemoveConnectCallbackEntry(ani_vm *vm, int64_t connectionId)
{
    std::lock_guard<std::mutex> lock(g_connectMutex);
    auto vmIt = g_connectCallbacks.find(vm);
    if (vmIt != g_connectCallbacks.end()) {
        vmIt->second.erase(connectionId);
        if (vmIt->second.empty()) {
            g_connectCallbacks.erase(vmIt);
        }
    }
}

void CleanupConnectCallbacks(ani_vm *vm)
{
    std::map<int64_t, std::pair<LaunchServiceDescriptor, sptr<EtsLaunchServiceConnectCallback>>> callbacks;
    {
        std::lock_guard<std::mutex> lock(g_connectMutex);
        auto it = g_connectCallbacks.find(vm);
        if (it != g_connectCallbacks.end()) {
            callbacks = std::move(it->second);
            g_connectCallbacks.erase(it);
        }
    }
    if (callbacks.empty()) {
        return;
    }
    bool attached = false;
    ani_env *env = AppExecFwk::AttachAniEnv(vm, attached);
    for (const auto &item : callbacks) {
        item.second.second->Disable();
        // The connection manager now identifies a connection by {descriptor, callback}; the
        // connectionId is owned by this layer and no longer passed to ConnectionManager.
        LaunchServiceConnectionManager::GetInstance().Disconnect(item.second.first, item.second.second);
        if (env != nullptr) {
            item.second.second->Release(env);
        }
    }
    AppExecFwk::DetachAniEnv(vm, attached);
    // `callbacks` is released here on the ANI thread; ani_refs were already deleted via Release().
}

std::mutex g_observerMutex;
std::map<ani_vm *, sptr<EtsLaunchServiceObserver>> g_observers;

void CleanupObservers(ani_vm *vm)
{
    sptr<EtsLaunchServiceObserver> observer;
    {
        std::lock_guard<std::mutex> lock(g_observerMutex);
        auto it = g_observers.find(vm);
        if (it == g_observers.end()) {
            return;
        }
        observer = it->second;
        g_observers.erase(it);
    }
    const size_t count = observer->GetObserverCount();
    ani_env *env = nullptr;
    if (vm != nullptr && vm->GetEnv(ANI_VERSION_1, &env) == ANI_OK) {
        observer->Disable(env);
    } else {
        observer->Disable(nullptr);
    }
    if (count > 0) {
        DaemonServiceManagerClient::GetInstance().UnregisterObserver(observer);
    }
}

ani_object CreateLaunchServiceError(ani_env *env, int32_t errorCode, const char *permission)
{
    if (errorCode == AAFwk::ABILITY_SERVICE_NOT_CONNECTED) {
        return EtsErrorUtil::CreateError(env, CONNECTION_ERROR, "Failed to connect to the system service.");
    }
    return EtsErrorUtil::CreateErrorByNativeErr(env, errorCode, permission);
}

using LaunchServiceClientCall = int32_t (DaemonServiceManagerClient::*)(const LaunchServiceDescriptor &);

void InvokeLaunchServiceCall(ani_env *env, ani_object descriptorObject, ani_object callback, const char *permission,
    LaunchServiceClientCall call)
{
    if (env == nullptr) {
        return;
    }
    LaunchServiceDescriptor descriptor;
    if (!UnwrapDescriptor(env, descriptorObject, descriptor)) {
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_CODE_INNER), nullptr);
        return;
    }
    int32_t ret = (DaemonServiceManagerClient::GetInstance().*call)(descriptor);
    if (ret != ERR_OK) {
        AppExecFwk::AsyncCallback(env, callback, CreateLaunchServiceError(env, ret, permission), nullptr);
        return;
    }
    AppExecFwk::AsyncCallback(env, callback, EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_OK), nullptr);
}

void Register(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    InvokeLaunchServiceCall(
        env, descriptorObject, callback, REGISTER_DAEMON_PERMISSION, &DaemonServiceManagerClient::Register);
}

void Unregister(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    InvokeLaunchServiceCall(
        env, descriptorObject, callback, REGISTER_DAEMON_PERMISSION, &DaemonServiceManagerClient::Unregister);
}

void Start(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    InvokeLaunchServiceCall(env, descriptorObject, callback, USE_DAEMON_PERMISSION, &DaemonServiceManagerClient::Start);
}

void Stop(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    InvokeLaunchServiceCall(env, descriptorObject, callback, USE_DAEMON_PERMISSION, &DaemonServiceManagerClient::Stop);
}

void GetInformation(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    if (env == nullptr) {
        return;
    }
    LaunchServiceDescriptor descriptor;
    if (!UnwrapDescriptor(env, descriptorObject, descriptor)) {
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_CODE_INNER), nullptr);
        return;
    }
    LaunchServiceInformation information;
    int32_t ret = DaemonServiceManagerClient::GetInstance().GetInformation(descriptor, information);
    if (ret != ERR_OK) {
        AppExecFwk::AsyncCallback(env, callback, CreateLaunchServiceError(env, ret, USE_DAEMON_PERMISSION), nullptr);
        return;
    }
    ani_object result = CreateInformation(env, information);
    AppExecFwk::AsyncCallback(env, callback,
        EtsErrorUtil::CreateError(
            env, result == nullptr ? AbilityErrorCode::ERROR_CODE_INNER : AbilityErrorCode::ERROR_OK),
        result);
}

void GetAllRegisteredInformation(ani_env *env, ani_int userId, ani_object callback)
{
    std::vector<LaunchServiceInformation> informations;
    int32_t ret = DaemonServiceManagerClient::GetInstance().GetAllRegisteredInformation(userId, informations);
    if (ret != ERR_OK) {
        AppExecFwk::AsyncCallback(env, callback, CreateLaunchServiceError(env, ret, MANAGE_DAEMON_PERMISSION), nullptr);
        return;
    }
    ani_object result = CreateInformationArray(env, informations);
    AppExecFwk::AsyncCallback(env, callback,
        EtsErrorUtil::CreateError(
            env, result == nullptr ? AbilityErrorCode::ERROR_CODE_INNER : AbilityErrorCode::ERROR_OK),
        result);
}

struct PendingEnableRequest {
    ani_vm *vm = nullptr;
    ani_ref callback = nullptr;
    std::shared_ptr<AppExecFwk::EventHandler> handler;
};

std::recursive_mutex g_enableMutex;
std::map<ani_vm *, std::vector<std::shared_ptr<PendingEnableRequest>>> g_enableRequests;

void CleanupEnableRequests(ani_vm *vm)
{
    std::lock_guard<std::recursive_mutex> lock(g_enableMutex);
    auto it = g_enableRequests.find(vm);
    if (it == g_enableRequests.end()) {
        return;
    }
    bool attached = false;
    ani_env *env = AppExecFwk::AttachAniEnv(vm, attached);
    for (const auto &request : it->second) {
        if (env != nullptr && request->callback != nullptr) {
            env->GlobalReference_Delete(request->callback);
        }
        request->callback = nullptr;
        request->vm = nullptr;
    }
    g_enableRequests.erase(it);
    AppExecFwk::DetachAniEnv(vm, attached);
}

void HandleEnableResult(const std::shared_ptr<PendingEnableRequest> &request, int32_t result)
{
    std::lock_guard<std::recursive_mutex> lock(g_enableMutex);
    auto vm = request->vm;
    if (vm == nullptr || request->callback == nullptr) {
        return;
    }
    bool attached = false;
    ani_env *env = AppExecFwk::AttachAniEnv(vm, attached);
    if (env == nullptr) {
        TAG_LOGE(AAFwkTag::ANI, "attach VM for launch services enable result failed");
        return;
    }
    auto callback = request->callback;
    request->callback = nullptr;
    request->vm = nullptr;
    auto it = g_enableRequests.find(vm);
    if (it != g_enableRequests.end()) {
        auto &requests = it->second;
        requests.erase(std::remove(requests.begin(), requests.end(), request), requests.end());
        if (requests.empty()) {
            g_enableRequests.erase(it);
        }
    }
    ani_object error = result == ERR_OK ? EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_OK) :
        CreateLaunchServiceError(env, result, MANAGE_DAEMON_PERMISSION);
    AppExecFwk::AsyncCallback(env, static_cast<ani_object>(callback), error, nullptr);
    env->GlobalReference_Delete(callback);
    AppExecFwk::DetachAniEnv(vm, attached);
}

void CompleteEnableRequest(const std::shared_ptr<PendingEnableRequest> &request, int32_t result)
{
    std::lock_guard<std::recursive_mutex> lock(g_enableMutex);
    if (request->vm == nullptr) {
        return;
    }
    if (!request->handler->PostTask([request, result]() { HandleEnableResult(request, result); })) {
        TAG_LOGE(AAFwkTag::ANI, "post launch services enable result failed");
        HandleEnableResult(request, result);
    }
}

void SetLaunchServicesEnabled(ani_env *env, ani_string aniBundleName, ani_int userId, ani_int appIndex,
    ani_boolean enable, ani_object aniToken, ani_object callback)
{
    if (env == nullptr) {
        return;
    }
    std::string bundleName;
    std::vector<uint8_t> token;
    ani_boolean isTokenUndefined = ANI_FALSE;
    if (!AppExecFwk::GetStdString(env, aniBundleName, bundleName) ||
        env->Reference_IsUndefined(aniToken, &isTokenUndefined) != ANI_OK ||
        (!isTokenUndefined && !GetUint8Array(env, aniToken, token))) {
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_CODE_INNER), nullptr);
        return;
    }
    auto request = std::make_shared<PendingEnableRequest>();
    auto runner = AppExecFwk::EventRunner::GetMainEventRunner();
    if (env->GetVM(&request->vm) != ANI_OK || request->vm == nullptr || runner == nullptr ||
        env->GlobalReference_Create(callback, &request->callback) != ANI_OK || request->callback == nullptr) {
        if (request->callback != nullptr) {
            env->GlobalReference_Delete(request->callback);
        }
        AppExecFwk::AsyncCallback(env, callback,
            CreateLaunchServiceError(env, AAFwk::ABILITY_SERVICE_NOT_CONNECTED, MANAGE_DAEMON_PERMISSION), nullptr);
        return;
    }
    request->handler = std::make_shared<AppExecFwk::EventHandler>(runner);
    {
        std::lock_guard<std::recursive_mutex> lock(g_enableMutex);
        g_enableRequests[request->vm].emplace_back(request);
    }
    DaemonServiceManagerClient::GetInstance().SetLaunchServicesEnabled(bundleName, userId, appIndex, token, enable
        != ANI_FALSE, [request](int32_t result) { CompleteEnableRequest(request, result); });
}

int32_t RemoveLaunchServiceObserver(ani_env *env, ani_vm *vm, int32_t observerId, bool &invalidObserverId)
{
    sptr<EtsLaunchServiceObserver> observer;
    {
        std::lock_guard<std::mutex> lock(g_observerMutex);
        auto it = g_observers.find(vm);
        if (it == g_observers.end() || !it->second->HasObserver(observerId)) {
            invalidObserverId = true;
            return ERR_OK;
        }
        observer = it->second;
        int32_t ret = observer->GetObserverCount() == 1 ?
            DaemonServiceManagerClient::GetInstance().UnregisterObserver(observer) : ERR_OK;
        if (ret != ERR_OK) {
            return ret;
        }
        observer->RemoveObserver(env, observerId);
        if (observer->IsEmpty()) {
            g_observers.erase(it);
        }
    }
    observer->WaitForCallbacks();
    return ERR_OK;
}

ani_int OnLaunchServiceObserver(ani_env *env, ani_object observerObject)
{
    ani_vm *vm = nullptr;
    if (env == nullptr) {
        return 0;
    }
    if (observerObject == nullptr) {
        EtsErrorUtil::ThrowInvalidParamError(env, "Parameter error. observer must be an object.");
        return 0;
    }
    if (env->GetVM(&vm) != ANI_OK || vm == nullptr) {
        TAG_LOGE(AAFwkTag::ANI, "get observer VM failed");
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INVALID_PARAM);
        return 0;
    }
    std::unique_lock<std::mutex> lock(g_observerMutex);
    auto &observer = g_observers[vm];
    const bool needRegister = observer == nullptr;
    if (needRegister) {
        observer = new (std::nothrow) EtsLaunchServiceObserver(vm);
    }
    if (observer == nullptr) {
        g_observers.erase(vm);
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INNER);
        return 0;
    }
    const int32_t observerId = observer->AddObserver(env, observerObject);
    if (observerId <= 0) {
        if (needRegister) {
            g_observers.erase(vm);
        }
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INNER);
        return 0;
    }
    int32_t ret = needRegister ?
        DaemonServiceManagerClient::GetInstance().RegisterObserver(observer) : ERR_OK;
    if (ret != ERR_OK) {
        auto failedObserver = observer;
        observer->RemoveObserver(env, observerId);
        if (observer->IsEmpty()) {
            g_observers.erase(vm);
        }
        lock.unlock();
        failedObserver->WaitForCallbacks();
        EtsErrorUtil::ThrowError(env, CreateLaunchServiceError(env, ret, MANAGE_DAEMON_PERMISSION));
        return 0;
    }
    return observerId;
}

void OffLaunchServiceObserver(ani_env *env, ani_int observerId, ani_object callback)
{
    if (observerId <= 0) {
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_LAUNCH_SERVICE_INVALID_ID),
                "The specified observerId is invalid."),
            nullptr);
        return;
    }
    ani_vm *vm = nullptr;
    if (env == nullptr || env->GetVM(&vm) != ANI_OK || vm == nullptr) {
        return;
    }
    bool invalidObserverId = false;
    int32_t ret = RemoveLaunchServiceObserver(env, vm, observerId, invalidObserverId);
    if (invalidObserverId) {
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_LAUNCH_SERVICE_INVALID_ID),
                "The specified observerId is invalid."),
            nullptr);
        return;
    }
    if (ret != ERR_OK) {
        AppExecFwk::AsyncCallback(env, callback, CreateLaunchServiceError(env, ret, MANAGE_DAEMON_PERMISSION), nullptr);
        return;
    }
    AppExecFwk::AsyncCallback(env, callback, EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_OK), nullptr);
}

bool HasConnectCallbackMethod(ani_env *env, ani_object object, const char *name)
{
    ani_ref method = nullptr;
    if (env->Object_GetPropertyByName_Ref(object, name, &method) != ANI_OK) {
        return false;
    }
    return AppExecFwk::IsValidProperty(env, method);
}

bool CheckConnectCallback(ani_env *env, ani_object callback)
{
    if (callback == nullptr) {
        return false;
    }
    if (HasConnectCallbackMethod(env, callback, "onConnect") &&
        HasConnectCallbackMethod(env, callback, "onDisconnect") &&
        HasConnectCallbackMethod(env, callback, "onFailed")) {
        return true;
    }
    ani_class cls = nullptr;
    ani_boolean isInstance = ANI_FALSE;
    if (env->FindClass(CALLBACK_CLASS, &cls) != ANI_OK || cls == nullptr ||
        env->Object_InstanceOf(callback, cls, &isInstance) != ANI_OK) {
        return false;
    }
    return isInstance == ANI_TRUE;
}

ani_int NativeConnectService(ani_env *env, ani_object descriptorObject, ani_object callback)
{
    if (env == nullptr) {
        return 0;
    }
    LaunchServiceDescriptor descriptor;
    if (!UnwrapDescriptor(env, descriptorObject, descriptor)) {
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INNER);
        return 0;
    }
    if (!CheckConnectCallback(env, callback)) {
        EtsErrorUtil::ThrowInvalidParamError(env,
            "Parameter error. callback must contain onConnect, onDisconnect and onFailed functions.");
        return 0;
    }
    ani_vm *vm = nullptr;
    if (env->GetVM(&vm) != ANI_OK || vm == nullptr) {
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INNER);
        return 0;
    }
    sptr<EtsLaunchServiceConnectCallback> etsCallback = new (std::nothrow) EtsLaunchServiceConnectCallback(vm);
    if (etsCallback == nullptr || !etsCallback->Initialize(env, callback)) {
        if (etsCallback != nullptr) {
            etsCallback->Release(env);
        }
        EtsErrorUtil::ThrowError(env, AbilityErrorCode::ERROR_CODE_INNER);
        return 0;
    }
    // The connectionId is allocated and owned by this layer; ConnectionManager::Connect no longer
    // returns one (it returns ERR_OK or an error code). Skip 0 so callers can validate id > 0.
    static std::atomic<int64_t> nextConnectionId{1};
    int64_t connectionId = nextConnectionId.fetch_add(1);
    if (connectionId == 0) {
        connectionId = nextConnectionId.fetch_add(1);
    }
    int32_t ret = LaunchServiceConnectionManager::GetInstance().Connect(descriptor, etsCallback);
    if (ret == AAFwk::CHECK_PERMISSION_FAILED || ret == AAFwk::ERR_CAPABILITY_NOT_SUPPORT) {
        // Entry-level errors (201/801): sync throw, matching the d.ts @throws declaration.
        etsCallback->Release(env);
        EtsErrorUtil::ThrowError(env, CreateLaunchServiceError(env, ret, USE_DAEMON_PERMISSION));
        return 0;
    }
    {
        std::lock_guard<std::mutex> lock(g_connectMutex);
        g_connectCallbacks[vm][connectionId] = {descriptor, etsCallback};
    }
    if (ret != ERR_OK) {
        // Deliver onFailed asynchronously — fires after nativeConnectService returns.
        // The sptr capture keeps etsCallback alive; cleanup runs after the callback
        // finishes (sequential within the same task).
        AniTask::AniSendEvent([etsCallback, ret, vm, connectionId]() {
            etsCallback->CallJsFailed(ret);
            RemoveConnectCallbackEntry(vm, connectionId);
        });
    }
    return static_cast<ani_int>(connectionId);
}

void NativeDisconnectService(ani_env *env, ani_int connectionIdVal, ani_object callback)
{
    if (env == nullptr) {
        return;
    }
    int64_t connectionId = connectionIdVal;
    ani_vm *vm = nullptr;
    if (env->GetVM(&vm) != ANI_OK || vm == nullptr) {
        AppExecFwk::AsyncCallback(env, callback,
            CreateLaunchServiceError(env, AAFwk::ABILITY_SERVICE_NOT_CONNECTED, USE_DAEMON_PERMISSION), nullptr);
        return;
    }
    // Look up the tracked {descriptor, callback} on the ANI thread and erase it so the ani_ref
    // held by the callback is released here. The connectionId is allocated and owned by this layer
    LaunchServiceDescriptor descriptor;
    sptr<EtsLaunchServiceConnectCallback> etsCallback;
    {
        std::lock_guard<std::mutex> lock(g_connectMutex);
        auto vmIt = g_connectCallbacks.find(vm);
        if (vmIt != g_connectCallbacks.end()) {
            auto it = vmIt->second.find(connectionId);
            if (it != vmIt->second.end()) {
                descriptor = it->second.first;
                etsCallback = it->second.second;
                vmIt->second.erase(it);
                if (vmIt->second.empty()) {
                    g_connectCallbacks.erase(vmIt);
                }
            }
        }
    }
    if (etsCallback == nullptr) {
        // Unknown connectionId: the caller passed a value this layer never handed out or has
        // already torn down.
        AppExecFwk::AsyncCallback(env, callback,
            EtsErrorUtil::CreateError(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_LAUNCH_SERVICE_INVALID_ID),
                "The specified connection is invalid."),
            nullptr);
        return;
    }
    int32_t ret = LaunchServiceConnectionManager::GetInstance().Disconnect(descriptor, etsCallback);
    etsCallback->Release(env);
    // ERR_OK: disconnected. CONNECTION_NOT_EXIST: the daemon died and the connection was already
    // cleaned up by the on-disconnected callback. Both mean the caller is no longer connected,
    // so resolve; other IPC failures still reject.
    if (ret == ERR_OK || ret == AAFwk::CONNECTION_NOT_EXIST) {
        AppExecFwk::AsyncCallback(env, callback, EtsErrorUtil::CreateError(env, AbilityErrorCode::ERROR_OK), nullptr);
    } else {
        AppExecFwk::AsyncCallback(env, callback, CreateLaunchServiceError(env, ret, USE_DAEMON_PERMISSION), nullptr);
    }
    // `etsCallback` drops here on the ANI thread; its ani_ref was already deleted via Release().
}
} // namespace

void EtsLaunchServiceManagerInit(ani_env *env)
{
    ani_namespace ns = nullptr;
    if (env == nullptr || env->FindNamespace(MANAGER_NAMESPACE, &ns) != ANI_OK || ns == nullptr) {
        return;
    }
    std::array methods = {
        ani_native_function{"nativeCheckToken", "C{escompat.Uint8Array}:z", reinterpret_cast<void *>(CheckToken)},
        ani_native_function{"nativeRegister", DESCRIPTOR_CALL_SIGNATURE, reinterpret_cast<void *>(Register)},
        ani_native_function{"nativeUnregister", DESCRIPTOR_CALL_SIGNATURE, reinterpret_cast<void *>(Unregister)},
        ani_native_function{"nativeStart", DESCRIPTOR_CALL_SIGNATURE, reinterpret_cast<void *>(Start)},
        ani_native_function{"nativeStop", DESCRIPTOR_CALL_SIGNATURE, reinterpret_cast<void *>(Stop)},
        ani_native_function{
            "nativeGetInformation", DESCRIPTOR_CALL_SIGNATURE, reinterpret_cast<void *>(GetInformation)},
        ani_native_function{"nativeGetAllRegisteredInformation",
            "iC{utils.AbilityUtils.AsyncCallbackWrapper}:", reinterpret_cast<void *>(GetAllRegisteredInformation)},
        ani_native_function{"nativeSetLaunchServicesEnabled", SET_ENABLE_SIGNATURE,
            reinterpret_cast<void *>(SetLaunchServicesEnabled)},
        ani_native_function{"nativeOnLaunchServiceObserver",
            "C{application.LaunchServiceObserver.LaunchServiceObserver}:i",
            reinterpret_cast<void *>(OnLaunchServiceObserver)},
        ani_native_function{"nativeOffLaunchServiceObserver",
            "iC{utils.AbilityUtils.AsyncCallbackWrapper}:", reinterpret_cast<void *>(OffLaunchServiceObserver)},
        ani_native_function{"nativeConnectService", CONNECT_SERVICE_SIGNATURE,
            reinterpret_cast<void *>(NativeConnectService)},
        ani_native_function{"nativeDisconnectService", DISCONNECT_SERVICE_SIGNATURE,
            reinterpret_cast<void *>(NativeDisconnectService)},
    };
    if (env->Namespace_BindNativeFunctions(ns, methods.data(), methods.size()) != ANI_OK) {
        TAG_LOGE(AAFwkTag::ANI, "bind launch service manager failed");
    }
}

extern "C" ANI_EXPORT ani_status ANI_Constructor(ani_vm *vm, uint32_t *result)
{
    if (vm == nullptr || result == nullptr) {
        return ANI_INVALID_ARGS;
    }
    ani_env *env = nullptr;
    if (vm->GetEnv(ANI_VERSION_1, &env) != ANI_OK || env == nullptr) {
        return ANI_NOT_FOUND;
    }
    EtsLaunchServiceManagerInit(env);
    *result = ANI_VERSION_1;
    return ANI_OK;
}

extern "C" ANI_EXPORT ani_status ANI_Destructor(ani_vm *vm)
{
    if (vm == nullptr) {
        return ANI_INVALID_ARGS;
    }
    CleanupEnableRequests(vm);
    CleanupObservers(vm);
    CleanupConnectCallbacks(vm);
    return ANI_OK;
}
} // namespace AbilityRuntime
} // namespace OHOS
