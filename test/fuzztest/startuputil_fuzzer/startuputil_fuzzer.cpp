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

#include "startuputil_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>

#include "fuzz_util.h"
#include "startup_util.h"

using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    (void)StartupUtil::BuildAbilityInfoFlag();

    auto extType = static_cast<AppExecFwk::ExtensionAbilityType>(fdp.ConsumeIntegral<int32_t>());
    (void)StartupUtil::IsSupportAppClone(extType);

    AppExecFwk::ExtensionAbilityInfo extensionInfo;
    extensionInfo.name = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    extensionInfo.bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    extensionInfo.moduleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    extensionInfo.srcEntrance = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    extensionInfo.hapPath = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    extensionInfo.type = extType;
    extensionInfo.appIndex = fdp.ConsumeIntegral<int32_t>();
    extensionInfo.uid = fdp.ConsumeIntegral<int32_t>();
    AppExecFwk::AbilityInfo abilityInfo;
    StartupUtil::InitAbilityInfoFromExtension(extensionInfo, abilityInfo);

    // Empty hapPath exercises the else branch of the hapPath copy in InitAbilityInfoFromExtension.
    AppExecFwk::ExtensionAbilityInfo emptyExtensionInfo;
    AppExecFwk::AbilityInfo emptyAbilityInfo;
    StartupUtil::InitAbilityInfoFromExtension(emptyExtensionInfo, emptyAbilityInfo);

    int32_t pid = fdp.ConsumeIntegral<int32_t>();
    bool backFlag = fdp.ConsumeBool();
    int32_t requestCode = fdp.ConsumeIntegral<int32_t>();
    int64_t fullRequestCode = StartupUtil::GenerateFullRequestCode(pid, backFlag, requestCode);
    (void)StartupUtil::ParseFullRequestCode(fullRequestCode);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}