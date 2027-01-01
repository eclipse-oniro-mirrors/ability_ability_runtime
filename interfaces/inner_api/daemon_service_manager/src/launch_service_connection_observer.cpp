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

#include "launch_service_connection_observer.h"

#include <memory>

#include "hilog_tag_wrapper.h"
#include "ipc_types.h"
#include "message_parcel.h"

namespace OHOS {
namespace AbilityRuntime {
void LaunchServiceConnectionObserverProxy::OnLaunchServiceConnected(const LaunchServiceConnectionData &data)
{
    auto remote = Remote();
    if (remote == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer remote is null");
        return;
    }
    MessageParcel message;
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    if (!message.WriteInterfaceToken(ILaunchServiceConnectionObserver::GetDescriptor()) ||
        !message.WriteParcelable(&data)) {
        TAG_LOGE(AAFwkTag::APPMGR, "write connected event parcel failed");
        return;
    }
    int32_t ret = remote->SendRequest(ILaunchServiceConnectionObserver::ON_CONNECTION_CONNECTED, message, reply,
        option);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "send connected event failed: %{public}d", ret);
    }
}

void LaunchServiceConnectionObserverProxy::OnLaunchServiceDisconnected(const LaunchServiceConnectionData &data)
{
    auto remote = Remote();
    if (remote == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer remote is null");
        return;
    }
    MessageParcel message;
    MessageParcel reply;
    MessageOption option(MessageOption::TF_ASYNC);
    if (!message.WriteInterfaceToken(ILaunchServiceConnectionObserver::GetDescriptor()) ||
        !message.WriteParcelable(&data)) {
        TAG_LOGE(AAFwkTag::APPMGR, "write disconnected event parcel failed");
        return;
    }
    int32_t ret = remote->SendRequest(ILaunchServiceConnectionObserver::ON_CONNECTION_DISCONNECTED, message, reply,
        option);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "send disconnected event failed: %{public}d", ret);
    }
}

int LaunchServiceConnectionObserverStub::OnRemoteRequest(
    uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
{
    if (data.ReadInterfaceToken() != ILaunchServiceConnectionObserver::GetDescriptor()) {
        TAG_LOGE(AAFwkTag::APPMGR, "connection observer interface token mismatch");
        return ERR_INVALID_STATE;
    }
    if (code == ILaunchServiceConnectionObserver::ON_CONNECTION_CONNECTED) {
        std::unique_ptr<LaunchServiceConnectionData> connectionData(
            data.ReadParcelable<LaunchServiceConnectionData>());
        if (connectionData == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "read connected event parcel failed");
            return ERR_INVALID_VALUE;
        }
        OnLaunchServiceConnected(*connectionData);
        return ERR_OK;
    }
    if (code == ILaunchServiceConnectionObserver::ON_CONNECTION_DISCONNECTED) {
        std::unique_ptr<LaunchServiceConnectionData> connectionData(
            data.ReadParcelable<LaunchServiceConnectionData>());
        if (connectionData == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "read disconnected event parcel failed");
            return ERR_INVALID_VALUE;
        }
        OnLaunchServiceDisconnected(*connectionData);
        return ERR_OK;
    }
    return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
}
} // namespace AbilityRuntime
} // namespace OHOS
