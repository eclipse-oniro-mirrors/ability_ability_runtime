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

#include "launch_service_connection_observer_manager.h"

#include <limits>
#include <new>
#include <vector>

#include "hilog_tag_wrapper.h"
#include "ipc_types.h"
#include "ability_manager_errors.h"

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr uint32_t MAX_OBSERVERS_PER_APP = 10;
} // namespace

LaunchServiceConnectionObserverManager &LaunchServiceConnectionObserverManager::GetInstance()
{
    static LaunchServiceConnectionObserverManager instance;
    return instance;
}

int32_t LaunchServiceConnectionObserverManager::AllocateObserverIdLocked()
{
    for (size_t count = 0; count <= observers_.size(); ++count) {
        if (nextObserverId_ <= 0) {
            nextObserverId_ = 1;
        }
        const int32_t candidate = nextObserverId_;
        nextObserverId_ = nextObserverId_ == std::numeric_limits<int32_t>::max() ? 1 : nextObserverId_ + 1;
        if (observers_.find(candidate) == observers_.end()) {
            return candidate;
        }
    }
    return -1;
}

uint32_t LaunchServiceConnectionObserverManager::CountObserversLocked(int32_t callerUid) const
{
    uint32_t count = 0;
    for (const auto &[id, record] : observers_) {
        if (record->callerUid == callerUid) {
            ++count;
        }
    }
    return count;
}

int32_t LaunchServiceConnectionObserverManager::RegisterObserver(
    sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer, int32_t callerUid)
{
    if (observer == nullptr || observer->AsObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer is null, callerUid:%{public}d", callerUid);
        return ERR_INVALID_VALUE;
    }
    auto remote = observer->AsObject();
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &item : observers_) {
        if (item.second->observer->AsObject() == remote) {
            if (item.second->callerUid != callerUid) {
                TAG_LOGE(AAFwkTag::APPMGR, "connection observer already registered with different callerUid");
                return ERR_INVALID_VALUE;
            }
            return ERR_OK;
        }
    }
    if (CountObserversLocked(callerUid) >= MAX_OBSERVERS_PER_APP) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer limit reached, callerUid:%{public}d", callerUid);
        return AAFwk::ERR_LAUNCH_SERVICE_OBSERVER_LIMIT;
    }
    const int32_t id = AllocateObserverIdLocked();
    if (id <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "allocate connection observer id failed, callerUid:%{public}d", callerUid);
        return ERR_NO_MEMORY;
    }
    sptr<IRemoteObject::DeathRecipient> recipient = new (std::nothrow) ObserverDeathRecipient(id);
    if (recipient == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "new connection observer death recipient failed, callerUid:%{public}d", callerUid);
        return ERR_NO_MEMORY;
    }
    auto record = std::make_shared<ObserverRecord>();
    record->observer = observer;
    record->deathRecipient = recipient;
    record->callerUid = callerUid;
    observers_.emplace(id, record);
    if (remote->IsProxyObject() && !remote->AddDeathRecipient(recipient)) {
        observers_.erase(id);
        TAG_LOGE(AAFwkTag::APPMGR, "add connection observer death recipient failed, callerUid:%{public}d", callerUid);
        return ERR_INVALID_STATE;
    }
    return ERR_OK;
}

int32_t LaunchServiceConnectionObserverManager::UnregisterObserver(
    sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer)
{
    if (observer == nullptr || observer->AsObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "unregister connection observer is null");
        return ERR_INVALID_VALUE;
    }
    std::shared_ptr<ObserverRecord> record;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto iter = observers_.begin(); iter != observers_.end(); ++iter) {
            if (iter->second->observer->AsObject() == observer->AsObject()) {
                record = iter->second;
                observers_.erase(iter);
                break;
            }
        }
    }
    if (record == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer not registered");
        return ERR_INVALID_VALUE;
    }
    auto remote = record->observer->AsObject();
    if (remote != nullptr && remote->IsProxyObject()) {
        remote->RemoveDeathRecipient(record->deathRecipient);
    }
    return ERR_OK;
}

void LaunchServiceConnectionObserverManager::RemoveObserver(int32_t observerId)
{
    std::shared_ptr<ObserverRecord> record;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto iter = observers_.find(observerId);
        if (iter == observers_.end()) {
            return;
        }
        record = iter->second;
        observers_.erase(iter);
    }
    auto remote = record->observer->AsObject();
    if (remote != nullptr && remote->IsProxyObject()) {
        remote->RemoveDeathRecipient(record->deathRecipient);
    }
}

void LaunchServiceConnectionObserverManager::NotifyConnectionConnected(
    const AbilityRuntime::LaunchServiceConnectionData &data)
{
    TAG_LOGI(AAFwkTag::APPMGR,
        "notify conn connected, service:%{public}s, pid:%{public}d, uid:%{public}d, "
        "callerPid:%{public}d, callerUid:%{public}d",
        data.serviceName.c_str(), data.pid, data.uid, data.callerPid, data.callerUid);
    NotifyObservers(data, true);
}

void LaunchServiceConnectionObserverManager::NotifyConnectionDisconnected(
    const AbilityRuntime::LaunchServiceConnectionData &data)
{
    TAG_LOGI(AAFwkTag::APPMGR,
        "notify conn disconnected, service:%{public}s, pid:%{public}d, uid:%{public}d, "
        "callerPid:%{public}d, callerUid:%{public}d",
        data.serviceName.c_str(), data.pid, data.uid, data.callerPid, data.callerUid);
    NotifyObservers(data, false);
}

void LaunchServiceConnectionObserverManager::NotifyObservers(
    const AbilityRuntime::LaunchServiceConnectionData &data, bool connected)
{
    std::vector<std::shared_ptr<ObserverRecord>> observers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto &item : observers_) {
            observers.emplace_back(item.second);
        }
    }
    for (const auto &record : observers) {
        if (connected) {
            record->observer->OnLaunchServiceConnected(data);
        } else {
            record->observer->OnLaunchServiceDisconnected(data);
        }
    }
}

void LaunchServiceConnectionObserverManager::ObserverDeathRecipient::OnRemoteDied(
    const wptr<IRemoteObject> &)
{
    LaunchServiceConnectionObserverManager::GetInstance().RemoveObserver(observerId_);
}
} // namespace AppExecFwk
} // namespace OHOS
