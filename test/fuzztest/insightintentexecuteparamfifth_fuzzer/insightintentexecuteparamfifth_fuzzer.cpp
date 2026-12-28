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

#include "insightintentexecuteparamfifth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>
#include <vector>

#include "insight_intent_execute_param.h"

#include "want.h"
#include "want_params_wrapper.h"
#include "array_wrapper.h"
#include "int_wrapper.h"
#include "string_wrapper.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

void ExerciseEncodeDecode(FuzzedDataProvider &fdp)
{
    InsightIntentParam param;
    param.paramName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    param.type = fdp.ConsumeBool() ? ParamType::STRING : ParamType::INTEGER;
    param.isRequired = fdp.ConsumeBool();
    std::string encoded = EncodeMethodParam(param);

    InsightIntentParam decoded;
    DecodeMethodParam(encoded, decoded);
    DecodeMethodParam(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH), decoded);
    GetMethodParamName(encoded);
    GetMethodParamName(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
}

void ExerciseFileEntityUrisAndFlags(FuzzedDataProvider &fdp)
{
    Want want;
    std::vector<std::vector<std::string>> uriGroups;
    std::vector<int32_t> flags;
    InsightIntentExecuteParam::GetFileEntityUrisAndFlags(want, uriGroups, flags);

    WantParams entity;
    entity.SetParam("entityId", String::Box("OHOS_FILE_ENTITY"));
    size_t size = 2;
    sptr<IArray> array = sptr<Array>::MakeSptr(size, g_IID_IString);
    if (array != nullptr) {
        array->Set(0, String::Box("file:///data/fuzz" +
            std::to_string(fdp.ConsumeIntegral<uint32_t>())));
        array->Set(1, String::Box(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH)));
        entity.SetParam("uris", array);
    }
    entity.SetParam("flags", Integer::Box(fdp.ConsumeBool() ? 0x1 : 0x2));

    WantParams insightIntentParam;
    insightIntentParam.SetParam("entity_a", WantParamWrapper::Box(entity));
    WantParams wantParams;
    wantParams.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_PARAM,
        WantParamWrapper::Box(insightIntentParam));
    want.SetParams(wantParams);

    InsightIntentExecuteParam::GetFileEntityUrisAndFlags(want, uriGroups, flags);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    ExerciseEncodeDecode(fdp);
    ExerciseFileEntityUrisAndFlags(fdp);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}