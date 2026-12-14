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

#ifndef OHOS_APP_EXECFWK_TASK_MGR_COMMON_H
#define OHOS_APP_EXECFWK_TASK_MGR_COMMON_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace OHOS {
namespace AppExecFwk {
// Task priority values, aligned with the TaskPriority enum of @ohos.app.agent.taskManager.
constexpr int32_t TASK_PRIORITY_LOW = 100;
constexpr int32_t TASK_PRIORITY_MEDIUM = 200;
constexpr int32_t TASK_PRIORITY_HIGH = 300;
constexpr int32_t TASK_PRIORITY_DEFAULT = TASK_PRIORITY_MEDIUM;

// Length limit of taskId, in bytes of the UTF-8 string handed over by the NAPI layer.
constexpr size_t TASK_ID_MIN_LEN = 1;
constexpr size_t TASK_ID_MAX_LEN = 256;

// Input text limits of createAgentTask/finishAgentTask, in UTF-8 bytes; the NAPI layer
// carries its own copy.
constexpr size_t TASK_TITLE_MAX_LEN = 256;
constexpr size_t TASK_DESCRIPTION_MAX_LEN = 1024;
constexpr size_t TASK_REASON_MAX_LEN = 1024;

// Task timeout is a system-wide inactivity window (no per-task input): the window opens
// at task creation and restarts on every managed-process change.
constexpr int32_t TASK_DEFAULT_TIMEOUT_SECONDS = 600;
constexpr const char *TASK_TIMEOUT_PARAM = "persist.sys.appms.taskmanager.task_timeout";

// Safety ceiling on the number of simultaneously active tasks (memory and timer resources).
constexpr size_t TASK_MAX_ACTIVE_TASKS = 10;

// Safety ceiling on the managed attributions of one task.
constexpr size_t TASK_MAX_ATTRIBUTIONS_PER_TASK = 1000;

// Uid of the aimgr process hosting climgr (SA 186): the trusted attribution IPC face
// is gated on it (app_mgr_service.cpp IsTrustedAttributionCaller) and the CLI-owner
// death backstop sweeps by it. Migrated from a file-local const — single source of
// truth for the task_mgr domain. Keep in sync with base/startup/init/.../passwd and
// cli_tool_framework/etc/profile/aimgr.cfg.
constexpr int32_t AIMGR_SERVICE_UID = 3092;
// SA id of the CLI tool manager (libclimgr.z.so, hosted in the aimgr process; see
// services/sa_profile/186.json). Local mirror instead of including the CLI component's
// inner header: services do not depend on cli_tool_framework. Drift is caught by the
// on-device acceptance (samgr ListSystemAbilities shows 186).
constexpr int32_t CLI_TOOL_MGR_SA_ID = 186;

// Safety ceiling on the total number of SUBMITTED records; the per-app quota is
// still deferred.
constexpr size_t TASK_MAX_SUBMITTED_TOTAL = 1000;

// Valid agent task text (title/description): length-bounded, no control characters.
inline bool IsAgentTaskTextValid(const std::string &text, size_t maxLen)
{
    if (text.size() > maxLen) {
        return false;
    }
    for (char c : text) {
        if (static_cast<unsigned char>(c) < 0x20 || c == static_cast<char>(0x7f)) {
            return false;
        }
    }
    return true;
}

// Valid attribution key: length-bounded, no control characters (log injection guard).
inline bool IsTaskIdValidForAttribution(const std::string &taskId)
{
    if (taskId.size() < TASK_ID_MIN_LEN || taskId.size() > TASK_ID_MAX_LEN) {
        return false;
    }
    for (char c : taskId) {
        if (static_cast<unsigned char>(c) < 0x20 || c == static_cast<char>(0x7f)) {
            return false;
        }
    }
    return true;
}

// How a task reached its end; logged with a unified tag and dumped for DFX.
enum class TaskFinishReason : int32_t {
    FINISHED_BY_CALLER = 0,
    FINISHED_BY_TIMEOUT = 1,
    FINISHED_BY_CREATOR_DIED = 2,
};

const char *TaskFinishReasonToString(TaskFinishReason reason);
const char *TaskPriorityToString(int32_t priority);
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // OHOS_APP_EXECFWK_TASK_MGR_COMMON_H
