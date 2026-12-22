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

#include "abilityautostartupdatamanagersixth_fuzzer.h"

#include <cstdint>
#include <string>
#include <vector>

#define private public
#include "ability_auto_startup_data_manager.h"
#undef private

#include <fuzzer/FuzzedDataProvider.h>

namespace OHOS {
namespace {
constexpr uint32_t U32_MIN_SIZE = 4;
constexpr size_t STRING_MAX = 128;
constexpr int32_t USER_ID_MAX = 100;
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto manager = std::make_shared<AbilityRuntime::AbilityAutoStartupDataManager>();

    AbilityRuntime::AutoStartupInfo info;
    info.appCloneIndex = fdp.ConsumeIntegral<int32_t>();
    info.userId = fdp.ConsumeIntegralInRange<int32_t>(0, USER_ID_MAX);
    info.setterUserId = fdp.ConsumeIntegral<int32_t>();
    info.canUserModify = fdp.ConsumeBool();
    info.isHiddenStart = fdp.ConsumeBool();
    info.isDirectBoot = fdp.ConsumeBool();
    info.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.abilityName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.abilityTypeName = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.accessTokenId = fdp.ConsumeRandomLengthString(STRING_MAX);
    info.setterType = static_cast<AbilityRuntime::AutoStartupSetterType>(
        fdp.ConsumeIntegralInRange<int32_t>(-1, 1));

    bool isAutoStartup = fdp.ConsumeBool();
    bool isEdmForce = fdp.ConsumeBool();

    // Newly covered public methods.
    (void)manager->ResetAutoStartupDirectBoot(info);
    manager->BackupKvStore();

    // Convert/query helpers (exposed via #define private public).
    DistributedKv::Key key = manager->ConvertAutoStartupDataToKey(info);
    DistributedKv::Value value = manager->ConvertAutoStartupStatusToValue(info, isAutoStartup, isEdmForce);
    AbilityRuntime::AutoStartupStatus status;
    manager->ConvertAutoStartupStatusFromValue(value, status);
    AbilityRuntime::AutoStartupInfo fromKeyInfo;
    AbilityRuntime::AutoStartupInfo fromValueInfo;
    manager->ConvertAutoStartupInfoFromKey(key, fromKeyInfo);
    manager->ConvertAutoStartupInfoFromValue(value, fromValueInfo);
    (void)manager->ConvertAutoStartupInfoFromKeyAndValue(key, value);
    (void)manager->IsEqual(key, info);
    (void)manager->IsEqual(key, info.accessTokenId);
    (void)manager->IsEqual(key, info.userId);
    (void)manager->IsRecoverableStatus(DistributedKv::Status::DATA_CORRUPTED);
    (void)manager->GetKvStore();
    (void)manager->CheckKvStore();

    // Exercise the persistence path, which internally drives BackupKvStore.
    (void)manager->InsertAutoStartupData(info, isAutoStartup, isEdmForce);
    DistributedKv::Key originKey = manager->ConvertAutoStartupDataToKey(info);
    (void)manager->UpdateAutoStartupData(info, originKey, isAutoStartup, isEdmForce);
    (void)manager->QueryAutoStartupData(info, originKey);
    std::vector<AbilityRuntime::AutoStartupInfo> infoList;
    (void)manager->QueryAllAutoStartupApplications(infoList, info.userId, isEdmForce);
    (void)manager->GetCurrentAppAutoStartupData(info.bundleName, infoList, info.accessTokenId);
    (void)manager->DeleteAutoStartupData(info, originKey);
    (void)manager->DeleteAutoStartupData(info.bundleName, info.appCloneIndex);
    bool isAutoStartEnabled = false;
    (void)manager->GetAutoStartupStatusForSelf(static_cast<uint32_t>(info.appCloneIndex), isAutoStartEnabled);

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