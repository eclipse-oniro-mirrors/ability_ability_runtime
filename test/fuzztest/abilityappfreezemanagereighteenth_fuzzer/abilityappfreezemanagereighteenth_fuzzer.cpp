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

#include "abilityappfreezemanagereighteenth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <chrono>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "appfreeze_manager.h"
#undef private

#include "securec.h"
#include "ability_record.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 256;
constexpr size_t SHORT_STRING_MAX_LENGTH = 64;
constexpr size_t FREEZE_TYPE_COUNT = 12;
const char* const FREEZE_TYPES[FREEZE_TYPE_COUNT] = {
    AppFreezeType::LIFECYCLE_HALF_TIMEOUT,
    AppFreezeType::LIFECYCLE_HALF_TIMEOUT_WARNING,
    AppFreezeType::LIFECYCLE_TIMEOUT,
    AppFreezeType::LIFECYCLE_TIMEOUT_WARNING,
    AppFreezeType::APP_LIFECYCLE_TIMEOUT,
    AppFreezeType::THREAD_BLOCK_3S,
    AppFreezeType::THREAD_BLOCK_6S,
    AppFreezeType::APP_INPUT_BLOCK,
    AppFreezeType::BUSSINESS_THREAD_BLOCK_3S,
    AppFreezeType::BUSSINESS_THREAD_BLOCK_6S,
    AppFreezeType::BG_FREEZE_WARNING,
    AppFreezeType::BUSINESS_INPUT_BLOCK,
};

int64_t CurrentTimeMillis()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

FaultData BuildFaultData(FuzzedDataProvider& fdp)
{
    FaultData faultData;
    faultData.errorObject.name = FREEZE_TYPES[fdp.ConsumeIntegralInRange<size_t>(0, FREEZE_TYPE_COUNT - 1)];
    faultData.errorObject.message = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.errorObject.stack = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.errorObject.mainStack = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.pid = fdp.ConsumeIntegral<int32_t>();
    faultData.tid = fdp.ConsumeIntegral<int32_t>();
    faultData.eventId = fdp.ConsumeIntegral<int32_t>();
    faultData.schedTime = fdp.ConsumeIntegral<uint64_t>();
    faultData.detectTime = fdp.ConsumeIntegral<uint64_t>();
    faultData.appStatus = fdp.ConsumeIntegral<int32_t>();
    faultData.isInForeground = fdp.ConsumeBool();
    faultData.isEnableMainThreadSample = fdp.ConsumeBool();
    faultData.reportLifecycleToFreeze = fdp.ConsumeBool();
    faultData.appfreezeInfo = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.appRunningUniqueId = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.procStatm = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    return faultData;
}

AppfreezeManager::AppInfo BuildAppInfo(FuzzedDataProvider& fdp)
{
    AppfreezeManager::AppInfo appInfo;
    appInfo.pid = fdp.ConsumeIntegral<int32_t>();
    appInfo.uid = fdp.ConsumeIntegral<int32_t>();
    appInfo.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    appInfo.processName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    appInfo.instanceId = fdp.ConsumeIntegral<int32_t>();
    appInfo.refresh = [](AppfreezeManager::AppInfo&, bool) { return true; };
    appInfo.handleFault = [](const FaultData&, const AppfreezeManager::AppInfo&, bool) {};
    return appInfo;
}
}

void ExerciseFreezeTypeAndForeground(const std::shared_ptr<AppfreezeManager>& freeze,
    FuzzedDataProvider& fdp)
{
    std::string eventName = FREEZE_TYPES[fdp.ConsumeIntegralInRange<size_t>(0, FREEZE_TYPE_COUNT - 1)];
    freeze->IsValidFreezeTypeName(eventName);

    AppfreezeManager::ForegroundState state;
    state.isStateForeground = fdp.ConsumeBool();
    state.isTransitioningToForeground = fdp.ConsumeBool();
    state.isTransitioningToBackground = fdp.ConsumeBool();
    state.abilityPendingBackground = fdp.ConsumeBool();
    state.isInForeground = fdp.ConsumeBool();
    freeze->CalculateFaultForeground(eventName, state);
}

void ExerciseFreezeEventSubmit(const std::shared_ptr<AppfreezeManager>& freeze, FuzzedDataProvider& fdp)
{
    FaultData faultData = BuildFaultData(fdp);
    AppfreezeManager::AppInfo appInfo = BuildAppInfo(fdp);
    std::string eventName = FREEZE_TYPES[fdp.ConsumeIntegralInRange<size_t>(0, FREEZE_TYPE_COUNT - 1)];
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t pid = fdp.ConsumeIntegral<int32_t>();

    freeze->CheckProcessExit(appInfo.processName, eventName, fdp.ConsumeBool());
    freeze->CheckPreloadUIExtension(faultData.errorObject.message, bundleName, pid, eventName);

    AppfreezeManager::FreezeInfo info = std::make_shared<AppFreezeInfo>();
    info->pid = pid;
    info->eventName = eventName;
    freeze->CanPublishAppfreeze(info, CurrentTimeMillis());
    freeze->CancelAppfreezeEvent(info, fdp.ConsumeBool());
    freeze->SetAppfreezeFeedbackTask(info, []() {});
    freeze->RemoveAppfreezeInstance(std::to_string(pid), fdp.ConsumeIntegral<int32_t>());
    freeze->ClaimAppfreezeFeedback(pid, fdp.ConsumeIntegral<int32_t>(),
        fdp.ConsumeRandomLengthString(SHORT_STRING_MAX_LENGTH), eventName);
    freeze->ClearAppfreezeTasks(pid, fdp.ConsumeIntegral<int32_t>(), fdp.ConsumeIntegral<int32_t>());
    freeze->GetExceptionTimerId([]() {});
    freeze->CloseAppfreezeEvents();

    AppfreezeManager::FreezeProcess process = [](const AppfreezeManager::FreezeInfo&) {};
    freeze->SubmitAppfreezeEvent(info, process, nullptr);
    freeze->SubmitAppfreezeEvent(info, appInfo, process, nullptr);
    freeze->ProcessAppfreezeEvent(info, appInfo, []() {});

    AppfreezeObservation observation;
    observation.eventName = eventName;
    observation.instanceId = fdp.ConsumeIntegral<int32_t>();
    observation.detectTime = fdp.ConsumeIntegral<uint64_t>();
    AppfreezeSubmitResult result = AppfreezeSubmitResult::REJECTED;
    freeze->ReserveAppfreezeEvent(appInfo, observation, CurrentTimeMillis(),
        fdp.ConsumeRandomLengthString(SHORT_STRING_MAX_LENGTH), &result);

    freeze->SubmitAppfreezeFault(faultData, appInfo, nullptr, info, fdp.ConsumeBool());
    freeze->TimeoutNotifyApp(faultData, appInfo, nullptr);
}

void ExerciseFreezeQueries(const std::shared_ptr<AppfreezeManager>& freeze, FuzzedDataProvider& fdp)
{
    std::string eventName = FREEZE_TYPES[fdp.ConsumeIntegralInRange<size_t>(0, FREEZE_TYPE_COUNT - 1)];
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t pid = fdp.ConsumeIntegral<int32_t>();

    freeze->IsHalfTimeout(eventName);
    freeze->GetFirstLine(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    freeze->CheckThreadKilled(pid, fdp.ConsumeIntegral<int32_t>(), bundleName);
    freeze->IsNeedIgnoreInputBlockEvent(eventName);
    freeze->ClearOldInputBlockFreezeInfo(fdp.ConsumeIntegral<size_t>(), fdp.ConsumeIntegral<int64_t>());
    freeze->GetFreezeCurrentTime();
    freeze->PerfStart(eventName);
    freeze->IsNativeDaemonProcess(pid);
    freeze->CleanOldFreezeExcludedPids();
}

void ExerciseFaultNotify(const std::shared_ptr<AppfreezeManager>& freeze, FuzzedDataProvider& fdp)
{
    FaultData faultData = BuildFaultData(fdp);
    AppfreezeManager::AppInfo appInfo = BuildAppInfo(fdp);

    FaultData notifyData = BuildFaultData(fdp);
    freeze->MergeNotifyInfo(notifyData, appInfo);
    freeze->AppendLogValidity(notifyData, appInfo);
    freeze->GetAppfreezeInfoPath(faultData, appInfo);
    freeze->PrepareFaultNotifyData(faultData, fdp.ConsumeIntegral<int64_t>());
    freeze->UpdateEventInfo(faultData, appInfo,
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto freeze = AppfreezeManager::GetInstance();
    if (!freeze) {
        return false;
    }

    ExerciseFreezeTypeAndForeground(freeze, fdp);
    ExerciseFreezeEventSubmit(freeze, fdp);
    ExerciseFreezeQueries(freeze, fdp);
    ExerciseFaultNotify(freeze, fdp);

    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    OHOS::AppExecFwk::AppfreezeManager::DestroyInstance();
    return 0;
}