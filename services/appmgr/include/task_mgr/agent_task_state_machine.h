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

#ifndef OHOS_APP_EXECFWK_TASK_MGR_AGENT_TASK_STATE_MACHINE_H
#define OHOS_APP_EXECFWK_TASK_MGR_AGENT_TASK_STATE_MACHINE_H

#include <cstdint>

#include "ability_manager_errors.h"
#include "appmgr/agent_task_state_data.h"
#include "errors.h"
#include "task_mgr/task_record.h"

namespace OHOS {
namespace AppExecFwk {
// AgentTaskState lives in agent_task_state_data.h (inner api) so the IPC signatures
// can carry it without reaching into service-layer headers.

// Handle the state machine needs to reach the effects it cannot perform itself.
// A TaskRecord carries one task's own data (creatorUid, deadlineMillis, the
// timeoutCtx slot); it cannot erase itself from the tasks_ map, cannot adjust the
// per-uid taskCountByUid_ counter, and cannot arm a timer — those live in
// TaskManagerService. The service implements this interface and hands itself to
// every handler. It is NOT state identity (that is record.state): it is the
// environment the transition acts on. Its methods run under the service-held
// tasksMutex_ and must not re-lock.
class AgentTaskTransitionContext {
public:
    virtual ~AgentTaskTransitionContext() = default;
    // +1 on a successful insert, -1 on every terminal removal; keyed by creator uid.
    // Activation does not change it: a record stays counted while live.
    virtual void ChangeTaskCountLocked(int32_t uid, int32_t delta) = 0;
    // Arms the timeout timer and stores the context on the record; returns false
    // when the timer could not start (the record stays SUBMITTED).
    virtual bool ArmTimeoutTimerLocked(TaskRecord &record) = 0;
};

// State pattern of the agent task lifecycle. A record only ever persists in
// SUBMITTED or WORKING — terminal records are erased the moment they finish,
// so a terminal state exists only as the label a handler writes for the log
// and the erase decision. Adding a live state means adding one class here.
// Lock contract: TaskManagerService invokes every handler with tasksMutex_
// held; implementations must not lock, send IPC or touch service containers —
// anything outside the record goes through the AgentTaskTransitionContext.
class AgentTaskStateBase {
public:
    virtual ~AgentTaskStateBase() = default;
    // Handles one event on the record: mutates record.state when a live state
    // results, and always writes the resulting state label into nextState —
    // terminal labels (REJECTED/COMPLETED/FAILED) tell the caller to erase.
    virtual int32_t HandleActivate(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState);
    virtual int32_t HandleFinish(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState);
    virtual int32_t HandleTimeout(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState);
    virtual int32_t HandleCreatorDied(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState);
    virtual AgentTaskState GetState() const = 0;

protected:
    AgentTaskStateBase() = default;
};

// A handler is one lifecycle hop on a record. The transition funnel takes a member
// pointer so the caller names the hop directly (polymorphic dispatch) — no event
// enum to encode/decode in between.
using AgentTaskHandler = int32_t (AgentTaskStateBase::*)(TaskRecord &,
    AgentTaskTransitionContext &, AgentTaskState &);

// SUBMITTED: created by createAgentTask, not yet activated by startAgentTask.
class AgentTaskSubmittedState final : public AgentTaskStateBase {
public:
    static AgentTaskSubmittedState &GetInstance()
    {
        static AgentTaskSubmittedState instance;
        return instance;
    }
    AgentTaskState GetState() const override
    {
        return AgentTaskState::SUBMITTED;
    }
    int32_t HandleActivate(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;
    int32_t HandleFinish(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;
    int32_t HandleCreatorDied(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;

private:
    AgentTaskSubmittedState() = default;
};

// WORKING: activated, scheduled with a priority and a timeout window.
class AgentTaskWorkingState final : public AgentTaskStateBase {
public:
    static AgentTaskWorkingState &GetInstance()
    {
        static AgentTaskWorkingState instance;
        return instance;
    }
    AgentTaskState GetState() const override
    {
        return AgentTaskState::WORKING;
    }
    int32_t HandleFinish(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;
    int32_t HandleTimeout(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;
    int32_t HandleCreatorDied(TaskRecord &record, AgentTaskTransitionContext &ctx,
        AgentTaskState &nextState) override;

private:
    AgentTaskWorkingState() = default;
};

// A SUBMITTED agent record is not scheduled yet: it neither counts towards the
// active ceiling nor feeds the schedule index. A systemapi record (no state
// object) is active by definition.
inline bool IsActiveTask(const TaskRecord &record)
{
    return !record.fromAgentApi ||
        (record.state != nullptr && record.state->GetState() == AgentTaskState::WORKING);
}

// Illegal (state, event) combinations fall through to these base refusals; the
// unified transition log in TaskManagerService::ApplyAgentTransitionLocked
// reports the rejected move.
inline int32_t AgentTaskStateBase::HandleActivate(TaskRecord & /* record */,
    AgentTaskTransitionContext & /* ctx */, AgentTaskState & /* nextState */)
{
    return AAFwk::ERR_TASK_STATE_INVALID;
}

inline int32_t AgentTaskStateBase::HandleFinish(TaskRecord & /* record */,
    AgentTaskTransitionContext & /* ctx */, AgentTaskState & /* nextState */)
{
    return AAFwk::ERR_TASK_STATE_INVALID;
}

inline int32_t AgentTaskStateBase::HandleTimeout(TaskRecord & /* record */,
    AgentTaskTransitionContext & /* ctx */, AgentTaskState & /* nextState */)
{
    return AAFwk::ERR_TASK_STATE_INVALID;
}

inline int32_t AgentTaskStateBase::HandleCreatorDied(TaskRecord & /* record */,
    AgentTaskTransitionContext & /* ctx */, AgentTaskState & /* nextState */)
{
    return AAFwk::ERR_TASK_STATE_INVALID;
}

inline int32_t AgentTaskSubmittedState::HandleActivate(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    record.state = &AgentTaskWorkingState::GetInstance();
    nextState = AgentTaskState::WORKING;
    // A live record stays counted through activation: only a terminal transition
    // releases the per-uid slot (ctx.ChangeTaskCountLocked in the terminal handlers).
    // Arm the timeout window the moment the ticket becomes active. Arming under
    // tasksMutex_ matches StartTaskInner; a failure rolls the flip back so the
    // ticket stays SUBMITTED and activatable (no timer exists yet, nothing leaks).
    if (!ctx.ArmTimeoutTimerLocked(record)) {
        record.state = &AgentTaskSubmittedState::GetInstance();
        nextState = AgentTaskState::SUBMITTED;
        return AAFwk::INNER_ERR;
    }
    return ERR_OK;
}

// A finish before activation never started anything: the ticket is rejected
// rather than completed.
inline int32_t AgentTaskSubmittedState::HandleFinish(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    nextState = AgentTaskState::REJECTED;
    ctx.ChangeTaskCountLocked(record.creatorUid, -1);
    return ERR_OK;
}

inline int32_t AgentTaskSubmittedState::HandleCreatorDied(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    nextState = AgentTaskState::FAILED;
    ctx.ChangeTaskCountLocked(record.creatorUid, -1);
    return ERR_OK;
}

inline int32_t AgentTaskWorkingState::HandleFinish(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    nextState = AgentTaskState::COMPLETED;
    ctx.ChangeTaskCountLocked(record.creatorUid, -1);
    return ERR_OK;
}

inline int32_t AgentTaskWorkingState::HandleTimeout(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    nextState = AgentTaskState::FAILED;
    ctx.ChangeTaskCountLocked(record.creatorUid, -1);
    return ERR_OK;
}

inline int32_t AgentTaskWorkingState::HandleCreatorDied(TaskRecord &record,
    AgentTaskTransitionContext &ctx, AgentTaskState &nextState)
{
    nextState = AgentTaskState::FAILED;
    ctx.ChangeTaskCountLocked(record.creatorUid, -1);
    return ERR_OK;
}

// Wiring: every lifecycle mutation routes through the single funnel
// TaskManagerService::ApplyAgentTransitionLocked (which dispatches to the
// record's state object and owns the unified transition log) —
// StartAgentTask (ACTIVATE) flips the record in place and stamps the priority
// and the timeout window; FinishAgentTask guards the pre-activation finish
// (FINISH); FinishTaskInner is the single active-side terminal exit for
// caller finish / timeout / creator death, with the reason mapped by
// FinishReasonToHandler in task_manager_service.cpp;
// RemoveSubmittedTasksByCreatorInner (CREATOR_DIED) on the submitted side.
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // OHOS_APP_EXECFWK_TASK_MGR_AGENT_TASK_STATE_MACHINE_H
