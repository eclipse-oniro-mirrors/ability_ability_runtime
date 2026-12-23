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

#include "launch_service_connection.h"

#include "ipc_types.h"
#include "launch_service_connection_manager.h"
#include "message_parcel.h"

namespace OHOS {
namespace AbilityRuntime {

int LaunchServiceConnection::OnRemoteRequest(
    uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
{
    if (data.ReadInterfaceToken() != ILaunchServiceConnection::GetDescriptor()) {
        return ERR_INVALID_STATE;
    }
    if (code == ILaunchServiceConnection::ON_CONNECT) {
        AbilityRuntime::LaunchServiceDescriptor descriptor;
        if (!data.ReadString(descriptor.bundleName) || !data.ReadString(descriptor.moduleName) ||
            !data.ReadString(descriptor.serviceName) || !data.ReadInt32(descriptor.userId) ||
            !data.ReadInt32(descriptor.appIndex)) {
            return ERR_INVALID_VALUE;
        }
        sptr<IRemoteObject> remote = data.ReadRemoteObject();
        OnConnect(descriptor, remote);
        return ERR_OK;
    }
    if (code == ILaunchServiceConnection::ON_DISCONNECT) {
        AbilityRuntime::LaunchServiceDescriptor descriptor;
        if (!data.ReadString(descriptor.bundleName) || !data.ReadString(descriptor.moduleName) ||
            !data.ReadString(descriptor.serviceName) || !data.ReadInt32(descriptor.userId) ||
            !data.ReadInt32(descriptor.appIndex)) {
            return ERR_INVALID_VALUE;
        }
        OnDisconnect(descriptor);
        return ERR_OK;
    }
    if (code == ILaunchServiceConnection::ON_FAILED) {
        OnFailed(data.ReadInt32());
        return ERR_OK;
    }
    return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
}

void LaunchServiceConnection::OnConnect(
    const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> remote)
{
    std::vector<sptr<ILaunchServiceConnectCallback>> callbacks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        descriptor_ = descriptor;
        remoteObject_ = remote;
        state_ = State::CONNECTED;
        callbacks = callbacks_;
    }
    for (const auto &callback : callbacks) {
        if (callback != nullptr) {
            callback->OnConnect(descriptor, remote);
        }
    }
}

void LaunchServiceConnection::OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor)
{
    std::vector<sptr<ILaunchServiceConnectCallback>> callbacks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_ = State::DISCONNECTED;
        remoteObject_ = nullptr;
        callbacks = callbacks_;
    }
    for (const auto &callback : callbacks) {
        if (callback != nullptr) {
            callback->OnDisconnect(descriptor);
        }
    }
    LaunchServiceConnectionManager::GetInstance().RemoveConnection(this->AsObject());
}

void LaunchServiceConnection::OnFailed(int32_t code)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &callback : callbacks_) {
        if (callback != nullptr) {
            callback->OnFailed(code);
        }
    }
}

void LaunchServiceConnection::AddConnectCallback(sptr<ILaunchServiceConnectCallback> callback)
{
    if (callback == nullptr) {
        return;
    }
    sptr<IRemoteObject> remote;
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callbacks_.push_back(callback);
        if (state_ == State::CONNECTED) {
            remote = remoteObject_;
            descriptor = descriptor_;
        }
    }
    if (remote != nullptr) {
        callback->OnConnect(descriptor, remote);
    }
}

void LaunchServiceConnection::RemoveConnectCallback(sptr<ILaunchServiceConnectCallback> callback)
{
    if (callback == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = callbacks_.begin(); it != callbacks_.end();) {
        if (*it == callback) {
            it = callbacks_.erase(it);
        } else {
            ++it;
        }
    }
}

bool LaunchServiceConnection::HasCallbacks() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return !callbacks_.empty();
}

} // namespace AbilityRuntime
} // namespace OHOS
