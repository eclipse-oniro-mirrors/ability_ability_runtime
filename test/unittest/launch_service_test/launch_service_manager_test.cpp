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

#include <gtest/gtest.h>
#include <chrono>
#include <csignal>
#include <functional>
#include <future>
#include <memory>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "app_mgr_service_inner.h"
#undef private
#include "remote_client_manager.h"
#include "app_spawn_client.h"
#include "launch_service_observer.h"
#include "task_handler_wrap.h"
#define private public
#include "launch_service_manager.h"
#include "app_pidfd_manager.h"
#include "launch_service_connect_manager.h"
#undef private
#include "ability_manager_errors.h"
#include "errors.h"
#include "ipc_object_stub.h"
#include "mock/launch_service_iam_mock.h"
#include "mock/launch_service_bundle_mock.h"

using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
class ControlledDaemonSpawnClient : public AppSpawnClient {
public:
    int32_t result = ERR_OK;
    int32_t outputPid = 123;
    int32_t StartProcess(const AppSpawnStartMsg &, pid_t &pid) override
    {
        pid = outputPid;
        return result;
    }
};
class ManagerRecordingObserver : public AbilityRuntime::LaunchServiceObserverStub {
public:
    int32_t statusCalls = 0;
    int32_t processCalls = 0;
    AbilityRuntime::LaunchServiceStateData status;
    AbilityRuntime::LaunchServiceProcessStateData process;
    void OnLaunchServiceStatusChanged(const AbilityRuntime::LaunchServiceStateData &value) override
    {
        status = value;
        ++statusCalls;
    }
    void OnLaunchServiceProcessStateChanged(const AbilityRuntime::LaunchServiceProcessStateData &value) override
    {
        process = value;
        ++processCalls;
    }
};
class LaunchServiceManagerTest : public testing::Test {
public:
    void SetUp() override
    {
        UserIam::UserAuth::LaunchServiceIAMMock::Instance().Reset();
        LaunchServiceBundleMock::Instance().Reset();
    }
    void TearDown() override { UserIam::UserAuth::LaunchServiceIAMMock::Instance().Reset(); }
    std::shared_ptr<LaunchServiceManager> manager_ =
        std::make_shared<LaunchServiceManager>(std::weak_ptr<AppMgrServiceInner>{});
    LaunchServiceKey key_{"com.example.daemon", "entry", "worker", 100, 0};
};

/**
 * @tc.name: StartLaunchService_001
 * @tc.desc: Verify a missing owner prevents launch service startup.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartLaunchService_001, TestSize.Level1)
{
    LaunchService service;
    EXPECT_EQ(manager_->StartLaunchService(key_, service), AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
}

/**
 * @tc.name: StartLaunchServiceLocked_001
 * @tc.desc: Verify restart skips missing records and services without keepalive.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartLaunchServiceLocked_001, TestSize.Level1)
{
    LaunchService service;
    auto task = std::make_shared<AAFwk::TaskHandle>();
    EXPECT_EQ(manager_->StartLaunchServiceLocked(key_, service, task), ERR_OK);
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.restartTask = task;
    record.service.keepAlive = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    EXPECT_EQ(manager_->StartLaunchServiceLocked(key_, service, task), ERR_OK);
    EXPECT_FALSE(manager_->launchServiceRuntimeRecords_.at(key_).service.keepAlive);
    auto &runtime = manager_->launchServiceRuntimeRecords_.at(key_);
    runtime.service.keepAlive = true;
    runtime.stopping = true;
    EXPECT_EQ(manager_->StartLaunchServiceLocked(key_, service, task), ERR_OK);
    EXPECT_TRUE(runtime.service.keepAlive);
    EXPECT_TRUE(runtime.stopping);
    EXPECT_EQ(UserIam::UserAuth::LaunchServiceIAMMock::Instance().infoCalls, 0);
}

/**
 * @tc.name: HandleLaunchServiceProcessDied_001
 * @tc.desc: Verify a non-keepalive service record is removed after exit.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, HandleLaunchServiceProcessDied_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.keepAlive = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
}

/**
 * @tc.name: HandleLaunchServiceProcessDied_002
 * @tc.desc: Verify exit deduplication and immediate restart count reset after 120 seconds.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, HandleLaunchServiceProcessDied_002, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.keepAlive = true;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    manager_->HandleLaunchServiceProcessDied(123);
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).pid, 0);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 1);

    // Exhaust the immediate restarts, then replenish them after a stable run.
    record.restartCount = 3;
    record.startTime = std::chrono::steady_clock::now();
    manager_->launchServiceRuntimeRecords_[key_] = record;
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 3);

    record.startTime = std::chrono::steady_clock::now() - std::chrono::seconds(120);
    manager_->launchServiceRuntimeRecords_[key_] = record;
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 1);
    for (uint32_t expectedCount = 2; expectedCount <= 3; ++expectedCount) {
        auto &runtime = manager_->launchServiceRuntimeRecords_.at(key_);
        runtime.pid = 123;
        runtime.startTime = std::chrono::steady_clock::now();
        manager_->HandleLaunchServiceProcessDied(123);
        EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, expectedCount);
    }
}

/**
 * @tc.name: HandleLaunchServiceProcessDied_003
 * @tc.desc: Verify an unknown PID leaves the keepalive record unchanged.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, HandleLaunchServiceProcessDied_003, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.keepAlive = true;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    manager_->HandleLaunchServiceProcessDied(456);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 0);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).pid, 123);
    manager_->launchServiceRuntimeRecords_.at(key_).stopping = true;
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.at(key_).service.keepAlive);
    manager_->HandleLaunchServiceProcessDied(123);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0u);
}

/**
 * @tc.name: StopLaunchServices_001
 * @tc.desc: Verify stopping the original app preserves records for another app index.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StopLaunchServices_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 0;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    auto other = key_;
    other.appIndex = 1000;
    manager_->launchServiceRuntimeRecords_[other] = record;
    manager_->StopLaunchServices(key_.bundleName, key_.userId, key_.appIndex);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(other), 1);
}

/**
 * @tc.name: StopLaunchService_001
 * @tc.desc: Verify stopping a service without a running process removes its non-keepalive record.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StopLaunchService_001, TestSize.Level1)
{
    EXPECT_EQ(manager_->StopLaunchService(key_), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 0;
    record.service.keepAlive = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    EXPECT_EQ(manager_->StopLaunchService(key_), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0u);
}
/**
 * @tc.name: StopLaunchService_WithPidfd_001
 * @tc.desc: Explicit stop uses the pidfd stored in the runtime record and supports keepalive restart.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StopLaunchService_WithPidfd_001, TestSize.Level1)
{
    auto &pidfdManager = AppPidFdManager::GetInstance();
    for (bool keepAlive : {false, true}) {
        for (bool allowRestart : {false, true}) {
            const pid_t child = fork();
            ASSERT_GE(child, 0);
            if (child == 0) {
                for (;;) {
                    pause();
                }
            }
            const int fd = static_cast<int>(syscall(SYS_pidfd_open, child, 0));
            if (fd < 0) {
                kill(child, SIGKILL);
                while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {}
                FAIL() << "pidfd_open failed for test child";
            }
            ASSERT_TRUE(pidfdManager.pidfdMap_.emplace(
                child, AppPidFdManager::PidFdEntry{fd, child}).second);
            auto &record = manager_->launchServiceRuntimeRecords_[key_];
            record.pid = child;
            record.pidfd = fd;
            record.restartCount = 0;
            record.stopping = false;
            record.service.keepAlive = keepAlive;
            EXPECT_EQ(manager_->StopLaunchService(key_, -1, allowRestart), ERR_OK);
            pollfd event {fd, POLLIN, 0};
            const int result = poll(&event, 1, 3000);
            EXPECT_EQ(result, 1);
            EXPECT_NE(event.revents & POLLIN, 0);
            if (result <= 0) {
                kill(child, SIGKILL);
            }
            while (waitpid(child, nullptr, 0) < 0 && errno == EINTR) {}
            pidfdManager.pidfdMap_.erase(child);
            close(fd);
            if (keepAlive && allowRestart) {
                ASSERT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
                EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).pid, 0);
                EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 1);
                manager_->HandleLaunchServiceProcessDied(child);
                EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).restartCount, 1);
            } else {
                EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0u);
            }
        }
    }
}

/**
 * @tc.name: RegisterDaemon_InvalidIdentity_001
 * @tc.desc: Verify invalid identity is rejected before contacting external services.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, RegisterDaemon_InvalidIdentity_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.appIndex = -1;
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
}

/**
 * @tc.name: UnregisterDaemon_InvalidIdentity_001
 * @tc.desc: Verify invalid identity is rejected before contacting external services.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, UnregisterDaemon_InvalidIdentity_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_->UnregisterDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.appIndex = -1;
    EXPECT_EQ(manager_->UnregisterDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
}

/**
 * @tc.name: StartDaemon_InvalidIdentity_001
 * @tc.desc: Verify invalid identity is rejected before contacting external services.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartDaemon_InvalidIdentity_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_->StartDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.appIndex = -1;
    EXPECT_EQ(manager_->StartDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
}

/**
 * @tc.name: StopDaemon_InvalidIdentity_001
 * @tc.desc: Verify invalid identity is rejected before contacting external services.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StopDaemon_InvalidIdentity_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    EXPECT_EQ(manager_->StopDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.appIndex = -1;
    EXPECT_EQ(manager_->StopDaemon(descriptor, 20000000), ERR_INVALID_VALUE);
}

/**
 * @tc.name: GetAllRegisteredInformation_IAM_001
 * @tc.desc: Verify IAM success clears stale output and IAM failure is propagated.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, GetAllRegisteredInformation_IAM_001, TestSize.Level1)
{
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    std::vector<AbilityRuntime::LaunchServiceInformation> output(1);
    EXPECT_EQ(manager_->GetAllRegisteredInformation(output, 100, 100), ERR_OK);
    EXPECT_TRUE(output.empty());
    EXPECT_EQ(launchServiceMock.listCalls, 1);
    launchServiceMock.result = UserIam::UserAuth::GENERAL_ERROR;
    EXPECT_EQ(manager_->GetAllRegisteredInformation(output, 100, 100), AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(launchServiceMock.listCalls, 2);
}

/**
 * @tc.name: SpawnDaemonProcess_NoOwner_001
 * @tc.desc: Verify unavailable owner resets outputs and prevents spawn.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, SpawnDaemonProcess_NoOwner_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    int32_t pid = 123;
    int32_t uid = 456;
    EXPECT_EQ(manager_->SpawnDaemonProcess(descriptor, pid, uid, LaunchServiceType::DAEMON),
        AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(pid, 0);
    EXPECT_EQ(uid, -1);
    EXPECT_EQ(manager_->GetTaskHandler(), nullptr);
}

/**
 * @tc.name: LaunchServiceKey_Identity_001
 * @tc.desc: Verify equality includes all identity fields and equal keys have equal hashes.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, LaunchServiceKey_Identity_001, TestSize.Level1)
{
    auto other = key_;
    LaunchServiceKey::Hash hash;
    EXPECT_TRUE(key_ == other);
    EXPECT_EQ(hash(key_), hash(other));
    other.bundleName += "other";
    EXPECT_FALSE(key_ == other);
    other = key_; other.moduleName += "other";
    EXPECT_FALSE(key_ == other);
    other = key_; other.serviceName += "other";
    EXPECT_FALSE(key_ == other);
    other = key_; ++other.userId;
    EXPECT_FALSE(key_ == other);
    other = key_; ++other.appIndex;
    EXPECT_FALSE(key_ == other);
}

/**
 * @tc.name: CreateLaunchServicesEnabledCompletion_Error_001
 * @tc.desc: Verify approval rejection and transport errors are mapped without changing process state.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, CreateLaunchServicesEnabledCompletion_Error_001, TestSize.Level1)
{
    int received = 0;
    int calls = 0;
    auto completion = manager_->CreateLaunchServicesEnabledCompletion(key_.bundleName, 100, 0, true,
        [&received, &calls](int value) { received = value; ++calls; });
    completion(UserIam::UserAuth::AUTH_TOKEN_CHECK_FAILED);
    EXPECT_EQ(received, AAFwk::ERR_LAUNCH_SERVICE_APPROVAL_REJECTED);
    completion(UserIam::UserAuth::CANCELED);
    EXPECT_EQ(received, AAFwk::ERR_LAUNCH_SERVICE_APPROVAL_REJECTED);
    completion(UserIam::UserAuth::GENERAL_ERROR);
    EXPECT_EQ(received, AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(calls, 3);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: StartLaunchServices_EmptyIAM_001
 * @tc.desc: Verify empty and failed IAM queries do not create runtime records.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartLaunchServices_EmptyIAM_001, TestSize.Level1)
{
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    manager_->StartLaunchServices(key_.bundleName, 100, 0, false, LaunchServiceType::DAEMON);
    EXPECT_EQ(launchServiceMock.listCalls, 1);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
    launchServiceMock.result = UserIam::UserAuth::GENERAL_ERROR;
    manager_->StartLaunchServices(key_.bundleName, 100, 0, false, LaunchServiceType::DAEMON);
    EXPECT_EQ(launchServiceMock.listCalls, 2);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}


/**
 * @tc.name: RegisterDaemon_IAM_001
 * @tc.desc: Verify registration success, duplicate registration, and IAM failure mapping.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, RegisterDaemon_IAM_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000001), ERR_OK);
    launchServiceMock.result = UserIam::UserAuth::REPLICATE_REGISTER;
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED);
    launchServiceMock.result = UserIam::UserAuth::GENERAL_ERROR;
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000001), AAFwk::INNER_ERR);
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000002), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    LaunchServiceBundleMock::Instance().services.launchServices.clear();
    EXPECT_EQ(manager_->RegisterDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}

/**
 * @tc.name: UnregisterDaemon_IAM_001
 * @tc.desc: Successful unregistration removes runtime state; IAM rejection preserves it.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, UnregisterDaemon_IAM_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    manager_->launchServiceRuntimeRecords_[key_].uid = 20000001;
    launchServiceMock.result = UserIam::UserAuth::NOT_ENROLLED;
    EXPECT_EQ(manager_->UnregisterDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_NOT_REGISTERED);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1);
    launchServiceMock.result = UserIam::UserAuth::SUCCESS;
    EXPECT_EQ(manager_->UnregisterDaemon(descriptor, 20000001), ERR_OK);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
    EXPECT_EQ(launchServiceMock.unregisterCalls, 2);
}

/**
 * @tc.name: StartStopDaemon_Developer_001
 * @tc.desc: Mismatched developers cannot start or stop another application service.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartStopDaemon_Developer_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto &bundle = LaunchServiceBundleMock::Instance();
    bundle.developerId = "other";
    EXPECT_EQ(manager_->StartDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    bundle.provisionResult = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_->StopDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    bundle.Reset();
    EXPECT_EQ(manager_->StartDaemon(descriptor, 20000001), AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(manager_->StopDaemon(descriptor, 20000001), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
}

/**
 * @tc.name: StartLaunchServiceLocked_IAM_001
 * @tc.desc: Missing, disabled, forbidden, and upgrading registrations cannot start.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartLaunchServiceLocked_IAM_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    auto manager = std::make_shared<LaunchServiceManager>(inner);
    LaunchService service;
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), AAFwk::ERR_LAUNCH_SERVICE_NOT_REGISTERED);
    UserIam::UserAuth::LaunchServiceFlatInfo record;
    record.uid = 20000001;
    record.serviceKey = {key_.serviceName, key_.moduleName};
    record.activeState = UserIam::UserAuth::LaunchServiceState::DEACTIVATE;
    launchServiceMock.records = {record};
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), AAFwk::ERR_LAUNCH_SERVICE_DISABLED);
    launchServiceMock.records[0].activeState = UserIam::UserAuth::LaunchServiceState::ACTIVATE;
    launchServiceMock.records[0].isForbidden = true;
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), AAFwk::ERR_LAUNCH_SERVICE_DISABLED);
    launchServiceMock.records[0].isForbidden = false;
    manager->upgradingLaunchServiceKeys_[record.uid] = {key_};
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), AAFwk::ERR_UNINSTALLING_OR_UPGRADING_APP);
}

/**
 * @tc.name: StartLaunchServiceLocked_WatchedProcess_001
 * @tc.desc: A live watcher with a matching pidfd preserves the running record without respawning.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartLaunchServiceLocked_WatchedProcess_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    auto manager = std::make_shared<LaunchServiceManager>(inner);
    UserIam::UserAuth::LaunchServiceFlatInfo registration;
    registration.uid = 20000001;
    registration.serviceKey = {key_.serviceName, key_.moduleName};
    registration.activeState = UserIam::UserAuth::LaunchServiceState::ACTIVATE;
    UserIam::UserAuth::LaunchServiceIAMMock::Instance().records = {registration};
    const pid_t pid = getpid();
    auto &pidfdManager = AppPidFdManager::GetInstance();
    ASSERT_EQ(pidfdManager.pidfdMap_.count(pid), 0u);
    const int fd = pidfdManager.OpenPidFd(pid, 0);
    ASSERT_GE(fd, 0);
    // Do not register with the poller: this test owns and closes the descriptor.
    pidfdManager.pidfdMap_.emplace(pid, AppPidFdManager::PidFdEntry{fd, pid});
    LaunchService service;
    auto &record = manager->launchServiceRuntimeRecords_[key_];
    record.pid = pid;
    record.pidfd = fd;
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), ERR_OK);
    EXPECT_EQ(manager->launchServiceRuntimeRecords_.count(key_), 1u);
    if (manager->launchServiceRuntimeRecords_.count(key_) != 0) {
        EXPECT_EQ(manager->launchServiceRuntimeRecords_.at(key_).pid, pid);
    }
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), ERR_OK);
    EXPECT_EQ(manager->launchServiceRuntimeRecords_.count(key_), 1u);
    if (manager->launchServiceRuntimeRecords_.count(key_) != 0) {
        EXPECT_EQ(manager->launchServiceRuntimeRecords_.at(key_).pid, pid);
    }
    pidfdManager.pidfdMap_.erase(pid);
    EXPECT_EQ(close(fd), 0);
    // Missing bundle makes a new spawn fail deterministically, without spawning a real process.
    EXPECT_EQ(manager->StartLaunchServiceLocked(key_, service), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    EXPECT_TRUE(manager->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: GetInformation_IAM_001
 * @tc.desc: Query maps IAM states and returns runtime PID without losing descriptor.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, GetInformation_IAM_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    descriptor.bundleName = key_.bundleName;
    descriptor.moduleName = key_.moduleName;
    descriptor.serviceName = key_.serviceName;
    descriptor.userId = 100;
    AbilityRuntime::LaunchServiceInformation information;
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    EXPECT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001), ERR_OK);
    EXPECT_EQ(information.state, AbilityRuntime::LaunchServiceState::NOT_REGISTERED);
    UserIam::UserAuth::LaunchServiceFlatInfo record;
    record.uid = 20000001;
    record.serviceKey = {key_.serviceName, key_.moduleName};
    record.activeState = UserIam::UserAuth::LaunchServiceState::ACTIVATE;
    launchServiceMock.records = {record};
    manager_->launchServiceRuntimeRecords_[key_].pid = 123;
    EXPECT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001), ERR_OK);
    EXPECT_EQ(information.state, AbilityRuntime::LaunchServiceState::ENABLED);
    EXPECT_EQ(information.pid, 123);
    descriptor.userId = -1;
    ASSERT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001), ERR_OK);
    EXPECT_EQ(information.descriptor.userId, key_.userId);
    EXPECT_EQ(information.pid, 123);
    EXPECT_EQ(descriptor.userId, -1);
    launchServiceMock.records[0].activeState = UserIam::UserAuth::LaunchServiceState::DEACTIVATE;
    EXPECT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001), ERR_OK);
    EXPECT_EQ(information.state, AbilityRuntime::LaunchServiceState::DISABLED);
    launchServiceMock.result = UserIam::UserAuth::GENERAL_ERROR;
    EXPECT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001),
        AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    LaunchServiceBundleMock::Instance().result = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_->GetLaunchServiceInformation(descriptor, information, 20000001),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}

/**
 * @tc.name: SetEnabled_WaitsForIAM_001
 * @tc.desc: Missing token keeps completion pending; IAM rejection completes exactly once.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, SetEnabled_WaitsForIAM_001, TestSize.Level1)
{
    auto calls = std::make_shared<int32_t>(0);
    auto result = std::make_shared<int32_t>(ERR_OK);
    manager_->SetLaunchServicesEnabled(key_.bundleName, 100, 0, {}, true, 20000001,
        [calls, result](int32_t value) { ++*calls; *result = value; });
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    ASSERT_NE(launchServiceMock.pending, nullptr);
    EXPECT_EQ(*calls, 0);
    EXPECT_TRUE(launchServiceMock.lastToken.empty());
    EXPECT_EQ(launchServiceMock.lastUid, 20000001);
    EXPECT_EQ(launchServiceMock.lastState, UserIam::UserAuth::LaunchServiceState::ACTIVATE);
    launchServiceMock.pending->OnResult(UserIam::UserAuth::CANCELED);
    EXPECT_EQ(*calls, 1);
    EXPECT_EQ(*result, AAFwk::ERR_LAUNCH_SERVICE_APPROVAL_REJECTED);
    launchServiceMock.pending->OnResult(UserIam::UserAuth::SUCCESS);
    launchServiceMock.pending.reset();
    EXPECT_EQ(*calls, 1);
}

HWTEST_F(LaunchServiceManagerTest, UsesLaunchServiceTaskHandler, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    auto generalHandler = AAFwk::TaskHandlerWrap::CreateConcurrentQueueHandler("launch_general_test", 1);
    auto launchHandler = AAFwk::TaskHandlerWrap::CreateConcurrentQueueHandler("launch_dedicated_test", 1);
    ASSERT_NE(generalHandler, nullptr);
    ASSERT_NE(launchHandler, nullptr);
    inner->SetTaskHandler(generalHandler);
    manager_ = inner->GetLaunchServiceManager();
    EXPECT_EQ(manager_->GetTaskHandler(), nullptr);
    inner->SetLaunchServiceTaskHandler(launchHandler);
    EXPECT_EQ(manager_->GetTaskHandler(), launchHandler);
    EXPECT_NE(manager_->GetTaskHandler(), generalHandler);
    inner->SetLaunchServiceTaskHandler(nullptr);
    EXPECT_EQ(manager_->GetTaskHandler(), nullptr);
    inner->SetLaunchServiceTaskHandler(launchHandler);
    launchHandler.reset();
    EXPECT_EQ(manager_->GetTaskHandler(), nullptr);
}

/**
 * @tc.name: SetEnabled_Success_001
 * @tc.desc: Successful IAM callback completes asynchronous enable and disable operations.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, SetEnabled_Success_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    inner->SetTaskHandler(AAFwk::TaskHandlerWrap::CreateConcurrentQueueHandler(
        "launch_service_test_queue", 1, AAFwk::TaskQoS::USER_INTERACTIVE));
    ASSERT_NE(inner->GetTaskHandler(), nullptr);
    inner->SetLaunchServiceTaskHandler(inner->GetTaskHandler());
    manager_ = inner->GetLaunchServiceManager();
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    for (bool enabled : {true, false}) {
        auto promise = std::make_shared<std::promise<int32_t>>();
        auto future = promise->get_future();
        manager_->SetLaunchServicesEnabled(key_.bundleName, 100, 0, {1}, enabled, 20000001,
            [promise](int32_t result) { promise->set_value(result); });
        ASSERT_NE(launchServiceMock.pending, nullptr);
        EXPECT_EQ(launchServiceMock.lastToken, std::vector<uint8_t>({1}));
        EXPECT_EQ(launchServiceMock.lastState, enabled ? UserIam::UserAuth::LaunchServiceState::ACTIVATE :
            UserIam::UserAuth::LaunchServiceState::DEACTIVATE);
        EXPECT_EQ(future.wait_for(std::chrono::milliseconds(0)), std::future_status::timeout);
        launchServiceMock.pending->OnResult(UserIam::UserAuth::SUCCESS);
        ASSERT_EQ(future.wait_for(std::chrono::seconds(3)), std::future_status::ready);
        EXPECT_EQ(future.get(), ERR_OK);
        launchServiceMock.pending.reset();
    }
}

/**
 * @tc.name: SetEnabled_MissingBundle_001
 * @tc.desc: Missing bundle reports target error without starting IAM approval.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, SetEnabled_MissingBundle_001, TestSize.Level1)
{
    LaunchServiceBundleMock::Instance().uid = -1;
    int32_t calls = 0;
    int32_t result = ERR_OK;
    manager_->SetLaunchServicesEnabled(key_.bundleName, 100, 0, {}, true, 20000001,
        [&calls, &result](int32_t value) { ++calls; result = value; });
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(result, AAFwk::ERR_TARGET_BUNDLE_NOT_EXIST);
    EXPECT_EQ(UserIam::UserAuth::LaunchServiceIAMMock::Instance().pending, nullptr);
}

/**
 * @tc.name: CleanupByUid_001
 * @tc.desc: UID cleanup preserves unrelated apps and rejects invalid UID.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, CleanupByUid_001, TestSize.Level1)
{
    manager_->launchServiceRuntimeRecords_[key_].uid = 20000001;
    auto other = key_;
    other.appIndex = 1;
    manager_->launchServiceRuntimeRecords_[other].uid = 20000002;
    manager_->CleanupLaunchServicesByUid(-1);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.size(), 2);
    manager_->UnregisterLaunchServicesByUid(20000001);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(other), 1);
    EXPECT_EQ(UserIam::UserAuth::LaunchServiceIAMMock::Instance().unregisterCalls, 1);
}

/**
 * @tc.name: UnregisterRemovedLaunchService_001
 * @tc.desc: Removed declaration cleanup is skipped on IAM failure and performed on success.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, UnregisterRemovedLaunchService_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    manager_->launchServiceRuntimeRecords_[key_].uid = 20000001;
    launchServiceMock.result = UserIam::UserAuth::GENERAL_ERROR;
    manager_->UnregisterRemovedLaunchService(descriptor, 20000001);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1);
    launchServiceMock.result = UserIam::UserAuth::SUCCESS;
    manager_->UnregisterRemovedLaunchService(descriptor, 20000001);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
}

/**
 * @tc.name: UpgradeTracking_001
 * @tc.desc: Upgrade defers IAM unregistration; completion clears the pending UID entry.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, UpgradeTracking_001, TestSize.Level1)
{
    manager_->launchServiceRuntimeRecords_[key_].uid = 20000001;
    manager_->HandleLaunchServiceUninstallOrUpgrade(key_.bundleName, 20000001, true);
    EXPECT_EQ(manager_->upgradingLaunchServiceKeys_.count(20000001), 1);
    EXPECT_EQ(UserIam::UserAuth::LaunchServiceIAMMock::Instance().unregisterCalls, 0);
    manager_->HandleLaunchServiceUpgradeEnd(20000001);
    EXPECT_EQ(manager_->upgradingLaunchServiceKeys_.count(20000001), 0);
    manager_->HandleLaunchServiceUninstallOrUpgrade(key_.bundleName, 20000001, false);
    EXPECT_EQ(UserIam::UserAuth::LaunchServiceIAMMock::Instance().unregisterCalls, 1);
}

/**
 * @tc.name: StartDaemonProcess_001
 * @tc.desc: AppSpawn failures reset PID; positive PID is required for success.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, StartDaemonProcess_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    inner->remoteClientManager_ = std::make_shared<RemoteClientManager>();
    auto spawn = std::make_shared<ControlledDaemonSpawnClient>();
    inner->remoteClientManager_->SetSpawnClient(spawn);
    AppSpawnStartMsg message {};
    int32_t pid = 0;
    EXPECT_EQ(manager_->StartDaemonProcess(inner, message, pid), ERR_OK);
    EXPECT_EQ(pid, 123);
    spawn->outputPid = 0;
    EXPECT_EQ(manager_->StartDaemonProcess(inner, message, pid), AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(pid, 0);
    spawn->outputPid = 123;
    spawn->result = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_->StartDaemonProcess(inner, message, pid), ERR_INVALID_VALUE);
    EXPECT_EQ(pid, 0);
}

/**
 * @tc.name: SpawnDaemonProcess_MissingBundle_001
 * @tc.desc: Missing bundle rejects spawn and resets PID and UID.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, SpawnDaemonProcess_MissingBundle_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    auto manager = std::make_shared<LaunchServiceManager>(inner);
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    int32_t pid = 123;
    int32_t uid = 20000001;
    EXPECT_EQ(manager->SpawnDaemonProcess(descriptor, pid, uid, LaunchServiceType::DAEMON),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    EXPECT_EQ(pid, 0);
    EXPECT_EQ(uid, -1);
}

/**
 * @tc.name: ObserverForwarding_001
 * @tc.desc: Duplicate registration delivers once and a single unregister stops manager notifications.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ObserverForwarding_001, TestSize.Level1)
{
    auto observer = sptr<ManagerRecordingObserver>::MakeSptr();
    ASSERT_EQ(manager_->RegisterLaunchServiceObserver(observer, 20000001), ERR_OK);
    ASSERT_EQ(manager_->RegisterLaunchServiceObserver(observer, 20000001), ERR_OK);
    AbilityRuntime::LaunchServiceDescriptor descriptor {key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    manager_->NotifyLaunchServiceStateChanged(descriptor, AbilityRuntime::LaunchServiceState::ENABLED);
    LaunchServiceManager::LaunchServiceRuntimeRecord notifyRecord;
    notifyRecord.pid = 123;
    manager_->NotifyLaunchServiceProcessStateChanged(key_, 123,
        AbilityRuntime::LaunchServiceProcessState::CREATED, notifyRecord);
    EXPECT_EQ(observer->statusCalls, 1);
    EXPECT_EQ(observer->status.descriptor.bundleName, key_.bundleName);
    EXPECT_EQ(observer->processCalls, 1);
    EXPECT_EQ(observer->process.pid, 123);
    EXPECT_EQ(manager_->UnregisterLaunchServiceObserver(observer), ERR_OK);
    manager_->NotifyLaunchServiceStateChanged(descriptor, AbilityRuntime::LaunchServiceState::DISABLED);
    EXPECT_EQ(observer->statusCalls, 1);
}

/**
 * @tc.name: GetAllRegisteredInformation_Records_001
 * @tc.desc: Convert matching IAM records, filter missing declarations and merge runtime PID.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, GetAllRegisteredInformation_Records_001, TestSize.Level1)
{
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    UserIam::UserAuth::LaunchServiceFlatInfo record;
    record.uid = 20000001;
    record.bundleInfo.ownerBundleName = key_.bundleName;
    record.bundleInfo.appIndex = 0;
    record.serviceKey = {key_.serviceName, key_.moduleName};
    record.activeState = UserIam::UserAuth::LaunchServiceState::ACTIVATE;
    launchServiceMock.records = {record};
    manager_->launchServiceRuntimeRecords_[key_].pid = 123;
    std::vector<AbilityRuntime::LaunchServiceInformation> information;
    ASSERT_EQ(manager_->GetAllRegisteredInformation(information, 100, 100), ERR_OK);
    ASSERT_EQ(information.size(), 1);
    EXPECT_EQ(information[0].pid, 123);
    EXPECT_EQ(information[0].state, AbilityRuntime::LaunchServiceState::ENABLED);
    EXPECT_EQ(information[0].descriptor.bundleName, key_.bundleName);
    LaunchServiceBundleMock::Instance().services.launchServices.clear();
    EXPECT_EQ(manager_->GetAllRegisteredInformation(information, 100, 100), ERR_OK);
    EXPECT_TRUE(information.empty());
}

/**
 * @tc.name: PrepareDaemonStartMsg_001
 * @tc.desc: Preserve application identity and data groups when shared-bundle lookup succeeds or fails.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, PrepareDaemonStartMsg_001, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    inner->remoteClientManager_.reset();
    auto helper = DelayedSingleton<BundleMgrHelper>::GetInstance();
    BundleInfo bundle;
    bundle.name = key_.bundleName;
    bundle.uid = 20000001;
    bundle.gid = 20000002;
    bundle.applicationInfo.appSignType = "enterprise";
    bundle.reqPermissions = {"ohos.permission.PROTECT_SCREEN_LOCK_DATA"};
    AppSpawnStartMsg message {};
    manager_->PrepareDaemonStartMsg(inner, helper, bundle, message);
    EXPECT_EQ(message.uid, bundle.uid);
    EXPECT_EQ(message.gid, bundle.gid);
    EXPECT_EQ(message.appSignType, "enterprise");
    EXPECT_EQ(message.hspList.size(), 1);
    ASSERT_EQ(message.dataGroupInfoList.size(), 1);
    EXPECT_EQ(message.dataGroupInfoList[0].gid, 123);
    EXPECT_TRUE(message.isScreenLockDataProtect);
    LaunchServiceBundleMock::Instance().hspResult = ERR_INVALID_VALUE;
    AppSpawnStartMsg failedHsp {};
    bundle.reqPermissions.clear();
    manager_->PrepareDaemonStartMsg(inner, helper, bundle, failedHsp);
    EXPECT_TRUE(failedHsp.hspList.empty());
    EXPECT_EQ(failedHsp.dataGroupInfoList.size(), 1);
    EXPECT_FALSE(failedHsp.isScreenLockDataProtect);
}

/**
 * @tc.name: CleanupRemovedLaunchServices_001
 * @tc.desc: Unregister only IAM records no longer declared by the updated bundle.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, CleanupRemovedLaunchServices_001, TestSize.Level1)
{
    auto &bundle = LaunchServiceBundleMock::Instance();
    bundle.bundleAvailable = true;
    auto &launchServiceMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    UserIam::UserAuth::LaunchServiceFlatInfo record;
    record.uid = 20000001;
    record.bundleInfo.ownerBundleName = key_.bundleName;
    record.serviceKey = {key_.serviceName, key_.moduleName};
    record.serviceInfo.serviceType = UserIam::UserAuth::LaunchServiceType::PRIVILEGED_DAEMON;
    launchServiceMock.records = {record};
    HapModuleInfo module;
    module.moduleName = key_.moduleName;
    module.launchServices = bundle.services.launchServices;
    bundle.bundle.hapModuleInfos = {module};
    manager_->CleanupRemovedLaunchServices(record.uid);
    EXPECT_EQ(launchServiceMock.unregisterCalls, 0);
    bundle.bundle.hapModuleInfos.clear();
    manager_->launchServiceRuntimeRecords_[key_].uid = record.uid;
    manager_->CleanupRemovedLaunchServices(record.uid);
    EXPECT_EQ(launchServiceMock.unregisterCalls, 1);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 0);
}

/**
 * @tc.name: RestartLaunchService_IndependentHandles
 * @tc.desc: Services whose names formerly collided can cancel their delayed restarts independently.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, RestartLaunchService_IndependentHandles, TestSize.Level1)
{
    auto inner = std::make_shared<AppMgrServiceInner>();
    auto handler = AAFwk::TaskHandlerWrap::CreateQueueHandler("launch_restart_test");
    inner->SetLaunchServiceTaskHandler(handler);
    auto manager = std::make_shared<LaunchServiceManager>(inner);
    LaunchServiceKey first{key_.bundleName, "a_b", "c", 100, 0};
    LaunchServiceKey second{key_.bundleName, "a", "b_c", 100, 0};
    auto &records = manager->launchServiceRuntimeRecords_;
    int32_t pid = 1000;
    for (const auto &key : {first, second}) {
        auto &record = records[key];
        record.service.keepAlive = true;
        record.restartCount = 3;
        record.pid = ++pid;
        manager->HandleLaunchServiceProcessDied(pid);
    }
    auto firstTask = records.at(first).restartTask;
    auto secondTask = records.at(second).restartTask;
    ASSERT_TRUE(firstTask && *firstTask);
    ASSERT_TRUE(secondTask && *secondTask);
    EXPECT_FALSE(firstTask->IsSame(*secondTask));
    EXPECT_EQ(manager->StopLaunchService(first, -1, false), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
    EXPECT_FALSE(firstTask->Cancel());
    EXPECT_TRUE(secondTask->Cancel());
}

/**
 * @tc.name: RestartLaunchService_001
 * @tc.desc: Missing records, running PID, and disabled keepalive do not trigger a restart.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, RestartLaunchService_001, TestSize.Level1)
{
    auto task = std::make_shared<AAFwk::TaskHandle>();
    manager_->StartLaunchServiceLocked(key_, {}, task);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
    auto &record = manager_->launchServiceRuntimeRecords_[key_];
    record.restartTask = task;
    record.pid = 123;
    record.service.keepAlive = true;
    manager_->StartLaunchServiceLocked(key_, {}, task);
    EXPECT_EQ(record.pid, 123);
    record.pid = 0;
    record.service.keepAlive = false;
    manager_->StartLaunchServiceLocked(key_, {}, task);
    EXPECT_EQ(record.pid, 0);
    EXPECT_EQ(record.restartCount, 0);
    record.service.keepAlive = true;
    record.stopping = true;
    manager_->StartLaunchServiceLocked(key_, {}, task);
    record.stopping = false;
    record.restartTask = std::make_shared<AAFwk::TaskHandle>();
    EXPECT_EQ(manager_->StartLaunchServiceLocked(key_, {}, task), ERR_OK);
    EXPECT_NE(record.restartTask, task);
    EXPECT_TRUE(record.service.keepAlive);
    EXPECT_EQ(record.restartCount, 0);
}
namespace {
// Client callback remote used by the connect flows (a bare IPC stub is enough).
class ManagerConnectCallbackMock : public IPCObjectStub {
public:
    ManagerConnectCallbackMock() = default;
    ~ManagerConnectCallbackMock() override = default;
};
} // namespace

/**
 * @tc.name: ConnectLaunchService_InvalidIdentity_001
 * @tc.desc: An invalid identity or a null callback is rejected before external services.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_InvalidIdentity_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor;
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999), ERR_INVALID_VALUE);
    descriptor.bundleName = "com.example.daemon";
    descriptor.moduleName = "entry";
    descriptor.serviceName = "worker";
    descriptor.appIndex = -1;
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999), ERR_INVALID_VALUE);
    descriptor.appIndex = 0;
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, nullptr, 20000000, 9999), ERR_INVALID_VALUE);
}

/**
 * @tc.name: ConnectLaunchService_DeclarationFailed_001
 * @tc.desc: A failing or empty daemon declaration reports NOT_FOUND.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_DeclarationFailed_001, TestSize.Level1)
{
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    bundleMock.result = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    bundleMock.result = ERR_OK;
    bundleMock.services.launchServices.clear();
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}

/**
 * @tc.name: ConnectLaunchService_DeveloperMismatch_001
 * @tc.desc: A developer mismatch between caller and daemon reports NOT_FOUND.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_DeveloperMismatch_001, TestSize.Level1)
{
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices[0].provideIpcService = true;
    bundleMock.developerId = "other-developer";
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    // A failed provision query is also reported as NOT_FOUND.
    bundleMock.provisionResult = ERR_INVALID_VALUE;
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
}

/**
 * @tc.name: ConnectLaunchService_IpcNotProvided_001
 * @tc.desc: A daemon that does not declare provideIpcService is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_IpcNotProvided_001, TestSize.Level1)
{
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ERR_LAUNCH_SERVICE_IPC_NOT_PROVIDED);
}

/**
 * @tc.name: ConnectLaunchService_StartFailed_001
 * @tc.desc: A declaration without a live daemon process propagates the start failure.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_StartFailed_001, TestSize.Level1)
{
    LaunchServiceBundleMock::Instance().services.launchServices[0].provideIpcService = true;
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999),
        AAFwk::ABILITY_SERVICE_NOT_CONNECTED);
    auto &connectManager = LaunchServiceConnectManager::GetInstance();
    std::lock_guard<std::mutex> lock(connectManager.mutex_);
    EXPECT_TRUE(connectManager.serviceRecords_.empty());
}

/**
 * @tc.name: ConnectLaunchService_Running_001
 * @tc.desc: A connect against a live daemon registers the connection without respawning.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, ConnectLaunchService_Running_001, TestSize.Level1)
{
    LaunchServiceBundleMock::Instance().services.launchServices[0].provideIpcService = true;
    const pid_t pid = getpid();
    ASSERT_TRUE(AppPidFdManager::GetInstance().AddWatcher(pid, PidFdType::LAUNCH_SERVICE));
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = pid;
    record.pidfd = AppPidFdManager::GetInstance().GetWatchedPidFdUnsafe(pid);
    record.service.keepAlive = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->ConnectLaunchService(descriptor, callback, 20000000, 9999), ERR_OK);
    {
        auto &connectManager = LaunchServiceConnectManager::GetInstance();
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        ASSERT_EQ(connectManager.serviceRecords_.count(key_), 1u);
        const auto &serviceRecord = connectManager.serviceRecords_.at(key_);
        EXPECT_EQ(serviceRecord.connections.size(), 1u);
        EXPECT_EQ(serviceRecord.connections.front().callback.GetRefPtr(), callback.GetRefPtr());
        EXPECT_EQ(serviceRecord.connections.front().state, LaunchServiceConnectState::CONNECTING);
        EXPECT_EQ(serviceRecord.scheduler, nullptr);
    }
    manager_->launchServiceRuntimeRecords_.erase(key_);
    AppPidFdManager::GetInstance().OnPidfdFired(pid, PidFdType::LAUNCH_SERVICE);
    auto &connectManager = LaunchServiceConnectManager::GetInstance();
    std::lock_guard<std::mutex> lock(connectManager.mutex_);
    connectManager.serviceRecords_.clear();
}

/**
 * @tc.name: PublishLaunchService_Guards_001
 * @tc.desc: A null scheduler, a missing record or a non-IPC service is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, PublishLaunchService_Guards_001, TestSize.Level1)
{
    auto scheduler = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    EXPECT_EQ(manager_->PublishLaunchService(nullptr, 123), ERR_INVALID_VALUE);
    EXPECT_EQ(manager_->PublishLaunchService(scheduler, 123), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.provideIpcService = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    EXPECT_EQ(manager_->PublishLaunchService(scheduler, 123), AAFwk::ERR_LAUNCH_SERVICE_IPC_NOT_PROVIDED);
}

/**
 * @tc.name: PublishLaunchService_Success_001
 * @tc.desc: Publishing registers the scheduler for the running daemon and rejects duplicates.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, PublishLaunchService_Success_001, TestSize.Level1)
{
    auto scheduler = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(scheduler, nullptr);
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.provideIpcService = true;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    EXPECT_EQ(manager_->PublishLaunchService(scheduler, 123), ERR_OK);
    {
        auto &connectManager = LaunchServiceConnectManager::GetInstance();
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        ASSERT_EQ(connectManager.serviceRecords_.count(key_), 1u);
        EXPECT_EQ(connectManager.serviceRecords_.at(key_).scheduler.GetRefPtr(), scheduler.GetRefPtr());
    }
    EXPECT_EQ(manager_->PublishLaunchService(scheduler, 123), AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED);
    auto &connectManager = LaunchServiceConnectManager::GetInstance();
    std::lock_guard<std::mutex> lock(connectManager.mutex_);
    connectManager.serviceRecords_.clear();
}

/**
 * @tc.name: OnLaunchServiceStubReady_001
 * @tc.desc: Stub notifications report NOT_RUNNING without a record and connect waiting clients.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, OnLaunchServiceStubReady_001, TestSize.Level1)
{
    auto stub = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(stub, nullptr);
    EXPECT_EQ(manager_->OnLaunchServiceStubReady(stub, 123), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);

    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.provideIpcService = true;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    auto &connectManager = LaunchServiceConnectManager::GetInstance();
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    LaunchServiceConnectionInfo info;
    ASSERT_EQ(connectManager.Connect(key_, descriptor, callback, info), ERR_OK);
    EXPECT_EQ(manager_->OnLaunchServiceStubReady(stub, 123), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        EXPECT_EQ(connectManager.serviceRecords_.at(key_).stub.GetRefPtr(), stub.GetRefPtr());
    }

    // A null-stub rejection is forwarded to the connect manager and fails the waiting
    // connections with NOT_FOUND instead of leaving them for the connect timeout.
    LaunchServiceKey rejectKey{key_.bundleName, key_.moduleName, "reject", 100, 0};
    LaunchServiceManager::LaunchServiceRuntimeRecord rejectRecord;
    rejectRecord.pid = 456;
    rejectRecord.service.provideIpcService = true;
    manager_->launchServiceRuntimeRecords_[rejectKey] = rejectRecord;
    AbilityRuntime::LaunchServiceDescriptor rejectDescriptor{key_.bundleName, key_.moduleName, "reject", 100, 0};
    auto waiting = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(waiting, nullptr);
    LaunchServiceConnectionInfo waitingInfo;
    ASSERT_EQ(connectManager.Connect(rejectKey, rejectDescriptor, waiting, waitingInfo), ERR_OK);
    EXPECT_EQ(manager_->OnLaunchServiceStubReady(nullptr, 456), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    {
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        EXPECT_TRUE(connectManager.serviceRecords_.at(rejectKey).connections.empty());
    }
    std::lock_guard<std::mutex> lock(connectManager.mutex_);
    connectManager.serviceRecords_.clear();
}

/**
 * @tc.name: DisconnectLaunchService_001
 * @tc.desc: Disconnect forwards to the connection manager.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, DisconnectLaunchService_001, TestSize.Level1)
{
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    EXPECT_EQ(manager_->DisconnectLaunchService(callback, 20000000, 0), AAFwk::CONNECTION_NOT_EXIST);
}

/**
 * @tc.name: HandleLaunchServiceProcessDied_RemovesConnections_001
 * @tc.desc: A dead daemon tears down the connection state of its service.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceManagerTest, HandleLaunchServiceProcessDied_RemovesConnections_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord record;
    record.pid = 123;
    record.service.keepAlive = false;
    manager_->launchServiceRuntimeRecords_[key_] = record;
    auto &connectManager = LaunchServiceConnectManager::GetInstance();
    AbilityRuntime::LaunchServiceDescriptor descriptor{key_.bundleName, key_.moduleName, key_.serviceName, 100, 0};
    auto callback = sptr<ManagerConnectCallbackMock>::MakeSptr();
    ASSERT_NE(callback, nullptr);
    LaunchServiceConnectionInfo info;
    ASSERT_EQ(connectManager.Connect(key_, descriptor, callback, info), ERR_OK);
    {
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        EXPECT_EQ(connectManager.serviceRecords_.count(key_), 1u);
    }
    manager_->HandleLaunchServiceProcessDied(123);
    {
        std::lock_guard<std::mutex> lock(connectManager.mutex_);
        EXPECT_EQ(connectManager.serviceRecords_.count(key_), 0u);
    }
}
} // namespace AppExecFwk
} // namespace OHOS
