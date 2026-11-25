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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_H

#include <mutex>
#include <vector>

#include "launch_service_info.h"

#include "iremote_broker.h"
#include "iremote_object.h"
#include "iremote_proxy.h"
#include "iremote_stub.h"
#include "refbase.h"

namespace OHOS {
namespace AbilityRuntime {
class ILaunchServiceConnection : public IRemoteBroker {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.abilityshell.LaunchServiceConnection");

    enum Message : uint32_t {
        ON_CONNECT = 0,
        ON_DISCONNECT,
        ON_FAILED,
    };

    virtual void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> remote) = 0;
    virtual void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) = 0;
    virtual void OnFailed(int32_t code) = 0;
};

class LaunchServiceConnectionProxy final : public IRemoteProxy<ILaunchServiceConnection> {
public:
    explicit LaunchServiceConnectionProxy(const sptr<IRemoteObject> &impl)
        : IRemoteProxy<ILaunchServiceConnection>(impl)
    {
    }

    void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> remote) override;
    void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) override;
    void OnFailed(int32_t code) override;

private:
    static inline BrokerDelegator<LaunchServiceConnectionProxy> delegator_;
};

class ILaunchServiceScheduler : public IRemoteBroker {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.abilityshell.LaunchServiceScheduler");

    enum Message : uint32_t {
        ON_CLIENT_CONNECT = 0,
        ON_CLIENT_DISCONNECT,
    };

    virtual void OnClientConnect() = 0;
    virtual void OnClientDisconnect() = 0;
};

class LaunchServiceSchedulerProxy final : public IRemoteProxy<ILaunchServiceScheduler> {
public:
    explicit LaunchServiceSchedulerProxy(const sptr<IRemoteObject> &impl)
        : IRemoteProxy<ILaunchServiceScheduler>(impl)
    {
    }

    void OnClientConnect() override;
    void OnClientDisconnect() override;

private:
    static inline BrokerDelegator<LaunchServiceSchedulerProxy> delegator_;
};

class ILaunchServiceConnectCallback : public RefBase {
public:
    virtual void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> remote) = 0;
    virtual void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) = 0;
    virtual void OnFailed(int32_t code) = 0;
};

class LaunchServiceConnection final : public IRemoteStub<ILaunchServiceConnection> {
public:
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &option) override;
    void OnConnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> remote) override;
    void OnDisconnect(const AbilityRuntime::LaunchServiceDescriptor &descriptor) override;
    void OnFailed(int32_t code) override;

    void AddConnectCallback(sptr<ILaunchServiceConnectCallback> callback);
    void RemoveConnectCallback(sptr<ILaunchServiceConnectCallback> callback);
    bool HasCallbacks() const;

private:
    enum class State { DISCONNECTED, CONNECTING, CONNECTED };
    std::vector<sptr<ILaunchServiceConnectCallback>> callbacks_;
    mutable std::mutex mutex_;
    State state_ = State::DISCONNECTED;
    sptr<IRemoteObject> remoteObject_;
    AbilityRuntime::LaunchServiceDescriptor descriptor_;
};
} // namespace AbilityRuntime
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_H
