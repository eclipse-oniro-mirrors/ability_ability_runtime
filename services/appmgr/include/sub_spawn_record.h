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

#ifndef OHOS_ABILITY_RUNTIME_SUB_SPAWN_RECORD_H
#define OHOS_ABILITY_RUNTIME_SUB_SPAWN_RECORD_H

#include <atomic>
#include <chrono>
#include <memory>
#include <set>
#include <string>

#include "appspawn.h"
#include "nocopyable.h"

namespace OHOS {
namespace AppExecFwk {

enum class SubSpawnState : int32_t {
    NONE,
    CREATING,
    READY,
};

enum class SubSpawnErrorCode : int32_t {
    ERR_OK = 0,
    ERR_DEVICE_NOT_SUPPORT,
    ERR_PRELOAD_SO_LIST_EMPTY,
    ERR_NOT_ISOLATED_MODE,
    ERR_CREATING,
    ERR_SOCKET_NAME_EMPTY,
    ERR_SOCKET_CONNECT_FAILED,
    ERR_MSG_CREATE_FAILED,
    ERR_MSG_FILL_FAILED,
    ERR_SEND_FAILED,
    ERR_FORK_FAILED,
    ERR_CREATE_FAILED,
    ERR_APP_DIED_DURING_CREATE,
};

/*
 * Threading contract:
 * - uid_, bundleName_ and startTime_ are immutable after construction and can
 *   be read from any thread.
 * - state_ is atomic and safe from any thread.
 * - forkHandle_ is only accessed from the child-process start path, which the
 *   caller serializes with startChildProcessLock_, and from the destructor.
 * - forkFailures_ is atomic and updated only from the child start path, which
 *   runs outside SubSpawnManager::mutex_.
 * - every other member is guarded by SubSpawnManager::mutex_.
 */
class SubSpawnRecord {
public:
    SubSpawnRecord(int32_t uid, const std::string &bundleName);

    ~SubSpawnRecord();

    static std::shared_ptr<SubSpawnRecord> CreateSubSpawnRecord(int32_t uid,
        const std::string &bundleName);

    pid_t GetSubSpawnPid() const;
    void SetSubSpawnPid(pid_t pid);
    int32_t GetPidFd() const;
    void SetPidFd(int32_t pidfd);
    int32_t GetUid() const;
    std::string GetBundleName() const;

    SubSpawnState GetState() const;
    void SetState(SubSpawnState state);
    bool IsReady() const;
    bool IsCreating() const;

    std::string GetSocketName() const;
    void SetSocketName(const std::string &name);

    void AddChildPid(pid_t pid);
    void RemoveChildPid(pid_t pid);
    size_t GetChildProcessCount() const;
    bool HasChildProcesses() const;

    void AddFallbackPid(pid_t pid);
    bool RemoveFallbackPid(pid_t pid);
    size_t GetFallbackChildCount() const;
    bool HasFallbackChildren() const;

    bool IsIdleTimerActive() const;
    void SetIdleTimerActive(bool active);

    std::chrono::system_clock::time_point GetStartTime() const;

    void SetKillReason(const std::string &reason);
    std::string GetKillReason() const;

    AppSpawnClientHandle GetForkHandle() const;
    void SetForkHandle(AppSpawnClientHandle handle);

    // Consecutive child-fork failures attributed to this subspawn instance.
    int32_t RecordForkFailure();
    void ClearForkFailures();
    int32_t GetForkFailures() const;

private:
    DISALLOW_COPY_AND_MOVE(SubSpawnRecord);

    pid_t subSpawnPid_ = 0;
    int32_t pidfd_ = -1;
    int32_t uid_ = 0;
    std::string bundleName_;
    std::string socketName_;
    std::set<pid_t> childPids_;
    std::set<pid_t> fallbackPids_;
    bool idleTimerActive_ = false;
    std::atomic<SubSpawnState> state_ {SubSpawnState::NONE};
    std::chrono::system_clock::time_point startTime_;
    std::string killReason_;
    AppSpawnClientHandle forkHandle_ = nullptr;
    std::atomic<int32_t> forkFailures_ {0};
};

} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_SUB_SPAWN_RECORD_H
