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

#include "launch_service_connection_manager.h"

#include "ability_manager_errors.h"
#include "daemon_service_manager_client.h"
#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
LaunchServiceConnectionKey MakeKey(const LaunchServiceDescriptor &descriptor)
{
    return {descriptor.bundleName, descriptor.moduleName, descriptor.serviceName,
        descriptor.userId, descriptor.appIndex};
}
}

LaunchServiceConnectionManager &LaunchServiceConnectionManager::GetInstance()
{
    static LaunchServiceConnectionManager instance;
    return instance;
}

int32_t LaunchServiceConnectionManager::Connect(
    const LaunchServiceDescriptor &descriptor, sptr<ILaunchServiceConnectCallback> callback)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "Connect callback is null");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGI(AAFwkTag::APPKIT, "Connect launch service, svc:%{public}s", descriptor.serviceName.c_str());
    auto key = MakeKey(descriptor);
    bool needIpcConnect = false;
    sptr<LaunchServiceConnection> connection;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = serviceConnections_.find(key);
        if (it != serviceConnections_.end() && it->second != nullptr) {
            connection = it->second;
            TAG_LOGD(AAFwkTag::APPKIT, "Connect reuse existing connection, svc:%{public}s",
                key.serviceName.c_str());
        } else {
            connection = sptr<LaunchServiceConnection>::MakeSptr();
            if (connection == nullptr) {
                TAG_LOGE(AAFwkTag::APPKIT, "Connect create connection failed, svc:%{public}s",
                    key.serviceName.c_str());
                return AAFwk::ABILITY_SERVICE_NOT_CONNECTED;
            }
            serviceConnections_[key] = connection;
            needIpcConnect = true;
            TAG_LOGD(AAFwkTag::APPKIT, "Connect new connection created, svc:%{public}s",
                key.serviceName.c_str());
        }
        connection->AddConnectCallback(callback);
    }
    if (needIpcConnect) {
        int32_t ret = DaemonServiceManagerClient::GetInstance().Connect(descriptor, connection->AsObject());
        if (ret != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPKIT, "Connect launch service failed, svc:%{public}s, ret:%{public}d",
                key.serviceName.c_str(), ret);
            std::lock_guard<std::mutex> lock(mutex_);
            connection->RemoveConnectCallback(callback);
            serviceConnections_.erase(key);
            return ret;
        }
        TAG_LOGI(AAFwkTag::APPKIT, "Connect launch service success, svc:%{public}s", key.serviceName.c_str());
    }
    return ERR_OK;
}

int32_t LaunchServiceConnectionManager::Disconnect(
    const LaunchServiceDescriptor &descriptor, sptr<ILaunchServiceConnectCallback> callback)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "Disconnect callback is null");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGI(AAFwkTag::APPKIT, "Disconnect launch service, svc:%{public}s", descriptor.serviceName.c_str());
    auto key = MakeKey(descriptor);
    sptr<LaunchServiceConnection> connection;
    bool needIpcDisconnect = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = serviceConnections_.find(key);
        if (it == serviceConnections_.end() || it->second == nullptr) {
            TAG_LOGI(AAFwkTag::APPKIT, "Disconnect connection not exist, svc:%{public}s",
                key.serviceName.c_str());
            return AAFwk::CONNECTION_NOT_EXIST;
        }
        connection = it->second;
        connection->RemoveConnectCallback(callback);
        if (!connection->HasCallbacks()) {
            needIpcDisconnect = true;
            serviceConnections_.erase(it);
            TAG_LOGD(AAFwkTag::APPKIT, "Disconnect remove connection, svc:%{public}s",
                key.serviceName.c_str());
        } else {
            TAG_LOGD(AAFwkTag::APPKIT, "Disconnect keep connection, svc:%{public}s",
                key.serviceName.c_str());
        }
    }
    if (needIpcDisconnect) {
        int32_t ret = DaemonServiceManagerClient::GetInstance().Disconnect(connection->AsObject());
        if (ret != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPKIT, "Disconnect launch service failed, svc:%{public}s, ret:%{public}d",
                key.serviceName.c_str(), ret);
        } else {
            TAG_LOGI(AAFwkTag::APPKIT, "Disconnect launch service success, svc:%{public}s",
                key.serviceName.c_str());
        }
        // The callback is detached before the IPC, so the server ON_DISCONNECT cannot
        // reach it; notify locally regardless of the teardown result.
        callback->OnDisconnect(descriptor);
        return ret;
    }
    // Shared connection, no IPC: notify locally.
    callback->OnDisconnect(descriptor);
    return ERR_OK;
}

void LaunchServiceConnectionManager::RemoveConnection(sptr<IRemoteObject> remoteObject)
{
    TAG_LOGD(AAFwkTag::APPKIT, "RemoveConnection");
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = serviceConnections_.begin(); it != serviceConnections_.end();) {
        if (it->second != nullptr && it->second->AsObject() == remoteObject) {
            it = serviceConnections_.erase(it);
        } else {
            ++it;
        }
    }
}
} // namespace AbilityRuntime
} // namespace OHOS
