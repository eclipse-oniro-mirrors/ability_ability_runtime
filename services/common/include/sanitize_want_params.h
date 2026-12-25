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

#ifndef OHOS_ABILITY_RUNTIME_SANITIZE_WANT_PARAMS_H
#define OHOS_ABILITY_RUNTIME_SANITIZE_WANT_PARAMS_H

#include <cstdint>
#include <vector>

#include "want.h"
#include "want_params.h"

namespace OHOS {
namespace AAFwk {
/**
 * Reserved-param categories a caller may opt to keep when sanitizing at the IPC
 * boundary. Matched by value (not bit position), so the number of entries is
 * unbounded: new categories — or, later, individual reserved keys — can be
 * appended without any shift-width limit. Pass a std::vector (or braced-init
 * list) of the values to keep.
 */
enum class SanitizeExemption : uint32_t {
    // Keep the InsightIntent execution payload (INSIGHT_INTENT_PARAM_KEYS).
    INSIGHT_INTENT,
    // Keep the skill execution payload (SKILL_PARAM_KEYS and the args.*/srcEntry.*
    // dynamic keys).
    SKILL,
    // Future individual reserved keys or key categories can be appended here.
};

/**
 * Strip InsightIntent reserved params from a Want. Kept as a standalone entry so
 * InsightIntentExecuteParam::RemoveInsightIntent delegates here and the key table
 * has a single source of truth.
 *
 * @param want The Want to clean in place.
 */
void SanitizeInsightIntent(Want &want);

/**
 * Strip skill-execution reserved params (static keys plus the args.* and
 * srcEntry.* dynamic keys) from a Want. SkillExecuteParam::RemoveSkillParam
 * delegates here.
 *
 * @param want The Want to clean in place.
 */
void SanitizeSkill(Want &want);

/**
 * Strip reserved (InsightIntent / Skill / server-side-only) params from a Want
 * read at the IPC stub boundary. Third-party (non-SystemAPI) callers additionally
 * lose the system-only params and the uri pass-through flag.
 *
 * @param want The Want to clean in place.
 * @param exemptions List of SanitizeExemption values for the categories to
 *                   keep. Defaults to empty (erase everything).
 */
void SanitizeWantParams(Want &want,
    const std::vector<SanitizeExemption> &exemptions = {});

/**
 * Strip reserved params from a bare WantParams read directly at the IPC boundary
 * (IPC entries that unmarshal a WantParams instead of a Want). The same reserved
 * key list is traversed as the Want overload; no temporary Want is constructed.
 *
 * @param wantParams The WantParams to clean in place.
 * @param exemptions List of SanitizeExemption values for the categories to
 *                   keep. Defaults to empty (erase everything).
 */
void SanitizeWantParams(WantParams &wantParams,
    const std::vector<SanitizeExemption> &exemptions = {});
} // namespace AAFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_SANITIZE_WANT_PARAMS_H
