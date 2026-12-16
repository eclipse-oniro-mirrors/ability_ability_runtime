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

#include "kioskmanagersecond_fuzzer.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ability_record.h"
#include "kiosk_manager.h"

#include <fuzzer/FuzzedDataProvider.h>

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr uint32_t U32_MIN_SIZE = 4;
constexpr size_t STRING_MAX = 64;
constexpr size_t LIST_MAX = 8;
constexpr int32_t APP_STATE_MAX = static_cast<int32_t>(AppState::SUSPENDED);
} // namespace

std::vector<std::string> GenerateAppList(FuzzedDataProvider& fdp)
{
    size_t count = fdp.ConsumeIntegralInRange<size_t>(0, LIST_MAX);
    std::vector<std::string> appList;
    appList.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        appList.emplace_back(fdp.ConsumeRandomLengthString(STRING_MAX));
    }
    return appList;
}

sptr<Token> GetFuzzAbilityToken()
{
    sptr<Token> token = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.kioskFuzz";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (abilityRecord) {
        token = abilityRecord->GetToken();
    }
    return token;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    KioskManager& kioskManager = KioskManager::GetInstance();

    std::vector<std::string> appList = GenerateAppList(fdp);
    (void)kioskManager.UpdateKioskApplicationList(appList);
    (void)kioskManager.AddKioskApplicationList(appList);
    (void)kioskManager.DeleteKioskApplicationList(appList);

    sptr<IRemoteObject> token = GetFuzzAbilityToken();
    int32_t kioskType = fdp.ConsumeIntegral<int32_t>();
    (void)kioskManager.EnterKioskMode(token, kioskType);
    KioskExitPolicy exitPolicy = fdp.ConsumeBool() ? KioskExitPolicy::DEFAULT : KioskExitPolicy::CALLER_ONLY;
    (void)kioskManager.EnterKioskModeWithExitPolicy(token, exitPolicy);
    (void)kioskManager.ExitKioskMode(token, fdp.ConsumeBool());

    KioskStatus kioskStatus;
    (void)kioskManager.GetKioskStatus(kioskStatus);
    (void)kioskManager.IsInKioskMode();
    (void)kioskManager.IsInWhiteList(fdp.ConsumeRandomLengthString(STRING_MAX));
    (void)kioskManager.ShouldIntercept(fdp.ConsumeRandomLengthString(STRING_MAX));

    AppInfo appInfo;
    appInfo.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX);
    appInfo.state = static_cast<AppState>(fdp.ConsumeIntegralInRange<int32_t>(0, APP_STATE_MAX));
    appInfo.pid = static_cast<pid_t>(fdp.ConsumeIntegral<int32_t>());
    kioskManager.OnAppStop(appInfo);
    kioskManager.OnAbilityDied(static_cast<pid_t>(fdp.ConsumeIntegral<int32_t>()),
        fdp.ConsumeIntegral<int32_t>());

    std::vector<DialogAppInfo> dialogAppInfos;
    size_t dialogCount = fdp.ConsumeIntegralInRange<size_t>(0, LIST_MAX);
    for (size_t i = 0; i < dialogCount; ++i) {
        DialogAppInfo dialogAppInfo;
        dialogAppInfo.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX);
        dialogAppInfos.emplace_back(dialogAppInfo);
    }
    kioskManager.FilterDialogAppInfos(dialogAppInfos);

    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    size_t abilityCount = fdp.ConsumeIntegralInRange<size_t>(0, LIST_MAX);
    for (size_t i = 0; i < abilityCount; ++i) {
        AppExecFwk::AbilityInfo abilityInfo;
        abilityInfo.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX);
        abilityInfos.emplace_back(abilityInfo);
    }
    kioskManager.FilterAbilityInfos(abilityInfos);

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