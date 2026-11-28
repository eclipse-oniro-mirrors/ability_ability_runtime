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

#ifndef ABILITY_RUNTIME_LAUNCH_SERVICE_INTERNAL_H
#define ABILITY_RUNTIME_LAUNCH_SERVICE_INTERNAL_H

#include <mutex>

#include "launch_service.h"

#include "iremote_object.h"
#include "iremote_stub.h"
#include "launch_service_connection.h"
#include "refbase.h"

struct OH_AbilityRuntime_LaunchService {
    OH_AbilityRuntime_LaunchService_OnConnectFunc onConnectFunc = nullptr;
    OH_AbilityRuntime_LaunchService_OnDisconnectFunc onDisconnectFunc = nullptr;
    bool published = false;
    OHOS::sptr<OHOS::IRemoteObject> scheduler;
    std::mutex dataMutex; // guards onConnectFunc/onDisconnectFunc/published/scheduler
};

namespace OHOS {
namespace AbilityRuntime {
// Daemon-side stub that receives async connect/disconnect notifications from AppMs.
// OnClientConnect triggers onConnectFunc to obtain the OHIPCRemoteStub, then sends it back
// to AppMs via OnLaunchServiceStubReady. OnClientDisconnect triggers onDisconnectFunc.
// callbackMutex_ serializes callback execution (connect/disconnect rounds never overlap);
// handle fields are read under the handle's dataMutex with the function pointer copied
// before the callback runs, so callbacks may safely call the APIs.
class LaunchServiceSchedulerStub : public IRemoteStub<ILaunchServiceScheduler> {
public:
    explicit LaunchServiceSchedulerStub(OH_AbilityRuntime_LaunchServiceHandle handle) : handle_(handle) {}
    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override;
    void OnClientConnect() override;
    void OnClientDisconnect() override;

private:
    OH_AbilityRuntime_LaunchServiceHandle handle_;
    std::mutex callbackMutex_;
};
} // namespace AbilityRuntime
} // namespace OHOS

#endif // ABILITY_RUNTIME_LAUNCH_SERVICE_INTERNAL_H
