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

#include "renderrecord_fuzzer.h"

#include <chrono>
#include <memory>
#include <string>

#include "fuzz_util.h"
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "app_running_record.h"
#include "render_record.h"
#undef private

using namespace OHOS::AppExecFwk;
using namespace OHOS::AAFwk;

namespace OHOS {
void ExerciseRecordAccessors(const std::shared_ptr<RenderRecord>& record, FuzzedDataProvider& fdp)
{
    pid_t pid = fdp.ConsumeIntegral<pid_t>();
    record->SetPid(pid);
    (void)record->GetPid();
    (void)record->GetHostPid();

    int32_t uid = fdp.ConsumeIntegral<int32_t>();
    record->SetUid(uid);
    (void)record->GetUid();
    (void)record->GetHostUid();
    (void)record->GetHostBundleName();
    (void)record->GetRenderParam();
    (void)record->GetProcessName();

    int32_t hostUid = fdp.ConsumeIntegral<int32_t>();
    record->SetHostUid(hostUid);
    std::string hostBundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    record->SetHostBundleName(hostBundleName);

    (void)record->GetIpcFd();
    (void)record->GetSharedFd();
    (void)record->GetCrashFd();
    (void)record->GetProcessType();

    std::string processName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    record->SetProcessName(processName);

    ProcessType processType = static_cast<ProcessType>(fdp.ConsumeIntegralInRange<int32_t>(0, 2));
    record->SetProcessType(processType);

    (void)record->GetHostRecord();
    (void)record->GetScheduler();
    record->SetScheduler(nullptr);
    record->SetDeathRecipient(nullptr);
    record->RegisterDeathRecipient();

    int32_t state = fdp.ConsumeIntegral<int32_t>();
    record->SetState(state);
    (void)record->GetState();

    record->SetAttachTimeoutStartTime(std::chrono::system_clock::now());
    (void)record->GetAttachTimeoutStartTime();
}

void ExerciseCreateRecord(const std::shared_ptr<AppRunningRecord>& host, const std::string& renderParam,
    pid_t hostPid)
{
    // CreateRenderRecord null-return branches (hostPid invalid / renderParam empty / host null).
    FdGuard ipcFd1;
    FdGuard sharedFd1;
    FdGuard crashFd1;
    (void)RenderRecord::CreateRenderRecord(
        0, renderParam, std::move(ipcFd1), std::move(sharedFd1), std::move(crashFd1), host);

    FdGuard ipcFd2;
    FdGuard sharedFd2;
    FdGuard crashFd2;
    (void)RenderRecord::CreateRenderRecord(
        hostPid, "", std::move(ipcFd2), std::move(sharedFd2), std::move(crashFd2), host);

    FdGuard ipcFd3;
    FdGuard sharedFd3;
    FdGuard crashFd3;
    (void)RenderRecord::CreateRenderRecord(
        hostPid, renderParam, std::move(ipcFd3), std::move(sharedFd3), std::move(crashFd3), nullptr);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    pid_t hostPid = fdp.ConsumeIntegralInRange<pid_t>(1, 100000);
    std::string renderParam = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    if (renderParam.empty()) {
        renderParam = "renderParam";
    }
    int32_t recordId = fdp.ConsumeIntegral<int32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);

    auto host = std::make_shared<AppRunningRecord>(nullptr, recordId, bundleName);

    // Direct construction avoids the fdsan side effects of FdGuard(int fd).
    FdGuard ipcFd;
    FdGuard sharedFd;
    FdGuard crashFd;
    auto record = std::make_shared<RenderRecord>(
        hostPid, renderParam, std::move(ipcFd), std::move(sharedFd), std::move(crashFd), host);
    if (record == nullptr) {
        return false;
    }

    ExerciseRecordAccessors(record, fdp);
    ExerciseCreateRecord(host, renderParam, hostPid);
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