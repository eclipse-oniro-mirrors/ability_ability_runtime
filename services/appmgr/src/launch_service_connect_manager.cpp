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

#include "launch_service_connect_manager.h"

#include <algorithm>
#include <string>

#include "ability_manager_errors.h"
#include "hilog_tag_wrapper.h"
#include "launch_service_connection.h"

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int64_t LAUNCH_SERVICE_CONNECT_TIMEOUT_MS = 10000;
constexpr int64_t LAUNCH_SERVICE_PUBLISH_TIMEOUT_MS = 10000;

std::string MakeConnectTimeoutTaskName(const LaunchServiceKey &key)
{
    return "LaunchServiceConnectTimeout_" + key.bundleName + "_" + key.moduleName + "_" + key.serviceName + "_" +
        std::to_string(key.userId) + "_" + std::to_string(key.appIndex);
}

std::string MakePublishTimeoutTaskName(const LaunchServiceKey &key)
{
    return "LaunchServicePublishTimeout_" + key.bundleName + "_" + key.moduleName + "_" + key.serviceName + "_" +
        std::to_string(key.userId) + "_" + std::to_string(key.appIndex);
}

bool HasConnectingConnection(const LaunchServiceServiceRecord &record)
{
    return std::any_of(record.connections.begin(), record.connections.end(),
        [](const LaunchServiceConnectionRecord &conn) {
            return conn.state == LaunchServiceConnectState::CONNECTING;
        });
}
} // namespace

LaunchServiceConnectManager &LaunchServiceConnectManager::GetInstance()
{
    static LaunchServiceConnectManager instance;
    return instance;
}

void LaunchServiceConnectManager::SetTaskHandler(std::shared_ptr<AAFwk::TaskHandlerWrap> taskHandler)
{
    std::lock_guard<std::mutex> lock(mutex_);
    taskHandler_ = std::move(taskHandler);
}

int32_t LaunchServiceConnectManager::Connect(const LaunchServiceKey &key,
    const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> callback)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "Connect invalid callback");
        return ERR_INVALID_VALUE;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto &record = serviceRecords_[key];
        for (const auto &conn : record.connections) {
            if (conn.callback == callback) {
                TAG_LOGI(AAFwkTag::APPMGR, "Connect duplicate, svc:%{public}s", key.serviceName.c_str());
                return ERR_OK;
            }
        }
        LaunchServiceConnectionRecord conn;
        conn.callback = callback;
        conn.descriptor = descriptor;
        conn.deathRecipient = new LaunchServiceCallbackDeathRecipient(key, callback);
        if (conn.deathRecipient != nullptr) {
            callback->AddDeathRecipient(conn.deathRecipient);
        }
        if (record.stub != nullptr) {
            conn.state = LaunchServiceConnectState::CONNECTED;
            record.connections.push_back(std::move(conn));
            TAG_LOGI(AAFwkTag::APPMGR, "Connect hit cached stub, svc:%{public}s", key.serviceName.c_str());
            record.connections.back().NotifyOnConnect(record.stub);
        } else {
            bool needClientConnect = record.scheduler != nullptr && !HasConnectingConnection(record);
            conn.state = LaunchServiceConnectState::CONNECTING;
            record.connections.push_back(std::move(conn));
            if (needClientConnect) {
                TAG_LOGI(AAFwkTag::APPMGR, "Connect trigger onClientConnect, svc:%{public}s",
                    key.serviceName.c_str());
                PostConnectTimeoutTask(key);
                auto schedulerProxy = iface_cast<AbilityRuntime::ILaunchServiceScheduler>(record.scheduler);
                if (schedulerProxy != nullptr) {
                    schedulerProxy->OnClientConnect();
                }
            } else if (record.scheduler == nullptr) {
                TAG_LOGI(AAFwkTag::APPMGR, "Connect wait publish, svc:%{public}s", key.serviceName.c_str());
                // All connections here are CONNECTING (no scheduler implies no stub), so size()==1
                // means this is the first waiter and only it arms the publish timeout.
                if (record.connections.size() == 1) {
                    PostPublishTimeoutTask(key);
                }
            } else {
                TAG_LOGI(AAFwkTag::APPMGR, "Connect wait stub, svc:%{public}s", key.serviceName.c_str());
            }
        }
    }
    return ERR_OK;
}

int32_t LaunchServiceConnectManager::OnServicePublished(const LaunchServiceKey &key, sptr<IRemoteObject> scheduler)
{
    if (scheduler == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "OnServicePublished invalid scheduler");
        return ERR_INVALID_VALUE;
    }
    bool needClientConnect = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto &record = serviceRecords_[key];
        if (record.scheduler != nullptr) {
            TAG_LOGW(AAFwkTag::APPMGR, "already published, service:%{public}s", key.serviceName.c_str());
            return AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED;
        }
        record.scheduler = scheduler;
        TAG_LOGI(AAFwkTag::APPMGR, "Published, svc:%{public}s", key.serviceName.c_str());
        if (HasConnectingConnection(record)) {
            needClientConnect = true;
            TAG_LOGD(AAFwkTag::APPMGR, "Published, trigger onClientConnect, svc:%{public}s",
                key.serviceName.c_str());
        }
        CancelPublishTimeoutTask(key);
    }
    if (needClientConnect) {
        PostConnectTimeoutTask(key);
        auto schedulerProxy = iface_cast<AbilityRuntime::ILaunchServiceScheduler>(scheduler);
        if (schedulerProxy != nullptr) {
            schedulerProxy->OnClientConnect();
        }
    }
    return ERR_OK;
}

int32_t LaunchServiceConnectManager::OnStubReady(const LaunchServiceKey &key, sptr<IRemoteObject> stub)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = serviceRecords_.find(key);
    if (it == serviceRecords_.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "OnStubReady record not found, service:%{public}s", key.serviceName.c_str());
        return AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING;
    }
    auto &record = it->second;
    if (stub == nullptr) {
        return HandleStubNull(record, key);
    }
    if (record.stub != nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "stub already ready, service:%{public}s", key.serviceName.c_str());
        return ERR_OK;
    }
    return HandleStubReady(record, stub, key);
}

int32_t LaunchServiceConnectManager::HandleStubNull(
    LaunchServiceServiceRecord &record, const LaunchServiceKey &key)
{
    TAG_LOGE(AAFwkTag::APPMGR, "OnStubReady null stub, notify failed, service:%{public}s",
        key.serviceName.c_str());
    FailConnectingConnections(record, AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND, key.serviceName);
    CancelConnectTimeoutTask(key);
    return AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND;
}

void LaunchServiceConnectManager::FailConnectingConnections(
    LaunchServiceServiceRecord &record, int32_t failCode, const std::string &serviceName)
{
    bool removedAny = false;
    for (auto connIt = record.connections.begin(); connIt != record.connections.end();) {
        if (connIt->state == LaunchServiceConnectState::CONNECTING) {
            connIt->NotifyOnFailed(failCode);
            if (connIt->deathRecipient != nullptr && connIt->callback != nullptr) {
                connIt->callback->RemoveDeathRecipient(connIt->deathRecipient);
            }
            connIt = record.connections.erase(connIt);
            removedAny = true;
        } else {
            ++connIt;
        }
    }
    if (removedAny && record.connections.empty() && record.scheduler != nullptr) {
        NotifySchedulerClientDisconnect(record, serviceName);
    }
}

int32_t LaunchServiceConnectManager::HandleStubReady(
    LaunchServiceServiceRecord &record, sptr<IRemoteObject> stub, const LaunchServiceKey &key)
{
    if (!HasConnectingConnection(record)) {
        TAG_LOGW(AAFwkTag::APPMGR, "StubReady late, no connecting conns, discard, svc:%{public}s",
            key.serviceName.c_str());
        CancelConnectTimeoutTask(key);
        return ERR_OK;
    }
    record.stub = stub;
    for (auto &conn : record.connections) {
        if (conn.state == LaunchServiceConnectState::CONNECTING) {
            conn.state = LaunchServiceConnectState::CONNECTED;
            conn.NotifyOnConnect(stub);
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "StubReady, svc:%{public}s", key.serviceName.c_str());
    CancelConnectTimeoutTask(key);
    return ERR_OK;
}

int32_t LaunchServiceConnectManager::Disconnect(sptr<IRemoteObject> callback)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "Disconnect invalid callback");
        return ERR_INVALID_VALUE;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = serviceRecords_.begin(); it != serviceRecords_.end();) {
        auto &record = it->second;
        RemoveConnectionFromRecord(record, callback, it->first.serviceName, true);
        if (record.connections.empty()) {
            CancelAllTimeoutTasks(it->first);
            if (record.scheduler == nullptr && record.stub == nullptr) {
                it = serviceRecords_.erase(it);
            } else {
                ++it;
            }
        } else {
            ++it;
        }
    }
    return ERR_OK;
}

void LaunchServiceConnectManager::RemoveService(const LaunchServiceKey &key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = serviceRecords_.find(key);
    if (it == serviceRecords_.end()) {
        TAG_LOGW(AAFwkTag::APPMGR, "RemoveService not found, service:%{public}s", key.serviceName.c_str());
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "RemoveService, svc:%{public}s, %{public}zu conns",
        key.serviceName.c_str(), it->second.connections.size());
    for (auto &conn : it->second.connections) {
        if (conn.deathRecipient != nullptr && conn.callback != nullptr) {
            conn.callback->RemoveDeathRecipient(conn.deathRecipient);
        }
        if (conn.state == LaunchServiceConnectState::CONNECTING) {
            conn.NotifyOnFailed(AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
        } else {
            conn.NotifyOnDisconnect();
        }
    }
    serviceRecords_.erase(it);
    CancelAllTimeoutTasks(key);
}

void LaunchServiceConnectManager::HandleConnectTimeout(const LaunchServiceKey &key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = serviceRecords_.find(key);
    if (it == serviceRecords_.end()) {
        return;
    }
    TAG_LOGW(AAFwkTag::APPMGR, "connect timeout, service:%{public}s", key.serviceName.c_str());
    FailConnectingConnections(it->second, AAFwk::ERR_LAUNCH_SERVICE_CONNECT_TIMEOUT, key.serviceName);
    if (it->second.connections.empty() && it->second.scheduler == nullptr && it->second.stub == nullptr) {
        serviceRecords_.erase(it);
    }
}

void LaunchServiceConnectManager::HandlePublishTimeout(const LaunchServiceKey &key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = serviceRecords_.find(key);
    if (it == serviceRecords_.end()) {
        return;
    }
    TAG_LOGW(AAFwkTag::APPMGR, "publish timeout, service:%{public}s", key.serviceName.c_str());
    FailConnectingConnections(it->second, AAFwk::ERR_LAUNCH_SERVICE_PUBLISH_TIMEOUT, key.serviceName);
    if (it->second.connections.empty() && it->second.scheduler == nullptr && it->second.stub == nullptr) {
        serviceRecords_.erase(it);
    }
}

void LaunchServiceConnectManager::OnCallbackDied(const LaunchServiceKey &key, sptr<IRemoteObject> callback)
{
    if (callback == nullptr) {
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "Cb died, svc:%{public}s", key.serviceName.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = serviceRecords_.find(key);
    if (it == serviceRecords_.end()) {
        return;
    }
    RemoveConnectionFromRecord(it->second, callback, key.serviceName, false);
    if (it->second.connections.empty()) {
        CancelAllTimeoutTasks(key);
        if (it->second.scheduler == nullptr && it->second.stub == nullptr) {
            serviceRecords_.erase(it);
        }
    } else if (!HasConnectingConnection(it->second)) {
        CancelAllTimeoutTasks(key);
    }
}

bool LaunchServiceConnectManager::RemoveConnectionFromRecord(
    LaunchServiceServiceRecord &record, sptr<IRemoteObject> callback, const std::string &serviceName,
    bool notifyClient)
{
    bool removed = false;
    for (auto connIt = record.connections.begin(); connIt != record.connections.end();) {
        if (connIt->callback == callback) {
            if (notifyClient && connIt->state == LaunchServiceConnectState::CONNECTED) {
                connIt->NotifyOnDisconnect();
            }
            if (connIt->deathRecipient != nullptr) {
                callback->RemoveDeathRecipient(connIt->deathRecipient);
            }
            connIt = record.connections.erase(connIt);
            removed = true;
        } else {
            ++connIt;
        }
    }
    if (removed) {
        TAG_LOGD(AAFwkTag::APPMGR, "Remove conn, svc:%{public}s, %{public}zu left",
            serviceName.c_str(), record.connections.size());
    }
    if (removed && record.connections.empty() && record.scheduler != nullptr) {
        NotifySchedulerClientDisconnect(record, serviceName);
    }
    return removed;
}

void LaunchServiceConnectManager::NotifySchedulerClientDisconnect(
    LaunchServiceServiceRecord &record, const std::string &serviceName)
{
    if (record.scheduler == nullptr) {
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "All conns gone, notify scheduler, svc:%{public}s", serviceName.c_str());
    auto schedulerProxy = iface_cast<AbilityRuntime::ILaunchServiceScheduler>(record.scheduler);
    if (schedulerProxy != nullptr) {
        schedulerProxy->OnClientDisconnect();
    }
    record.stub = nullptr;
}

void LaunchServiceConnectManager::PostConnectTimeoutTask(const LaunchServiceKey &key)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "task handler null, timeout not armed, service:%{public}s",
            key.serviceName.c_str());
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "Post connect timeout, svc:%{public}s", key.serviceName.c_str());
    taskHandler_->SubmitTask(
        [key]() { LaunchServiceConnectManager::GetInstance().HandleConnectTimeout(key); },
        MakeConnectTimeoutTaskName(key), LAUNCH_SERVICE_CONNECT_TIMEOUT_MS, false);
}

void LaunchServiceConnectManager::PostPublishTimeoutTask(const LaunchServiceKey &key)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "task handler null, publish timeout not armed, service:%{public}s",
            key.serviceName.c_str());
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "Post publish timeout, svc:%{public}s", key.serviceName.c_str());
    taskHandler_->SubmitTask(
        [key]() { LaunchServiceConnectManager::GetInstance().HandlePublishTimeout(key); },
        MakePublishTimeoutTaskName(key), LAUNCH_SERVICE_PUBLISH_TIMEOUT_MS, false);
}

void LaunchServiceConnectManager::CancelConnectTimeoutTask(const LaunchServiceKey &key)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "task handler null, cancel connect timeout failed, svc:%{public}s",
            key.serviceName.c_str());
        return;
    }
    taskHandler_->CancelTask(MakeConnectTimeoutTaskName(key));
}

void LaunchServiceConnectManager::CancelPublishTimeoutTask(const LaunchServiceKey &key)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "task handler null, cancel publish timeout failed, svc:%{public}s",
            key.serviceName.c_str());
        return;
    }
    taskHandler_->CancelTask(MakePublishTimeoutTaskName(key));
}

void LaunchServiceConnectManager::CancelAllTimeoutTasks(const LaunchServiceKey &key)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "task handler null, cancel timeouts failed, svc:%{public}s",
            key.serviceName.c_str());
        return;
    }
    taskHandler_->CancelTask(MakeConnectTimeoutTaskName(key));
    taskHandler_->CancelTask(MakePublishTimeoutTaskName(key));
}
} // namespace AppExecFwk
} // namespace OHOS
