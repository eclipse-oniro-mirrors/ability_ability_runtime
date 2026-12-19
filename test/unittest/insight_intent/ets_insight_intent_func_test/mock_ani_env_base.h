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

#ifndef OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_BASE_H
#define OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_BASE_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "ani.h"
#include "want_params.h"
namespace OHOS::AbilityRuntime {
class MockInsightIntentAniEnvBase : public ani_env {
public:
    struct Value {
        bool isString = false;
        std::string text;
        std::string instanceClass;
        std::map<std::string, ani_ref> properties;
        std::map<std::string, ani_long> numbers;
        AAFwk::WantParams wantParams;
    };

    enum class MethodId : uintptr_t {
        NONE = 0,
        RECORD_GET = 1,
        RECORD_SET = 2,
        CALL_PROMISE = 3,
        CTOR = 4,
        UNKNOWN = 5,
    };

    enum class StaticMethodId : uintptr_t {
        NONE = 0,
        TARGET = 1,
        IS_PROMISE = 2,
        UNWRAP_RECORD = 3,
        UNKNOWN = 4,
    };

    ani_object NewObject()
    {
        values_.push_back(std::make_unique<Value>());
        return reinterpret_cast<ani_object>(values_.back().get());
    }

    ani_object NewTypedObject(const std::string &className)
    {
        auto object = NewObject();
        Get(object).instanceClass = className;
        return object;
    }

    ani_string NewString(const std::string &text)
    {
        auto object = NewObject();
        Get(object).isString = true;
        Get(object).text = text;
        Get(object).instanceClass = "std.core.String";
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

    ani_method RecordGetMethod() const
    {
        return reinterpret_cast<ani_method>(static_cast<uintptr_t>(MethodId::RECORD_GET));
    }

    static ani_status GetStatus(const std::map<std::string, ani_status> &statusMap, const char *name)
    {
        if (name == nullptr) {
            return ANI_OK;
        }
        const auto it = statusMap.find(name);
        return it == statusMap.end() ? ANI_OK : it->second;
    }

    // Configurable failures.
    std::map<std::string, ani_status> findClassStatus;
    std::map<std::string, ani_status> findMethodStatus;
    std::map<std::string, ani_status> findStaticMethodStatus;
    std::set<std::string> nullMethodNames;
    bool staticMethodReturnNull = false;
    std::map<std::string, ani_status> setFieldLongStatus;
    std::map<std::string, ani_status> getFieldLongStatus;
    std::map<std::string, ani_status> setPropertyStatus;
    std::map<std::string, ani_status> getPropertyStatus;
    std::vector<ani_status> bindNativeMethodsQueue;
    ani_status bindNativeMethodsStatus = ANI_OK;
    ani_status objectNewStatus = ANI_OK;
    ani_status stringNewStatus = ANI_OK;
    ani_status instanceOfStatus = ANI_OK;
    ani_status refIsUndefinedStatus = ANI_OK;
    ani_status globalRefCreateStatus = ANI_OK;
    ani_status recordGetStatus = ANI_OK;
    ani_status recordSetStatus = ANI_OK;
    ani_status callPromiseStatus = ANI_OK;
    ani_status isPromiseCallStatus = ANI_OK;
    ani_status staticVoidCallStatus = ANI_OK;
    ani_status staticRefCallStatus = ANI_OK;
    ani_status unwrapStatus = ANI_OK;
    ani_boolean isPromiseValue = ANI_FALSE;
    ani_boolean unwrapSuccess = ANI_TRUE;
    ani_ref staticRefResult = nullptr;
    AAFwk::WantParams objectNewWantParams;

    // Observations.
    int findClassCalls = 0;
    int bindNativeMethodsCalls = 0;
    std::vector<std::string> boundMethodNames;
    int objectNewCalls = 0;
    int stringNewCalls = 0;
    int recordGetCalls = 0;
    int recordSetCalls = 0;
    int callPromiseCalls = 0;
    int isPromiseCalls = 0;
    int unwrapCalls = 0;
    int staticVoidCalls = 0;
    int staticVoidACalls = 0;
    int staticRefCalls = 0;
    int staticRefACalls = 0;
    int globalRefCreateCalls = 0;
    int globalRefDeleteCalls = 0;
    ani_ref lastPromiseArg = nullptr;
    bool lastStaticCallHadArgs = false;
    ani_ref lastStaticCallFirstArg = nullptr;

    uintptr_t ClassIdFor(const std::string &name)
    {
        const auto it = classIds_.find(name);
        if (it != classIds_.end()) {
            return it->second;
        }
        uintptr_t id = nextClassId_++;
        classIds_[name] = id;
        classNames_[id] = name;
        return id;
    }

    std::vector<std::unique_ptr<Value>> values_;
    std::map<std::string, uintptr_t> classIds_;
    std::map<uintptr_t, std::string> classNames_;
    uintptr_t nextClassId_ = 1;
    ani_ref undefined_ = nullptr;
};
} // namespace OHOS::AbilityRuntime
#endif // OHOS_ABILITY_RUNTIME_ETS_FUNC_EXECUTOR_MOCK_ANI_ENV_BASE_H
