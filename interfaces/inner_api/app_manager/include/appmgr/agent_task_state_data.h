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

#ifndef OHOS_ABILITY_RUNTIME_AGENT_TASK_STATE_DATA_H
#define OHOS_ABILITY_RUNTIME_AGENT_TASK_STATE_DATA_H

#include <cstdint>
#include <string>

namespace OHOS {
namespace AppExecFwk {
// Lifecycle state of an agent task; the public API no longer exposes a status
// value, so the state lives in the record. Numbering mirrors the previously
// planned public AgentTaskStatus values; 3/4/7 are reserved for orchestration-team states.
enum class AgentTaskState : uint8_t {
    UNSPECIFIED = 0,
    SUBMITTED = 1,
    WORKING = 2,
    COMPLETED = 5,
    FAILED = 6,
    REJECTED = 8,
};

// Query result of GetAgentTaskInfo: echoes the key and carries the creator
// identity so an in-foundation consumer can verify task ownership. Fields cross
// IPC one by one as plain values (no parcelable payload); extend this struct
// when the query later carries reason/timestamp.
struct AgentTaskInfo {
    std::string localId;
    int32_t creatorUid = -1;
    int32_t creatorPid = -1;
    AgentTaskState state = AgentTaskState::UNSPECIFIED;
};
} // namespace AppExecFwk
} // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_AGENT_TASK_STATE_DATA_H
