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

#ifndef OHOS_ABILITY_RUNTIME_AGENT_TASK_OPTIONS_H
#define OHOS_ABILITY_RUNTIME_AGENT_TASK_OPTIONS_H

#include <cstdint>

#include "parcel.h"

namespace OHOS {
namespace AppExecFwk {
constexpr int32_t TASK_TIMEOUT_MIN_SECONDS = 1;
constexpr int32_t TASK_TIMEOUT_MAX_SECONDS = 86400;

/**
 * @brief Validates AgentTaskOptions.timeout: the unspecified sentinel (0) passes
 *        through as the system parameter window, otherwise the value must stay
 *        within [TASK_TIMEOUT_MIN_SECONDS, TASK_TIMEOUT_MAX_SECONDS].
 * @param timeout Indicates the timeout to check, in seconds.
 * @return Returns true if the timeout is valid; false otherwise.
 */
bool CheckAgentTaskTimeout(int32_t timeout);

/**
 * @brief Cross-process options of IAppMgr::StartTask: timeout is the optional
 *        task window in seconds where 0 means unspecified (the system parameter
 *        window applies), otherwise within [1, 86400]. Field validation stays
 *        in the service.
 */
struct AgentTaskOptions : public Parcelable {
    int32_t timeout = 0;
    bool ReadFromParcel(Parcel &parcel);
    virtual bool Marshalling(Parcel &parcel) const override;
    static AgentTaskOptions *Unmarshalling(Parcel &parcel);
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_AGENT_TASK_OPTIONS_H
