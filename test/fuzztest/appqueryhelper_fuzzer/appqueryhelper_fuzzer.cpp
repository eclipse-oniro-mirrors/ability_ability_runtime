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

#include "appqueryhelper_fuzzer.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "fuzz_util.h"
#include <fuzzer/FuzzedDataProvider.h>

#include "app_query_helper.h"
#include "app_running_manager.h"

using namespace OHOS::AppExecFwk;

namespace OHOS {
void ExerciseProcessInfoQueries(const std::shared_ptr<AppQueryHelper>& helper, FuzzedDataProvider& fdp)
{
    uint32_t accessTokenId = fdp.ConsumeIntegral<uint32_t>();
    pid_t pid = fdp.ConsumeIntegral<pid_t>();

    std::vector<RunningProcessInfo> runningInfos;
    helper->GetAllRunningProcesses(runningInfos);
    helper->GetProcessRunningInfosByAccessTokenId(accessTokenId, runningInfos);
    RunningProcessInfo processInfo;
    helper->GetProcessRunningInformation(processInfo);
    sptr<IRemoteObject> token = nullptr;
    helper->GetRunningProcessInfoByToken(token, processInfo);
    helper->GetRunningProcessInfoByPid(pid, processInfo);
    helper->GetRunningProcessInfoByChildProcessPid(pid, processInfo);

    std::vector<ChildProcessInfo> childInfos;
    helper->GetSelfUIAbilityChildProcesses(childInfos);

    std::vector<RenderProcessInfo> renderInfos;
    helper->GetAllRenderProcesses(renderInfos);

    int renderStatus = 0;
    helper->GetRenderProcessTerminationStatus(pid, renderStatus);

    std::vector<pid_t> hostPids;
    helper->GetAllUIExtensionRootHostPid(pid, hostPids);
    std::vector<pid_t> providerPids;
    helper->GetAllUIExtensionProviderPid(pid, providerPids);
}

void ExerciseRunningStateQueries(const std::shared_ptr<AppQueryHelper>& helper, FuzzedDataProvider& fdp)
{
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    pid_t pid = fdp.ConsumeIntegral<pid_t>();
    int32_t pidInt = fdp.ConsumeIntegral<int32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    sptr<IRemoteObject> token = nullptr;

    bool isRunning = fdp.ConsumeBool();
    helper->IsAppRunningByBundleNameAndUserId(bundleName, userId, isRunning);
    int32_t appCloneIndex = fdp.ConsumeIntegral<int32_t>();
    helper->IsAppRunning(bundleName, appCloneIndex, isRunning);
    helper->IsAppRunning(bundleName, appCloneIndex, userId, isRunning);

    (void)helper->IsFinalAppProcessByBundleName(bundleName);
    (void)helper->IsHyperSnapInitializing();
    (void)helper->IsProcessContainsOnlyUIAbility(pid);
    (void)helper->IsProcessAttached(token);

    bool isSupported = false;
    helper->IsProcessCacheSupported(pidInt, isSupported);
    helper->IsChildProcessSupported(fdp.ConsumeBool(), isSupported);

    (void)helper->IsKilledForUpgradeWeb(bundleName);
    (void)helper->IsCallerKilling(bundleName);
}

void ExerciseConfigAndRecords(const std::shared_ptr<AppQueryHelper>& helper, FuzzedDataProvider& fdp)
{
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    pid_t pid = fdp.ConsumeIntegral<pid_t>();
    int32_t pidInt = fdp.ConsumeIntegral<int32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    sptr<IRemoteObject> token = nullptr;

    (void)helper->GetConfiguration();
    (void)helper->GetConfiguration(userId);

    std::vector<std::string> instanceKeys;
    helper->GetAllRunningInstanceKeysBySelf(instanceKeys);

    std::vector<AppExecFwk::AbilityStateData> abilityInfos;
    helper->GetAllAbilityInfos(pidInt, abilityInfos);

    std::map<std::string, uint32_t> sharedBundles;
    helper->QueryRunningSharedBundles(pid, sharedBundles);

    std::vector<RunningProcessInfo> runningInfos;
    BundleType bundleType = static_cast<BundleType>(fdp.ConsumeIntegralInRange<int32_t>(0, 3));
    helper->GetRunningProcessesByBundleType(bundleType, runningInfos);

    std::vector<AppStateData> appStateList;
    helper->GetForegroundApplications(appStateList);

    (void)helper->GetAppRunningStateByBundleName(bundleName);

    bool isKia = false;
    helper->CheckIsKiaProcess(pid, isKia);

    bool isUserTest = false;
    helper->CheckCallingIsUserTestModeInner(pid, isUserTest);

    (void)helper->GetAppRunningRecordByPid(pid);
    (void)helper->GetAppRunningRecordByAbilityToken(token);

    (void)helper->SetPreloadFlagForProcessInfo(nullptr);
    (void)helper->CheckGetRunningInfoPermission();
}

void ExerciseNullRecordQueries(const std::shared_ptr<AppQueryHelper>& helper, FuzzedDataProvider& fdp)
{
    pid_t pid = fdp.ConsumeIntegral<pid_t>();

    std::vector<RunningProcessInfo> runningInfos;
    helper->GetRunningProcesses(nullptr, runningInfos);
    RunningProcessInfo runningInfo;
    helper->GetRunningProcess(nullptr, runningInfo);
    std::vector<RenderProcessInfo> renderList;
    helper->GetRenderProcesses(nullptr, renderList);
    std::vector<std::string> keys;
    helper->GetRunningMultiInstanceKeys(nullptr, keys);
    (void)helper->AllowChildProcessInMultiProcessFeatureApp(nullptr);

    std::string uniqueId;
    helper->GetAppRunningUniqueIdByPid(pid, uniqueId);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    auto appRunningManager = std::make_shared<AppRunningManager>();
    auto helper = std::make_shared<AppQueryHelper>();
    if (!appRunningManager || !helper) {
        return false;
    }

    // Init with a real running manager; the other managers are left null so the
    // dependency guard branches (remoteClientManager_/multiUserConfigurationMgr_)
    // are exercised through the early returns.
    helper->Init(appRunningManager, nullptr, nullptr, nullptr);
    helper->SetRemoveRenderRecordCallback(nullptr);

    ExerciseProcessInfoQueries(helper, fdp);
    ExerciseRunningStateQueries(helper, fdp);
    ExerciseConfigAndRecords(helper, fdp);
    ExerciseNullRecordQueries(helper, fdp);

    return true;
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}