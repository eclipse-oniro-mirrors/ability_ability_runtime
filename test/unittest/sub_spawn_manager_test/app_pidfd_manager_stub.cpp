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

#include "app_pidfd_manager.h"

namespace OHOS {
namespace AppExecFwk {

// Link-level stubs for the pidfd collaborator referenced by SubSpawnManager.
// The real implementation drags in the appmgr service inner and ffrt epoll,
// none of which belong in this hermetic unit test. The stubs are inert: the
// stubbed appspawn C API fails every create attempt before watcher
// registration or kill would matter at runtime.
AppPidFdManager::AppPidFdManager()
{
}

AppPidFdManager::~AppPidFdManager()
{
}

AppPidFdManager &AppPidFdManager::GetInstance()
{
    static AppPidFdManager instance;
    return instance;
}

bool AppPidFdManager::AddWatcher(pid_t pid, PidFdType type)
{
    return true;
}

int32_t AppPidFdManager::GetWatchedPidFdUnsafe(pid_t pid)
{
    return -1;
}

bool AppPidFdManager::KillWatchedProcess(pid_t pid, int32_t pidfd)
{
    return true;
}

} // namespace AppExecFwk
} // namespace OHOS
