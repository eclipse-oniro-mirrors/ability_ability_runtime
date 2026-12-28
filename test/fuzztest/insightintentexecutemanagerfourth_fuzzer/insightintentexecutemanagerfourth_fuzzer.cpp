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

#include "insightintentexecutemanagerfourth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>
#include <vector>

#define private public
#include "insight_intent_execute_manager.h"
#include "string_wrapper.h"
#undef private

#include "ability_fuzz_util.h"
#include "event_report.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
} // namespace

void ExerciseAcquireAndRemove(FuzzedDataProvider &fdp,
    const std::shared_ptr<InsightIntentExecuteManager> &mgr)
{
    auto param = std::make_shared<InsightIntentExecuteParam>();
    AbilityFuzzUtil::GetRandomInsightIntentExecuteParam(fdp, *param);

    ExecuteParam execParam;
    execParam.callerBundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    execParam.ignoreAbilityName = fdp.ConsumeBool();
    execParam.isDistributed = fdp.ConsumeBool();

    uint64_t key = fdp.ConsumeIntegral<uint64_t>();
    sptr<IRemoteObject> callerToken = nullptr;

    mgr->CheckAndUpdatePublicParam(key, callerToken, param, execParam);
    mgr->CheckAndUpdatePublicParam(key, callerToken, param);
    mgr->CheckAndUpdatePublicParam(fdp.ConsumeIntegral<uint64_t>(), callerToken, nullptr, execParam);
    mgr->AcquireExecuteRecord(key, callerToken, param, execParam);

    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    uint64_t intentId = 0;
    mgr->RegisterExecuteRecord(key, callerToken, bundleName, execParam, intentId);

    mgr->UpdateRecordState(intentId, InsightIntentExecuteState::PENDING_CONSENT,
        InsightIntentExecuteState::EXECUTING);
    mgr->UpdateRecordState(intentId, InsightIntentExecuteState::EXECUTING,
        InsightIntentExecuteState::EXECUTE_DONE);
    mgr->UpdateRecordState(intentId, InsightIntentExecuteState::EXECUTE_DONE,
        InsightIntentExecuteState::REMOTE_DIED);
    mgr->UpdateRecordState(fdp.ConsumeIntegral<uint64_t>(), InsightIntentExecuteState::EXECUTING,
        InsightIntentExecuteState::CANCELED);
}

void ExerciseQueryAndDone(FuzzedDataProvider &fdp,
    const std::shared_ptr<InsightIntentExecuteManager> &mgr)
{
    uint64_t intentId = fdp.ConsumeIntegral<uint64_t>();
    std::string out;
    mgr->GetBundleName(intentId, out);
    mgr->GetInsightIntentCallerBundleName(intentId, out);

    mgr->SetTargetPid(intentId, static_cast<pid_t>(fdp.ConsumeIntegral<int32_t>()));
    mgr->OnCancelListenerDied(intentId);
    mgr->RemoteDied(intentId);

    AppExecFwk::InsightIntentExecuteResult result;
    result.code = fdp.ConsumeIntegral<int32_t>();
    mgr->ExecuteIntentDone(intentId, fdp.ConsumeIntegral<int32_t>(), result,
        fdp.ConsumeIntegral<int32_t>(), fdp.ConsumeIntegral<uint32_t>());

    mgr->RemoveExecuteIntent(intentId);
    mgr->RemoveExecuteRecordIfCaller(intentId);
}

void ExerciseCancelAndListener(FuzzedDataProvider &fdp,
    const std::shared_ptr<InsightIntentExecuteManager> &mgr)
{
    std::string signalId = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    mgr->CancelIntent(signalId);
    mgr->CancelIntent("");

    uint64_t intentId = fdp.ConsumeIntegral<uint64_t>();
    sptr<IRemoteObject> listener = nullptr;
    mgr->AttachCancelListener(intentId, listener);

    InsightIntentCancelReason reason = fdp.ConsumeBool() ?
        InsightIntentCancelReason::USER_CANCELLED : InsightIntentCancelReason::SYSTEM;
    sptr<IInsightIntentCancelListener> cancelListener = nullptr;
    sptr<IRemoteObject> callerToken = nullptr;
    uint64_t key = 0;
    int32_t reasonOut = 0;
    mgr->ResolveAndCancelIntentLocked(signalId, cancelListener, callerToken, key, reasonOut);
    mgr->ResolveAndCancelIntentLocked("", cancelListener, callerToken, key, reasonOut);

    mgr->RecordStickyCancel(signalId, reason);
    mgr->RecordStickyCancel("", reason);
    mgr->ConsumeStickyCancelLocked(signalId);
    mgr->ConsumeStickyCancelLocked("");
}

void ExerciseWillExecuteCallback(FuzzedDataProvider &fdp,
    const std::shared_ptr<InsightIntentExecuteManager> &mgr)
{
    pid_t pid = static_cast<pid_t>(fdp.ConsumeIntegral<int32_t>());
    AppExecFwk::InsightIntentExecutionInfo info;
    info.intentName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    info.callerBundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    info.callerUid = fdp.ConsumeIntegral<int32_t>();

    sptr<IRemoteObject> callback = nullptr;
    mgr->RegisterWillInsightIntentExecuteCallback(pid, callback);
    mgr->NotifyInsightIntentWillExecute(pid, info);
    mgr->SetInsightIntentExecutionInfo(fdp.ConsumeIntegral<uint64_t>(), info);
    mgr->UnregisterWillInsightIntentExecuteCallback(pid);
    mgr->RemoveInsightIntentWillExecuteCallback(pid);
}

void ExerciseStaticChecks(FuzzedDataProvider &fdp)
{
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string intentName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t userId = fdp.ConsumeIntegral<int32_t>();

    InsightIntentExecuteManager::CheckCallerPermission();
    InsightIntentExecuteManager::CheckCallerPermission(fdp.ConsumeIntegral<uint64_t>(),
        bundleName, bundleName);
    InsightIntentExecuteManager::CheckExportedIntentCallerPermission(
        bundleName, moduleName, intentName, userId);
    InsightIntentExecuteManager::CheckConsentGranted(bundleName);
    InsightIntentExecuteManager::GetInsightIntentExported(bundleName, moduleName, intentName, userId);
    InsightIntentExecuteManager::GetCallerBundleNameByUid();

    Want want;
    WantParams wantParams;
    wantParams.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME, String::Box(intentName));
    want.SetParams(wantParams);
    InsightIntentExecuteManager::IsValidCall(want);
    Want emptyWant;
    InsightIntentExecuteManager::IsValidCall(emptyWant);
}

void ExercisePrivateRecordAndReport(FuzzedDataProvider &fdp,
    const std::shared_ptr<InsightIntentExecuteManager> &mgr)
{
    InsightIntentExecuteRecordParam recordParam;
    recordParam.key = fdp.ConsumeIntegral<uint64_t>();
    recordParam.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    recordParam.execParam.callerBundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    recordParam.taskId = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    recordParam.initialState = InsightIntentExecuteState::EXECUTING;
    recordParam.callerUid = fdp.ConsumeIntegral<int32_t>();
    recordParam.signalId = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    uint64_t intentId = 0;
    mgr->AddRecord(recordParam, intentId);
    mgr->AddRecord(recordParam, intentId);

    auto record = mgr->CreateExecuteRecord(recordParam, fdp.ConsumeIntegral<uint64_t>());
    (void)record;

    mgr->EvictOverflowRecordLocked(intentId);
    mgr->EvictOverflowRecordLocked(fdp.ConsumeIntegral<uint64_t>());

    EventInfo eventInfo;
    eventInfo.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    mgr->SendIntentReport(eventInfo, fdp.ConsumeIntegral<int32_t>());

    int64_t attributionId = 0;
    mgr->RegisterAttributedProcess(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeIntegral<int32_t>(), static_cast<pid_t>(fdp.ConsumeIntegral<int32_t>()),
        attributionId);
    mgr->UnregisterAttributedProcess(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeIntegral<int32_t>(), attributionId);

    std::vector<uint64_t> toRemove;
    toRemove.push_back(intentId);
    AppExecFwk::InsightIntentExecuteResult errorResult;
    mgr->HandleDiedRecordsCleanup(toRemove, errorResult);
    mgr->HandleDiedRecordsCleanup(std::vector<uint64_t>(), errorResult);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto mgr = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    if (mgr == nullptr) {
        return false;
    }
    ExerciseAcquireAndRemove(fdp, mgr);
    ExerciseQueryAndDone(fdp, mgr);
    ExerciseCancelAndListener(fdp, mgr);
    ExerciseWillExecuteCallback(fdp, mgr);
    ExerciseStaticChecks(fdp);
    ExercisePrivateRecordAndReport(fdp, mgr);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == nullptr) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}