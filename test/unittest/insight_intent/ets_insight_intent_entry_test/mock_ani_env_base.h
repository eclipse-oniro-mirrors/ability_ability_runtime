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

#ifndef OHOS_ABILITY_RUNTIME_ETS_ENTRY_EXECUTOR_MOCK_ANI_ENV_BASE_H
#define OHOS_ABILITY_RUNTIME_ETS_ENTRY_EXECUTOR_MOCK_ANI_ENV_BASE_H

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
class MockInsightIntentAniEnvBase : public ani_env {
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

    std::vector<std::unique_ptr<Value>> values_;
    ani_ref undefined_ = nullptr;
    ani_ref null_ = nullptr;
};
} // namespace OHOS::AbilityRuntime
#endif // OHOS_ABILITY_RUNTIME_ETS_ENTRY_EXECUTOR_MOCK_ANI_ENV_BASE_H
