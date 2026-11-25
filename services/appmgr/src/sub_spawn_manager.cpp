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
#include "ffrt_inner.h"
#include "hilog_tag_wrapper.h"
#include "task_handler_wrap.h"

namespace OHOS {
namespace AppExecFwk {

namespace {
constexpr const char* IDLE_TIMER_PREFIX = "SubSpawnIdle_";
}

SubSpawnManager::SubSpawnManager() {}

SubSpawnManager::~SubSpawnManager() {}

SubSpawnManager &SubSpawnManager::GetInstance()
{
    static SubSpawnManager instance;
    return instance;
}

bool SubSpawnManager::ShouldUseSubSpawn(int32_t childProcessType,
    const std::vector<std::string> &preloadSoList, const std::string &nativeLibraryPath, bool isolationMode)
{
    if (childProcessType != CHILD_PROCESS_TYPE_NATIVE_ARGS) {
        TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: not native args child, type:%{public}d", childProcessType);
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
    TAG_LOGD(AAFwkTag::APPMGR, "ShouldUseSubSpawn: true, soList size:%{public}zu", preloadSoList.size());
    return true;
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

pid_t SubSpawnManager::DoCreateSubSpawn(int32_t uid,
    const std::string &bundleName, const AppSpawnStartMsg &startMsg)
{
    auto startTime = std::chrono::system_clock::now();
    TAG_LOGI(AAFwkTag::APPMGR, "DoCreateSubSpawn uid:%{public}d, bundle:%{public}s",
        uid, bundleName.c_str());

    // Defense-in-depth: appUid is inherited by copy from the caller's startMsg and has no
    // default initializer in AppSpawnStartMsg; a caller that assembles startMsg without
    // going through SetAppInfo would silently forward a garbage ownership uid to appspawn.
    // Reject it here so the create fails cleanly and falls back to nativespawn.
    if (startMsg.appUid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid appUid:%{public}d, abort subspawn create, uid:%{public}d",
            startMsg.appUid, uid);
        return -1;
    }

    AppSpawnClientHandle handle = nullptr;
    ErrCode ret = AppSpawnClientInit(APPSPAWN_SERVER_NAME, &handle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnClientInit fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_SOCKET_CONNECT_FAILED), ret);
        return -1;
    }

    AppSpawnReqMsgHandle reqHandle = nullptr;
    ret = AppSpawnReqMsgCreate(MSG_SUBSPAWN_CREATE, bundleName.c_str(), &reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnReqMsgCreate fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_CREATE_FAILED), ret);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    AppSpawnStartMsg subSpawnMsg = startMsg;
    subSpawnMsg.fds.clear();
    subSpawnMsg.uid = uid;
    subSpawnMsg.gid = uid;
#ifdef SUPPORT_CHILD_PROCESS
    subSpawnMsg.childProcessType = CHILD_PROCESS_TYPE_NOT_CHILD;
#endif
    AppSpawnClient spawnClient(APPSPAWN_SERVER_NAME);
    ret = spawnClient.AppspawnCreateDefaultMsg(subSpawnMsg, reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppspawnCreateDefaultMsg fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_FILL_FAILED), ret);
        AppSpawnReqMsgFree(reqHandle);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    AppSpawnResult result = {0};
    TAG_LOGD(AAFwkTag::APPMGR, "DoCreateSubSpawn: sending MSG_SUBSPAWN_CREATE to appspawn");
    // AppSpawnClientSendMsg frees reqHandle on all of its exits, so reqHandle must
    // not be touched afterwards; the client handle is released by the caller.
    ret = AppSpawnClientSendMsg(handle, reqHandle, &result);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnClientSendMsg fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_SEND_FAILED), ret);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    if (result.pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "subspawn create fail, errCode:%{public}d, result:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_CREATE_FAILED), result.result);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    auto costMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now() - startTime).count();
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn created, pid:%{public}d, cost:%{public}lld ms",
        result.pid, costMs);
    AppSpawnClientDestroy(handle);
    return result.pid;
}

bool SubSpawnManager::AddCreatingRecord(int32_t uid, const std::string &bundleName)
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
        TAG_LOGE(AAFwkTag::APPMGR, "Failed to create SubSpawnRecord for uid:%{public}d", uid);
        return false;
    }
    record->SetState(SubSpawnState::CREATING);
    subSpawnMap_[uid] = record;
    return true;
}

void SubSpawnManager::HandleCreateFailure(int32_t uid, pid_t subSpawnPid, const std::string &killReason)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        return;
    }
    it->second->SetKillReason(killReason);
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
    return true;
}

void SubSpawnManager::AsyncCreateSubSpawn(int32_t uid,
    const std::string &bundleName, const AppSpawnStartMsg &startMsg)
{
    if (!AddCreatingRecord(uid, bundleName)) {
        return;
    }

    AppSpawnStartMsg startMsgCopy = startMsg;
    ffrt::submit([=]() {
        pid_t subSpawnPid = SubSpawnManager::GetInstance().DoCreateSubSpawn(uid, bundleName, startMsgCopy);
        if (subSpawnPid <= 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "async create subspawn failed, errCode:%{public}d, uid:%{public}d",
                static_cast<int32_t>(SubSpawnErrorCode::ERR_CREATE_FAILED), uid);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "create_failed");
            return;
        }

        if (!AppPidFdManager::GetInstance().AddWatcher(subSpawnPid, PidFdType::SUBSPAWN)) {
            TAG_LOGE(AAFwkTag::APPMGR, "pidfd register failed, kill subspawn directly, pid:%{public}d",
                subSpawnPid);
            // No pidfd available here (registration failed); pid is the only remaining cleanup handle.
            kill(subSpawnPid, SIGKILL);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "pidfd_failed");
            return;
        }
        int32_t pidfd = AppPidFdManager::GetInstance().GetWatchedPidFd(subSpawnPid);

        std::string socketName = SubSpawnManager::GetInstance().QuerySocketNameByUid(uid);
        if (socketName.empty()) {
            TAG_LOGE(AAFwkTag::APPMGR, "socketName empty after create, killing subspawn pid:%{public}d",
                subSpawnPid);
            AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "socket_name_empty");
            return;
        }

        if (!SubSpawnManager::GetInstance().MarkRecordReady(uid, subSpawnPid, pidfd, socketName)) {
            AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
            SubSpawnManager::GetInstance().HandleCreateFailure(uid, subSpawnPid, "terminated_during_create");
            return;
        }

        TAG_LOGI(AAFwkTag::APPMGR, "subspawn ready, pid:%{public}d, uid:%{public}d",
            subSpawnPid, uid);
    });
}

std::string SubSpawnManager::GetForkSocketName(int32_t uid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it == subSpawnMap_.end()) {
        return "";
    }
    if (it->second->IsCreating()) {
        TAG_LOGD(AAFwkTag::APPMGR, "subspawn creating, errCode:%{public}d, uid:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_CREATING), uid);
        return "";
    }
    if (it->second->GetSocketName().empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "subspawn socketName empty, errCode:%{public}d, uid:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_SOCKET_NAME_EMPTY), uid);
        return "";
    }
    return it->second->GetSocketName();
}

AppSpawnStartMsg SubSpawnManager::BuildSubSpawnChildMsg(const AppSpawnStartMsg &startMsg)
{
    AppSpawnStartMsg childMsg = startMsg;
    childMsg.preloadSoList.clear();
    childMsg.appLibPath.clear();
    // The isolated child runs under its per-process isolated uid (startMsg.uid has already
    // been overridden by the caller), and per alignment with appspawn the fork message also
    // carries that uid as the ownership uid. Scoped to the subspawn fork message only: the
    // spawner creation message and any nativespawn fallback keep the app's original uid.
    childMsg.appUid = childMsg.uid;
    return childMsg;
}

pid_t SubSpawnManager::StartProcessBySubSpawn(int32_t uid, const std::string &socketName,
    const AppSpawnStartMsg &startMsg)
{
    auto forkStartTime = std::chrono::system_clock::now();
    TAG_LOGD(AAFwkTag::APPMGR, "StartProcessBySubSpawn: connecting to subspawn socket: %{public}s",
        socketName.c_str());
    AppSpawnClientHandle handle = nullptr;
    int ret = AppSpawnClientInitSubspawn(socketName.c_str(), &handle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnClientInitSubspawn fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_SOCKET_CONNECT_FAILED), ret);
        return -1;
    }

    AppSpawnReqMsgHandle reqHandle = nullptr;
    ret = AppSpawnReqMsgCreate(MSG_APP_SPAWN, startMsg.procName.c_str(), &reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppSpawnReqMsgCreate fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_CREATE_FAILED), ret);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    AppSpawnStartMsg childMsg = BuildSubSpawnChildMsg(startMsg);
    AppSpawnClient spawnClient(APPSPAWN_SERVER_NAME);
    ret = spawnClient.AppspawnCreateDefaultMsg(childMsg, reqHandle);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "AppspawnCreateDefaultMsg fail, errCode:%{public}d, ret:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_MSG_FILL_FAILED), ret);
        AppSpawnReqMsgFree(reqHandle);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    AppSpawnResult result = {0};
    TAG_LOGD(AAFwkTag::APPMGR, "StartProcessBySubSpawn: sending MSG_APP_SPAWN to subspawn");
    TAG_LOGD(AAFwkTag::APPMGR, "fork msg: procName:%{public}s, uid:%{public}d, gid:%{public}d, fds:%{public}zu",
        childMsg.procName.c_str(), childMsg.uid, childMsg.gid, childMsg.fds.size());
    // AppSpawnClientSendMsg frees reqHandle on all of its exits, so reqHandle must
    // not be touched afterwards; the client handle is released by the caller.
    ret = AppSpawnClientSendMsg(handle, reqHandle, &result);
    if (ret != 0 || result.pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "subspawn fork child fail, errCode:%{public}d, ret:%{public}d, pid:%{public}d",
            static_cast<int32_t>(SubSpawnErrorCode::ERR_FORK_FAILED), ret, result.pid);
        AppSpawnClientDestroy(handle);
        return -1;
    }

    auto costMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now() - forkStartTime).count();
    TAG_LOGI(AAFwkTag::APPMGR, "child created via subspawn, pid:%{public}d, uid:%{public}d, cost:%{public}lld ms",
        result.pid, uid, costMs);
    AppSpawnClientDestroy(handle);
    return result.pid;
}

pid_t SubSpawnManager::StartChildViaSubSpawn(int32_t uid, const AppSpawnStartMsg &startMsg)
{
    std::string socketName = GetForkSocketName(uid);
    if (socketName.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "no ready subspawn for uid:%{public}d", uid);
        return -1;
    }
    return StartProcessBySubSpawn(uid, socketName, startMsg);
}

void SubSpawnManager::OnSubSpawnExited(pid_t subSpawnPid)
{
    std::shared_ptr<SubSpawnRecord> record;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pidIt = pidToRecordMap_.find(subSpawnPid);
        if (pidIt == pidToRecordMap_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "unknown subspawn pid:%{public}d", subSpawnPid);
            return;
        }
        record = pidIt->second;
        pidToRecordMap_.erase(pidIt);
        subSpawnMap_.erase(record->GetUid());
    }
    if (record->GetKillReason().empty()) {
        record->SetKillReason("external kill");
    }
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn exited, pid:%{public}d, uid:%{public}d, killReason:%{public}s",
        subSpawnPid, record->GetUid(), record->GetKillReason().c_str());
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

void SubSpawnManager::OnChildProcessExited(int32_t uid, pid_t childPid)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = subSpawnMap_.find(uid);
    if (it != subSpawnMap_.end() && it->second->IsReady()) {
        it->second->RemoveChildPid(childPid);
        TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessExited: uid:%{public}d, childPid:%{public}d, count:%{public}zu",
            uid, childPid, it->second->GetChildProcessCount());
        if (!it->second->HasChildProcesses()) {
            StartIdleTimer(it->second);
            TAG_LOGD(AAFwkTag::APPMGR, "OnChildProcessExited: start idle timer, uid:%{public}d", uid);
        }
    }
}

void SubSpawnManager::OnAppProcessDied(int32_t uid)
{
    std::shared_ptr<SubSpawnRecord> record;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subSpawnMap_.find(uid);
        if (it == subSpawnMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "no subspawn record for uid:%{public}d", uid);
            return;
        }
        record = it->second;
        record->SetKillReason("app_died");
        pidToRecordMap_.erase(record->GetSubSpawnPid());
        subSpawnMap_.erase(it);
    }

    CancelIdleTimer(record);

    pid_t subSpawnPid = record->GetSubSpawnPid();
    int32_t pidfd = record->GetPidFd();
    if (pidfd >= 0) {
        AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
        TAG_LOGI(AAFwkTag::APPMGR, "killed subspawn pid:%{public}d for uid:%{public}d",
            subSpawnPid, uid);
    }

    TAG_LOGI(AAFwkTag::APPMGR, "subspawn cleanup done for uid:%{public}d, killReason:%{public}s",
        uid, record->GetKillReason().c_str());
}

void SubSpawnManager::StartIdleTimer(const std::shared_ptr<SubSpawnRecord> &record)
{
    if (!record || record->IsIdleTimerActive()) {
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
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = subSpawnMap_.find(uid);
        if (it == subSpawnMap_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "HandleIdleTimeout: no record, uid:%{public}d", uid);
            return;
        }
        record = it->second;
        if (record->HasChildProcesses() || !record->IsIdleTimerActive()) {
            TAG_LOGD(AAFwkTag::APPMGR, "HandleIdleTimeout: skip, count:%{public}zu, active:%{public}d",
                record->GetChildProcessCount(), record->IsIdleTimerActive());
            return;
        }
        record->SetKillReason("idle_timeout");
        record->SetIdleTimerActive(false);
        pidToRecordMap_.erase(record->GetSubSpawnPid());
        subSpawnMap_.erase(it);
    }

    pid_t subSpawnPid = record->GetSubSpawnPid();
    int32_t pidfd = record->GetPidFd();
    if (pidfd >= 0) {
        AppPidFdManager::GetInstance().KillWatchedProcess(subSpawnPid, pidfd);
        TAG_LOGI(AAFwkTag::APPMGR, "idle timeout, killed subspawn pid:%{public}d for uid:%{public}d",
            subSpawnPid, uid);
    }

    TAG_LOGI(AAFwkTag::APPMGR, "subspawn idle timeout cleanup done, uid:%{public}d, killReason:%{public}s",
        uid, record->GetKillReason().c_str());
}

} // namespace AppExecFwk
} // namespace OHOS
