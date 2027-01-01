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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_H

#include "iremote_broker.h"
#include "iremote_proxy.h"
#include "iremote_stub.h"
#include "launch_service_connection_data.h"

namespace OHOS {
namespace AbilityRuntime {
// Inner observer for launch service connection state changes, used by RSS / memory management.
class ILaunchServiceConnectionObserver : public IRemoteBroker {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.abilityruntime.ILaunchServiceConnectionObserver");

    enum Message : uint32_t {
        ON_CONNECTION_CONNECTED = 0,
        ON_CONNECTION_DISCONNECTED,
    };

    virtual void OnLaunchServiceConnected(const LaunchServiceConnectionData &data) = 0;
    virtual void OnLaunchServiceDisconnected(const LaunchServiceConnectionData &data) = 0;
};

class LaunchServiceConnectionObserverProxy final : public IRemoteProxy<ILaunchServiceConnectionObserver> {
public:
    explicit LaunchServiceConnectionObserverProxy(const sptr<IRemoteObject> &impl)
        : IRemoteProxy<ILaunchServiceConnectionObserver>(impl)
    {
    }

    void OnLaunchServiceConnected(const LaunchServiceConnectionData &data) override;
    void OnLaunchServiceDisconnected(const LaunchServiceConnectionData &data) override;

private:
    static inline BrokerDelegator<LaunchServiceConnectionObserverProxy> delegator_;
};

class LaunchServiceConnectionObserverStub : public IRemoteStub<ILaunchServiceConnectionObserver> {
public:
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override;
};
} // namespace AbilityRuntime
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_OBSERVER_H
