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

#include "mainelementutilsthird_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#include "ability_fuzz_util.h"
#include "main_element_utils.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    HapModuleInfo hapModuleInfo;
    AbilityFuzzUtil::GenerateHapModuleInfo(fdp, hapModuleInfo);
    std::string processName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string mainElement;
    bool isDataAbility = fdp.ConsumeBool();
    std::string uriStr;
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    MainElementUtils::CheckMainElement(hapModuleInfo, processName, mainElement, isDataAbility, uriStr, userId);

    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    MainElementUtils::UpdateMainElement(bundleName, moduleName, mainElement, fdp.ConsumeBool(), userId);

    std::string abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    MainElementUtils::IsMainUIAbility(bundleName, abilityName, userId);

    AbilityRuntime::LoadParam loadParam;
    MainElementUtils::SetMainUIAbilityKeepAliveFlag(fdp.ConsumeBool(), bundleName, loadParam);

    BundleInfo bundleInfo;
    AbilityFuzzUtil::GetRandomBundleInfo(fdp, bundleInfo);
    MainElementUtils::CheckMainUIAbility(bundleInfo, mainElement);
    MainElementUtils::CheckStatusBarAbility(bundleInfo);
    MainElementUtils::CheckAppServiceExtension(bundleInfo, mainElement);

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