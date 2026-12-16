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

#include "modularobjectutils_fuzzer.h"

#include <cstdint>
#include <memory>
#include <string>

#include "modular_object_utils.h"
#include "ability_fuzz_util.h"

#include <fuzzer/FuzzedDataProvider.h>

using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
constexpr uint32_t U32_MIN_SIZE = 4;
constexpr size_t STRING_MAX = 128;
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    AAFwk::AbilityRequest abilityRequest;
    AppExecFwk::AbilityFuzzUtil::GenerateAbilityRequestInfo(fdp, abilityRequest);

    // Static helpers in ModularObjectUtils.
    (void)AAFwk::ModularObjectUtils::CheckRateLimit();
    (void)AAFwk::ModularObjectUtils::CheckPermission(abilityRequest);
    (void)AAFwk::ModularObjectUtils::QueryConfig(abilityRequest);
    (void)AAFwk::ModularObjectUtils::CheckLimits(fdp.ConsumeIntegral<int32_t>(),
        fdp.ConsumeIntegral<int32_t>());

    pid_t outPid = 0;
    sptr<IRemoteObject> callerToken = nullptr;
    (void)AAFwk::ModularObjectUtils::GetPidToCheckByCallerToken(callerToken, outPid);

    std::shared_ptr<AAFwk::BaseExtensionRecord> targetService = nullptr;
    std::string serviceKey = fdp.ConsumeRandomLengthString(STRING_MAX);
    (void)AAFwk::ModularObjectUtils::SetupNewRecord(abilityRequest, targetService, serviceKey);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr) {
        return 0;
    }

    /* Validate the length of size */
    if (size < OHOS::U32_MIN_SIZE) {
        return 0;
    }

    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}