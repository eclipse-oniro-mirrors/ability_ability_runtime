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

#ifndef OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_ENTRY_MOCK_ANI_ENV_H
#define OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_ENTRY_MOCK_ANI_ENV_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ani.h"
#include "want_params.h"

namespace OHOS::AbilityRuntime {
// Emulates only the ANI runtime boundary required by EtsInsightIntentEntry.
// All production logic under test (entry executor, ets_insight_intent_utils,
// ets_insight_intent_context and ani_common) is linked against this mock.
class MockInsightIntentAniEnv : public ani_env {
public:
    struct Value {
        bool isString = false;
        std::string text;
        std::map<std::string, ani_ref> properties;
        std::map<std::string, ani_long> numbers;
        AAFwk::WantParams wantParams;
    };

    enum class MethodId : uintptr_t {
        NONE = 0,
        RECORD_GET = 1,
        RECORD_SET = 2,
        ON_EXECUTE = 3,
        CHECK_PROMISE = 4,
        CALL_PROMISE = 5,
        CTOR = 6,
        UNKNOWN = 7,
    };

    MockInsightIntentAniEnv()
    {
        c_api = &api_;
        undefined_ = NewObject();
        null_ = NewObject();
        InitProperties();
        InitStrings();
        InitClasses();
        InitObjectApi();
        InitCalls();
        InitEnums();
        InitWantParams();
    }

    ani_object NewObject()
    {
        values_.push_back(std::make_unique<Value>());
        return reinterpret_cast<ani_object>(values_.back().get());
    }

    ani_string NewString(const std::string &text)
    {
        auto object = NewObject();
        Get(object).isString = true;
        Get(object).text = text;
        return reinterpret_cast<ani_string>(object);
    }

    static Value &Get(ani_ref ref)
    {
        if (ref == nullptr) {
            static Value defaultValue;
            return defaultValue;
        }
        return *reinterpret_cast<Value *>(ref);
    }

    ani_ref Undefined() const
    {
        return undefined_;
    }

    ani_ref Null() const
    {
        return null_;
    }

    static ani_status GetStatus(const std::map<std::string, ani_status> &statusMap, const char *name)
    {
        if (name == nullptr) {
            return ANI_OK;
        }
        const auto it = statusMap.find(name);
        return it == statusMap.end() ? ANI_OK : it->second;
    }

    // Failure injection knobs used by the test cases.
    std::map<std::string, ani_status> findClassStatus;
    std::map<std::string, ani_status> findMethodStatus;
    std::map<std::string, ani_status> findEnumStatus;
    std::map<std::string, ani_status> setFieldRefStatus;
    std::map<std::string, ani_status> setFieldLongStatus;
    std::map<std::string, ani_status> setPropertyStatus;
    std::map<std::string, ani_status> getPropertyStatus;
    std::map<std::string, ani_status> getFieldLongStatus;
    std::vector<ani_status> bindNativeMethodsStatusQueue;
    ani_status bindNativeMethodsStatus = ANI_OK;
    ani_status objectNewStatus = ANI_OK;
    ani_status stringNewStatus = ANI_OK;
    ani_status refIsUndefinedStatus = ANI_OK;
    ani_status globalRefCreateStatus = ANI_OK;
    ani_status enumItemValueStatus = ANI_OK;
    ani_status recordGetStatus = ANI_OK;
    ani_status recordSetStatus = ANI_OK;
    ani_status onExecuteCallStatus = ANI_OK;
    ani_status checkPromiseCallStatus = ANI_OK;
    ani_status callPromiseCallStatus = ANI_OK;
    ani_status unwrapStatus = ANI_OK;
    ani_boolean unwrapSuccess = ANI_TRUE;
    ani_boolean isPromiseResult = ANI_TRUE;
    bool onExecuteReturnNull = false;
    ani_ref onExecuteResult = nullptr;
    std::vector<ani_int> enumValues = {0, 1, 2, 3};

    // Call counters and observations used by assertions.
    int findClassCalls = 0;
    int bindNativeMethodsCalls = 0;
    std::vector<std::string> boundMethodNames;
    int objectNewCalls = 0;
    int stringNewCalls = 0;
    int setContextFieldCalls = 0;
    int setNativeExecutorCalls = 0;
    int onExecuteCalls = 0;
    int checkPromiseCalls = 0;
    int callPromiseCalls = 0;
    int recordGetCalls = 0;
    int recordSetCalls = 0;
    int globalRefCreateCalls = 0;
    int globalRefDeleteCalls = 0;
    int findEnumCalls = 0;
    int enumItemIndexCalls = 0;
    ani_ref lastPromiseArg = nullptr;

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
        if (std::strcmp(name, "onExecute") == 0) {
            return MethodId::ON_EXECUTE;
        }
        if (std::strcmp(name, "checkPromise") == 0) {
            return MethodId::CHECK_PROMISE;
        }
        if (std::strcmp(name, "callPromise") == 0) {
            return MethodId::CALL_PROMISE;
        }
        if (std::strcmp(name, "<ctor>") == 0) {
            return MethodId::CTOR;
        }
        return MethodId::UNKNOWN;
    }

    static ani_method IdToMethod(MethodId id)
    {
        return reinterpret_cast<ani_method>(static_cast<uintptr_t>(id));
    }

    static MethodId MethodToId(ani_method method)
    {
        return static_cast<MethodId>(reinterpret_cast<uintptr_t>(method));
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
            *result = (ref == mock.null_) ? ANI_TRUE : ANI_FALSE;
            return ANI_OK;
        };
        api_.EnumItem_GetValue_Int = [](ani_env *env, ani_enum_item item, ani_int *result) {
            auto &mock = From(env);
            if (mock.enumItemValueStatus != ANI_OK) {
                return mock.enumItemValueStatus;
            }
            *result = static_cast<ani_int>(Get(item).numbers.at("value"));
            return ANI_OK;
        };
    }

    void InitStrings()
    {
        api_.String_GetUTF8Size = [](ani_env *env, ani_string str, ani_size *size) {
            auto &mock = From(env);
            (void)mock;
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
        InitClassLookups();
        InitMethodBindings();
        InitMethodLookups();
        InitReferences();
    }

    void InitClassLookups()
    {
        api_.FindClass = [](ani_env *env, const char *name, ani_class *result) {
            auto &mock = From(env);
            ++mock.findClassCalls;
            auto status = GetStatus(mock.findClassStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            *result = reinterpret_cast<ani_class>(1);
            return ANI_OK;
        };
        api_.FindEnum = [](ani_env *env, const char *name, ani_enum *result) {
            auto &mock = From(env);
            ++mock.findEnumCalls;
            auto status = GetStatus(mock.findEnumStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            *result = reinterpret_cast<ani_enum>(1);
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
            if (!mock.bindNativeMethodsStatusQueue.empty()) {
                auto status = mock.bindNativeMethodsStatusQueue.front();
                mock.bindNativeMethodsStatusQueue.erase(mock.bindNativeMethodsStatusQueue.begin());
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
            *result = IdToMethod(ToMethodId(name));
            return ANI_OK;
        };
        api_.Class_FindField = [](ani_env *, ani_class, const char *name, ani_field *result) {
            *result = reinterpret_cast<ani_field>(const_cast<char *>(name));
            return ANI_OK;
        };
        api_.Class_FindStaticMethod = [](ani_env *, ani_class, const char *, const char *,
            ani_static_method *result) {
            *result = reinterpret_cast<ani_static_method>(1);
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

    void InitObjectApi()
    {
        InitObjectCreation();
        InitObjectFields();
        InitObjectGetters();
    }

    void InitObjectCreation()
    {
        api_.Object_New_V = [](ani_env *env, ani_class, ani_method, ani_object *result, va_list) {
            auto &mock = From(env);
            ++mock.objectNewCalls;
            if (mock.objectNewStatus != ANI_OK) {
                return mock.objectNewStatus;
            }
            *result = mock.NewObject();
            return ANI_OK;
        };
        api_.Object_SetField_Long = [](ani_env *, ani_object object, ani_field field, ani_long value) {
            Get(object).numbers[reinterpret_cast<const char *>(field)] = value;
            return ANI_OK;
        };
        api_.Object_SetField_Int = [](ani_env *, ani_object object, ani_field field, ani_int value) {
            Get(object).numbers[reinterpret_cast<const char *>(field)] = value;
            return ANI_OK;
        };
    }

    void InitObjectFields()
    {
        api_.Object_SetFieldByName_Ref = [](ani_env *env, ani_object object, const char *name,
            ani_ref value) {
            auto &mock = From(env);
            if (std::strcmp(name, "context") == 0) {
                ++mock.setContextFieldCalls;
            }
            auto status = GetStatus(mock.setFieldRefStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            Get(object).properties[name] = value;
            return ANI_OK;
        };
        api_.Object_SetFieldByName_Long = [](ani_env *env, ani_object object, const char *name,
            ani_long value) {
            auto &mock = From(env);
            if (std::strcmp(name, "nativeExecutor") == 0) {
                ++mock.setNativeExecutorCalls;
            }
            auto status = GetStatus(mock.setFieldLongStatus, name);
            if (status != ANI_OK) {
                return status;
            }
            Get(object).numbers[name] = value;
            return ANI_OK;
        };
    }

    void InitObjectGetters()
    {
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
        api_.Object_GetField_Long = [](ani_env *, ani_object object, ani_field field, ani_long *result) {
            const auto &numbers = Get(object).numbers;
            const auto it = numbers.find(reinterpret_cast<const char *>(field));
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
        auto id = MethodToId(method);
        if (id == MethodId::RECORD_GET) {
            ++mock.recordGetCalls;
            if (mock.recordGetStatus != ANI_OK) {
                return mock.recordGetStatus;
            }
            ani_ref key = va_arg(args, ani_ref);
            if (key == nullptr) {
                SetRefResult(result, nullptr);
                return ANI_INVALID_ARGS;
            }
            const auto &props = Get(object).properties;
            const auto it = props.find(Get(key).isString ? Get(key).text : std::string());
            SetRefResult(result, it == props.end() ? nullptr : it->second);
            return it == props.end() ? ANI_NOT_FOUND : ANI_OK;
        }
        if (id == MethodId::ON_EXECUTE) {
            ++mock.onExecuteCalls;
            if (mock.onExecuteCallStatus != ANI_OK) {
                return mock.onExecuteCallStatus;
            }
            ani_ref value = mock.onExecuteReturnNull ? nullptr :
                (mock.onExecuteResult != nullptr ? mock.onExecuteResult : mock.NewObject());
            SetRefResult(result, value);
            return ANI_OK;
        }
        SetRefResult(result, nullptr);
        return ANI_OK;
    }

    static ani_status HandleCallMethodVoid(ani_env *env, ani_object object, ani_method method, va_list args)
    {
        auto &mock = From(env);
        auto id = MethodToId(method);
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
            if (mock.callPromiseCallStatus != ANI_OK) {
                return mock.callPromiseCallStatus;
            }
            mock.lastPromiseArg = va_arg(args, ani_ref);
            return ANI_OK;
        }
        return ANI_OK;
    }

    static ani_status HandleCallMethodBoolean(ani_env *env, ani_object, ani_method method,
        ani_boolean *result, va_list)
    {
        auto &mock = From(env);
        if (MethodToId(method) == MethodId::CHECK_PROMISE) {
            ++mock.checkPromiseCalls;
            if (mock.checkPromiseCallStatus != ANI_OK) {
                return mock.checkPromiseCallStatus;
            }
            *result = mock.isPromiseResult;
            return ANI_OK;
        }
        *result = ANI_FALSE;
        return ANI_OK;
    }

    void InitCalls()
    {
        api_.Object_CallMethod_Ref_V = HandleCallMethodRef;
        api_.Object_CallMethod_Void_V = HandleCallMethodVoid;
        api_.Object_CallMethod_Boolean_V = HandleCallMethodBoolean;
    }

    void InitEnums()
    {
        api_.Enum_GetEnumItemByIndex = [](ani_env *env, ani_enum, ani_size index,
            ani_enum_item *result) {
            auto &mock = From(env);
            ++mock.enumItemIndexCalls;
            if (index >= mock.enumValues.size()) {
                return ANI_OUT_OF_RANGE;
            }
            auto item = mock.NewObject();
            Get(item).numbers["value"] = static_cast<ani_long>(mock.enumValues[index]);
            *result = reinterpret_cast<ani_enum_item>(item);
            return ANI_OK;
        };
    }

    void InitWantParams()
    {
        api_.Class_CallStaticMethod_Boolean_V = [](ani_env *env, ani_class, ani_static_method,
            ani_boolean *result, va_list args) {
            auto &mock = From(env);
            if (mock.unwrapStatus != ANI_OK) {
                return mock.unwrapStatus;
            }
            auto record = va_arg(args, ani_ref);
            auto destination = reinterpret_cast<AAFwk::WantParams *>(va_arg(args, ani_long));
            if (destination != nullptr && record != nullptr) {
                *destination = Get(record).wantParams;
            }
            *result = mock.unwrapSuccess;
            return ANI_OK;
        };
    }

    __ani_interaction_api api_ {};
    std::vector<std::unique_ptr<Value>> values_;
    ani_ref undefined_ = nullptr;
    ani_ref null_ = nullptr;
};
} // namespace OHOS::AbilityRuntime
#endif // OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_ENTRY_MOCK_ANI_ENV_H
