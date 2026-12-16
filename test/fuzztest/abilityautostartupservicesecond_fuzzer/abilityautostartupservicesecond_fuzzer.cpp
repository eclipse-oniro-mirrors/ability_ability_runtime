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

#include "abilityautostartupservicesecond_fuzzer.h"

#include <cstdint>
#include <memory>
#include <string>

#define private public
#define protected public
#include "ability_auto_startup_service.h"
#undef protected
#undef private

#include "ability_record.h"

#include <fuzzer/FuzzedDataProvider.h>

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr uint32_t U32_MIN_SIZE = 4;
constexpr size_t STRING_MAX = 128;
} // namespace

std::shared_ptr<AbilityRecord> GetFuzzAbilityRecord()
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    return AbilityRecord::CreateAbilityRecord(abilityRequest);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto service = std::make_shared<AbilityRuntime::AbilityAutoStartupService>();

    AbilityRuntime::AutoStartupInfo info;
    info.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.abilityName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.appCloneIndex = fdp.ConsumeIntegral<int32_t>();
    info.userId = fdp.ConsumeIntegral<int32_t>();
    info.setterUserId = fdp.ConsumeIntegral<int32_t>();
    info.accessTokenId = fdp.ConsumeRandomLengthString(STRING_MAX);

    bool flag = fdp.ConsumeBool();
    bool isHiddenStart = fdp.ConsumeBool();

    // EDM set / cancel.
    (void)service->SetApplicationAutoStartupByEDM(info, flag, isHiddenStart);
    (void)service->CancelApplicationAutoStartupByEDM(info, flag);

    // Hidden start auto-startup application.
    Want want;
    want.SetAction("action.fuzz");
    want.SetParam("fuzzKey", fdp.ConsumeRandomLengthString(STRING_MAX));
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    (void)service->HiddenStartAutoStartupApp(want, userId);

    // Hidden start check task.
    std::shared_ptr<AbilityRecord> abilityRecord = GetFuzzAbilityRecord();
    std::function<void()> task = service->CreateHiddenStartCheckTask(abilityRecord);
    if (task) {
        task();
    }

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