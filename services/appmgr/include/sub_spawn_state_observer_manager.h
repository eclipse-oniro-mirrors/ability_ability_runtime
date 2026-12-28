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

#ifndef OHOS_ABILITY_RUNTIME_SUB_SPAWN_STATE_OBSERVER_MANAGER_H
#define OHOS_ABILITY_RUNTIME_SUB_SPAWN_STATE_OBSERVER_MANAGER_H

#include <vector>

#include "isub_spawn_state_observer.h"
#include "nocopyable.h"
#include "singleton.h"
#include "task_handler_wrap.h"

namespace OHOS {
namespace AppExecFwk {
// Maximum number of subspawn state observers the manager accepts.
constexpr size_t MAX_SUB_SPAWN_OBSERVERS = 32;

class SubSpawnStateObserverManager : public std::enable_shared_from_this<SubSpawnStateObserverManager> {
    DECLARE_DELAYED_SINGLETON(SubSpawnStateObserverManager);
public:
    int32_t RegisterSubSpawnStateObserver(const sptr<ISubSpawnStateObserver> &observer);
    int32_t UnregisterSubSpawnStateObserver(const sptr<ISubSpawnStateObserver> &observer);
    void OnSubSpawnProcessCreated(pid_t pid, const std::string &bundleName, int32_t uid);
    void OnSubSpawnProcessDied(pid_t pid, const std::string &bundleName, int32_t uid);
private:
    void OnObserverDied(const wptr<IRemoteObject> &remote);
    void HandleObserverDied(const sptr<IRemoteObject> &observerObj);
    bool IsObserverRegistered(const sptr<IRemoteObject> &observerObj) const;
    bool RemoveObserverFromList(const sptr<IRemoteObject> &observerObj);
    void SubmitDispatchTask(const SubSpawnStateData &data, bool isCreated);
    void DispatchSubSpawnState(const SubSpawnStateData &data, bool isCreated);

    std::mutex mutex_;
    sptr<IRemoteObject::DeathRecipient> deathRecipient_;
    std::vector<sptr<ISubSpawnStateObserver>> observerList_;
    std::shared_ptr<AAFwk::TaskHandlerWrap> handler_;
};

class SubSpawnStateObserverRecipient : public IRemoteObject::DeathRecipient {
public:
    using RemoteDiedHandler = std::function<void(const wptr<IRemoteObject> &)>;
    explicit SubSpawnStateObserverRecipient(RemoteDiedHandler handler);
    virtual ~SubSpawnStateObserverRecipient();
    virtual void OnRemoteDied(const wptr<IRemoteObject> &remote);
private:
    RemoteDiedHandler handler_;
};
}  // namespace AppExecFwk
}  // namespace OHOS

#endif  // OHOS_ABILITY_RUNTIME_SUB_SPAWN_STATE_OBSERVER_MANAGER_H
