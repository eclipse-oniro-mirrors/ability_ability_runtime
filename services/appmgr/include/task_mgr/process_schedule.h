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

#ifndef OHOS_APP_EXECFWK_TASK_MGR_PROCESS_SCHEDULE_H
#define OHOS_APP_EXECFWK_TASK_MGR_PROCESS_SCHEDULE_H

#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "task_mgr/attribution_record.h"

namespace OHOS {
namespace AppExecFwk {

enum class ScheduleControlScenario : uint8_t {
    NEW_ATTRIBUTION = 0,
    LEVEL_UP,
    LEVEL_DOWN,
    STRATEGY_CHANGED,
    OTHER_TOOL_MIXED,
    OTHER_TOOL_RECOVERED,
    UID_RECOVERY,
    SELECTION_RECOVERED,
    UNSELECTED,
    ATTRIBUTION_REMOVED,
    PROCESS_DIED,
    STRATEGY_REVOKED,
};

struct ScheduleAttributionInfo {
    std::string taskId;
    pid_t creatorPid = -1;
    int32_t creatorUid = -1;
    int32_t taskLevel = 0;
    AttributionId attributionId = 0;
    AttributionRecord record;
    ScheduleControlScenario scenario = ScheduleControlScenario::NEW_ATTRIBUTION;
};

struct NotificationState {
    bool started = false;
    ScheduleAttributionInfo info;
    int32_t effectiveLevel = 0;
    uint8_t suppressionReasons = 0;
};

const int32_t QOS_SESSION_SIZE = 3;

/**
 * @brief Owns per-attribution scheduling facts and notification state. All state is
 *        protected by scheduleMutex_. Selection is per attribution: VIRTUAL wins over
 *        CLI, any other tool vetoes control immediately, and removal of that other tool
 *        starts the currently selected records immediately. Apply/revoke emit identity
 *        snapshots through the MemMgr/RSS helpers; downstream policy is owned by those clients.
 */
class ProcessSchedule {
public:
    static ProcessSchedule &GetInstance();

    void OnAttributionAdded(const ScheduleAttributionInfo &info);
    void OnAttributionUpdated(const ScheduleAttributionInfo &info);
    void OnAttributionRemoved(const std::string &taskId, AttributionId attributionId);
    void OnTaskAttributionsRemoved(const std::string &taskId,
        const std::vector<AttributionId> &attributionIds);
    void OnTaskLevelChanged(const std::string &taskId, int32_t newLevel);
    void OnProcessDied(pid_t pid);
    std::string DumpSchedule() const;

private:
    ProcessSchedule() = default;
    ~ProcessSchedule() = default;
    ProcessSchedule(const ProcessSchedule &) = delete;
    ProcessSchedule &operator=(const ProcessSchedule &) = delete;

    struct PidEntry {
        int32_t level = 0;
        std::map<AttributionId, ScheduleAttributionInfo> attributions;
        std::map<AttributionId, NotificationState> lastNotified;
        // Per-pid QoS session membership (0 = detached, 1/2/3 = session priority).
        // QoS membership is a per-pid property, unlike the per-attribution notify state:
        // it is re-derived after every recompute so that a partial removal or a
        // stop->recover cycle can never silently drop the pid's boost.
        int32_t qosPriority = 0;
    };

    static int32_t MergeLevel(const PidEntry &entry);

    // The following helpers assume scheduleMutex_ is held.
    void RecomputePidLocked(pid_t pid);
    void ReconcileNotifiedControlsLocked(PidEntry &entry, int32_t merged, bool hasVirtual, bool hasOther);
    void StartSelectedControlsLocked(PidEntry &entry, int32_t merged, bool hasVirtual, bool hasOther);
    void ReconcileQosSessionLocked(PidEntry &entry, pid_t pid, int32_t merged);
    void RemoveAttributionsFromPidLocked(pid_t pid, PidEntry &entry, const std::string &taskId,
        const std::set<AttributionId> &removedIds, std::set<pid_t> &affectedPids);
    void RemoveTaskFromIndexLocked(const std::string &taskId, const std::set<pid_t> &affectedPids);
    static bool IsControlTool(AttributionTool tool);
    static bool IsSelfAttribution(const ScheduleAttributionInfo &info);
    static bool IsSelected(const ScheduleAttributionInfo &info, bool hasVirtual, bool hasOther);
    static int32_t ConvertEffectiveLevelToPriority(int32_t effectiveLevel);
    void NotifyControlLocked(ScheduleAttributionInfo info, int32_t effectiveLevel, int32_t lastEffectiveLevel,
        ScheduleControlScenario scenario, bool notifyMemStart = false);
    void EnsureQosSessionsLocked();
    void CleanupPidIfEmptyLocked(pid_t pid);

    mutable std::mutex scheduleMutex_;
    std::map<std::string, std::set<pid_t>> taskToPids_;
    std::map<pid_t, PidEntry> pidEntries_;
    std::array<int32_t, QOS_SESSION_SIZE> qosSessionIds_ = {-1, -1, -1};
    bool qosSessionsCreated_ = false;
};

}  // namespace AppExecFwk
}  // namespace OHOS

#endif  // OHOS_APP_EXECFWK_TASK_MGR_PROCESS_SCHEDULE_H
