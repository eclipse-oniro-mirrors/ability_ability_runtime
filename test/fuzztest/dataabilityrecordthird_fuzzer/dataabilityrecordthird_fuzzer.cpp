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

#include "dataabilityrecordthird_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "data_ability_record.h"
#undef private

#include "ability_fuzz_util.h"
#include "ability_scheduler_interface.h"
#include "iremote_stub.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
class FuzzAbilityScheduler : public IRemoteStub<IAbilityScheduler> {
public:
    bool ScheduleAbilityTransaction(const Want &want,
        const LifeCycleStateInfo &targetState,
        sptr<SessionInfo> sessionInfo = nullptr) override
    {
        return true;
    }
    void ScheduleShareData(const int32_t &uniqueId) override {}
    void SendResult(int requestCode, int resultCode,
        const Want &resultWant) override {}
    void ScheduleConnectAbility(const Want &want) override {}
    void ScheduleDisconnectAbility(const Want &want) override {}
    void ScheduleCommandAbility(const Want &want,
        bool restart, int startId) override {}
    void ScheduleCommandAbilityWindow(const Want &want,
        const sptr<SessionInfo> &sessionInfo,
        WindowCommand winCmd) override {}
    bool SchedulePrepareTerminateAbility() override { return false; }
    void ScheduleSaveAbilityState() override {}
    void ScheduleRestoreAbilityState(const PacMap &inState) override {}
    std::vector<std::string> GetFileTypes(const Uri &uri,
        const std::string &mimeTypeFilter) override { return {}; }
    int OpenFile(const Uri &uri,
        const std::string &mode) override { return 0; }
    int OpenRawFile(const Uri &uri,
        const std::string &mode) override { return 0; }
    int Insert(const Uri &uri,
        const NativeRdb::ValuesBucket &value) override { return 0; }
    int Update(const Uri &uri,
        const NativeRdb::ValuesBucket &value,
        const NativeRdb::DataAbilityPredicates &predicates) override
    {
        return 0;
    }
    int Delete(const Uri &uri,
        const NativeRdb::DataAbilityPredicates &predicates) override
    {
        return 0;
    }
    std::shared_ptr<PacMap> Call(const Uri &uri,
        const std::string &method, const std::string &arg,
        const PacMap &pacMap) override { return nullptr; }
    std::shared_ptr<NativeRdb::AbsSharedResultSet> Query(
        const Uri &uri, std::vector<std::string> &columns,
        const NativeRdb::DataAbilityPredicates &predicates) override
    {
        return nullptr;
    }
    std::string GetType(const Uri &uri) override { return ""; }
    bool Reload(const Uri &uri, const PacMap &extras) override
    {
        return false;
    }
    int BatchInsert(const Uri &uri,
        const std::vector<NativeRdb::ValuesBucket> &values) override
    {
        return 0;
    }
    bool ScheduleRegisterObserver(const Uri &uri,
        const sptr<IDataAbilityObserver> &dataObserver) override
    {
        return false;
    }
    bool ScheduleUnregisterObserver(const Uri &uri,
        const sptr<IDataAbilityObserver> &dataObserver) override
    {
        return false;
    }
    bool ScheduleNotifyChange(const Uri &uri) override { return false; }
    Uri NormalizeUri(const Uri &uri) override { return Uri(""); }
    Uri DenormalizeUri(const Uri &uri) override { return Uri(""); }
    std::vector<std::shared_ptr<AppExecFwk::DataAbilityResult>> ExecuteBatch(
        const std::vector<std::shared_ptr<
            AppExecFwk::DataAbilityOperation>> &operations) override
    {
        return {};
    }
    void ContinueAbility(const std::string &deviceId,
        uint32_t versionCode) override {}
    void NotifyContinuationResult(int32_t result) override {}
    void DumpAbilityInfo(const std::vector<std::string> &params,
        std::vector<std::string> &info) override {}
    int CreateModalUIExtension(const Want &want) override { return 0; }
    void OnExecuteIntent(const Want &want) override {}
    void CallRequest() override {}
    void UpdateSessionToken(
        sptr<IRemoteObject> sessionToken) override {}
    void ScheduleCollaborate(const Want &want) override {}
    void ScheduleAbilityRequestFailure(const std::string &requestId,
        const AppExecFwk::ElementName &element,
        const std::string &message, int32_t resultCode) override {}
    void ScheduleAbilityRequestSuccess(const std::string &requestId,
        const AppExecFwk::ElementName &element) override {}
    void ScheduleAbilitiesRequestDone(const std::string &requestKey,
        int32_t resultCode) override {}
};
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::DATA;
    auto dataAbilityRecord = std::make_shared<DataAbilityRecord>(abilityRequest);

    FuzzedDataProvider fdp(data, size);
    bool tryBind = fdp.ConsumeBool();
    bool isNotHap = fdp.ConsumeBool();

    auto scheduler = sptr<IAbilityScheduler>(new FuzzAbilityScheduler());
    auto client = scheduler->AsObject();

    // StartLoading creates the underlying AbilityRecord in INITIAL state.
    (void)dataAbilityRecord->StartLoading();
    // Attach a valid scheduler and complete the transition so the client paths
    // below run past the "not attached / not loaded" guards, which the reference
    // fuzzer never reaches (it always passes null scheduler/client).
    (void)dataAbilityRecord->Attach(scheduler);
    (void)dataAbilityRecord->OnTransitionDone(AbilityLifeCycleState::ABILITY_STATE_ACTIVE);

    (void)dataAbilityRecord->GetScheduler();
    (void)dataAbilityRecord->AddClient(client, tryBind, isNotHap);
    (void)dataAbilityRecord->GetClientCount(client);
    (void)dataAbilityRecord->RemoveClient(client, isNotHap);
    (void)dataAbilityRecord->RemoveClients(nullptr);

    std::vector<std::string> info = AbilityFuzzUtil::GenerateStringArray(fdp);
    (void)dataAbilityRecord->Dump();
    (void)dataAbilityRecord->Dump(info);
    (void)dataAbilityRecord->GetRequest();
    (void)dataAbilityRecord->GetAbilityRecord();
    (void)dataAbilityRecord->GetToken();
    (void)dataAbilityRecord->KillBoundClientProcesses();

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}