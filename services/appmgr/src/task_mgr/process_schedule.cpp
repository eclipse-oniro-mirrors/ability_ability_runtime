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

#include "task_mgr/process_schedule.h"

#include <algorithm>
#include <array>
#include <sstream>
#include <vector>

#include "concurrent_task_client.h"
#include "hilog_tag_wrapper.h"
#include "res_sched_util.h"
#include "task_mgr/common.h"
#include "mem_mgr_client.h"

namespace OHOS {
namespace AppExecFwk {

namespace {
constexpr uint8_t SUPPRESS_OTHER_TOOL = 0x02;
constexpr uint8_t SUPPRESS_UID_MISSING = 0x04;

void NotifyMemMgrLifecycle(const ScheduleAttributionInfo &info, bool start)
{
    if (AttributionTool::CLI != info.record.tool) {
        return;
    }
    Memory::LifecycleEvent lifecycle = start ?
        Memory::LifecycleEvent::CLI_TOOL_START : Memory::LifecycleEvent::CLI_TOOL_END;
    int32_t result = Memory::MemMgrClient::GetInstance().NotifyProcessLifecycle(info.record.pid, info.record.uid,
        info.creatorPid, info.creatorUid, lifecycle);
    if (result != 0) {
        TAG_LOGW(AAFwkTag::APPMGR,
            "notify memmgr process lifecycle failed, result: %{public}d start: %{public}d "
            "pid: %{public}d uid: %{public}d callerPid: %{public}d callerUid: %{public}d",
            result, start, info.record.pid, info.record.uid, info.creatorPid, info.creatorUid);
    }
}

void NotifyRSSLifecycle(const ScheduleAttributionInfo &info, int32_t type)
{
    if (AttributionTool::CLI != info.record.tool && AttributionTool::VIRTUAL_SCREEN_ABILITY != info.record.tool) {
        return;
    }
    AAFwk::ResSchedUtil::GetInstance().ReportTaskEventToRss(type, info.record.pid, info.record.uid,
        info.creatorPid, info.creatorUid, AttributionTool::CLI == info.record.tool);
}
}

ProcessSchedule &ProcessSchedule::GetInstance()
{
    static ProcessSchedule instance;
    return instance;
}

bool ProcessSchedule::IsControlTool(AttributionTool tool)
{
    return tool == AttributionTool::CLI || tool == AttributionTool::VIRTUAL_SCREEN_ABILITY;
}

bool ProcessSchedule::IsSelfAttribution(const ScheduleAttributionInfo &info)
{
    return info.record.pid > 0 && info.creatorPid == info.record.pid;
}

bool ProcessSchedule::IsSelected(const ScheduleAttributionInfo &info, bool hasVirtual, bool hasOther)
{
    if (IsSelfAttribution(info) || hasOther) {
        return false;
    }
    if (info.record.tool == AttributionTool::VIRTUAL_SCREEN_ABILITY) {
        return true;
    }
    return info.record.tool == AttributionTool::CLI && !hasVirtual;
}

int32_t ProcessSchedule::MergeLevel(const PidEntry &entry)
{
    int32_t level = 0;
    for (const auto &item : entry.attributions) {
        if (!IsSelfAttribution(item.second)) {
            level = std::max(level, item.second.taskLevel);
        }
    }
    return level;
}

void ProcessSchedule::OnAttributionAdded(const ScheduleAttributionInfo &info)
{
    if (info.record.pid <= 0 || info.attributionId <= 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    auto &entry = pidEntries_[info.record.pid];
    entry.attributions[info.attributionId] = info;
    taskToPids_[info.taskId].insert(info.record.pid);
    RecomputePidLocked(info.record.pid);
}

void ProcessSchedule::OnAttributionUpdated(const ScheduleAttributionInfo &info)
{
    if (info.record.pid <= 0 || info.attributionId <= 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    auto entryIt = pidEntries_.find(info.record.pid);
    if (entryIt == pidEntries_.end()) {
        return;
    }
    auto attributionIt = entryIt->second.attributions.find(info.attributionId);
    if (attributionIt == entryIt->second.attributions.end()) {
        return;
    }
    attributionIt->second = info;
    RecomputePidLocked(info.record.pid);
}

void ProcessSchedule::OnAttributionRemoved(const std::string &taskId, AttributionId attributionId)
{
    if (attributionId <= 0) {
        return;
    }
    OnTaskAttributionsRemoved(taskId, {attributionId});
}

void ProcessSchedule::RemoveAttributionsFromPidLocked(pid_t pid, PidEntry &entry, const std::string &taskId,
    const std::set<AttributionId> &removedIds, std::set<pid_t> &affectedPids)
{
    for (auto attributionIt = entry.attributions.begin(); attributionIt != entry.attributions.end();) {
        if (attributionIt->second.taskId != taskId || removedIds.count(attributionIt->first) == 0) {
            ++attributionIt;
            continue;
        }
        auto notifiedIt = entry.lastNotified.find(attributionIt->first);
        if (notifiedIt != entry.lastNotified.end() && notifiedIt->second.started) {
            NotifyControlLocked(notifiedIt->second.info, notifiedIt->second.effectiveLevel,
                notifiedIt->second.effectiveLevel, ScheduleControlScenario::ATTRIBUTION_REMOVED);
        }
        entry.lastNotified.erase(attributionIt->first);
        attributionIt = entry.attributions.erase(attributionIt);
        affectedPids.insert(pid);
    }
}

void ProcessSchedule::RemoveTaskFromIndexLocked(const std::string &taskId, const std::set<pid_t> &affectedPids)
{
    auto taskIt = taskToPids_.find(taskId);
    if (taskIt == taskToPids_.end()) {
        return;
    }
    for (pid_t pid : affectedPids) {
        auto entryIt = pidEntries_.find(pid);
        bool hasTaskAttribution = entryIt != pidEntries_.end() &&
            std::any_of(entryIt->second.attributions.begin(), entryIt->second.attributions.end(),
                [&taskId](const auto &item) {
                    return item.second.taskId == taskId;
                });
        if (!hasTaskAttribution) {
            taskIt->second.erase(pid);
        }
    }
    if (taskIt->second.empty()) {
        taskToPids_.erase(taskIt);
    }
}

void ProcessSchedule::OnTaskAttributionsRemoved(const std::string &taskId,
    const std::vector<AttributionId> &attributionIds)
{
    if (attributionIds.empty()) {
        return;
    }
    std::set<AttributionId> removedIds(attributionIds.begin(), attributionIds.end());
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    std::set<pid_t> affectedPids;
    for (auto &pidItem : pidEntries_) {
        RemoveAttributionsFromPidLocked(pidItem.first, pidItem.second, taskId, removedIds, affectedPids);
    }
    RemoveTaskFromIndexLocked(taskId, affectedPids);
    for (pid_t pid : affectedPids) {
        RecomputePidLocked(pid);
        CleanupPidIfEmptyLocked(pid);
    }
}

void ProcessSchedule::OnTaskLevelChanged(const std::string &taskId, int32_t newLevel)
{
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    auto taskIt = taskToPids_.find(taskId);
    if (taskIt == taskToPids_.end()) {
        return;
    }
    std::vector<pid_t> pids(taskIt->second.begin(), taskIt->second.end());
    for (pid_t pid : pids) {
        auto entryIt = pidEntries_.find(pid);
        if (entryIt == pidEntries_.end()) {
            continue;
        }
        for (auto &item : entryIt->second.attributions) {
            if (item.second.taskId == taskId) {
                item.second.taskLevel = newLevel;
            }
        }
        RecomputePidLocked(pid);
    }
}

void ProcessSchedule::OnProcessDied(pid_t pid)
{
    if (pid <= 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    auto entryIt = pidEntries_.find(pid);
    if (entryIt == pidEntries_.end()) {
        return;
    }
    for (const auto &item : entryIt->second.lastNotified) {
        if (item.second.started) {
            NotifyControlLocked(item.second.info, item.second.effectiveLevel, item.second.effectiveLevel,
                ScheduleControlScenario::PROCESS_DIED);
        }
    }
    // Detach the pid from its QoS session before the entry (and its qosPriority
    // bookkeeping) is destroyed; END notifications no longer touch QoS membership.
    if (entryIt->second.qosPriority > 0) {
        ConcurrentTask::ConcurrentTaskClient::GetInstance().RemoveProcessFromSession(pid);
    }
    for (auto taskIt = taskToPids_.begin(); taskIt != taskToPids_.end();) {
        taskIt->second.erase(pid);
        if (taskIt->second.empty()) {
            taskIt = taskToPids_.erase(taskIt);
        } else {
            ++taskIt;
        }
    }
    pidEntries_.erase(entryIt);
    TAG_LOGI(AAFwkTag::APPMGR, "sched process died cleaned, pid: %{public}d", pid);
}

void ProcessSchedule::ReconcileNotifiedControlsLocked(PidEntry &entry, int32_t merged, bool hasVirtual,
    bool hasOther)
{
    for (auto &notified : entry.lastNotified) {
        auto &state = notified.second;
        auto current = entry.attributions.find(notified.first);
        bool selected = current != entry.attributions.end() && IsSelected(current->second, hasVirtual, hasOther);
        bool uidMissing = selected && current->second.record.uid < 0;
        bool strategyChanged = current != entry.attributions.end() &&
            current->second.record.tool != state.info.record.tool;
        if (hasOther) {
            if (state.started) {
                NotifyControlLocked(state.info, state.effectiveLevel, state.effectiveLevel,
                    ScheduleControlScenario::OTHER_TOOL_MIXED);
            }
            state.started = false;
            state.suppressionReasons |= SUPPRESS_OTHER_TOOL;
            continue;
        }
        if (strategyChanged) {
            if (state.started) {
                NotifyControlLocked(state.info, state.effectiveLevel, state.effectiveLevel,
                    ScheduleControlScenario::STRATEGY_REVOKED);
            }
            state.started = false;
            state.suppressionReasons = 0;
            continue;
        }
        if (state.started && uidMissing) {
            state.suppressionReasons |= SUPPRESS_UID_MISSING;
            continue;
        }
        if (state.started && !selected) {
            NotifyControlLocked(state.info, state.effectiveLevel, state.effectiveLevel,
                ScheduleControlScenario::UNSELECTED);
            state.started = false;
            state.suppressionReasons = 0;
        }
    }
}

void ProcessSchedule::StartSelectedControlsLocked(PidEntry &entry, int32_t merged, bool hasVirtual,
    bool hasOther)
{
    for (const auto &item : entry.attributions) {
        const auto &info = item.second;
        if (!IsSelected(info, hasVirtual, hasOther)) {
            continue;
        }
        auto &state = entry.lastNotified[item.first];
        if (info.record.uid < 0) {
            state.suppressionReasons |= SUPPRESS_UID_MISSING;
            continue;
        }
        ScheduleControlScenario scenario = ScheduleControlScenario::NEW_ATTRIBUTION;
        if (state.info.attributionId != 0) {
            if (state.info.record.tool != info.record.tool) {
                scenario = ScheduleControlScenario::STRATEGY_CHANGED;
            } else if ((state.suppressionReasons & SUPPRESS_OTHER_TOOL) != 0) {
                scenario = ScheduleControlScenario::OTHER_TOOL_RECOVERED;
            } else if ((state.suppressionReasons & SUPPRESS_UID_MISSING) != 0) {
                scenario = ScheduleControlScenario::UID_RECOVERY;
            } else if (state.started && merged > state.effectiveLevel) {
                scenario = ScheduleControlScenario::LEVEL_UP;
            } else if (state.started && merged < state.effectiveLevel) {
                scenario = ScheduleControlScenario::LEVEL_DOWN;
            } else {
                scenario = ScheduleControlScenario::SELECTION_RECOVERED;
            }
        }
        state.suppressionReasons &= ~SUPPRESS_UID_MISSING;
        if (!state.started || state.effectiveLevel != merged || state.info.record.tool != info.record.tool) {
            NotifyControlLocked(info, merged, state.effectiveLevel, scenario, !state.started);
            state.started = true;
        }
        state.info = info;
        state.effectiveLevel = merged;
        state.suppressionReasons = 0;
    }
}

void ProcessSchedule::RecomputePidLocked(pid_t pid)
{
    auto entryIt = pidEntries_.find(pid);
    if (entryIt == pidEntries_.end()) {
        return;
    }
    auto &entry = entryIt->second;
    int32_t merged = MergeLevel(entry);
    bool hasVirtual = false;
    bool hasOther = false;
    for (const auto &item : entry.attributions) {
        if (IsSelfAttribution(item.second)) {
            continue;
        }
        if (item.second.record.tool == AttributionTool::VIRTUAL_SCREEN_ABILITY) {
            hasVirtual = true;
        }
        if (!IsControlTool(item.second.record.tool)) {
            hasOther = true;
        }
    }
    ReconcileNotifiedControlsLocked(entry, merged, hasVirtual, hasOther);
    StartSelectedControlsLocked(entry, merged, hasVirtual, hasOther);
    entry.level = merged;
    ReconcileQosSessionLocked(entry, pid, merged);
}

int32_t ProcessSchedule::ConvertEffectiveLevelToPriority(int32_t effectiveLevel)
{
    static const std::map<int32_t, int32_t> priorityMap = {
        {TASK_PRIORITY_LOW, 1},
        {TASK_PRIORITY_MEDIUM, 2},
        {TASK_PRIORITY_HIGH, 3},
    };
    auto it = priorityMap.find(effectiveLevel);
    return it == priorityMap.end() ? -1 : it->second;
}

void ProcessSchedule::EnsureQosSessionsLocked()
{
    if (qosSessionsCreated_) {
        return;
    }
    auto &client = ConcurrentTask::ConcurrentTaskClient::GetInstance();
    constexpr std::array<int32_t, QOS_SESSION_SIZE> priorities = {1, 2, 3};
    for (size_t i = 0; i < qosSessionIds_.size(); ++i) {
        qosSessionIds_[i] = client.CreateSessionByTask();
        if (qosSessionIds_[i] < 0) {
            TAG_LOGW(AAFwkTag::APPMGR, "create qos session failed, index: %{public}zu, sessionId: %{public}d",
                i, qosSessionIds_[i]);
            continue;
        }
        int32_t result = client.SetSessionTaskPriority(qosSessionIds_[i], priorities[i]);
        if (result != 0) {
            TAG_LOGW(AAFwkTag::APPMGR,
                "set qos session priority failed, sessionId: %{public}d, priority: %{public}d, result: %{public}d",
                qosSessionIds_[i], priorities[i], result);
        }
    }
    // Initialization failures are logged but deliberately not retried.
    qosSessionsCreated_ = true;
}

void ProcessSchedule::NotifyControlLocked(ScheduleAttributionInfo info, int32_t effectiveLevel,
    int32_t lastEffectiveLevel, ScheduleControlScenario scenario, bool notifyMemStart)
{
    info.scenario = scenario;
    if (scenario == ScheduleControlScenario::OTHER_TOOL_MIXED ||
        scenario == ScheduleControlScenario::UNSELECTED ||
        scenario == ScheduleControlScenario::ATTRIBUTION_REMOVED ||
        scenario == ScheduleControlScenario::PROCESS_DIED ||
        scenario == ScheduleControlScenario::STRATEGY_REVOKED) {
        TAG_LOGD(AAFwkTag::APPMGR,
            "sched control END, creatorPid: %{public}d, creatorUid: %{public}d, managedPid: %{public}d, "
            "uid: %{public}d, effectiveLevel: %{public}s, lastEffectiveLevel: %{public}d, "
            "strategyTool: %{public}s",
            info.creatorPid, info.creatorUid, info.record.pid, info.record.uid,
            TaskPriorityToString(effectiveLevel), lastEffectiveLevel, AttributionToolToString(info.record.tool));
        NotifyMemMgrLifecycle(info, false);
        NotifyRSSLifecycle(info, 0);
        // QoS session membership is per-pid and owned by ReconcileQosSessionLocked:
        // an END for one attribution must not detach the pid while other selected
        // attributions remain, and a later recovery must be able to re-attach it.
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR,
        "sched control START, creatorPid: %{public}d, creatorUid: %{public}d, managedPid: %{public}d, "
        "uid: %{public}d, effectiveLevel: %{public}s, lastEffectiveLevel: %{public}d, strategyTool: %{public}s",
        info.creatorPid, info.creatorUid, info.record.pid, info.record.uid,
        TaskPriorityToString(effectiveLevel), lastEffectiveLevel, AttributionToolToString(info.record.tool));
    int32_t priority = ConvertEffectiveLevelToPriority(effectiveLevel);
    if (priority < 0) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid external priority, effectiveLevel: %{public}d", effectiveLevel);
        return;
    }
    if (notifyMemStart) {
        NotifyMemMgrLifecycle(info, true);
    }
    NotifyRSSLifecycle(info, priority);
    // QoS session membership is reconciled per pid in ReconcileQosSessionLocked.
}

void ProcessSchedule::ReconcileQosSessionLocked(PidEntry &entry, pid_t pid, int32_t merged)
{
    bool anyStarted = false;
    for (const auto &item : entry.lastNotified) {
        if (item.second.started) {
            anyStarted = true;
            break;
        }
    }
    int32_t targetPriority = 0;
    if (anyStarted) {
        targetPriority = ConvertEffectiveLevelToPriority(merged);
        if (targetPriority < 0) {
            TAG_LOGW(AAFwkTag::APPMGR, "invalid merged level for qos, pid: %{public}d, level: %{public}d",
                pid, merged);
            targetPriority = 0;
        }
    }
    if (targetPriority == entry.qosPriority) {
        return;
    }
    auto &qosClient = ConcurrentTask::ConcurrentTaskClient::GetInstance();
    // Detach before every (re-)attach and on final stop: covers session switch and
    // defensively cleans any stale membership left by a qos_manager restart.
    if (entry.qosPriority > 0 || targetPriority > 0) {
        qosClient.RemoveProcessFromSession(pid);
    }
    if (targetPriority > 0) {
        EnsureQosSessionsLocked();
        int32_t sessionId = qosSessionIds_[static_cast<size_t>(targetPriority - 1)];
        int32_t addResult = qosClient.AddProcessToSession(sessionId, pid);
        if (addResult != 0) {
            TAG_LOGW(AAFwkTag::APPMGR,
                "add process to qos session failed, sessionId: %{public}d, pid: %{public}d, result: %{public}d",
                sessionId, pid, addResult);
        }
    }
    entry.qosPriority = targetPriority;
}

void ProcessSchedule::CleanupPidIfEmptyLocked(pid_t pid)
{
    auto entryIt = pidEntries_.find(pid);
    if (entryIt == pidEntries_.end()) {
        return;
    }
    bool anyStarted = false;
    for (const auto &item : entryIt->second.lastNotified) {
        anyStarted = anyStarted || item.second.started;
    }
    if (entryIt->second.attributions.empty() && !anyStarted) {
        // Defensive: ReconcileQosSessionLocked normally already detached the pid when
        // the last started attribution stopped; never leak a session membership.
        if (entryIt->second.qosPriority > 0) {
            ConcurrentTask::ConcurrentTaskClient::GetInstance().RemoveProcessFromSession(pid);
        }
        pidEntries_.erase(entryIt);
    }
}

std::string ProcessSchedule::DumpSchedule() const
{
    std::lock_guard<std::mutex> lock(scheduleMutex_);
    std::ostringstream oss;
    size_t pidCount = pidEntries_.size();
    oss << "ProcessSchedule index: tasks=" << taskToPids_.size() << " pids=" << pidCount << "\n";
    for (const auto &item : taskToPids_) {
        oss << "      task #" << item.first << " -> pids [";
        bool first = true;
        for (pid_t pid : item.second) {
            if (!first) {
                oss << " ";
            }
            oss << pid;
            first = false;
        }
        oss << "]\n";
    }
    for (const auto &item : pidEntries_) {
        oss << "      pid " << item.first << " -> tasks [";
        std::set<std::string> taskIds;
        for (const auto &attribution : item.second.attributions) {
            taskIds.insert(attribution.second.taskId);
        }
        bool first = true;
        for (const auto &taskId : taskIds) {
            if (!first) {
                oss << " ";
            }
            oss << taskId;
            first = false;
        }
        oss << "] effectiveLevel [" << TaskPriorityToString(item.second.level) << "]\n";
    }
    return oss.str();
}

}  // namespace AppExecFwk
}  // namespace OHOS
