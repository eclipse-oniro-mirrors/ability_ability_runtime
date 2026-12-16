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

#include "extensionrecordmanagerd_fuzzer.h"
#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#include "base_extension_record.h"
#include "extension_record_factory.h"
#define private public
#include "extension_record.h"
#include "extension_record_manager.h"
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LEN = 128;

AbilityRequest CreateTestAbilityRequest(FuzzedDataProvider &fdp)
{
    AbilityRequest request;
    request.abilityInfo.name =
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    request.abilityInfo.bundleName =
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    request.abilityInfo.moduleName =
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    request.abilityInfo.isStageBasedModel = fdp.ConsumeBool();
    request.appInfo.bundleName = request.abilityInfo.bundleName;
    request.appInfo.name =
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    return request;
}

sptr<IRemoteObject> GetFuzzToken()
{
    sptr<IRemoteObject> token = nullptr;
    AbilityRequest request;
    request.appInfo.bundleName = "com.example.fuzzTest";
    request.abilityInfo.name = "MainAbility";
    request.abilityInfo.type = AbilityType::DATA;
    std::shared_ptr<AbilityRecord> abilityRecord =
        AbilityRecord::CreateAbilityRecord(request);
    if (abilityRecord) {
        token = abilityRecord->GetToken();
    }
    return token;
}

sptr<SessionInfo> CreateSessionInfo(FuzzedDataProvider &fdp, bool migration)
{
    auto session = sptr<SessionInfo>::MakeSptr();
    session->persistentId = fdp.ConsumeIntegral<int32_t>();
    session->uiExtensionComponentId = fdp.ConsumeIntegral<uint64_t>();
    if (migration) {
        session->originalCallerInfo.callerToken = GetFuzzToken();
        session->originalCallerInfo.persistentId = fdp.ConsumeIntegral<int32_t>();
    }
    return session;
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto manager = std::make_shared<ExtensionRecordManager>(0);

    auto request = CreateTestAbilityRequest(fdp);
    request.abilityInfo.isolationProcess = fdp.ConsumeBool();
    auto baseRecord = BaseExtensionRecord::CreateBaseExtensionRecord(request);

    // IsMigrationUpdateRequest (public): null + non-null session.
    sptr<SessionInfo> nullSession = nullptr;
    manager->IsMigrationUpdateRequest(nullSession);
    auto session = CreateSessionInfo(fdp, fdp.ConsumeBool());
    manager->IsMigrationUpdateRequest(session);

    // ClearHostCallerCaches (public): null + valid record.
    manager->ClearHostCallerCaches(nullptr);
    if (baseRecord) {
        manager->ClearHostCallerCaches(baseRecord);
    }

    // UnRegisterPreloadUIExtensionHostClient (public): null death recipient.
    manager->UnRegisterPreloadUIExtensionHostClient(
        fdp.ConsumeIntegral<int32_t>(), nullptr);

    // ValidateMigrationUpdateAgainstRecord (private): non-null record + session.
    if (baseRecord && session) {
        baseRecord->SetSessionInfo(session);
        manager->ValidateMigrationUpdateAgainstRecord(baseRecord, session);
    }

    // AcquireExtensionRecord (private).
    std::shared_ptr<ExtensionRecord> extensionRecord = nullptr;
    bool isLoaded = false;
    manager->AcquireExtensionRecord(request,
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN), fdp.ConsumeBool(),
        fdp.ConsumeIntegral<int32_t>(), extensionRecord, isLoaded);

    // Build a concrete ExtensionRecord for process-name / host-specified / callback methods.
    std::shared_ptr<ExtensionRecord> record = nullptr;
    if (baseRecord) {
        record = std::make_shared<ExtensionRecord>(baseRecord);
    }

    // UpdateProcessName (private): null + valid record.
    std::shared_ptr<ExtensionRecord> nullExt = nullptr;
    manager->UpdateProcessName(request, nullExt);
    manager->UpdateProcessName(request, record);

    // SetAbilityProcessName (private): valid base record + null/valid extension record.
    if (baseRecord) {
        manager->SetAbilityProcessName(request, baseRecord, nullExt);
        manager->SetAbilityProcessName(request, baseRecord, record);
    }

    // IsHostSpecifiedProcessValid (private).
    manager->IsHostSpecifiedProcessValid(request, record,
        fdp.ConsumeRandomLengthString(STRING_MAX_LEN));

    // ConvertToUnloadExtensionRecords (private): mix of null and valid records.
    std::vector<std::shared_ptr<ExtensionRecord>> records;
    records.push_back(record);
    records.push_back(nullptr);
    std::vector<std::shared_ptr<ExtensionRecord>> recordsToUnload;
    manager->ConvertToUnloadExtensionRecords(records, recordsToUnload);

    // GetRemoteCallback (private): null + valid record.
    manager->GetRemoteCallback(nullptr);
    manager->GetRemoteCallback(record);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
