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

#ifndef OHOS_ABILITY_RUNTIME_TEST_RES_SCHED_UTIL_MOCK_H
#define OHOS_ABILITY_RUNTIME_TEST_RES_SCHED_UTIL_MOCK_H

#include <cstdint>
#include <vector>

namespace OHOS::AAFwk {
struct TaskEvent {
    int64_t type;
    int32_t pid;
    int32_t uid;
    int32_t callerPid;
    int32_t callerUid;
    int32_t processType;
};

class ResSchedUtil {
public:
    static ResSchedUtil &GetInstance()
    {
        static ResSchedUtil instance;
        return instance;
    }

    void ReportTaskEventToRss(int64_t type, int32_t pid, int32_t uid,
        int32_t callerPid, int32_t callerUid, int32_t processType)
    {
        events.push_back({type, pid, uid, callerPid, callerUid, processType});
    }

    std::vector<TaskEvent> events;
};
} // namespace OHOS::AAFwk

#endif // OHOS_ABILITY_RUNTIME_TEST_RES_SCHED_UTIL_MOCK_H
