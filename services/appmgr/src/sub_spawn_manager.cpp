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

#include "sub_spawn_manager.h"

#include <csignal>

#include "app_pidfd_manager.h"
#include "appspawn.h"
#include "child_process_info.h"
#include "sub_spawn_state_observer_manager.h"
#include "ffrt_inner.h"
#include "hilog_tag_wrapper.h"
#include "task_handler_wrap.h"

namespace OHOS {
namespace AppExecFwk {

namespace {
constexpr const char* IDLE_TIMER_PREFIX = "SubSpawnIdle_";
constexpr const char* SUBSPAWN_PROCESS_NAME_SUFFIX = ":subspawn";
}

SubSpawnManager::SubSpawnManager() {}

SubSpawnManager::~SubSpawnManager() {}

SubSpawnManager &SubSpawnManager::GetInstance()
{
    static SubSpawnManager instance;
    return instance;
}

bool SubSpawnManager::ShouldUseSubSpawn(int32_t childProcessType,
    const std::vector<std::string> &preloadSoList, const std::string &nativeLibraryPath,
    bool isolationMode)
{
    if (childProcessType != CHILD_PROCESS_TYPE_NATIVE_ARGS) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: not native args child, type:%{public}d",
            childProcessType);
        return false;
    }
    if (!IsSupportSubSpawn()) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: device not support");
        return false;
    }
    if (preloadSoList.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: preloadSoList empty");
        return false;
    }
    if (nativeLibraryPath.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: nativeLibraryPath empty");
        return false;
    }
    if (!isolationMode) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: not isolated mode");
        return false;
    }
    return true;
}

bool SubSpawnManager::IsSubSpawnReady(int32_t uid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    return it != subSpawnMap_.end() && it->second->IsReady();
}

std::string SubSpawnManager::QuerySocketNameByUid(int32_t uid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "QuerySocketNameByUid uid:%{public}d", uid);
    char *socketName = GetSubSpawnSocketName(uid);
    if (socketName == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetSubSpawnSocketName returned null for uid:%{public}d", uid);
        return "";
    }
    std::string result(socketName);
    free(socketName);
    TAG_LOGD(AAFwkTag::APPMGR, "socketName: %{public}s", result.c_str());
    return result;
}

pid_t SubSpawnManager::DoCreateSubSpawn(int32_t uid, AppSpawnStartMsg startMsg,
    const std::shared_ptr<AppSpawnClient> &spawnClient)
{
    auto startTime = std::chrono::system_clock::now();
    TAG_LOGI(AAFwkTag::APPMGR, "DoCreateSubSpawn uid:%{public}d, bundle:%{public}s",
        uid, startMsg.bundleName.c_str());

    startMsg.fds.clear();
    startMsg.uid = uid;
    startMsg.gid = uid;
#ifdef SUPPORT_CHILD_PROCESS
    startMsg.childProcessType = CHILD_PROCESS_TYPE_NOT_CHILD;
#endif
    pid_t subSpawnPid = 0;
    {
        std::lock_guard<std::mutex> lock(createMutex_);
        int32_t ret = spawnClient->StartSubSpawn(startMsg, subSpawnPid);
        if (ret != 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "StartSubSpawn fail, ret:%{public}d, pid:%{public}d, uid:%{public}d",
                ret, subSpawnPid, uid);
            return -1;
        }
    }

    auto costMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now() - startTime).count();
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn created, pid:%{public}d, cost:%{public}lld ms",
        subSpawnPid, costMs);
    return subSpawnPid;
}

bool SubSpawnManager::AddSubSpawnRecord(int32_t uid, const std::string &bundleName)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it != subSpawnMap_.end() && (it->second->IsReady() || it->second->IsCreating())) {
        TAG_LOGD(AAFwkTag::APPMGR, "subspawn already %{public}s, uid:%{public}d",
            it->second->IsReady() ? "ready" : "creating", uid);
        return false;
    }
    auto record = SubSpawnRecord::CreateSubSpawnRecord(uid, bundleName);
    if (!record) {
        TAG_LOGE(AAFwkTag::APPMGR, "failed to create SubSpawnRecord for uid:%{public}d", uid);
        return false;
    }
    record->SetState(SubSpawnState::CREATING);
    subSpawnMap_[uid] = record;
    return true;
}

void SubSpawnManager::HandleCreateFailure(int32_t uid, pid_t subSpawnPid, const std::string &failureReason)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        return;
    }
    it->second->SetKillReason(failureReason);
    if (subSpawnPid > 0) {
        pidToRecordMap_.erase(subSpawnPid);
    }
    subSpawnMap_.erase(it);
}

bool SubSpawnManager::MarkRecordReady(int32_t uid, pid_t subSpawnPid, int32_t pidfd,
    const std::string &socketName)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "record removed during async create, pid:%{public}d", subSpawnPid);
        return false;
    }
    auto &record = it->second;
    record->SetSubSpawnPid(subSpawnPid);
    record->SetPidFd(pidfd);
    record->SetSocketName(socketName);
    record->SetState(SubSpawnState::READY);
    pidToRecordMap_[subSpawnPid] = record;
    StartIdleTimer(record);
    return true;
}

void SubSpawnManager::AsyncCreateSubSpawn(int32_t uid,
    const std::string &bundleName, const AppSpawnStartMsg &startMsg,
    const std::shared_ptr<AppSpawnClient> &spawnClient)
{
    if (!spawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "AsyncCreateSubSpawn: null spawn client, uid:%{public}d", uid);
        return;
    }
    if (!AddSubSpawnRecord(uid, bundleName)) {
        return;
    }

    ffrt::submit([uid, bundleName, startMsg, spawnClient]() mutable {
        pid_t subSpawnPid = SubSpawnManager::GetInstance().DoCreateSubSpawn(
            uid, std::move(startMsg), spawnClient);
        if (subSpawnPid <= 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "async create subspawn fail, uid:%{public}d", uid);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "create failed");
            return;
        }

        if (!AppPidFdManager::GetInstance().AddWatcher(subSpawnPid, PidFdType::SUBSPAWN)) {
            // No pidfd exists in this branch. The pid is only milliseconds old,
            // so recycling it would require wrapping the whole pid space: kill
            // by raw pid and accept this negligible reuse window.
            kill(subSpawnPid, SIGKILL);
            TAG_LOGE(AAFwkTag::APPMGR, "pidfd register failed, kill by raw pid, pid:%{public}d",
                subSpawnPid);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "pidfd failed");
            return;
        }
        // Safe here only because this runs right after our own AddWatcher on
        // the same thread: the entry is ours unless the pid space wrapped.
        int32_t pidfd = AppPidFdManager::GetInstance().GetWatchedPidFdUnsafe(subSpawnPid);

        std::string socketName = SubSpawnManager::GetInstance().QuerySocketNameByUid(uid);
        if (socketName.empty()) {
            TAG_LOGE(AAFwkTag::APPMGR, "socketName empty after create, killing subspawn pid:%{public}d",
                subSpawnPid);
            AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "socket name empty");
            return;
        }

        if (!SubSpawnManager::GetInstance().MarkRecordReady(uid, subSpawnPid, pidfd, socketName)) {
            AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "terminated during create");
            return;
        }

        {
            std::lock_guard<std::mutex> lock(GetInstance().mutex_);
            auto it = GetInstance().subSpawnMap_.find(uid);
            if (it == GetInstance().subSpawnMap_.end()) {
                TAG_LOGW(AAFwkTag::APPMGR, "record removed before created notify, skip notify, pid:%{public}d",
                    subSpawnPid);
                return;
            }
            // The flag and the created submission share one critical section: a concurrent
            // died path either runs before this section (record erased, both notifications
            // suppressed) or after it (queued behind the created dispatch task).
            it->second->SetCreatedNotified(true);
            DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessCreated(
                subSpawnPid, bundleName, uid, bundleName + SUBSPAWN_PROCESS_NAME_SUFFIX);
        }

        TAG_LOGI(AAFwkTag::APPMGR, "subspawn ready, pid:%{public}d, uid:%{public}d",
            subSpawnPid, uid);
    });
}

pid_t SubSpawnManager::StartChildViaSubSpawn(int32_t uid, const AppSpawnStartMsg &startMsg,
    const std::shared_ptr<AppSpawnClient> &spawnClient)
{
    if (!spawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "null spawn client, uid:%{public}d", uid);
        return -1;
    }
    auto forkStartTime = std::chrono::system_clock::now();
    std::shared_ptr<SubSpawnRecord> record;
    std::string socketName;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subSpawnMap_.find(uid);
        if (it == subSpawnMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "no ready subspawn record, uid:%{public}d", uid);
            return -1;
        }
        record = it->second;
        socketName = record->GetSocketName();
    }
    if (socketName.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "no ready subspawn for uid:%{public}d", uid);
        return -1;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "StartChildViaSubSpawn: connecting to subspawn socket: %{public}s",
        socketName.c_str());
    AppSpawnClientHandle handle = record->GetForkHandle();
    if (handle == nullptr) {
        int32_t ret = AppSpawnClientInitSubspawn(socketName.c_str(), &handle);
        if (ret != 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnClientInitSubspawn fail, errCode:%{public}d, ret:%{public}d",
                static_cast<int32_t>(SubSpawnErrorCode::ERR_SOCKET_CONNECT_FAILED), ret);
            return -1;
        }
        // The record owns the handle for the subspawn's lifetime; its destructor releases it.
        record->SetForkHandle(handle);
    }

    AppSpawnReqMsgHandle reqHandle = nullptr;
    int32_t ret = AppSpawnReqMsgCreate(MSG_APP_SPAWN, startMsg.procName.c_str(), &reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnReqMsgCreate fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_CREATE_FAILED), ret);
        return -1;
    }

    ret = spawnClient->AppspawnCreateDefaultMsg(startMsg, reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppspawnCreateDefaultMsg fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_FILL_FAILED), ret);
        AppSpawnReqMsgFree(reqHandle);
        return -1;
    }

    AppSpawnResult result = {0};
    TAG_LOGD(AAFwkTag::APPMGR, "StartChildViaSubSpawn: sending MSG_APP_SPAWN to subspawn");
    TAG_LOGD(AAFwkTag::APPMGR, "fork msg: procName:%{public}s, uid:%{public}d, gid:%{public}d, fds:%{public}zu",
        startMsg.procName.c_str(), startMsg.uid, startMsg.gid, startMsg.fds.size());
    ret = AppSpawnClientSendMsg(handle, reqHandle, &result);
    if (ret != 0 || result.pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "subspawn fork child fail, errCode:%{public}d, ret:%{public}d, pid:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_FORK_FAILED), ret, result.pid);
        return -1;
    }

    auto costMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now() - forkStartTime).count();
    TAG_LOGI(AAFwkTag::APPMGR, "child created via subspawn, pid:%{public}d, uid:%{public}d, cost:%{public}lld ms",
        result.pid, uid, costMs);
    return result.pid;
}

void SubSpawnManager::OnSubSpawnExited(pid_t subSpawnPid)
{
    std::shared_ptr<SubSpawnRecord> record;
    int32_t uid = 0;
    std::string killReason;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pidIt = pidToRecordMap_.find(subSpawnPid);
        if (pidIt == pidToRecordMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "unknown subspawn pid:%{public}d", subSpawnPid);
            return;
        }
        record = pidIt->second;
        if (record->GetKillReason().empty()) {
            record->SetKillReason("external kill");
        }
        uid = record->GetUid();
        killReason = record->GetKillReason();
        CancelIdleTimer(record);
        pidToRecordMap_.erase(pidIt);
        subSpawnMap_.erase(uid);
        NotifySubSpawnDiedLocked(record, subSpawnPid);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn exited, pid:%{public}d, uid:%{public}d, killReason:%{public}s",
        subSpawnPid, uid, killReason.c_str());
}

void SubSpawnManager::NotifySubSpawnDiedLocked(const std::shared_ptr<SubSpawnRecord> &record, pid_t subSpawnPid)
{
    // mutex_ must be held by the caller so the flag check and the died submission are
    // ordered against the created submission in the create path.
    if (!record->IsCreatedNotified()) {
        TAG_LOGD(AAFwkTag::APPMGR, "skip died notify, created not sent, pid:%{public}d", subSpawnPid);
        return;
    }
    DelayedSingleton<SubSpawnStateObserverManager>::GetInstance()->OnSubSpawnProcessDied(
        subSpawnPid, record->GetBundleName(), record->GetUid(),
        record->GetBundleName() + SUBSPAWN_PROCESS_NAME_SUFFIX);
}

void SubSpawnManager::OnChildProcessCreated(int32_t uid, pid_t childPid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it != subSpawnMap_.end() && it->second->IsReady()) {
        it->second->AddChildPid(childPid);
        CancelIdleTimer(it->second);
        TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessCreated: uid:%{public}d, childPid:%{public}d, count:%{public}zu",
            uid, childPid, it->second->GetChildProcessCount());
    }
}

void SubSpawnManager::OnChildFallbackToNativeSpawn(int32_t uid, pid_t childPid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        return;
    }
    // An eligible child that fell back to nativespawn is live subspawn demand:
    // keep the template from counting down while it runs.
    it->second->AddFallbackPid(childPid);
    CancelIdleTimer(it->second);
    TAG_LOGD(AAFwkTag::APPMGR, "OnChildFallbackToNativeSpawn: uid:%{public}d, childPid:%{public}d, "
        "fallbackCount:%{public}zu", uid, childPid, it->second->GetFallbackChildCount());
}

void SubSpawnManager::OnChildProcessExited(int32_t uid, pid_t childPid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        return;
    }
    const auto &record = it->second;
    if (record->IsReady()) {
        record->RemoveChildPid(childPid);
        TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessExited: uid:%{public}d, childPid:%{public}d, count:%{public}zu",
            uid, childPid, record->GetChildProcessCount());
    }
    // Fallback pids can be tracked while the record is still creating, so their
    // removal must not depend on the ready state.
    if (record->RemoveFallbackPid(childPid)) {
        TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessExited: fallback child gone, uid:%{public}d, "
            "childPid:%{public}d, fallbackCount:%{public}zu", uid, childPid, record->GetFallbackChildCount());
    }
    if (record->IsReady() && !record->HasChildProcesses() && !record->HasFallbackChildren()) {
        StartIdleTimer(record);
        TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessExited: start idle timer, uid:%{public}d", uid);
    }
}

void SubSpawnManager::KillSubSpawnForApp(int32_t uid)
{
    std::shared_ptr<SubSpawnRecord> record;
    pid_t subSpawnPid = 0;
    int32_t pidfd = -1;
    std::string killReason;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subSpawnMap_.find(uid);
        if (it == subSpawnMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "no subspawn record for uid:%{public}d", uid);
            return;
        }
        record = it->second;
        record->SetKillReason("app died");
        CancelIdleTimer(record);
        subSpawnPid = record->GetSubSpawnPid();
        pidfd = record->GetPidFd();
        killReason = record->GetKillReason();
        pidToRecordMap_.erase(subSpawnPid);
        subSpawnMap_.erase(it);
        NotifySubSpawnDiedLocked(record, subSpawnPid);
    }

    if (pidfd >= 0) {
        AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
        TAG_LOGI(AAFwkTag::APPMGR, "killed subspawn pid:%{public}d for uid:%{public}d",
            subSpawnPid, uid);
    }

    TAG_LOGI(AAFwkTag::APPMGR, "subspawn cleanup done for uid:%{public}d, killReason:%{public}s",
        uid, killReason.c_str());
}

void SubSpawnManager::StartIdleTimer(const std::shared_ptr<SubSpawnRecord> &record)
{
    if (!record || record->IsIdleTimerActive()) {
        return;
    }
    // Idle means no live subspawn demand: neither hatched children nor eligible
    // children that fell back to nativespawn.
    if (record->HasChildProcesses() || record->HasFallbackChildren()) {
        return;
    }
    record->SetIdleTimerActive(true);
    int32_t uid = record->GetUid();
    std::string taskName = std::string(IDLE_TIMER_PREFIX) + std::to_string(uid);
    AAFwk::TaskHandlerWrap::GetFfrtHandler()->SubmitTask([uid]() {
        GetInstance().HandleIdleTimeout(uid);
    }, taskName, IDLE_TIMEOUT_MS);
}

void SubSpawnManager::CancelIdleTimer(const std::shared_ptr<SubSpawnRecord> &record)
{
    if (record) {
        record->SetIdleTimerActive(false);
        std::string taskName = std::string(IDLE_TIMER_PREFIX) + std::to_string(record->GetUid());
        AAFwk::TaskHandlerWrap::GetFfrtHandler()->CancelTask(taskName);
    }
}

void SubSpawnManager::HandleIdleTimeout(int32_t uid)
{
    std::shared_ptr<SubSpawnRecord> record;
    pid_t subSpawnPid = 0;
    int32_t pidfd = -1;
    std::string killReason;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subSpawnMap_.find(uid);
        if (it == subSpawnMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "HandleIdleTimeout: no record, uid:%{public}d", uid);
            return;
        }
        record = it->second;
        if (record->HasChildProcesses() || record->HasFallbackChildren() || !record->IsIdleTimerActive()) {
            TAG_LOGD(AAFwkTag::APPMGR, "HandleIdleTimeout: skip, count:%{public}zu, fallbackCount:%{public}zu, "
                "active:%{public}d", record->GetChildProcessCount(), record->GetFallbackChildCount(),
                record->IsIdleTimerActive());
            return;
        }
        record->SetKillReason("idle timeout");
        record->SetIdleTimerActive(false);
        subSpawnPid = record->GetSubSpawnPid();
        pidfd = record->GetPidFd();
        killReason = record->GetKillReason();
        pidToRecordMap_.erase(subSpawnPid);
        subSpawnMap_.erase(it);
        NotifySubSpawnDiedLocked(record, subSpawnPid);
    }

    if (pidfd >= 0) {
        AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
        TAG_LOGI(AAFwkTag::APPMGR, "idle timeout, killed subspawn pid:%{public}d for uid:%{public}d",
            subSpawnPid, uid);
    }

    TAG_LOGI(AAFwkTag::APPMGR, "subspawn idle timeout cleanup done, uid:%{public}d, killReason:%{public}s",
        uid, killReason.c_str());
}

} // namespace AppExecFwk
} // namespace OHOS
