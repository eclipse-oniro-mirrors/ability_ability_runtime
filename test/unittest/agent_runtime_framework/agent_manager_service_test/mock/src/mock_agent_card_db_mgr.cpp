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

#include "agent_card_db_mgr.h"

namespace OHOS {
namespace AgentRuntime {
// Minimal stub for targets that compile agent_manager_service.cpp without the real
// agent_card_db_mgr.cpp: OnStop() calls GetInstance().FlushBackupKvStoreForShutdown(),
// so only the singleton accessors and the shutdown flush need linkable definitions.
AgentCardDbMgr &AgentCardDbMgr::GetInstance()
{
    static AgentCardDbMgr instance;
    return instance;
}

AgentCardDbMgr::AgentCardDbMgr()
{}

AgentCardDbMgr::~AgentCardDbMgr()
{}

void AgentCardDbMgr::FlushBackupKvStoreForShutdown()
{}
}  // namespace AgentRuntime
}  // namespace OHOS
