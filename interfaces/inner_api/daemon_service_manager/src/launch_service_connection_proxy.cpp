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
#include "message_parcel.h"

namespace OHOS {
namespace AbilityRuntime {

void LaunchServiceConnectionProxy::OnConnect(
    const AbilityRuntime::LaunchServiceDescriptor &descriptor, sptr<IRemoteObject> remote)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()) ||
        !data.WriteString(descriptor.bundleName) || !data.WriteString(descriptor.moduleName) ||
        !data.WriteString(descriptor.serviceName) || !data.WriteInt32(descriptor.userId) ||
        !data.WriteInt32(descriptor.appIndex) || !data.WriteRemoteObject(remote)) {
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    Remote()->SendRequest(ILaunchServiceConnection::ON_CONNECT, data, reply, option);
}

void LaunchServiceConnectionProxy::OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()) ||
        !data.WriteString(descriptor.bundleName) || !data.WriteString(descriptor.moduleName) ||
        !data.WriteString(descriptor.serviceName) || !data.WriteInt32(descriptor.userId) ||
        !data.WriteInt32(descriptor.appIndex)) {
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    Remote()->SendRequest(ILaunchServiceConnection::ON_DISCONNECT, data, reply, option);
}

void LaunchServiceConnectionProxy::OnFailed(int32_t code)
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(ILaunchServiceConnection::GetDescriptor()) || !data.WriteInt32(code)) {
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    Remote()->SendRequest(ILaunchServiceConnection::ON_FAILED, data, reply, option);
}

void LaunchServiceSchedulerProxy::OnClientConnect()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(ILaunchServiceScheduler::GetDescriptor())) {
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    Remote()->SendRequest(ILaunchServiceScheduler::ON_CLIENT_CONNECT, data, reply, option);
}

void LaunchServiceSchedulerProxy::OnClientDisconnect()
{
    MessageParcel data;
    if (!data.WriteInterfaceToken(ILaunchServiceScheduler::GetDescriptor())) {
        return;
    }
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    Remote()->SendRequest(ILaunchServiceScheduler::ON_CLIENT_DISCONNECT, data, reply, option);
}

} // namespace AbilityRuntime
} // namespace OHOS
