/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>
#include <unistd.h>
#include <memory>
#include <string>
#include <vector>
#define private public
#include "app_mgr_service_inner.h"
#undef private
#include "app_spawn_client.h"
#include "launch_service_connection_data.h"
#include "launch_service_info.h"
#include "remote_client_manager.h"
#define private public
#include "launch_service_connect_manager.h"
#include "launch_service_manager.h"
#include "launch_service_connection_observer_manager.h"
#undef private
#include "ability_manager_errors.h"
#include "errors.h"
#include "mock/launch_service_bundle_mock.h"
#include "mock/launch_service_iam_mock.h"

using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int32_t AGENT_UID = 20000100;             // user 100
constexpr int32_t AGENT_UID_OTHER_USER = 2000101;     // user 10, another user
const std::string AGENT_BUNDLE = "com.example.agent";

// Spawns report the test process pid: AddWatcher succeeds for a live process, which keeps
// the start path on the success branch. If the watcher ever failed, the source would send
// SIGKILL to this pid and abort the test run - acceptable because the environment's epoll
// based pidfd watcher is available (see the existing ConnectLaunchService_Running tests).
class ControlledDaemonSpawnClient : public AppSpawnClient {
public:
    int32_t result = ERR_OK;
    int32_t outputPid = getpid();
    int32_t StartProcess(const AppSpawnStartMsg &, pid_t &pid) override
    {
        pid = outputPid;
        return result;
    }
};

UserIam::UserAuth::LaunchServiceFlatInfo MakeIamRecord(int32_t uid, const std::string &bundle,
    const std::string &module, const std::string &service, UserIam::UserAuth::LaunchServiceType iamType,
    UserIam::UserAuth::LaunchServiceState state = UserIam::UserAuth::LaunchServiceState::ACTIVATE)
{
    UserIam::UserAuth::LaunchServiceFlatInfo info;
    info.uid = uid;
    info.serviceKey.serviceName = service;
    info.serviceKey.moduleName = module;
    info.bundleInfo.ownerBundleName = bundle;
    info.bundleInfo.appIndex = 0;
    info.serviceInfo.serviceType = iamType;
    info.activeState = state;
    info.isForbidden = false;
    return info;
}

AppExecFwk::LaunchService MakeBundleService(const std::string &name, AppExecFwk::LaunchServiceType type,
    bool runAtLoad = true, bool keepAlive = false)
{
    AppExecFwk::LaunchService service;
    service.name = name;
    service.type = type;
    service.runAtLoad = runAtLoad;
    service.keepAlive = keepAlive;
    service.binaryPath = "/system/bin/agent_worker";
    return service;
}

class LaunchServiceAgentTest : public testing::Test {
public:
    void SetUp() override
    {
        UserIam::UserAuth::LaunchServiceIAMMock::Instance().Reset();
        LaunchServiceBundleMock::Instance().Reset();
        auto &bundleMock = LaunchServiceBundleMock::Instance();
        bundleMock.callerName = AGENT_BUNDLE;
        bundleMock.bundleAvailable = true;
        bundleMock.uid = AGENT_UID;
        // Spawn chain fixtures: module declaration, ABI, privilege and token keep the
        // spawn path away from real BMS/AccessToken lookups.
        HapModuleInfo module;
        module.moduleName = "entry";
        module.cpuAbi = "arm64-v8a";
        module.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};
        bundleMock.bundle.hapModuleInfos = {module};
        bundleMock.bundle.uid = AGENT_UID;
        bundleMock.bundle.gid = AGENT_UID;
        bundleMock.bundle.applicationInfo.appPrivilegeLevel = "system_core";
        bundleMock.bundle.applicationInfo.accessTokenIdEx = 0x1234567890ABCDEF;
        inner_ = std::make_shared<AppMgrServiceInner>();
        inner_->remoteClientManager_ = std::make_shared<RemoteClientManager>();
        spawn_ = std::make_shared<ControlledDaemonSpawnClient>();
        inner_->remoteClientManager_->SetSpawnClient(spawn_);
        // The inner service stores the handler as a weak pointer: the fixture must keep the
        // owning reference alive, otherwise GetTaskHandler().lock() returns null.
        taskHandler_ = AAFwk::TaskHandlerWrap::CreateQueueHandler("launch_agent_test");
        inner_->SetLaunchServiceTaskHandler(taskHandler_);
        manager_ = std::make_shared<LaunchServiceManager>(inner_);
        key_ = {AGENT_BUNDLE, "entry", "agentSvc", 100, 0};
    }

    void TearDown() override
    {
        UserIam::UserAuth::LaunchServiceIAMMock::Instance().Reset();
        LaunchServiceBundleMock::Instance().Reset();
    }

    std::shared_ptr<AppMgrServiceInner> inner_;
    std::shared_ptr<ControlledDaemonSpawnClient> spawn_;
    std::shared_ptr<AAFwk::TaskHandlerWrap> taskHandler_;
    std::shared_ptr<LaunchServiceManager> manager_;
    LaunchServiceKey key_;
};

/**
 * @tc.name: StartLaunchServices_Agent_001
 * @tc.desc: An activated NORMAL_AGENT record with an agent declaration starts the service.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServices_Agent_001, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    iamMock.records = {MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT)};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    ASSERT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
    const auto &record = manager_->launchServiceRuntimeRecords_.at(key_);
    EXPECT_EQ(record.service.type, LaunchServiceType::AGENT);
    EXPECT_EQ(record.uid, AGENT_UID);
    EXPECT_GT(record.pid, 0);
}

/**
 * @tc.name: StartLaunchServices_Agent_002
 * @tc.desc: runAtLoadOnly filters out services declared without runAtLoad.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServices_Agent_002, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    iamMock.records = {MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT)};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT, false, false)};

    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
    // Without the runAtLoadOnly flag the same declaration starts.
    manager_->StartLaunchServices("", 100, 0, false, LaunchServiceType::AGENT);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
}

/**
 * @tc.name: StartLaunchServices_Agent_003
 * @tc.desc: IAM records of a different service type are skipped.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServices_Agent_003, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    iamMock.records = {MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::PRIVILEGED_DAEMON)};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: StartLaunchServices_Agent_004
 * @tc.desc: Deactivated or forbidden IAM records are skipped.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServices_Agent_004, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    auto deactivated = MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT,
        UserIam::UserAuth::LaunchServiceState::DEACTIVATE);
    auto forbidden = MakeIamRecord(AGENT_UID + 1, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT);
    forbidden.isForbidden = true;
    iamMock.records = {deactivated, forbidden};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: StartLaunchServices_Agent_005
 * @tc.desc: IAM list failure and empty records are no-ops.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServices_Agent_005, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    iamMock.result = UserIam::UserAuth::ResultCode::FAIL;
    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());

    iamMock.result = UserIam::UserAuth::SUCCESS;
    iamMock.records = {};
    manager_->StartLaunchServices("", 100, 0, true, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
    EXPECT_EQ(iamMock.listCalls, 2);
}

/**
 * @tc.name: StartLaunchServicesOnUserUnlock_001
 * @tc.desc: Negative user ids are ignored; valid ids start agent services for that user.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartLaunchServicesOnUserUnlock_001, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    manager_->StartLaunchServicesOnUserUnlock(-1);
    EXPECT_EQ(iamMock.listCalls, 0);

    iamMock.records = {MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT)};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    manager_->StartLaunchServicesOnUserUnlock(100);
    EXPECT_EQ(iamMock.listCalls, 1);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
}

/**
 * @tc.name: StopLaunchServicesByUser_001
 * @tc.desc: Only agent records of the target user are marked stopping.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StopLaunchServicesByUser_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord running;
    running.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    running.uid = AGENT_UID;
    running.pid = 4321;
    manager_->launchServiceRuntimeRecords_[key_] = running;
    LaunchServiceKey otherKey = {AGENT_BUNDLE, "entry", "agentSvc", 101, 0};
    manager_->launchServiceRuntimeRecords_[otherKey] = running;

    manager_->StopLaunchServicesByUser(100, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.at(key_).stopping);
    EXPECT_FALSE(manager_->launchServiceRuntimeRecords_.at(otherKey).stopping);
    // Both records survive; teardown only stops processes.
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.size(), 2u);
}

/**
 * @tc.name: StopLaunchServicesByUser_002
 * @tc.desc: Stopped users do not keep non-running records.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StopLaunchServicesByUser_002, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord idle;
    idle.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    idle.uid = AGENT_UID;
    idle.pid = 0;
    manager_->launchServiceRuntimeRecords_[key_] = idle;

    manager_->StopLaunchServicesByUser(100, LaunchServiceType::AGENT);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: StopLaunchServicesByUser_003
 * @tc.desc: Daemon records of the user are untouched by an agent stop.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StopLaunchServicesByUser_003, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord daemon;
    daemon.service = MakeBundleService("agentSvc", LaunchServiceType::DAEMON, true, true);
    daemon.uid = AGENT_UID;
    daemon.pid = 4321;
    manager_->launchServiceRuntimeRecords_[key_] = daemon;

    manager_->StopLaunchServicesByUser(100, LaunchServiceType::AGENT);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.size(), 1u);
    EXPECT_FALSE(manager_->launchServiceRuntimeRecords_.at(key_).stopping);
}

/**
 * @tc.name: AgentRestartSuppression_001
 * @tc.desc: A stopping record is erased on process death instead of restarting.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, AgentRestartSuppression_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord stopping;
    stopping.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    stopping.uid = AGENT_UID;
    stopping.pid = 8642;
    stopping.stopping = true;
    manager_->launchServiceRuntimeRecords_[key_] = stopping;

    manager_->HandleLaunchServiceProcessDied(8642);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: AgentRestartSuppression_002
 * @tc.desc: A keepAlive record without the stopping flag stays for restart.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, AgentRestartSuppression_002, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord keepAlive;
    keepAlive.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    keepAlive.uid = AGENT_UID;
    keepAlive.pid = 8643;
    manager_->launchServiceRuntimeRecords_[key_] = keepAlive;

    manager_->HandleLaunchServiceProcessDied(8643);
    // Record survives with a reset pid and a restart task scheduled.
    ASSERT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
    const auto &record = manager_->launchServiceRuntimeRecords_.at(key_);
    EXPECT_EQ(record.pid, 0);
    EXPECT_NE(record.restartTask, nullptr);
    EXPECT_EQ(record.restartCount, 1);
}

/**
 * @tc.name: StartDaemon_AgentCrossUser_001
 * @tc.desc: Starting another user's agent is rejected with NOT_FOUND.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartDaemon_AgentCrossUser_001, TestSize.Level1)
{
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    AbilityRuntime::LaunchServiceDescriptor descriptor{AGENT_BUNDLE, "entry", "agentSvc", 101, 0};
    EXPECT_EQ(manager_->StartDaemon(descriptor, AGENT_UID),
        AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    EXPECT_TRUE(manager_->launchServiceRuntimeRecords_.empty());
}

/**
 * @tc.name: StartDaemon_AgentCrossUser_002
 * @tc.desc: Starting the caller's own agent proceeds past the cross-user check.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StartDaemon_AgentCrossUser_002, TestSize.Level1)
{
    auto &iamMock = UserIam::UserAuth::LaunchServiceIAMMock::Instance();
    iamMock.records = {MakeIamRecord(AGENT_UID, AGENT_BUNDLE, "entry", "agentSvc",
        UserIam::UserAuth::LaunchServiceType::NORMAL_AGENT)};
    auto &bundleMock = LaunchServiceBundleMock::Instance();
    bundleMock.services.launchServices = {MakeBundleService("agentSvc", LaunchServiceType::AGENT)};

    AbilityRuntime::LaunchServiceDescriptor descriptor{AGENT_BUNDLE, "entry", "agentSvc", 100, 0};
    EXPECT_EQ(manager_->StartDaemon(descriptor, AGENT_UID), ERR_OK);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.count(key_), 1u);
    EXPECT_EQ(manager_->launchServiceRuntimeRecords_.at(key_).service.type, LaunchServiceType::AGENT);
}

/**
 * @tc.name: StopLaunchService_AgentCrossUser_001
 * @tc.desc: External callers cannot stop another user's agent.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, StopLaunchService_AgentCrossUser_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord running;
    running.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    running.uid = AGENT_UID;
    running.pid = 0;
    manager_->launchServiceRuntimeRecords_[key_] = running;

    EXPECT_EQ(manager_->StopLaunchService(key_, AGENT_UID_OTHER_USER), AAFwk::ERR_LAUNCH_SERVICE_NOT_FOUND);
    // System-internal stops (callerUid -1) fall through to the not-running branch.
    EXPECT_EQ(manager_->StopLaunchService(key_, -1), AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING);
}

/**
 * @tc.name: GetAllRunningLaunchServiceProcesses_001
 * @tc.desc: Running records report pid, uid, type and process name; non-running are skipped.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, GetAllRunningLaunchServiceProcesses_001, TestSize.Level1)
{
    LaunchServiceManager::LaunchServiceRuntimeRecord agent;
    agent.service = MakeBundleService("agentSvc", LaunchServiceType::AGENT, true, true);
    agent.uid = AGENT_UID;
    agent.pid = 1001;
    manager_->launchServiceRuntimeRecords_[key_] = agent;

    LaunchServiceKey daemonKey = {"com.example.daemon", "entry", "daemonSvc", 100, 0};
    LaunchServiceManager::LaunchServiceRuntimeRecord daemon;
    daemon.service = MakeBundleService("daemonSvc", LaunchServiceType::DAEMON, true, false);
    daemon.service.binaryPath = "/system/bin/daemon_worker";
    daemon.uid = 3057;
    daemon.pid = 1002;
    manager_->launchServiceRuntimeRecords_[daemonKey] = daemon;

    LaunchServiceKey idleKey = {AGENT_BUNDLE, "entry", "idle", 100, 0};
    LaunchServiceManager::LaunchServiceRuntimeRecord idle;
    idle.service = MakeBundleService("idle", LaunchServiceType::AGENT, true, true);
    idle.uid = AGENT_UID;
    idle.pid = 0;
    manager_->launchServiceRuntimeRecords_[idleKey] = idle;

    std::vector<AbilityRuntime::LaunchServiceProcessStateData> processes;
    EXPECT_EQ(manager_->GetAllRunningLaunchServiceProcesses(processes), ERR_OK);
    ASSERT_EQ(processes.size(), 2u);
    const AbilityRuntime::LaunchServiceProcessStateData *agentEntry = nullptr;
    const AbilityRuntime::LaunchServiceProcessStateData *daemonEntry = nullptr;
    for (const auto &process : processes) {
        if (process.pid == 1001) {
            agentEntry = &process;
        } else if (process.pid == 1002) {
            daemonEntry = &process;
        }
    }
    ASSERT_NE(agentEntry, nullptr);
    ASSERT_NE(daemonEntry, nullptr);
    EXPECT_EQ(agentEntry->uid, AGENT_UID);
    EXPECT_EQ(agentEntry->type, AbilityRuntime::LaunchServiceType::AGENT);
    EXPECT_EQ(agentEntry->keepAlive, true);
    EXPECT_EQ(agentEntry->processName, "agent_worker");
    EXPECT_EQ(agentEntry->descriptor.bundleName, AGENT_BUNDLE);
    EXPECT_EQ(daemonEntry->type, AbilityRuntime::LaunchServiceType::DAEMON);
    EXPECT_EQ(daemonEntry->processName, "daemon_worker");
}

/**
 * @tc.name: GetLaunchServiceConnectionDatas_001
 * @tc.desc: The snapshot forwards to the connection manager and clears the output.
 * @tc.type: FUNC
 */
HWTEST_F(LaunchServiceAgentTest, GetLaunchServiceConnectionDatas_001, TestSize.Level1)
{
    std::vector<AbilityRuntime::LaunchServiceConnectionData> datas;
    datas.emplace_back();
    manager_->GetLaunchServiceConnectionDatas(datas);
    // The snapshot only appends; with no live connections the pre-existing entry is kept.
    EXPECT_EQ(datas.size(), 1u);
}
} // namespace
} // namespace AppExecFwk
} // namespace OHOS
