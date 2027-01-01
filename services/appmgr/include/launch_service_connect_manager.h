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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECT_MANAGER_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECT_MANAGER_H

#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "launch_service_info.h"
#include "iremote_object.h"
#include "launch_service_connection_data.h"
#include "launch_service_key.h"
#include "launch_service_service_record.h"
#include "nocopyable.h"
#include "task_handler_wrap.h"

namespace OHOS {
namespace AppExecFwk {
// Caller identity and target process identity supplied by LaunchServiceManager for Connect.
struct LaunchServiceConnectionInfo {
    int32_t callerPid = -1;
    int32_t callerUid = -1;
    int32_t pid = -1;
    int32_t uid = -1;
    AbilityRuntime::LaunchServiceType type = AbilityRuntime::LaunchServiceType::DAEMON;
};
// Server-side connection bookkeeping for launch service IPC. Each LaunchServiceKey maps to a
// ServiceRecord holding the daemon scheduler (published via PublishLaunchService) and the daemon
// service stub (obtained asynchronously via the OnClientConnect/OnLaunchServiceStubReady flow),
// plus the set of client connection callbacks. Callbacks are delivered through
// iface_cast<ILaunchServiceConnection> as async IPC. When the stub is not yet available but a
// scheduler exists, Connect triggers an async OnClientConnect on the daemon; the daemon
// responds via OnLaunchServiceStubReady, which caches the stub and notifies all CONNECTING
// connections. This manager is intentionally decoupled from LaunchServiceManager: it never touches
// launchServiceRuntimeRecords_ and only performs connection state transitions plus timeout
// handling. The task handler used for connect timeouts is supplied by LaunchServiceManager
// (which obtains it from AppMgrServiceInner).
//
// Lock ownership (P5-1.10): self-guarding container; observer IPC dispatch happens outside mutex_.
class LaunchServiceConnectManager {
public:
    static LaunchServiceConnectManager &GetInstance();

    void SetTaskHandler(std::shared_ptr<AAFwk::TaskHandlerWrap> taskHandler);

    int32_t Connect(const LaunchServiceKey &key, const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> callback, const LaunchServiceConnectionInfo &info);
    int32_t OnServicePublished(const LaunchServiceKey &key, sptr<IRemoteObject> scheduler);
    int32_t OnStubReady(const LaunchServiceKey &key, sptr<IRemoteObject> stub);
    int32_t Disconnect(sptr<IRemoteObject> callback);
    void RemoveService(const LaunchServiceKey &key);
    void OnCallbackDied(const LaunchServiceKey &key, sptr<IRemoteObject> callback);
    void GetConnectionData(std::vector<AbilityRuntime::LaunchServiceConnectionData> &datas);
    int32_t GetConnectionType(sptr<IRemoteObject> callback, AbilityRuntime::LaunchServiceType &type);

private:
    LaunchServiceConnectManager() = default;
    ~LaunchServiceConnectManager() = default;
    DISALLOW_COPY_AND_MOVE(LaunchServiceConnectManager);

    bool RemoveConnectionFromRecord(LaunchServiceServiceRecord &record, sptr<IRemoteObject> callback,
        const LaunchServiceKey &key, bool notifyClient,
        std::vector<AbilityRuntime::LaunchServiceConnectionData> &disconnectedEvents);
    void NotifySchedulerClientDisconnect(LaunchServiceServiceRecord &record, const std::string &serviceName);
    void PostConnectTimeoutTask(const LaunchServiceKey &key);
    void PostPublishTimeoutTask(const LaunchServiceKey &key);
    void HandleConnectTimeout(const LaunchServiceKey &key);
    void HandlePublishTimeout(const LaunchServiceKey &key);
    int32_t HandleStubNull(LaunchServiceServiceRecord &record, const LaunchServiceKey &key);
    int32_t HandleStubReady(LaunchServiceServiceRecord &record, sptr<IRemoteObject> stub,
        const LaunchServiceKey &key, std::vector<AbilityRuntime::LaunchServiceConnectionData> &connectedEvents);
    void FailConnectingConnections(LaunchServiceServiceRecord &record, int32_t failCode,
        const std::string &serviceName);
    void CancelConnectTimeoutTask(const LaunchServiceKey &key);
    void CancelPublishTimeoutTask(const LaunchServiceKey &key);
    void CancelAllTimeoutTasks(const LaunchServiceKey &key);

    std::mutex mutex_;
    std::shared_ptr<AAFwk::TaskHandlerWrap> taskHandler_;
    std::map<LaunchServiceKey, LaunchServiceServiceRecord> serviceRecords_;
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECT_MANAGER_H
