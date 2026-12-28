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

#include "residentprocessmanagerfourteenth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "resident_process_manager.h"
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace AAFwk {
// ResidentAbilityInfoGuard's out-of-line methods are internal to the service and
// localized by libabilityms.map (not exported from libabilityms.so). Define them
// here for the fuzzer; they only rely on the exported ResidentProcessManager
// symbols (PutResidentAbility / RemoveResidentAbility).
ResidentAbilityInfoGuard::ResidentAbilityInfoGuard(const std::string &bundleName,
    const std::string &abilityName, int32_t userId)
{
    residentId_ = DelayedSingleton<ResidentProcessManager>::GetInstance()->PutResidentAbility(bundleName,
        abilityName, userId);
}

ResidentAbilityInfoGuard::~ResidentAbilityInfoGuard()
{
    if (residentId_ != -1) {
        DelayedSingleton<ResidentProcessManager>::GetInstance()->RemoveResidentAbility(residentId_);
    }
}

void ResidentAbilityInfoGuard::SetResidentAbilityInfo(const std::string &bundleName,
    const std::string &abilityName, int32_t userId)
{
    if (residentId_ != -1) {
        return;
    }
    residentId_ = DelayedSingleton<ResidentProcessManager>::GetInstance()->PutResidentAbility(bundleName,
        abilityName, userId);
}
}  // namespace AAFwk

namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t userId = fdp.ConsumeIntegral<int32_t>();

    // ResidentAbilityInfoGuard: parameterized ctor + dtor
    {
        ResidentAbilityInfoGuard guard(bundleName, abilityName, userId);
    }
    // ResidentAbilityInfoGuard: default ctor + SetResidentAbilityInfo + dtor
    {
        ResidentAbilityInfoGuard guard;
        guard.SetResidentAbilityInfo(bundleName, abilityName, userId);
    }

    auto residentProcessManager = std::make_shared<ResidentProcessManager>();
    bool updateEnable = fdp.ConsumeBool();

    // private SetResidentProcessEnabledInner
    residentProcessManager->SetResidentProcessEnabledInner(bundleName, updateEnable);

    // private UpdateResidentProcessesStatus
    residentProcessManager->UpdateResidentProcessesStatus(bundleName, fdp.ConsumeBool(), updateEnable);

    // private AddFailedResidentAbility
    residentProcessManager->AddFailedResidentAbility(bundleName, abilityName, userId);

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