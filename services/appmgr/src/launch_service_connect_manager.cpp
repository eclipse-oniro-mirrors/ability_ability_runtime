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
#include "launch_service_connection_observer_manager.h"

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

AbilityRuntime::LaunchServiceConnectionData MakeConnectionData(
    const LaunchServiceKey &key, const LaunchServiceServiceRecord &record,
    const LaunchServiceConnectionRecord &conn)
{
    AbilityRuntime::LaunchServiceConnectionData data;
    data.pid = record.pid;
    data.uid = record.uid;
    data.callerPid = conn.callerPid;
    data.callerUid = conn.callerUid;
    data.type = record.type;
    data.bundleName = key.bundleName;
    data.moduleName = key.moduleName;
    data.serviceName = key.serviceName;
    return data;
}

void CollectDisconnectedEvent(const LaunchServiceServiceRecord &record, LaunchServiceConnectionRecord &connection,
    const LaunchServiceKey &key, bool notifyClient,
    std::vector<AbilityRuntime::LaunchServiceConnectionData> &disconnectedEvents)
{
    if (connection.state != LaunchServiceConnectState::CONNECTED) {
        return;
    }
    if (notifyClient) {
        connection.NotifyOnDisconnect();
    }
    disconnectedEvents.push_back(MakeConnectionData(key, record, connection));
}

// Must be called without holding LaunchServiceConnectManager::mutex_ (IPC fan-out).
void NotifyConnected(const std::vector<AbilityRuntime::LaunchServiceConnectionData> &events)
{
    for (const auto &event : events) {
        LaunchServiceConnectionObserverManager::GetInstance().NotifyConnectionConnected(event);
    }
}

void NotifyDisconnected(const std::vector<AbilityRuntime::LaunchServiceConnectionData> &events)
{
    for (const auto &event : events) {
        LaunchServiceConnectionObserverManager::GetInstance().NotifyConnectionDisconnected(event);
    }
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
    const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> callback,
    const LaunchServiceConnectionInfo &info)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "Connect invalid callback");
        return ERR_INVALID_VALUE;
    }
    std::vector<AbilityRuntime::LaunchServiceConnectionData> connectedEvents;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto &record = serviceRecords_[key];
        record.pid = info.pid;
        record.uid = info.uid;
        record.type = info.type;
        for (const auto &conn : record.connections) {
            if (conn.callback == callback) {
                TAG_LOGI(AAFwkTag::APPMGR, "Connect duplicate, svc:%{public}s", key.serviceName.c_str());
                return ERR_OK;
            }
        }
        LaunchServiceConnectionRecord conn;
        conn.callback = callback;
        conn.descriptor = descriptor;
        conn.callerPid = info.callerPid;
        conn.callerUid = info.callerUid;
        conn.deathRecipient = new LaunchServiceCallbackDeathRecipient(key, callback);
        if (conn.deathRecipient != nullptr) {
            callback->AddDeathRecipient(conn.deathRecipient);
        }
        if (record.stub != nullptr) {
            conn.state = LaunchServiceConnectState::CONNECTED;
            record.connections.push_back(std::move(conn));
            TAG_LOGI(AAFwkTag::APPMGR, "Connect hit cached stub, svc:%{public}s", key.serviceName.c_str());
            record.connections.back().NotifyOnConnect(record.stub);
            connectedEvents.push_back(MakeConnectionData(key, record, record.connections.back()));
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
    NotifyConnected(connectedEvents);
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
    std::vector<AbilityRuntime::LaunchServiceConnectionData> connectedEvents;
    int32_t result = ERR_OK;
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
        result = HandleStubReady(record, stub, key, connectedEvents);
    }
    NotifyConnected(connectedEvents);
    return result;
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

int32_t LaunchServiceConnectManager::HandleStubReady(LaunchServiceServiceRecord &record, sptr<IRemoteObject> stub,
    const LaunchServiceKey &key, std::vector<AbilityRuntime::LaunchServiceConnectionData> &connectedEvents)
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
            connectedEvents.push_back(MakeConnectionData(key, record, conn));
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
    std::vector<AbilityRuntime::LaunchServiceConnectionData> disconnectedEvents;
    bool removed = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = serviceRecords_.begin(); it != serviceRecords_.end();) {
            auto &record = it->second;
            removed = RemoveConnectionFromRecord(record, callback, it->first, true, disconnectedEvents) || removed;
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
    }
    if (!removed) {
        TAG_LOGW(AAFwkTag::APPMGR, "Disconnect connection not exist");
        return AAFwk::CONNECTION_NOT_EXIST;
    }
    NotifyDisconnected(disconnectedEvents);
    return ERR_OK;
}

void LaunchServiceConnectManager::RemoveService(const LaunchServiceKey &key)
{
    std::vector<AbilityRuntime::LaunchServiceConnectionData> disconnectedEvents;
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
                disconnectedEvents.push_back(MakeConnectionData(key, it->second, conn));
            }
        }
        serviceRecords_.erase(it);
        CancelAllTimeoutTasks(key);
    }
    NotifyDisconnected(disconnectedEvents);
}

void LaunchServiceConnectManager::GetConnectionData(
    std::vector<AbilityRuntime::LaunchServiceConnectionData> &datas)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &item : serviceRecords_) {
        const auto &record = item.second;
        for (const auto &conn : record.connections) {
            if (conn.state != LaunchServiceConnectState::CONNECTED) {
                continue;
            }
            datas.push_back(MakeConnectionData(item.first, record, conn));
        }
    }
}

int32_t LaunchServiceConnectManager::GetConnectionType(
    sptr<IRemoteObject> callback, AbilityRuntime::LaunchServiceType &type)
{
    if (callback == nullptr) {
        return AAFwk::CONNECTION_NOT_EXIST;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &item : serviceRecords_) {
        for (const auto &conn : item.second.connections) {
            if (conn.callback == callback) {
                type = item.second.type;
                return ERR_OK;
            }
        }
    }
    return AAFwk::CONNECTION_NOT_EXIST;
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
    std::vector<AbilityRuntime::LaunchServiceConnectionData> disconnectedEvents;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = serviceRecords_.find(key);
        if (it == serviceRecords_.end()) {
            return;
        }
        RemoveConnectionFromRecord(it->second, callback, key, false, disconnectedEvents);
        if (it->second.connections.empty()) {
            CancelAllTimeoutTasks(key);
            if (it->second.scheduler == nullptr && it->second.stub == nullptr) {
                serviceRecords_.erase(it);
            }
        } else if (!HasConnectingConnection(it->second)) {
            CancelAllTimeoutTasks(key);
        }
    }
    NotifyDisconnected(disconnectedEvents);
}

bool LaunchServiceConnectManager::RemoveConnectionFromRecord(
    LaunchServiceServiceRecord &record, sptr<IRemoteObject> callback, const LaunchServiceKey &key,
    bool notifyClient, std::vector<AbilityRuntime::LaunchServiceConnectionData> &disconnectedEvents)
{
    bool removed = false;
    for (auto connIt = record.connections.begin(); connIt != record.connections.end();) {
        if (connIt->callback != callback) {
            ++connIt;
            continue;
        }
        CollectDisconnectedEvent(record, *connIt, key, notifyClient, disconnectedEvents);
        if (connIt->deathRecipient != nullptr) {
            callback->RemoveDeathRecipient(connIt->deathRecipient);
        }
        connIt = record.connections.erase(connIt);
        removed = true;
    }
    if (!removed) {
        return false;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "Remove conn, svc:%{public}s, %{public}zu left",
        key.serviceName.c_str(), record.connections.size());
    if (record.connections.empty() && record.scheduler != nullptr) {
        NotifySchedulerClientDisconnect(record, key.serviceName);
    }
    return true;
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
