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

#include "skillexecuteparam_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#include "skill_execute_param.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string skillName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string scriptPath = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string functionName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    SkillExecuteParam param;
    param.bundleName_ = bundleName;
    param.moduleName_ = moduleName;
    param.skillName_ = skillName;
    param.scriptPath_ = scriptPath;
    param.functionName_ = functionName;
    param.hapPath_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    param.requestCode_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    param.toolCallId_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    param.skillArgs_ = std::make_shared<AAFwk::WantParams>();
    param.SrcEntriesToString();

    Parcel parcel;
    param.Marshalling(parcel);
    param.ReadFromParcel(parcel);

    Parcel readParcel;
    readParcel.WriteString16(u"bundle");
    readParcel.WriteInt32(fdp.ConsumeIntegral<int32_t>());
    SkillExecuteParam *unmarshalled = SkillExecuteParam::Unmarshalling(readParcel);
    if (unmarshalled != nullptr) {
        delete unmarshalled;
    }

    std::vector<std::string> srcEntries;
    size_t srcCount = fdp.ConsumeIntegralInRange<size_t>(0, 4);
    for (size_t i = 0; i < srcCount; ++i) {
        srcEntries.emplace_back(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    }

    // IsSkillExecute
    Want want;
    want.SetParam(SKILL_EXECUTE_PARAM_SKILL_NAME, skillName);
    want.SetParam(SKILL_EXECUTE_PARAM_BUNDLE_NAME, bundleName);
    want.SetParam(SKILL_EXECUTE_PARAM_MODULE_NAME, moduleName);
    SkillExecuteParam::IsSkillExecute(want);

    // GenerateFromWant
    SkillExecuteParam fromWant;
    SkillExecuteParam::GenerateFromWant(want, fromWant);

    // RemoveSkillParam
    SkillExecuteParam::RemoveSkillParam(want);

    // WriteToWant
    Want dstWant;
    SkillExecuteParam::WriteToWant(dstWant, bundleName, moduleName, skillName, scriptPath, functionName,
        std::make_shared<AAFwk::WantParams>(), srcEntries,
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));

    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}