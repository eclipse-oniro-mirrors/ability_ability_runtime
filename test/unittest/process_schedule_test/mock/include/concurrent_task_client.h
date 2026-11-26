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

#ifndef OHOS_PROCESS_SCHEDULE_TEST_CONCURRENT_TASK_CLIENT_H
#define OHOS_PROCESS_SCHEDULE_TEST_CONCURRENT_TASK_CLIENT_H

#include <utility>
#include <vector>

namespace OHOS {
namespace ConcurrentTask {
class ConcurrentTaskClient {
public:
    static ConcurrentTaskClient &GetInstance()
    {
        static ConcurrentTaskClient instance;
        return instance;
    }

    int CreateSessionByTask()
    {
        createCallCount++;
        if (createResult < 0) {
            return createResult;
        }
        return nextSessionId++;
    }

    int SetSessionTaskPriority(int sessionID, int priority)
    {
        setCalls.emplace_back(sessionID, priority);
        return setResult;
    }

    int AddProcessToSession(int sessionID, int pid)
    {
        addCalls.emplace_back(sessionID, pid);
        return addResult;
    }

    int RemoveProcessFromSession(int pid)
    {
        removePids.push_back(pid);
        return removeResult;
    }

    void Reset()
    {
        createCallCount = 0;
        nextSessionId = 1;
        createResult = 0;
        setResult = 0;
        addResult = 0;
        removeResult = 0;
        setCalls.clear();
        addCalls.clear();
        removePids.clear();
    }

    int createCallCount = 0;
    int nextSessionId = 1;
    int createResult = 0;
    int setResult = 0;
    int addResult = 0;
    int removeResult = 0;
    std::vector<std::pair<int, int>> setCalls;
    std::vector<std::pair<int, int>> addCalls;
    std::vector<int> removePids;
};
}  // namespace ConcurrentTask
}  // namespace OHOS

#endif  // OHOS_PROCESS_SCHEDULE_TEST_CONCURRENT_TASK_CLIENT_H
