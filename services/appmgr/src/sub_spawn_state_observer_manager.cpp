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

#include "sub_spawn_state_observer_manager.h"

#include <algorithm>

#include "appexecfwk_errors.h"
#include "hilog_tag_wrapper.h"
#include "iremote_object.h"

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr size_t MAX_SUB_SPAWN_OBSERVERS = 32;
}

SubSpawnStateObserverManager::SubSpawnStateObserverManager()
{
    handler_ = AAFwk::TaskHandlerWrap::CreateQueueHandler("sub_spawn_state_task_queue");
}

SubSpawnStateObserverManager::~SubSpawnStateObserverManager()
{}

int32_t SubSpawnStateObserverManager::RegisterSubSpawnStateObserver(const sptr<ISubSpawnStateObserver> &observer)
{
    TAG_LOGD(AAFwkTag::APPMGR, "begin.");
    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null observer");
        return ERR_INVALID_VALUE;
    }
    auto observerObj = observer->AsObject();
    if (observerObj == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null observerObj");
        return ERR_INVALID_VALUE;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (IsObserverRegistered(observerObj)) {
        TAG_LOGW(AAFwkTag::APPMGR, "observer already registered");
        return ERR_INVALID_OPERATION;
    }
    if (observerList_.size() >= MAX_SUB_SPAWN_OBSERVERS) {
        TAG_LOGE(AAFwkTag::APPMGR, "observerList_ is full, size:%{public}zu", observerList_.size());
        return ERR_INVALID_OPERATION;
    }
    if (deathRecipient_ == nullptr) {
        std::weak_ptr<SubSpawnStateObserverManager> thisWeakPtr(shared_from_this());
        deathRecipient_ =
            new (std::nothrow) SubSpawnStateObserverRecipient([thisWeakPtr](const wptr<IRemoteObject> &remote) {
                auto manager = thisWeakPtr.lock();
                if (manager) {
                    manager->OnObserverDied(remote);
                }
            });
        if (deathRecipient_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "create death recipient failed");
            return ERR_INVALID_OPERATION;
        }
    }
    if (!observerObj->AddDeathRecipient(deathRecipient_)) {
        TAG_LOGE(AAFwkTag::APPMGR, "AddDeathRecipient failed");
        return ERR_INVALID_OPERATION;
    }

    observerList_.emplace_back(observer);
    TAG_LOGI(AAFwkTag::APPMGR, "register success, observerList_ size:%{public}zu", observerList_.size());
    return ERR_OK;
}

int32_t SubSpawnStateObserverManager::UnregisterSubSpawnStateObserver(const sptr<ISubSpawnStateObserver> &observer)
{
    TAG_LOGD(AAFwkTag::APPMGR, "begin.");
    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null observer");
        return ERR_INVALID_VALUE;
    }
    auto observerObj = observer->AsObject();
    if (observerObj == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null observerObj");
        return ERR_INVALID_VALUE;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (!RemoveObserverFromList(observerObj)) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer not exist or has been removed");
        return ERR_INVALID_OPERATION;
    }
    if (deathRecipient_ != nullptr && !observerObj->RemoveDeathRecipient(deathRecipient_)) {
        TAG_LOGW(AAFwkTag::APPMGR, "RemoveDeathRecipient failed");
    }
    return ERR_OK;
}

void SubSpawnStateObserverManager::OnSubSpawnProcessCreated(pid_t pid, const std::string &bundleName,
    int32_t uid, const std::string &processName)
{
    SubSpawnStateData data;
    data.pid = pid;
    data.uid = uid;
    data.bundleName = bundleName;
    data.processName = processName;
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn created, pid:%{public}d, uid:%{public}d, bundle:%{public}s",
        data.pid, data.uid, data.bundleName.c_str());
    SubmitDispatchTask(data, true);
}

void SubSpawnStateObserverManager::OnSubSpawnProcessDied(pid_t pid, const std::string &bundleName,
    int32_t uid, const std::string &processName)
{
    SubSpawnStateData data;
    data.pid = pid;
    data.uid = uid;
    data.bundleName = bundleName;
    data.processName = processName;
    TAG_LOGI(AAFwkTag::APPMGR, "subspawn died, pid:%{public}d, uid:%{public}d, bundle:%{public}s",
        data.pid, data.uid, data.bundleName.c_str());
    SubmitDispatchTask(data, false);
}

// Notification dispatch is serialized on the dedicated task queue: per subspawn the
// created task is submitted (under SubSpawnManager::mutex_) before any died task of
// the same record, so every observer sees CREATED before DIED.
void SubSpawnStateObserverManager::SubmitDispatchTask(const SubSpawnStateData &data, bool isCreated)
{
    if (handler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null handler");
        return;
    }
    auto task = [weak = weak_from_this(), data, isCreated]() {
        auto self = weak.lock();
        if (self == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null self");
            return;
        }
        self->DispatchSubSpawnState(data, isCreated);
    };
    handler_->SubmitTask(task);
}

void SubSpawnStateObserverManager::DispatchSubSpawnState(const SubSpawnStateData &data, bool isCreated)
{
    std::vector<sptr<ISubSpawnStateObserver>> observerList;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        observerList = observerList_;
    }
    if (observerList.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "no subspawn observer registered, skip dispatch");
        return;
    }
    for (const auto &observer : observerList) {
        if (observer == nullptr) {
            TAG_LOGW(AAFwkTag::APPMGR, "null observer in list");
            continue;
        }
        if (isCreated) {
            observer->OnSubSpawnProcessCreated(data);
        } else {
            observer->OnSubSpawnProcessDied(data);
        }
    }
    TAG_LOGD(AAFwkTag::APPMGR, "dispatch done, isCreated:%{public}d, observers:%{public}zu",
        static_cast<int32_t>(isCreated), observerList.size());
}

void SubSpawnStateObserverManager::OnObserverDied(const wptr<IRemoteObject> &remote)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    auto observerObj = remote.promote();
    if (observerObj == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null observer");
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    HandleObserverDied(observerObj);
}

void SubSpawnStateObserverManager::HandleObserverDied(const sptr<IRemoteObject> &observerObj)
{
    if (deathRecipient_ != nullptr) {
        observerObj->RemoveDeathRecipient(deathRecipient_);
    }
    if (!RemoveObserverFromList(observerObj)) {
        TAG_LOGW(AAFwkTag::APPMGR, "observer not exist or has been removed");
    }
}

bool SubSpawnStateObserverManager::IsObserverRegistered(const sptr<IRemoteObject> &observerObj) const
{
    return std::any_of(observerList_.begin(), observerList_.end(),
        [&observerObj](const sptr<ISubSpawnStateObserver> &item) {
        return (item && item->AsObject() == observerObj);
    });
}

bool SubSpawnStateObserverManager::RemoveObserverFromList(const sptr<IRemoteObject> &observerObj)
{
    auto it = std::find_if(observerList_.begin(), observerList_.end(),
        [&observerObj](const sptr<ISubSpawnStateObserver> &item) {
        return (item && item->AsObject() == observerObj);
    });
    if (it == observerList_.end()) {
        return false;
    }
    observerList_.erase(it);
    TAG_LOGI(AAFwkTag::APPMGR, "observerList_ size:%{public}zu", observerList_.size());
    return true;
}

SubSpawnStateObserverRecipient::SubSpawnStateObserverRecipient(RemoteDiedHandler handler) : handler_(handler)
{}

SubSpawnStateObserverRecipient::~SubSpawnStateObserverRecipient()
{}

void SubSpawnStateObserverRecipient::OnRemoteDied(const wptr<IRemoteObject> &__attribute__((unused)) remote)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (handler_) {
        handler_(remote);
    }
}
}  // namespace AppExecFwk
}  // namespace OHOS
