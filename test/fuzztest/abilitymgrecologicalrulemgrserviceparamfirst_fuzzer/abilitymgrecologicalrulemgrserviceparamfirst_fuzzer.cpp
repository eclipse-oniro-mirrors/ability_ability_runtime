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

#include "abilitymgrecologicalrulemgrserviceparamfirst_fuzzer.h"
#include "ability_record.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "ecological_rule/ability_ecological_rule_mgr_service_param.h"
#include "ecological_rule/ability_ecological_rule_mgr_service_interface.h"
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;
using namespace OHOS::EcologicalRuleMgrService;

namespace OHOS {
void ExerciseExperienceRuleUnmarshalling(FuzzedDataProvider *fdp)
{
    // AbilityExperienceRule::Unmarshalling (not covered by the reference fuzzer).
    Parcel ruleParcel;
    ruleParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    ruleParcel.WriteString(fdp->ConsumeRandomLengthString());
    ruleParcel.WriteParcelable(nullptr);
    ruleParcel.WriteBool(fdp->ConsumeBool());
    ruleParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    auto *unmarshalledRule = AbilityExperienceRule::Unmarshalling(ruleParcel);
    if (unmarshalledRule != nullptr) {
        delete unmarshalledRule;
        unmarshalledRule = nullptr;
    }

    // Empty parcel Unmarshalling (early failure path).
    Parcel emptyRuleParcel;
    auto *emptyRule = AbilityExperienceRule::Unmarshalling(emptyRuleParcel);
    if (emptyRule != nullptr) {
        delete emptyRule;
        emptyRule = nullptr;
    }
}

void ExerciseCallerInfoUnmarshalling(FuzzedDataProvider *fdp)
{
    // AbilityCallerInfo::Unmarshalling + DoMarshallingTwo + ToString (not covered by reference).
    Parcel callerParcel;
    callerParcel.WriteString(fdp->ConsumeRandomLengthString());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteString(fdp->ConsumeRandomLengthString());
    callerParcel.WriteString(fdp->ConsumeRandomLengthString());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteString(fdp->ConsumeRandomLengthString());
    callerParcel.WriteString(fdp->ConsumeRandomLengthString());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    callerParcel.WriteInt32(fdp->ConsumeIntegral<int32_t>());
    auto *unmarshalledCaller = AbilityCallerInfo::Unmarshalling(callerParcel);
    if (unmarshalledCaller != nullptr) {
        Parcel roundTrip;
        unmarshalledCaller->Marshalling(roundTrip);
        unmarshalledCaller->DoMarshallingTwo(roundTrip);
        (void)unmarshalledCaller->ToString();
        delete unmarshalledCaller;
        unmarshalledCaller = nullptr;
    }

    // Empty parcel Unmarshalling (early failure path).
    Parcel emptyCallerParcel;
    auto *emptyCaller = AbilityCallerInfo::Unmarshalling(emptyCallerParcel);
    if (emptyCaller != nullptr) {
        delete emptyCaller;
        emptyCaller = nullptr;
    }
}

bool DoSomethingInterestingWithMyAPI(FuzzedDataProvider *fdp)
{
    ExerciseExperienceRuleUnmarshalling(fdp);
    ExerciseCallerInfoUnmarshalling(fdp);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    FuzzedDataProvider fdp(data, size);
    OHOS::DoSomethingInterestingWithMyAPI(&fdp);
    return 0;
}