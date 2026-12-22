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

#include "extensionrunningtimeoutmonitorfirst_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>

#define private public
#include "extension_running_timeout_monitor.h"
#undef private

using namespace OHOS::AAFwk;

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto monitor = DelayedSingleton<ExtensionRunningTimeoutMonitor>::GetInstance();
    if (monitor == nullptr) {
        return false;
    }

    // StartMonitor() submits a real 2-hour-delayed ffrt periodic task (plus an
    // anonymous "clear task" inside TaskHandlerWrap::SubmitTask) that is never drained
    // within a short fuzz run and lives on the process-wide static ffrt handler, so
    // calling it every iteration leaks memory and trips libFuzzer OOM. Run the start/stop
    // state machine once per process: edge coverage is still recorded, but the delayed-task
    // leak stays bounded to a fixed couple of tasks.
    static bool stateMachineExercised = false;
    if (!stateMachineExercised) {
        stateMachineExercised = true;
        monitor->StartMonitor();
        monitor->StartMonitor();
        monitor->StopMonitor();
        monitor->StopMonitor();

        // Round-trip the monitor flag while no periodic task is pending.
        monitor->StartMonitor();
        monitor->StopMonitor();
    }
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
