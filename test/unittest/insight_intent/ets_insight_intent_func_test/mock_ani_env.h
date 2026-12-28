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

#ifndef OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_H
#define OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "mock_ani_env_base.h"
#include "ani.h"
#include "want_params.h"

namespace OHOS::AbilityRuntime {
// Emulates the ANI runtime boundary required by EtsInsightIntentFunc.
// Production logic (func executor, utils and ani_common record/execute-result
// helpers) runs against this mock.
class MockInsightIntentAniEnv : public MockInsightIntentAniEnvBase {
public:
    MockInsightIntentAniEnv()
    {
        c_api = &api_;
        undefined_ = NewObject();
        InitProperties();
        InitStrings();
        InitClasses();
        InitObjects();
        InitCalls();
        InitStaticCalls();
    }

private:
    static MockInsightIntentAniEnv &From(ani_env *env)
    {
        return *static_cast<MockInsightIntentAniEnv *>(env);
    }

    static MethodId ToMethodId(const char *name)
    {
        if (name == nullptr) {
            return MethodId::NONE;
        }
        if (std::strcmp(name, "$_get") == 0) {
            return MethodId::RECORD_GET;
        }
        if (std::strcmp(name, "$_set") == 0) {
            return MethodId::RECORD_SET;
        }
        if (std::strcmp(name, "callPromise") == 0) {
            return MethodId::CALL_PROMISE;
        }
        if (std::strcmp(name, "<ctor>") == 0) {
            return MethodId::CTOR;
        }
        return MethodId::UNKNOWN;
    }

    static StaticMethodId ToStaticMethodId(const char *name)
    {
        if (name == nullptr) {
            return StaticMethodId::NONE;
        }
        if (std::strcmp(name, "isPromise") == 0) {
            return StaticMethodId::IS_PROMISE;
        }
        if (std::strcmp(name, "unwrapRecordNoThrow") == 0) {
            return StaticMethodId::UNWRAP_RECORD;
        }
        return StaticMethodId::TARGET;
    }

    void InitProperties()
    {
        api_.Object_GetPropertyByName_Ref = [](ani_env *env, ani_object object, const char *name,
            ani_ref *result) {
            auto &mock = From(env);
            auto status = GetStatus(mock.getPropertyStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            const auto &properties = Get(object).properties;
            const auto it = properties.find(name);
            if (it == properties.end()) {
                return ANI_NOT_FOUND;
            }
            *result = it->second;
            return ANI_OK;
        };
        api_.Object_SetPropertyByName_Ref = [](ani_env *env, ani_object object, const char *name,
            ani_ref value) {
            auto &mock = From(env);
            auto status = GetStatus(mock.setPropertyStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            Get(object).properties[name] = value;
            return ANI_OK;
        };
        api_.Reference_IsUndefined = [](ani_env *env, ani_ref ref, ani_boolean *result) {
            auto &mock = From(env);
            if (mock.refIsUndefinedStatus != ANI_OK) {
                return mock.refIsUndefinedStatus;
            }
            *result = (ref == mock.undefined_) ? ANI_TRUE : ANI_FALSE;
            return ANI_OK;
        };
        api_.Reference_IsNull = [](ani_env *env, ani_ref ref, ani_boolean *result) {
            auto &mock = From(env);
            *result = (ref == nullptr) ? ANI_TRUE : ANI_FALSE;
            (void)mock;
            return ANI_OK;
        };
    }

    void InitStrings()
    {
        api_.String_GetUTF8Size = [](ani_env *, ani_string str, ani_size *size) {
            if (str == nullptr || !Get(str).isString) {
                return ANI_INVALID_TYPE;
            }
            *size = Get(str).text.size();
            return ANI_OK;
        };
        api_.String_GetUTF8SubString = [](ani_env *, ani_string str, ani_size offset, ani_size length,
            char *buffer, ani_size size, ani_size *copied) {
            const auto &text = Get(str).text;
            if (offset > text.size() || length > text.size() - offset || size <= length) {
                return ANI_BUFFER_TO_SMALL;
            }
            std::copy_n(text.data() + offset, length, buffer);
            buffer[length] = '\0';
            *copied = length;
            return ANI_OK;
        };
        api_.String_NewUTF8 = [](ani_env *env, const char *text, ani_size length, ani_string *result) {
            auto &mock = From(env);
            ++mock.stringNewCalls;
            if (mock.stringNewStatus != ANI_OK) {
                return mock.stringNewStatus;
            }
            *result = mock.NewString(std::string(text, length));
            return ANI_OK;
        };
    }

    void InitClasses()
    {
        InitClassApis();
        InitMethodBindings();
        InitMethodLookups();
        InitReferences();
    }

    void InitClassApis()
    {
        api_.FindClass = [](ani_env *env, const char *name, ani_class *result) {
            auto &mock = From(env);
            ++mock.findClassCalls;
            auto status = GetStatus(mock.findClassStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            *result = reinterpret_cast<ani_class>(mock.ClassIdFor(name));
            return ANI_OK;
        };
        api_.Object_InstanceOf = [](ani_env *env, ani_object object, ani_type type, ani_boolean *result) {
            auto &mock = From(env);
            if (mock.instanceOfStatus != ANI_OK) {
                return mock.instanceOfStatus;
            }
            *result = ANI_FALSE;
            if (object == nullptr || type == nullptr) {
                return ANI_OK;
            }
            auto id = reinterpret_cast<uintptr_t>(type);
            const auto it = mock.classNames_.find(id);
            if (it != mock.classNames_.end() && Get(object).instanceClass == it->second) {
                *result = ANI_TRUE;
            }
            return ANI_OK;
        };
    }

    static void RecordBindMethods(MockInsightIntentAniEnv &mock, const ani_native_function *methods,
        ani_size nr_methods)
    {
        for (ani_size i = 0; i < nr_methods; ++i) {
            if (methods[i].name != nullptr) {
                mock.boundMethodNames.push_back(methods[i].name);
            }
        }
    }

    void InitMethodBindings()
    {
        api_.Class_BindNativeMethods = [](ani_env *env, ani_class, const ani_native_function *methods,
            ani_size nr_methods) {
            auto &mock = From(env);
            ++mock.bindNativeMethodsCalls;
            RecordBindMethods(mock, methods, nr_methods);
            if (!mock.bindNativeMethodsQueue.empty()) {
                auto status = mock.bindNativeMethodsQueue.front();
                mock.bindNativeMethodsQueue.erase(mock.bindNativeMethodsQueue.begin());
                return status;
            }
            return mock.bindNativeMethodsStatus;
        };
    }

    void InitMethodLookups()
    {
        api_.Class_FindMethod = [](ani_env *env, ani_class, const char *name, const char *,
            ani_method *result) {
            auto &mock = From(env);
            auto status = GetStatus(mock.findMethodStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            if (mock.nullMethodNames.count(name) != 0) {
                *result = nullptr;
                return ANI_OK;
            }
            *result = reinterpret_cast<ani_method>(
                static_cast<uintptr_t>(ToMethodId(name)));
            return ANI_OK;
        };
        api_.Class_FindStaticMethod = [](ani_env *env, ani_class, const char *name, const char *,
            ani_static_method *result) {
            auto &mock = From(env);
            auto status = GetStatus(mock.findStaticMethodStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            if (mock.staticMethodReturnNull) {
                *result = nullptr;
                return ANI_OK;
            }
            *result = reinterpret_cast<ani_static_method>(
                static_cast<uintptr_t>(ToStaticMethodId(name)));
            return ANI_OK;
        };
    }

    void InitReferences()
    {
        api_.GlobalReference_Create = [](ani_env *env, ani_ref ref, ani_ref *result) {
            auto &mock = From(env);
            ++mock.globalRefCreateCalls;
            if (mock.globalRefCreateStatus != ANI_OK) {
                return mock.globalRefCreateStatus;
            }
            *result = ref;
            return ANI_OK;
        };
        api_.GlobalReference_Delete = [](ani_env *env, ani_ref) {
            ++From(env).globalRefDeleteCalls;
            return ANI_OK;
        };
    }

    void InitObjects()
    {
        InitObjectCreation();
        InitObjectFields();
    }

    static void SetObjectClass(MockInsightIntentAniEnv &mock, ani_class cls, ani_object object)
    {
        if (cls == nullptr) {
            return;
        }
        auto id = reinterpret_cast<uintptr_t>(cls);
        const auto it = mock.classNames_.find(id);
        if (it != mock.classNames_.end()) {
            Get(object).instanceClass = it->second;
        }
    }

    void InitObjectCreation()
    {
        api_.Object_New_V = [](ani_env *env, ani_class cls, ani_method, ani_object *result, va_list) {
            auto &mock = From(env);
            ++mock.objectNewCalls;
            if (mock.objectNewStatus != ANI_OK) {
                return mock.objectNewStatus;
            }
            auto object = mock.NewObject();
            SetObjectClass(mock, cls, object);
            Get(object).wantParams = mock.objectNewWantParams;
            *result = object;
            return ANI_OK;
        };
    }

    void InitObjectFields()
    {
        api_.Object_SetFieldByName_Long = [](ani_env *env, ani_object object, const char *name,
            ani_long value) {
            auto &mock = From(env);
            auto status = GetStatus(mock.setFieldLongStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            Get(object).numbers[name] = value;
            return ANI_OK;
        };
        api_.Object_GetFieldByName_Long = [](ani_env *env, ani_object object, const char *name,
            ani_long *result) {
            auto &mock = From(env);
            auto status = GetStatus(mock.getFieldLongStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            const auto &numbers = Get(object).numbers;
            const auto it = numbers.find(name);
            if (it == numbers.end()) {
                return ANI_NOT_FOUND;
            }
            *result = it->second;
            return ANI_OK;
        };
    }

    static void SetRefResult(ani_ref *result, ani_ref value)
    {
        if (result != nullptr) {
            *result = value;
        }
    }

    static ani_status HandleCallMethodRef(ani_env *env, ani_object object, ani_method method,
        ani_ref *result, va_list args)
    {
        auto &mock = From(env);
        auto id = static_cast<MethodId>(reinterpret_cast<uintptr_t>(method));
        if (id == MethodId::RECORD_GET) {
            ++mock.recordGetCalls;
            if (mock.recordGetStatus != ANI_OK) {
                return mock.recordGetStatus;
            }
            ani_ref key = va_arg(args, ani_ref);
            if (result == nullptr) {
                return ANI_INVALID_ARGS;
            }
            *result = nullptr;
            if (key == nullptr) {
                return ANI_INVALID_ARGS;
            }
            const auto &properties = Get(object).properties;
            const auto it = properties.find(Get(key).isString ? Get(key).text : std::string());
            if (it != properties.end()) {
                *result = it->second;
            }
            return ANI_OK;
        }
        SetRefResult(result, nullptr);
        return ANI_OK;
    }

    static ani_status HandleCallMethodVoid(ani_env *env, ani_object object, ani_method method, va_list args)
    {
        auto &mock = From(env);
        auto id = static_cast<MethodId>(reinterpret_cast<uintptr_t>(method));
        if (id == MethodId::RECORD_SET) {
            ++mock.recordSetCalls;
            if (mock.recordSetStatus != ANI_OK) {
                return mock.recordSetStatus;
            }
            ani_ref key = va_arg(args, ani_ref);
            ani_ref value = va_arg(args, ani_ref);
            if (key != nullptr && Get(key).isString) {
                Get(object).properties[Get(key).text] = value;
            }
            return ANI_OK;
        }
        if (id == MethodId::CALL_PROMISE) {
            ++mock.callPromiseCalls;
            if (mock.callPromiseStatus != ANI_OK) {
                return mock.callPromiseStatus;
            }
            mock.lastPromiseArg = va_arg(args, ani_ref);
            return ANI_OK;
        }
        return ANI_OK;
    }

    void InitCalls()
    {
        api_.Object_CallMethod_Ref_V = HandleCallMethodRef;
        api_.Object_CallMethod_Void_V = HandleCallMethodVoid;
    }

    static void RecordStaticArgs(MockInsightIntentAniEnv &mock, const ani_value *args)
    {
        if (args != nullptr) {
            mock.lastStaticCallHadArgs = true;
            mock.lastStaticCallFirstArg = args[0].r;
        }
    }

    static ani_status HandleStaticVoidV(ani_env *env, ani_class, ani_static_method, va_list)
    {
        auto &mock = From(env);
        ++mock.staticVoidCalls;
        return mock.staticVoidCallStatus;
    }

    static ani_status HandleStaticVoidA(ani_env *env, ani_class, ani_static_method, const ani_value *args)
    {
        auto &mock = From(env);
        ++mock.staticVoidACalls;
        if (mock.staticVoidCallStatus != ANI_OK) {
            return mock.staticVoidCallStatus;
        }
        RecordStaticArgs(mock, args);
        return ANI_OK;
    }

    static ani_status HandleStaticRefV(ani_env *env, ani_class, ani_static_method, ani_ref *result, va_list)
    {
        auto &mock = From(env);
        ++mock.staticRefCalls;
        if (mock.staticRefCallStatus != ANI_OK) {
            return mock.staticRefCallStatus;
        }
        SetRefResult(result, mock.staticRefResult);
        return ANI_OK;
    }

    static ani_status HandleStaticRefA(ani_env *env, ani_class, ani_static_method, ani_ref *result,
        const ani_value *args)
    {
        auto &mock = From(env);
        ++mock.staticRefACalls;
        if (mock.staticRefCallStatus != ANI_OK) {
            return mock.staticRefCallStatus;
        }
        RecordStaticArgs(mock, args);
        SetRefResult(result, mock.staticRefResult);
        return ANI_OK;
    }

    static ani_status HandleStaticBooleanV(ani_env *env, ani_class, ani_static_method method,
        ani_boolean *result, va_list args)
    {
        auto &mock = From(env);
        auto id = static_cast<StaticMethodId>(reinterpret_cast<uintptr_t>(method));
        if (id == StaticMethodId::IS_PROMISE) {
            ++mock.isPromiseCalls;
            if (mock.isPromiseCallStatus != ANI_OK) {
                return mock.isPromiseCallStatus;
            }
            *result = mock.isPromiseValue;
            return ANI_OK;
        }
        if (id == StaticMethodId::UNWRAP_RECORD) {
            ++mock.unwrapCalls;
            if (mock.unwrapStatus != ANI_OK) {
                return mock.unwrapStatus;
            }
            ani_ref record = va_arg(args, ani_ref);
            auto destination = reinterpret_cast<AAFwk::WantParams *>(va_arg(args, ani_long));
            if (destination != nullptr && record != nullptr) {
                *destination = Get(record).wantParams;
            }
            *result = mock.unwrapSuccess;
            return ANI_OK;
        }
        *result = ANI_FALSE;
        return ANI_OK;
    }

    void InitStaticCalls()
    {
        api_.Class_CallStaticMethod_Void_V = HandleStaticVoidV;
        api_.Class_CallStaticMethod_Void_A = HandleStaticVoidA;
        api_.Class_CallStaticMethod_Ref_V = HandleStaticRefV;
        api_.Class_CallStaticMethod_Ref_A = HandleStaticRefA;
        api_.Class_CallStaticMethod_Boolean_V = HandleStaticBooleanV;
    }

    __ani_interaction_api api_ {};
};
} // namespace OHOS::AbilityRuntime
#endif // OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_H
