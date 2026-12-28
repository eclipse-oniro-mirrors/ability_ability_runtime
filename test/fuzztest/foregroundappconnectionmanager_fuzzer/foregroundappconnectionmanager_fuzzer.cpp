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

#include "foregroundappconnectionmanager_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#include "ability_record.h"
#define private public
#include "foreground_app_connection_manager.h"
#undef private

#include "foreground_app_connection_stub.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;
using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

class FuzzForegroundAppConnection : public AbilityRuntime::ForegroundAppConnectionStub {
public:
    void OnForegroundAppConnected(const ForegroundAppConnectionData &data) override {}
    void OnForegroundAppDisconnected(const ForegroundAppConnectionData &data) override {}
    void OnForegroundAppCallerStarted(int32_t callerPid, int32_t callerUid,
        const std::string &bundleName) override {}
};

sptr<AbilityRuntime::IForegroundAppConnection> CreateObserver()
{
    return sptr<AbilityRuntime::IForegroundAppConnection>(new FuzzForegroundAppConnection());
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto manager = std::make_shared<ForegroundAppConnectionManager>();

    // RegisterObserver / UnregisterObserver null path (ERR_NULL_OBJECT).
    sptr<AbilityRuntime::IForegroundAppConnection> nullObserver = nullptr;
    manager->RegisterObserver(nullObserver);
    manager->UnregisterObserver(nullObserver);

    // RegisterObserver / UnregisterObserver success path via concrete stub.
    sptr<AbilityRuntime::IForegroundAppConnection> observer = CreateObserver();
    manager->RegisterObserver(observer);
    manager->UnregisterObserver(observer);

    // OnConnected / OnDisconnected / OnCallerStarted.
    AbilityRuntime::ForegroundAppConnectionData connData;
    connData.callerPid_ = fdp.ConsumeIntegral<int32_t>();
    connData.targetPid_ = fdp.ConsumeIntegral<int32_t>();
    connData.callerUid_ = fdp.ConsumeIntegral<int32_t>();
    connData.targetUid_ = fdp.ConsumeIntegral<int32_t>();
    connData.callerBundleName_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    connData.targetBundleName_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    manager->OnConnected(connData);
    manager->OnDisconnected(connData);

    int32_t callerPid = fdp.ConsumeIntegral<int32_t>();
    int32_t callerUid = fdp.ConsumeIntegral<int32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    manager->OnCallerStarted(callerPid, callerUid, bundleName);

    // IsForegroundAppConnection (static): null record and valid record.
    AppExecFwk::AbilityInfo targetAbilityInfo;
    targetAbilityInfo.type = fdp.ConsumeBool() ?
        AppExecFwk::AbilityType::PAGE : AppExecFwk::AbilityType::DATA;
    targetAbilityInfo.applicationInfo.isSystemApp = fdp.ConsumeBool();
    targetAbilityInfo.extensionAbilityType = fdp.ConsumeBool() ?
        AppExecFwk::ExtensionAbilityType::SYS_COMMON_UI : AppExecFwk::ExtensionAbilityType::BACKUP;
    std::shared_ptr<AbilityRecord> nullRecord = nullptr;
    ForegroundAppConnectionManager::IsForegroundAppConnection(targetAbilityInfo, nullRecord);

    AbilityRequest callerRequest;
    callerRequest.abilityInfo.type = fdp.ConsumeBool() ?
        AppExecFwk::AbilityType::PAGE : AppExecFwk::AbilityType::DATA;
    std::shared_ptr<AbilityRecord> callerRecord = AbilityRecord::CreateAbilityRecord(callerRequest);
    ForegroundAppConnectionManager::IsForegroundAppConnection(targetAbilityInfo, callerRecord);

    // AbilityAddPidConnection / AbilityRemovePidConnection / ProcessRemovePidConnection.
    int32_t targetPid = fdp.ConsumeIntegral<int32_t>();
    int32_t targetUid = fdp.ConsumeIntegral<int32_t>();
    int32_t abilityRecordId = fdp.ConsumeIntegral<int32_t>();
    ForegroundAppConnectionInfo info(callerPid, targetPid, callerUid, targetUid,
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    manager->AbilityAddPidConnection(info, abilityRecordId);
    manager->AbilityRemovePidConnection(callerPid, targetPid, abilityRecordId);
    manager->ProcessRemovePidConnection(fdp.ConsumeIntegral<int32_t>());

    // Private methods (via `#define private public`).
    wptr<IRemoteObject> remote;
    manager->HandleRemoteDied(remote);
    AbilityRuntime::ForegroundAppConnectionData generated;
    manager->GenerateConnectionData(info, generated);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}