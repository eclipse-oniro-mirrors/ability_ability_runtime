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

#ifndef OHOS_ABILITY_RUNTIME_TEST_MEM_MGR_CLIENT_MOCK_H
#define OHOS_ABILITY_RUNTIME_TEST_MEM_MGR_CLIENT_MOCK_H

#include <cstdint>
#include <vector>

namespace OHOS::Memory {
enum class LifecycleEvent : uint32_t {
    CLI_TOOL_START = 0,
    CLI_TOOL_END,
    UNKNOWN_TYPE,
};

struct LifecycleNotification {
    int32_t pid;
    int32_t uid;
    int32_t callerPid;
    int32_t callerUid;
    LifecycleEvent event;
};

class MemMgrClient {
public:
    static MemMgrClient &GetInstance()
    {
        static MemMgrClient instance;
        return instance;
    }

    int32_t NotifyProcessLifecycle(int32_t pid, int32_t uid, int32_t callerPid, int32_t callerUid,
        LifecycleEvent event)
    {
        notifications.push_back({pid, uid, callerPid, callerUid, event});
        return 0;
    }

    std::vector<LifecycleNotification> notifications;
};
} // namespace OHOS::Memory

#endif // OHOS_ABILITY_RUNTIME_TEST_MEM_MGR_CLIENT_MOCK_H
