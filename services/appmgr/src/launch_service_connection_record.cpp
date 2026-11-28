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

#include "launch_service_connection_record.h"

#include "hilog_tag_wrapper.h"
#include "launch_service_connect_manager.h"

namespace OHOS {
namespace AppExecFwk {

LaunchServiceCallbackDeathRecipient::LaunchServiceCallbackDeathRecipient(
    LaunchServiceKey key, sptr<IRemoteObject> callback)
    : key_(std::move(key)), callback_(callback)
{
}

void LaunchServiceCallbackDeathRecipient::OnRemoteDied(const wptr<IRemoteObject> &remote)
{
    auto callback = remote.promote();
    if (callback == nullptr) {
        return;
    }
    LaunchServiceConnectManager::GetInstance().OnCallbackDied(key_, callback);
}

void LaunchServiceConnectionRecord::NotifyOnConnect(sptr<IRemoteObject> remote)
{
    TAG_LOGI(AAFwkTag::APPMGR, "Notify onConnect, svc:%{public}s", descriptor.serviceName.c_str());
    auto proxy = iface_cast<AbilityRuntime::ILaunchServiceConnection>(callback);
    if (proxy != nullptr) {
        proxy->OnConnect(descriptor, remote);
    }
}

void LaunchServiceConnectionRecord::NotifyOnDisconnect()
{
    TAG_LOGI(AAFwkTag::APPMGR, "Notify onDisconnect, svc:%{public}s", descriptor.serviceName.c_str());
    auto proxy = iface_cast<AbilityRuntime::ILaunchServiceConnection>(callback);
    if (proxy != nullptr) {
        proxy->OnDisconnect(descriptor);
    }
}

void LaunchServiceConnectionRecord::NotifyOnFailed(int32_t code)
{
    TAG_LOGI(AAFwkTag::APPMGR, "Notify onFailed, svc:%{public}s, code:%{public}d",
        descriptor.serviceName.c_str(), code);
    auto proxy = iface_cast<AbilityRuntime::ILaunchServiceConnection>(callback);
    if (proxy != nullptr) {
        proxy->OnFailed(code);
    }
}
} // namespace AppExecFwk
} // namespace OHOS
