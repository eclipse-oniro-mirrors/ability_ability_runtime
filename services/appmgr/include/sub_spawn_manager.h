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

#ifndef OHOS_ABILITY_RUNTIME_SUB_SPAWN_MANAGER_H
#define OHOS_ABILITY_RUNTIME_SUB_SPAWN_MANAGER_H

#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "app_spawn_client.h"
#include "nocopyable.h"
#include "sub_spawn_record.h"

namespace OHOS {
namespace AppExecFwk {

class AppRunningRecord;

class SubSpawnManager {
public:
    static SubSpawnManager &GetInstance();

    bool ShouldUseSubSpawn(int32_t childProcessType, const std::vector<std::string> &preloadSoList,
        const std::string &nativeLibraryPath, bool isolationMode);

    bool IsSubSpawnReady(int32_t uid);

    pid_t StartChildViaSubSpawn(int32_t uid, const AppSpawnStartMsg &startMsg,
        const std::shared_ptr<AppSpawnClient> &spawnClient);

    void AsyncCreateSubSpawn(int32_t uid, const std::string &bundleName,
                             const AppSpawnStartMsg &startMsg,
                             const std::shared_ptr<AppSpawnClient> &spawnClient);

    void OnSubSpawnExited(pid_t subSpawnPid);

    void OnChildProcessCreated(int32_t uid, pid_t childPid);

    void OnChildProcessExited(int32_t uid, pid_t childPid);

    void OnChildFallbackToNativeSpawn(int32_t uid, pid_t childPid);

    void KillSubSpawnForApp(int32_t uid);

private:
    SubSpawnManager();
    ~SubSpawnManager();
    DISALLOW_COPY_AND_MOVE(SubSpawnManager);

    static constexpr int32_t IDLE_TIMEOUT_MS = 30000;
    static constexpr int32_t MAX_CONSECUTIVE_FORK_FAILURES = 5;

    void StartIdleTimer(const std::shared_ptr<SubSpawnRecord> &record);
    void CancelIdleTimer(const std::shared_ptr<SubSpawnRecord> &record);
    void HandleIdleTimeout(int32_t uid);

    // Counts a fork failure caused by the subspawn itself; kills the subspawn
    // proactively once MAX_CONSECUTIVE_FORK_FAILURES is reached, so the next
    // eligible child gets a fresh instance instead of a dead socket.
    void OnForkAttemptFailed(int32_t uid, const std::shared_ptr<SubSpawnRecord> &record);
    void KillSubSpawnForForkFailures(int32_t uid);

    std::string QuerySocketNameByUid(int32_t uid);

    // Takes mutex_ internally: submit the created notification only while the record
    // still exists; returns false when the record is already gone, in which case
    // the died notification was sent alone (died without created is tolerated).
    bool NotifySubSpawnCreated(int32_t uid, pid_t subSpawnPid, const std::string &bundleName);

    // mutex_ must be held: submit the died notification together with the record
    // erasure in one critical section, keeping the per-subspawn order CREATED -> DIED
    // whenever both are sent; a died without a paired created is possible.
    void NotifySubSpawnDiedLocked(const std::shared_ptr<SubSpawnRecord> &record, pid_t subSpawnPid);

    // mutex_ must be held: erase the record from both maps and submit the died
    // notification in one critical section (see NotifySubSpawnDiedLocked).
    void RemoveSubSpawnRecordLocked(const std::shared_ptr<SubSpawnRecord> &record);

    // Takes mutex_ internally: tear down the subspawn record and kill the
    // watched process for the given reason.
    void KillSubSpawnInternal(int32_t uid, const std::string &killReason);

    pid_t DoCreateSubSpawn(int32_t uid, AppSpawnStartMsg startMsg,
        const std::shared_ptr<AppSpawnClient> &spawnClient);

    bool AddSubSpawnRecord(int32_t uid, const std::string &bundleName);

    void HandleCreateFailure(int32_t uid, pid_t subSpawnPid, const std::string &failureReason);

    bool MarkRecordReady(int32_t uid, pid_t subSpawnPid, int32_t pidfd, const std::string &socketName);

    std::map<int32_t /*uid*/, std::shared_ptr<SubSpawnRecord>> subSpawnMap_;
    std::map<pid_t /*subSpawnPid*/, std::shared_ptr<SubSpawnRecord>> pidToRecordMap_;
    std::mutex mutex_;
    std::mutex createMutex_;
};

} // namespace AppExecFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_SUB_SPAWN_MANAGER_H
