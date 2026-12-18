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

#ifndef OHOS_ABILITY_RUNTIME_TASK_ATTRIBUTION_UTIL_H
#define OHOS_ABILITY_RUNTIME_TASK_ATTRIBUTION_UTIL_H

#include <cstdint>
#include <string>
#include <sys/types.h>

namespace OHOS {
namespace CliTool {

constexpr int32_t ATTRIBUTION_TOOL_CLI = 2;

int32_t RegisterCliTaskAttribution(const std::string &taskId, pid_t pid, int32_t callerUid, int64_t &attributionId);

// Unregistering is keyed by the server-assigned handle (attributionId <= 0 is a no-op); idempotent.
int32_t UnregisterCliTaskAttribution(const std::string &taskId, int64_t attributionId, int32_t callerUid);
} // namespace CliTool
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_TASK_ATTRIBUTION_UTIL_H
