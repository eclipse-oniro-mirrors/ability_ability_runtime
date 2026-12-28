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

#include "task_mgr/task_manager_service.h"

#include <algorithm>
#include <charconv>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <ctime>
#include <random>
#include <vector>

#include "ability_manager_errors.h"
#include "bundle_mgr_helper.h"
#include "errors.h"
#include "hilog_tag_wrapper.h"
#include "hitrace_meter.h"
#include "in_process_call_wrapper.h"
#include "ability_state_data.h"
#include "app_state_observer_manager.h"
#include "application_state_filter.h"
#include "application_state_observer_stub.h"
#include "if_system_ability_manager.h"
#include "iservice_registry.h"
#include "system_ability_status_change_stub.h"
#include "ipc_skeleton.h"
#include "parameters.h"
#include "securec.h"
#include "task_mgr/crypto_helper.h"
#include "task_mgr/process_schedule.h"
#include "task_mgr/task_priority_judge.h"
#include "saf_agent_fence.h"
#include "saf_result_code.h"

namespace OHOS {
namespace AppExecFwk {
using namespace OHOS::AAFwk;

namespace {
/**
 * Internal in-process observer that funnels ability foreground/background transitions
 * into the task priority judge. Registered with AppStateObserverManager when the task
 * manager assembles; the callbacks arrive on the observer handler thread, so the
 * business lock is taken inside TaskManagerService, not here.
 */
class TaskScheduleAbilityObserver : public ApplicationStateObserverStub {
public:
    TaskScheduleAbilityObserver() = default;
    ~TaskScheduleAbilityObserver() override = default;

    void OnAbilityStateChanged(const AbilityStateData &abilityStateData) override
    {
        bool foreground =
            (abilityStateData.abilityState == static_cast<int32_t>(AbilityState::ABILITY_STATE_FOREGROUND));
        bool background =
            (abilityStateData.abilityState == static_cast<int32_t>(AbilityState::ABILITY_STATE_BACKGROUND));
        bool terminated =
            (abilityStateData.abilityState == static_cast<int32_t>(AbilityState::ABILITY_STATE_TERMINATED) ||
            abilityStateData.abilityState == static_cast<int32_t>(AbilityState::ABILITY_STATE_END));
        if (!foreground && !background && !terminated) {
            return;
        }
        // use the ability's IRObject token address as the dedup key; a nullptr token
        // encodes the seeder sentinel. Foreground inserts, the rest erases.
        uintptr_t token = reinterpret_cast<uintptr_t>(abilityStateData.token.GetRefPtr());
        bool enteringForeground = foreground;
        TAG_LOGD(AAFwkTag::APPMGR,
            "ability state changed, pid: %{public}d state: %{public}d fg: %{public}d",
            abilityStateData.pid, abilityStateData.abilityState, enteringForeground);
        TaskManagerService::GetInstance().OnAbilityForegroundChanged(
            abilityStateData.pid, static_cast<unsigned long>(token), enteringForeground);
    }
};

// samgr calls these back over IPC when SA 186 is removed (the aimgr hosting process
// died — kill -9 included — or the SA was gracefully unloaded) or added (reloaded on
// demand). OnRemoveSystemAbility does not distinguish the two: on a graceful unload
// climgr's OnStop has already detached every record and the sweep is a no-op that
// merely backstops the OnStop/detach race; on a process death it is the only signal.
class CliToolSaDeathListener : public SystemAbilityStatusChangeStub {
public:
    CliToolSaDeathListener() = default;
    ~CliToolSaDeathListener() override = default;

    void OnAddSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override
    {
        if (systemAbilityId != CLI_TOOL_MGR_SA_ID) {
            return;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "climgr sa loaded, cli owner channel resumes");
        TaskManagerService::GetInstance().OnCliOwnerResumed();
    }

    void OnRemoveSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override
    {
        if (systemAbilityId != CLI_TOOL_MGR_SA_ID) {
            return;
        }
        // SA 186 exists only in the aimgr process: object death == hosting process
        // death. samgr additionally reports the SaCrash hisysevent on the same chain.
        TAG_LOGI(AAFwkTag::APPMGR, "climgr sa removed, cli owner death handling");
        TaskManagerService::GetInstance().OnCliOwnerDied();
    }
};

constexpr int64_t MILLIS_PER_SECOND = 1000;
constexpr int32_t BASE_USER_RANGE = 200000;
// Sentinel caller identity for the system-initiated finish paths (timeout / creator death):
// a negative uid skips the creator-ownership check in FinishTaskInner.
constexpr int32_t SYSTEM_INITIATED_UID = -1;
constexpr pid_t SYSTEM_INITIATED_PID = -1;
// Sentinel expected deadline for the finish paths that must not match a specific deadline.
constexpr int64_t SKIP_DEADLINE_CHECK = 0;
constexpr int64_t MIN_TIMER_DELAY_MILLIS = 1;

// System-generated localId: UUID v4, 122 random bits from std::random_device.
std::string GenerateUuidV4()
{
    thread_local std::random_device rng;
    uint64_t hi = (static_cast<uint64_t>(rng()) << 32U) | rng();
    uint64_t lo = (static_cast<uint64_t>(rng()) << 32U) | rng();
    hi = (hi & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL; // version 4
    lo = (lo & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL; // variant 10
    char buf[37] = { 0 };
    // count includes the terminating NUL, so the exact 36-char UUID needs sizeof(buf), not sizeof(buf) - 1.
    if (snprintf_s(buf, sizeof(buf), sizeof(buf), "%08x-%04x-%04x-%04x-%04x%08x",
        static_cast<unsigned>(hi >> 32), static_cast<unsigned>((hi >> 16) & 0xFFFFULL),
        static_cast<unsigned>(hi & 0xFFFFULL), static_cast<unsigned>(lo >> 48),
        static_cast<unsigned>((lo >> 32) & 0xFFFFULL),
        static_cast<unsigned>(lo & 0xFFFFFFFFULL)) < 0) {
        return "";
    }
    return buf;
}
constexpr uint64_t VIRTUAL_DISPLAY_ID_MIN = 500;
constexpr uint64_t VIRTUAL_DISPLAY_ID_MAX = 900;
constexpr uint64_t VIRTUAL_DISPLAY_ID_EXTENDED_MIN = 1000;

AttributionTool DeriveAttributionTool(uint64_t displayId)
{
    bool isVirtual = (displayId >= VIRTUAL_DISPLAY_ID_MIN && displayId <= VIRTUAL_DISPLAY_ID_MAX) ||
        displayId >= VIRTUAL_DISPLAY_ID_EXTENDED_MIN;
    return isVirtual ? AttributionTool::VIRTUAL_SCREEN_ABILITY : AttributionTool::ABILITY;
}

ScheduleAttributionInfo MakeScheduleAttributionInfo(const TaskRecord &taskRecord,
    AttributionId attributionId, const AttributionRecord &attribution)
{
    ScheduleAttributionInfo info;
    info.taskId = taskRecord.taskId;
    info.creatorPid = taskRecord.creatorPid;
    info.creatorUid = taskRecord.creatorUid;
    info.taskLevel = taskRecord.priority;
    info.attributionId = attributionId;
    info.record = attribution;
    return info;
}

std::string FormatCreateTime(int64_t millis)
{
    time_t seconds = static_cast<time_t>(millis / MILLIS_PER_SECOND);
    struct tm timeInfo = {};
    localtime_r(&seconds, &timeInfo);
    char buffer[32] = { 0 };
    if (strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeInfo) == 0) {
        return std::to_string(millis);
    }
    return std::string(buffer) + "." + std::to_string(millis % MILLIS_PER_SECOND);
}

std::string AttributionsToString(const std::map<AttributionId, AttributionRecord> &attributions)
{
    std::string result;
    for (auto it = attributions.begin(); it != attributions.end(); ++it) {
        if (it != attributions.begin()) {
            result += ";";
        }
        result += std::to_string(it->first) + ":" + std::to_string(it->second.pid) +
            "(" + AttributionToolToString(it->second.tool) + ",owner=" +
            std::to_string(it->second.ownerUid) + ")";
    }
    return result;
}

/**
 * @brief Zeroes a token buffer with volatile stores so the compiler cannot elide the
 *        wipe (plain memset may drop the whole loop for a dead buffer).
 */
void WipeTokenBytes(void *data, size_t len)
{
    volatile uint8_t *p = static_cast<volatile uint8_t *>(data);
    for (size_t i = 0; i < len; ++i) {
        p[i] = 0;
    }
}

bool ParsePidText(const std::string &pidText, pid_t &pid)
{
    pid_t value = 0;
    auto res = std::from_chars(pidText.data(), pidText.data() + pidText.size(), value);
    if (res.ec != std::errc() || res.ptr != pidText.data() + pidText.size()) {
        return false;
    }
    pid = value;
    return true;
}

bool ParseAttributionIdText(const std::string &idText, AttributionId &attributionId)
{
    AttributionId value = 0;
    auto res = std::from_chars(idText.data(), idText.data() + idText.size(), value);
    if (res.ec != std::errc() || res.ptr != idText.data() + idText.size()) {
        return false;
    }
    attributionId = value;
    return true;
}

void TimerCallback(void *data)
{
    TimeoutContext *ctx = static_cast<TimeoutContext *>(data);
    if (ctx == nullptr) {
        return;
    }
    std::string taskId = ctx->taskId;
    int64_t deadline = ctx->deadlineMillis;
    TaskManagerService::GetInstance().OnTaskTimeout(taskId, deadline);
}
}  // namespace

std::atomic<AttributionId> TaskManagerService::attributionRecordId_ = 1;

TaskManagerService::TaskManagerService()
{
    TAG_LOGI(AAFwkTag::APPMGR, "created");
}

TaskManagerService::~TaskManagerService()
{
    TAG_LOGD(AAFwkTag::APPMGR, "destroyed");
}

TaskManagerService &TaskManagerService::GetInstance()
{
    static TaskManagerService instance;
    return instance;
}

int32_t TaskManagerService::StartTask(const std::string &taskId, const AppExecFwk::AgentTaskOptions &options)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!IsTaskIdLengthValid(taskId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu", taskId.size());
        return INVALID_PARAMETERS_ERR;
    }
    if (!CheckAgentTaskTimeout(options.timeout)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, timeout: %{public}d", options.timeout);
        return INVALID_PARAMETERS_ERR;
    }
    TaskCallerInfo caller = GetCallerInfo();
    std::vector<uint8_t> authToken;
    int32_t safRet = OHOS::Security::SAF::SafAgentFence::RetrieveAuthTokenByTaskId(
        static_cast<uint32_t>(caller.uid), taskId, authToken);
    if (safRet != SAF_SUCCESS) {
        TAG_LOGW(AAFwkTag::APPMGR, "task rejected by security fence, ret: %{public}d", safRet);
        return INVALID_PARAMETERS_ERR;
    }
    bool el5LockHeld = false;
    if (PrepareEl5UserAccess(caller, authToken, el5LockHeld) != ERR_OK) {
        return INNER_ERR;
    }
    RegisterScheduleListeners();
    auto &judge = TaskPriorityJudge::GetInstance();
    judge.TrackForeground(caller.pid);
    int32_t priority = judge.JudgeLevel(caller.pid);
    TAG_LOGI(AAFwkTag::APPMGR, "judged priority: %{public}d for caller uid: %{public}d",
        priority, caller.uid);
    int32_t ret = StartTaskInner(caller, taskId, priority, options.timeout, el5LockHeld);
    if (ret != ERR_OK && el5LockHeld) {
        ReleaseEl5UserAccess(caller.userId);
    }
    return ret;
}

int32_t TaskManagerService::PrepareEl5UserAccess(const TaskCallerInfo &caller,
    std::vector<uint8_t> &authToken, bool &el5LockHeld)
{
    if (caller.userId <= 0 || authToken.empty()) {
        return ERR_OK;
    }
    int32_t el5Ret = CryptoHelper::GetInstance().DecryptUserKey(
        static_cast<uint32_t>(caller.userId), authToken);
    WipeTokenBytes(authToken.data(), authToken.size() * sizeof(uint8_t));
    if (el5Ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "unlock el5 failed, userId: %{public}d, ret: %{public}d",
            caller.userId, el5Ret);
        return INNER_ERR;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "el5 user key unlocked, userId: %{public}d", caller.userId);
    int32_t acquireRet = CryptoHelper::GetInstance().AcquireUserAccess(caller.userId);
    if (acquireRet != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "acquire el5 user access failed, userId: %{public}d, ret: %{public}d",
            caller.userId, acquireRet);
        return INNER_ERR;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "el5 user access acquired, userId: %{public}d", caller.userId);
    el5LockHeld = true;
    return ERR_OK;
}

void TaskManagerService::ReleaseEl5UserAccess(int32_t userId)
{
    int32_t releaseRet = CryptoHelper::GetInstance().ReleaseUserAccess(userId);
    if (releaseRet != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "release el5 user access failed, userId: %{public}d, ret: %{public}d",
            userId, releaseRet);
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "el5 user access release requested, userId: %{public}d", userId);
}

int32_t TaskManagerService::CreateAgentTask(const std::string &title, const std::string &description,
    std::string &localId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    localId.clear();
    if (title.empty() || !IsAgentTaskTextValid(title, TASK_TITLE_MAX_LEN) ||
        !IsAgentTaskTextValid(description, TASK_DESCRIPTION_MAX_LEN)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, title size: %{public}zu, description size: %{public}zu",
            title.size(), description.size());
        return INVALID_PARAMETERS_ERR;
    }
    TaskCallerInfo caller = GetCallerInfo();
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        // Global ceiling on total records in tasks_ (agent + systemapi channels),
        // then the per-app ceiling on live agent tasks (SUBMITTED + WORKING).
        if (tasks_.size() >= GetMaxTasksGlobal()) {
            TAG_LOGW(AAFwkTag::APPMGR, "global task quota exhausted, count: %{public}zu, "
                "limit: %{public}u", tasks_.size(), GetMaxTasksGlobal());
            return ERR_INVALID_OPERATION;
        }
        auto countIt = taskCountByUid_.find(caller.uid);
        if (countIt != taskCountByUid_.end() && countIt->second >= GetMaxTasksPerApp()) {
            TAG_LOGW(AAFwkTag::APPMGR, "per-app task quota exhausted, uid: %{public}d, "
                "count: %{public}u, limit: %{public}u", caller.uid, countIt->second,
                GetMaxTasksPerApp());
            return ERR_TASK_SUBMITTED_EXCEEDED;
        }
        // localId is the task key shared by both channels, so it must dodge the key table.
        constexpr int32_t LOCAL_ID_MAX_RETRY = 5;
        bool inserted = false;
        for (int32_t i = 0; i < LOCAL_ID_MAX_RETRY; ++i) {
            std::string candidate = GenerateUuidV4();
            if (candidate.empty()) {
                TAG_LOGE(AAFwkTag::APPMGR, "localId generation failed");
                return INNER_ERR;
            }
            if (tasks_.find(candidate) != tasks_.end()) {
                TAG_LOGW(AAFwkTag::APPMGR, "localId hits existing key, candidate: %{private}s",
                    candidate.c_str());
                continue;
            }
            TaskRecord record;
            record.taskId = candidate;
            record.title = title;
            record.description = description;
            record.creatorUid = caller.uid;
            record.creatorPid = caller.pid;
            record.creatorTokenId = caller.tokenId;
            record.userId = caller.userId;
            record.creatorBundleName = caller.bundleName;
            record.createTimeMillis = NowMillis();
            record.fromAgentApi = true;
            // The record enters the store in SUBMITTED directly; CREATE has no handler.
            record.state = &AgentTaskSubmittedState::GetInstance();
            if (tasks_.emplace(candidate, std::move(record)).second) {
                localId = candidate;
                inserted = true;
                ChangeTaskCountLocked(caller.uid, 1);
                break;
            }
            TAG_LOGW(AAFwkTag::APPMGR, "localId insert raced, candidate: %{private}s",
                candidate.c_str());
        }
        if (!inserted) {
            TAG_LOGE(AAFwkTag::APPMGR, "localId generation retries exhausted");
            return INNER_ERR;
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "agent task submitted, localId: %{private}s, title size: %{public}zu, "
        "creator uid: %{public}d, pid: %{public}d, bundle: %{public}s",
        localId.c_str(), title.size(), caller.uid, caller.pid, caller.bundleName.c_str());
    return ERR_OK;
}

int32_t TaskManagerService::StartAgentTask(const std::string &localId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!IsTaskIdLengthValid(localId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, localId size: %{public}zu", localId.size());
        return INVALID_PARAMETERS_ERR;
    }
    TaskCallerInfo caller = GetCallerInfo();
    RegisterScheduleListeners();
    auto &judge = TaskPriorityJudge::GetInstance();
    judge.TrackForeground(caller.pid);
    int32_t priority = judge.JudgeLevel(caller.pid);
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(localId);
        // One app uid hosts several processes; only the creating process itself may activate.
        if (it == tasks_.end() || !it->second.fromAgentApi ||
            it->second.creatorUid != caller.uid || it->second.creatorPid != caller.pid) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found or caller is not the creator process, rejected, "
                "localId: %{private}s", localId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.state->GetState() == AgentTaskState::WORKING) {
            TAG_LOGW(AAFwkTag::APPMGR, "task already activated, localId: %{private}s", localId.c_str());
            return ERR_TASK_ALREADY_EXISTS;
        }
        int32_t timeoutSeconds = GetTimeoutSeconds();
        // Stamp the activation inputs first: the handler arms the timeout timer
        // from record.deadlineMillis, so the deadline must be on the record before
        // the transition. The submitted-count drop, the timer arm and the roll-back
        // on timer failure all live in AgentTaskSubmittedState::HandleActivate now.
        it->second.priority = priority;
        it->second.timeoutSeconds = timeoutSeconds;
        it->second.deadlineMillis = NowMillis() + static_cast<int64_t>(timeoutSeconds) * MILLIS_PER_SECOND;
        AgentTaskState nextState = AgentTaskState::UNSPECIFIED;
        if (ApplyAgentTransitionLocked(it->second, &AgentTaskStateBase::HandleActivate, nextState) != ERR_OK) {
            return INNER_ERR;
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "agent task activated, localId: %{private}s, priority: %{public}d, "
        "creator uid: %{public}d, pid: %{public}d", localId.c_str(), priority, caller.uid, caller.pid);
    return ERR_OK;
}

int32_t TaskManagerService::FinishAgentTask(const std::string &localId, const std::string &reason)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!IsTaskIdLengthValid(localId) || !IsAgentTaskTextValid(reason, TASK_REASON_MAX_LEN)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, localId size: %{public}zu, reason size: %{public}zu",
            localId.size(), reason.size());
        return INVALID_PARAMETERS_ERR;
    }
    TaskCallerInfo caller = GetCallerInfo();
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(localId);
        // One app uid hosts several processes; only the creating process itself may finish.
        // An agent task is finished through this channel only by its own creator; the
        // systemapi finishTask keeps serving the records it created.
        if (it == tasks_.end() || !it->second.fromAgentApi ||
            it->second.creatorUid != caller.uid || it->second.creatorPid != caller.pid) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found or caller is not the creator process, rejected, "
                "localId: %{private}s", localId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.state->GetState() == AgentTaskState::SUBMITTED) {
            // A never-activated ticket ends directly: nothing was scheduled, no timer armed.
            AgentTaskState nextState = AgentTaskState::UNSPECIFIED;
            ApplyAgentTransitionLocked(it->second, &AgentTaskStateBase::HandleFinish, nextState);
            tasks_.erase(it);
            TAG_LOGI(AAFwkTag::APPMGR, "agent task finished before activation, localId: %{private}s, "
                "reason: %{public}s", localId.c_str(), reason.c_str());
            return ERR_OK;
        }
    }
    // Lock discipline: FinishTaskInner locks internally; log outside the mutex.
    TAG_LOGI(AAFwkTag::APPMGR, "agent task finishing, localId: %{private}s, reason: %{public}s",
        localId.c_str(), reason.c_str());
    return FinishTaskInner(localId, TaskFinishReason::FINISHED_BY_CALLER, caller.uid, caller.pid,
        SKIP_DEADLINE_CHECK);
}

int32_t TaskManagerService::GetAgentTaskInfo(const std::string &localId, AgentTaskInfo &info)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!IsTaskIdLengthValid(localId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, localId size: %{public}zu", localId.size());
        return INVALID_PARAMETERS_ERR;
    }
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(localId);
        // Only agent-channel records carry a state; a systemapi startTask record
        // sharing the key would answer UNSPECIFIED, so it is reported as not live.
        if (it != tasks_.end() && it->second.fromAgentApi) {
            info.localId = localId;
            info.creatorUid = it->second.creatorUid;
            info.creatorPid = it->second.creatorPid;
            info.state = it->second.state->GetState();
            return ERR_OK;
        }
    }
    // Terminal records are erased on finish (delete-as-terminal), so a live miss
    // covers both never-created and already-terminal tasks.
    TAG_LOGW(AAFwkTag::APPMGR, "task not live, localId: %{private}s", localId.c_str());
    return ERR_TASK_NOT_FOUND;
}

int32_t TaskManagerService::FinishTask(const std::string &taskId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (taskId.size() < TASK_ID_MIN_LEN || taskId.size() > TASK_ID_MAX_LEN) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu", taskId.size());
        return INVALID_PARAMETERS_ERR;
    }
    return FinishTaskInner(taskId, TaskFinishReason::FINISHED_BY_CALLER, IPCSkeleton::GetCallingUid(),
        IPCSkeleton::GetCallingPid(), SKIP_DEADLINE_CHECK);
}

int32_t TaskManagerService::StartTaskInner(const TaskCallerInfo &caller, const std::string &taskId,
    int32_t priority, int32_t timeout, bool el5LockHeld)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    if (tasks_.size() >= GetMaxTasksGlobal()) {
        TAG_LOGW(AAFwkTag::APPMGR, "too many tasks: %{public}zu", tasks_.size());
        return ERR_INVALID_OPERATION;
    }
    if (tasks_.find(taskId) != tasks_.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "task already exists, taskId: %{public}s", taskId.c_str());
        return ERR_TASK_ALREADY_EXISTS;
    }
    TaskRecord record;
    record.taskId = taskId;
    record.priority = priority;
    record.creatorUid = caller.uid;
    record.creatorPid = caller.pid;
    record.creatorTokenId = caller.tokenId;
    record.userId = caller.userId;
    record.el5LockHeld = el5LockHeld;
    record.creatorBundleName = caller.bundleName;
    record.timeoutSeconds = timeout != 0 ? timeout : GetTimeoutSeconds();
    record.createTimeMillis = NowMillis();
    record.deadlineMillis = record.createTimeMillis +
        static_cast<int64_t>(record.timeoutSeconds) * MILLIS_PER_SECOND;
    record.timeoutCtx = StartTimeoutTimer(taskId, record.deadlineMillis);
    if (record.timeoutCtx == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "start timeout timer failed, taskId: %{public}s", taskId.c_str());
        return INNER_ERR;
    }
    tasks_.emplace(taskId, std::move(record));
    TAG_LOGI(AAFwkTag::APPMGR,
        "task started, taskId: %{public}s, priority: %{public}d, creator uid: %{public}d, pid: %{public}d, "
        "bundle: %{public}s, timeout(s): %{public}d",
        taskId.c_str(), priority, caller.uid, caller.pid, caller.bundleName.c_str(), record.timeoutSeconds);
    return ERR_OK;
}

// Maps an active-side finish reason onto the state-machine hop; systemapi records
// (fromAgentApi false) never consult this mapping.
AgentTaskHandler FinishReasonToHandler(TaskFinishReason reason)
{
    switch (reason) {
        case TaskFinishReason::FINISHED_BY_TIMEOUT:
            return &AgentTaskStateBase::HandleTimeout;
        case TaskFinishReason::FINISHED_BY_CREATOR_DIED:
            return &AgentTaskStateBase::HandleCreatorDied;
        case TaskFinishReason::FINISHED_BY_CALLER:
        default:
            return &AgentTaskStateBase::HandleFinish;
    }
}

int32_t TaskManagerService::FinishTaskInner(const std::string &taskId, TaskFinishReason reason,
    int32_t callerUid, pid_t callerPid, int64_t expectedDeadline)
{
    int32_t taskUserId = -1;
    bool el5LockHeld = false;
    std::unique_ptr<TimeoutContext> timerCtx;
    std::vector<AttributionId> attributionIds;
    sptr<ITaskStateCallback> callback;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (expectedDeadline != SKIP_DEADLINE_CHECK && it->second.deadlineMillis != expectedDeadline) {
            TAG_LOGW(AAFwkTag::APPMGR, "deadline mismatch, skip, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        // One app uid hosts several processes; only the creating process itself may finish.
        if (callerUid >= 0 && (it->second.creatorUid != callerUid || it->second.creatorPid != callerPid)) {
            TAG_LOGW(AAFwkTag::APPMGR, "caller is not the creator process, rejected, taskId: %{public}s, "
                "creator uid: %{public}d, pid: %{public}d, caller uid: %{public}d, pid: %{public}d",
                taskId.c_str(), it->second.creatorUid, it->second.creatorPid, callerUid, callerPid);
            return ERR_TASK_NOT_FOUND;
        }
        // The systemapi finish channel serves active records only: a ticket still in
        // SUBMITTED is finished through FinishAgentTask or reclaimed by the creator's
        // death, never through the taskpool channel.
        if (it->second.fromAgentApi && !IsActiveTask(it->second)) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not active, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.fromAgentApi) {
            // Delete-as-terminal: run the final hop and stamp the terminal label
            // into the log; the record itself leaves the map right below.
            AgentTaskState terminalState = AgentTaskState::UNSPECIFIED;
            ApplyAgentTransitionLocked(it->second, FinishReasonToHandler(reason), terminalState);
        }
        int64_t aliveMillis = NowMillis() - it->second.createTimeMillis;
        taskUserId = it->second.userId;
        el5LockHeld = it->second.el5LockHeld;
        for (const auto &attr : it->second.attributions) {
            attributionIds.push_back(attr.first);
        }
        // cache the creator pid BEFORE erasing: the iterator is invalidated by erase,
        // and the untrack check below still needs the identity
        const pid_t creatorPid = it->second.creatorPid;
        timerCtx = std::move(it->second.timeoutCtx);
        tasks_.erase(it);
        TAG_LOGI(AAFwkTag::APPMGR, "task finished, taskId: %{public}s, reason: %{public}s, "
            "alive(ms): %{public}" PRId64, taskId.c_str(), TaskFinishReasonToString(reason), aliveMillis);
        // Release every schedule attribution of the ended task atomically. Revoke active
        // controls before removing all facts, then recompute surviving tasks once per pid;
        // removing handles one by one could otherwise manufacture transient START events.
        ProcessSchedule::GetInstance().OnTaskAttributionsRemoved(taskId, attributionIds);
        // stop foreground tracking when no live task belongs to the creator any more
        bool creatorHasTask = false;
        for (const auto &item : tasks_) {
            if (item.second.creatorPid == creatorPid && IsActiveTask(item.second)) {
                creatorHasTask = true;
                break;
            }
        }
        if (!creatorHasTask) {
            TaskPriorityJudge::GetInstance().UntrackForeground(creatorPid);
        }
        // Snapshot the callback under the mutex so the notification cannot be lost
        // to a concurrent SetTaskStateCallback, and the IPC runs lock-free below.
        callback = taskStateCallback_;
    }
    if (reason == TaskFinishReason::FINISHED_BY_TIMEOUT) {
        timerCtx.reset();
    } else {
        ReleaseTimeoutContext(std::move(timerCtx));
    }
    // Per-task hold: release the EL5 key access lock this task actually acquired at
    // start (only a task whose user key was decrypted first ever holds one) on every
    // successful finish path (caller finish / timeout / creator death all reach here);
    // lock semantics are owned by the el5 filekey manager.
    if (el5LockHeld) {
        ReleaseEl5UserAccess(taskUserId);
    }
    if (callback) {
        callback->OnTaskFinished(taskId, taskUserId);
    }
    NotifyTaskFinished(taskId, taskUserId, reason);
    return ERR_OK;
}

void TaskManagerService::OnTaskTimeout(const std::string &taskId, int64_t expectedDeadline)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called, taskId: %{public}s", taskId.c_str());
    FinishTaskInner(taskId, TaskFinishReason::FINISHED_BY_TIMEOUT, SYSTEM_INITIATED_UID,
        SYSTEM_INITIATED_PID, expectedDeadline);
}

void TaskManagerService::OnProcessDied(pid_t pid, int32_t uid)
{
    // Only the creating process may activate or finish a submitted record, so a dead
    // creator's records are orphaned: reclaim them together with their quota slots.
    RemoveSubmittedTasksByCreatorInner(pid, uid);
    FinishTasksByCreatorInner(pid, uid);
    // RemoveManagedProcessFromAllTasksInner also cleans the schedule index of the dead pid
    // under the task mutex; the task records themselves survive and only lose the
    // attribution, so the task is not finished.
    RemoveManagedProcessFromAllTasksInner(pid);
    // clear the dead process's foreground set so its count cannot leak into future tasks
    TaskPriorityJudge::GetInstance().OnProcessDied(pid);
}

void TaskManagerService::OnAbilityForegroundChanged(pid_t pid, uintptr_t token, bool foreground)
{
    TaskPriorityJudge::GetInstance().OnForegroundAbilityChanged(pid, token, foreground);
    RejudgeTasks(pid);
}

void TaskManagerService::OnSystemLoadLevelChanged(int32_t /* loadLevel: judge cache already updated by the hook */)
{
    RejudgeTasks(SYSTEM_INITIATED_UID);
}

void TaskManagerService::RejudgeTasks(pid_t pid)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    for (auto &item : tasks_) {
        TaskRecord &record = item.second;
        if (pid > 0 && record.creatorPid != pid) {
            continue;
        }
        // A SUBMITTED agent ticket is not scheduled yet: nothing to re-judge.
        if (!IsActiveTask(record)) {
            continue;
        }
        int32_t newLevel = TaskPriorityJudge::GetInstance().JudgeLevel(record.creatorPid);
        if (newLevel == record.priority) {
            continue;  // first-line anti-jitter: unchanged level is not propagated
        }
        TAG_LOGI(AAFwkTag::APPMGR, "task level re-judged, taskId: %{public}s %{public}d -> %{public}d",
            record.taskId.c_str(), record.priority, newLevel);
        record.priority = newLevel;
        // same-mutex delivery keeps the schedule index consistent with the records
        ProcessSchedule::GetInstance().OnTaskLevelChanged(record.taskId, newLevel);
    }
}

void TaskManagerService::RegisterScheduleListeners()
{
    auto &judge = TaskPriorityJudge::GetInstance();
    // One-shot wiring: the hook is stateless, repeated assignment would only add
    // judgeMutex_ contention on every startTask for zero effect.
    static std::mutex hookMutex;
    static bool hookWired = false;
    if (!hookWired) {
        std::lock_guard<std::mutex> lock(hookMutex);
        if (!hookWired) {
            judge.SetLevelChangedHook([](int32_t level) {
                TaskManagerService::GetInstance().OnSystemLoadLevelChanged(level);
            });
            hookWired = true;
        }
    }
    // Deliberately retried on every call: the judge early-returns once registered, and
    // a failed registration is retried on the next task start until the ressched service
    // accepts it (covers the ressched late-start window).
    if (!judge.RegisterSystemLoadListener()) {
        TAG_LOGW(AAFwkTag::APPMGR, "system load listener unavailable, judge falls back to MEDIUM");
    }
    static std::mutex observerMutex;
    static bool observerRegistered = false;
    if (observerRegistered) {
        return;
    }
    std::lock_guard<std::mutex> lock(observerMutex);
    if (observerRegistered) {
        return;
    }
    static sptr<TaskScheduleAbilityObserver> abilityObserver = sptr(new (std::nothrow) TaskScheduleAbilityObserver());
    if (abilityObserver == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "create ability observer failed");
        return;
    }
    // Register under the service's own identity: this entry runs inside a startTask IPC
    // call, and the observer permission check evaluates the CALLING token; without the
    // identity reset the registration result would depend on whichever app calls first.
    // The filter narrows the dispatch to the four ability states the judge consumes, so
    // process/app/page/extension events never reach the observer queue.
    AppStateFilter abilityStateFilter;
    abilityStateFilter.callbacks = FilterCallback::ON_ABILITY_STATE_CHANGED;
    abilityStateFilter.appStateTypes = FilterAppStateType::NONE;
    abilityStateFilter.processStateTypes = FilterProcessStateType::NONE;
    abilityStateFilter.abilityStateTypes = static_cast<FilterAbilityStateType>(
        static_cast<uint32_t>(FilterAbilityStateType::FOREGROUND) |
        static_cast<uint32_t>(FilterAbilityStateType::BACKGROUND) |
        static_cast<uint32_t>(FilterAbilityStateType::DESTROY) |
        static_cast<uint32_t>(FilterAbilityStateType::END));
    int32_t ret = IN_PROCESS_CALL(DelayedSingleton<AppStateObserverManager>::GetInstance()
        ->RegisterApplicationStateObserver(abilityObserver, {}, abilityStateFilter));
    if (ret == ERR_OK) {
        observerRegistered = true;
    } else {
        // retried on the next task start
        TAG_LOGW(AAFwkTag::APPMGR, "register ability state observer failed: %{public}d", ret);
    }
}

void TaskManagerService::EnsureCliOwnerWatch()
{
    // One-shot wiring with retry-on-failure, mirroring RegisterScheduleListeners:
    // static mutex + flag, retried from every climgr-channel registration until samgr
    // accepts it (covers the samgr late-start window). This process' death
    // unsubscribes us automatically on samgr's side, so no teardown path exists.
    // The flag is only read under the mutex: this runs at IPC frequency, so the
    // uncontended lock is free and a lock-free fast path would only race on it.
    static std::mutex watchMutex;
    static bool subscribed = false;
    std::lock_guard<std::mutex> lock(watchMutex);
    if (subscribed) {
        return;
    }
    if (cliOwnerListener_ == nullptr) {
        cliOwnerListener_ = sptr<CliToolSaDeathListener>(new (std::nothrow) CliToolSaDeathListener());
    }
    if (cliOwnerListener_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "create cli owner watch listener failed");
        return;
    }
    auto saManager = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (saManager == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "samgr unavailable, cli owner watch retried on next register");
        return;
    }
    int32_t ret = saManager->SubscribeSystemAbility(CLI_TOOL_MGR_SA_ID, cliOwnerListener_);
    if (ret != ERR_OK) {
        TAG_LOGW(AAFwkTag::APPMGR, "subscribe cli owner watch failed, ret: %{public}d", ret);
        return;
    }
    subscribed = true;
    TAG_LOGI(AAFwkTag::APPMGR, "cli owner watch subscribed, sa: %{public}d", CLI_TOOL_MGR_SA_ID);
}

void TaskManagerService::RemoveSubmittedTasksByCreatorInner(pid_t pid, int32_t uid)
{
    size_t removedCount = 0;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        for (auto it = tasks_.begin(); it != tasks_.end();) {
            TaskRecord &record = it->second;
            if (record.fromAgentApi && record.state->GetState() == AgentTaskState::SUBMITTED &&
                record.creatorPid == pid && record.creatorUid == uid) {
                // Delete-as-terminal: run the lifecycle hop, then erase the record.
                AgentTaskState nextState = AgentTaskState::UNSPECIFIED;
                ApplyAgentTransitionLocked(record, &AgentTaskStateBase::HandleCreatorDied, nextState);
                it = tasks_.erase(it);
                removedCount++;
            } else {
                ++it;
            }
        }
    }
    if (removedCount > 0) {
        TAG_LOGI(AAFwkTag::APPMGR, "submitted records reclaimed by creator death, uid: %{public}d, "
            "pid: %{public}d, count: %{public}zu", uid, pid, removedCount);
    }
}

void TaskManagerService::FinishTasksByCreatorInner(pid_t pid, int32_t uid)
{
    std::vector<std::string> creatorTaskIds;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        for (const auto &item : tasks_) {
            if (item.second.creatorPid == pid && item.second.creatorUid == uid && IsActiveTask(item.second)) {
                creatorTaskIds.push_back(item.first);
            }
        }
    }
    size_t finishedCount = 0;
    for (const auto &taskId : creatorTaskIds) {
        if (FinishTaskInner(taskId, TaskFinishReason::FINISHED_BY_CREATOR_DIED, SYSTEM_INITIATED_UID,
            SYSTEM_INITIATED_PID, SKIP_DEADLINE_CHECK) == ERR_OK) {
            finishedCount++;
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "creator process died handled, uid: %{public}d, pid: %{public}d, "
        "tasks finished: %{public}zu", uid, pid, finishedCount);
}

void TaskManagerService::RemoveManagedProcessFromAllTasksInner(pid_t pid)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    for (auto &item : tasks_) {
        auto &attributions = item.second.attributions;
        for (auto it = attributions.begin(); it != attributions.end();) {
            if (it->second.pid == pid) {
                TAG_LOGI(AAFwkTag::APPMGR, "managed process died, taskId: %{public}s, pid: %{public}d, "
                    "attributionId: %{public}" PRId64, item.first.c_str(), pid, it->first);
                it = attributions.erase(it);
            } else {
                ++it;
            }
        }
    }
    // Clean the dead pid's schedule entries under the same mutex: no late add can resurrect
    // them afterwards, and no concurrent finish can miss them.
    ProcessSchedule::GetInstance().OnProcessDied(pid);
}

void TaskManagerService::OnCliOwnerDied()
{
    cliOwnerDead_.store(true, std::memory_order_release);
    TAG_LOGI(AAFwkTag::APPMGR, "cli owner (climgr host) died, sweeping cli attributions");
    RemoveCliAttributionsByOwnerInner(AIMGR_SERVICE_UID);
}

void TaskManagerService::OnCliOwnerResumed()
{
    cliOwnerDead_.store(false, std::memory_order_release);
    TAG_LOGI(AAFwkTag::APPMGR, "cli owner resumed");
}

void TaskManagerService::RemoveCliAttributionsByOwnerInner(int32_t ownerUid)
{
    // Erase task records under tasksMutex_, then release it before taking scheduleMutex_.
    // Attribution ids are globally unique, so concurrent finish/death cleanup is idempotent
    // and a resumed climgr registration cannot be mistaken for one of these swept ids.
    std::vector<std::pair<std::string, AttributionId>> sweptAttributions;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        for (auto &item : tasks_) {
            auto &attributions = item.second.attributions;
            for (auto it = attributions.begin(); it != attributions.end();) {
                if (it->second.ownerUid == ownerUid && it->second.tool == AttributionTool::CLI) {
                    TAG_LOGI(AAFwkTag::APPMGR, "cli attribution swept by owner death, taskId: %{public}s, "
                        "pid: %{public}d, attributionId: %{public}" PRId64,
                        item.first.c_str(), it->second.pid, it->first);
                    sweptAttributions.emplace_back(item.first, it->first);
                    it = attributions.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }
    for (const auto &item : sweptAttributions) {
        ProcessSchedule::GetInstance().OnAttributionRemoved(item.first, item.second);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "cli owner death handled, uid: %{public}d, swept: %{public}zu",
        ownerUid, sweptAttributions.size());
}

int32_t TaskManagerService::RegisterAttribution(const std::string &taskId,
    const AttributionRecord &attribution, AttributionId &attributionId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    int32_t toolType = static_cast<int32_t>(attribution.tool);
    if (attribution.pid <= 0 ||
        taskId.size() < TASK_ID_MIN_LEN || taskId.size() > TASK_ID_MAX_LEN ||
        toolType < static_cast<int32_t>(AttributionTool::INSIGHT) ||
        toolType > static_cast<int32_t>(AttributionTool::VIRTUAL_SCREEN_ABILITY)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu, pid: %{public}d, "
            "toolType: %{public}d", taskId.size(), attribution.pid, toolType);
        return INVALID_PARAMETERS_ERR;
    }
    if (!IsLiveManagedProcess(attribution.pid)) {
        TAG_LOGW(AAFwkTag::APPMGR, "pid is not a live managed process, rejected, "
            "taskId: %{public}s, pid: %{public}d", taskId.c_str(), attribution.pid);
        return AAFwk::ERR_INVALID_PID;
    }
    return RegisterManagedProcessInner(taskId, attribution, attributionId);
}

int32_t TaskManagerService::RegisterManagedProcessForCaller(const std::string &taskId,
    const AttributionRecord &attribution, int32_t callerUid, AttributionId &attributionId)
{
    // Trusted channel: no pid-liveness check; ownership gate then the shared kernel.
    // The two-lock gap can only misplace one attribution (dump/quota pollution); revisit
    // creatorUid if attribution ever gains authority semantics.
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    int32_t toolType = static_cast<int32_t>(attribution.tool);
    // Shared IsTaskIdValidForAttribution check, aligned with AttributeProcessForAbility.
    // A negative callerUid has no creator anchor and is rejected. uid=0 is valid,
    // but still has to match the task creator's uid.
    if (attribution.pid <= 0 || callerUid < 0 || !IsTaskIdValidForAttribution(taskId) ||
        toolType < static_cast<int32_t>(AttributionTool::INSIGHT) ||
        toolType > static_cast<int32_t>(AttributionTool::ABILITY)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu, pid: %{public}d, "
            "toolType: %{public}d", taskId.size(), attribution.pid, toolType);
        return INVALID_PARAMETERS_ERR;
    }
    // R1 stale in-flight guard: a register IPC that left the dying climgr before the
    // death sweep lands here still carrying the dead process's pid (the IPC stub calls
    // this in-process, the binder pid remains the climgr one — app_mgr_service.cpp
    // RegisterManagedProcess tail). While the dead flag is set the direct climgr
    // channel is rejected outright — no pid comparison: a reloaded climgr gets a new
    // pid, and samgr delivers the SA 186 OnAddSystemAbility resume before the
    // reloaded climgr can send any IPC, so the OnAdd signal is the only channel
    // re-opener. Also wire the death watch on the first climgr-channel registration,
    // retried until samgr accepts it.
    if (attribution.ownerUid == AIMGR_SERVICE_UID) {
        EnsureCliOwnerWatch();
        if (cliOwnerDead_.load(std::memory_order_acquire)) {
            TAG_LOGW(AAFwkTag::APPMGR, "stale register from dead cli owner rejected, taskId: "
                "%{public}s, pid: %{public}d", taskId.c_str(), IPCSkeleton::GetCallingPid());
            return INNER_ERR;
        }
    }
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.creatorUid != callerUid) {
            TAG_LOGW(AAFwkTag::APPMGR, "caller is not the creator, rejected, taskId: %{public}s, "
                "creator uid: %{public}d, caller uid: %{public}d", taskId.c_str(), it->second.creatorUid,
                callerUid);
            return ERR_TASK_NOT_FOUND;
        }
    }
    return RegisterManagedProcessInner(taskId, attribution, attributionId);
}

void TaskManagerService::SetPidValidator(std::function<bool(pid_t)> validator)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    pidValidator_ = validator;
    TAG_LOGI(AAFwkTag::APPMGR, "pid validator %{public}s", validator ? "wired" : "unwired");
}

void TaskManagerService::SetTaskStateCallback(const sptr<ITaskStateCallback> &callback)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    taskStateCallback_ = callback;
    TAG_LOGI(AAFwkTag::APPMGR, "task state callback %{public}s", taskStateCallback_ ? "wired" : "unwired");
}

bool TaskManagerService::IsLiveManagedProcess(pid_t pid)
{
    std::function<bool(pid_t)> validator;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        validator = pidValidator_;
    }
    return !validator || validator(pid);
}

int32_t TaskManagerService::UnregisterManagedProcess(const std::string &taskId,
    AttributionId attributionId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (attributionId <= 0 || taskId.size() < TASK_ID_MIN_LEN || taskId.size() > TASK_ID_MAX_LEN) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu, "
            "attributionId: %{public}" PRId64, taskId.size(), attributionId);
        return INVALID_PARAMETERS_ERR;
    }
    return UnregisterManagedProcessInner(taskId, attributionId);
}

bool TaskManagerService::PrecheckTaskForA2A(const std::string &taskId, uint32_t callerTokenId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!IsTaskIdValidForAttribution(taskId)) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A precheck invalid taskId: %{public}zu", taskId.size());
        return false;
    }
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A precheck task not found, taskId: %{public}s", taskId.c_str());
        return false;
    }
    // A2A attribution targets an active task: a SUBMITTED agent ticket is not
    // scheduled yet and must stay invisible to this precheck.
    if (!IsActiveTask(it->second)) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A precheck task not active, taskId: %{public}s", taskId.c_str());
        return false;
    }
    const TaskRecord &record = it->second;
    if (record.creatorTokenId != callerTokenId) {
        TAG_LOGE(AAFwkTag::APPMGR,
            "A2A precheck ownership mismatch, taskId: %{public}s, "
            "creator tokenId: %{public}u, caller tokenId: %{public}u",
            taskId.c_str(), record.creatorTokenId, callerTokenId);
        return false;
    }
    return true;
}

int32_t TaskManagerService::AttributeTaskForA2A(const std::string &taskId, uint32_t callerTokenId,
    int32_t targetUid, pid_t targetPid, AttributionId &attributionId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    attributionId = 0;
    TAG_LOGD(AAFwkTag::APPMGR, "called, taskId: %{public}s, targetPid: %{public}d",
        taskId.c_str(), targetPid);
    if (targetPid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A attribute invalid targetPid: %{public}d", targetPid);
        return ERR_INVALID_VALUE;
    }
    if (!PrecheckTaskForA2A(taskId, callerTokenId)) {
        return ERR_INVALID_VALUE;
    }
    if (!IsLiveManagedProcess(targetPid)) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A attribute target pid not live managed process, "
            "taskId: %{public}s, targetPid: %{public}d", taskId.c_str(), targetPid);
        return ERR_INVALID_VALUE;
    }
    AttributionRecord attribution;
    attribution.pid = targetPid;
    attribution.uid = targetUid;
    attribution.tool = AttributionTool::A2A;
    int32_t ret = RegisterManagedProcessInner(taskId, attribution, attributionId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "A2A attribute register failed, taskId: %{public}s, ret: %{public}d",
            taskId.c_str(), ret);
    }
    return ret;
}

int32_t TaskManagerService::UnregisterManagedProcessForCaller(const std::string &taskId,
    AttributionId attributionId, int32_t callerUid)
{
    // Ownership gate then delegation; see RegisterManagedProcessForCaller for the gap
    // note. A negative callerUid has no anchor and is rejected.
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (attributionId <= 0 || callerUid < 0 || !IsTaskIdValidForAttribution(taskId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu, "
            "attributionId: %{public}" PRId64, taskId.size(), attributionId);
        return INVALID_PARAMETERS_ERR;
    }
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.creatorUid != callerUid) {
            TAG_LOGW(AAFwkTag::APPMGR, "caller is not the creator, rejected, taskId: %{public}s, "
                "creator uid: %{public}d, caller uid: %{public}d", taskId.c_str(), it->second.creatorUid,
                callerUid);
            return ERR_TASK_NOT_FOUND;
        }
    }
    return UnregisterManagedProcess(taskId, attributionId);
}

int32_t TaskManagerService::RegisterManagedProcessInner(const std::string &taskId,
    const AttributionRecord &attribution, AttributionId &attributionId)
{
    std::unique_ptr<TimeoutContext> replacedCtx;
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        // The attribution channels serve active tasks only: an agent ticket still
        // in SUBMITTED carries no attribution (activation is what schedules it).
        if (it->second.fromAgentApi && !IsActiveTask(it->second)) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not active, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        if (it->second.attributions.size() >= TASK_MAX_ATTRIBUTIONS_PER_TASK) {
            TAG_LOGW(AAFwkTag::APPMGR, "too many attributions, taskId: %{public}s, count: %{public}zu",
                taskId.c_str(), it->second.attributions.size());
            return ERR_INVALID_OPERATION;
        }
        AttributionId newId = attributionRecordId_++;
        AttributionRecord stored = attribution;
        stored.attributedTimeMillis = NowMillis();
        it->second.attributions[newId] = stored;
        attributionId = newId;
        TAG_LOGI(AAFwkTag::APPMGR, "attribution registered, taskId: %{public}s, "
            "attributionId: %{public}" PRId64 ", pid: %{public}d, tool: %{public}s, owner: %{public}d",
            taskId.c_str(), newId, stored.pid, AttributionToolToString(stored.tool), stored.ownerUid);
        if (stored.uid < 0 &&
            (stored.tool == AttributionTool::CLI || stored.tool == AttributionTool::VIRTUAL_SCREEN_ABILITY)) {
            TAG_LOGW(AAFwkTag::APPMGR, "controlled attribution uid missing, scheduling suppressed, "
                "taskId: %{public}s, attributionId: %{public}" PRId64 ", pid: %{public}d, tool: %{public}s",
                taskId.c_str(), newId, stored.pid, AttributionToolToString(stored.tool));
        }
        replacedCtx = RestartTimeoutWindow(taskId, it->second);
        // Feed the schedule index under the same mutex as the record change: the delivery
        // is atomic w.r.t. concurrent finish/death/rejudge, so no orphan entries can
        // survive their task (lock order tasksMutex_ -> scheduleMutex_, scheduleMutex_ is
        // a leaf lock that never calls back).
        ProcessSchedule::GetInstance().OnAttributionAdded(
            MakeScheduleAttributionInfo(it->second, newId, stored));
    }
    ReleaseTimeoutContext(std::move(replacedCtx));
    return ERR_OK;
}

int32_t TaskManagerService::UnregisterManagedProcessInner(const std::string &taskId,
    AttributionId attributionId)
{
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        // See RegisterManagedProcessInner: only an active task carries attributions.
        if (it->second.fromAgentApi && !IsActiveTask(it->second)) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not active, taskId: %{public}s", taskId.c_str());
            return ERR_TASK_NOT_FOUND;
        }
        auto attrIt = it->second.attributions.find(attributionId);
        if (attrIt == it->second.attributions.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "attribution not found, taskId: %{public}s, "
                "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
            return ERR_ATTRIBUTION_NOT_FOUND;
        }
        it->second.attributions.erase(attrIt);
        TAG_LOGI(AAFwkTag::APPMGR, "attribution unregistered, taskId: %{public}s, "
            "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
        // same-mutex delivery, see RegisterManagedProcessInner
        ProcessSchedule::GetInstance().OnAttributionRemoved(taskId, attributionId);
    }
    return ERR_OK;
}

int32_t TaskManagerService::AttributeProcessForAbility(const std::string &taskId, int32_t callerUid,
    pid_t callerPid, int32_t targetUid, pid_t targetPid, uint64_t displayId, AttributionId &attributionId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    attributionId = 0;
    if (!IsTaskIdValidForAttribution(taskId) || targetPid <= 0) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu, targetPid: %{public}d",
            taskId.size(), targetPid);
        return INVALID_PARAMETERS_ERR;
    }
    {
        std::lock_guard<ffrt::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) {
            TAG_LOGW(AAFwkTag::APPMGR, "security: task not alive, ability attribution dropped, taskId: "
                "%{public}s, caller uid: %{public}d, pid: %{public}d, target pid: %{public}d",
                taskId.c_str(), callerUid, callerPid, targetPid);
            return ERR_TASK_NOT_FOUND;
        }
        TaskRecord &record = it->second;
        // Creator-only authorization (Owner ruling): the startAbility channel trusts the
        // task creator alone; a member process carrying the key is not a reporter.
        if (!(callerUid >= 0 && record.creatorUid == callerUid)) {
            TAG_LOGW(AAFwkTag::APPMGR, "security: caller is not the task creator, ability "
                "attribution dropped, taskId: %{public}s, creator uid: %{public}d, caller uid: %{public}d, "
                "pid: %{public}d, target pid: %{public}d", taskId.c_str(), record.creatorUid, callerUid,
                callerPid, targetPid);
            return ERR_TASK_NOT_FOUND;
        }
    }
    if (!IsLiveManagedProcess(targetPid)) {
        TAG_LOGW(AAFwkTag::APPMGR, "pid is not a live managed process, rejected, "
            "taskId: %{public}s, pid: %{public}d", taskId.c_str(), targetPid);
        return AAFwk::ERR_INVALID_PID;
    }
    AttributionRecord attribution;
    attribution.pid = targetPid;
    attribution.uid = targetUid;
    attribution.tool = DeriveAttributionTool(displayId);
    int32_t result = RegisterManagedProcessInner(taskId, attribution, attributionId);
    if (result != ERR_OK) {
        TAG_LOGW(AAFwkTag::APPMGR, "ability attribution register failed, taskId: %{public}s, caller uid: "
            "%{public}d, pid: %{public}d, target pid: %{public}d, result: %{public}d",
            taskId.c_str(), callerUid, callerPid, targetPid, result);
    }
    return result;
}

int32_t TaskManagerService::UpdateTaskAttributionForAbility(const std::string &taskId, AttributionId attributionId,
    int32_t targetUid, uint64_t displayId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!IsTaskIdValidForAttribution(taskId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid param, taskId size: %{public}zu", taskId.size());
        return INVALID_PARAMETERS_ERR;
    }
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    auto taskIt = tasks_.find(taskId);
    if (taskIt == tasks_.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
        return ERR_TASK_NOT_FOUND;
    }
    // See RegisterManagedProcessInner: only an active task carries attributions.
    if (taskIt->second.fromAgentApi && !IsActiveTask(taskIt->second)) {
        TAG_LOGW(AAFwkTag::APPMGR, "task not active, taskId: %{public}s", taskId.c_str());
        return ERR_TASK_NOT_FOUND;
    }
    auto attributionIt = taskIt->second.attributions.find(attributionId);
    if (attributionIt == taskIt->second.attributions.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "attribution not found, taskId: %{public}s, "
            "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
        return ERR_ATTRIBUTION_NOT_FOUND;
    }
    AttributionRecord &attribution = attributionIt->second;
    if (attribution.tool != AttributionTool::ABILITY &&
        attribution.tool != AttributionTool::VIRTUAL_SCREEN_ABILITY) {
        TAG_LOGW(AAFwkTag::APPMGR, "attribution is not in the ability family, taskId: %{public}s, "
            "attributionId: %{public}" PRId64 ", tool: %{public}s",
            taskId.c_str(), attributionId, AttributionToolToString(attribution.tool));
        return INVALID_PARAMETERS_ERR;
    }
    attribution.uid = targetUid;
    attribution.tool = DeriveAttributionTool(displayId);
    TAG_LOGI(AAFwkTag::APPMGR, "attribution updated, taskId: %{public}s, "
        "attributionId: %{public}" PRId64 ", tool: %{public}s",
        taskId.c_str(), attributionId, AttributionToolToString(attribution.tool));
    if (targetUid < 0 && attribution.tool == AttributionTool::VIRTUAL_SCREEN_ABILITY) {
        TAG_LOGW(AAFwkTag::APPMGR, "controlled attribution uid missing, scheduling suppressed, "
            "taskId: %{public}s, attributionId: %{public}" PRId64 ", pid: %{public}d",
            taskId.c_str(), attributionId, attribution.pid);
    }
    ProcessSchedule::GetInstance().OnAttributionUpdated(
        MakeScheduleAttributionInfo(taskIt->second, attributionId, attribution));
    return ERR_OK;
}

std::unique_ptr<TimeoutContext> TaskManagerService::RestartTimeoutWindow(const std::string &taskId,
    TaskRecord &record)
{
    std::unique_ptr<TimeoutContext> previousCtx = std::move(record.timeoutCtx);
    int64_t newDeadline = NowMillis() + static_cast<int64_t>(record.timeoutSeconds) * MILLIS_PER_SECOND;
    record.timeoutCtx = StartTimeoutTimer(taskId, newDeadline);
    if (record.timeoutCtx == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "restart timeout window failed, taskId: %{public}s", taskId.c_str());
        record.timeoutCtx = std::move(previousCtx);
        return nullptr;
    }
    record.deadlineMillis = newDeadline;
    TAG_LOGI(AAFwkTag::APPMGR, "timeout window restarted, taskId: %{public}s, deadline(ms): %{public}" PRId64,
        taskId.c_str(), newDeadline);
    return previousCtx;
}

std::unique_ptr<TimeoutContext> TaskManagerService::StartTimeoutTimer(const std::string &taskId,
    int64_t deadlineMillis)
{
    int64_t delayMillis = std::max(deadlineMillis - NowMillis(), MIN_TIMER_DELAY_MILLIS);
    auto ctx = std::make_unique<TimeoutContext>();
    ctx->taskId = taskId;
    ctx->deadlineMillis = deadlineMillis;
    ctx->handle = ffrt_timer_start(ffrt_qos_default, static_cast<uint64_t>(delayMillis),
        ctx.get(), TimerCallback, false);
    if (ctx->handle == ffrt_error) {
        TAG_LOGE(AAFwkTag::APPMGR, "start timeout timer failed, taskId: %{public}s", taskId.c_str());
        return nullptr;
    }
    return ctx;
}

void TaskManagerService::ReleaseTimeoutContext(std::unique_ptr<TimeoutContext> ctx)
{
    if (ctx == nullptr) {
        return;
    }
    if (ffrt_timer_stop(ffrt_qos_default, ctx->handle) != ffrt_success) {
        TAG_LOGW(AAFwkTag::APPMGR, "stop timeout timer failed, handle: %{public}d", ctx->handle);
    }
}

void TaskManagerService::NotifyTaskFinished(const std::string &taskId, int32_t userId,
    TaskFinishReason reason)
{
    TAG_LOGD(AAFwkTag::APPMGR, "task end notified, taskId: %{public}s, userId: %{public}d, reason: %{public}s",
        taskId.c_str(), userId, TaskFinishReasonToString(reason));
}

// Shared by the all-tasks and single-task dump paths; the field layout is fixed so
// scripts can rely on it.
static std::string FormatTaskRecord(const TaskRecord &record, int64_t now)
{
    int64_t remainSeconds = std::max((record.deadlineMillis - now) / MILLIS_PER_SECOND,
        static_cast<int64_t>(0));
    std::string result = "      task ID #" + record.taskId + "\n";
    result += std::string("        priority [") + TaskPriorityToString(record.priority) + "]\n";
    result += "        creator uid [" + std::to_string(record.creatorUid) + "] pid [" +
        std::to_string(record.creatorPid) + "] bundle [" + record.creatorBundleName + "]\n";
    result += "        managed processes [" + AttributionsToString(record.attributions) + "]\n";
    result += std::string("        sched level [task:") + TaskPriorityToString(record.priority) + "]\n";
    result += "        remain timeout [" + std::to_string(remainSeconds) + "s]\n";
    result += "        create time [" + FormatCreateTime(record.createTimeMillis) + "]\n";
    return result;
}

std::string TaskManagerService::DumpActiveTasks(const std::string &taskId)
{
    std::lock_guard<ffrt::mutex> lock(tasksMutex_);
    int64_t now = NowMillis();
    if (!taskId.empty()) {
        // Exact-id filter: only the task whose id equals the text is dumped.
        auto it = tasks_.find(taskId);
        if (it == tasks_.end() || !IsActiveTask(it->second)) {
            TAG_LOGW(AAFwkTag::APPMGR, "task not found, taskId: %{public}s", taskId.c_str());
            return "TaskManager task not found, taskId: " + taskId + "\n";
        }
        return "TaskManager matched tasks: total=1\n" + FormatTaskRecord(it->second, now);
    }
    std::string result = "TaskManager active tasks: total=" + std::to_string(ActiveTaskCountLocked()) + "\n";
    for (const auto &item : tasks_) {
        if (IsActiveTask(item.second)) {
            result += FormatTaskRecord(item.second, now);
        }
    }
    return result;
}

int32_t TaskManagerService::DumpRegisterManagedProcess(const std::string &taskId,
    const std::string &pidText, const std::string &toolText, std::string &result)
{
    AttributionRecord attribution;
    attribution.tool = AttributionToolFromString(toolText);
    if (!ParsePidText(pidText, attribution.pid) || attribution.pid <= 0 ||
        attribution.tool == AttributionTool::UNKNOWN) {
        result = "error: invalid pid or tool, expected <pid> <insight|cli|a2a|ability|virtual_screen_ability>.\n";
        return INVALID_PARAMETERS_ERR;
    }
    AttributionId attributionId = 0;
    int32_t ret = RegisterAttribution(taskId, attribution, attributionId);
    if (ret == ERR_OK) {
        result = "register ok, attributionId=" + std::to_string(attributionId) + "\n";
    } else {
        result = "register failed: " + std::to_string(ret) + "\n";
    }
    return ret;
}

int32_t TaskManagerService::DumpUnregisterManagedProcess(const std::string &taskId,
    const std::string &idText, std::string &result)
{
    AttributionId attributionId = 0;
    if (!ParseAttributionIdText(idText, attributionId) || attributionId <= 0) {
        result = "error: invalid attribution id.\n";
        return INVALID_PARAMETERS_ERR;
    }
    int32_t ret = UnregisterManagedProcess(taskId, attributionId);
    result = ret == ERR_OK ? "unregister ok\n" : "unregister failed: " + std::to_string(ret) + "\n";
    return ret;
}

TaskManagerService::TaskCallerInfo TaskManagerService::GetCallerInfo()
{
    TaskCallerInfo caller;
    caller.uid = IPCSkeleton::GetCallingUid();
    caller.pid = IPCSkeleton::GetCallingPid();
    caller.tokenId = IPCSkeleton::GetCallingTokenID();
    caller.userId = caller.uid / BASE_USER_RANGE;
    auto bundleMgrHelper = DelayedSingleton<BundleMgrHelper>::GetInstance();
    if (bundleMgrHelper != nullptr) {
        std::string bundleName;
        if (IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(caller.uid, bundleName)) == ERR_OK) {
            caller.bundleName = bundleName;
        }
    }
    return caller;
}

bool TaskManagerService::IsTaskIdLengthValid(const std::string &taskId)
{
    return taskId.size() >= TASK_ID_MIN_LEN && taskId.size() <= TASK_ID_MAX_LEN;
}

int64_t TaskManagerService::NowMillis()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

int32_t TaskManagerService::GetTimeoutSeconds() const
{
    int32_t seconds = OHOS::system::GetIntParameter<int32_t>(TASK_TIMEOUT_PARAM,
        TASK_DEFAULT_TIMEOUT_SECONDS);
    if (seconds <= 0) {
        return TASK_DEFAULT_TIMEOUT_SECONDS;
    }
    return seconds;
}

uint32_t TaskManagerService::GetMaxTasksPerApp() const
{
    int32_t value = OHOS::system::GetIntParameter<int32_t>(TASK_MAX_TASKS_PER_APP_PARAM,
        static_cast<int32_t>(TASK_DEFAULT_MAX_TASKS_PER_APP));
    return value > 0 ? static_cast<uint32_t>(value) : TASK_DEFAULT_MAX_TASKS_PER_APP;
}

uint32_t TaskManagerService::GetMaxTasksGlobal() const
{
    int32_t value = OHOS::system::GetIntParameter<int32_t>(TASK_MAX_TASKS_GLOBAL_PARAM,
        static_cast<int32_t>(TASK_DEFAULT_MAX_TASKS_GLOBAL));
    return value > 0 ? static_cast<uint32_t>(value) : TASK_DEFAULT_MAX_TASKS_GLOBAL;
}

void TaskManagerService::ChangeTaskCountLocked(int32_t uid, int32_t delta)
{
    int32_t count = static_cast<int32_t>(taskCountByUid_[uid]) + delta;
    if (count > 0) {
        taskCountByUid_[uid] = static_cast<uint32_t>(count);
    } else {
        taskCountByUid_.erase(uid);
    }
}

bool TaskManagerService::ArmTimeoutTimerLocked(TaskRecord &record)
{
    record.timeoutCtx = StartTimeoutTimer(record.taskId, record.deadlineMillis);
    if (record.timeoutCtx == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "start timeout timer failed, localId: %{public}s", record.taskId.c_str());
        return false;
    }
    return true;
}

size_t TaskManagerService::ActiveTaskCountLocked()
{
    size_t count = 0;
    for (const auto &item : tasks_) {
        if (IsActiveTask(item.second)) {
            count++;
        }
    }
    return count;
}

int32_t TaskManagerService::ApplyAgentTransitionLocked(TaskRecord &record, AgentTaskHandler handler,
    AgentTaskState &nextState)
{
    const AgentTaskState from = record.state->GetState();
    int32_t ret = (record.state->*handler)(record, *this, nextState);
    if (ret != ERR_OK) {
        // ERR_TASK_STATE_INVALID is an illegal transition; any other failure
        // (timer arm failed) has already rolled the flip back.
        TAG_LOGW(AAFwkTag::APPMGR, "agent task transition not applied, taskId: %{private}s, "
            "from: %{public}u, err: %{public}d", record.taskId.c_str(),
            static_cast<uint32_t>(from), ret);
        return ret;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "agent task transition applied, taskId: %{private}s, "
        "from: %{public}u, to: %{public}u", record.taskId.c_str(),
        static_cast<uint32_t>(from), static_cast<uint32_t>(nextState));
    return ERR_OK;
}
}  // namespace AppExecFwk
}  // namespace OHOS
