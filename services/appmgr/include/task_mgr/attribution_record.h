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

#ifndef OHOS_APP_EXECFWK_TASK_MGR_ATTRIBUTION_RECORD_H
#define OHOS_APP_EXECFWK_TASK_MGR_ATTRIBUTION_RECORD_H

#include <cstdint>
#include <string>
#include <sys/types.h>

namespace OHOS {
namespace AppExecFwk {

// Wire values of the registering tool; the enum is not exported across the service boundary,
// so CLI is mirrored as plain int32_t constants in climgr (task_attribution_util.h) and the
// ability-manager skill executor (skill_execute_manager.cpp); the climgr copy is pinned by the static_assert
// in task_attribution_manager_test.cpp. Reordering breaks the mirrors silently: never reshuffle,
// only append.
enum class AttributionTool : int32_t {
    UNKNOWN = 0,
    INSIGHT = 1,
    CLI = 2,
    A2A = 3,
    ABILITY = 4,
    VIRTUAL_SCREEN_ABILITY = 5,
};

// Server-assigned monotonic id of a managed attribution; handed out to the registering
// tool as the handle for later operations (e.g. unregister). 0 is the invalid sentinel.
using AttributionId = int64_t;

struct AttributionRecord {
    // Pid of the attributed target process, not the caller's.
    pid_t pid = -1;
    // Uid of the attributed target application; zero is valid, negative means missing.
    int32_t uid = -1;
    // Channel that created this attribution.
    AttributionTool tool = AttributionTool::UNKNOWN;
    // Registration time, assigned by the task manager.
    int64_t attributedTimeMillis = 0;
    // Registrant channel, stamped server-side from the raw IPC caller at the trusted
    // attribution gate (AppMgrService::RegisterManagedProcess): AIMGR_SERVICE_UID =
    // climgr direct (the death-sweep target), 5523 = ability-manager skill relay (arrives under
    // IN_PROCESS_CALL, so the stamp is this process uid; pid is an appmgr-managed
    // process with its own death path, never swept), 0 = ownerless (gate-bypassing
    // in-process callers: dump / insight direct calls, never swept). NOT the task
    // creator's uid.
    int32_t ownerUid = 0;
};

const char *AttributionToolToString(AttributionTool tool);
// Inverse of AttributionToolToString (dump command texts); returns UNKNOWN on no match.
AttributionTool AttributionToolFromString(const std::string &text);
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // OHOS_APP_EXECFWK_TASK_MGR_ATTRIBUTION_RECORD_H
