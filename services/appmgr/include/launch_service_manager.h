/*
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_MANAGER_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_MANAGER_H

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "bundle_mgr_helper.h"
#include "launch_service_connection_observer.h"
#include "launch_service_info.h"
#include "launch_service_key.h"
#include "launch_service_observer.h"
#include "task_handler_wrap.h"

namespace OHOS {
namespace AppExecFwk {
class AppMgrServiceInner;
class BundleMgrHelper;
struct BundleInfo;
struct AppSpawnStartMsg;

class LaunchServiceManager : public std::enable_shared_from_this<LaunchServiceManager> {
public:
    explicit LaunchServiceManager(const std::weak_ptr<AppMgrServiceInner> &appMgrServiceInner);

    int32_t RegisterDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid);
    int32_t UnregisterDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid);
    int32_t StartDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid);
    int32_t StopDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid);
    int32_t GetLaunchServiceInformation(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        AbilityRuntime::LaunchServiceInformation &information, int32_t callerUid);
    int32_t GetAllRegisteredInformation(
        std::vector<AbilityRuntime::LaunchServiceInformation> &informations, int32_t userId,
        int32_t callerUserId);
    void SetLaunchServicesEnabled(const std::string &bundleName, int32_t userId, int32_t appIndex,
        const std::vector<uint8_t> &token, bool enable, int32_t callerUid, std::function<void(int32_t)> completion);

    int32_t RegisterLaunchServiceObserver(
        const sptr<AbilityRuntime::ILaunchServiceObserver> &observer, int32_t callerUid);
    int32_t UnregisterLaunchServiceObserver(const sptr<AbilityRuntime::ILaunchServiceObserver> &observer);

    int32_t ConnectLaunchService(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
        sptr<IRemoteObject> callback, int32_t callerUid, int32_t callerPid);
    int32_t DisconnectLaunchService(sptr<IRemoteObject> callback, int32_t callerUid, uint32_t callerTokenId);
    int32_t PublishLaunchService(sptr<IRemoteObject> scheduler, int32_t callerPid);
    int32_t OnLaunchServiceStubReady(sptr<IRemoteObject> stub, int32_t callerPid);

    int32_t RegisterLaunchServiceConnectionObserver(
        sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer, int32_t callerUid);
    int32_t UnregisterLaunchServiceConnectionObserver(
        sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer);
    void GetLaunchServiceConnectionDatas(std::vector<AbilityRuntime::LaunchServiceConnectionData> &datas);
    int32_t GetAllRunningLaunchServiceProcesses(
        std::vector<AbilityRuntime::LaunchServiceProcessStateData> &processes);

    void StartLaunchServices(const std::string &bundleName, int32_t userId, int32_t appIndex, bool runAtLoadOnly,
        LaunchServiceType type);
    void StartLaunchServicesOnUserUnlock(int32_t userId);
    void StopLaunchServicesByUser(int32_t userId, LaunchServiceType type);
    void HandleLaunchServiceProcessDied(int32_t pid);
    void HandleLaunchServiceUninstallOrUpgrade(const std::string &bundleName, int32_t uid, bool isUpgrade);
    void HandleLaunchServiceUpgradeEnd(int32_t uid);

private:
    struct LaunchServiceRuntimeRecord {
        LaunchService service;
        int32_t uid = -1;
        int32_t pid = 0;
        int32_t pidfd = -1;
        uint32_t restartCount = 0;
        std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
        bool stopping = false;
        std::shared_ptr<AAFwk::TaskHandle> restartTask = nullptr;
    };
    std::function<void(int32_t)> CreateLaunchServicesEnabledCompletion(const std::string &bundleName, int32_t userId,
        int32_t appIndex, bool enable, std::function<void(int32_t)> completion);
    int32_t StartLaunchService(const LaunchServiceKey &key, const LaunchService &service,
        const std::shared_ptr<AAFwk::TaskHandle> restartTask = nullptr);
    int32_t StartLaunchServiceLocked(const LaunchServiceKey &key, const LaunchService &service,
        const std::shared_ptr<AAFwk::TaskHandle> restartTask = nullptr);
    int32_t StopLaunchService(const LaunchServiceKey &key, int32_t callerUid = -1, bool allowRestart = true);
    int32_t SpawnDaemonProcess(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t &pid, int32_t &uid,
        LaunchServiceType type);
    void PrepareDaemonStartMsg(const std::shared_ptr<AppMgrServiceInner> &appMgrServiceInner,
        const std::shared_ptr<BundleMgrHelper> &bundleMgrHelper, const BundleInfo &bundleInfo,
        AppSpawnStartMsg &startMsg);
    int32_t StartDaemonProcess(
        const std::shared_ptr<AppMgrServiceInner> &appMgrServiceInner, AppSpawnStartMsg &startMsg, int32_t &pid);
    void NotifyLaunchServiceStateChanged(
        const AbilityRuntime::LaunchServiceDescriptor &descriptor, AbilityRuntime::LaunchServiceState state);
    void TearDownLaunchService(const LaunchServiceKey &key, int32_t pid,
        const LaunchServiceRuntimeRecord &record);
    void NotifyLaunchServiceProcessStateChanged(const LaunchServiceKey &key, int32_t pid,
        AbilityRuntime::LaunchServiceProcessState state, const LaunchServiceRuntimeRecord &record);
    void StopLaunchServices(const std::string &bundleName, int32_t userId, int32_t appIndex);
    void UnregisterLaunchServicesByUid(int32_t uid);
    void CleanupLaunchServicesByUid(int32_t uid);
    void CleanupRemovedLaunchServices(int32_t uid);
    void UnregisterRemovedLaunchService(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t uid);
    std::shared_ptr<AAFwk::TaskHandlerWrap> GetTaskHandler() const;

    std::weak_ptr<AppMgrServiceInner> appMgrServiceInner_;
    mutable std::shared_mutex launchServiceMutex_;
    std::unordered_map<LaunchServiceKey, LaunchServiceRuntimeRecord, LaunchServiceKey::Hash>
        launchServiceRuntimeRecords_;
    std::unordered_map<int32_t, std::vector<LaunchServiceKey>> upgradingLaunchServiceKeys_;
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_MANAGER_H
