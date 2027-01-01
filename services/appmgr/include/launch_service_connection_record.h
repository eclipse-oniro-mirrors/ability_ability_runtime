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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_RECORD_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_RECORD_H

#include "launch_service_info.h"
#include "iremote_object.h"
#include "launch_service_connection.h"
#include "launch_service_key.h"
#include "refbase.h"

namespace OHOS {
namespace AppExecFwk {
class LaunchServiceConnectManager;

enum class LaunchServiceConnectState {
    CONNECTING,
    CONNECTED,
};

class LaunchServiceCallbackDeathRecipient : public IRemoteObject::DeathRecipient {
public:
    explicit LaunchServiceCallbackDeathRecipient(LaunchServiceKey key, sptr<IRemoteObject> callback);
    ~LaunchServiceCallbackDeathRecipient() override = default;
    void OnRemoteDied(const wptr<IRemoteObject> &remote) override;

private:
    LaunchServiceKey key_;
    wptr<IRemoteObject> callback_;
};

struct LaunchServiceConnectionRecord {
    sptr<IRemoteObject> callback;
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    LaunchServiceConnectState state = LaunchServiceConnectState::CONNECTING;
    sptr<LaunchServiceCallbackDeathRecipient> deathRecipient;
    int32_t callerPid = -1;
    int32_t callerUid = -1;

    void NotifyOnConnect(sptr<IRemoteObject> remote);
    void NotifyOnDisconnect();
    void NotifyOnFailed(int32_t code);
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_RECORD_H
