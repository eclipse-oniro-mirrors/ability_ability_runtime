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

#include "abilitymgrappexitreasonhelperthird_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "app_exit_reason_helper.h"
#include "ability_manager_service.h"
#undef private

#include "ability_fuzz_util.h"
#include "ability_record.h"
#include "securec.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    std::shared_ptr<SubManagersHelper> subManagersHelper;
    std::shared_ptr<AppExitReasonHelper> helper = std::make_shared<AppExitReasonHelper>(subManagersHelper);
    FuzzedDataProvider fdp(data, size);

    // Keep pid non-negative so RecordAppWithReason skips the NO_PID bundle-lookup branch.
    int32_t pid = fdp.ConsumeIntegralInRange<int32_t>(0, 1000000000);
    int32_t uid = fdp.ConsumeIntegral<int32_t>();
    int32_t appIndex = fdp.ConsumeIntegral<int32_t>();
    uint32_t accessTokenId = fdp.ConsumeIntegral<uint32_t>();
    int32_t killId = fdp.ConsumeIntegral<int32_t>();
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    int32_t originUserId = fdp.ConsumeIntegral<int32_t>();
    int32_t recordPid = fdp.ConsumeIntegral<int32_t>();
    int32_t exitReasonInt = fdp.ConsumeIntegral<int32_t>();
    int32_t callerPid = fdp.ConsumeIntegral<int32_t>();
    bool persistKV = fdp.ConsumeBool();
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    ExitReason exitReason;
    exitReason.reason = static_cast<Reason>(exitReasonInt);
    exitReason.exitMsg = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    ExitReasonCompability exitReasonCompat(exitReason);

    AbilityInfo abilityInfo;
    abilityInfo.bundleName = bundleName;

    RunningProcessInfo processInfo;
    processInfo.pid_ = pid;
    processInfo.uid_ = uid;
    processInfo.bundleNames.push_back(bundleName);

    std::vector<std::string> abilityList = AbilityFuzzUtil::GenerateStringArray(fdp);
    std::vector<RunningProcessInfo> processInfoList;
    processInfoList.push_back(processInfo);

    helper->RecordAppKillId(bundleName, uid, pid, accessTokenId, killId);
    helper->RecordProcessExitReasonForTimeout(abilityInfo, exitReason, abilityList, processInfo);
    helper->AddAppExitReason(bundleName, pid, uid, appIndex, exitReasonCompat, callerPid);
    helper->AddBundleExitReason(bundleName, userId, appIndex, exitReasonCompat, callerPid);
    helper->RecordAppWithReason(pid, uid, exitReasonCompat, callerPid);
    helper->RecordAppsWithReasonByProcessInfoList(exitReasonCompat, processInfoList);
    helper->RecordInvalidKillId(pid, exitReasonCompat, bundleName, userId, callerPid);
    helper->ReportForceStopKillId(bundleName, appIndex, userId, originUserId, recordPid, exitReasonInt, callerPid);
    (void)AppExitReasonHelper::CollectForceStopProcessInfos(bundleName, userId, originUserId);
    helper->ReportForceStopKillIdForPid(pid, bundleName, appIndex, recordPid, exitReasonInt, callerPid, persistKV);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}