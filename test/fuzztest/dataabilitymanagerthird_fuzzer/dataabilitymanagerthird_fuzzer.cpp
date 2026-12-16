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

#include "dataabilitymanagerthird_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>

#define private public
#include "data_ability_manager.h"
#undef private

#include "ability_record.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

AbilityRequest CreateDataAbilityRequest()
{
    AbilityRequest request;
    request.appInfo.bundleName = "com.example.fuzzTest";
    request.abilityInfo.name = "DataAbility";
    request.abilityInfo.type = AbilityType::DATA;
    return request;
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto mgr = std::make_shared<DataAbilityManager>();
    bool isNotHap = fdp.ConsumeBool();
    std::string funcName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t line = fdp.ConsumeIntegral<int32_t>();

    // Populate the record's underlying ability so GetToken() returns a
    // non-null client, exercising the non-null branch of
    // ReportDataAbilityAcquired that the reference fuzzer never reaches.
    auto request = CreateDataAbilityRequest();
    auto record = std::make_shared<DataAbilityRecord>(request);
    auto ability = AbilityRecord::CreateAbilityRecord(request);
    if (ability) {
        record->ability_ = ability;
    }
    sptr<IRemoteObject> client = record->GetToken();

    sptr<IRemoteObject> nullClient;
    mgr->ReportDataAbilityAcquired(nullClient, isNotHap, record);
    mgr->ReportDataAbilityReleased(nullClient, isNotHap, record);
    mgr->ReportDataAbilityAcquired(client, false, record);
    mgr->ReportDataAbilityAcquired(client, true, record);
    mgr->ReportDataAbilityReleased(client, false, record);
    mgr->ReportDataAbilityReleased(client, true, record);

    // Directly exercise DumpLocked for both the "func" and plain-dump logs.
    mgr->DumpLocked(nullptr, line);
    mgr->DumpLocked(funcName.c_str(), -1);
    mgr->DumpLocked(funcName.c_str(), line);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}