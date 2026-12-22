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

#include "submanagershelperfirst_fuzzer.h"
#include "sub_managers_helper.h"

#include <fuzzer/FuzzedDataProvider.h>

using namespace OHOS::AAFwk;

namespace OHOS {
namespace AAFwk {
constexpr int32_t USER0_ID = 0;
constexpr size_t STRING_MAX_LENGTH = 128;
} // namespace AAFwk

sptr<Token> GetFuzzAbilityToken()
{
    sptr<Token> token = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::DATA;
    std::shared_ptr<AbilityRecord> abilityRecord =
        AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (abilityRecord) {
        token = abilityRecord->GetToken();
    }
    return token;
}

void SubManagersHelperFirstFuzztest(bool switchUser, int64_t abilityRecordId,
    int32_t uid, int32_t pid, const std::string &bundleName)
{
    std::shared_ptr<SubManagersHelper> helper =
        std::make_shared<SubManagersHelper>(nullptr, nullptr);

    helper->InitMissionListManager(USER0_ID, switchUser);
    helper->InitDataAbilityManager(USER0_ID, switchUser);
    helper->InitUIExtensionAbilityManager(USER0_ID, switchUser);
    helper->InitCommonExtensionManager(USER0_ID, switchUser);

    helper->GetCurrentDataAbilityManager();
    helper->GetDataAbilityManagers();
    helper->GetConnectManagers();

    helper->GetCurrentPendingWantManager();
    helper->GetPendingWantManagerByUserId(USER0_ID);

    helper->GetMissionListManagers();
    helper->GetCurrentMissionListManager();
    helper->GetMissionListManagerByUserId(USER0_ID);
    helper->GetMissionListManagerByUid(uid);

    helper->GetUIAbilityManagers();
    helper->GetCurrentUIAbilityManager();
    helper->GetUIAbilityManagerByUserId(USER0_ID);
    helper->GetUIAbilityManagerByUid(uid);

    helper->GetUIExtensionAbilityManagers();
    helper->GetCurrentUIExtensionAbilityManager();
    helper->GetUIExtensionAbilityManagerByUserId(USER0_ID);
    sptr<IRemoteObject> token = GetFuzzAbilityToken();
    sptr<IRemoteObject> nullToken = nullptr;
    helper->GetUIExtensionAbilityManagerByToken(nullToken);
    helper->GetUIExtensionAbilityManagerByToken(token);
    helper->GetUIExtensionAbilityManagerByAbilityRecordId(abilityRecordId);

    helper->GetCommonExtensionManagers();
    helper->GetCurrentCommonExtensionManager();
    helper->GetCommonExtensionManagerByUserId(USER0_ID);
    helper->GetCommonExtensionManagerByToken(nullToken);
    helper->GetCommonExtensionManagerByToken(token);
    helper->GetCommonExtensionManagerByAbilityRecordId(abilityRecordId);

    helper->UninstallApp(bundleName, uid);
    helper->UninstallAppInUIAbilityManagers(USER0_ID, bundleName, uid);
    helper->UninstallAppInMissionListManagers(USER0_ID, bundleName, uid);

    helper->VerificationAllToken(token);
    helper->VerificationAllTokenForConnectManagers(token);

    helper->HandlePendingWantDeathCleanup(bundleName, pid);

    helper->GetMissionListWrap();
    helper->CreateMissionListMgr(USER0_ID);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    bool switchUser = fdp.ConsumeBool();
    int64_t abilityRecordId = fdp.ConsumeIntegral<int64_t>();
    int32_t uid = fdp.ConsumeIntegral<int32_t>();
    int32_t pid = fdp.ConsumeIntegral<int32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    SubManagersHelperFirstFuzztest(switchUser, abilityRecordId, uid, pid, bundleName);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}