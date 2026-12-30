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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_MANAGER_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_MANAGER_H

#include <map>
#include <memory>
#include <mutex>

#include "launch_service_connection_observer.h"

namespace OHOS {
namespace AppExecFwk {
class LaunchServiceConnectionObserverManager final {
public:
    static LaunchServiceConnectionObserverManager &GetInstance();

    // Thread safe: all public methods lock internally; IPC dispatch happens outside the lock.
    int32_t RegisterObserver(sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer, int32_t callerUid);
    int32_t UnregisterObserver(sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer);
    void NotifyConnectionConnected(const AbilityRuntime::LaunchServiceConnectionData &data);
    void NotifyConnectionDisconnected(const AbilityRuntime::LaunchServiceConnectionData &data);

private:
    static constexpr int32_t INVALID_CALLER_UID = -1;

    class ObserverDeathRecipient final : public IRemoteObject::DeathRecipient {
    public:
        explicit ObserverDeathRecipient(int32_t observerId) : observerId_(observerId)
        {
        }
        void OnRemoteDied(const wptr<IRemoteObject> &remote) override;

    private:
        int32_t observerId_;
    };

    struct ObserverRecord {
        sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer;
        sptr<IRemoteObject::DeathRecipient> deathRecipient;
        int32_t callerUid = INVALID_CALLER_UID;
    };

    LaunchServiceConnectionObserverManager() = default;
    int32_t AllocateObserverIdLocked();
    uint32_t CountObserversLocked(int32_t callerUid) const;
    void RemoveObserver(int32_t observerId);
    void NotifyObservers(const AbilityRuntime::LaunchServiceConnectionData &data, bool connected);

    std::mutex mutex_;
    std::map<int32_t, std::shared_ptr<ObserverRecord>> observers_;
    int32_t nextObserverId_ = 1;
};
} // namespace AppExecFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_MANAGER_H
