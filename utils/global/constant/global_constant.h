/*
 * Copyright (c) 2024-2025 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_GLOBAL_CONSTANT_H
#define OHOS_ABILITY_RUNTIME_GLOBAL_CONSTANT_H

namespace OHOS::AbilityRuntime {
namespace GlobalConstant {
constexpr int32_t MAX_APP_CLONE_INDEX = 1000;
constexpr int32_t MIN_SANDBOX_CLONE_INDEX = 2000;
constexpr int32_t MAX_SANDBOX_CLONE_INDEX = 3000;

constexpr int32_t PC_TABLET_INDEX = 10000;
constexpr int32_t MIN_PC_TABLET_CLONE_INDEX = 10001;
constexpr int32_t MAX_PC_TABLET_CLONE_INDEX = 11000;
constexpr int32_t MIN_PC_TABLET_DLP_INDEX = 11001;
constexpr int32_t MAX_PC_TABLET_DLP_INDEX = 11999;
constexpr int32_t MIN_PC_TABLET_AI_AGENT_INDEX = 12000;
constexpr int32_t MAX_PC_TABLET_AI_AGENT_INDEX = 13000;

// Helper functions to determine index type
constexpr bool IsAppCloneIndex(int32_t index)
{
    return (index > 0 && index <= MAX_APP_CLONE_INDEX) ||
           (index > PC_TABLET_INDEX && index <= MAX_PC_TABLET_CLONE_INDEX);
}

// Check if index is a valid app instance index: default (0), clone ranges, or PC tablet (10000).
constexpr bool IsValidAppIndex(int32_t index)
{
    return index == 0 || index == PC_TABLET_INDEX || IsAppCloneIndex(index);
}

// Check if index is in PC tablet range [PC_TABLET_INDEX, MAX_PC_TABLET_CLONE_INDEX).
constexpr bool IsPcTabletIndex(int32_t index)
{
    return index >= PC_TABLET_INDEX && index <= MAX_PC_TABLET_CLONE_INDEX;
}

constexpr bool IsSandboxCloneIndex(int32_t index)
{
    return (index >= MIN_SANDBOX_CLONE_INDEX && index <= MAX_SANDBOX_CLONE_INDEX) ||
           (index >= MIN_PC_TABLET_AI_AGENT_INDEX && index <= MAX_PC_TABLET_AI_AGENT_INDEX);
}

constexpr bool IsDlpIndex(int32_t index)
{
    // DLP indices are those that are neither AppClone nor SandboxClone
    // AppClone: [0~1000], SandboxClone: [2000~3000], DLP: other non-negative ranges.
    return index > 0 && index != PC_TABLET_INDEX && !IsAppCloneIndex(index) && !IsSandboxCloneIndex(index);
}

constexpr int32_t TIMEOUT_UNIT_TIME = 1000;
constexpr int32_t TIMEOUT_UNIT_TIME_MICRO = 1000 * 1000;

constexpr int32_t PREPARE_TERMINATE_TIMEOUT_TIME = 10000;
constexpr int32_t DEFAULT_FFRT_TASK_TIMEOUT = 60 * 1000 * 1000; // 60s = 60 000 000us
constexpr int32_t FFRT_TASK_TIMEOUT = 5 * 1000 * 1000;  // 5s
constexpr const char* LOW_MEMORY_KILL = "LowMemoryKill";
constexpr const char* PAGE_CONFIG = "ohos.abilityRuntime.pageConfig";
constexpr const char* GAME_PRELAUNCH = "ohos.params.gamePrelaunch";
constexpr int32_t GAME_SA_UID = 7800;
constexpr int32_t FOUNDATION_UID = 5523;

#ifdef SUPPORT_ASAN
constexpr int32_t COLDSTART_TIMEOUT_MULTIPLE = 15000;
constexpr int32_t LOAD_TIMEOUT_MULTIPLE = 15000;
constexpr int32_t FOREGROUND_TIMEOUT_MULTIPLE = 7500;
constexpr int32_t FOREGROUND_TIMEOUT_MULTIPLE_BETA = 7500;
constexpr int32_t BACKGROUND_TIMEOUT_MULTIPLE = 4500;
constexpr int32_t INSIGHT_INTENT_TIMEOUT_MULTIPLE = 15000;
constexpr int32_t ACTIVE_TIMEOUT_MULTIPLE = 7500;
constexpr int32_t TERMINATE_TIMEOUT_MULTIPLE = 15000;
constexpr int32_t INACTIVE_TIMEOUT_MULTIPLE = 800;
constexpr int32_t INACTIVE_TIMEOUT_MULTIPLE_NEW = 800;
constexpr int32_t DUMP_TIMEOUT_MULTIPLE = 1500;
constexpr int32_t SHAREDATA_TIMEOUT_MULTIPLE = 7500;
constexpr int32_t SKILL_EXECUTE_TIMEOUT_MULTIPLE = 15000;
constexpr int32_t CONCURRENT_START_TIMEOUT = 10;
#else
constexpr int32_t COLDSTART_TIMEOUT_MULTIPLE = 10;
constexpr int32_t LOAD_TIMEOUT_MULTIPLE = 10;
constexpr int32_t FOREGROUND_TIMEOUT_MULTIPLE = 5;
constexpr int32_t FOREGROUND_TIMEOUT_MULTIPLE_BETA = 10;
constexpr int32_t BACKGROUND_TIMEOUT_MULTIPLE = 3;
constexpr int32_t INSIGHT_INTENT_TIMEOUT_MULTIPLE = 10;
constexpr int32_t ACTIVE_TIMEOUT_MULTIPLE = 5;
constexpr int32_t TERMINATE_TIMEOUT_MULTIPLE = 10;
constexpr int32_t INACTIVE_TIMEOUT_MULTIPLE = 1;
constexpr int32_t INACTIVE_TIMEOUT_MULTIPLE_NEW = 21;
constexpr int32_t DUMP_TIMEOUT_MULTIPLE = 1000;
constexpr int32_t SHAREDATA_TIMEOUT_MULTIPLE = 5;
constexpr int32_t SKILL_EXECUTE_TIMEOUT_MULTIPLE = 10;
constexpr int32_t CONCURRENT_START_TIMEOUT = 1;
constexpr int32_t TYPE_RESERVE = 1;
constexpr int32_t TYPE_OTHERS = 2;
#endif

constexpr int32_t MIGRATE_CLIENT_TIMEOUT_MULTIPLE = 3;

// Sandbox clone related parameter
constexpr const char* SANDBOX_CLONE_INDEX = "ohos.ability.cli.sandBoxCloneIndex";
constexpr const char* CREATOR_BUNDLE_NAME = "ohos.ability.cli.creatorBundleName";

constexpr int32_t GetLoadTimeOutBase()
{
    return TIMEOUT_UNIT_TIME * LOAD_TIMEOUT_MULTIPLE;
}

constexpr int32_t GetLoadAndInactiveTimeout()
{
    return TIMEOUT_UNIT_TIME * (LOAD_TIMEOUT_MULTIPLE + INACTIVE_TIMEOUT_MULTIPLE);
}

}  // namespace GlobalConstant
}  // namespace OHOS::AbilityRuntime
#endif  // OHOS_ABILITY_RUNTIME_GLOBAL_CONSTANT_H