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

#include "agent_task_options.h"

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AppExecFwk {
bool AgentTaskOptions::ReadFromParcel(Parcel &parcel)
{
    if (!parcel.ReadInt32(timeout)) {
        TAG_LOGE(AAFwkTag::APPMGR, "timeout read int32 failed.");
        return false;
    }
    return true;
}

AgentTaskOptions *AgentTaskOptions::Unmarshalling(Parcel &parcel)
{
    AgentTaskOptions *options = new (std::nothrow) AgentTaskOptions();
    if (options && !options->ReadFromParcel(parcel)) {
        delete options;
        options = nullptr;
    }
    return options;
}

bool AgentTaskOptions::Marshalling(Parcel &parcel) const
{
    if (!parcel.WriteInt32(timeout)) {
        TAG_LOGE(AAFwkTag::APPMGR, "timeout write int32 failed.");
        return false;
    }
    return true;
}
bool CheckAgentTaskTimeout(int32_t timeout)
{
    return timeout == 0 || (timeout >= TASK_TIMEOUT_MIN_SECONDS && timeout <= TASK_TIMEOUT_MAX_SECONDS);
}
} // namespace AppExecFwk
} // namespace OHOS
