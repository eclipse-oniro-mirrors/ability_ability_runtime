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

#include "missionabilityrecord_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#include "ability_record.h"

#define private public
#define protected public
#include "mission_ability_record.h"
#undef protected
#undef private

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
    std::string abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    AbilityRequest abilityRequest;
    ElementName element(bundleName, abilityName, "entry");
    abilityRequest.want.SetElement(element);
    abilityRequest.want.SetBundle(bundleName);
    abilityRequest.abilityInfo.bundleName = bundleName;
    abilityRequest.abilityInfo.name = abilityName;
    abilityRequest.appInfo.bundleName = bundleName;
    abilityRequest.appInfo.label = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    abilityRequest.requestCode = fdp.ConsumeIntegral<int>();

    // CreateAbilityRecord
    auto missionRecord = MissionAbilityRecord::CreateAbilityRecord(abilityRequest);
    if (missionRecord != nullptr) {
        // GetAbilityRecordType
        missionRecord->GetAbilityRecordType();

        // SetAbilityForegroundingFlag
        missionRecord->SetAbilityForegroundingFlag();

        // IsNeedBackToOtherMissionStack / SetNeedBackToOtherMissionStack
        missionRecord->IsNeedBackToOtherMissionStack();
        missionRecord->SetNeedBackToOtherMissionStack(fdp.ConsumeBool());

        // other mission stack ability record
        auto other = MissionAbilityRecord::CreateAbilityRecord(abilityRequest);
        missionRecord->SetOtherMissionStackAbilityRecord(other);
        missionRecord->GetOtherMissionStackAbilityRecord();

        // pre / next ability record
        missionRecord->SetPreAbilityRecord(other);
        missionRecord->GetPreAbilityRecord();
        missionRecord->SetNextAbilityRecord(other);
        missionRecord->GetNextAbilityRecord();

        // GetLabel
        missionRecord->GetLabel();

        // Dump
        std::vector<std::string> info;
        missionRecord->Dump(info);
    }

    // FromBaseRecord
    auto baseRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (baseRecord != nullptr) {
        auto converted = MissionAbilityRecord::FromBaseRecord(baseRecord);
        if (converted != nullptr) {
            converted->GetAbilityRecordType();
        }
    }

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
