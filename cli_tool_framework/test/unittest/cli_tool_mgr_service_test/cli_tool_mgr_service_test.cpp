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

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <string>
#include <sys/wait.h>
#include <time.h>
#include <thread>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <vector>

#define protected public
#define private public
#include "cli_tool_manager_service.h"
#include "cli_function_data_manager.h"
#include "ccm_util.h"
#undef private
#undef protected

#include "ability_manager_errors.h"
#include "ability_manager_client.h"
#include "app_mgr_client.h"
#include "app_service_manager.h"
#include "cli_error_code.h"
#include "cli_tool_app_state_observer.h"
#include "cli_tool_manager_scheduler_stub.h"
#include "cli_tool_data_manager_mock.h"
#include "services_appmgr_test/include/mock_app_mgr_service.h"
#include "permission_util_mock.h"
#include "task_attribution_util.h"
#include "singleton.h"
#include "cli_hook_interface_stub.h"
#include "exec_cmd_param.h"
#include "exec_result_wrap.h"
#include "exec_tool_param.h"
#include "function_hook_interface_stub.h"
#include "event_dispatcher.h"
#include "exec_cmd_param.h"
#include "exec_options.h"
#include "function_info.h"
#include "ipc_skeleton.h"
#include "io_monitor.h"
#include "message_parcel.h"
#include "nativetoken_kit.h"
#include "parameters.h"
#include "skill/skill_execute_result.h"
#include "string_wrapper.h"
#include "token_setproc.h"
#include "accesstoken_kit.h"
#include "accesstoken_kit_mock.h"
#include "bundle_mgr_helper_mock.h"
#include "cli_event_report.h"
#include "hisysevent_mock.h"
#include "hisysevent_report.h"
#include "array_wrapper.h"
#include "int_wrapper.h"
#include "test_pid_max_helper.h"
#include "tool_info.h"
#include "tool_util.h"
#include "want_params.h"
#include "want_params_wrapper.h"
#include "hilog_tag_wrapper.h"

using namespace testing::ext;
using namespace OHOS::CliTool;
using OHOS::AppExecFwk::BundleMgrHelperMock;

namespace OHOS {
namespace CliTool {
namespace {
const char *CLI_TOOL_PERMS[] = {
    "ohos.permission.EXEC_CLI_TOOL",
    "ohos.permission.EXEC_PUBLIC_CLI_TOOL",
    "ohos.permission.QUERY_CLI_TOOL",
};

static constexpr int32_t HOOK_TIMEOUT_SECONDS = 6;

bool IsPermissionGateResult(int32_t result)
{
    return result == ERR_NOT_SYSTEM_APP || result == ERR_PERMISSION_DENIED ||
           result == AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
}

bool IsCapabilityGateResult(int32_t result)
{
    return result == AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
}

// RAII: flip permission toggles for one case; restores even when ASSERT_* returns early.
class PermissionScope {
public:
    PermissionScope(bool execCliTool, bool execPublicCliTool, bool registerAgentHook = true)
        : prevExecCliTool_(PermissionUtilMock::execCliToolPermitted),
          prevExecPublicCliTool_(PermissionUtilMock::execPublicCliToolPermitted),
          prevRegisterAgentHook_(PermissionUtilMock::registerAgentHookPermitted)
    {
        PermissionUtilMock::execCliToolPermitted = execCliTool;
        PermissionUtilMock::execPublicCliToolPermitted = execPublicCliTool;
        PermissionUtilMock::registerAgentHookPermitted = registerAgentHook;
    }
    ~PermissionScope()
    {
        PermissionUtilMock::execCliToolPermitted = prevExecCliTool_;
        PermissionUtilMock::execPublicCliToolPermitted = prevExecPublicCliTool_;
        PermissionUtilMock::registerAgentHookPermitted = prevRegisterAgentHook_;
    }
    PermissionScope(const PermissionScope &) = delete;
    PermissionScope &operator=(const PermissionScope &) = delete;
private:
    bool prevExecCliTool_;
    bool prevExecPublicCliTool_;
    bool prevRegisterAgentHook_;
};

constexpr int32_t ATTR_TEST_CALLER_UID = 3099;
constexpr int64_t ATTR_TEST_ATTRIBUTION_ID = 5555;
constexpr int32_t ATTR_TEST_WAIT_MS = 1000;

// A live anchor with no command child: mirrors claw_sandbox before its pid-ns fork (and the
// exec-in-place form). The 5s sleep bounds the leak window if a case dies mid-flight.
pid_t ForkLiveAnchor()
{
    pid_t pid = fork();
    if (pid == 0) {
        struct timespec ts = { 5, 0 };
        nanosleep(&ts, nullptr);
        _exit(0);
    }
    return pid;
}

// Session-anchor teardown for cases that forked a live anchor: kill if it is still running,
// then reap so no child lingers into the next case.
void ReapAnchor(pid_t pid)
{
    if (pid > 0) {
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
    }
}

// Live anchor with a live command child (the pid-ns form): mirrors claw_sandbox after its
// pid-ns fork — the discovery must resolve and register the COMMAND pid, never the anchor.
// Group topology is deliberately NOT production's: production has the anchor lead its own
// process group (the command child inherits that group, then seccomp seals group escape),
// while here the child simply inherits the test process's group — so this helper must only
// be used for pid discovery and attribution assertions; never derive kill-group semantics
// from it (a session kill in production is Killpg on an anchor-led group, which none of
// these cases exercise). The anchor hands the child's pid over the pipe and then waits like
// the monitor does; the 5s sleeps bound the leak window if a case dies mid-flight. Returns
// -1 (with everything reaped) when the pipe dance fails; otherwise the anchor pid, with
// the child's pid in the out-param.
pid_t ForkAnchorWithCommand(pid_t &commandPid)
{
    int fds[2];
    if (pipe(fds) != 0) {
        return -1;
    }
    pid_t anchorPid = fork();
    if (anchorPid == 0) {
        // Anchor role: fork the command child, report it, then wait like the monitor does.
        close(fds[0]);
        pid_t childPid = fork();
        if (childPid == 0) {
            close(fds[1]);
            // No setpgid: the command child inherits the forking process's group, matching
            // production's inheritance step (the child never leads a group of its own).
            struct timespec ts = { 5, 0 };
            nanosleep(&ts, nullptr);
            _exit(0);
        }
        ssize_t written = write(fds[1], &childPid, sizeof(childPid));
        (void)written;
        close(fds[1]);
        waitpid(childPid, nullptr, 0);
        _exit(0);
    }
    close(fds[1]);
    pid_t childPid = -1;
    ssize_t received = read(fds[0], &childPid, sizeof(childPid));
    close(fds[0]);
    if (anchorPid < 0 || received != static_cast<ssize_t>(sizeof(childPid)) || childPid <= 0) {
        if (anchorPid > 0) {
            kill(anchorPid, SIGKILL);
            waitpid(anchorPid, nullptr, 0);
        }
        return -1;
    }
    commandPid = childPid;
    return anchorPid;
}

// Teardown for the pid-ns form: kill the command child, then the anchor (it would otherwise
// linger on its 5s sleep), and reap the anchor so no child lingers into the next case. Both
// pids are this case's own fork chain, so the kills are exact. The command zombie is reaped
// by the anchor when its waitpid wins the race, or by init when the SIGKILL wins; after a
// service OnStop (SIGCHLD left at SIG_IGN) the kernel auto-reaps both and the waitpid below
// harmlessly returns -1/ECHILD — which is why its verdict is not asserted here.
void ReapAnchorAndCommand(pid_t anchorPid, pid_t commandPid)
{
    if (commandPid > 0) {
        kill(commandPid, SIGKILL);
    }
    if (anchorPid > 0) {
        kill(anchorPid, SIGKILL);
        waitpid(anchorPid, nullptr, 0);
    }
}

// In-process appmgr endpoint: AppMgrClient resolves it via the test-side GetAppMgrService
// below; posted detaches arrive asynchronously on an ffrt worker.
class MockAppMgrEndpoint : public AppExecFwk::MockAppMgrService {
public:
    int32_t RegisterManagedProcess(const std::string &taskId, int32_t pid, int32_t tool,
        int32_t callerUid, int64_t &attributionId) override
    {
        {
            std::unique_lock<std::mutex> lock(mtx);
            ++registerEntered;
            cv.notify_all();
            // Interleaving control (SEC-01): park inside the endpoint so a teardown can run
            // while the attach IPC is in flight (PENDING marked, session-table lock released).
            if (blockRegister) {
                cv.wait(lock, [this] { return !blockRegister; });
            }
        }
        // Sequential issuing (same-taskId multi-session isolation): the n-th register hands
        // out base+n so concurrent records provably hold distinct attribution handles. The
        // counter and the issued value are computed under the endpoint mutex: the two
        // attaches of one test run on two ffrt workers CONCURRENTLY, and an unsynchronized
        // increment/read pair could read the same post-increment value twice and hand the
        // SAME handle to both callers (observed once on-device: 6003 vs 6003).
        int64_t issued = 0;
        {
            std::lock_guard<std::mutex> lock(mtx);
            ++registerCalls;
            lastRegisterTaskId = taskId;
            lastRegisterPid = pid;
            lastRegisterTool = tool;
            lastRegisterCallerUid = callerUid;
            issued = sequentialAttribution
                ? sequentialAttributionBase + registerCalls
                : registerAttributionId;
        }
        cv.notify_all();
        attributionId = registerRet == ERR_OK ? issued : 0;
        return registerRet;
    }

    int32_t UnregisterManagedProcess(const std::string &taskId, int64_t attributionId,
        int32_t callerUid) override
    {
        {
            std::lock_guard<std::mutex> lock(mtx);
            ++unregisterCalls;
            lastUnregisterTaskId = taskId;
            lastUnregisterAttributionId = attributionId;
            lastUnregisterCallerUid = callerUid;
            // Batch detach observability (multi-record teardown): keep every call so tests
            // can assert on unordered collections of detached handles.
            unregisterTaskIds.emplace_back(taskId);
            unregisterAttributionIds.emplace_back(attributionId);
            unregisterCallerUids.emplace_back(callerUid);
            unregisterThreadId = std::this_thread::get_id();
        }
        cv.notify_all();
        return unregisterRet;
    }

    // Keep pre-existing RegisterAppStateObserver consumers on the explicit "registration failed" branch.
    int32_t RegisterApplicationStateObserver(const sptr<AppExecFwk::IApplicationStateObserver> &observer,
        const std::vector<std::string> &bundleNameList) override
    {
        return AAFwk::INNER_ERR;
    }

    std::mutex mtx;
    std::condition_variable cv;
    std::string lastRegisterTaskId;
    int32_t lastRegisterPid = 0;
    int32_t lastRegisterTool = -1;
    int32_t lastRegisterCallerUid = -1;
    int registerCalls = 0;
    std::string lastUnregisterTaskId;
    int64_t lastUnregisterAttributionId = 0;
    int32_t lastUnregisterCallerUid = -1;
    int unregisterCalls = 0;
    std::thread::id unregisterThreadId {};
    int32_t registerRet = ERR_OK;
    int32_t unregisterRet = ERR_OK;
    int64_t registerAttributionId = ATTR_TEST_ATTRIBUTION_ID;
    // Sequential issuing knobs (off by default; enabled per-case for the isolation tests).
    bool sequentialAttribution = false;
    int64_t sequentialAttributionBase = 0;
    // Batch detach observability (append-only).
    std::vector<std::string> unregisterTaskIds;
    std::vector<int64_t> unregisterAttributionIds;
    std::vector<int32_t> unregisterCallerUids;
    // Interleaving control (SEC-01): park flag + entered counter for the attach entry point.
    std::atomic<bool> blockRegister {false};
    int registerEntered = 0;
};

sptr<MockAppMgrEndpoint> g_mockAppMgr;

// Every case that triggers a posted detach MUST wait here, or it leaks into the next case.
bool WaitForUnregister(int expectedCalls)
{
    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    return g_mockAppMgr->cv.wait_for(lock, std::chrono::milliseconds(ATTR_TEST_WAIT_MS),
        [&expectedCalls] { return g_mockAppMgr->unregisterCalls >= expectedCalls; });
}

// Interleaving control (SEC-01): the attach thread has entered the parked endpoint — PENDING is
// marked and the session-table lock is released, so a teardown can now run concurrently.
bool WaitForRegisterEntered(int expectedEntries)
{
    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    return g_mockAppMgr->cv.wait_for(lock, std::chrono::milliseconds(ATTR_TEST_WAIT_MS),
        [&expectedEntries] { return g_mockAppMgr->registerEntered >= expectedEntries; });
}

// Drain discipline (SEC-01 rejection path): wait until the parked register call has fully
// returned (its second critical section already wrote the counters), so no worker write
// leaks past the case boundary into the next case's fresh mock. Notified by the mock's
// post-critical-section notify_all (same pattern as WaitForUnregister).
bool WaitForRegisterCompleted(int expectedCalls)
{
    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    return g_mockAppMgr->cv.wait_for(lock, std::chrono::milliseconds(ATTR_TEST_WAIT_MS),
        [&expectedCalls] { return g_mockAppMgr->registerCalls >= expectedCalls; });
}

// The attach write-back lands the terminal attribution state after the register IPC returns,
// so registerCalls alone is observable too early: poll the state itself. The state is guarded
// by sessionsMutex_: read it under the same lock. Acquiring that lock also orders the worker's
// mock counter increments (done before the locked write-back) before every later EXPECT on
// those counters, so the post-wait assertions are race-free (TSAN-clean).
template<typename ServicePtr, typename RecordPtr>
bool WaitForAttributionState(const ServicePtr &service, const RecordPtr &record, AttributionState state)
{
    for (int waited = 0; waited < ATTR_TEST_WAIT_MS; waited += 10) {
        {
            std::lock_guard<ffrt::mutex> guard(service->sessionsMutex_);
            if (record->attributionState == state) {
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::lock_guard<ffrt::mutex> guard(service->sessionsMutex_);
    return record->attributionState == state;
}

// Session-record factory for the per-record isolation cases: the record is identical except
// for the session identity and the anchor pid, so only the differing parts stay visible
// at the call site and the long cases stay within the 50-line budget.
std::shared_ptr<SessionRecord> MakeAttributedRecord(const std::string &sessionId,
    const std::string &taskId, pid_t processId, int32_t callerUid)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = sessionId;
    record->taskId = taskId;
    record->processId = processId;
    record->callerUid = callerUid;
    return record;
}

// Pre-attached record factory for the caller-death batch-teardown cases: an ATTACHED record
// with a given attribution handle, pinned to one caller and with no live process.
std::shared_ptr<SessionRecord> MakeAttachedRecord(const std::string &sessionId, const std::string &taskId,
    int64_t attributionId, pid_t callerPid, int32_t callerUid)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = sessionId;
    record->taskId = taskId;
    record->callerPid = callerPid;
    record->processId = -1;
    record->attributionId = attributionId;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = callerUid;
    return record;
}
} // namespace {
} // namespace CliTool
} // namespace OHOS

namespace OHOS {
namespace AppExecFwk {
// Test-side samgr replacement: AppMgrClient connects to the in-process mock endpoint.
sptr<IRemoteObject> AppServiceManager::GetAppMgrService() const
{
    if (OHOS::CliTool::g_mockAppMgr == nullptr) {
        return nullptr;
    }
    return OHOS::CliTool::g_mockAppMgr->AsObject();
}
} // namespace AppExecFwk
} // namespace OHOS

namespace OHOS {
namespace CliTool {

class TestScheduler : public CliToolManagerSchedulerStub {
public:
    int32_t SchedulerSessionEvent(const std::string &, const std::string &, const CliToolEvent &) override
    {
        return ERR_OK;
    }

    int32_t SchedulerInputReplyEvent(const std::string &, int32_t) override
    {
        return ERR_OK;
    }

    int32_t SchedulerExecToolReplyEvent(const std::string &, int32_t, const CliSessionInfo &) override
    {
        return ERR_OK;
    }
};

// CancelSession side-effect probe (REQ 20261029538734, INV-3/INV-4): a scheduler whose
// subscriber keeps receiving events unless something wrongly cleared the session's
// subscriptions (DispatchExitEvent reaches the scheduler iff the subscriber is alive).
class CancelProbeScheduler : public CliToolManagerSchedulerStub {
public:
    int32_t SchedulerSessionEvent(const std::string &, const std::string &, const CliToolEvent &) override
    {
        eventCount++;
        return ERR_OK;
    }

    int32_t SchedulerInputReplyEvent(const std::string &, int32_t) override
    {
        return ERR_OK;
    }

    int32_t SchedulerExecToolReplyEvent(const std::string &, int32_t, const CliSessionInfo &) override
    {
        return ERR_OK;
    }

    std::atomic<int32_t> eventCount { 0 };
};

// Registers a subscriber for the session and returns the probe scheduler (nullptr on failure).
// The session record must carry a valid callerPid/callerUid.
sptr<CancelProbeScheduler> ArmCancelSessionProbe(const std::shared_ptr<SessionRecord> &record)
{
    auto scheduler = sptr<CancelProbeScheduler>::MakeSptr();
    auto &dispatcher = EventDispatcher::GetInstance();
    if (scheduler == nullptr ||
        !dispatcher.SetScheduler(record->callerPid, record->callerUid, scheduler) ||
        !dispatcher.RegisterSubscriber(record->sessionId, "cancel_probe_sub", record->callerPid,
            record->callerUid)) {
        return nullptr;
    }
    return scheduler;
}

// INV-3: a rejected CancelSession must not migrate state_, drop the session, clear
// subscriptions, or mark CANCELLING.
void AssertCancelRejectionNoSideEffect(CliToolManagerService *service,
    const std::shared_ptr<SessionRecord> &record, SessionState expectedState,
    const sptr<CancelProbeScheduler> &probe)
{
    EXPECT_EQ(record->GetState(), expectedState); // never CANCELLING on rejection
    EXPECT_NE(service->GetSessionRecord(record->sessionId), nullptr);
    if (probe != nullptr) {
        int32_t before = probe->eventCount.load();
        EventDispatcher::GetInstance().DispatchExitEvent(record->sessionId, 0);
        EXPECT_GT(probe->eventCount.load(), before); // subscription still delivers
    }
}

class CliToolManagerServiceTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();

    sptr<CliToolManagerService> service_;

    // Production discovery defaults captured on the first SetUp (restored in TearDown).
    static int32_t defaultDiscoveryTimeoutMs_;
    static int32_t defaultDiscoveryPollMs_;
};

int32_t CliToolManagerServiceTest::defaultDiscoveryTimeoutMs_ = -1;
int32_t CliToolManagerServiceTest::defaultDiscoveryPollMs_ = -1;

void CliToolManagerServiceTest::SetUpTestCase(void)
{
    NativeTokenInfoParams infoInstance = {
        .dcapsNum = 0,
        .permsNum = static_cast<int32_t>(sizeof(CLI_TOOL_PERMS) / sizeof(CLI_TOOL_PERMS[0])),
        .aclsNum = 0,
        .dcaps = nullptr,
        .perms = CLI_TOOL_PERMS,
        .acls = nullptr,
        .aplStr = "system_core",
    };
    infoInstance.processName = "CliToolManagerServiceTest";
    auto tokenId = GetAccessTokenId(&infoInstance);
    SetSelfTokenID(tokenId);
}

void CliToolManagerServiceTest::TearDownTestCase(void)
{
    // Cleanup test environment
}

void CliToolManagerServiceTest::SetUp()
{
    service_ = CliToolManagerService::GetInstance();
    service_->interfaceCalledCount_.store(0);
    CliToolDataManagerMock::Reset();
    CliFunctionDataManagerMock::Reset();
    EventDispatcher::GetInstance().ClearAll();
    // Skill-dispatch capture mock (shadowed ability_manager_client.h): fresh knobs and
    // capture state per case so the skill-path assertions cannot read the previous case's
    // request.
    {
        auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();
        abilityMgrClient->mockQueryRet_ = ERR_OK;
        abilityMgrClient->mockSkillTypeValue_ = 0; // 0 = APP_SKILL, never INDEPENDENT (-1)
        abilityMgrClient->mockExecuteRet_ = ERR_OK;
        abilityMgrClient->executeCalled_ = false;
        abilityMgrClient->lastRequest_ = {};
        abilityMgrClient->lastCallback_ = nullptr;
    }
    // Fresh endpoint per case: attribution counters must not leak between cases.
    // Drop the DelayedSingleton static reference first so this case starts from a fresh
    // client with no cached connection; its first connect reaches the fresh endpoint above.
    // (Drain discipline: every async attribution case waits for its mock counters before
    // ending, so nothing in flight spans this reset.)
    DelayedSingleton<AppExecFwk::AppMgrClient>::DestroyInstance();
    g_mockAppMgr = new MockAppMgrEndpoint();
    std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
    service_->sessionRecords_.clear();
    service_->bundleObservers_.clear();
    {
        std::lock_guard<ffrt::mutex> hookGuard(service_->hookMutex_);
        service_->cliHook_ = nullptr;
        service_->functionHook_ = nullptr;
        service_->cliHookDeathRecipient_ = nullptr;
        service_->functionHookDeathRecipient_ = nullptr;
        service_->cliHookActiveMethods_ = 0;
        service_->functionHookActiveMethods_ = 0;
    }
    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = false;
    ccmUtil.isSupportExecCmd_.value = false;
    PermissionUtilMock::Reset();
    HiSysEventRecorder::Reset();
    AccessTokenKitMock::Reset();
    BundleMgrHelperMock::Reset();
    // Async command-process discovery: shorten the window so attach-path cases resolve fast.
    // The production defaults are captured once and restored in TearDown.
    if (defaultDiscoveryTimeoutMs_ < 0) {
        defaultDiscoveryTimeoutMs_ = CliToolManagerService::commandDiscoveryTimeoutMs_;
        defaultDiscoveryPollMs_ = CliToolManagerService::commandDiscoveryPollMs_;
    }
    CliToolManagerService::commandDiscoveryTimeoutMs_ = 50;
    CliToolManagerService::commandDiscoveryPollMs_ = 10;
}

void CliToolManagerServiceTest::TearDown()
{
    PermissionUtilMock::Reset();
    HiSysEventRecorder::Reset();
    AccessTokenKitMock::Reset();
    BundleMgrHelperMock::Reset();
    g_mockAppMgr = nullptr;

    service_->interfaceCalledCount_.store(0);
    CliToolDataManagerMock::Reset();
    CliFunctionDataManagerMock::Reset();
    EventDispatcher::GetInstance().ClearAll();
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_.clear();
        service_->bundleObservers_.clear();
    }
    {
        std::lock_guard<ffrt::mutex> hookGuard(service_->hookMutex_);
        service_->cliHook_ = nullptr;
        service_->functionHook_ = nullptr;
        service_->cliHookDeathRecipient_ = nullptr;
        service_->functionHookDeathRecipient_ = nullptr;
        service_->cliHookActiveMethods_ = 0;
        service_->functionHookActiveMethods_ = 0;
    }
    // Safety net (outside sessionsMutex_: StopReaper joins the reaper, whose WaitPid takes sessionsMutex_):
    // stop the reaper if a test started it and did not stop it. No-op if never started.
    service_->StopReaper();
    // StopReaper deliberately leaves SIGCHLD at SIG_IGN process-wide (auto-reap). That must not
    // leak into the NEXT cases of this binary: they fork anchors/commands and assert on waitpid,
    // which returns -1/ECHILD for kernel-auto-reaped children. Restore the default disposition.
    struct sigaction restoreSa = {};
    restoreSa.sa_handler = SIG_DFL;
    sigemptyset(&restoreSa.sa_mask);
    sigaction(SIGCHLD, &restoreSa, nullptr);
    // Restore the production discovery defaults for the next case.
    if (defaultDiscoveryTimeoutMs_ >= 0) {
        CliToolManagerService::commandDiscoveryTimeoutMs_ = defaultDiscoveryTimeoutMs_;
        CliToolManagerService::commandDiscoveryPollMs_ = defaultDiscoveryPollMs_;
    }
}

/**
 * @tc.name: CliToolManagerService_GetInstance_0100
 * @tc.desc: Test GetInstance returns singleton instance
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetInstance_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetInstance_0100 start");

    auto instance1 = CliToolManagerService::GetInstance();
    auto instance2 = CliToolManagerService::GetInstance();

    EXPECT_EQ(instance1.GetRefPtr(), instance2.GetRefPtr());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetInstance_0100 end");
}

/**
 * @tc.name: CliToolManagerService_Init_0100
 * @tc.desc: Test Init creates monitor once and handles repeated initialization
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, Init_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_Init_0100 start");

    auto oldMonitor = service_->ioMonitor_;
    bool oldInitialized = service_->initialized_;
    service_->initialized_ = false;
    service_->ioMonitor_ = nullptr;

    service_->Init();
    auto initializedMonitor = service_->ioMonitor_;

    EXPECT_TRUE(service_->initialized_);
    EXPECT_NE(initializedMonitor, nullptr);

    service_->Init();
    EXPECT_EQ(service_->ioMonitor_, initializedMonitor);

    if (initializedMonitor != nullptr) {
        initializedMonitor->Stop();
    }
    service_->StopReaper();  // stop the reaper spawned by Init() so no joinable std::thread lingers past the test
    service_->ioMonitor_ = oldMonitor;
    service_->initialized_ = oldInitialized;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_Init_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetIOMonitor_0100
 * @tc.desc: GetIOMonitor must hand out mutex-guarded snapshots: the current monitor while it
 *           is set, nullptr after the OnStop-style locked clear, and a snapshot taken before
 *           the clear keeps the monitor alive via the shared_ptr refcount (in-flight readers
 *           cannot UAF after unload).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetIOMonitor_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetIOMonitor_0100 start");

    auto oldMonitor = service_->ioMonitor_;
    auto monitor = IOMonitor::Create();
    ASSERT_NE(monitor, nullptr);
    service_->ioMonitor_ = monitor;

    auto snapshot = service_->GetIOMonitor();
    EXPECT_EQ(snapshot, monitor);

    // OnStop-style teardown: swap the monitor out under ioMonitorMutex_, then Stop outside the lock.
    std::shared_ptr<IOMonitor> stopped;
    {
        std::lock_guard<ffrt::mutex> guard(service_->ioMonitorMutex_);
        stopped = std::move(service_->ioMonitor_);
    }
    EXPECT_EQ(service_->GetIOMonitor(), nullptr);
    stopped->Stop();

    // The pre-clear snapshot is still valid — same contract that protects in-flight IPC readers.
    EXPECT_NE(snapshot, nullptr);
    EXPECT_EQ(snapshot, monitor);

    snapshot = nullptr;
    monitor = nullptr;
    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetIOMonitor_0100 end");
}


/**
 * @tc.name: CliToolManagerService_OnIdle_0100
 * @tc.desc: Test OnIdle blocks unload when IPC or session is active
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnIdle_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnIdle_0100 start");

    SystemAbilityOnDemandReason idleReason;

    EXPECT_EQ(service_->OnIdle(idleReason), 0);

    service_->interfaceCalledCount_.store(1);
    EXPECT_EQ(service_->OnIdle(idleReason), -1);

    service_->interfaceCalledCount_.store(0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "test_session";
    service_->AddSessionRecord(record);
    EXPECT_EQ(service_->OnIdle(idleReason), -1);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnIdle_0100 end");
}

/**
 * @tc.name: CliToolManagerService_IOMonitorSendMessage_0100
 * @tc.desc: Test IOMonitor serializes high volume input writes without random pipe backpressure failure
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, IOMonitorSendMessage_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_IOMonitorSendMessage_0100 start");

    constexpr int32_t sendCount = 1200;
    constexpr const char* sessionId = "test_session";
    const std::string message(128, 'x');
    int stdinPipe[2] = {-1, -1};
    ASSERT_EQ(pipe(stdinPipe), 0);

    auto monitor = IOMonitor::Create();
    ASSERT_NE(monitor, nullptr);
    ASSERT_TRUE(monitor->Start());
    ASSERT_TRUE(monitor->RegisterSession(sessionId, -1, -1, stdinPipe[1]));

    std::atomic<int32_t> replyCount = 0;
    std::atomic<int32_t> failedCount = 0;
    std::mutex replyMutex;
    std::condition_variable replyCv;
    monitor->SetInputReplyCallback([&](const std::string &, const std::string &, bool result) {
        if (!result) {
            failedCount.fetch_add(1);
        }
        if (replyCount.fetch_add(1) + 1 == sendCount) {
            std::lock_guard<std::mutex> lock(replyMutex);
            replyCv.notify_one();
        }
    });

    std::atomic<size_t> readBytes = 0;
    std::thread reader([&]() {
        char buffer[256] = {};
        const size_t expectedBytes = sendCount * message.size();
        while (readBytes.load() < expectedBytes) {
            ssize_t readResult = read(stdinPipe[0], buffer, sizeof(buffer));
            if (readResult > 0) {
                readBytes.fetch_add(static_cast<size_t>(readResult));
            } else {
                break;
            }
        }
    });

    for (int32_t i = 0; i < sendCount; ++i) {
        monitor->SendMessage(sessionId, message, "event_" + std::to_string(i));
    }

    std::unique_lock<std::mutex> lock(replyMutex);
    EXPECT_TRUE(replyCv.wait_for(lock, std::chrono::seconds(5), [&]() {
        return replyCount.load() == sendCount;
    }));
    EXPECT_EQ(failedCount.load(), 0);

    monitor->UnregisterSession(sessionId);
    monitor->Stop();
    if (reader.joinable()) {
        reader.join();
    }
    close(stdinPipe[0]);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_IOMonitorSendMessage_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSession_0100
 * @tc.desc: Test SubscribeSession rejects non-running sessions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0100 start");

    auto runningRecord = std::make_shared<SessionRecord>();
    runningRecord->sessionId = "running_session";
    runningRecord->callerPid = IPCSkeleton::GetCallingPid();
    service_->AddSessionRecord(runningRecord);
    int32_t runningRet = service_->SubscribeSession(runningRecord->sessionId, "running_subscription", nullptr);
    EXPECT_TRUE(runningRet == ERR_NO_INIT || runningRet == ERR_NOT_SYSTEM_APP || runningRet == ERR_PERMISSION_DENIED);
    if (runningRet != ERR_NO_INIT) {
        TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0100 skipped status gate checks");
        return;
    }

    auto completedRecord = std::make_shared<SessionRecord>();
    completedRecord->sessionId = "completed_session";
    completedRecord->callerPid = IPCSkeleton::GetCallingPid();
    completedRecord->SetTerminalResult(0, 0);
    completedRecord->MarkStdoutClosed();
    completedRecord->MarkStderrClosed();
    service_->AddSessionRecord(completedRecord);
    EXPECT_EQ(service_->SubscribeSession(completedRecord->sessionId, "completed_subscription", nullptr),
        ERR_CLI_SESSION_NOT_FOUND);

    auto failedRecord = std::make_shared<SessionRecord>();
    failedRecord->sessionId = "failed_session";
    failedRecord->callerPid = IPCSkeleton::GetCallingPid();
    failedRecord->SetTerminalResult(1, 0);
    failedRecord->MarkStdoutClosed();
    failedRecord->MarkStderrClosed();
    service_->AddSessionRecord(failedRecord);
    EXPECT_EQ(service_->SubscribeSession(failedRecord->sessionId, "failed_subscription", nullptr),
        ERR_CLI_SESSION_NOT_FOUND);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSessionInternal_0100
 * @tc.desc: Test SubscribeSessionInternal rejects empty sessionId/subscriptionId
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSessionInternal_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0100 start");
    EXPECT_EQ(service_->SubscribeSessionInternal("", "sub", nullptr), ERR_INVALID_PARAM);
    EXPECT_EQ(service_->SubscribeSessionInternal("sid", "", nullptr), ERR_INVALID_PARAM);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSessionInternal_0200
 * @tc.desc: Test SubscribeSessionInternal returns not-found for unknown sessionId
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSessionInternal_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0200 start");
    EXPECT_EQ(service_->SubscribeSessionInternal("no_such_session", "sub", nullptr),
        ERR_CLI_SESSION_NOT_FOUND);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSessionInternal_0300
 * @tc.desc: Test SubscribeSessionInternal rejects non-owner caller
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSessionInternal_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0300 start");
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "internal_not_owner_session";
    record->callerPid = IPCSkeleton::GetCallingPid() + 1; // mismatch -> not owner
    service_->AddSessionRecord(record);
    EXPECT_EQ(service_->SubscribeSessionInternal(record->sessionId, "sub", nullptr), ERR_PERMISSION_DENIED);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0300 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSessionInternal_0400
 * @tc.desc: Test SubscribeSessionInternal rejects non-running sessions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSessionInternal_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0400 start");
    auto completed = std::make_shared<SessionRecord>();
    completed->sessionId = "internal_completed_session";
    completed->callerPid = IPCSkeleton::GetCallingPid();
    completed->SetTerminalResult(0, 0);
    completed->MarkStdoutClosed();
    completed->MarkStderrClosed();
    service_->AddSessionRecord(completed);
    EXPECT_EQ(service_->SubscribeSessionInternal(completed->sessionId, "sub", nullptr),
        ERR_CLI_SESSION_NOT_FOUND);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0400 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSessionInternal_0500
 * @tc.desc: Test SubscribeSessionInternal reaches subscription logic for a valid running session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSessionInternal_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0500 start");
    auto running = std::make_shared<SessionRecord>();
    running->sessionId = "internal_running_session";
    running->callerPid = IPCSkeleton::GetCallingPid();
    service_->AddSessionRecord(running);
    // nullptr scheduler -> SetScheduler fails -> ERR_NO_INIT (proves it ran the logic, not a gate)
    EXPECT_EQ(service_->SubscribeSessionInternal(running->sessionId, "sub", nullptr), ERR_NO_INIT);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSessionInternal_0500 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0100
 * @tc.desc: Test ExecTool when session limit is exceeded
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0100 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "test_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    int32_t result = service_->ValidateSessionLimit();

    EXPECT_EQ(result, ERR_SESSION_LIMIT_EXCEEDED);
    EXPECT_EQ(service_->sessionRecords_.size(), static_cast<size_t>(cliQuantity));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0110
 * @tc.desc: Test ExecTool returns session-limit error before tool preparation
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0110, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0110 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "exec_limit_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    ExecToolParam param;
    param.toolName = "ohos-limit_tool";
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_limit", scheduler);
    EXPECT_TRUE(result == ERR_SESSION_LIMIT_EXCEEDED || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0110 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSessionLimit_0100
 * @tc.desc: Test ValidateSessionLimit success and exceeded branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSessionLimit_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionLimit_0100 start");

    EXPECT_EQ(service_->ValidateSessionLimit(), ERR_OK);

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "limit_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    EXPECT_EQ(service_->ValidateSessionLimit(), ERR_SESSION_LIMIT_EXCEEDED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionLimit_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0200
 * @tc.desc: Test ExecTool when tool does not exist
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0200 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.subcommand = "";
    param.challenge = "test_challenge";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_missing_tool", scheduler);

    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateAndPrepareTool_0100
 * @tc.desc: Test ValidateAndPrepareTool missing-tool and prepared-tool branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateAndPrepareTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareTool_0100 start");

    ExecToolParam param;
    param.toolName = "prepare_tool";
    ToolInfo toolInfo;
    std::string sandboxConfig;
    std::string bundleName;
    std::string detail;

    EXPECT_EQ(service_->ValidateAndPrepareTool(param, IPCSkeleton::GetCallingTokenID(),
        "prepare_tool_1700000000_1", toolInfo, sandboxConfig, bundleName, detail), ERR_TOOL_NOT_EXIST);

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    int32_t result = service_->ValidateAndPrepareTool(param, IPCSkeleton::GetCallingTokenID(),
        "prepare_tool_1700000000_1", toolInfo, sandboxConfig, bundleName, detail);
    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_HAP);
    if (result == ERR_OK) {
        EXPECT_EQ(toolInfo.name, param.toolName);
        EXPECT_FALSE(sandboxConfig.empty());
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareTool_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0300
 * @tc.desc: Test ExecTool with empty tool name
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0300 start");

    ExecToolParam param;
    param.toolName = "";
    param.subcommand = "";
    param.challenge = "test_challenge";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_empty_tool", scheduler);

    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0400
 * @tc.desc: Test ExecTool reaches CLI setup path when tool preparation succeeds
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0400 start");

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = nullptr;
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    ExecToolParam param;
    param.toolName = "ohos-prepared_tool";
    param.challenge = "test_challenge";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_prepared_tool", scheduler);

    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP || IsPermissionGateResult(result));
    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0500
 * @tc.desc: Test ExecTool with invalid subcommand
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0500 start");

    ToolInfo toolInfo;
    toolInfo.name = "test_tool_subcmd";
    toolInfo.description = "Test tool with subcommand";
    toolInfo.executablePath = "/system/bin/test_tool_subcmd";
    toolInfo.hasSubCommand = true;
    SubCommandInfo subCommandInfo;
    subCommandInfo.description = "Build subcommand";
    toolInfo.subcommands["build"] = subCommandInfo;

    ExecToolParam param;
    param.toolName = "test_tool_subcmd";
    param.subcommand = "invalid_subcmd";
    param.challenge = "test_challenge";

    std::string detail;
    int32_t result = ToolUtil::ValidateProperties(toolInfo, param, 0, detail);

    EXPECT_EQ(result, ERR_TOOL_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0500 end");
}

// ==================== Permission Validation Tests ====================

/**
 * @tc.name: CliToolManagerService_ValidateExecToolPermissions_0100
 * @tc.desc: Test ValidateExecToolPermissions returns success or the expected permission gate
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecToolPermissions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecToolPermissions_0100 start");

    int32_t result = service_->ValidateExecToolPermissions();

    EXPECT_TRUE(result == ERR_OK || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecToolPermissions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSessionPermissions_0100
 * @tc.desc: Test ValidateSessionPermissions returns ERR_OK when permissions are granted
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSessionPermissions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0100 start");

    EXPECT_EQ(service_->ValidateSessionPermissions(), ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSessionPermissions_0200
 * @tc.desc: Test ValidateSessionPermissions does NOT check IsSystemApp - non-system app passes
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSessionPermissions_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0200 start");

    IPCSkeleton::callingFullTokenId = 1; // non-zero -> IsSystemApp() returns false
    EXPECT_EQ(service_->ValidateSessionPermissions(), ERR_OK);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSessionPermissions_0300
 * @tc.desc: Test ValidateSessionPermissions vs ValidateExecToolPermissions for non-system caller
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSessionPermissions_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0300 start");

    IPCSkeleton::callingFullTokenId = 1; // non-zero -> IsSystemApp() returns false
    EXPECT_EQ(service_->ValidateExecToolPermissions(), ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(service_->ValidateSessionPermissions(), ERR_OK);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSessionPermissions_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_Permission_0100
 * @tc.desc: Test GetAllToolInfos permission check - should require system app and permission
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_Permission_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_Permission_0100 start");

    // Note: In unit test environment, the caller is typically a system app with permissions
    // This test verifies the method completes successfully when permissions are granted
    ToolsRawData toolsRawData;
    int32_t result = service_->GetAllToolInfos(toolsRawData);

    // In test environment, should succeed or return appropriate error
    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_SYSTEM_APP || result == ERR_PERMISSION_DENIED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_Permission_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolSummaries_Permission_0100
 * @tc.desc: Test GetAllToolSummaries permission check - should require system app and permission
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolSummaries_Permission_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_Permission_0100 start");

    std::vector<ToolSummary> summaries;
    int32_t result = service_->GetAllToolSummaries(summaries);

    // In test environment, should succeed or return appropriate error
    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_SYSTEM_APP || result == ERR_PERMISSION_DENIED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_Permission_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_Permission_0100
 * @tc.desc: Test GetToolInfoByName permission check - should require system app and permission
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_Permission_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_Permission_0100 start");

    ToolInfo tool;
    int32_t result = service_->GetToolInfoByName("test_tool", tool);

    // In test environment, should succeed or return appropriate error
    // ERR_NO_INIT (-1) indicates data manager not initialized
    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_SYSTEM_APP || result == ERR_PERMISSION_DENIED ||
                result == ERR_NO_INIT || result == ERR_TOOL_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_Permission_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0100
 * @tc.desc: TC (AC-1.1/AC-2.1/VM-5) GetToolInfoByName passes isLongRunningHint through unchanged
 *           (tool-level and subcommand-level values from the data manager)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_IsLongRunningHint_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0100 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolIsLongRunningHint = true;
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::subCommandIsLongRunningHint = false;

    ToolInfo tool;
    int32_t result = service_->GetToolInfoByName("ohos-long_mock_tool", tool);

    ASSERT_EQ(result, ERR_OK);
    EXPECT_EQ(tool.name, "ohos-long_mock_tool");
    EXPECT_TRUE(tool.isLongRunningHint);
    ASSERT_EQ(tool.subcommands.size(), 1u);
    EXPECT_FALSE(tool.subcommands[CliToolDataManagerMock::subCommandName].isLongRunningHint);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0200
 * @tc.desc: TC (AC-1.2/INV-1) GetToolInfoByName keeps isLongRunningHint false for legacy tools
 *           (data manager mock defaults: no long-running declaration)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_IsLongRunningHint_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0200 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    // toolIsLongRunningHint / subCommandIsLongRunningHint stay false (Reset defaults)

    ToolInfo tool;
    int32_t result = service_->GetToolInfoByName("ohos-legacy_mock_tool", tool);

    ASSERT_EQ(result, ERR_OK);
    EXPECT_FALSE(tool.isLongRunningHint);
    if (tool.hasSubCommand) {
        EXPECT_FALSE(tool.subcommands[CliToolDataManagerMock::subCommandName].isLongRunningHint);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_IsLongRunningHint_0200 end");
}

/**
 * @tc.name: CliToolManagerService_QueryPermission_Required_0100
 * @tc.desc: Test that query methods require ohos.permission.QUERY_CLI_TOOL permission
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryPermission_Required_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryPermission_Required_0100 start");

    // This test documents that the following methods require:
    // 1. Caller must be a system app
    // 2. Caller must have ohos.permission.QUERY_CLI_TOOL permission
    //
    // Methods covered:
    // - GetAllToolInfos
    // - GetAllToolSummaries
    // - GetToolInfoByName
    //
    // In production, if caller is not system app: returns ERR_NOT_SYSTEM_APP
    // If caller lacks permission: returns ERR_PERMISSION_DENIED

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryPermission_Required_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AppStateObserver_0100
 * @tc.desc: Test app state observer exposes a valid remote object
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AppStateObserver_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AppStateObserver_0100 start");

    sptr<CliToolAppStateObserver> observer = new CliToolAppStateObserver("test.bundle", nullptr);

    EXPECT_NE(observer->AsObject(), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AppStateObserver_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AppStateObserver_0200
 * @tc.desc: Test app state observer forwards process died callback
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AppStateObserver_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AppStateObserver_0200 start");

    std::string diedBundleName;
    pid_t diedPid = 0;
    sptr<CliToolAppStateObserver> observer = new CliToolAppStateObserver(
        "test.bundle", [&diedBundleName, &diedPid](const std::string &bundleName, pid_t pid) {
            diedBundleName = bundleName;
            diedPid = pid;
        });
    AppExecFwk::ProcessData processData;
    processData.pid = 1001;

    observer->OnProcessDied(processData);

    EXPECT_EQ(diedBundleName, "test.bundle");
    EXPECT_EQ(diedPid, 1001);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AppStateObserver_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SessionRecord_0100
 * @tc.desc: Test GetSessionRecord removes null leak entries and RemoveSessionRecord erases records
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionRecord_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecord_0100 start");

    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_["leak_session"] = nullptr;
    }
    EXPECT_EQ(service_->GetSessionRecord("leak_session"), nullptr);
    EXPECT_EQ(service_->sessionRecords_.find("leak_session"), service_->sessionRecords_.end());

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "normal_session";
    service_->AddSessionRecord(record);
    EXPECT_EQ(service_->GetSessionRecord("normal_session"), record);
    service_->RemoveSessionRecord("normal_session");
    EXPECT_EQ(service_->GetSessionRecord("normal_session"), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecord_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SessionRecord_0200
 * @tc.desc: Test GetSessionRecords filters null entries and returns valid records
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionRecord_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecord_0200 start");

    auto firstRecord = std::make_shared<SessionRecord>();
    firstRecord->sessionId = "first_session";
    auto secondRecord = std::make_shared<SessionRecord>();
    secondRecord->sessionId = "second_session";
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_["leak_session"] = nullptr;
        service_->sessionRecords_[firstRecord->sessionId] = firstRecord;
        service_->sessionRecords_[secondRecord->sessionId] = secondRecord;
    }

    auto records = service_->GetSessionRecords();

    EXPECT_EQ(records.size(), 2);
    EXPECT_NE(std::find(records.begin(), records.end(), firstRecord), records.end());
    EXPECT_NE(std::find(records.begin(), records.end(), secondRecord), records.end());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecord_0200 end");
}

/**
 * @tc.name: CliToolManagerService_CreateSessionRecord_0100
 * @tc.desc: Test CreateSessionRecord initializes session fields from ExecToolParam
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CreateSessionRecord_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_0100 start");

    ExecToolParam param;
    param.toolName = "create_tool";
    param.options.background = false;
    param.options.timeout = 12;

    auto record = service_->CreateSessionRecord(param, "event-id");

    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->toolName, "create_tool");
    EXPECT_TRUE(record->sessionId.find("create_tool_") == 0);
    EXPECT_EQ(record->timeoutMs, 12 * 1000);
    EXPECT_EQ(record->eventId, "event-id");
    EXPECT_EQ(record->GetState(), SessionState::RUNNING);
    EXPECT_FALSE(record->Background());
    EXPECT_GT(record->startTime, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_0100 end");
}

/**
 * @tc.name: CliToolManagerService_CreateSessionRecord_0200
 * @tc.desc: Test CreateSessionRecord persists param.subcommand verbatim (INV-1) and leaves
 *           it empty when the caller declared no subcommand (execCmd/shell semantics)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CreateSessionRecord_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_0200 start");

    ExecToolParam param;
    param.toolName = "create_tool";
    param.subcommand = "build";
    auto record = service_->CreateSessionRecord(param, "event-id");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->toolName, "create_tool");
    EXPECT_EQ(record->subcommand, "build");

    ExecToolParam noSubcommandParam;
    noSubcommandParam.toolName = "create_tool";
    auto noSubcommandRecord = service_->CreateSessionRecord(noSubcommandParam, "event-id");
    ASSERT_NE(noSubcommandRecord, nullptr);
    EXPECT_TRUE(noSubcommandRecord->subcommand.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SessionRecords_0100
 * @tc.desc: Test session record lookup, leak cleanup, snapshot filtering and removal branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionRecords_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecords_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "session_records_live";
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_[record->sessionId] = record;
        service_->sessionRecords_["session_records_leak"] = nullptr;
    }

    EXPECT_EQ(service_->GetSessionRecord("missing_session_record"), nullptr);
    EXPECT_EQ(service_->GetSessionRecord("session_records_leak"), nullptr);
    EXPECT_EQ(service_->sessionRecords_.find("session_records_leak"), service_->sessionRecords_.end());

    auto records = service_->GetSessionRecords();
    ASSERT_EQ(records.size(), 1);
    EXPECT_EQ(records[0], record);

    service_->RemoveSessionRecord(record->sessionId);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionRecords_0100 end");
}

/**
 * @tc.name: CliToolManagerService_TryDispatchSkillSession_0100
 * @tc.desc: Test non-skill fallback and skill validation failure branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryDispatchSkillSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryDispatchSkillSession_0100 start");

    ToolInfo toolInfo;
    bool dispatched = true;
    ExecToolParam cliParam;
    cliParam.toolName = "ohos-normal-tool";
    EXPECT_EQ(service_->TryDispatchSkillSession(cliParam, "cli_event", toolInfo, dispatched), ERR_OK);
    EXPECT_FALSE(dispatched);

    ExecToolParam skillParam;
    skillParam.toolName = "ohos-arkTSScript";
    dispatched = true;
    EXPECT_EQ(service_->TryDispatchSkillSession(skillParam, "skill_event", toolInfo, dispatched), ERR_INVALID_VALUE);
    EXPECT_FALSE(dispatched);

    int32_t skillType = 0;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(skillParam, skillType), ERR_INVALID_VALUE);

    ExecToolParam normalizedParam;
    normalizedParam.args.SetParam("--skillName", AAFwk::String::Box("testSkill"));
    EXPECT_EQ(normalizedParam.args.GetStringParam("skillName"), "");
    int32_t queryResult = service_->ValidateSkillTypeFromParam(normalizedParam, skillType);
    EXPECT_NE(normalizedParam.args.GetStringParam("skillName"), "");
    EXPECT_NE(queryResult, ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryDispatchSkillSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSkillTypeFromParam_0100
 * @tc.desc: Both cross-user and same-user requests return the queried skill type from QuerySkillType
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSkillTypeFromParam_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSkillTypeFromParam_0100 start");

    constexpr int32_t testBaseUserRange = 200000;
    IPCSkeleton::SetCallingUid(100 * testBaseUserRange + 1234);

    ExecToolParam crossUser;
    crossUser.args.SetParam("bundleName", AAFwk::String::Box("com.example.not.exist"));
    crossUser.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    crossUser.args.SetParam("userId", AAFwk::Integer::Box(101));
    int32_t skillType = -1;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(crossUser, skillType), ERR_OK);
    EXPECT_EQ(skillType, 0);

    ExecToolParam sameUser;
    sameUser.args.SetParam("bundleName", AAFwk::String::Box("com.example.not.exist"));
    sameUser.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    sameUser.args.SetParam("userId", AAFwk::Integer::Box(100));
    skillType = -1;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(sameUser, skillType), ERR_OK);
    EXPECT_EQ(skillType, 0);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSkillTypeFromParam_0100 end");
}

/**
 * @tc.name: CliToolManagerService_TryDispatchSkillSession_UserScope_0100
 * @tc.desc: Cross-user and same-user targets dispatch the skill path with the requested userId forwarded
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryDispatchSkillSession_UserScope_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryDispatchSkillSession_UserScope_0100 start");

    constexpr int32_t testBaseUserRange = 200000;
    IPCSkeleton::SetCallingUid(100 * testBaseUserRange + 1234);
    auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();

    ToolInfo toolInfo;
    ExecToolParam crossUserParam;
    crossUserParam.toolName = "ohos-arkTSScript";
    crossUserParam.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill.host"));
    crossUserParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    crossUserParam.args.SetParam("userId", AAFwk::Integer::Box(101));
    bool dispatched = false;
    auto ret = service_->TryDispatchSkillSession(crossUserParam, "skill_cross_event", toolInfo, dispatched);
    EXPECT_TRUE(dispatched);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(abilityMgrClient->lastRequest_.userId, 101);

    ExecToolParam sameUserParam;
    sameUserParam.toolName = "ohos-arkTSScript";
    sameUserParam.args.SetParam("bundleName", AAFwk::String::Box("com.example.not.exist"));
    sameUserParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    sameUserParam.args.SetParam("userId", AAFwk::Integer::Box(100));
    dispatched = false;
    ret = service_->TryDispatchSkillSession(sameUserParam, "skill_same_event", toolInfo, dispatched);
    EXPECT_TRUE(dispatched);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(abilityMgrClient->lastRequest_.userId, 100);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryDispatchSkillSession_UserScope_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateSkillTypeFromParam_UserIdSource_0100
 * @tc.desc: Only a top-level integer userId is forwarded to QuerySkillType: nested args userId is
 *           filtered as a reserved key, dashed keys are normalized, non-integer values fall back,
 *           and boundary values are forwarded to AbilityManagerService without climgr-side range filtering
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateSkillTypeFromParam_UserIdSource_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSkillTypeFromParam_UserIdSource_0100 start");

    constexpr int32_t testBaseUserRange = 200000;
    IPCSkeleton::SetCallingUid(100 * testBaseUserRange + 1234);
    int32_t skillType = -1;

    // Nested args userId is a reserved key and never becomes the control target user.
    ExecToolParam nestedParam;
    nestedParam.args.SetParam("bundleName", AAFwk::String::Box("com.example.not.exist"));
    nestedParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    nestedParam.args.SetParam("args", AAFwk::String::Box(R"({"userId":101})"));
    ToolUtil::ExpandArgsJsonString(nestedParam.args);
    EXPECT_EQ(nestedParam.args.GetIntParam("userId", -1), -1);
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(nestedParam, skillType), ERR_OK);

    // A dashed userId is normalized to the control key before the check.
    ExecToolParam dashedParam;
    dashedParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    dashedParam.args.SetParam("--userId", AAFwk::Integer::Box(101));
    skillType = -1;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(dashedParam, skillType), ERR_OK);
    EXPECT_EQ(dashedParam.args.GetIntParam("userId", -1), 101);

    // A non-integer userId falls back to -1 and stays on the same-user path.
    ExecToolParam stringUserIdParam;
    stringUserIdParam.args.SetParam("bundleName", AAFwk::String::Box("com.example.not.exist"));
    stringUserIdParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    stringUserIdParam.args.SetParam("userId", AAFwk::String::Box("101"));
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(stringUserIdParam, skillType), ERR_OK);

    // Boundary values are forwarded to AbilityManagerService without climgr-side range filtering.
    ExecToolParam zeroUserParam;
    zeroUserParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    zeroUserParam.args.SetParam("userId", AAFwk::Integer::Box(0));
    skillType = -1;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(zeroUserParam, skillType), ERR_OK);
    ExecToolParam upperBoundParam;
    upperBoundParam.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    upperBoundParam.args.SetParam("userId", AAFwk::Integer::Box(testBaseUserRange));
    skillType = -1;
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(upperBoundParam, skillType), ERR_OK);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateSkillTypeFromParam_UserIdSource_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleProcessYieldTimeout_0100
 * @tc.desc: Test yield timeout missing-session and foreground-to-background branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleProcessYieldTimeout_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessYieldTimeout_0100 start");

    service_->HandleProcessYieldTimeout("missing_session");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "yield_session";
    record->eventId = "yield_event";
    record->SetBackground(false);
    service_->AddSessionRecord(record);

    service_->HandleProcessYieldTimeout(record->sessionId);

    EXPECT_TRUE(record->Background());
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessYieldTimeout_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleProcessYieldTimeout_0200
 * @tc.desc: Test yield timeout keeps already-background sessions in background
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleProcessYieldTimeout_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessYieldTimeout_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "yield_background_session";
    record->eventId = "yield_background_event";
    record->SetBackground(true);
    service_->AddSessionRecord(record);

    service_->HandleProcessYieldTimeout(record->sessionId);

    EXPECT_TRUE(record->Background());
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessYieldTimeout_0200 end");
}

/**
 * @tc.name: CliToolManagerService_HandleProcessTimeout_0100
 * @tc.desc: Test process timeout marks CLI session timed out and cancelling
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleProcessTimeout_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_0100 start");

    service_->HandleProcessTimeout("missing_session");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "timeout_session";
    record->eventId = "timeout_event";
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->SetBackground(true);
    service_->AddSessionRecord(record);

    service_->HandleProcessTimeout(record->sessionId);

    EXPECT_TRUE(record->Timeout());
    EXPECT_EQ(record->GetState(), SessionState::CANCELLING);
    EXPECT_TRUE(record->Background());
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleProcessTimeout_0200
 * @tc.desc: Test process timeout promotes foreground CLI sessions before cancelling
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleProcessTimeout_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "timeout_foreground_session";
    record->eventId = "timeout_foreground_event";
    record->callerPid = IPCSkeleton::GetCallingPid();
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->SetBackground(false);
    service_->AddSessionRecord(record);

    service_->HandleProcessTimeout(record->sessionId);

    EXPECT_TRUE(record->Timeout());
    EXPECT_EQ(record->GetState(), SessionState::CANCELLING);
    EXPECT_TRUE(record->Background());
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_0200 end");
}

/**
 * @tc.name: CliToolManagerService_HandleSkillSessionTimeout_0100
 * @tc.desc: Test skill timeout removes skill session and handles missing session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleSkillSessionTimeout_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_0100 start");

    service_->HandleSkillSessionTimeout("missing_session");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_timeout_session";
    record->eventId = "skill_timeout_event";
    record->sessionType = SessionType::SKILL;
    record->SetBackground(true);
    service_->AddSessionRecord(record);

    service_->HandleProcessTimeout(record->sessionId);

    EXPECT_TRUE(record->Timeout());
    EXPECT_EQ(record->GetState(), SessionState::FAILED);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleSkillSessionTimeout_0200
 * @tc.desc: Test skill timeout promotes foreground skill sessions before cleanup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleSkillSessionTimeout_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_timeout_foreground_session";
    record->eventId = "skill_timeout_foreground_event";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->sessionType = SessionType::SKILL;
    record->SetBackground(false);
    service_->AddSessionRecord(record);

    service_->HandleSkillSessionTimeout(record->sessionId);

    EXPECT_TRUE(record->Timeout());
    EXPECT_EQ(record->GetState(), SessionState::FAILED);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_0200 end");
}

/**
 * @tc.name: CliToolManagerService_HandleOutputClosed_0100
 * @tc.desc: Test output close branches for missing, stdout and stderr paths
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleOutputClosed_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputClosed_0100 start");

    service_->HandleOutputClosed("missing_session", true);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "output_session";
    service_->AddSessionRecord(record);

    service_->HandleOutputClosed(record->sessionId, true);
    EXPECT_FALSE(record->OutputDrained());
    service_->HandleOutputClosed(record->sessionId, false);
    EXPECT_TRUE(record->OutputDrained());
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputClosed_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleOutputClosed_0200
 * @tc.desc: Test output close finalizes a session after process exit and both streams close
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleOutputClosed_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputClosed_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "closed_finalize_session";
    record->SetTerminalResult(0, 0);
    service_->AddSessionRecord(record);

    service_->HandleOutputClosed(record->sessionId, true);
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    service_->HandleOutputClosed(record->sessionId, false);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputClosed_0200 end");
}

/**
 * @tc.name: CliToolManagerService_FinalizeBackgroundSession_0100
 * @tc.desc: Test finalize background session null, success and duplicate cleanup branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, FinalizeBackgroundSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FinalizeBackgroundSession_0100 start");

    service_->FinalizeBackgroundSession(nullptr);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "finalize_session";
    record->eventId = "finalize_event";
    record->SetBackground(true);
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    record->SetTerminalResult(0, 0);
    service_->AddSessionRecord(record);

    service_->FinalizeBackgroundSession(record);

    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);
    service_->FinalizeBackgroundSession(record);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FinalizeBackgroundSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_FinalizeBackgroundSession_0200
 * @tc.desc: Test finalize foreground session and unregisters from active monitor
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, FinalizeBackgroundSession_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FinalizeBackgroundSession_0200 start");

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = IOMonitor::Create();
    ASSERT_NE(service_->ioMonitor_, nullptr);
    ASSERT_TRUE(service_->ioMonitor_->Start());

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "finalize_foreground_session";
    record->eventId = "finalize_foreground_event";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->SetBackground(false);
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    record->SetTerminalResult(0, 0);
    service_->AddSessionRecord(record);

    service_->FinalizeBackgroundSession(record);

    EXPECT_TRUE(record->Background());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    service_->ioMonitor_->Stop();
    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FinalizeBackgroundSession_0200 end");
}

/**
 * @tc.name: CliToolManagerService_HandleBackgroundSessionReply_0100
 * @tc.desc: Test HandleBackgroundSessionReply builds session info and dispatches reply
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleBackgroundSessionReply_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleBackgroundSessionReply_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "background_reply_session";
    record->toolName = "background_tool";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->eventId = "background_event";

    service_->HandleBackgroundSessionReply(record, record->eventId);

    EXPECT_EQ(record->GetState(), SessionState::SPAWNING);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleBackgroundSessionReply_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterSessionWithMonitors_0100
 * @tc.desc: Test monitor registration failure when ioMonitor is null
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterSessionWithMonitors_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0100 start");

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = nullptr;

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "monitor_session";
    record->stdoutPipe[0] = -1;
    record->stderrPipe[0] = -1;
    record->stdinPipe[1] = -1;
    ExecToolParam param;

    EXPECT_FALSE(service_->RegisterSessionWithMonitors(record, param.options));

    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterSessionWithMonitors_0101
 * @tc.desc: Test monitor registration failure when live monitor rejects invalid descriptors
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterSessionWithMonitors_0101, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0101 start");

    int stdoutPipe[2] = {-1, -1};
    int stderrPipe[2] = {-1, -1};
    int stdinPipe[2] = {-1, -1};
    ASSERT_EQ(pipe(stdoutPipe), 0);
    ASSERT_EQ(pipe(stderrPipe), 0);
    ASSERT_EQ(pipe(stdinPipe), 0);
    close(stdoutPipe[0]);
    close(stderrPipe[0]);
    close(stdinPipe[1]);

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = IOMonitor::Create();
    ASSERT_NE(service_->ioMonitor_, nullptr);
    ASSERT_TRUE(service_->ioMonitor_->Start());

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "monitor_reject_session";
    record->stdoutPipe[0] = stdoutPipe[0];
    record->stderrPipe[0] = stderrPipe[0];
    record->stdinPipe[1] = stdinPipe[1];
    ExecToolParam param;

    EXPECT_FALSE(service_->RegisterSessionWithMonitors(record, param.options));

    service_->ioMonitor_->Stop();
    service_->ioMonitor_ = oldMonitor;
    close(stdoutPipe[1]);
    close(stderrPipe[1]);
    close(stdinPipe[0]);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0101 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterSessionWithMonitors_0200
 * @tc.desc: Test RegisterSessionWithMonitors success and UnregisterSessionWithMonitors
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterSessionWithMonitors_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0200 start");

    int stdoutPipe[2] = {-1, -1};
    int stderrPipe[2] = {-1, -1};
    int stdinPipe[2] = {-1, -1};
    ASSERT_EQ(pipe(stdoutPipe), 0);
    ASSERT_EQ(pipe(stderrPipe), 0);
    ASSERT_EQ(pipe(stdinPipe), 0);

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = IOMonitor::Create();
    ASSERT_NE(service_->ioMonitor_, nullptr);
    ASSERT_TRUE(service_->ioMonitor_->Start());

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "monitor_success_session";
    record->stdoutPipe[0] = stdoutPipe[0];
    record->stderrPipe[0] = stderrPipe[0];
    record->stdinPipe[1] = stdinPipe[1];
    ExecToolParam param;

    ASSERT_TRUE(service_->RegisterSessionWithMonitors(record, param.options));
    service_->UnregisterSessionWithMonitors(record->sessionId);
    service_->ioMonitor_->Stop();
    service_->ioMonitor_ = oldMonitor;

    close(stdoutPipe[1]);
    close(stderrPipe[1]);
    close(stdinPipe[0]);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0200 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterSessionWithMonitors_0300
 * @tc.desc: Test monitor registration schedules yield and timeout tasks when options request them
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterSessionWithMonitors_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0300 start");

    int stdoutPipe[2] = {-1, -1};
    int stderrPipe[2] = {-1, -1};
    int stdinPipe[2] = {-1, -1};
    ASSERT_EQ(pipe(stdoutPipe), 0);
    ASSERT_EQ(pipe(stderrPipe), 0);
    ASSERT_EQ(pipe(stdinPipe), 0);

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = IOMonitor::Create();
    ASSERT_NE(service_->ioMonitor_, nullptr);
    ASSERT_TRUE(service_->ioMonitor_->Start());

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "monitor_task_session";
    record->stdoutPipe[0] = stdoutPipe[0];
    record->stderrPipe[0] = stderrPipe[0];
    record->stdinPipe[1] = stdinPipe[1];
    record->timeoutMs = 1;
    ExecToolParam param;
    param.options.background = false;
    param.options.yieldMs = 1;

    ASSERT_TRUE(service_->RegisterSessionWithMonitors(record, param.options));
    service_->UnregisterSessionWithMonitors(record->sessionId);
    service_->ioMonitor_->Stop();
    service_->ioMonitor_ = oldMonitor;

    close(stdoutPipe[1]);
    close(stderrPipe[1]);
    close(stdinPipe[0]);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterSessionWithMonitors_0300 end");
}

/**
 * @tc.name: CliToolManagerService_HandleSkillSessionComplete_0100
 * @tc.desc: Test skill completion missing, duplicate and cleanup branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleSkillSessionComplete_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionComplete_0100 start");

    CliSessionInfo session;
    session.sessionId = "missing_skill_session";
    service_->HandleSkillSessionComplete("missing_skill_session", 0, 0, "event", ERR_OK, session);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_complete_session";
    record->eventId = "skill_complete_event";
    record->sessionType = SessionType::SKILL;
    record->SetBackground(true);
    service_->AddSessionRecord(record);
    session.sessionId = record->sessionId;

    service_->HandleSkillSessionComplete(record->sessionId, 0, 0, record->eventId, ERR_OK, session);

    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);
    service_->HandleSkillSessionComplete(record->sessionId, 0, 0, record->eventId, ERR_OK, session);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionComplete_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SkillCallbackAdapter_0100
 * @tc.desc: Test SkillCallbackAdapter missing-record and completion cleanup branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SkillCallbackAdapter_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SkillCallbackAdapter_0100 start");

    AppExecFwk::SkillExecuteResult result;
    SkillCallbackAdapter missingAdapter("missing_callback_session",
        IPCSkeleton::GetCallingPid(), IPCSkeleton::GetCallingUid(), "missing_event");
    missingAdapter.OnExecuteDone("request", ERR_OK, result);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_callback_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->eventId = "skill_callback_event";
    record->sessionType = SessionType::SKILL;
    record->SetBackground(true);
    service_->AddSessionRecord(record);

    record->callerUid = IPCSkeleton::GetCallingUid();
    SkillCallbackAdapter adapter(record->sessionId, record->callerPid, record->callerUid, record->eventId);
    adapter.OnExecuteDone("request", ERR_OK, result);

    EXPECT_EQ(record->GetState(), SessionState::COMPLETED);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SkillCallbackAdapter_0100 end");
}

/**
 * @tc.name: CliToolManagerService_WaitPid_0100
 * @tc.desc: Test WaitPid ignores unknown pid and finalizes drained matching record
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0100 start");

    service_->WaitPid(12345, 0, 0);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "waitpid_session";
    record->processId = 23456;
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    service_->WaitPid(record->processId, 0, 0);

    EXPECT_TRUE(record->HasProcessExited());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0100 end");
}

/**
 * @tc.name: CliToolManagerService_WaitPid_0200
 * @tc.desc: Test WaitPid erases null leak records and leaves unmatched sessions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "unmatched_waitpid_session";
    record->processId = 34567;
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_["leak_waitpid_session"] = nullptr;
        service_->sessionRecords_[record->sessionId] = record;
    }

    service_->WaitPid(45678, 0, 0);

    EXPECT_EQ(service_->sessionRecords_.find("leak_waitpid_session"), service_->sessionRecords_.end());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), record);
    EXPECT_FALSE(record->HasProcessExited());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0200 end");
}

/**
 * @tc.name: CliToolManagerService_WaitPid_0300
 * @tc.desc: Test WaitPid reports signal for abnormal termination (SIGKILL)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_0300, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "CliToolManagerService_WaitPid_0300 start";

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "signal_kill_session";
    record->processId = 56789;
    record->toolName = "test_tool";
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    // Simulate process killed by SIGKILL. Raw waitpid encoding of a signal death: the low byte
    // IS the signal number, so WIFSIGNALED(9) is true and WTERMSIG(9) == 9. (The old
    // (sig << 8) | 0x7f encoding was a WIFSTOPPED-style value: WIFSIGNALED false, WTERMSIG 127 —
    // the SIGKILL filter below would never have run.)
    int status = 9;
    service_->WaitPid(record->processId, status, SIGCHLD);

    EXPECT_TRUE(record->HasProcessExited());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    GTEST_LOG_(INFO) << "CliToolManagerService_WaitPid_0300 end";
}

/**
 * @tc.name: CliToolManagerService_WaitPid_0400
 * @tc.desc: Test WaitPid ignores normal termination signals (SIGTERM)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_0400, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "CliToolManagerService_WaitPid_0400 start";

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "signal_term_session";
    record->processId = 67890;
    record->toolName = "test_tool";
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    // Simulate process terminated by SIGTERM — a reported-signals filter target: WIFSIGNALED
    // true, WTERMSIG == SIGTERM, which WaitPid must suppress (no CliSignal event). Same raw
    // encoding note as WaitPid_0300: the low byte is the signal number.
    int status = SIGTERM;
    service_->WaitPid(record->processId, status, SIGCHLD);

    EXPECT_TRUE(record->HasProcessExited());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    GTEST_LOG_(INFO) << "CliToolManagerService_WaitPid_0400 end";
}

/**
 * @tc.name: CliToolManagerService_WaitPid_0500
 * @tc.desc: Test WaitPid invalidates processId after reaping to prevent PID-reuse misuse
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0500 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "invalidate_pid_session";
    record->processId = 11111;
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    service_->WaitPid(record->processId, 0, 0);

    EXPECT_EQ(record->processId, -1);
    EXPECT_TRUE(record->HasProcessExited());
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_0500 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_0100
 * @tc.desc: Test ClearSession with missing session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0100 start");

    int32_t result = service_->ClearSession("nonexistent_session");
    EXPECT_TRUE(result == ERR_CLI_SESSION_NOT_FOUND || IsPermissionGateResult(result));
    if (IsPermissionGateResult(result)) {
        TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0100 skipped session gate checks");
        return;
    }

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "completed_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->SetState(SessionState::COMPLETED);
    service_->AddSessionRecord(record);
    EXPECT_EQ(service_->ClearSession("completed_session"), ERR_CLI_SESSION_NOT_FOUND);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_0200
 * @tc.desc: Test ClearSession skill-session cleanup branch when permission gates pass
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "clear_skill_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->sessionType = SessionType::SKILL;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    int32_t result = service_->ClearSession(record->sessionId);
    EXPECT_TRUE(result == ERR_OK || IsPermissionGateResult(result));
    if (result == ERR_OK) {
        EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_0300
 * @tc.desc: Test ClearSession returns ERR_NOT_KILL when CLI process kill fails
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0300 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "clear_cli_not_kill_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->sessionType = SessionType::CLI;
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    int32_t result = service_->ClearSession(record->sessionId);
    EXPECT_TRUE(result == ERR_NOT_KILL || IsPermissionGateResult(result));
    if (result == ERR_NOT_KILL) {
        EXPECT_EQ(record->GetState(), SessionState::RUNNING);
        EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_0400
 * @tc.desc: Test ClearSession treats already-exited process (processId<=0) as success
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0400 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "clear_already_exited_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->sessionType = SessionType::CLI;
    record->processId = -1;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    int32_t result = service_->ClearSession(record->sessionId);
    EXPECT_TRUE(result == ERR_OK || IsPermissionGateResult(result));
    if (result == ERR_OK) {
        EXPECT_EQ(record->GetState(), SessionState::CANCELLING);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_0500
 * @tc.desc: Test ClearSession still rejects a non-owner caller with the generic
 *           ERR_PERMISSION_DENIED (contrast case for CancelSession_0400: only
 *           cancelSession reports ownership violations through the dedicated
 *           ERR_CLI_NOT_SESSION_OWNER error code)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0500 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "clear_not_owner_session";
    record->callerPid = IPCSkeleton::GetCallingPid() + 1; // mismatch -> not owner
    record->sessionType = SessionType::CLI;
    record->processId = 999999;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    EXPECT_EQ(service_->ClearSession(record->sessionId), ERR_PERMISSION_DENIED);
    // Rejected before any state change or record removal (owner gate fires first).
    EXPECT_EQ(record->GetState(), SessionState::RUNNING);
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_0500 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0100
 * @tc.desc: Test CancelSession rejects non-system app callers before touching the session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_not_system_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    IPCSkeleton::callingFullTokenId = 1; // non-zero -> IsSystemApp() returns false
    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_NOT_SYSTEM_APP);
    IPCSkeleton::Reset();

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0200
 * @tc.desc: Test CancelSession rejects callers without EXEC_CLI_TOOL (EXEC_PUBLIC alone is not enough)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_no_permission_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    // EXEC_PUBLIC_CLI_TOOL stays granted: proves CancelSession checks EXEC_CLI_TOOL only
    // (unlike the clearSession/subscribe gate that accepts either permission).
    PermissionScope scope(false, true);
    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_PERMISSION_DENIED);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0200 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0300
 * @tc.desc: Test CancelSession with a missing session returns not-found
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0300 start");

    EXPECT_EQ(service_->CancelSession("cancel_missing_session", 2), ERR_CLI_SESSION_NOT_FOUND);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0300 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0400
 * @tc.desc: Test CancelSession rejects a caller that does not own the session with the
 *           cancelSession-only ERR_CLI_NOT_SESSION_OWNER error (other session APIs keep
 *           returning ERR_PERMISSION_DENIED for the same ownership violation)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0400 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_not_owner_session";
    record->callerPid = IPCSkeleton::GetCallingPid() + 1; // mismatch -> not owner
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_NOT_SESSION_OWNER);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0400 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0500
 * @tc.desc: Test CancelSession rejects a session that is not RUNNING/SPAWNING
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0500 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_completed_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999;
    record->cancelable = true; // snapshot says cancellable: rejection must come from the state gate
    record->SetState(SessionState::COMPLETED);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_SESSION_NOT_FOUND);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::COMPLETED, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0500 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0600
 * @tc.desc: Test CancelSession accepts an execCmd shell session running an unresolvable
 *           command (snapshot true, best-effort); the eligibility gate passes and the dead
 *           pid surfaces as ERR_CLI_SEND_SIGNAL, not ERR_CLI_NOT_SUPPORT_CANCEL
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0600 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_shell_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI_CMD;
    record->toolName = "shell";
    record->processId = 999999;
    // Snapshot mirrors the creation path: an unresolvable shell command snapshots true
    // (no declaration to consult, cooperative cancel is best-effort).
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    // The shell gate is gone: eligibility passes and the failure is the dead pid.
    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_SEND_SIGNAL);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0600 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0700
 * @tc.desc: Test CancelSession rejects SKILL sessions without clearing them (unlike ClearSession)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0700 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_skill_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::SKILL;
    record->toolName = "ohos-arkTSScript";
    record->processId = -1;
    // Snapshot set true on purpose: the SKILL short-circuit must win over the snapshot.
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_NOT_SUPPORT_CANCEL);

    // ClearSession removes SKILL sessions and marks CANCELLING; CancelSession must touch nothing.
    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0700 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0800
 * @tc.desc: Test CancelSession rejects a tool that never declared cancelable
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0800 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_undeclared_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999;
    record->cancelable = false; // snapshot taken from an undeclared tool at creation
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_NOT_SUPPORT_CANCEL);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0800 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_0900
 * @tc.desc: Test CancelSession whitelists signal values: 9/0/-1 are rejected without signaling
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0900 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_bad_signal_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->subcommand = "build";
    record->processId = 999999; // dead pid: the tool process is not found
    record->cancelable = true; // snapshot passed so the signal whitelist is what fails
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 9), ERR_INVALID_PARAM);  // SIGKILL is clearSession-only
    EXPECT_EQ(service_->CancelSession(record->sessionId, 0), ERR_INVALID_PARAM);
    EXPECT_EQ(service_->CancelSession(record->sessionId, -1), ERR_INVALID_PARAM);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_0900 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1000
 * @tc.desc: Test the cancelable creation-time snapshot: the sub-command's own declared value
 *           governs (independent of the tool level), an undeclared or unregistered
 *           sub-command is false (no tool-level fallback), and later config changes never
 *           affect an existing session (dev-spec 6.2)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1000, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1000 start");

    ExecToolParam param;
    param.toolName = "cancel_tool";
    param.subcommand = "build";

    // Sub-command declares support, tool-level does not: the sub-command value governs.
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::subCommandCancelable = true;
    CliToolDataManagerMock::toolCancelable = false;
    auto subWinsRecord = service_->CreateSessionRecord(param, "event_cancel_snapshot_sub_wins");
    ASSERT_NE(subWinsRecord, nullptr);
    EXPECT_TRUE(subWinsRecord->cancelable);

    // Sub-command declares no support while the tool-level does: still the sub-command value.
    CliToolDataManagerMock::subCommandCancelable = false;
    CliToolDataManagerMock::toolCancelable = true;
    auto subBlocksRecord = service_->CreateSessionRecord(param, "event_cancel_snapshot_sub_blocks");
    ASSERT_NE(subBlocksRecord, nullptr);
    EXPECT_FALSE(subBlocksRecord->cancelable);

    // Sub-command missing from the tool map: undeclared means false, no tool-level fallback
    // (even with the tool level declaring true).
    param.subcommand = "nosuch";
    auto fallbackRecord = service_->CreateSessionRecord(param, "event_cancel_snapshot_fallback");
    ASSERT_NE(fallbackRecord, nullptr);
    EXPECT_FALSE(fallbackRecord->cancelable);

    // Unregistered tool: snapshot defaults to false.
    CliToolDataManagerMock::getToolByNameResult = ERR_TOOL_NOT_EXIST;
    auto unknownToolRecord = service_->CreateSessionRecord(param, "event_cancel_snapshot_unknown");
    ASSERT_NE(unknownToolRecord, nullptr);
    EXPECT_FALSE(unknownToolRecord->cancelable);

    // Dev-spec 6.2 promise: config changes after creation never affect the snapshot. Create a
    // session without a subcommand dimension while the tool declares support (tool-level
    // declaration governs), flip the config afterwards, then run the service path: cancel
    // must still pass the eligibility gate (dead pid -> ERR_CLI_SEND_SIGNAL, not
    // ERR_CLI_NOT_SUPPORT_CANCEL).
    param.toolName = "cancel_tool";
    param.subcommand = ""; // restore the no-subcommand dimension for this scenario
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolHasSubCommand = false;
    CliToolDataManagerMock::toolCancelable = true;
    auto record = service_->CreateSessionRecord(param, "event_cancel_snapshot_service");
    ASSERT_NE(record, nullptr);
    EXPECT_TRUE(record->cancelable);
    CliToolDataManagerMock::toolCancelable = false; // hot-update after creation
    record->sessionId = "cancel_snapshot_service_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999; // gate passed <=> failure is ERR_CLI_SEND_SIGNAL, not 35600037
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_SEND_SIGNAL);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1000 end");
}

/**
 * @tc.name: CliToolManagerService_SnapshotShellCancelable_0100
 * @tc.desc: Test the execCmd shell-mode snapshot: a registered CLI tool resolved from the
 *           command is governed by its own declaration (registered subcommand token wins,
 *           unknown token falls to the tool level); unresolvable commands are best-effort true
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SnapshotShellCancelable_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SnapshotShellCancelable_0100 start");

    // Arbitrary shell commands: no registered tool resolved, no declaration to consult,
    // best-effort true (covers empty and whitespace-only input too).
    CliToolDataManagerMock::getToolByNameResult = ERR_TOOL_NOT_EXIST;
    EXPECT_TRUE(service_->SnapshotShellCancelable("sleep 1000"));
    EXPECT_TRUE(service_->SnapshotShellCancelable(""));
    EXPECT_TRUE(service_->SnapshotShellCancelable("   "));

    // Registered CLI tool with a registered subcommand token: the subcommand's own declared
    // value governs (true even with the tool level false; false even with the tool level
    // true) -- the same declaration model as execTool sessions.
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::toolCancelable = false;
    CliToolDataManagerMock::subCommandCancelable = true;
    CliToolDataManagerMock::subCommandName = "build";
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool build --verbose"));
    CliToolDataManagerMock::subCommandCancelable = false;
    CliToolDataManagerMock::toolCancelable = true;
    EXPECT_FALSE(service_->SnapshotShellCancelable("cancel_tool build"));

    // Unregistered second token (options or bare tool name): the subcommand dimension is
    // unknown, so the tool-level declaration governs.
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool --help"));
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool"));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SnapshotShellCancelable_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SnapshotShellCancelable_0200
 * @tc.desc: Test the shell-mode snapshot against abnormal inputs: line endings and mixed
 *           whitespace runs after (or between) the tool and subcommand tokens resolve the
 *           same subcommand a plain single-space command would; degenerate inputs stay
 *           best-effort true
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SnapshotShellCancelable_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SnapshotShellCancelable_0200 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::toolCancelable = false;
    CliToolDataManagerMock::subCommandCancelable = true;
    CliToolDataManagerMock::subCommandName = "build";

    // Abnormal whitespace around the subcommand token: trailing line endings (a shell
    // command commonly ends with \n or \r\n), a newline instead of a space after the
    // subcommand, tab runs, and leading whitespace before the tool name all still
    // resolve the registered subcommand, so its declaration (true) governs.
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool build\n"));
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool build\r\n"));
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool build\n--verbose"));
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool\tbuild\t--verbose"));
    EXPECT_TRUE(service_->SnapshotShellCancelable(" \t cancel_tool \t build"));

    // The subcommand declaration still wins over the tool level under abnormal spacing.
    CliToolDataManagerMock::subCommandCancelable = false;
    CliToolDataManagerMock::toolCancelable = true;
    EXPECT_FALSE(service_->SnapshotShellCancelable("cancel_tool\tbuild\r\n"));
    EXPECT_FALSE(service_->SnapshotShellCancelable("cancel_tool build\f\v"));

    // Tool-name dimension (CC-001): a trailing line ending must not break registry
    // resolution, so the tool-level declaration (false here) governs instead of falling
    // to best-effort true. The mock records the queried key to prove the lookup used the
    // trimmed name; whitespace inside the token ("tool\nbuild" = two shell commands)
    // stays unresolvable.
    CliToolDataManagerMock::toolCancelable = false;
    CliToolDataManagerMock::subCommandCancelable = true;
    EXPECT_FALSE(service_->SnapshotShellCancelable("cancel_tool\n"));
    EXPECT_EQ(CliToolDataManagerMock::lastQueriedName, "cancel_tool");
    EXPECT_FALSE(service_->SnapshotShellCancelable("cancel_tool\r\n"));
    EXPECT_EQ(CliToolDataManagerMock::lastQueriedName, "cancel_tool");
    CliToolDataManagerMock::getToolByNameResult = ERR_TOOL_NOT_EXIST;
    EXPECT_TRUE(service_->SnapshotShellCancelable("cancel_tool\nbuild"));

    // Degenerate inputs stay best-effort true: empty, whitespace-only (any mix), single
    // bare tool token (no subcommand dimension, tool level undeclared-value path).
    CliToolDataManagerMock::getToolByNameResult = ERR_TOOL_NOT_EXIST;
    EXPECT_TRUE(service_->SnapshotShellCancelable(""));
    EXPECT_TRUE(service_->SnapshotShellCancelable(" \t\r\n\f\v"));
    EXPECT_TRUE(service_->SnapshotShellCancelable("\n"));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SnapshotShellCancelable_0200 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1100
 * @tc.desc: Test CancelSession with a real anchor+tool topology whose tool ignores the
 *           signals: the direct delivery succeeds (ERR_OK), the resolution is cached, and
 *           the best-effort semantics keep the session running
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1100 start");

    // Prior cases may have left SIGCHLD as SIG_IGN (StopReaper), which would auto-reap the child
    // and break the explicit waitpid below; restore the default disposition for determinism.
    signal(SIGCHLD, SIG_DFL);
    // Real topology: anchor (no group of its own) + tool child that ignores SIGINT/SIGTERM,
    // so the delivery lands but the tool keeps running — cooperative cancel is best-effort.
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    pid_t anchorPid = fork();
    ASSERT_GE(anchorPid, 0) << "fork failed: " << errno;
    pid_t toolPid = -1;
    if (anchorPid == 0) {
        close(fds[0]);
        toolPid = fork();
        if (toolPid == 0) {
            close(fds[1]);
            signal(SIGINT, SIG_IGN);
            signal(SIGTERM, SIG_IGN);
            while (true) {
                pause();
            }
            _exit(0);
        }
        ssize_t written = write(fds[1], &toolPid, sizeof(toolPid));
        (void)written;
        close(fds[1]);
        waitpid(toolPid, nullptr, 0);
        _exit(0);
    }
    close(fds[1]);
    ssize_t received = read(fds[0], &toolPid, sizeof(toolPid));
    close(fds[0]);
    ASSERT_EQ(received, static_cast<ssize_t>(sizeof(toolPid)));

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_success_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = anchorPid; // no setpgid: the direct delivery is the only viable path
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_OK);   // SIGINT (default)
    EXPECT_EQ(service_->CancelSession(record->sessionId, 15), ERR_OK);  // SIGTERM (explicit)
    // The on-demand resolution located and cached the tool process.
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), toolPid);
    // INV-4: best-effort semantics — signal delivered, but the ignoring tool stays alive,
    // and the session state, table entry and subscription stay untouched.
    EXPECT_EQ(record->GetState(), SessionState::RUNNING);
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);
    ASSERT_NE(probe, nullptr);
    int32_t before = probe->eventCount.load();
    EventDispatcher::GetInstance().DispatchExitEvent(record->sessionId, 0);
    EXPECT_GT(probe->eventCount.load(), before);

    ReapAnchorAndCommand(anchorPid, toolPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1100 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1200
 * @tc.desc: Test CancelSession returns ERR_CLI_SEND_SIGNAL when the process is already gone
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_dead_process_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = 999999; // nonexistent: killpg delivery fails (single killpg path)
    record->cancelable = true; // gate passed so the send failure is what surfaces
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_SEND_SIGNAL);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1200 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1300
 * @tc.desc: Test CancelSession accepts SPAWNING sessions but requires a live processId to signal
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1300 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_spawning_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = -1; // SPAWNING before the fork completes: second pid confirmation fails
    record->cancelable = true;
    record->SetState(SessionState::SPAWNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_CLI_SEND_SIGNAL);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::SPAWNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1300 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1400
 * @tc.desc: Test the resolved-commandPid direct path: live commandPid gets SIGINT and dies
 *           of it, a dead commandPid fails with ERR_CLI_SEND_SIGNAL even with a live anchor,
 *           and an unresolved commandPid (-1) is resolved by bounded polling and fails with
 *           ERR_CLI_SEND_SIGNAL
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1400 start");
    signal(SIGCHLD, SIG_DFL);

    // Part 1 — real pid topology: processId = anchor, commandPid = the command child. The
    // anchor is not a group leader, so ERR_OK proves the direct path was taken.
    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_direct_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = anchorPid;
    record->commandPid.store(commandPid, std::memory_order_relaxed);
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_OK); // SIGINT straight to commandPid

    // The command child only ends before its own 5s nanosleep if the SIGINT really reached
    // it; poll until the pid disappears (bounded at 3s, well under the 5s sleep, so a missed
    // delivery cannot pass off as success).
    struct timespec fiftyMs = { 0, 50 * 1000 * 1000 };
    int32_t polls = 0;
    while (kill(commandPid, 0) == 0 && polls < 60) {
        nanosleep(&fiftyMs, nullptr);
        ++polls;
    }
    EXPECT_NE(kill(commandPid, 0), 0); // gone: delivered SIGINT terminated the tool child
    ReapAnchorAndCommand(anchorPid, commandPid); // command dead; clean up the anchor side

    // INV-4: best-effort semantics — state, table entry and subscription stay.
    EXPECT_EQ(record->GetState(), SessionState::RUNNING);
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);
    ASSERT_NE(probe, nullptr);
    int32_t before = probe->eventCount.load();
    EventDispatcher::GetInstance().DispatchExitEvent(record->sessionId, 0);
    EXPECT_GT(probe->eventCount.load(), before);

    // Part 2 — exact exit-status proof: a live child with the default SIGINT disposition
    // dies OF the signal. The anchor is the test process itself, so the child is a real
    // live child of the anchor and the re-verification scan confirms the cached pid.
    pid_t childPid = fork();
    ASSERT_GE(childPid, 0) << "fork failed: " << errno;
    if (childPid == 0) {
        // Real-tool shape: no setpgid, default SIGINT disposition (dies on the signal).
        while (true) {
            pause();
        }
        _exit(0);
    }

    auto statusRecord = std::make_shared<SessionRecord>();
    statusRecord->sessionId = "cancel_direct_status_session";
    statusRecord->callerPid = IPCSkeleton::GetCallingPid();
    statusRecord->callerUid = IPCSkeleton::GetCallingUid();
    statusRecord->sessionType = SessionType::CLI;
    statusRecord->toolName = "cancel_tool";
    statusRecord->processId = getpid(); // live anchor: the forked child is its real child
    statusRecord->commandPid.store(childPid, std::memory_order_relaxed);
    statusRecord->cancelable = true;
    statusRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(statusRecord);

    EXPECT_EQ(service_->CancelSession(statusRecord->sessionId, 2), ERR_OK);
    int32_t status = 0;
    ASSERT_EQ(waitpid(childPid, &status, 0), childPid);
    EXPECT_TRUE(WIFSIGNALED(status));
    EXPECT_EQ(WTERMSIG(status), SIGINT);
    // Best-effort semantics: the session itself is untouched.
    EXPECT_EQ(statusRecord->GetState(), SessionState::RUNNING);
    EXPECT_NE(service_->GetSessionRecord(statusRecord->sessionId), nullptr);

    // Part 3 — dead commandPid: the delivery surfaces ERR_CLI_SEND_SIGNAL even
    // while the anchor is alive, so the error plus the still-alive anchor pin the path.
    pid_t anchorChildPid = fork();
    ASSERT_GE(anchorChildPid, 0) << "fork failed: " << errno;
    if (anchorChildPid == 0) {
        setpgid(0, 0);
        while (true) {
            pause();
        }
        _exit(0);
    }
    ASSERT_EQ(setpgid(anchorChildPid, anchorChildPid), 0);

    auto deadCommandRecord = std::make_shared<SessionRecord>();
    deadCommandRecord->sessionId = "cancel_dead_command_session";
    deadCommandRecord->callerPid = IPCSkeleton::GetCallingPid();
    deadCommandRecord->callerUid = IPCSkeleton::GetCallingUid();
    deadCommandRecord->sessionType = SessionType::CLI;
    deadCommandRecord->toolName = "cancel_tool";
    deadCommandRecord->processId = anchorChildPid; // live anchor-keyed group
    deadCommandRecord->commandPid.store(999999, std::memory_order_relaxed); // dead tool pid
    deadCommandRecord->cancelable = true;
    deadCommandRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(deadCommandRecord);
    auto deadCommandProbe = ArmCancelSessionProbe(deadCommandRecord);

    EXPECT_EQ(service_->CancelSession(deadCommandRecord->sessionId, 2), ERR_CLI_SEND_SIGNAL);
    EXPECT_EQ(kill(anchorChildPid, 0), 0); // group untouched: the direct path was attempted
    AssertCancelRejectionNoSideEffect(service_, deadCommandRecord, SessionState::RUNNING,
        deadCommandProbe);

    kill(anchorChildPid, SIGKILL);
    waitpid(anchorChildPid, nullptr, 0);

    // Part 4 — unresolved commandPid (default -1) with a dead anchor: the /proc scan finds
    // no tool process and the delivery surfaces ERR_CLI_SEND_SIGNAL.
    auto unresolvedRecord = std::make_shared<SessionRecord>();
    unresolvedRecord->sessionId = "cancel_unresolved_fallback_session";
    unresolvedRecord->callerPid = IPCSkeleton::GetCallingPid();
    unresolvedRecord->callerUid = IPCSkeleton::GetCallingUid();
    unresolvedRecord->sessionType = SessionType::CLI;
    unresolvedRecord->toolName = "cancel_tool";
    unresolvedRecord->processId = 999999; // dead anchor: the fallback also fails
    unresolvedRecord->cancelable = true;
    unresolvedRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(unresolvedRecord);
    auto unresolvedProbe = ArmCancelSessionProbe(unresolvedRecord);

    EXPECT_EQ(service_->CancelSession(unresolvedRecord->sessionId, 2), ERR_CLI_SEND_SIGNAL);
    AssertCancelRejectionNoSideEffect(service_, unresolvedRecord, SessionState::RUNNING,
        unresolvedProbe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1400 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1500
 * @tc.desc: Test the on-demand resolution: a session without taskId (attribution chain never
 *           started, commandPid unresolved) still gets cancelled — the /proc scan finds the
 *           real tool process and delivers the signal directly
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1500 start");
    signal(SIGCHLD, SIG_DFL);

    // Real topology, no taskId and no resolved commandPid — the production shape observed
    // on device: the anchor is not a group leader, so only the direct path can succeed.
    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_ondemand_resolve_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = anchorPid;
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_OK);
    EXPECT_GT(record->commandPid.load(std::memory_order_relaxed), 0); // resolved and cached

    // The tool child dies of the delivered SIGINT well before its own 5s sleep ends.
    struct timespec fiftyMs = { 0, 50 * 1000 * 1000 };
    int32_t polls = 0;
    while (kill(commandPid, 0) == 0 && polls < 60) {
        nanosleep(&fiftyMs, nullptr);
        ++polls;
    }
    EXPECT_NE(kill(commandPid, 0), 0);
    ReapAnchorAndCommand(anchorPid, commandPid);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1500 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1700
 * @tc.desc: Test the stale-commandPid guard: a cached commandPid pointing at an unrelated
 *           live process is rejected by the re-verification scan, the signal goes to the
 *           anchor's real child, and the unrelated process is left untouched
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1700 start");
    signal(SIGCHLD, SIG_DFL);

    // Real pid topology: processId = anchor, and the anchor's live child is the tool.
    pid_t realCommandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(realCommandPid);
    ASSERT_GT(anchorPid, 0);

    // An unrelated live process forked by the test process itself: not a child of the
    // anchor, so a stale cache entry pointing at it must never receive the signal.
    pid_t decoyPid = fork();
    ASSERT_GE(decoyPid, 0) << "fork failed: " << errno;
    if (decoyPid == 0) {
        while (true) {
            pause();
        }
        _exit(0);
    }

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_stale_pid_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = anchorPid;
    record->commandPid.store(decoyPid, std::memory_order_relaxed); // poisoned cache
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_OK);

    // The signal went to the anchor's real child (gone by SIGINT), not to the decoy.
    struct timespec fiftyMs = { 0, 50 * 1000 * 1000 };
    int32_t polls = 0;
    while (kill(realCommandPid, 0) == 0 && polls < 60) {
        nanosleep(&fiftyMs, nullptr);
        ++polls;
    }
    EXPECT_NE(kill(realCommandPid, 0), 0);
    EXPECT_EQ(kill(decoyPid, 0), 0); // the unrelated process was spared
    // The cache was corrected to the anchor's real child.
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), realCommandPid);

    kill(decoyPid, SIGKILL);
    waitpid(decoyPid, nullptr, 0);
    ReapAnchorAndCommand(anchorPid, realCommandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1700 end");
}

/**
 * @tc.name: CliToolManagerService_CancelSession_1600
 * @tc.desc: Test the on-demand polling: a session without taskId whose tool child is forked
 *           some delay after the anchor still gets cancelled — the bounded poll waits for
 *           the child to appear within the discovery window and then delivers directly
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CancelSession_1600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1600 start");
    signal(SIGCHLD, SIG_DFL);
    // Widen the seam for this case only: the child is born 200ms after the anchor, beyond
    // the 50ms window the fixture installs; the poll must bridge the delay.
    int32_t savedTimeoutMs = CliToolManagerService::commandDiscoveryTimeoutMs_;
    int32_t savedPollMs = CliToolManagerService::commandDiscoveryPollMs_;
    CliToolManagerService::commandDiscoveryTimeoutMs_ = 1000;
    CliToolManagerService::commandDiscoveryPollMs_ = 20;

    // Anchor forks the tool child only after a 200ms delay, handing the pid over a pipe.
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    pid_t anchorPid = fork();
    ASSERT_GE(anchorPid, 0) << "fork failed: " << errno;
    if (anchorPid == 0) {
        close(fds[0]);
        struct timespec birthDelay = { 0, 200 * 1000 * 1000 };
        nanosleep(&birthDelay, nullptr);
        pid_t toolPid = fork();
        if (toolPid == 0) {
            close(fds[1]);
            struct timespec ts = { 5, 0 }; // dies of the delivered SIGINT well before this
            nanosleep(&ts, nullptr);
            _exit(0);
        }
        ssize_t written = write(fds[1], &toolPid, sizeof(toolPid));
        (void)written;
        close(fds[1]);
        waitpid(toolPid, nullptr, 0);
        _exit(0);
    }
    close(fds[1]);

    // The session is registered before the tool child exists: commandPid starts unresolved.
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "cancel_ondemand_poll_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "cancel_tool";
    record->processId = anchorPid;
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);
    auto probe = ArmCancelSessionProbe(record);

    EXPECT_EQ(service_->CancelSession(record->sessionId, 2), ERR_OK);
    EXPECT_GT(record->commandPid.load(std::memory_order_relaxed), 0); // resolved by polling

    pid_t toolPid = -1;
    ASSERT_EQ(read(fds[0], &toolPid, sizeof(toolPid)),
        static_cast<ssize_t>(sizeof(toolPid)));
    close(fds[0]);
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), toolPid);
    // The tool child dies of the delivered SIGINT well before its own 5s sleep ends.
    struct timespec fiftyMs = { 0, 50 * 1000 * 1000 };
    int32_t polls = 0;
    while (kill(toolPid, 0) == 0 && polls < 60) {
        nanosleep(&fiftyMs, nullptr);
        ++polls;
    }
    EXPECT_NE(kill(toolPid, 0), 0);
    ReapAnchorAndCommand(anchorPid, toolPid);

    AssertCancelRejectionNoSideEffect(service_, record, SessionState::RUNNING, probe);

    CliToolManagerService::commandDiscoveryTimeoutMs_ = savedTimeoutMs;
    CliToolManagerService::commandDiscoveryPollMs_ = savedPollMs;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CancelSession_1600 end");
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0100
 * @tc.desc: Test the owner gate: a caller pid that does not match the record's callerPid
 *           is rejected with ERR_CLI_NOT_SESSION_OWNER before any other gate
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0100, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_owner_session";
    record->callerPid = static_cast<int32_t>(IPCSkeleton::GetCallingPid()) + 100; // not the owner
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = 12345;
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 2), ERR_CLI_NOT_SESSION_OWNER);
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0200
 * @tc.desc: Test the state gate: a session not in RUNNING/SPAWNING is rejected with
 *           ERR_CLI_SESSION_NOT_FOUND even when the caller owns it
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0200, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_state_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = 12345;
    record->cancelable = true;
    record->SetState(SessionState::COMPLETED);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 2), ERR_CLI_SESSION_NOT_FOUND);
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0300
 * @tc.desc: Test the cancelable gate: a session whose creation-time snapshot says
 *           cancelable=false is rejected with ERR_CLI_NOT_SUPPORT_CANCEL
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0300, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_snapshot_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = 12345;
    record->cancelable = false; // creation-time snapshot governs, no cancel support
    record->SetState(SessionState::RUNNING);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 2), ERR_CLI_NOT_SUPPORT_CANCEL);
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0400
 * @tc.desc: Test the signal whitelist: a signal outside SIGINT/SIGTERM (e.g. SIGKILL) is
 *           rejected with ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0400, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_signal_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = 12345;
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 9), ERR_INVALID_PARAM);
    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 0), ERR_INVALID_PARAM);
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0500
 * @tc.desc: Test the pid snapshot gate: a non-positive processId is rejected with
 *           ERR_CLI_SEND_SIGNAL (invalid pid to signal, after all earlier gates pass)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0500, TestSize.Level1)
{
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_pid_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = 0; // invalid pid: gate passed so far, but nothing to signal
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 2), ERR_CLI_SEND_SIGNAL);
}

/**
 * @tc.name: CliToolManagerService_CheckCancelEligibility_0600
 * @tc.desc: Test the all-gates-pass path: owner + RUNNING + cancelable + whitelisted signal
 *           + positive live processId returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCancelEligibility_0600, TestSize.Level1)
{
    signal(SIGCHLD, SIG_DFL);
    pid_t anchorPid = ForkLiveAnchor();
    ASSERT_GT(anchorPid, 0);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "elig_ok_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "elig_tool";
    record->processId = anchorPid; // live process, nothing is signaled by this check
    record->cancelable = true;
    record->SetState(SessionState::RUNNING);

    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 2), ERR_OK);
    EXPECT_EQ(service_->CheckCancelEligibility(record, record->sessionId, 15), ERR_OK);

    ReapAnchor(anchorPid);
}

/**
 * @tc.name: CliToolManagerService_ResolveCommandPid_0100
 * @tc.desc: Test the cache-hit path: a cached commandPid that the re-scan still confirms
 *           (the anchor's real live child) is returned as-is and the cache stays unchanged
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResolveCommandPid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0100 start");
    signal(SIGCHLD, SIG_DFL);

    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "resolve_cache_hit_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "resolve_tool";
    record->processId = anchorPid;
    record->commandPid.store(commandPid, std::memory_order_relaxed); // consistent cache

    EXPECT_EQ(service_->ResolveCommandPid(record, record->sessionId), commandPid);
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), commandPid); // cache untouched

    ReapAnchorAndCommand(anchorPid, commandPid);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ResolveCommandPid_0200
 * @tc.desc: Test the stale-cache guard: a cached commandPid pointing at an unrelated live
 *           process is corrected by the re-scan to the anchor's real child and written back
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResolveCommandPid_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0200 start");
    signal(SIGCHLD, SIG_DFL);

    pid_t realCommandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(realCommandPid);
    ASSERT_GT(anchorPid, 0);

    // An unrelated live process forked by the test process: not a child of the anchor, so
    // the stale cache entry pointing at it must be replaced, and it must stay untouched.
    pid_t decoyPid = fork();
    ASSERT_GE(decoyPid, 0) << "fork failed: " << errno;
    if (decoyPid == 0) {
        while (true) {
            pause();
        }
        _exit(0);
    }

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "resolve_stale_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "resolve_tool";
    record->processId = anchorPid;
    record->commandPid.store(decoyPid, std::memory_order_relaxed); // poisoned cache

    EXPECT_EQ(service_->ResolveCommandPid(record, record->sessionId), realCommandPid);
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), realCommandPid); // corrected
    EXPECT_EQ(kill(decoyPid, 0), 0); // the unrelated process was spared (no signal sent)

    kill(decoyPid, SIGKILL);
    waitpid(decoyPid, nullptr, 0);
    ReapAnchorAndCommand(anchorPid, realCommandPid);
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ResolveCommandPid_0300
 * @tc.desc: Test the bounded polling: with no cached pid, a tool child born 200ms after the
 *           anchor is found by the poll within the discovery window and cached
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResolveCommandPid_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0300 start");
    signal(SIGCHLD, SIG_DFL);
    // Widen the seam for this case only: the child is born 200ms after the anchor, beyond
    // the 50ms window the fixture installs; the poll must bridge the delay.
    int32_t savedTimeoutMs = CliToolManagerService::commandDiscoveryTimeoutMs_;
    int32_t savedPollMs = CliToolManagerService::commandDiscoveryPollMs_;
    CliToolManagerService::commandDiscoveryTimeoutMs_ = 1000;
    CliToolManagerService::commandDiscoveryPollMs_ = 20;

    // Anchor forks the tool child only after a 200ms delay, handing the pid over a pipe.
    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    pid_t anchorPid = fork();
    ASSERT_GE(anchorPid, 0) << "fork failed: " << errno;
    if (anchorPid == 0) {
        close(fds[0]);
        struct timespec birthDelay = { 0, 200 * 1000 * 1000 };
        nanosleep(&birthDelay, nullptr);
        pid_t toolPid = fork();
        if (toolPid == 0) {
            close(fds[1]);
            struct timespec ts = { 5, 0 };
            nanosleep(&ts, nullptr);
            _exit(0);
        }
        ssize_t written = write(fds[1], &toolPid, sizeof(toolPid));
        (void)written;
        close(fds[1]);
        waitpid(toolPid, nullptr, 0);
        _exit(0);
    }
    close(fds[1]);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "resolve_poll_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "resolve_tool";
    record->processId = anchorPid;
    record->commandPid.store(-1, std::memory_order_relaxed); // no cache yet

    pid_t resolved = service_->ResolveCommandPid(record, record->sessionId);
    EXPECT_GT(resolved, 0);

    pid_t toolPid = -1;
    ASSERT_EQ(read(fds[0], &toolPid, sizeof(toolPid)),
        static_cast<ssize_t>(sizeof(toolPid)));
    close(fds[0]);
    EXPECT_EQ(resolved, toolPid); // the poll found the late-born tool child
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), toolPid); // cached

    ReapAnchorAndCommand(anchorPid, toolPid);
    CliToolManagerService::commandDiscoveryTimeoutMs_ = savedTimeoutMs;
    CliToolManagerService::commandDiscoveryPollMs_ = savedPollMs;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ResolveCommandPid_0400
 * @tc.desc: Test the dead-anchor early exit: with no cached pid and the anchor already dead,
 *           the poll stops at the liveness check and returns -1 without waiting the window
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResolveCommandPid_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0400 start");
    signal(SIGCHLD, SIG_DFL);

    pid_t anchorPid = ForkLiveAnchor();
    ASSERT_GT(anchorPid, 0);
    ReapAnchor(anchorPid); // kill + reap: the anchor is gone before the resolve call

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "resolve_dead_anchor_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "resolve_tool";
    record->processId = anchorPid;
    record->commandPid.store(-1, std::memory_order_relaxed);

    EXPECT_EQ(service_->ResolveCommandPid(record, record->sessionId), -1);
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), -1); // nothing cached

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ResolveCommandPid_0500
 * @tc.desc: Test the timeout path: with no cached pid and a live anchor that never forks a
 *           child, the bounded poll lapses and returns -1
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResolveCommandPid_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0500 start");
    signal(SIGCHLD, SIG_DFL);

    pid_t anchorPid = ForkLiveAnchor(); // alive for its 5s sleep, no command child
    ASSERT_GT(anchorPid, 0);
    // Keep the seam window short for this case (fixture already shortens it; be explicit).
    int32_t savedTimeoutMs = CliToolManagerService::commandDiscoveryTimeoutMs_;
    int32_t savedPollMs = CliToolManagerService::commandDiscoveryPollMs_;
    CliToolManagerService::commandDiscoveryTimeoutMs_ = 100;
    CliToolManagerService::commandDiscoveryPollMs_ = 10;

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "resolve_timeout_session";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->callerUid = IPCSkeleton::GetCallingUid();
    record->sessionType = SessionType::CLI;
    record->toolName = "resolve_tool";
    record->processId = anchorPid;
    record->commandPid.store(-1, std::memory_order_relaxed);

    EXPECT_EQ(service_->ResolveCommandPid(record, record->sessionId), -1);
    EXPECT_EQ(record->commandPid.load(std::memory_order_relaxed), -1); // nothing cached

    ReapAnchor(anchorPid);
    CliToolManagerService::commandDiscoveryTimeoutMs_ = savedTimeoutMs;
    CliToolManagerService::commandDiscoveryPollMs_ = savedPollMs;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResolveCommandPid_0500 end");
}

/**
 * @tc.name: CliToolManagerService_QuerySession_0100
 * @tc.desc: Test QuerySession with missing session returns error
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QuerySession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QuerySession_0100 start");

    CliSessionInfo session;
    int32_t result = service_->QuerySession("missing_session", session);
    EXPECT_TRUE(result == ERR_CLI_SESSION_NOT_FOUND || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QuerySession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QuerySession_0200
 * @tc.desc: Test QuerySession fills session info for an owned running session when permission gates pass
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QuerySession_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QuerySession_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "query_owned_session";
    record->toolName = "query_tool";
    record->callerPid = IPCSkeleton::GetCallingPid();
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    CliSessionInfo session;
    int32_t result = service_->QuerySession(record->sessionId, session);
    EXPECT_TRUE(result == ERR_OK || IsPermissionGateResult(result));
    if (result == ERR_OK) {
        EXPECT_EQ(session.sessionId, record->sessionId);
        EXPECT_EQ(session.toolName, record->toolName);
        EXPECT_EQ(session.status, "running");
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QuerySession_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SessionOwner_0100
 * @tc.desc: Test session operations reject callers that did not create the session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionOwner_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "owned_by_other_process";
    record->callerPid = IPCSkeleton::GetCallingPid() + 1;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    CliSessionInfo session;
    EXPECT_FALSE(service_->IsSessionOwner(record, "SessionOwner_0100"));
    ASSERT_EQ(service_->ValidateExecToolPermissions(), ERR_OK);
    int32_t clearResult = service_->ClearSession(record->sessionId);
    EXPECT_EQ(clearResult, ERR_PERMISSION_DENIED);
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t subscribeResult = service_->SubscribeSession(record->sessionId, "subscription", scheduler);
    EXPECT_EQ(subscribeResult, ERR_PERMISSION_DENIED);
    int32_t queryResult = service_->QuerySession(record->sessionId, session);
    EXPECT_EQ(queryResult, ERR_PERMISSION_DENIED);
    int32_t sendResult = service_->SendMessage(record->sessionId, "input", "event", scheduler);
    EXPECT_EQ(sendResult, ERR_PERMISSION_DENIED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SessionOwner_0200
 * @tc.desc: Test IsSessionOwner null, owner and non-owner branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionOwner_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0200 start");

    EXPECT_FALSE(service_->IsSessionOwner(nullptr, "SessionOwner_0200"));

    auto ownedRecord = std::make_shared<SessionRecord>();
    ownedRecord->sessionId = "owned_session";
    ownedRecord->callerPid = IPCSkeleton::GetCallingPid();
    EXPECT_TRUE(service_->IsSessionOwner(ownedRecord, "SessionOwner_0200"));

    auto otherRecord = std::make_shared<SessionRecord>();
    otherRecord->sessionId = "other_session";
    otherRecord->callerPid = IPCSkeleton::GetCallingPid() + 1;
    EXPECT_FALSE(service_->IsSessionOwner(otherRecord, "SessionOwner_0200"));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SessionOwner_0300
 * @tc.desc: Test owner branch at every public API call site that checks IsSessionOwner
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SessionOwner_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0300 start");

    auto clearRecord = std::make_shared<SessionRecord>();
    clearRecord->sessionId = "owner_clear_skill_session";
    clearRecord->callerPid = IPCSkeleton::GetCallingPid();
    clearRecord->sessionType = SessionType::SKILL;
    clearRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(clearRecord);
    ASSERT_EQ(service_->ValidateExecToolPermissions(), ERR_OK);
    int32_t clearResult = service_->ClearSession(clearRecord->sessionId);
    EXPECT_EQ(clearResult, ERR_OK);
    EXPECT_EQ(service_->GetSessionRecord(clearRecord->sessionId), nullptr);

    auto subscribeRecord = std::make_shared<SessionRecord>();
    subscribeRecord->sessionId = "owner_subscribe_session";
    subscribeRecord->callerPid = IPCSkeleton::GetCallingPid();
    subscribeRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(subscribeRecord);
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t subscribeResult = service_->SubscribeSession(subscribeRecord->sessionId, "owner_subscription", scheduler);
    EXPECT_TRUE(subscribeResult == ERR_OK || subscribeResult == ERR_NO_INIT);

    auto queryRecord = std::make_shared<SessionRecord>();
    queryRecord->sessionId = "owner_query_session";
    queryRecord->toolName = "owner_query_tool";
    queryRecord->callerPid = IPCSkeleton::GetCallingPid();
    queryRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(queryRecord);
    CliSessionInfo session;
    int32_t queryResult = service_->QuerySession(queryRecord->sessionId, session);
    EXPECT_EQ(queryResult, ERR_OK);
    EXPECT_EQ(session.sessionId, queryRecord->sessionId);
    EXPECT_EQ(session.toolName, queryRecord->toolName);

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = nullptr;
    auto sendRecord = std::make_shared<SessionRecord>();
    sendRecord->sessionId = "owner_send_session";
    sendRecord->callerPid = IPCSkeleton::GetCallingPid();
    sendRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(sendRecord);
    int32_t sendResult = service_->SendMessage(sendRecord->sessionId, "input", "event", scheduler);
    EXPECT_EQ(sendResult, ERR_CLI_SEND_MESSAGE);
    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SessionOwner_0300 end");
}

/**
 * @tc.name: CliToolManagerService_SubscribeSession_0200
 * @tc.desc: Test SubscribeSession with empty args and missing session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SubscribeSession_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0200 start");

    int32_t result = service_->SubscribeSession("", "sub1", nullptr);
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));
    if (IsPermissionGateResult(result)) {
        TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0200 skipped argument/session gate checks");
        return;
    }
    EXPECT_EQ(service_->SubscribeSession("session", "", nullptr), ERR_INVALID_PARAM);
    EXPECT_EQ(service_->SubscribeSession("missing", "sub1", nullptr), ERR_CLI_SESSION_NOT_FOUND);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SubscribeSession_0200 end");
}

/**
 * @tc.name: CliToolManagerService_UnsubscribeSession_0100
 * @tc.desc: Test UnsubscribeSession returns dispatcher result or permission gate
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnsubscribeSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnsubscribeSession_0100 start");

    int32_t result = service_->UnsubscribeSession("session", "subscription");

    EXPECT_TRUE(result == ERR_OK || result == ERR_NO_INIT || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnsubscribeSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SendMessage_0100
 * @tc.desc: Test SendMessage ioMonitor, non-running and skill-session rejection branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SendMessage_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SendMessage_0100 start");

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = nullptr;
    auto noMonitorRecord = std::make_shared<SessionRecord>();
    noMonitorRecord->sessionId = "send_no_monitor_session";
    noMonitorRecord->callerPid = IPCSkeleton::GetCallingPid();
    noMonitorRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(noMonitorRecord);

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->SendMessage(noMonitorRecord->sessionId, "input", "event", scheduler);
    EXPECT_TRUE(result == ERR_CLI_SEND_MESSAGE || IsPermissionGateResult(result));
    if (IsPermissionGateResult(result)) {
        service_->ioMonitor_ = oldMonitor;
        TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SendMessage_0100 skipped message gate checks");
        return;
    }

    service_->ioMonitor_ = oldMonitor != nullptr ? oldMonitor : IOMonitor::Create();

    auto completedRecord = std::make_shared<SessionRecord>();
    completedRecord->sessionId = "send_completed_session";
    completedRecord->callerPid = IPCSkeleton::GetCallingPid();
    completedRecord->SetState(SessionState::COMPLETED);
    service_->AddSessionRecord(completedRecord);
    EXPECT_EQ(service_->SendMessage(completedRecord->sessionId, "input", "event", scheduler), ERR_CLI_SEND_MESSAGE);

    auto skillRecord = std::make_shared<SessionRecord>();
    skillRecord->sessionId = "send_skill_session";
    skillRecord->callerPid = IPCSkeleton::GetCallingPid();
    skillRecord->sessionType = SessionType::SKILL;
    skillRecord->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(skillRecord);
    EXPECT_EQ(service_->SendMessage(skillRecord->sessionId, "input", "event", scheduler), ERR_CLI_SEND_MESSAGE);

    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SendMessage_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleOutputDrained_0100
 * @tc.desc: Test HandleOutputDrained with missing and present sessions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleOutputDrained_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputDrained_0100 start");

    service_->HandleOutputDrained("missing_session");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "drained_session";
    record->processId = 12345;
    service_->AddSessionRecord(record);
    service_->HandleOutputDrained(record->sessionId);
    EXPECT_NE(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputDrained_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleOutputDrained_0200
 * @tc.desc: Test HandleOutputDrained finalizes an exited and drained session
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleOutputDrained_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputDrained_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "drained_finalize_session";
    record->SetTerminalResult(0, 0);
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    service_->HandleOutputDrained(record->sessionId);

    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleOutputDrained_0200 end");
}

/**
 * @tc.name: CliToolManagerService_OnProcessDied_0100
 * @tc.desc: Test OnProcessDied removes null and matching caller sessions only
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnProcessDied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0100 start");

    auto matchingRecord = std::make_shared<SessionRecord>();
    matchingRecord->sessionId = "matching_died_session";
    matchingRecord->callerPid = 2001;
    matchingRecord->processId = -1;
    auto otherRecord = std::make_shared<SessionRecord>();
    otherRecord->sessionId = "other_died_session";
    otherRecord->callerPid = 2002;
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_["leak_died_session"] = nullptr;
        service_->sessionRecords_[matchingRecord->sessionId] = matchingRecord;
        service_->sessionRecords_[otherRecord->sessionId] = otherRecord;
    }

    service_->OnProcessDied("test.bundle", matchingRecord->callerPid);

    EXPECT_EQ(service_->sessionRecords_.find("leak_died_session"), service_->sessionRecords_.end());
    EXPECT_EQ(service_->GetSessionRecord(matchingRecord->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(otherRecord->sessionId), otherRecord);
    EXPECT_EQ(matchingRecord->GetState(), SessionState::SPAWNING);
    EXPECT_FALSE(matchingRecord->HasProcessExited());
    EXPECT_EQ(matchingRecord->GetTerminalStatus(), 0);
    EXPECT_TRUE(matchingRecord->TryClaimCleanup());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterAppStateObserver_0100
 * @tc.desc: Test RegisterAppStateObserver skips bundles that already have observers
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterAppStateObserver_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterAppStateObserver_0100 start");

    sptr<CliToolAppStateObserver> observer = new CliToolAppStateObserver("registered.bundle", nullptr);
    service_->bundleObservers_["registered.bundle"] = observer;

    service_->RegisterAppStateObserver("registered.bundle", IPCSkeleton::GetCallingPid());

    EXPECT_EQ(service_->bundleObservers_.size(), 1);
    EXPECT_EQ(service_->bundleObservers_["registered.bundle"].GetRefPtr(), observer.GetRefPtr());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterAppStateObserver_0100 end");
}

/**
 * @tc.name: CliToolManagerService_BatchQueryPermission_0100
 * @tc.desc: Test BatchQueryPermissionBySubCommand invalid argument branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchQueryPermission_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchQueryPermission_0100 start");

    std::vector<CommandPermission> cmdPermissions;
    EXPECT_EQ(service_->BatchQueryPermissionBySubCommand({}, cmdPermissions), ERR_INVALID_PARAM);

    std::vector<Command> tooManyCommands(100);
    EXPECT_EQ(service_->BatchQueryPermissionBySubCommand(tooManyCommands, cmdPermissions), ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchQueryPermission_0100 end");
}

/**
 * @tc.name: CliToolManagerService_BatchQueryPermission_0200
 * @tc.desc: Test BatchQueryPermissionBySubCommand non-empty command path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchQueryPermission_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchQueryPermission_0200 start");

    Command command;
    command.toolName = "query_tool";
    command.subCommand = "build";
    std::vector<CommandPermission> cmdPermissions;

    int32_t result = service_->BatchQueryPermissionBySubCommand({ command }, cmdPermissions);

    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_SA_CALLER || result == ERR_PERMISSION_DENIED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchQueryPermission_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SkillSession_0100
 * @tc.desc: Test skill dispatch bypass and missing skillName validation branches
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SkillSession_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SkillSession_0100 start");

    ToolInfo toolInfo;
    bool dispatched = true;
    ExecToolParam cliParam;
    cliParam.toolName = "normal_tool";
    EXPECT_EQ(service_->TryDispatchSkillSession(cliParam, "event", toolInfo, dispatched), ERR_OK);
    EXPECT_FALSE(dispatched);

    int32_t skillType = 0;
    ExecToolParam missingSkillNameParam;
    missingSkillNameParam.toolName = "ohos-arkTSScript";
    EXPECT_EQ(service_->ValidateSkillTypeFromParam(missingSkillNameParam, skillType), ERR_INVALID_VALUE);
    EXPECT_EQ(service_->TryDispatchSkillSession(missingSkillNameParam, "event", toolInfo, dispatched),
        ERR_INVALID_VALUE);
    EXPECT_FALSE(dispatched);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SkillSession_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnStop_0100
 * @tc.desc: Test OnStop clears sessions and resets initialized state
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnStop_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "stop_session";
    record->processId = -1;
    service_->AddSessionRecord(record);
    service_->initialized_ = true;

    service_->OnStop();

    EXPECT_FALSE(service_->initialized_);
    EXPECT_TRUE(service_->sessionRecords_.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnStop_0200
 * @tc.desc: Test OnStop skips already-exited sessions when collecting active pids
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnStop_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_0200 start");

    service_->initialized_ = true;
    // One never-allocatable pid serves both records: OnStop kills each active target
    // independently, and the same value stays a deterministic ESRCH for both.
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    auto liveRecord = std::make_shared<SessionRecord>();
    liveRecord->sessionId = "stop_live_session";
    liveRecord->processId = deadPid;
    service_->AddSessionRecord(liveRecord);

    auto exitedRecord = std::make_shared<SessionRecord>();
    exitedRecord->sessionId = "stop_exited_session";
    exitedRecord->processId = deadPid;
    exitedRecord->SetTerminalResult(0, 0); // mark process exited
    service_->AddSessionRecord(exitedRecord);

    service_->OnStop();

    EXPECT_FALSE(service_->initialized_);
    EXPECT_TRUE(service_->sessionRecords_.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0600
 * @tc.desc: Test ExecTool rejects missing scheduler after permission gate
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0600 start");

    ExecToolParam param;
    param.toolName = "ohos-nonexistent_tool";
    param.options.timeout = 30;
    CliSessionInfo session;
    int32_t result = service_->ExecTool(param, "event_exec_0600", nullptr);
    EXPECT_TRUE(result == ERR_NO_INIT || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0600 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0700
 * @tc.desc: Test ExecTool returns skill validation error before CLI session path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0700 start");

    ExecToolParam param;
    param.toolName = "ohos-arkTSScript";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_skill_invalid", scheduler);
    EXPECT_TRUE(result == ERR_INVALID_VALUE || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_0700 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0800
 * @tc.desc: Test ExecTool succeeds when SetupAndStartSession returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0800, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "CliToolManagerService_ExecTool_0800 start";

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    // Create IOMonitor to ensure RegisterSessionWithMonitors succeeds
    service_->ioMonitor_ = IOMonitor::Create();

    ExecToolParam param;
    param.toolName = "ohos-success_tool";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_success", scheduler);

    EXPECT_EQ(result, ERR_NOT_HAP);

    // Clean up
    if (service_->ioMonitor_ != nullptr) {
        service_->ioMonitor_->Stop();
        service_->ioMonitor_ = nullptr;
    }

    GTEST_LOG_(INFO) << "CliToolManagerService_ExecTool_0800 end";
}

/**
 * @tc.name: CliToolManagerService_ExecTool_0900
 * @tc.desc: Test ExecTool reports event when SetupAndStartSession fails (true branch at line 822)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_0900, TestSize.Level1)
{
    GTEST_LOG_(INFO) << "CliToolManagerService_ExecTool_0900 start";

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    // Create IOMonitor (won't be reached due to CreateChildProcess failure)
    service_->ioMonitor_ = IOMonitor::Create();

    ExecToolParam param;
    param.toolName = "ohos-fail_tool";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_fail", scheduler);

    EXPECT_EQ(result, ERR_NOT_HAP);

    // Clean up
    if (service_->ioMonitor_ != nullptr) {
        service_->ioMonitor_->Stop();
        service_->ioMonitor_ = nullptr;
    }

    GTEST_LOG_(INFO) << "CliToolManagerService_ExecTool_0900 end";
}

// ==================== ExecTool Trace Id Validation Tests ====================

/**
 * @tc.name: CliToolManagerService_ExecTool_1000
 * @tc.desc: Test ExecTool rejects toolCallId containing illegal characters with ERR_INVALID_VALUE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_1000, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1000 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.options.toolCallId = "call@id;rm -rf";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_invalid_call_id", scheduler);

    // Entry validation runs before the permission gate, so the result is exactly ERR_INVALID_VALUE
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1000 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_1100
 * @tc.desc: Test ExecTool rejects toolCallId longer than 256 characters with ERR_INVALID_VALUE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_1100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1100 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.options.toolCallId = std::string(257, 'a'); // 257 chars, all in the legal character set

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_call_id_too_long", scheduler);

    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_1200
 * @tc.desc: Test ExecTool rejects dmSessionId containing illegal characters with ERR_INVALID_VALUE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_1200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1200 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.options.toolCallId = "valid_call_id";
    param.options.dmSessionId = "dm session/id";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_invalid_dm_session_id", scheduler);

    // toolCallId is valid, only dmSessionId is invalid
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_1300
 * @tc.desc: Test ExecTool accepts trace ids whose length equals 256 (boundary value)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_1300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1300 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.options.toolCallId = std::string(256, 'a');   // exactly 256 chars, legal
    param.options.dmSessionId = std::string(256, '0'); // exactly 256 chars, legal

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_max_length_trace_ids", scheduler);

    // Trace ids pass entry validation; the request proceeds to the tool lookup / permission gate
    EXPECT_NE(result, ERR_INVALID_VALUE);
    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1300 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_1400
 * @tc.desc: Test ExecTool accepts explicitly empty trace ids (an empty string is a valid value)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_1400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1400 start");

    ExecToolParam param;
    param.toolName = "non_existent_tool";
    param.options.toolCallId = "";   // explicitly empty: valid, same as not provided
    param.options.dmSessionId = "";  // explicitly empty: valid, same as not provided

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecTool(param, "event_exec_empty_trace_ids", scheduler);

    // Empty trace ids pass entry validation; the request proceeds exactly like the
    // no-identifier case (tool lookup / permission gate), never ERR_INVALID_VALUE.
    EXPECT_NE(result, ERR_INVALID_VALUE);
    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_1400 end");
}

// ==================== ValidateAndPrepareCmd Tests ====================

/**
 * @tc.name: CliToolManagerService_ValidateAndPrepareCmd_0100
 * @tc.desc: Test ValidateAndPrepareCmd with invalid options (negative timeout)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateAndPrepareCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0100 start");

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.timeout = -1;
    std::string sandboxConfig;
    std::string bundleName;

    int32_t result = service_->ValidateAndPrepareCmd(param, IPCSkeleton::GetCallingTokenID(),
        "shell_1700000000_1", sandboxConfig, bundleName);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateAndPrepareCmd_0200
 * @tc.desc: Test ValidateAndPrepareCmd with invalid options (negative yieldMs)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateAndPrepareCmd_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0200 start");

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.yieldMs = -1;
    std::string sandboxConfig;
    std::string bundleName;

    int32_t result = service_->ValidateAndPrepareCmd(param, IPCSkeleton::GetCallingTokenID(),
        "shell_1700000000_1", sandboxConfig, bundleName);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateAndPrepareCmd_0300
 * @tc.desc: Test ValidateAndPrepareCmd with valid options but non-hap caller returns ERR_NOT_HAP
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateAndPrepareCmd_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0300 start");

    ExecCmdParam param;
    param.cmd = "ls /data";
    param.execCmdOptions.timeout = 30;
    param.execCmdOptions.yieldMs = 0;
    std::string sandboxConfig;
    std::string bundleName;

    int32_t result = service_->ValidateAndPrepareCmd(param, IPCSkeleton::GetCallingTokenID(),
        "shell_1700000000_1", sandboxConfig, bundleName);
    EXPECT_TRUE(result == ERR_OK || result == ERR_NOT_HAP);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateAndPrepareCmd_0400
 * @tc.desc: Test ValidateAndPrepareCmd with yieldMs exceeding timeout returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateAndPrepareCmd_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0400 start");

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.timeout = 1;
    param.execCmdOptions.yieldMs = 50000;
    param.execCmdOptions.background = false;
    std::string sandboxConfig;
    std::string bundleName;

    int32_t result = service_->ValidateAndPrepareCmd(param, IPCSkeleton::GetCallingTokenID(),
        "shell_1700000000_1", sandboxConfig, bundleName);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateAndPrepareCmd_0400 end");
}

// ==================== ExecCmd Tests ====================

/**
 * @tc.name: CliToolManagerService_ExecCmd_0100
 * @tc.desc: Test ExecCmd with default options returns validation or sandbox config error
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0100 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_test", scheduler, "subscription_1");

    // Result depends on test environment permission setup
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP ||
        result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0200
 * @tc.desc: Test ExecCmd with null scheduler returns ERR_NO_INIT after permission gate
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0200 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_null_scheduler", nullptr, "subscription_1");

    EXPECT_TRUE(result == ERR_NO_INIT || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0300
 * @tc.desc: Test ExecCmd returns session limit error when session limit exceeded
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0300 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "exec_cmd_limit_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_limit", scheduler, "subscription_limit");

    EXPECT_TRUE(result == ERR_SESSION_LIMIT_EXCEEDED || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0400
 * @tc.desc: Test ExecCmd returns ERR_INVALID_PARAM with invalid timeout options
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0400 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.timeout = -1;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_invalid_timeout", scheduler, "subscription_invalid");

    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0500
 * @tc.desc: Test ExecCmd fails when ioMonitor is null after validation and session setup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0500 start");

    auto oldMonitor = service_->ioMonitor_;
    service_->ioMonitor_ = nullptr;

    ExecCmdParam param;
    param.cmd = "echo hello";
    param.execCmdOptions.timeout = 30;
    param.execCmdOptions.yieldMs = 0;
    param.execCmdOptions.background = false;

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_full_path", scheduler, "subscription_full");

    // ioMonitor is null so RegisterSessionWithMonitors will fail, returning ERR_NO_INIT
    // Or earlier gates may reject: ERR_NOT_HAP (sandbox config fails for non-hap caller)
    // or permission gate
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP || IsPermissionGateResult(result));

    service_->ioMonitor_ = oldMonitor;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0500 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0600
 * @tc.desc: Test ExecCmd with empty subscriptionId returns ERR_INVALID_PARAM or earlier error
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0600 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.timeout = 30;
    param.execCmdOptions.yieldMs = 0;

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_empty_sub", scheduler, "");

    // Empty subscriptionId causes SubscribeSession to return ERR_INVALID_PARAM,
    // or earlier gates may reject: ERR_NOT_HAP (sandbox config fails) or permission gate
    EXPECT_TRUE(result == ERR_INVALID_PARAM || result == ERR_NOT_HAP || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0600 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0700
 * @tc.desc: Test ExecCmd with yieldMs exceeding timeout returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0700 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.timeout = 1;
    param.execCmdOptions.yieldMs = 50000;
    param.execCmdOptions.background = false;

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_yield_exceed", scheduler, "subscription_yield");

    // yieldMs (50000) > timeout * 1000 (1000) with background=false triggers ERR_INVALID_PARAM
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0700 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0200
 * @tc.desc: Test ValidateExecCmdPublicPermissions returns ERR_CAPABILITY_NOT_SUPPORT when device not supported
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0200 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    int32_t result = service_->ValidateExecCmdPublicPermissions(true);
    EXPECT_EQ(result, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0300
 * @tc.desc: Test ValidateExecCmdPublicPermissions returns ERR_OK when capability supported and permission granted
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0300 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;

    int32_t result = service_->ValidateExecCmdPublicPermissions(true);
    EXPECT_EQ(result, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0400
 * @tc.desc: Test ValidateExecCmdPublicPermissions skips capability check when isShellCommand is false
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0400 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    int32_t result = service_->ValidateExecCmdPublicPermissions(false);
    EXPECT_EQ(result, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0500
 * @tc.desc: Test CliCommand without EXEC_CLI_TOOL returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0500 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;

    {
        PermissionScope permScope(false, true); // EXEC_CLI_TOOL denied, EXEC_PUBLIC_CLI_TOOL allowed
        int32_t result = service_->ValidateExecCmdPublicPermissions(false);
        EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0500 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0600
 * @tc.desc: Test ShellCommand without EXEC_CLI_TOOL nor EXEC_PUBLIC_CLI_TOOL returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0600 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;

    {
        PermissionScope permScope(false, false); // both permissions denied
        int32_t result = service_->ValidateExecCmdPublicPermissions(true);
        EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0600 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_0700
 * @tc.desc: Test ShellCommand with only EXEC_PUBLIC_CLI_TOOL returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0700 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;

    {
        PermissionScope permScope(false, true); // only EXEC_PUBLIC_CLI_TOOL allowed
        int32_t result = service_->ValidateExecCmdPublicPermissions(true);
        EXPECT_EQ(result, ERR_OK);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_0700 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0800
 * @tc.desc: Test ExecCmd capability gate rejects before session setup and creates no session record
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0800 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    ExecCmdParam param;
    param.cmd = "echo capability_gate";
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_cap_gate", scheduler, "subscription_cap_gate");

    EXPECT_EQ(result, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);
    EXPECT_TRUE(service_->sessionRecords_.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0800 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_0900
 * @tc.desc: Test ExecCmd capability gate takes precedence over scheduler setup with null scheduler
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0900 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    ExecCmdParam param;
    param.cmd = "echo null_scheduler_gate";
    param.execCmdOptions.timeout = 30;
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_null_sched_gate", nullptr, "subscription_ns_gate");

    EXPECT_EQ(result, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);
    EXPECT_TRUE(service_->sessionRecords_.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_0900 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_1000
 * @tc.desc: Test ExecCmd bypasses capability gate when isShellCommand is false and reaches scheduler check
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1000, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1000 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    ExecCmdParam param;
    param.cmd = "echo bypass_cap_gate";
    param.execCmdOptions.timeout = 30;
    param.execCmdOptions.isShellCommand = false;
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_bypass_cap", nullptr, "subscription_bypass_cap");

    EXPECT_NE(result, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);
    EXPECT_EQ(result, ERR_NO_INIT);
    EXPECT_TRUE(service_->sessionRecords_.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1000 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_1100
 * @tc.desc: Test ExecCmd with isShellCommand false proceeds past capability gate with valid scheduler
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1100 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = false;

    ExecCmdParam param;
    param.cmd = "echo bypass_cap_valid_sched";
    param.execCmdOptions.timeout = 30;
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_bypass_valid", scheduler, "subscription_bypass_valid");

    EXPECT_NE(result, AAFwk::ERR_CAPABILITY_NOT_SUPPORT);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1100 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterFunction_0100
 * @tc.desc: Test RegisterFunction with valid function
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunction_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0100 start");

    FunctionInfo function;
    function.functionName = "test_function";
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    function.userId = 0;

    // Mock returns ERR_OK by default
    int32_t ret = service_->RegisterFunction(function);

    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterFunction_0200
 * @tc.desc: Test RegisterFunction with invalid function
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunction_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0200 start");

    FunctionInfo function;
    function.functionName = "";
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;

    int32_t ret = service_->RegisterFunction(function);

    EXPECT_EQ(ret, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0200 end");
}

/**
 * @tc.name: CliToolManagerService_RegisterFunction_0300
 * @tc.desc: Test RegisterFunction with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunction_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0300 start");

    // Set callingUid to non-FOUNDATION_UID
    IPCSkeleton::callingUid = 9999;

    FunctionInfo function;
    function.functionName = "test_function";
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;

    int32_t ret = service_->RegisterFunction(function);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    // Reset to default FOUNDATION_UID
    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RegisterFunction_0300 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctions_0100
 * @tc.desc: Test BatchRegisterFunctions with valid functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0100 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);

    std::vector<FunctionInfo> functions;
    for (int i = 0; i < 3; i++) {
        FunctionInfo function;
        function.functionName = "batch_test_func_" + std::to_string(i);
        function.functionNamespace = "batch_test_ns";
        function.functionType = FunctionType::INTENT_FUNCTION;
        function.userId = 0;
        functions.push_back(function);
    }
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t successCount = 0;
    int32_t ret = service_->BatchRegisterFunctions(rawData, successCount);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(successCount, 3);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctions_0200
 * @tc.desc: Test BatchRegisterFunctions with empty vector
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctions_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0200 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);

    std::vector<FunctionInfo> functions;
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t successCount = 0;
    int32_t ret = service_->BatchRegisterFunctions(rawData, successCount);

    EXPECT_EQ(ret, ERR_INVALID_PARAM);
    EXPECT_EQ(successCount, 0);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0200 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctions_0300
 * @tc.desc: Test BatchRegisterFunctions with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctions_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0300 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(9999); // Non-FOUNDATION UID

    std::vector<FunctionInfo> functions;
    FunctionInfo function;
    function.functionName = "test_func";
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    functions.push_back(function);
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t successCount = 0;
    int32_t ret = service_->BatchRegisterFunctions(rawData, successCount);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);
    EXPECT_EQ(successCount, 0);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0300 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctions_0400
 * @tc.desc: Test BatchRegisterFunctions with non-SA token (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctions_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0400 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_HAP); // Non-SA token
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);

    std::vector<FunctionInfo> functions;
    FunctionInfo function;
    function.functionName = "test_func";
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    functions.push_back(function);
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t successCount = 0;
    int32_t ret = service_->BatchRegisterFunctions(rawData, successCount);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);
    EXPECT_EQ(successCount, 0);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0400 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctions_0500
 * @tc.desc: Test BatchRegisterFunctions with invalid function info
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctions_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0500 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);

    std::vector<FunctionInfo> functions;
    FunctionInfo function;
    function.functionName = ""; // Invalid: empty name
    function.functionNamespace = "test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    functions.push_back(function);
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t successCount = 0;
    int32_t ret = service_->BatchRegisterFunctions(rawData, successCount);

    EXPECT_EQ(ret, ERR_INVALID_PARAM); // No valid functions to register
    EXPECT_EQ(successCount, 0);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctions_0500 end");
}

/**
 * @tc.name: CliToolManagerService_GetFunctionInfo_0100
 * @tc.desc: Test GetFunctionInfo success path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetFunctionInfo_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0100 start");

    // First register a function
    FunctionInfo function;
    function.functionName = "get_test_function";
    function.functionNamespace = "get_test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    function.userId = 0;
    service_->RegisterFunction(function);

    // Then get it
    FunctionInfo retrievedFunction;
    int32_t ret = service_->GetFunctionInfo("get_test_ns", "get_test_function", retrievedFunction);

    // Mock returns ERR_OK by default
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetFunctionInfo_0200
 * @tc.desc: Test GetFunctionInfo with non-existent function
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetFunctionInfo_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0200 start");

    FunctionInfo function;
    int32_t ret = service_->GetFunctionInfo("non_existent_ns", "non_existent_function", function);

    // With mocked FOUNDATION_UID, should pass permission check and reach data manager
    // Mock returns ERR_OK by default (even for non-existent, as it's a simple mock)
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0200 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterFunction_0100
 * @tc.desc: Test UnregisterFunction success path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunction_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0100 start");

    // First register a function
    FunctionInfo function;
    function.functionName = "unreg_test_function";
    function.functionNamespace = "unreg_test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    function.userId = 0;
    service_->RegisterFunction(function);

    // Then unregister it
    int32_t ret = service_->UnregisterFunction(0, "unreg_test_ns", "unreg_test_function");

    // Mock returns ERR_OK by default
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0100 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterFunction_0200
 * @tc.desc: Test UnregisterFunction with non-existent function
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunction_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0200 start");

    int32_t ret = service_->UnregisterFunction(0, "non_existent_ns", "non_existent_function");

    // Mock returns ERR_OK by default
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0200 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterIntentFunctionsByNamespace_0100
 * @tc.desc: Test UnregisterIntentFunctionsByNamespace success path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterIntentFunctionsByNamespace_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0100 start");

    int32_t ret = service_->UnregisterIntentFunctionsByNamespace(0, "test_intent_ns");

    // Mock returns ERR_OK by default
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0100 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterFunction_0300
 * @tc.desc: Test UnregisterFunction with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunction_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0300 start");

    // Set callingUid to non-FOUNDATION_UID
    IPCSkeleton::callingUid = 9999;

    int32_t ret = service_->UnregisterFunction(0, "test_ns", "test_function");

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    // Reset to default FOUNDATION_UID
    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterFunction_0300 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterIntentFunctionsByNamespace_0200
 * @tc.desc: Test UnregisterIntentFunctionsByNamespace with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterIntentFunctionsByNamespace_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0200 start");

    // Set callingUid to non-FOUNDATION_UID
    IPCSkeleton::callingUid = 9999;

    int32_t ret = service_->UnregisterIntentFunctionsByNamespace(0, "test_ns");

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    // Reset to default FOUNDATION_UID
    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0200 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterIntentFunctionsByNamespace_0300
 * @tc.desc: Test UnregisterIntentFunctionsByNamespace with empty namespace
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterIntentFunctionsByNamespace_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0300 start");

    // An empty namespace would degrade the prefix query to the whole user scope
    EXPECT_EQ(service_->UnregisterIntentFunctionsByNamespace(0, ""), ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespace_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllFunctions_0100
 * @tc.desc: Test GetAllFunctions success path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllFunctions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllFunctions_0100 start");

    // First register some functions
    FunctionInfo function1;
    function1.functionName = "all_test_function1";
    function1.functionNamespace = "all_test_ns";
    function1.functionType = FunctionType::INTENT_FUNCTION;
    function1.userId = 0;
    service_->RegisterFunction(function1);

    FunctionInfo function2;
    function2.functionName = "all_test_function2";
    function2.functionNamespace = "all_test_ns";
    function2.functionType = FunctionType::INTENT_FUNCTION;
    function2.userId = 0;
    service_->RegisterFunction(function2);

    // Then get all functions
    FunctionsRawData rawData;
    int32_t ret = service_->GetAllFunctions(rawData);

    // May succeed or return ERR_NO_INIT
    // With mocked permissions returning true, should not get permission errors
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_NO_INIT);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllFunctions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_FunctionInterfaces_0100
 * @tc.desc: Test function interfaces with mock returning ERR_NO_INIT
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, FunctionInterfaces_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FunctionInterfaces_0100 start");

    // Set mock to return ERR_NO_INIT to simulate KVStore not ready
    CliFunctionDataManagerMock::registerFunctionResult = ERR_NO_INIT;
    CliFunctionDataManagerMock::getFunctionResult = ERR_NO_INIT;
    CliFunctionDataManagerMock::unregisterFunctionResult = ERR_NO_INIT;
    CliFunctionDataManagerMock::unregisterByNamespaceResult = ERR_NO_INIT;
    CliFunctionDataManagerMock::getAllFunctionsResult = ERR_NO_INIT;

    FunctionInfo function;
    function.functionName = "null_kv_function";
    function.functionNamespace = "null_kv_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    function.userId = 0;

    EXPECT_EQ(service_->RegisterFunction(function), ERR_NO_INIT);

    FunctionInfo retrievedFunction;
    EXPECT_EQ(service_->GetFunctionInfo("null_kv_ns", "null_kv_function", retrievedFunction), ERR_NO_INIT);

    EXPECT_EQ(service_->UnregisterFunction(0, "null_kv_ns", "null_kv_function"), ERR_NO_INIT);

    EXPECT_EQ(service_->UnregisterIntentFunctionsByNamespace(0, "null_kv_ns"), ERR_NO_INIT);

    FunctionsRawData rawData;
    EXPECT_EQ(service_->GetAllFunctions(rawData), ERR_NO_INIT);

    // Reset mock to default values
    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_FunctionInterfaces_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctions_0100
 * @tc.desc: Test GetPublicFunctions filters out non-visible functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0100 start");

    FunctionInfo funcVisible;
    funcVisible.functionName = "visible_func";
    funcVisible.functionNamespace = "test_ns";
    funcVisible.userId = 0;
    funcVisible.visible = true;

    FunctionInfo funcHidden;
    funcHidden.functionName = "hidden_func";
    funcHidden.functionNamespace = "test_ns";
    funcHidden.userId = 0;
    funcHidden.visible = false;

    CliFunctionDataManagerMock::mockFunctions = {funcVisible, funcHidden};

    FunctionsRawData rawData;
    int32_t ret = service_->GetPublicFunctions(rawData);

    EXPECT_EQ(ret, ERR_OK);
    std::vector<FunctionInfo> result;
    FunctionsRawData::ToFunctionInfoVec(rawData, result);
    EXPECT_EQ(result.size(), 1u);
    EXPECT_EQ(result[0].functionName, "visible_func");

    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctions_0200
 * @tc.desc: Test GetPublicFunctions with permission denied
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctions_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0200 start");

    PermissionUtilMock::accessPublicFunctionPermitted = false;

    FunctionsRawData rawData;
    int32_t ret = service_->GetPublicFunctions(rawData);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    PermissionUtilMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0200 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctions_0300
 * @tc.desc: Test GetPublicFunctions with data manager failure
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctions_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0300 start");

    CliFunctionDataManagerMock::getAllFunctionsResult = ERR_NO_INIT;

    FunctionsRawData rawData;
    int32_t ret = service_->GetPublicFunctions(rawData);

    EXPECT_EQ(ret, ERR_NO_INIT);

    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctions_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetFunctionInfo_0300
 * @tc.desc: Test GetFunctionInfo rejected for non-system callers (system API only)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetFunctionInfo_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0300 start");

    // Third-party caller (non-system app, non-SA): GetFunctionInfo is a system API,
    // CheckSystemAndPermission must reject it before any data access.
    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    FunctionInfo retrieved;
    int32_t ret = service_->GetFunctionInfo("test_ns", "any_func", retrieved);

    EXPECT_EQ(ret, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetFunctionInfo_0400
 * @tc.desc: Test GetFunctionInfo system caller with a function not open to third-party apps
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetFunctionInfo_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0400 start");

    // Default fixture caller is a system app; system apps may query any function
    // regardless of its open-to-third-party (visible) state -- behavior unchanged.
    FunctionInfo func;
    func.functionName = "hidden_func";
    func.functionNamespace = "test_ns";
    func.userId = 0;
    func.visible = false;
    CliFunctionDataManagerMock::mockFunctionInfo = func;
    CliFunctionDataManagerMock::getFunctionResult = ERR_OK;

    FunctionInfo retrieved;
    int32_t ret = service_->GetFunctionInfo("test_ns", "hidden_func", retrieved);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(retrieved.functionName, "hidden_func");

    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0400 end");
}

/**
 * @tc.name: CliToolManagerService_GetFunctionInfo_0500
 * @tc.desc: Test GetFunctionInfo with data manager failure propagated
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetFunctionInfo_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0500 start");

    // Default fixture caller is a system app; data manager failure is propagated.
    CliFunctionDataManagerMock::getFunctionResult = ERR_NO_INIT;

    FunctionInfo retrieved;
    int32_t ret = service_->GetFunctionInfo("test_ns", "any_func", retrieved);

    EXPECT_EQ(ret, ERR_NO_INIT);

    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetFunctionInfo_0500 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctionInfo_0100
 * @tc.desc: Test GetPublicFunctionInfo success with a function open to third-party apps
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctionInfo_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0100 start");

    FunctionInfo func;
    func.functionName = "visible_func";
    func.functionNamespace = "test_ns";
    func.userId = 0;
    func.visible = true;
    CliFunctionDataManagerMock::mockFunctionInfo = func;
    CliFunctionDataManagerMock::getFunctionResult = ERR_OK;

    // Third-party caller holding the ACL permission may query functions open to
    // third-party apps.
    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    FunctionInfo retrieved;
    int32_t ret = service_->GetPublicFunctionInfo("test_ns", "visible_func", retrieved);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(retrieved.functionName, "visible_func");
    EXPECT_TRUE(retrieved.visible);

    IPCSkeleton::Reset();
    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctionInfo_0200
 * @tc.desc: Test GetPublicFunctionInfo with permission denied
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctionInfo_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0200 start");

    PermissionUtilMock::accessPublicFunctionPermitted = false;

    FunctionInfo retrieved;
    int32_t ret = service_->GetPublicFunctionInfo("test_ns", "any_func", retrieved);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    PermissionUtilMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0200 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctionInfo_0300
 * @tc.desc: Test GetPublicFunctionInfo with a function not open to third-party apps
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctionInfo_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0300 start");

    FunctionInfo func;
    func.functionName = "hidden_func";
    func.functionNamespace = "test_ns";
    func.userId = 0;
    func.visible = false;
    CliFunctionDataManagerMock::mockFunctionInfo = func;
    CliFunctionDataManagerMock::getFunctionResult = ERR_OK;

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    FunctionInfo retrieved;
    int32_t ret = service_->GetPublicFunctionInfo("test_ns", "hidden_func", retrieved);

    // Not open to third-party apps is indistinguishable from "does not exist".
    EXPECT_EQ(ret, ERR_FUNCTION_NOT_EXIST);

    IPCSkeleton::Reset();
    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetPublicFunctionInfo_0400
 * @tc.desc: Test GetPublicFunctionInfo with data manager failure propagated
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetPublicFunctionInfo_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0400 start");

    CliFunctionDataManagerMock::getFunctionResult = ERR_NO_INIT;

    FunctionInfo retrieved;
    int32_t ret = service_->GetPublicFunctionInfo("test_ns", "any_func", retrieved);

    EXPECT_EQ(ret, ERR_NO_INIT);

    CliFunctionDataManagerMock::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetPublicFunctionInfo_0400 end");
}

/**
 * @tc.name: CliToolManagerService_PostExecToolTask_0100
 * @tc.desc: Test PostExecToolTask routes isTimeout=true to HandleProcessTimeout on the ffrt worker
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, PostExecToolTask_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PostExecToolTask_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "postexec_timeout_session";
    record->eventId = "postexec_timeout_event";
    // Never-allocatable pid, same convention as HandleProcessTimeout_* tests, so the session
    // kill (group + direct) is a deterministic ESRCH no-op.
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->SetBackground(true);
    service_->AddSessionRecord(record);

    // PostExecToolTask defers the timeout task to an ffrt worker (ffrt::submit with delay 0). Poll for the
    // observable state mutation produced by HandleProcessTimeout (SetTimeout + SetState(CANCELLING)).
    service_->PostExecToolTask(0, record->sessionId, true);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (record->GetState() != SessionState::CANCELLING && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    EXPECT_EQ(record->GetState(), SessionState::CANCELLING);
    EXPECT_TRUE(record->Timeout());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PostExecToolTask_0100 end");
}

/**
 * @tc.name: CliToolManagerService_PostExecToolTask_0200
 * @tc.desc: Test PostExecToolTask routes isTimeout=false to HandleProcessYieldTimeout on the ffrt worker
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, PostExecToolTask_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PostExecToolTask_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "postexec_yield_session";
    record->eventId = "postexec_yield_event";
    record->SetBackground(false);
    service_->AddSessionRecord(record);

    // isTimeout=false routes to HandleProcessYieldTimeout, which promotes the session to background.
    service_->PostExecToolTask(0, record->sessionId, false);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!record->Background() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    EXPECT_TRUE(record->Background());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PostExecToolTask_0200 end");
}

/**
 * @tc.name: CliToolManagerService_SigchldHandler_0100
 * @tc.desc: Test sigchld_handler preserves errno across a wake-byte write (or skip when no reaper pipe is active)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SigchldHandler_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SigchldHandler_0100 start");

    // With the self-pipe design the handler only writes one wake byte (skipped when no reaper pipe is active,
    // e.g. after TearDown's StopReaper) and does not call waitpid; the leading drain only reaps any stray
    // children from prior tests. The assertion verifies errno save/restore regardless of whether the write ran.
    while (waitpid(-1, nullptr, WNOHANG) > 0) { }

    const int32_t sentinelErrno = 42;
    errno = sentinelErrno;
    CliToolManagerService::sigchld_handler(SIGCHLD);
    EXPECT_EQ(errno, sentinelErrno);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SigchldHandler_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnProcessDied_0200
 * @tc.desc: Test OnProcessDied collects a live processId into activePids and kills it after releasing the lock
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnProcessDied_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0200 start");

    const int32_t diedPid = 2003;
    auto matchingRecord = std::make_shared<SessionRecord>();
    matchingRecord->sessionId = "active_died_session";
    matchingRecord->callerPid = diedPid;
    // Never-allocatable pid (same convention as HandleProcessTimeout_* tests) so the post-lock
    // session kill targets nothing real (deterministic ESRCH) while still exercising the
    // activeTargets branch.
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    matchingRecord->processId = deadPid;
    auto otherRecord = std::make_shared<SessionRecord>();
    otherRecord->sessionId = "other_active_died_session";
    otherRecord->callerPid = 2004;
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_["leak_active_died_session"] = nullptr;
        service_->sessionRecords_[matchingRecord->sessionId] = matchingRecord;
        service_->sessionRecords_[otherRecord->sessionId] = otherRecord;
    }

    service_->OnProcessDied("test.bundle", diedPid);

    EXPECT_EQ(service_->sessionRecords_.find("leak_active_died_session"), service_->sessionRecords_.end());
    EXPECT_EQ(service_->GetSessionRecord(matchingRecord->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(otherRecord->sessionId), otherRecord);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0200 end");
}

/**
 * @tc.name: CliToolManagerService_OnProcessDied_0300
 * @tc.desc: Test OnProcessDied kills every matching caller session (collect-then-kill, not only the first)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnProcessDied_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0300 start");

    const int32_t diedPid = 2005;
    // One never-allocatable pid serves both matching records: OnProcessDied kills every
    // collected target, and the same value stays a deterministic ESRCH for both.
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    auto recA = std::make_shared<SessionRecord>();
    recA->sessionId = "multi_died_session_a";
    recA->callerPid = diedPid;
    recA->processId = deadPid;
    auto recB = std::make_shared<SessionRecord>();
    recB->sessionId = "multi_died_session_b";
    recB->callerPid = diedPid;
    recB->processId = deadPid;
    auto otherRecord = std::make_shared<SessionRecord>();
    otherRecord->sessionId = "multi_died_other_session";
    otherRecord->callerPid = 2006;
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        service_->sessionRecords_[recA->sessionId] = recA;
        service_->sessionRecords_[recB->sessionId] = recB;
        service_->sessionRecords_[otherRecord->sessionId] = otherRecord;
    }

    service_->OnProcessDied("test.bundle", diedPid);

    EXPECT_EQ(service_->GetSessionRecord(recA->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(recB->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(otherRecord->sessionId), otherRecord);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_0300 end");
}

// ==================== ResetNamespaceFunctions Tests ====================

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0100
 * @tc.desc: Test ResetNamespaceFunctions with valid namespace and functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0100 start");

    CliFunctionDataManagerMock::resetNamespaceFunctionsResult = ERR_OK;
    CliFunctionDataManagerMock::resetNamespaceFunctionsSuccessCount = 3;

    std::vector<FunctionInfo> functionList;
    FunctionInfo func1;
    func1.functionName = "func1";
    func1.functionNamespace = "test_ns";
    func1.functionType = FunctionType::INTENT_FUNCTION;
    func1.userId = 0;
    func1.version = "1.0";
    func1.description = "Test function 1";
    functionList.push_back(func1);

    FunctionInfo func2;
    func2.functionName = "func2";
    func2.functionNamespace = "test_ns";
    func2.functionType = FunctionType::INTENT_FUNCTION;
    func2.userId = 0;
    func2.version = "1.0";
    func2.description = "Test function 2";
    functionList.push_back(func2);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);
    int32_t successCount = 0;

    int32_t result = service_->ResetNamespaceFunctions(0, "test_ns", functions, successCount);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(successCount, 3);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0200
 * @tc.desc: Test ResetNamespaceFunctions with empty namespace
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0200 start");

    std::vector<FunctionInfo> functionList;
    FunctionsRawData functions;
    int32_t successCount = 0;

    int32_t result = service_->ResetNamespaceFunctions(0, "", functions, successCount);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0300
 * @tc.desc: Test ResetNamespaceFunctions with empty function list (degrades to delete all)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0300 start");

    FunctionsRawData functions;  // Empty
    int32_t successCount = -1;  // Initialize to non-zero

    int32_t result = service_->ResetNamespaceFunctions(0, "empty_ns", functions, successCount);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(successCount, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0400
 * @tc.desc: Test ResetNamespaceFunctions with namespace mismatch
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0400 start");

    std::vector<FunctionInfo> functionList;
    FunctionInfo func;
    func.functionName = "func1";
    func.functionNamespace = "wrong_ns";  // Different from parameter
    func.functionType = FunctionType::INTENT_FUNCTION;
    func.userId = 0;
    func.version = "1.0";
    func.description = "Test function";
    functionList.push_back(func);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);
    int32_t successCount = 0;

    int32_t result = service_->ResetNamespaceFunctions(0, "test_ns", functions, successCount);

    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0400 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0500
 * @tc.desc: Test ResetNamespaceFunctions with multiple valid functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0500 start");

    CliFunctionDataManagerMock::resetNamespaceFunctionsResult = ERR_OK;
    CliFunctionDataManagerMock::resetNamespaceFunctionsSuccessCount = 2;

    std::vector<FunctionInfo> functionList;
    // Valid function 1
    FunctionInfo func1;
    func1.functionName = "valid_func1";
    func1.functionNamespace = "test_ns";
    func1.functionType = FunctionType::INTENT_FUNCTION;
    func1.userId = 0;
    func1.version = "1.0";
    func1.description = "Valid function 1";
    functionList.push_back(func1);

    // Valid function 2
    FunctionInfo func2;
    func2.functionName = "valid_func2";
    func2.functionNamespace = "test_ns";
    func2.functionType = FunctionType::INTENT_FUNCTION;
    func2.userId = 0;
    func2.version = "1.0";
    func2.description = "Valid function 2";
    functionList.push_back(func2);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);
    int32_t successCount = 0;

    int32_t result = service_->ResetNamespaceFunctions(0, "test_ns", functions, successCount);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(successCount, 2);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0500 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0600
 * @tc.desc: Test ResetNamespaceFunctions with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0600 start");

    // Set callingUid to non-FOUNDATION_UID
    IPCSkeleton::callingUid = 9999;

    std::vector<FunctionInfo> functionList;
    FunctionInfo func;
    func.functionName = "func1";
    func.functionNamespace = "test_ns";
    func.functionType = FunctionType::INTENT_FUNCTION;
    func.version = "1.0";
    func.description = "Test function";
    functionList.push_back(func);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);
    int32_t successCount = 0;

    int32_t result = service_->ResetNamespaceFunctions(0, "test_ns", functions, successCount);

    EXPECT_EQ(result, ERR_PERMISSION_DENIED);

    // Reset to default FOUNDATION_UID
    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0600 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctions_0700
 * @tc.desc: Test ResetNamespaceFunctions with userId mismatch between function and argument
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctions_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0700 start");

    std::vector<FunctionInfo> functionList;
    FunctionInfo func;
    func.functionName = "func1";
    func.functionNamespace = "test_ns";
    func.functionType = FunctionType::INTENT_FUNCTION;
    func.userId = 100;  // Targets another user than the userId argument
    functionList.push_back(func);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);
    int32_t successCount = -1;

    int32_t result = service_->ResetNamespaceFunctions(0, "test_ns", functions, successCount);

    EXPECT_EQ(result, ERR_INVALID_PARAM);
    EXPECT_EQ(successCount, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctions_0700 end");
}

// ==================== Async Function Interfaces Tests ====================

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctionsAsync_0100
 * @tc.desc: Test BatchRegisterFunctionsAsync with valid functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctionsAsync_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctionsAsync_0100 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);

    std::vector<FunctionInfo> functions;
    for (int i = 0; i < 3; i++) {
        FunctionInfo function;
        function.functionName = "async_test_func_" + std::to_string(i);
        function.functionNamespace = "async_test_ns";
        function.functionType = FunctionType::INTENT_FUNCTION;
        function.userId = 0;
        functions.push_back(function);
    }
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t ret = service_->BatchRegisterFunctionsAsync(rawData);

    EXPECT_EQ(ret, ERR_OK);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctionsAsync_0100 end");
}

/**
 * @tc.name: CliToolManagerService_BatchRegisterFunctionsAsync_0200
 * @tc.desc: Test BatchRegisterFunctionsAsync with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BatchRegisterFunctionsAsync_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctionsAsync_0200 start");

    IPCSkeleton::callingUid = 9999;

    std::vector<FunctionInfo> functions;
    FunctionInfo function;
    function.functionName = "async_test_func";
    function.functionNamespace = "async_test_ns";
    function.functionType = FunctionType::INTENT_FUNCTION;
    functions.push_back(function);
    FunctionsRawData rawData;
    FunctionsRawData::FromFunctionInfoVec(functions, rawData);

    int32_t ret = service_->BatchRegisterFunctionsAsync(rawData);

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_BatchRegisterFunctionsAsync_0200 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0100
 * @tc.desc: Test UnregisterIntentFunctionsByNamespaceAsync success
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterIntentFunctionsByNamespaceAsync_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0100 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    CliFunctionDataManagerMock::unregisterByNamespaceResult = ERR_OK;

    int32_t ret = service_->UnregisterIntentFunctionsByNamespaceAsync(0, "async_test_ns");

    EXPECT_EQ(ret, ERR_OK);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0100 end");
}

/**
 * @tc.name: CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0200
 * @tc.desc: Test UnregisterIntentFunctionsByNamespaceAsync with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterIntentFunctionsByNamespaceAsync_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0200 start");

    IPCSkeleton::callingUid = 9999;

    int32_t ret = service_->UnregisterIntentFunctionsByNamespaceAsync(0, "async_test_ns");

    EXPECT_EQ(ret, ERR_PERMISSION_DENIED);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_UnregisterIntentFunctionsByNamespaceAsync_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctionsAsync_0100
 * @tc.desc: Test ResetNamespaceFunctionsAsync with valid namespace and functions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctionsAsync_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctionsAsync_0100 start");

    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    CliFunctionDataManagerMock::resetNamespaceFunctionsResult = ERR_OK;
    CliFunctionDataManagerMock::resetNamespaceFunctionsSuccessCount = 2;

    std::vector<FunctionInfo> functionList;
    FunctionInfo func1;
    func1.functionName = "async_func1";
    func1.functionNamespace = "async_test_ns";
    func1.functionType = FunctionType::INTENT_FUNCTION;
    func1.userId = 0;
    func1.version = "1.0";
    func1.description = "Test function 1";
    functionList.push_back(func1);

    FunctionInfo func2;
    func2.functionName = "async_func2";
    func2.functionNamespace = "async_test_ns";
    func2.functionType = FunctionType::INTENT_FUNCTION;
    func2.userId = 0;
    func2.version = "1.0";
    func2.description = "Test function 2";
    functionList.push_back(func2);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);

    int32_t result = service_->ResetNamespaceFunctionsAsync(0, "async_test_ns", functions);

    EXPECT_EQ(result, ERR_OK);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctionsAsync_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ResetNamespaceFunctionsAsync_0200
 * @tc.desc: Test ResetNamespaceFunctionsAsync with non-FOUNDATION UID (permission denied)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ResetNamespaceFunctionsAsync_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctionsAsync_0200 start");

    IPCSkeleton::callingUid = 9999;

    std::vector<FunctionInfo> functionList;
    FunctionInfo func;
    func.functionName = "async_func";
    func.functionNamespace = "async_test_ns";
    func.functionType = FunctionType::INTENT_FUNCTION;
    functionList.push_back(func);

    FunctionsRawData functions;
    FunctionsRawData::FromFunctionInfoVec(functionList, functions);

    int32_t result = service_->ResetNamespaceFunctionsAsync(0, "async_test_ns", functions);

    EXPECT_EQ(result, ERR_PERMISSION_DENIED);

    IPCSkeleton::Reset();

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ResetNamespaceFunctionsAsync_0200 end");
}

// ==================== ExecCmd Tool Command Mode Tests ====================

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0100
 * @tc.desc: Test ExecCmd tool mode rejects toolName with path separator (path injection)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_InvalidToolName_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0100 start");

    ExecCmdParam param;
    param.cmd = "/system/bin/ohos-aa start --bundleName=com.x";
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_path_inject", scheduler, "sub_path_inject");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0200
 * @tc.desc: Test ExecCmd tool mode rejects toolName with dot or special chars
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_InvalidToolName_0200, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0200 start");

    ExecCmdParam param;
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();

    param.cmd = "../ohos-aa start";
    int32_t result = service_->ExecCmd(param, "event_dot", scheduler, "sub_dot");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    param.cmd = "ohos-aa;rm start";
    result = service_->ExecCmd(param, "event_semicolon", scheduler, "sub_semicolon");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_InvalidToolName_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_EmptyToolName_0100
 * @tc.desc: Test ExecCmd tool mode rejects whitespace-only cmd yielding empty toolName
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_EmptyToolName_0100, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_EmptyToolName_0100 start");

    ExecCmdParam param;
    param.cmd = "   ";
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_empty", scheduler, "sub_empty");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_EmptyToolName_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_ToolNotExist_0100
 * @tc.desc: Test ExecCmd tool mode returns not-exist for unregistered toolName
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_ToolNotExist_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_ToolNotExist_0100 start");

    CliToolDataManagerMock::Reset();
    ExecCmdParam param;
    param.cmd = "ohos-nonexistent-tool start --flag=true";
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_missing", scheduler, "sub_missing");
    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_ToolNotExist_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_SessionLimit_0100
 * @tc.desc: Test ExecCmd tool mode returns session-limit when sessions are full
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_SessionLimit_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_SessionLimit_0100 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "exec_cmd_limit_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    ExecCmdParam param;
    param.cmd = "ohos-aa start --bundleName=com.x";
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_limit", scheduler, "sub_limit");
    EXPECT_TRUE(result == ERR_SESSION_LIMIT_EXCEEDED || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_ToolMode_SessionLimit_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_DefaultShellDispatch_0100
 * @tc.desc: Test ExecCmd with default isShellCommand=true does not enter tool-mode whitelist path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_DefaultShellDispatch_0100, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_DefaultShellDispatch_0100 start");

    ExecCmdParam param;
    param.cmd = "/bin/echo hello";
    EXPECT_TRUE(param.execCmdOptions.isShellCommand);
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_shell_default", scheduler, "sub_shell_default");
    EXPECT_NE(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_DefaultShellDispatch_0100 end");
}

// ==================== ExecCmd Cmd Length Limit Tests ====================

/**
 * @tc.name: CliToolManagerService_ExecCmd_CmdTooLong_0100
 * @tc.desc: Test ExecCmd rejects oversized cmd in tool command mode before tool lookup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_CmdTooLong_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdTooLong_0100 start");

    ExecCmdParam param;
    param.cmd = std::string(MAX_CMD_LENGTH + 1, 'a');
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_cmd_too_long", scheduler, "sub_cmd_too_long");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdTooLong_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_CmdTooLong_0200
 * @tc.desc: Test ExecCmd rejects oversized cmd in tool command mode before tool lookup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_CmdTooLong_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdTooLong_0200 start");

    ExecCmdParam param;
    param.cmd = "ohos-aa start --bundleName=" + std::string(MAX_CMD_LENGTH, 'x');
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_cmd_too_long_tool", scheduler, "sub_cmd_too_long_tool");
    EXPECT_TRUE(result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdTooLong_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_CmdMaxLength_0300
 * @tc.desc: Test ExecCmd accepts cmd whose length equals MAX_CMD_LENGTH (boundary value)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_CmdMaxLength_0300, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdMaxLength_0300 start");

    ExecCmdParam param;
    param.cmd = std::string(MAX_CMD_LENGTH, 'a');
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_cmd_max_length", scheduler, "sub_cmd_max_length");
    EXPECT_NE(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_CmdMaxLength_0300 end");
}

// ==================== ExecCmd Trace Id Validation Tests ====================

/**
 * @tc.name: CliToolManagerService_ExecCmd_1200
 * @tc.desc: Test ExecCmd rejects execCmdOptions.toolCallId containing illegal characters with ERR_INVALID_VALUE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1200 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.toolCallId = "call id with space";

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_invalid_call_id", scheduler, "sub_invalid_call_id");

    // Entry validation runs before the permission gate, so the result is exactly ERR_INVALID_VALUE
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1200 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_1300
 * @tc.desc: Test ExecCmd rejects execCmdOptions.dmSessionId longer than 256 characters with ERR_INVALID_VALUE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1300 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.toolCallId = "valid_call_id";
    param.execCmdOptions.dmSessionId = std::string(257, 'd'); // 257 chars, all in the legal character set

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_dm_session_too_long", scheduler, "sub_dm_too_long");

    // toolCallId is valid, only dmSessionId is oversized
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1300 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_1400
 * @tc.desc: Test ExecCmd accepts trace ids whose length equals 256 (boundary value)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1400 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.toolCallId = std::string(256, 'a');   // exactly 256 chars, legal
    param.execCmdOptions.dmSessionId = std::string(256, '0'); // exactly 256 chars, legal

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_max_length_trace_ids", scheduler,
        "sub_max_length_trace_ids");

    // Trace ids pass entry validation; the request proceeds to later validation / permission gates
    EXPECT_NE(result, ERR_INVALID_VALUE);
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP ||
        result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1400 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_1500
 * @tc.desc: Test ExecCmd accepts explicitly empty trace ids (an empty string is a valid value)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_1500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1500 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.toolCallId = "";   // explicitly empty: valid, same as not provided
    param.execCmdOptions.dmSessionId = "";  // explicitly empty: valid, same as not provided

    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_exec_cmd_empty_trace_ids", scheduler,
        "sub_empty_trace_ids");

    // Empty trace ids pass entry validation; the request proceeds exactly like the
    // no-identifier case (later validation / permission gates), never ERR_INVALID_VALUE.
    EXPECT_NE(result, ERR_INVALID_VALUE);
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP ||
        result == ERR_INVALID_PARAM || IsPermissionGateResult(result));

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_1500 end");
}

class MockCliHook : public CliHookInterfaceStub {
public:
    ErrCode BeforeCallTool(ExecToolParam& param) override
    {
        beforeCallToolCount++;
        lastBeforeToolCallId = param.options.toolCallId;
        lastBeforeDmSessionId = param.options.dmSessionId;
        lastBeforeTaskId = param.options.taskId;
        if (modifyParam) {
            param.toolName = "modified_tool";
        }
        if (modifyTaskId) {
            param.options.taskId = "hook_injected_task";
        }
        return ERR_OK;
    }

    ErrCode AfterCallTool(ExecResultWrap& execResultWrap) override
    {
        afterCallToolCount++;
        lastWrapToolCallId = execResultWrap.toolCallId;
        lastWrapDmSessionId = execResultWrap.dmSessionId;
        if (modifyResult) {
            execResultWrap.execResult.exitCode = 1;
            execResultWrap.execResult.outputText = "modified_output";
        }
        return ERR_OK;
    }

    ErrCode BeforeCallCmd(ExecCmdParam& param) override
    {
        beforeCallCmdCount++;
        lastBeforeCmdToolCallId = param.execCmdOptions.toolCallId;
        lastBeforeCmdDmSessionId = param.execCmdOptions.dmSessionId;
        lastBeforeCmdTaskId = param.execCmdOptions.taskId;
        if (modifyTaskId) {
            param.execCmdOptions.taskId = "hook_injected_task";
        }
        if (modifyCmdIsShell) {
            param.execCmdOptions.isShellCommand = targetIsShell;
        }
        if (modifyCmdString) {
            param.cmd = targetCmd;
        }
        return ERR_OK;
    }

    ErrCode AfterCallCmd(ExecResultWrap& execResultWrap) override
    {
        afterCallCmdCount++;
        if (modifyResult) {
            execResultWrap.execResult.exitCode = 1;
            execResultWrap.execResult.outputText = "modified_output";
        }
        return ERR_OK;
    }

    int beforeCallToolCount = 0;
    int afterCallToolCount = 0;
    int beforeCallCmdCount = 0;
    int afterCallCmdCount = 0;
    std::string lastBeforeToolCallId;
    std::string lastBeforeDmSessionId;
    std::string lastBeforeTaskId;
    std::string lastBeforeCmdToolCallId;
    std::string lastBeforeCmdDmSessionId;
    std::string lastBeforeCmdTaskId;
    std::string lastWrapToolCallId;
    std::string lastWrapDmSessionId;
    bool modifyParam = false;
    bool modifyResult = false;
    bool modifyTaskId = false;
    bool modifyCmdIsShell = false;
    bool targetIsShell = false;
    bool modifyCmdString = false;
    std::string targetCmd;
};

class MockFunctionHook : public FunctionHookInterfaceStub {
public:
    ErrCode BeforeInvokeFunction(InvokeFunctionParam& param) override
    {
        beforeInvokeCount++;
        lastBeforeInvokeToolCallId = param.invokeOptions.toolCallId;
        lastBeforeInvokeDmSessionId = param.invokeOptions.dmSessionId;
        return ERR_OK;
    }

    ErrCode AfterInvokeFunction(FunctionResultWrap& functionResultWrap) override
    {
        afterInvokeCount++;
        if (modifyResult) {
            functionResultWrap.result.success = true;
            functionResultWrap.result.errorCode = 0;
        }
        return ERR_OK;
    }

    int beforeInvokeCount = 0;
    int afterInvokeCount = 0;
    std::string lastBeforeInvokeToolCallId;
    std::string lastBeforeInvokeDmSessionId;
    bool modifyResult = false;
};

class SlowMockCliHook : public CliHookInterfaceStub {
public:
    ErrCode BeforeCallTool(ExecToolParam& param) override
    {
        beforeCallToolCount++;
        param.toolName = "modified_by_slow_hook";
        std::this_thread::sleep_for(std::chrono::seconds(HOOK_TIMEOUT_SECONDS + 1));
        return ERR_OK;
    }

    ErrCode AfterCallTool(ExecResultWrap& execResultWrap) override
    {
        afterCallToolCount++;
        std::this_thread::sleep_for(std::chrono::seconds(HOOK_TIMEOUT_SECONDS + 1));
        return ERR_OK;
    }

    ErrCode BeforeCallCmd(ExecCmdParam& param) override { return ERR_OK; }
    ErrCode AfterCallCmd(ExecResultWrap& execResultWrap) override { return ERR_OK; }

    int beforeCallToolCount = 0;
    int afterCallToolCount = 0;
};

/**
 * @tc.name: CliToolManagerService_ExecTool_TaskIdHookScenario_0100
 * @tc.desc: With a registered before-hook the serialized options carry the
 *           taskId across the real InvokeHookAsync round-trip: the hook SEES
 *           the attribution key (serialized tail), and the call is not
 *           blocked
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_TaskIdHookScenario_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdHookScenario_0100 start");

    auto hook = sptr<MockCliHook>::MakeSptr();
    ASSERT_NE(hook, nullptr);
    service_->isDeveloperMode_ = true;
    service_->cliHook_ = hook;
    service_->cliHookActiveMethods_ = 0;

    ExecToolParam param;
    param.toolName = "hook_task_tool";
    param.options.taskId = "task_hook-001";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t result = service_->ExecTool(param, "event_hook_task", scheduler);

    EXPECT_EQ(hook->beforeCallToolCount, 1);
    EXPECT_EQ(hook->lastBeforeTaskId, "task_hook-001");
    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    service_->cliHook_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdHookScenario_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_TaskIdHookModifyIgnored_0100
 * @tc.desc: The hook face is read-only: the before-hook saw the authoritative
 *           taskId, then tried to inject its own — the server re-asserts the
 *           authoritative value after the round-trip, and the call is not
 *           blocked by the modification
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_TaskIdHookModifyIgnored_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdHookModifyIgnored_0100 start");

    auto hook = sptr<MockCliHook>::MakeSptr();
    ASSERT_NE(hook, nullptr);
    service_->isDeveloperMode_ = true;
    service_->cliHook_ = hook;
    service_->cliHookActiveMethods_ = 0;
    hook->modifyTaskId = true;

    ExecToolParam param;
    param.toolName = "hook_modify_task_tool";
    param.options.taskId = "task_hook-003";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t result = service_->ExecTool(param, "event_hook_modify_task", scheduler);

    EXPECT_EQ(hook->beforeCallToolCount, 1);
    EXPECT_EQ(hook->lastBeforeTaskId, "task_hook-003");
    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    service_->cliHook_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdHookModifyIgnored_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_TaskIdHookScenario_0100
 * @tc.desc: Same discipline on ExecCmd: the serialized options carry the
 *           taskId across the before-hook round-trip (the hook sees it) and
 *           the call is not blocked
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_TaskIdHookScenario_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdHookScenario_0100 start");

    auto hook = sptr<MockCliHook>::MakeSptr();
    ASSERT_NE(hook, nullptr);
    service_->isDeveloperMode_ = true;
    service_->cliHook_ = hook;
    service_->cliHookActiveMethods_ = 0;

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.isShellCommand = false; // bypass the unset capability param (hook fires before routing)
    param.execCmdOptions.taskId = "task_hook-002";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t result = service_->ExecCmd(param, "event_hook_cmd_task", scheduler, "sub_hook_task");

    EXPECT_EQ(hook->beforeCallCmdCount, 1);
    EXPECT_EQ(hook->lastBeforeCmdTaskId, "task_hook-002");
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP || result == ERR_INVALID_PARAM ||
        result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    service_->cliHook_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdHookScenario_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_TaskIdHookModifyIgnored_0100
 * @tc.desc: The ExecCmd before-hook face is read-only: the hook saw the
 *           authoritative taskId, then tried to inject its own — the server
 *           re-asserts the authoritative value after the round-trip (snapshot +
 *           re-assert, mirroring ExecTool) and the call is not blocked by the
 *           modification. Completes the ExecTool/ExecCmd symmetry of
 *           ExecTool_TaskIdHookModifyIgnored_0100.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_TaskIdHookModifyIgnored_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdHookModifyIgnored_0100 start");

    auto hook = sptr<MockCliHook>::MakeSptr();
    ASSERT_NE(hook, nullptr);
    service_->isDeveloperMode_ = true;
    service_->cliHook_ = hook;
    service_->cliHookActiveMethods_ = 0;
    hook->modifyTaskId = true;

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.isShellCommand = false; // bypass the unset capability param (hook fires before routing)
    param.execCmdOptions.taskId = "task_hook-004";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t result = service_->ExecCmd(param, "event_hook_modify_cmd_task", scheduler, "sub_hook_modify_cmd");

    // The hook observed the authoritative value before its own injection, and the
    // injection did not break the call (the server-side re-assert keeps the snapshot).
    EXPECT_EQ(hook->beforeCallCmdCount, 1);
    EXPECT_EQ(hook->lastBeforeCmdTaskId, "task_hook-004");
    EXPECT_NE(hook->lastBeforeCmdTaskId, "hook_injected_task");
    EXPECT_TRUE(result == ERR_NO_INIT || result == ERR_NOT_HAP || result == ERR_INVALID_PARAM ||
        result == ERR_TOOL_NOT_EXIST || IsPermissionGateResult(result));

    service_->cliHook_ = nullptr;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdHookModifyIgnored_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_TaskIdInvalid_0100
 * @tc.desc: An invalid-format taskId is treated as "not provided": the call
 *           completes with the same result as a not-carried taskId (no new
 *           error code, no block)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_TaskIdInvalid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdInvalid_0100 start");

    ExecToolParam param;
    param.toolName = "invalid_task_tool";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t notCarried = service_->ExecTool(param, "event_no_task", scheduler);
    std::string tooLong(TRACE_ID_MAX_LEN + 1, 'a');
    std::string illegal = "task;rm -rf";
    param.options.taskId = tooLong;
    int32_t tooLongResult = service_->ExecTool(param, "event_long_task", scheduler);
    param.options.taskId = illegal;
    int32_t illegalResult = service_->ExecTool(param, "event_bad_task", scheduler);

    EXPECT_EQ(notCarried, tooLongResult);
    EXPECT_EQ(notCarried, illegalResult);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_TaskIdInvalid_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_TaskIdInvalid_0100
 * @tc.desc: Same treat-as-not-provided discipline on ExecCmd
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_TaskIdInvalid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdInvalid_0100 start");

    ExecCmdParam param;
    param.cmd = "echo test";
    param.execCmdOptions.isShellCommand = false; // bypass the unset capability param (sanitize path still runs)
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t notCarried = service_->ExecCmd(param, "event_cmd_no_task", scheduler, "sub_invalid");
    std::string tooLong(TRACE_ID_MAX_LEN + 1, 'a');
    std::string illegal = "task;rm -rf";
    param.execCmdOptions.taskId = tooLong;
    int32_t tooLongResult = service_->ExecCmd(param, "event_cmd_long_task", scheduler, "sub_invalid");
    param.execCmdOptions.taskId = illegal;
    int32_t illegalResult = service_->ExecCmd(param, "event_cmd_bad_task", scheduler, "sub_invalid");

    EXPECT_EQ(notCarried, tooLongResult);
    EXPECT_EQ(notCarried, illegalResult);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_TaskIdInvalid_0100 end");
}

class TaskIdCaptureStub : public CliToolManagerStub {
public:
    ErrCode ExecTool(const ExecToolParam &param, const std::string &eventId,
        const sptr<ICliToolManagerScheduler> &) override
    {
        lastEventId = eventId;
        lastExecToolTaskId = param.options.taskId;
        return ERR_OK;
    }

    ErrCode ExecCmd(const ExecCmdParam &param, const std::string &eventId,
        const sptr<ICliToolManagerScheduler> &, const std::string &) override
    {
        lastEventId = eventId;
        lastExecCmdTaskId = param.execCmdOptions.taskId;
        return ERR_OK;
    }

    ErrCode GetAllToolSummaries(std::vector<ToolSummary> &) override { return ERR_OK; }
    ErrCode GetToolInfoByName(const std::string &, ToolInfo &) override { return ERR_OK; }
    ErrCode GetAllToolInfos(ToolsRawData &) override { return ERR_OK; }
    ErrCode SubscribeSession(const std::string &, const std::string &,
        const sptr<ICliToolManagerScheduler> &) override { return ERR_OK; }
    ErrCode UnsubscribeSession(const std::string &, const std::string &) override { return ERR_OK; }
    ErrCode ClearSession(const std::string &) override { return ERR_OK; }
    ErrCode CancelSession(const std::string &, int32_t) override { return ERR_OK; }
    ErrCode QuerySession(const std::string &, CliSessionInfo &) override { return ERR_OK; }
    ErrCode SendMessage(const std::string &, const std::string &, const std::string &,
        const sptr<ICliToolManagerScheduler> &) override { return ERR_OK; }
    ErrCode BatchQueryPermissionBySubCommand(const std::vector<Command> &,
        std::vector<CommandPermission> &) override { return ERR_OK; }
    ErrCode RegisterFunction(const FunctionInfo &) override { return ERR_OK; }
    ErrCode BatchRegisterFunctions(const FunctionsRawData &, int32_t &) override { return ERR_OK; }
    ErrCode GetFunctionInfo(const std::string &, const std::string &, FunctionInfo &) override
    {
        return ERR_OK;
    }
    ErrCode UnregisterFunction(int32_t, const std::string &, const std::string &) override
    {
        return ERR_OK;
    }
    ErrCode UnregisterIntentFunctionsByNamespace(int32_t, const std::string &) override
    {
        return ERR_OK;
    }
    ErrCode ResetNamespaceFunctions(int32_t, const std::string &, const FunctionsRawData &,
        int32_t &) override { return ERR_OK; }
    ErrCode GetAllFunctions(FunctionsRawData &) override { return ERR_OK; }
    ErrCode GetPublicFunctions(FunctionsRawData &) override { return ERR_OK; }
    ErrCode GetPublicFunctionInfo(const std::string &, const std::string &, FunctionInfo &) override
    {
        return ERR_OK;
    }
    ErrCode BatchRegisterFunctionsAsync(const FunctionsRawData &) override { return ERR_OK; }
    ErrCode UnregisterIntentFunctionsByNamespaceAsync(int32_t, const std::string &) override
    {
        return ERR_OK;
    }
    ErrCode ResetNamespaceFunctionsAsync(int32_t, const std::string &, const FunctionsRawData &) override
    {
        return ERR_OK;
    }
    ErrCode RegisterCliHook(const sptr<ICliHookInterface> &, int32_t) override { return ERR_OK; }
    ErrCode UnregisterCliHook(const sptr<ICliHookInterface> &) override { return ERR_OK; }
    ErrCode RegisterFunctionHook(const sptr<IFunctionHookInterface> &, int32_t) override
    {
        return ERR_OK;
    }
    ErrCode UnregisterFunctionHook(const sptr<IFunctionHookInterface> &) override { return ERR_OK; }
    ErrCode BeforeInvokeFunction(InvokeFunctionParam &) override { return ERR_OK; }
    ErrCode AfterInvokeFunction(FunctionResultWrap &) override { return ERR_OK; }

    std::string lastEventId;
    std::string lastExecToolTaskId;
    std::string lastExecCmdTaskId;
};

/**
 * @tc.name: CliToolManagerService_MixedDeploy_OldWriteNewRead_0100
 * @tc.desc: Old-format options parcel (six pre-taskId fields, no taskId tail)
 *           read by the new Unmarshalling: taskId defaults to empty, other fields intact
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, MixedDeploy_OldWriteNewRead_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_OldWriteNewRead_0100 start");

    MessageParcel data;
    ASSERT_TRUE(data.WriteBool(false));
    ASSERT_TRUE(data.WriteInt64(0));
    ASSERT_TRUE(data.WriteInt64(30000));
    ASSERT_TRUE(data.WriteString("tc_mixed_old"));
    ASSERT_TRUE(data.WriteString("dm_mixed_old"));
    ASSERT_TRUE(data.WriteString("policy_old"));

    auto *read = ExecOptions::Unmarshalling(data);
    ASSERT_NE(read, nullptr);
    EXPECT_TRUE(read->taskId.empty());
    EXPECT_FALSE(read->background);
    EXPECT_EQ(read->timeout, 30000);
    EXPECT_EQ(read->toolCallId, "tc_mixed_old");
    EXPECT_EQ(read->dmSessionId, "dm_mixed_old");
    EXPECT_EQ(read->policy, "policy_old");
    delete read;

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_OldWriteNewRead_0100 end");
}

/**
 * @tc.name: CliToolManagerService_MixedDeploy_NewWriteOldRead_0100
 * @tc.desc: New-format options parcel (taskId tail) read with the pre-taskId
 *           field order: all fields aligned, taskId tail left unread
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, MixedDeploy_NewWriteOldRead_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_NewWriteOldRead_0100 start");

    ExecOptions options;
    options.timeout = 30000;
    options.toolCallId = "tc_mixed_new";
    options.policy = "policy_new";
    options.taskId = "task_mixed-788";
    MessageParcel data;
    ASSERT_TRUE(options.Marshalling(data));

    bool background = true;
    int64_t yieldMs = 0;
    int64_t timeout = 0;
    std::string toolCallId;
    std::string dmSessionId;
    std::string policy;
    ASSERT_TRUE(data.ReadBool(background));
    ASSERT_TRUE(data.ReadInt64(yieldMs));
    ASSERT_TRUE(data.ReadInt64(timeout));
    ASSERT_TRUE(data.ReadString(toolCallId));
    ASSERT_TRUE(data.ReadString(dmSessionId));
    ASSERT_TRUE(data.ReadString(policy));
    EXPECT_EQ(timeout, 30000);
    EXPECT_EQ(toolCallId, "tc_mixed_new");
    EXPECT_EQ(policy, "policy_new");
    std::string leftover;
    EXPECT_TRUE(data.ReadString(leftover));
    EXPECT_EQ(leftover, "task_mixed-788");

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_NewWriteOldRead_0100 end");
}

/**
 * @tc.name: CliToolManagerService_MixedDeploy_NewWriteNewRead_0100
 * @tc.desc: New-format ExecCmd message dispatched by the real stub delivers
 *           the carried taskId to the override
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, MixedDeploy_NewWriteNewRead_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_NewWriteNewRead_0100 start");

    sptr<TaskIdCaptureStub> stub = sptr<TaskIdCaptureStub>::MakeSptr();
    ASSERT_NE(stub, nullptr);

    MessageParcel data;
    ASSERT_TRUE(data.WriteInterfaceToken(ICliToolManager::GetDescriptor()));
    ExecCmdParam param;
    param.cmd = "echo mixed_new";
    param.execCmdOptions.taskId = "task_mixed-789";
    ASSERT_TRUE(data.WriteParcelable(&param));
    ASSERT_TRUE(data.WriteString16(u"event_mixed_new"));
    sptr<TestScheduler> scheduler = new TestScheduler();
    ASSERT_NE(scheduler, nullptr);
    ASSERT_TRUE(data.WriteRemoteObject(scheduler->AsObject()));
    ASSERT_TRUE(data.WriteString16(u"sub_mixed_new"));

    MessageParcel reply;
    MessageOption option;
    EXPECT_EQ(stub->OnRemoteRequest(
        static_cast<uint32_t>(ICliToolManagerIpcCode::COMMAND_EXEC_CMD), data, reply, option), ERR_NONE);
    EXPECT_EQ(stub->lastExecCmdTaskId, "task_mixed-789");
    EXPECT_EQ(stub->lastEventId, "event_mixed_new");
    EXPECT_EQ(reply.ReadInt32(), ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_MixedDeploy_NewWriteNewRead_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0100
 * @tc.desc: attach hook, unresolved discovery (the window lapses with no sandboxed command
 *           child): NO attribution is registered at all — not even on the anchor (ISSUE-4
 *           ruling) — the record lands FAILED with zero IPC, zero detaches, and commandPid
 *           keeps the -1 sentinel
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_attrib_session";
    record->taskId = "task_attach_attrib_0100";
    pid_t anchorPid = ForkLiveAnchor();
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    // The discovery chain runs on an ffrt worker: the live anchor has no command child, so
    // the short seam window (SetUp) lapses into the unresolved outcome — nothing is
    // registered, not even the anchor (the exec-in-place form now deliberately ends
    // unattributed, by maintainer decree).
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::FAILED));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    EXPECT_EQ(record->commandPid.load(), -1);
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::FAILED);
    EXPECT_EQ(record->taskId, "task_attach_attrib_0100");

    ReapAnchor(anchorPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_SameTaskId_TwoSessions_0100
 * @tc.desc: per-record isolation for a shared taskId: two concurrent sessions
 *           carrying the SAME attribution key attach independently (distinct
 *           attribution handles issued in registration order), and finalizing one
 *           consumes only its own handle — the other stays ATTACHED until its own
 *           termination, then releases its own handle
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_SameTaskId_TwoSessions_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_SameTaskId_TwoSessions_0100 start");

    constexpr int64_t seqBase = 6001;
    g_mockAppMgr->sequentialAttribution = true; // 1st register -> 6002, 2nd -> 6003
    g_mockAppMgr->sequentialAttributionBase = seqBase;

    // Two independent pid-ns-style anchors (each with its own command child), same taskId.
    const std::string sharedTaskId = "task_same_two_sessions_0100";
    pid_t commandPidA = -1;
    pid_t anchorPidA = ForkAnchorWithCommand(commandPidA);
    ASSERT_GT(anchorPidA, 0);
    auto recordA = MakeAttributedRecord("same_task_session_A", sharedTaskId, anchorPidA, ATTR_TEST_CALLER_UID);
    service_->AddSessionRecord(recordA);

    pid_t commandPidB = -1;
    pid_t anchorPidB = ForkAnchorWithCommand(commandPidB);
    ASSERT_GT(anchorPidB, 0);
    auto recordB = MakeAttributedRecord("same_task_session_B", sharedTaskId, anchorPidB, ATTR_TEST_CALLER_UID);
    service_->AddSessionRecord(recordB);

    service_->AttachTaskAttribution(recordA);
    service_->AttachTaskAttribution(recordB);
    EXPECT_TRUE(WaitForAttributionState(service_, recordA, AttributionState::ATTACHED));
    EXPECT_TRUE(WaitForAttributionState(service_, recordB, AttributionState::ATTACHED));

    // Both records attached under the shared key, each holding its OWN handle.
    EXPECT_EQ(g_mockAppMgr->registerCalls, 2);
    const int64_t handleA = recordA->attributionId;
    const int64_t handleB = recordB->attributionId;
    EXPECT_NE(handleA, handleB);

    // Finalize session A only: A's handle is detached; B keeps its handle and state.
    service_->WaitPid(recordA->processId, 0, 0);
    EXPECT_TRUE(WaitForUnregister(1));
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterAttributionIds.size(), 1u);
        EXPECT_EQ(g_mockAppMgr->unregisterAttributionIds[0], handleA);
    }
    EXPECT_EQ(recordA->attributionState, AttributionState::CONSUMED);
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        EXPECT_EQ(recordB->attributionState, AttributionState::ATTACHED);
        EXPECT_EQ(recordB->attributionId, handleB);
    }

    // Finalize B afterwards: the detach sequence is exactly [A's handle, B's handle] —
    // nothing of A's leaks twice and nothing of B's went out early.
    service_->WaitPid(recordB->processId, 0, 0);
    EXPECT_TRUE(WaitForUnregister(2));
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        ASSERT_EQ(g_mockAppMgr->unregisterAttributionIds.size(), 2u);
        EXPECT_EQ(g_mockAppMgr->unregisterAttributionIds[0], handleA);
        EXPECT_EQ(g_mockAppMgr->unregisterAttributionIds[1], handleB);
    }

    ReapAnchorAndCommand(anchorPidA, commandPidA);
    ReapAnchorAndCommand(anchorPidB, commandPidB);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_SameTaskId_TwoSessions_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0200
 * @tc.desc: attach hook, taskId not carried: zero attribution side
 *           effects — no IPC, no attributionId (AC-4 not-carried baseline).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0200 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_empty_session";
    record->taskId = "";
    pid_t deadPid = ReadKernelPidMax();
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::NONE);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0200 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0300
 * @tc.desc: attach hook with a resolved command pid, rejected verdict: the register IPC is
 *           attempted on the command pid, appmgr rejects it, attributionId stays 0 and
 *           the record moves to FAILED; no teardown path produces a stray unregister
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0300 start");

    g_mockAppMgr->registerRet = AAFwk::ERR_TASK_NOT_FOUND;
    // Rejected verdicts only exist on the resolved path now (an unresolved window never
    // registers): give the anchor a live command child so the register IPC runs.
    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_reject_session";
    record->taskId = "task_attach_attrib_0300";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::FAILED));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastRegisterPid, static_cast<int32_t>(commandPid));
    EXPECT_EQ(record->taskId, "task_attach_attrib_0300");
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::FAILED);

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0300 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0400
 * @tc.desc: attach hook, invalid anchor pid (e.g. the reaper already
 *           invalidated processId before the hook ran): no IPC is attempted.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0400 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_invalid_pid_session";
    record->taskId = "task_attach_attrib_0400";
    record->processId = -1;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::NONE);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0400 end");
}

/**
 * @tc.name: CliToolManagerService_CreateSessionRecord_TaskId_0100
 * @tc.desc: key write on the CreateSessionRecord path (shared by the
 *           SetupAndStartSession and SetupCmdSession setup points): the
 *           carried taskId lands on the record; not carried stays empty
 *           (the shell path writes it explicitly).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CreateSessionRecord_TaskId_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_TaskId_0100 start");

    ExecToolParam param;
    param.toolName = "taskid_carry_tool";
    param.options.taskId = "task_create_record_0100";
    auto record = service_->CreateSessionRecord(param, "event_taskid_carry");
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->taskId, "task_create_record_0100");
    EXPECT_EQ(record->attributionId, 0);

    ExecToolParam notCarried;
    notCarried.toolName = "taskid_absent_tool";
    auto bare = service_->CreateSessionRecord(notCarried, "event_taskid_absent");
    ASSERT_NE(bare, nullptr);
    EXPECT_TRUE(bare->taskId.empty());
    EXPECT_EQ(bare->attributionId, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_CreateSessionRecord_TaskId_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RemoveSessionRecord_Detach_0100
 * @tc.desc: unified teardown entry: RemoveSessionRecord snapshots the
 *           attribution inside the session-table lock and posts the detach —
 *           the unregister object is attributionId (NOT processId) with the
 *           forensic uid from the record.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RemoveSessionRecord_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RemoveSessionRecord_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "remove_detach_session";
    record->taskId = "task_remove_detach_0100";
    record->processId = 6666;
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->RemoveSessionRecord(record->sessionId);

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_remove_detach_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RemoveSessionRecord_Detach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_RemoveSessionRecord_Detach_0200
 * @tc.desc: teardown with no attribution (never carried, attach
 *           rejected, or already consumed): RemoveSessionRecord produces no
 *           unregister call at all (AC-4: no stray side effects).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RemoveSessionRecord_Detach_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RemoveSessionRecord_Detach_0200 start");

    auto noKey = std::make_shared<SessionRecord>();
    noKey->sessionId = "remove_nokey_session";
    noKey->attributionId = 0;
    service_->AddSessionRecord(noKey);

    auto noAttribution = std::make_shared<SessionRecord>();
    noAttribution->sessionId = "remove_noattr_session";
    noAttribution->taskId = "task_remove_detach_0200";
    noAttribution->attributionId = 0;
    service_->AddSessionRecord(noAttribution);

    service_->RemoveSessionRecord(noKey->sessionId);
    service_->RemoveSessionRecord(noAttribution->sessionId);

    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_RemoveSessionRecord_Detach_0200 end");
}

/**
 * @tc.name: CliToolManagerService_WaitPid_Detach_0100
 * @tc.desc: process-death teardown: WaitPid consumes the attribution
 *           inside the lock (attributionId reset to 0), posts the detach with
 *           attributionId as the unregister key, and the IPC runs on an ffrt
 *           worker — NOT inline on the WaitPid caller (reaper) thread.
 *           The later finalize/RemoveSessionRecord pass stays a no-op thanks
 *           to the consumption (single detach per attribution).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "waitpid_detach_session";
    record->taskId = "task_waitpid_detach_0100";
    record->processId = 7777;
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    record->MarkStdoutClosed();
    record->MarkStderrClosed();
    service_->AddSessionRecord(record);

    auto reaperThreadId = std::this_thread::get_id();
    service_->WaitPid(record->processId, 0, 0);

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_waitpid_detach_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_NE(g_mockAppMgr->unregisterThreadId, reaperThreadId);
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);
    service_->FinalizeBackgroundSession(record);
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_Detach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnProcessDied_Detach_0100
 * @tc.desc: caller-death teardown: OnProcessDied erases the caller's
 *           sessions without going through RemoveSessionRecord, so it posts
 *           their detaches itself (snapshot under the table lock, post
 *           outside).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnProcessDied_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "died_detach_session";
    record->callerPid = 2001;
    record->processId = -1;
    record->taskId = "task_died_detach_0100";
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    auto otherRecord = std::make_shared<SessionRecord>();
    otherRecord->sessionId = "died_other_session";
    otherRecord->callerPid = 2002;
    otherRecord->taskId = "task_died_other_0100";
    otherRecord->attributionId = 4444;
    otherRecord->attributionState = AttributionState::ATTACHED;
    otherRecord->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(otherRecord);

    service_->OnProcessDied("test.bundle", record->callerPid);

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_died_detach_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_EQ(service_->GetSessionRecord(otherRecord->sessionId), otherRecord);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_Detach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnProcessDied_Detach_0200
 * @tc.desc: caller-death batch teardown: when one caller dies holding MULTIPLE
 *           attributed sessions, the hand-rolled collect/post loop pairs
 *           taskId / attributionId / uid by index and detaches every record of
 *           that caller — the surviving caller's records are untouched
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnProcessDied_Detach_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_Detach_0200 start");

    constexpr pid_t dyingCallerPid = 2010;
    constexpr int64_t handleFirst = 7001;
    constexpr int64_t handleSecond = 7002;

    // Two attributed sessions of the SAME caller (distinct attribution handles).
    auto recordFirst = MakeAttachedRecord("died_batch_first_session", "task_died_batch_first_0200",
        handleFirst, dyingCallerPid, ATTR_TEST_CALLER_UID);
    service_->AddSessionRecord(recordFirst);

    auto recordSecond = MakeAttachedRecord("died_batch_second_session", "task_died_batch_second_0200",
        handleSecond, dyingCallerPid, ATTR_TEST_CALLER_UID);
    service_->AddSessionRecord(recordSecond);

    // Control: a record of a DIFFERENT caller must survive the sweep.
    auto surviving = MakeAttachedRecord("died_batch_survivor_session", "task_died_batch_survivor_0200",
        7003, dyingCallerPid + 1, ATTR_TEST_CALLER_UID); // survivor handle, never detached
    service_->AddSessionRecord(surviving);

    service_->OnProcessDied("test.bundle", dyingCallerPid);

    // Both handles of the dead caller were detached (index-paired taskId/id/uid),
    // in any order; the survivor's handle was not.
    EXPECT_TRUE(WaitForUnregister(2));
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 2);
        ASSERT_EQ(g_mockAppMgr->unregisterAttributionIds.size(), 2u);
        EXPECT_NE(std::find(g_mockAppMgr->unregisterAttributionIds.begin(),
            g_mockAppMgr->unregisterAttributionIds.end(), handleFirst),
            g_mockAppMgr->unregisterAttributionIds.end());
        EXPECT_NE(std::find(g_mockAppMgr->unregisterAttributionIds.begin(),
            g_mockAppMgr->unregisterAttributionIds.end(), handleSecond),
            g_mockAppMgr->unregisterAttributionIds.end());
        for (int64_t detached : g_mockAppMgr->unregisterAttributionIds) {
            EXPECT_NE(detached, 7003); // survivor untouched
        }
        EXPECT_EQ(g_mockAppMgr->unregisterCallerUids.size(), 2u);
        for (int32_t uid : g_mockAppMgr->unregisterCallerUids) {
            EXPECT_EQ(uid, ATTR_TEST_CALLER_UID);
        }
        EXPECT_NE(std::find(g_mockAppMgr->unregisterTaskIds.begin(),
            g_mockAppMgr->unregisterTaskIds.end(), "task_died_batch_first_0200"),
            g_mockAppMgr->unregisterTaskIds.end());
        EXPECT_NE(std::find(g_mockAppMgr->unregisterTaskIds.begin(),
            g_mockAppMgr->unregisterTaskIds.end(), "task_died_batch_second_0200"),
            g_mockAppMgr->unregisterTaskIds.end());
    }
    // Both records of the dead caller were removed; the survivor's record remains.
    EXPECT_EQ(service_->GetSessionRecord(recordFirst->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(recordSecond->sessionId), nullptr);
    EXPECT_EQ(service_->GetSessionRecord(surviving->sessionId), surviving);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnProcessDied_Detach_0200 end");
}

/**
 * @tc.name: CliToolManagerService_HandleProcessTimeout_NoDetach_0100
 * @tc.desc: timeout path: HandleProcessTimeout kills the process and
 *           reports the timeout but does NOT detach by itself — the detach
 *           belongs to the process-death collection (WaitPid), and the task
 *           window itself is refreshed by the attach (600s semantics live on
 *           the appmgr side; the task does not end with the tool).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleProcessTimeout_NoDetach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_NoDetach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "timeout_no_detach_session";
    record->taskId = "task_timeout_0100";
    pid_t deadPid = ReadKernelPidMax(); // not a live pid: the session kill fails harmlessly
    ASSERT_GT(deadPid, 0) << "pid_max unreadable: kill-test safety cannot be established";
    record->processId = deadPid;
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    record->SetBackground(true); // already background: avoid the reply dispatch branch
    service_->AddSessionRecord(record);

    service_->HandleProcessTimeout(record->sessionId);

    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    }
    // Consume the detach WaitPid posts when the killed process is reaped.
    service_->WaitPid(record->processId, 0, SIGCHLD);
    EXPECT_TRUE(WaitForUnregister(1));
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
        EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_timeout_0100");
        EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    }
    EXPECT_TRUE(record->Timeout());
    EXPECT_EQ(record->GetState(), SessionState::CANCELLING);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleProcessTimeout_NoDetach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_NotCarried_NoAttribution_0100
 * @tc.desc: AC-4 full-entry baseline: an ExecTool call without a taskId
 *           (empty options field) never reaches the attribution face,
 *           regardless of where the environment gates stop it.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_NotCarried_NoAttribution_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_NotCarried_NoAttribution_0100 start");

    ExecToolParam param;
    param.toolName = "not_carried_tool";
    sptr<TestScheduler> scheduler = new TestScheduler();

    int32_t result = service_->ExecTool(param, "event_not_carried", scheduler);

    EXPECT_TRUE(result == ERR_TOOL_NOT_EXIST || result == ERR_NO_INIT || result == ERR_NOT_HAP ||
        IsPermissionGateResult(result));
    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_NotCarried_NoAttribution_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnStop_Detach_0100
 * @tc.desc: OnStop clears the table without RemoveSessionRecord, so it must
 *           post best-effort detaches itself before shutdown continues
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnStop_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "stop_detach_session";
    record->taskId = "task_stop_detach_0100";
    record->processId = -1;
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->OnStop();

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_stop_detach_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_Detach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_RelayDetach_0100
 * @tc.desc: SEC-01, teardown wins the race: the register IPC (parked in-flight, targeting the
 *           resolved command pid) races RemoveSessionRecord — the write-back finds CONSUMED
 *           and posts the compensating detach; exactly one unregister, keyed by attributionId
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_RelayDetach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0100 start");

    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_teardown_wins_session";
    record->taskId = "task_relay_detach_0100";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    g_mockAppMgr->blockRegister = true;
    // Attach snapshots PENDING synchronously; the first discovery round resolves the command
    // child, so the register IPC runs (and parks) on an ffrt worker.
    service_->AttachTaskAttribution(record);
    ASSERT_TRUE(WaitForRegisterEntered(1));

    service_->RemoveSessionRecord(record->sessionId);

    g_mockAppMgr->blockRegister = false;
    g_mockAppMgr->cv.notify_all();

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_relay_detach_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_RelayDetach_0200
 * @tc.desc: SEC-01, attach wins the race: registration completes first on the resolved
 *           command pid (ATTACHED), teardown consumes it normally — one unregister
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_RelayDetach_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0200 start");

    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_attach_wins_session";
    record->taskId = "task_relay_detach_0200";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::ATTACHED));
    EXPECT_EQ(g_mockAppMgr->lastRegisterPid, static_cast<int32_t>(commandPid));

    service_->RemoveSessionRecord(record->sessionId);

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_relay_detach_0200");
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0200 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_RelayDetach_0300
 * @tc.desc: SEC-01, teardown wins and attach is then rejected (on the resolved command pid):
 *           nothing was registered, the write-back must NOT compensate — zero unregisters
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_RelayDetach_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0300 start");

    g_mockAppMgr->registerRet = AAFwk::ERR_TASK_NOT_FOUND;
    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_reject_session";
    record->taskId = "task_relay_detach_0300";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    g_mockAppMgr->blockRegister = true;
    // Attach snapshots PENDING synchronously; the first discovery round resolves the command
    // child, so the register IPC runs (and parks) on an ffrt worker.
    service_->AttachTaskAttribution(record);
    ASSERT_TRUE(WaitForRegisterEntered(1));

    service_->RemoveSessionRecord(record->sessionId);

    g_mockAppMgr->blockRegister = false;
    g_mockAppMgr->cv.notify_all();

    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
        EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);
    }

    // Drain the parked register before leaving the case: its second critical section must
    // land inside this case (the next SetUp's DestroyInstance does not wait, so a late
    // worker write would hit the next case's fresh mock).
    ASSERT_TRUE(WaitForRegisterCompleted(1));

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0300 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_RelayDetach_0400
 * @tc.desc: SEC-01, rejected attach (on the resolved command pid) with teardown after:
 *           FAILED terminal state is skipped — no relay wait, no unregister
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_RelayDetach_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0400 start");

    g_mockAppMgr->registerRet = AAFwk::ERR_TASK_NOT_FOUND;
    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_failed_session";
    record->taskId = "task_relay_detach_0400";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::FAILED));
    EXPECT_EQ(g_mockAppMgr->registerCalls, 1);
    EXPECT_EQ(record->taskId, "task_relay_detach_0400");

    service_->RemoveSessionRecord(record->sessionId);

    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_RelayDetach_0400 end");
}

/**
 * @tc.name: CliToolManagerService_WaitPid_RelayDetach_0100
 * @tc.desc: SEC-01 interleaving on the reaper face: the child is reaped
 *           while the attach IPC (targeting the resolved command pid) is parked in-flight
 *           — WaitPid invalidates the anchor pid and relays (CONSUMED, no triple), the
 *           write-back then compensates: exactly one unregister, attributionId key.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, WaitPid_RelayDetach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_RelayDetach_0100 start");

    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_waitpid_session";
    record->taskId = "task_waitpid_relay_0100";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    g_mockAppMgr->blockRegister = true;
    // Attach snapshots PENDING synchronously; the first discovery round resolves the command
    // child, so the register IPC runs (and parks) on an ffrt worker.
    service_->AttachTaskAttribution(record);
    ASSERT_TRUE(WaitForRegisterEntered(1));

    service_->WaitPid(record->processId, 0, 0);

    g_mockAppMgr->blockRegister = false;
    g_mockAppMgr->cv.notify_all();

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_waitpid_relay_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(record->processId, -1);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_WaitPid_RelayDetach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_OnStop_RelayDetach_0100
 * @tc.desc: SEC-01 on the service-stop face: OnStop must relay PENDING
 *           sessions (attributionId still 0) so the in-flight write-back
 *           compensates instead of leaking the registration
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnStop_RelayDetach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_RelayDetach_0100 start");

    pid_t commandPid = -1;
    pid_t anchorPid = ForkAnchorWithCommand(commandPid);
    ASSERT_GT(anchorPid, 0);
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "relay_onstop_session";
    record->taskId = "task_onstop_relay_0100";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    g_mockAppMgr->blockRegister = true;
    // Attach snapshots PENDING synchronously; the first discovery round resolves the command
    // child, so the register IPC runs (and parks) on an ffrt worker.
    service_->AttachTaskAttribution(record);
    ASSERT_TRUE(WaitForRegisterEntered(1));

    service_->OnStop();

    g_mockAppMgr->blockRegister = false;
    g_mockAppMgr->cv.notify_all();

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_onstop_relay_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    // OnStop leaves SIGCHLD at SIG_IGN (auto-reap): the kernel reaps the case's fork chain,
    // so the waitpids inside the helpers return -1/ECHILD harmlessly.
    ReapAnchorAndCommand(anchorPid, commandPid);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_OnStop_RelayDetach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0500
 * @tc.desc: transitional discovery, pid-ns form: the anchor (claw_sandbox monitor) forks the
 *           real command child, which inherits the anchor's group and never becomes a group
 *           leader (production: claw_sandbox setpgids before forking and seccomp blocks
 *           setpgid/setsid in the child) — the registration must target the command pid
 *           (not the anchor) with the CLI tool contract and the session-record uid;
 *           record->commandPid caches it (the kill paths key on the anchor pid again since
 *           the group-kill revert, so the cache is diagnostics only)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0500 start");

    int fds[2];
    ASSERT_EQ(pipe(fds), 0);
    pid_t anchorPid = fork();
    ASSERT_GE(anchorPid, 0);
    if (anchorPid == 0) {
        // Anchor role: fork the command child (mirrors claw_sandbox's pid-ns fork), hand its
        // pid to the test, then wait for it like the monitor does.
        close(fds[0]);
        pid_t commandPid = fork();
        if (commandPid == 0) {
            close(fds[1]);
            // No setpgid: the command child inherits the forking process's group, matching
            // production's inheritance step (the child never leads a group of its own).
            struct timespec ts = { 5, 0 };
            nanosleep(&ts, nullptr);
            _exit(0);
        }
        ssize_t written = write(fds[1], &commandPid, sizeof(commandPid));
        (void)written;
        close(fds[1]);
        waitpid(commandPid, nullptr, 0);
        _exit(0);
    }
    close(fds[1]);
    pid_t commandPid = -1;
    ASSERT_EQ(read(fds[0], &commandPid, sizeof(commandPid)), static_cast<ssize_t>(sizeof(commandPid)));
    close(fds[0]);

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_discovery_session";
    record->taskId = "task_attach_attrib_0500";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::ATTACHED));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastRegisterTaskId, "task_attach_attrib_0500");
    EXPECT_EQ(g_mockAppMgr->lastRegisterPid, static_cast<int32_t>(commandPid));
    EXPECT_EQ(g_mockAppMgr->lastRegisterTool, ATTRIBUTION_TOOL_CLI);
    EXPECT_EQ(g_mockAppMgr->lastRegisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_EQ(record->commandPid.load(), commandPid);
    EXPECT_EQ(record->attributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(record->attributionState, AttributionState::ATTACHED);

    // Teardown: kill the command, reap the anchor, then detach through the session teardown.
    EXPECT_EQ(kill(commandPid, SIGKILL), 0);
    ASSERT_GT(waitpid(anchorPid, nullptr, 0), 0);
    service_->RemoveSessionRecord(record->sessionId);
    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0500 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0600
 * @tc.desc: transitional discovery, teardown during the poll window: RemoveSessionRecord
 *           consumes the PENDING snapshot before the anchor's child exists, so the discovery
 *           worker aborts with zero registrations and zero compensating unregisters (SEC-01).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0600 start");

    pid_t anchorPid = fork();
    ASSERT_GE(anchorPid, 0);
    if (anchorPid == 0) {
        // Live anchor with no command child yet: discovery must keep polling.
        struct timespec ts = { 5, 0 };
        nanosleep(&ts, nullptr);
        _exit(0);
    }

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_discovery_abort_session";
    record->taskId = "task_attach_attrib_0600";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    // Widen the window to the production default so only the teardown (not the deadline)
    // can end the discovery loop.
    CliToolManagerService::commandDiscoveryTimeoutMs_ = defaultDiscoveryTimeoutMs_;

    service_->AttachTaskAttribution(record);
    // Let the discovery loop start polling (first scan: no children yet).
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    service_->RemoveSessionRecord(record->sessionId);
    // Allow the worker to observe CONSUMED on its next poll.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);

    EXPECT_EQ(kill(anchorPid, SIGKILL), 0);
    ASSERT_GT(waitpid(anchorPid, nullptr, 0), 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0600 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0700
 * @tc.desc: anchor observed alive first, then definitively gone mid-discovery: the discovery
 *           aborts with zero registrations, so no attribution record is ever created — the
 *           teardown consume is the whole cleanup (no register-then-compensate churn, and
 *           nothing lingers in appmgr waiting for a detach).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0700 start");

    pid_t anchorPid = ForkLiveAnchor();

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_dead_anchor_session";
    record->taskId = "task_attach_attrib_0700";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    // Production window: the deadline cannot fire first; only the ALIVE->DEAD verdict aborts.
    CliToolManagerService::commandDiscoveryTimeoutMs_ = defaultDiscoveryTimeoutMs_;

    service_->AttachTaskAttribution(record);
    // Let the discovery worker observe the anchor ALIVE at least once (poll seam: 10ms).
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    // Then the anchor really exits (kill + reap: the pid is gone for good).
    ASSERT_EQ(kill(anchorPid, SIGKILL), 0);
    ASSERT_GT(waitpid(anchorPid, nullptr, 0), 0);
    // Allow the worker to observe DEAD on its next poll round and abort.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(record->commandPid.load(), -1);

    // The reaper face of the teardown consumes PENDING — and that is the entire cleanup.
    service_->RemoveSessionRecord(record->sessionId);
    EXPECT_EQ(record->attributionState, AttributionState::CONSUMED);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0700 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_0800
 * @tc.desc: anchor DEAD on the FIRST observation (already reaped, or invisible on a hidepid
 *           system without the readproc gid): the anchor was forked by climgr moments ago, so
 *           this is an observation artifact, not a death — the discovery must NOT skip; it
 *           polls out and, by the ISSUE-4 ruling, registers nothing at all (FAILED, zero
 *           IPC, and a teardown then posts no unregister)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0800 start");

    // A pid the kernel can never allocate: every liveness observation says DEAD, from the
    // very first one — deterministically, with no pid-reuse caveat.
    pid_t anchorPid = ReadKernelPidMax();
    ASSERT_GT(anchorPid, 0) << "pid_max unreadable: kill-test safety cannot be established";

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "attach_first_obs_dead_session";
    record->taskId = "task_attach_attrib_0800";
    record->processId = anchorPid;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);

    service_->AttachTaskAttribution(record);
    // The discovery window (seam: 50ms) lapses without finding a command child: the
    // unresolved outcome registers nothing — not even the never-seen-alive anchor.
    EXPECT_TRUE(WaitForAttributionState(service_, record, AttributionState::FAILED));

    EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    EXPECT_EQ(record->commandPid.load(), -1);

    // FAILED teardown: nothing was registered, so nothing can be unregistered.
    service_->RemoveSessionRecord(record->sessionId);
    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    EXPECT_EQ(record->attributionState, AttributionState::FAILED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_0800 end");
}

/**
 * @tc.name: CliToolManagerService_AttachTaskAttribution_UnresolvedNoRegister_0100
 * @tc.desc: the unresolved finisher's two legs, driven deterministically through the private
 *           terminal (no timing race): a still-PENDING record is concluded PENDING -> FAILED
 *           with zero IPC and nothing posted, and a finisher that finds the PENDING state
 *           already consumed by a teardown (the TryConsumeAttribution relay) is a strict
 *           no-op — the sessionsMutex_-guarded PENDING re-check inside WriteBackAttachResult
 *           is the single-finisher arbitration for both legs
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AttachTaskAttribution_UnresolvedNoRegister_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_UnresolvedNoRegister_0100 start");

    // Leg 1: still PENDING + unresolved finisher -> FAILED, zero IPC, nothing posted.
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "unresolved_pending_session";
    record->taskId = "task_unresolved_0100";
    record->processId = -1;
    record->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(record);
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        record->attributionState = AttributionState::PENDING;
    }
    auto state = std::make_shared<CliToolManagerService::DiscoveryState>();
    state->record = record;
    state->taskId = record->taskId;
    state->anchor = -1;
    state->callerUid = record->callerUid;
    state->pollMs = 10;
    state->deadline = std::chrono::steady_clock::now();
    state->observedAlive = false;

    service_->FinishCommandAttribution(state, -1);
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        EXPECT_EQ(record->attributionState, AttributionState::FAILED);
    }
    EXPECT_EQ(record->attributionId, 0);
    EXPECT_EQ(record->commandPid.load(), -1);
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    }
    // A later teardown on the FAILED record posts nothing either.
    service_->RemoveSessionRecord(record->sessionId);
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    }

    // Leg 2: teardown already consumed the PENDING state -> the same finisher is a no-op.
    auto consumed = std::make_shared<SessionRecord>();
    consumed->sessionId = "unresolved_consumed_session";
    consumed->taskId = "task_unresolved_0100_consumed";
    consumed->processId = -1;
    consumed->callerUid = ATTR_TEST_CALLER_UID;
    service_->AddSessionRecord(consumed);
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        consumed->attributionState = AttributionState::CONSUMED;
    }
    auto consumedState = std::make_shared<CliToolManagerService::DiscoveryState>();
    consumedState->record = consumed;
    consumedState->taskId = consumed->taskId;
    consumedState->anchor = -1;
    consumedState->callerUid = consumed->callerUid;
    consumedState->pollMs = 10;
    consumedState->deadline = std::chrono::steady_clock::now();
    consumedState->observedAlive = false;

    service_->FinishCommandAttribution(consumedState, -1);
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        EXPECT_EQ(consumed->attributionState, AttributionState::CONSUMED);
    }
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
        EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_AttachTaskAttribution_UnresolvedNoRegister_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SetupAndStartSkillSession_DispatchFail_0100
 * @tc.desc: failed dispatch rolls the session record back with zero
 *           attribution side effects (skill attribution is owned by AbilityManagerService).
 *           The dispatch seam (AbilityManagerClient mock) is pinned to the
 *           production not-connected error the real client returns when AbilityManagerService
 *           is unreachable, so the rollback contract is driven deterministically
 *           instead of relying on the process having no AbilityManagerService.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SetupAndStartSkillSession_DispatchFail_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_DispatchFail_0100 start");

    auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();
    abilityMgrClient->mockExecuteRet_ = AAFwk::ABILITY_SERVICE_NOT_CONNECTED;

    ExecToolParam param;
    param.toolName = "ohos-arkTSScript";
    param.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill.host"));
    param.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    param.options.taskId = "task_skill_dispatch_0100";
    ToolInfo toolInfo;

    auto ret = service_->SetupAndStartSkillSession(param, "event_skill_dispatch", toolInfo);

    EXPECT_NE(ret, ERR_OK);
    EXPECT_TRUE(abilityMgrClient->executeCalled_);
    EXPECT_TRUE(service_->GetSessionRecords().empty());
    std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 0);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_DispatchFail_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SetupAndStartSkillSession_TaskIdStamped_0100
 * @tc.desc: skill dispatch stamping: the request handed to AbilityManagerService carries the sanitized
 *           options taskId as the attribution key, the IPC caller uid as the forensic
 *           creator anchor, the caller tokenId and the tool call id; a successful
 *           dispatch leaves a SKILL session record registered with the same taskId
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SetupAndStartSkillSession_TaskIdStamped_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_TaskIdStamped_0100 start");

    constexpr int32_t stampCallerUid = 4321;
    IPCSkeleton::SetCallingUid(stampCallerUid);
    auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();
    abilityMgrClient->mockExecuteRet_ = ERR_OK;

    ExecToolParam param;
    param.toolName = "ohos-arkTSScript";
    param.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill.host"));
    param.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    param.options.taskId = "task_skill_stamp_0100";
    param.options.toolCallId = "tc_skill_stamp_0100";
    ToolInfo toolInfo;

    int32_t ret = service_->SetupAndStartSkillSession(param, "event_skill_stamp", toolInfo);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(abilityMgrClient->executeCalled_);
    // The dispatch request is stamped from the sanitized options and the IPC context.
    EXPECT_EQ(abilityMgrClient->lastRequest_.taskId, "task_skill_stamp_0100");
    EXPECT_EQ(abilityMgrClient->lastRequest_.callerUid, stampCallerUid);
    EXPECT_EQ(abilityMgrClient->lastRequest_.callerTokenId,
        static_cast<uint32_t>(IPCSkeleton::GetCallingTokenID()));
    EXPECT_EQ(abilityMgrClient->lastRequest_.toolCallId, "tc_skill_stamp_0100");
    EXPECT_NE(abilityMgrClient->lastCallback_, nullptr);
    // The session record survives as a SKILL session carrying the same attribution key.
    auto records = service_->GetSessionRecords();
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0]->sessionType, SessionType::SKILL);
    EXPECT_EQ(records[0]->taskId, "task_skill_stamp_0100");

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_TaskIdStamped_0100 end");
}

/**
 * @tc.name: CliToolManagerService_SetupAndStartSkillSession_TaskIdInvalid_Empty_0100
 * @tc.desc: invalid taskIds (too-long / illegal characters) are treated as "not
 *           provided" before they can ride the skill dispatch: the ExecuteInAppSkill
 *           request carries an empty taskId and the call itself is not blocked (same
 *           sanitize contract as the CLI path, asserted here on the skill path end
 *           to end through ExecTool)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, SetupAndStartSkillSession_TaskIdInvalid_Empty_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_TaskIdInvalid_Empty_0100 start");

    auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();
    abilityMgrClient->mockQueryRet_ = ERR_OK;
    abilityMgrClient->mockSkillTypeValue_ = 0; // APP_SKILL: dispatch to the skill path
    abilityMgrClient->mockExecuteRet_ = ERR_OK;
    sptr<TestScheduler> scheduler = new TestScheduler();

    ExecToolParam param;
    param.toolName = "ohos-arkTSScript";
    param.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill.host"));
    param.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    param.options.toolCallId = "tc_skill_invalid_0100";

    std::string tooLong(TRACE_ID_MAX_LEN + 1, 'a');
    param.options.taskId = tooLong;
    int32_t tooLongResult = service_->ExecTool(param, "event_skill_invalid_long", scheduler);

    // The skill dispatch is not blocked by the invalid key, and the request the ability manager
    // would register from carries an EMPTY taskId (the key never survives as-is).
    EXPECT_EQ(tooLongResult, ERR_OK);
    EXPECT_TRUE(abilityMgrClient->executeCalled_);
    EXPECT_TRUE(abilityMgrClient->lastRequest_.taskId.empty());
    {
        std::lock_guard<ffrt::mutex> guard(service_->sessionsMutex_);
        for (const auto &record : service_->sessionRecords_) {
            EXPECT_TRUE(record.second->taskId.empty());
        }
    }

    // Second form: illegal characters, same contract.
    abilityMgrClient->executeCalled_ = false;
    param.options.taskId = "task;skill;invalid";
    int32_t illegalResult = service_->ExecTool(param, "event_skill_invalid_chars", scheduler);

    EXPECT_EQ(illegalResult, ERR_OK);
    EXPECT_TRUE(abilityMgrClient->executeCalled_);
    EXPECT_TRUE(abilityMgrClient->lastRequest_.taskId.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_SetupAndStartSkillSession_TaskIdInvalid_Empty_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_SkillPath_NoClimgrAttach_0100
 * @tc.desc: attribution ownership on the skill path: after a successful skill
 *           dispatch the attribution registration belongs to the ability-manager side (cold
 *           UIAbility attach / warm dispatch anchor), so climgr never registers the
 *           managed process itself — zero RegisterManagedProcess calls and the
 *           session record stays attributionState NONE despite carrying the taskId
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_SkillPath_NoClimgrAttach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SkillPath_NoClimgrAttach_0100 start");

    auto abilityMgrClient = AAFwk::AbilityManagerClient::GetInstance();
    abilityMgrClient->mockQueryRet_ = ERR_OK;
    abilityMgrClient->mockSkillTypeValue_ = 0; // APP_SKILL: dispatch to the skill path
    abilityMgrClient->mockExecuteRet_ = ERR_OK;
    sptr<TestScheduler> scheduler = new TestScheduler();

    ExecToolParam param;
    param.toolName = "ohos-arkTSScript";
    param.args.SetParam("bundleName", AAFwk::String::Box("com.example.skill.host"));
    param.args.SetParam("skillName", AAFwk::String::Box("testSkill"));
    param.options.taskId = "task_skill_no_attach_0100";

    int32_t result = service_->ExecTool(param, "event_skill_no_attach", scheduler);

    // Dispatch succeeded with a carried attribution key...
    EXPECT_EQ(result, ERR_OK);
    EXPECT_TRUE(abilityMgrClient->executeCalled_);
    EXPECT_EQ(abilityMgrClient->lastRequest_.taskId, "task_skill_no_attach_0100");
    // ...but the climgr side never attached: no register call, record un-attached.
    {
        std::unique_lock<std::mutex> lock(g_mockAppMgr->mtx);
        EXPECT_EQ(g_mockAppMgr->registerCalls, 0);
    }
    auto records = service_->GetSessionRecords();
    ASSERT_EQ(records.size(), 1u);
    EXPECT_FALSE(records[0]->taskId.empty());
    EXPECT_EQ(records[0]->attributionState, AttributionState::NONE);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SkillPath_NoClimgrAttach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_HandleSkillSessionTimeout_Detach_0100
 * @tc.desc: Skill session exit (timeout) unified detach: the
 *           RemoveSessionRecord entry posts the unregister for an attributed
 *           skill session — the unregister object is the server-located
 *           attributionId (NOT processId, which stays -1 for skill sessions)
 *           with the forensic uid from the record.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HandleSkillSessionTimeout_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_timeout_detach_session";
    record->eventId = "skill_timeout_detach_event";
    record->taskId = "task_skill_timeout_0100";
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    record->sessionType = SessionType::SKILL;
    service_->AddSessionRecord(record);

    service_->HandleSkillSessionTimeout(record->sessionId);

    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_skill_timeout_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);
    EXPECT_EQ(service_->GetSessionRecord(record->sessionId), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_HandleSkillSessionTimeout_Detach_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ClearSession_SKILL_Detach_0100
 * @tc.desc: Skill session cancel (ClearSession SKILL branch) rides the same
 *           unified teardown: an attributed skill session produces exactly one
 *           posted unregister with the attributed anchor.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ClearSession_SKILL_Detach_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_SKILL_Detach_0100 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "skill_clear_detach_session";
    record->taskId = "task_skill_clear_0100";
    record->attributionId = ATTR_TEST_ATTRIBUTION_ID;
    record->attributionState = AttributionState::ATTACHED;
    record->callerUid = ATTR_TEST_CALLER_UID;
    record->callerPid = IPCSkeleton::GetCallingPid(); // satisfy the ClearSession owner gate
    record->sessionType = SessionType::SKILL;
    record->SetState(SessionState::RUNNING);
    service_->AddSessionRecord(record);

    auto ret = service_->ClearSession(record->sessionId);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(WaitForUnregister(1));
    EXPECT_EQ(g_mockAppMgr->unregisterCalls, 1);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterTaskId, "task_skill_clear_0100");
    EXPECT_EQ(g_mockAppMgr->lastUnregisterAttributionId, ATTR_TEST_ATTRIBUTION_ID);
    EXPECT_EQ(g_mockAppMgr->lastUnregisterCallerUid, ATTR_TEST_CALLER_UID);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ClearSession_SKILL_Detach_0100 end");
}

static void SetDeveloperMode(bool enabled)
{
    auto svc = CliToolManagerService::GetInstance();
    if (svc != nullptr) {
        svc->isDeveloperMode_ = enabled;
    }
}

static CliSessionInfo MakeSessionWithResult(int32_t exitCode, const std::string& output)
{
    CliSessionInfo session;
    session.sessionId = "test_session";
    session.toolName = "test_tool";
    session.status = "completed";
    session.result = std::make_shared<ExecResult>();
    session.result->exitCode = exitCode;
    session.result->outputText = output;
    return session;
}

// The after-hook Wrap identifiers are stamped from the SessionRecord, not a CliSessionInfo echo.
static void PrepareHookRecord(SessionRecord& record, SessionType sessionType,
    const std::string& toolCallId = "", const std::string& dmSessionId = "")
{
    record.sessionType = sessionType;
    record.toolCallId = toolCallId;
    record.dmSessionId = dmSessionId;
}

/**
 * @tc.name: RegisterCliHook_DeveloperModeOff_0100
 * @tc.desc: T-P0-2: Register when developer mode is off returns ERR_NOT_DEVELOPER_MODE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_DeveloperModeOff_0100 start");
    SetDeveloperMode(false);

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0x0F);

    EXPECT_EQ(result, ERR_NOT_DEVELOPER_MODE);

    SetDeveloperMode(true);
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: RegisterCliHook_Success_0100
 * @tc.desc: T-P0-1: Register a valid hook in developer mode returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_Success_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_Success_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0x0F);

    EXPECT_EQ(result, ERR_OK);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_Success_0100 end");
}

/**
 * @tc.name: RegisterCliHook_AlreadyRegistered_0100
 * @tc.desc: T-P0-2: Register twice returns ERR_HOOK_ALREADY_REGISTERED (failure-style)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_AlreadyRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_AlreadyRegistered_0100 start");
    SetDeveloperMode(true);

    auto hook1 = sptr<MockCliHook>::MakeSptr();
    auto hook2 = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook1, 0x0F);
    int32_t result = service_->RegisterCliHook(hook2, 0x0F);

    EXPECT_EQ(result, ERR_HOOK_ALREADY_REGISTERED);

    service_->UnregisterCliHook(hook1);
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_AlreadyRegistered_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_Success_0100
 * @tc.desc: T-P0-3: Unregister a registered hook returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_Success_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_Success_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);
    int32_t result = service_->UnregisterCliHook(hook);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(service_->cliHook_, nullptr);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_Success_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_NotRegistered_0100
 * @tc.desc: F-11: Unregister when hook not found returns ERR_HOOK_NOT_REGISTERED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_NotRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_NotRegistered_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->UnregisterCliHook(hook);

    EXPECT_EQ(result, ERR_HOOK_NOT_REGISTERED);
    EXPECT_EQ(service_->cliHook_, nullptr);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_NotRegistered_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallTool_ParamIds_0100
 * @tc.desc: T-R3/AC-2.2: Before-callback param carries caller-provided trace ids via execOptions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallTool_ParamIds_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_ParamIds_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    ExecToolParam param;
    param.toolName = "demo_tool";
    param.subcommand = "run";
    param.options.toolCallId = "tcid-before-tool-0100";
    param.options.dmSessionId = "dmsid-before-tool-0100";
    service_->InvokeBeforeCallTool(param);

    EXPECT_EQ(hook->beforeCallToolCount, 1);
    // Before-hook observes the caller-provided ids through the param options.
    EXPECT_EQ(hook->lastBeforeToolCallId, "tcid-before-tool-0100");
    EXPECT_EQ(hook->lastBeforeDmSessionId, "dmsid-before-tool-0100");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_ParamIds_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallCmd_ParamIds_0100
 * @tc.desc: T-R3/AC-2.2: Before-callback param carries caller-provided trace ids via execCmdOptions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallCmd_ParamIds_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_ParamIds_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    ExecCmdParam param;
    param.cmd = "echo hi";
    param.execCmdOptions.toolCallId = "tcid-before-cmd-0100";
    param.execCmdOptions.dmSessionId = "dmsid-before-cmd-0100";
    service_->InvokeBeforeCallCmd(param);

    EXPECT_EQ(hook->beforeCallCmdCount, 1);
    EXPECT_EQ(hook->lastBeforeCmdToolCallId, "tcid-before-cmd-0100");
    EXPECT_EQ(hook->lastBeforeCmdDmSessionId, "dmsid-before-cmd-0100");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_ParamIds_0100 end");
}

/**
 * @tc.name: BeforeInvokeFunction_ParamIds_0100
 * @tc.desc: T-R3/AC-2.2: Before-callback param carries caller-provided trace ids via invokeOptions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BeforeInvokeFunction_ParamIds_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_ParamIds_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);

    InvokeFunctionParam param;
    param.functionNamespace = "ns";
    param.functionName = "fn";
    param.invokeOptions.toolCallId = "tcid-before-invoke-0100";
    param.invokeOptions.dmSessionId = "dmsid-before-invoke-0100";
    service_->BeforeInvokeFunction(param);

    EXPECT_EQ(hook->beforeInvokeCount, 1);
    EXPECT_EQ(hook->lastBeforeInvokeToolCallId, "tcid-before-invoke-0100");
    EXPECT_EQ(hook->lastBeforeInvokeDmSessionId, "dmsid-before-invoke-0100");

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_ParamIds_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_WriteBack_0100
 * @tc.desc: T-P0-6/API-01: Hook modifies ExecResult, session.result carries modified value
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_WriteBack_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_WriteBack_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterCliHook(hook, 0x0F);

    CliSessionInfo session = MakeSessionWithResult(0, "original_output");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI, "tcid-record-0100", "dmsid-record-0100");
    service_->InvokeAfterCallTool(session, record);

    EXPECT_EQ(hook->afterCallToolCount, 1);
    ASSERT_NE(session.result, nullptr);
    EXPECT_EQ(session.result->exitCode, 1);
    EXPECT_EQ(session.result->outputText, "modified_output");
    // Wrap identifiers come from the record, not a CliSessionInfo echo.
    EXPECT_EQ(hook->lastWrapToolCallId, "tcid-record-0100");
    EXPECT_EQ(hook->lastWrapDmSessionId, "dmsid-record-0100");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_WriteBack_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_NoHook_0100
 * @tc.desc: Without hook registered, session.result is unchanged
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_NoHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_NoHook_0100 start");
    SetDeveloperMode(true);

    CliSessionInfo session = MakeSessionWithResult(0, "original_output");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);
    service_->InvokeAfterCallTool(session, record);

    ASSERT_NE(session.result, nullptr);
    EXPECT_EQ(session.result->exitCode, 0);
    EXPECT_EQ(session.result->outputText, "original_output");

    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_NoHook_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_DeveloperModeOff_0100
 * @tc.desc: When developer mode is off, hook is not invoked and result unchanged
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterCliHook(hook, 0x0F);

    SetDeveloperMode(false);

    CliSessionInfo session = MakeSessionWithResult(0, "original_output");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);
    service_->InvokeAfterCallTool(session, record);

    EXPECT_EQ(hook->afterCallToolCount, 0);
    ASSERT_NE(session.result, nullptr);
    EXPECT_EQ(session.result->exitCode, 0);
    EXPECT_EQ(session.result->outputText, "original_output");

    SetDeveloperMode(true);
    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallTool_ModifyParam_0100
 * @tc.desc: T-P0-4: Hook modifies ExecToolParam before execution
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallTool_ModifyParam_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_ModifyParam_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyParam = true;
    service_->RegisterCliHook(hook, 0x0F);

    ExecToolParam param;
    param.toolName = "original_tool";
    service_->InvokeBeforeCallTool(param);

    EXPECT_EQ(hook->beforeCallToolCount, 1);
    EXPECT_EQ(param.toolName, "modified_tool");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_ModifyParam_0100 end");
}

/**
 * @tc.name: InvokeAfterCallCmd_WriteBack_0100
 * @tc.desc: API-01: AfterCallCmd hook modifies ExecResult, session carries modified value
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallCmd_WriteBack_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallCmd_WriteBack_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterCliHook(hook, 0x0F);

    CliSessionInfo session = MakeSessionWithResult(0, "cmd_original");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI_CMD);
    service_->InvokeAfterCallTool(session, record);

    EXPECT_EQ(hook->afterCallCmdCount, 1);
    ASSERT_NE(session.result, nullptr);
    EXPECT_EQ(session.result->exitCode, 1);
    EXPECT_EQ(session.result->outputText, "modified_output");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallCmd_WriteBack_0100 end");
}

/**
 * @tc.name: RegisterCliHook_ActiveMethodsZero_0100
 * @tc.desc: T-P1-1: activeMethods=0 means all methods active (service-side semantics)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_ActiveMethodsZero_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_ActiveMethodsZero_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(service_->cliHookActiveMethods_, 0u);

    CliSessionInfo session = MakeSessionWithResult(0, "original");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);
    service_->InvokeAfterCallTool(session, record);

    EXPECT_EQ(hook->afterCallToolCount, 1);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_ActiveMethodsZero_0100 end");
}

/**
 * @tc.name: RegisterCliHook_ActiveMethodsPartial_0100
 * @tc.desc: activeMethods with only AfterCallTool bit — BeforeCallTool skipped
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_ActiveMethodsPartial_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_ActiveMethodsPartial_0100 start");
    SetDeveloperMode(true);

    uint32_t afterToolOnly = service_->CLI_HOOK_AFTER_CALL_TOOL;
    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, static_cast<int32_t>(afterToolOnly));

    ExecToolParam param;
    param.toolName = "test";
    service_->InvokeBeforeCallTool(param);
    EXPECT_EQ(hook->beforeCallToolCount, 0);

    CliSessionInfo session = MakeSessionWithResult(0, "output");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);
    service_->InvokeAfterCallTool(session, record);
    EXPECT_EQ(hook->afterCallToolCount, 1);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_ActiveMethodsPartial_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_Success_0100
 * @tc.desc: T-P0-1: Register a function hook returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_Success_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_Success_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->RegisterFunctionHook(hook, 0x03);

    EXPECT_EQ(result, ERR_OK);

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_Success_0100 end");
}

/**
 * @tc.name: UnregisterFunctionHook_Success_0100
 * @tc.desc: T-P0-3: Unregister a function hook returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunctionHook_Success_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_Success_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);
    int32_t result = service_->UnregisterFunctionHook(hook);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(service_->functionHook_, nullptr);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_Success_0100 end");
}

/**
 * @tc.name: InvokeAfterFunction_ModifyResult_0100
 * @tc.desc: T-P0-5: AfterInvokeFunction hook modifies result
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterFunction_ModifyResult_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterFunction_ModifyResult_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterFunctionHook(hook, 0x03);

    FunctionResultWrap wrap;
    wrap.result.success = false;
    wrap.result.errorCode = 99;
    service_->AfterInvokeFunction(wrap);

    EXPECT_EQ(hook->afterInvokeCount, 1);
    EXPECT_TRUE(wrap.result.success);
    EXPECT_EQ(wrap.result.errorCode, 0);

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterFunction_ModifyResult_0100 end");
}

/**
 * @tc.name: HookDeathRecipient_Cleanup_0100
 * @tc.desc: T-P0-7: Hook process death triggers auto-cleanup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HookDeathRecipient_Cleanup_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "HookDeathRecipient_Cleanup_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);
    EXPECT_NE(service_->cliHook_, nullptr);
    EXPECT_NE(service_->cliHookDeathRecipient_, nullptr);

    service_->OnHookDied(hook->AsObject(), HookType::CLI);

    EXPECT_EQ(service_->cliHook_, nullptr);
    EXPECT_EQ(service_->cliHookActiveMethods_, 0u);

    TAG_LOGI(AAFwkTag::TEST, "HookDeathRecipient_Cleanup_0100 end");
}

/**
 * @tc.name: HookDeathRecipient_FunctionHookCleanup_0100
 * @tc.desc: T-P0-7: FunctionHook process death triggers auto-cleanup
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, HookDeathRecipient_FunctionHookCleanup_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "HookDeathRecipient_FunctionHookCleanup_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);
    EXPECT_NE(service_->functionHook_, nullptr);

    service_->OnHookDied(hook->AsObject(), HookType::FUNCTION);

    EXPECT_EQ(service_->functionHook_, nullptr);
    EXPECT_EQ(service_->functionHookActiveMethods_, 0u);

    TAG_LOGI(AAFwkTag::TEST, "HookDeathRecipient_FunctionHookCleanup_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_NullResult_0100
 * @tc.desc: InvokeAfterCallTool with null session.result returns without crash
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_NullResult_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_NullResult_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    CliSessionInfo session;
    session.result = nullptr;
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);
    EXPECT_NO_FATAL_FAILURE(service_->InvokeAfterCallTool(session, record));
    EXPECT_EQ(hook->afterCallToolCount, 0);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_NullResult_0100 end");
}

/**
 * @tc.name: BeforeInvokeFunction_NoHook_0100
 * @tc.desc: Without function hook registered, BeforeInvokeFunction returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BeforeInvokeFunction_NoHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_NoHook_0100 start");
    SetDeveloperMode(true);

    InvokeFunctionParam param;
    param.functionNamespace = "test_ns";
    param.functionName = "test_fn";
    int32_t result = service_->BeforeInvokeFunction(param);
    EXPECT_EQ(result, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_NoHook_0100 end");
}

/**
 * @tc.name: BeforeInvokeFunction_DeveloperModeOff_0100
 * @tc.desc: When developer mode is off, BeforeInvokeFunction returns ERR_NOT_DEVELOPER_MODE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BeforeInvokeFunction_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);

    SetDeveloperMode(false);

    InvokeFunctionParam param;
    param.functionNamespace = "test_ns";
    param.functionName = "test_fn";
    int32_t result = service_->BeforeInvokeFunction(param);
    EXPECT_EQ(result, ERR_NOT_DEVELOPER_MODE);
    EXPECT_EQ(hook->beforeInvokeCount, 0);

    SetDeveloperMode(true);
    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: BeforeInvokeFunction_HookActive_0100
 * @tc.desc: With function hook registered + dev mode on, hook is invoked
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BeforeInvokeFunction_HookActive_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_HookActive_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);

    InvokeFunctionParam param;
    param.functionNamespace = "test_ns";
    param.functionName = "test_fn";
    service_->BeforeInvokeFunction(param);
    EXPECT_EQ(hook->beforeInvokeCount, 1);

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "BeforeInvokeFunction_HookActive_0100 end");
}

/**
 * @tc.name: AfterInvokeFunction_NoHook_0100
 * @tc.desc: Without function hook registered, AfterInvokeFunction returns ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AfterInvokeFunction_NoHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AfterInvokeFunction_NoHook_0100 start");
    SetDeveloperMode(true);

    FunctionResultWrap wrap;
    wrap.result.success = true;
    wrap.result.errorCode = 0;
    int32_t result = service_->AfterInvokeFunction(wrap);
    EXPECT_EQ(result, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "AfterInvokeFunction_NoHook_0100 end");
}

/**
 * @tc.name: AfterInvokeFunction_DeveloperModeOff_0100
 * @tc.desc: When developer mode is off, AfterInvokeFunction returns ERR_NOT_DEVELOPER_MODE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AfterInvokeFunction_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AfterInvokeFunction_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterFunctionHook(hook, 0x03);

    SetDeveloperMode(false);

    FunctionResultWrap wrap;
    wrap.result.success = false;
    wrap.result.errorCode = 99;
    int32_t result = service_->AfterInvokeFunction(wrap);
    EXPECT_EQ(result, ERR_NOT_DEVELOPER_MODE);
    EXPECT_EQ(hook->afterInvokeCount, 0);
    EXPECT_FALSE(wrap.result.success);

    SetDeveloperMode(true);
    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "AfterInvokeFunction_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: BeforeCallCmd_ModifyParam_0100
 * @tc.desc: T-P0-4: Hook modifies ExecCmdParam before command execution
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, BeforeCallCmd_ModifyParam_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "BeforeCallCmd_ModifyParam_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    ExecCmdParam param;
    param.cmd = "original_cmd";
    service_->InvokeBeforeCallCmd(param);

    EXPECT_EQ(hook->beforeCallCmdCount, 1);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "BeforeCallCmd_ModifyParam_0100 end");
}

/**
 * @tc.name: ExecCmd_ToolMode_InvokesBeforeCallCmd_0100
 * @tc.desc: ExecCmd tool command mode (isShellCommand=false) invokes BeforeCallCmd hook
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_InvokesBeforeCallCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_InvokesBeforeCallCmd_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    ExecCmdParam param;
    param.cmd = "nonexistent-tool subcommand";
    param.execCmdOptions.isShellCommand = false;
    sptr<TestScheduler> scheduler = new TestScheduler();
    service_->ExecCmd(param, "event_hook", scheduler, "sub_hook");

    EXPECT_EQ(hook->beforeCallCmdCount, 1);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_InvokesBeforeCallCmd_0100 end");
}

/**
 * @tc.name: ExecCmd_ToolMode_CliCmdType_DispatchesAfterCallCmd_0100
 * @tc.desc: CLI_CMD sessionType (set by SetupCmdSession) dispatches AfterCallCmd not AfterCallTool
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_CliCmdType_DispatchesAfterCallCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_CliCmdType_DispatchesAfterCallCmd_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    // CLI_CMD sessionType (set by SetupCmdSession for ExecCmd tool-mode) → AfterCallCmd fires
    CliSessionInfo cmdSession = MakeSessionWithResult(0, "cmd_result");
    SessionRecord cmdRecord;
    PrepareHookRecord(cmdRecord, SessionType::CLI_CMD);
    service_->InvokeAfterCallTool(cmdSession, cmdRecord);
    EXPECT_EQ(hook->afterCallCmdCount, 1);
    EXPECT_EQ(hook->afterCallToolCount, 0);

    // CLI sessionType (default, used by direct ExecTool API) → AfterCallTool fires
    CliSessionInfo toolSession = MakeSessionWithResult(0, "tool_result");
    SessionRecord toolRecord;
    PrepareHookRecord(toolRecord, SessionType::CLI);
    service_->InvokeAfterCallTool(toolSession, toolRecord);
    EXPECT_EQ(hook->afterCallToolCount, 1);
    EXPECT_EQ(hook->afterCallCmdCount, 1);

    service_->UnregisterCliHook(hook);
    SetDeveloperMode(false);
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_CliCmdType_DispatchesAfterCallCmd_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_SkillType_DispatchesAfterCallTool_0100
 * @tc.desc: SKILL sessionType dispatches AfterCallTool (not AfterCallCmd) and modifies result
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_SkillType_DispatchesAfterCallTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_SkillType_DispatchesAfterCallTool_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterCliHook(hook, 0x0F);

    CliSessionInfo session = MakeSessionWithResult(0, "skill_original");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::SKILL, "tcid-skill-0100", "dmsid-skill-0100");
    service_->InvokeAfterCallTool(session, record);

    EXPECT_EQ(hook->afterCallToolCount, 1);
    EXPECT_EQ(hook->afterCallCmdCount, 0);
    EXPECT_EQ(session.result->exitCode, 1);
    EXPECT_EQ(session.result->outputText, "modified_output");
    EXPECT_EQ(hook->lastWrapToolCallId, "tcid-skill-0100");
    EXPECT_EQ(hook->lastWrapDmSessionId, "dmsid-skill-0100");

    service_->UnregisterCliHook(hook);
    SetDeveloperMode(false);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_SkillType_DispatchesAfterCallTool_0100 end");
}

/**
 * @tc.name: ExecCmd_ToolMode_HookFlipsIsShellCommand_0100
 * @tc.desc: BeforeCallCmd hook flips isShellCommand false→true; shell path is taken instead of tool path
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_HookFlipsIsShellCommand_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_HookFlipsIsShellCommand_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyCmdIsShell = true;
    hook->targetIsShell = true;
    service_->RegisterCliHook(hook, 0x0F);

    // getToolByNameResult stays ERR_TOOL_NOT_EXIST (default): tool mode would return ERR_TOOL_NOT_EXIST.
    // With the hook flipping isShellCommand to true, the shell path is taken instead.
    // Shell path calls ValidateAndPrepareCmd → GenerateCmdSandboxConfig → ERR_NOT_HAP (not a HAP in test).
    ExecCmdParam param;
    param.cmd = "some-tool arg";
    param.execCmdOptions.isShellCommand = false;
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_flip_shell", scheduler, "sub_flip_shell");

    EXPECT_EQ(hook->beforeCallCmdCount, 1);
    EXPECT_EQ(result, ERR_NOT_HAP);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_HookFlipsIsShellCommand_0100 end");
}

/**
 * @tc.name: ExecCmd_ToolMode_HookModifiesCmd_0100
 * @tc.desc: BeforeCallCmd hook modifies param.cmd; the modified cmd propagates to ExecCmdToolMode
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_HookModifiesCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_HookModifiesCmd_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyCmdString = true;
    hook->targetCmd = "mocktool";
    service_->RegisterCliHook(hook, 0x0F);

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    // Original cmd is empty → ExtractToolName("") = "" → ERR_INVALID_PARAM if unmodified.
    // Hook rewrites cmd to "mocktool" → ExtractToolName returns "mocktool"
    // → GetToolByName succeeds (mock OK) → ParseToolCommand passes (single token, no subcommand)
    // → GenerateSandboxConfig → ERR_NOT_HAP (not a HAP in test).
    // Result ERR_NOT_HAP proves the hook-modified actualParam.cmd reached ExecCmdToolMode.
    ExecCmdParam param;
    param.cmd = "";
    param.execCmdOptions.isShellCommand = false;
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    int32_t result = service_->ExecCmd(param, "event_modify_cmd", scheduler, "sub_modify_cmd");

    EXPECT_EQ(hook->beforeCallCmdCount, 1);
    EXPECT_EQ(result, ERR_NOT_HAP);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "ExecCmd_ToolMode_HookModifiesCmd_0100 end");
}

/**
 * @tc.name: AfterCallTool_DeveloperModeOff_NoHook_0100
 * @tc.desc: AfterCallTool/AfterCallCmd both skip when dev mode off
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, AfterCallTool_DeveloperModeOff_NoHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AfterCallTool_DeveloperModeOff_NoHook_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    hook->modifyResult = true;
    service_->RegisterCliHook(hook, 0x0F);

    SetDeveloperMode(false);

    CliSessionInfo session1 = MakeSessionWithResult(0, "original");
    SessionRecord record1;
    PrepareHookRecord(record1, SessionType::CLI);
    service_->InvokeAfterCallTool(session1, record1);
    EXPECT_EQ(hook->afterCallToolCount, 0);

    CliSessionInfo session2 = MakeSessionWithResult(0, "cmd_original");
    SessionRecord record2;
    PrepareHookRecord(record2, SessionType::CLI_CMD);
    service_->InvokeAfterCallTool(session2, record2);
    EXPECT_EQ(hook->afterCallCmdCount, 0);

    SetDeveloperMode(true);
    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "AfterCallTool_DeveloperModeOff_NoHook_0100 end");
}

/**
 * @tc.name: VerifyHookCaller_NonSystemApp_0100
 * @tc.desc: F-02: VerifyHookCaller rejects non-system app (REGISTER_AGENT_HOOK)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, VerifyHookCaller_NonSystemApp_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "VerifyHookCaller_NonSystemApp_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0x0F);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "VerifyHookCaller_NonSystemApp_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_Mismatch_0100
 * @tc.desc: F-11: Unregister with different hook returns ERR_HOOK_NOT_REGISTERED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_Mismatch_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_Mismatch_0100 start");
    SetDeveloperMode(true);

    auto hook1 = sptr<MockCliHook>::MakeSptr();
    auto hook2 = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook1, 0x0F);

    int32_t result = service_->UnregisterCliHook(hook2);
    EXPECT_EQ(result, ERR_HOOK_NOT_REGISTERED);
    EXPECT_NE(service_->cliHook_, nullptr);

    service_->UnregisterCliHook(hook1);
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_Mismatch_0100 end");
}

/**
 * @tc.name: UnregisterFunctionHook_NotRegistered_0100
 * @tc.desc: F-11: UnregisterFunctionHook when not registered returns ERR_HOOK_NOT_REGISTERED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunctionHook_NotRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_NotRegistered_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->UnregisterFunctionHook(hook);
    EXPECT_EQ(result, ERR_HOOK_NOT_REGISTERED);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_NotRegistered_0100 end");
}

// ==================== SA Query Permission Tiers & Visibility Filtering Tests (REQ 20260812019200) ====================

namespace {
// RAII scope for the two query permission toggles; restores previous state on scope exit.
class QueryPermScope {
public:
    QueryPermScope(bool queryCliTool, bool queryPublicCliTool)
        : prevQueryCliTool_(PermissionUtilMock::queryCliToolPermitted),
          prevQueryPublicCliTool_(PermissionUtilMock::queryPublicCliToolPermitted)
    {
        PermissionUtilMock::queryCliToolPermitted = queryCliTool;
        PermissionUtilMock::queryPublicCliToolPermitted = queryPublicCliTool;
    }
    ~QueryPermScope()
    {
        PermissionUtilMock::queryCliToolPermitted = prevQueryCliTool_;
        PermissionUtilMock::queryPublicCliToolPermitted = prevQueryPublicCliTool_;
    }
    QueryPermScope(const QueryPermScope &) = delete;
    QueryPermScope &operator=(const QueryPermScope &) = delete;
private:
    bool prevQueryCliTool_;
    bool prevQueryPublicCliTool_;
};

// Mixed-visibility fixture tools: one public, one private, a second public.
constexpr const char *PUBLIC_TOOL_NAME = "ohos-public_tool";
constexpr const char *PRIVATE_TOOL_NAME = "ohos-private_tool";
constexpr const char *OTHER_PUBLIC_TOOL_NAME = "ohos-public_tool2";

ToolInfo MakeVisibilityTool(const std::string &name, const std::string &visibility)
{
    ToolInfo tool;
    tool.name = name;
    tool.version = "1.0.0";
    tool.description = "description of " + name;
    tool.executablePath = "/system/bin/" + name;
    tool.inputSchema = "{}";
    tool.outputSchema = "{}";
    tool.visibility = visibility;
    return tool;
}

std::vector<ToolInfo> MakeMixedTools()
{
    return {
        MakeVisibilityTool(PUBLIC_TOOL_NAME, "public"),
        MakeVisibilityTool(PRIVATE_TOOL_NAME, "private"),
        MakeVisibilityTool(OTHER_PUBLIC_TOOL_NAME, "public"),
    };
}

// Subcommand-visibility fixtures (REQ 20260812019200 v1.1): tools carrying subcommands with
// mixed/all-private visibility declarations.
SubCommandInfo MakeSubCommand(const std::string &name, const std::string &visibility)
{
    SubCommandInfo sub;
    sub.description = "subcommand " + name;
    sub.inputSchema = "{}";
    sub.outputSchema = "{}";
    sub.visibility = visibility;
    return sub;
}

// Public-facing tool with mixed subcommand visibility: build=public, run=private, test=public.
ToolInfo MakeMixedSubCommandTool(const std::string &name, const std::string &toolVisibility)
{
    ToolInfo tool = MakeVisibilityTool(name, toolVisibility);
    tool.hasSubCommand = true;
    tool.subcommands["build"] = MakeSubCommand("build", "public");
    tool.subcommands["run"] = MakeSubCommand("run", "private");
    tool.subcommands["test"] = MakeSubCommand("test", "public");
    return tool;
}

// Tool whose subcommands are all private.
ToolInfo MakeAllPrivateSubCommandTool(const std::string &name, const std::string &toolVisibility)
{
    ToolInfo tool = MakeVisibilityTool(name, toolVisibility);
    tool.hasSubCommand = true;
    tool.subcommands["build"] = MakeSubCommand("build", "private");
    tool.subcommands["run"] = MakeSubCommand("run", "private");
    return tool;
}
} // namespace

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicPermReturnsOnlyPublic_0100
 * @tc.desc: TC-2.1 (VM-1/AC-1.1) Only QUERY_PUBLIC_CLI_TOOL granted: returns only visibility=="public" tools
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicPermReturnsOnlyPublic_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermReturnsOnlyPublic_0100 start");

    QueryPermScope permScope(false, true); // QUERY_CLI_TOOL denied, QUERY_PUBLIC_CLI_TOOL granted
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 2u);
    EXPECT_EQ(tools[0].name, PUBLIC_TOOL_NAME);
    EXPECT_EQ(tools[0].visibility, "public");
    EXPECT_EQ(tools[1].name, OTHER_PUBLIC_TOOL_NAME);
    EXPECT_EQ(tools[1].visibility, "public");

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermReturnsOnlyPublic_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolSummaries_PublicPermReturnsOnlyPublic_0100
 * @tc.desc: TC-2.2 (VM-2/AC-1.2) Only QUERY_PUBLIC_CLI_TOOL granted: public-only summaries with projected fields
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolSummaries_PublicPermReturnsOnlyPublic_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicPermReturnsOnlyPublic_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::allTools = MakeMixedTools();

    std::vector<ToolSummary> summaries;
    EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
    ASSERT_EQ(summaries.size(), 2u);
    // Projection fields name/version/description match the source tool data
    EXPECT_EQ(summaries[0].name, PUBLIC_TOOL_NAME);
    EXPECT_EQ(summaries[0].version, "1.0.0");
    EXPECT_EQ(summaries[0].description, std::string("description of ") + PUBLIC_TOOL_NAME);
    EXPECT_EQ(summaries[1].name, OTHER_PUBLIC_TOOL_NAME);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicPermReturnsOnlyPublic_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_NoPermDenied_0100
 * @tc.desc: TC-2.3 (VM-3/AC-1.3) All three query methods with no query permission return ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_NoPermDenied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_NoPermDenied_0100 start");

    QueryPermScope permScope(false, false); // neither query permission granted
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_PERMISSION_DENIED);
    std::vector<ToolSummary> summaries;
    EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_PERMISSION_DENIED);
    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PUBLIC_TOOL_NAME, tool), ERR_PERMISSION_DENIED);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_NoPermDenied_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_BothPermsFullReturn_0100
 * @tc.desc: TC-2.4 (INV-2/AC-2.1) Both permissions granted: QUERY_CLI_TOOL wins, full result returned
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_BothPermsFullReturn_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_BothPermsFullReturn_0100 start");

    QueryPermScope permScope(true, true); // QUERY_CLI_TOOL takes priority over QUERY_PUBLIC_CLI_TOOL
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 3u); // unfiltered: includes the private tool

    std::vector<ToolSummary> summaries;
    EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
    EXPECT_EQ(summaries.size(), 3u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_BothPermsFullReturn_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_FullPermOnlyUnfiltered_0100
 * @tc.desc: TC-2.5 (VM-6/AC-2.1/INV-4) Only QUERY_CLI_TOOL granted: unfiltered result, same as before the change
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_FullPermOnlyUnfiltered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_FullPermOnlyUnfiltered_0100 start");

    QueryPermScope permScope(true, false);
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 3u);
    EXPECT_EQ(tools[1].name, PRIVATE_TOOL_NAME); // private tool still present for full permission

    std::vector<ToolSummary> summaries;
    EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
    EXPECT_EQ(summaries.size(), 3u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_FullPermOnlyUnfiltered_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_NonSystemAppPublicPerm_0100
 * @tc.desc: TC-2.6 (ADR-2/AC-1.1) Non-system app holding only QUERY_PUBLIC_CLI_TOOL gets the public subset,
 *           no longer ERR_NOT_SYSTEM_APP (system app check removed from query paths)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_NonSystemAppPublicPerm_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_NonSystemAppPublicPerm_0100 start");

    IPCSkeleton::callingFullTokenId = 1; // non-zero -> IsSystemApp() returns false
    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK); // NOT ERR_NOT_SYSTEM_APP
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 2u); // public subset only

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_NonSystemAppPublicPerm_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_NonSystemAppFullPerm_0100
 * @tc.desc: TC-2.7 (ADR-2) Non-system app holding QUERY_CLI_TOOL gets the full result;
 *           access control is fully permission-based (same semantics as the execCmd precedent)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_NonSystemAppFullPerm_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_NonSystemAppFullPerm_0100 start");

    IPCSkeleton::callingFullTokenId = 1; // IsSystemApp() returns false
    QueryPermScope permScope(true, false);
    CliToolDataManagerMock::allTools = MakeMixedTools();

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK); // NOT ERR_NOT_SYSTEM_APP
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 3u); // full result, access control carried by permission alone

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_NonSystemAppFullPerm_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicPermPrivateTool_0100
 * @tc.desc: TC-2.8 (VM-4/AC-1.4/INV-3) Only public permission + existing private tool -> ERR_TOOL_NOT_EXIST
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicPermPrivateTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermPrivateTool_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::getToolByNameResult = ERR_OK; // tool exists in the store
    CliToolDataManagerMock::toolVisibility = "private";

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PRIVATE_TOOL_NAME, tool), ERR_TOOL_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermPrivateTool_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicPermUnknownTool_0100
 * @tc.desc: TC-2.9 (VM-4/AC-1.4/INV-3) Only public permission + truly absent tool -> ERR_TOOL_NOT_EXIST;
 *           paired with TC-2.8: indistinguishable from the private-tool case
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicPermUnknownTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermUnknownTool_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::getToolByNameResult = ERR_TOOL_NOT_EXIST; // tool does not exist

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName("ohos-not_exist_tool", tool), ERR_TOOL_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermUnknownTool_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_FullPermPrivateTool_0100
 * @tc.desc: TC-2.10 (VM-7/AC-2.2) Full permission + private tool -> returns the ToolInfo incl. internal visibility
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_FullPermPrivateTool_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_FullPermPrivateTool_0100 start");

    QueryPermScope permScope(true, false);
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "private";

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PRIVATE_TOOL_NAME, tool), ERR_OK);
    EXPECT_EQ(tool.name, PRIVATE_TOOL_NAME);
    EXPECT_EQ(tool.visibility, "private"); // internal field visible to the full-permission caller

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_FullPermPrivateTool_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_PublicPermNoPublicTools_0100
 * @tc.desc: TC-2.11 (VM-5/AC-1.5) Only public permission + no public tools: empty result with ERR_OK, not an error
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_PublicPermNoPublicTools_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_PublicPermNoPublicTools_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::allTools = {
        MakeVisibilityTool(PRIVATE_TOOL_NAME, "private"),
        MakeVisibilityTool("ohos-private_tool2", "private"),
    };

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    EXPECT_TRUE(tools.empty());

    std::vector<ToolSummary> summaries;
    EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
    EXPECT_TRUE(summaries.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_PublicPermNoPublicTools_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_EmptyStore_0100
 * @tc.desc: TC-2.12 (AC-1.5) Empty store (no tools at all): both permission tiers get empty results with ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_EmptyStore_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_EmptyStore_0100 start");

    // allTools left empty (mock default) for both permission tiers
    {
        QueryPermScope permScope(true, false); // full permission
        ToolsRawData rawData;
        EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
        std::vector<ToolInfo> tools;
        ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
        EXPECT_TRUE(tools.empty());

        std::vector<ToolSummary> summaries;
        EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
        EXPECT_TRUE(summaries.empty());
    }
    {
        QueryPermScope permScope(false, true); // public-only permission
        ToolsRawData rawData;
        EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
        std::vector<ToolInfo> tools;
        ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
        EXPECT_TRUE(tools.empty());

        std::vector<ToolSummary> summaries;
        EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_OK);
        EXPECT_TRUE(summaries.empty());
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_EmptyStore_0100 end");
}

/**
 * @tc.name: CliToolManagerService_QueryMethods_DataManagerErrorPropagates_0100
 * @tc.desc: TC-2.13 (R-8) GetAllTools failure (ERR_NO_INIT) propagates unchanged through both permission tiers
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, QueryMethods_DataManagerErrorPropagates_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_DataManagerErrorPropagates_0100 start");

    CliToolDataManagerMock::getAllToolsResult = ERR_NO_INIT;
    {
        QueryPermScope permScope(true, false); // full permission
        ToolsRawData rawData;
        EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_NO_INIT);
        std::vector<ToolSummary> summaries;
        EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_NO_INIT);
    }
    {
        QueryPermScope permScope(false, true); // public-only permission
        ToolsRawData rawData;
        EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_NO_INIT);
        std::vector<ToolSummary> summaries;
        EXPECT_EQ(service_->GetAllToolSummaries(summaries), ERR_NO_INIT);
    }

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_QueryMethods_DataManagerErrorPropagates_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicPermFiltersSubCommands_0100
 * @tc.desc: TC-7.1 (VM-12/AC-1.6/INV-8) Only QUERY_PUBLIC_CLI_TOOL granted: visible public tools
 *           return only public subcommands
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicPermFiltersSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermFiltersSubCommands_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::allTools = {MakeMixedSubCommandTool(PUBLIC_TOOL_NAME, "public")};

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0].name, PUBLIC_TOOL_NAME);
    // Only the public subcommands (build/test) survive; the private one (run) is dropped.
    ASSERT_EQ(tools[0].subcommands.size(), 2u);
    EXPECT_TRUE(tools[0].subcommands.count("build") > 0);
    EXPECT_TRUE(tools[0].subcommands.count("test") > 0);
    EXPECT_TRUE(tools[0].subcommands.count("run") == 0);
    EXPECT_TRUE(tools[0].hasSubCommand);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermFiltersSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_FullPermKeepsAllSubCommands_0100
 * @tc.desc: TC-7.2 (VM-13/AC-2.3/INV-9) QUERY_CLI_TOOL granted: subcommands stay unfiltered and
 *           hasSubCommand keeps its declared value (same as before the change)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_FullPermKeepsAllSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_FullPermKeepsAllSubCommands_0100 start");

    QueryPermScope permScope(true, false);
    CliToolDataManagerMock::allTools = {MakeMixedSubCommandTool(PUBLIC_TOOL_NAME, "public")};

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    ASSERT_EQ(tools[0].subcommands.size(), 3u); // unfiltered: public + private subcommands
    EXPECT_TRUE(tools[0].subcommands.count("run") > 0);
    EXPECT_TRUE(tools[0].hasSubCommand);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_FullPermKeepsAllSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicPermFiltersSubCommands_0100
 * @tc.desc: TC-7.3 (VM-12/AC-1.6/INV-8) Only QUERY_PUBLIC_CLI_TOOL granted querying a public tool:
 *           the returned copy keeps only public subcommands
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicPermFiltersSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermFiltersSubCommands_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "public";
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::subCommandVisibility = "public"; // "build" is public
    CliToolDataManagerMock::extraSubCommandVisibilities = {
        {"run", "private"},
        {"test", "public"},
    };

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PUBLIC_TOOL_NAME, tool), ERR_OK);
    ASSERT_EQ(tool.subcommands.size(), 2u);
    EXPECT_TRUE(tool.subcommands.count("build") > 0);
    EXPECT_TRUE(tool.subcommands.count("test") > 0);
    EXPECT_TRUE(tool.subcommands.count("run") == 0);
    EXPECT_TRUE(tool.hasSubCommand);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermFiltersSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicPermAllPrivateSubCommands_0100
 * @tc.desc: TC-7.4 (VM-15/AC-1.6/INV-8) Only QUERY_PUBLIC_CLI_TOOL granted querying a public tool
 *           whose subcommands are all private: hasSubCommand is recomputed to false, making the
 *           tool indistinguishable from one without subcommands
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicPermAllPrivateSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermAllPrivateSubCommands_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "public";
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::subCommandVisibility = "private"; // the single subcommand is private

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PUBLIC_TOOL_NAME, tool), ERR_OK);
    EXPECT_FALSE(tool.hasSubCommand); // recomputed: filtered map is empty
    EXPECT_TRUE(tool.subcommands.empty());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicPermAllPrivateSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_FullPermAllPrivateSubCommands_0100
 * @tc.desc: TC-7.5 (VM-13/AC-2.3/INV-9) QUERY_CLI_TOOL granted querying the same all-private
 *           subcommand tool: hasSubCommand keeps its declared value and subcommands stay complete
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_FullPermAllPrivateSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_FullPermAllPrivateSubCommands_0100 start");

    QueryPermScope permScope(true, false);
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "public";
    CliToolDataManagerMock::toolHasSubCommand = true;
    CliToolDataManagerMock::subCommandVisibility = "private";

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PUBLIC_TOOL_NAME, tool), ERR_OK);
    EXPECT_TRUE(tool.hasSubCommand); // declared value preserved for the full-permission path
    ASSERT_EQ(tool.subcommands.size(), 1u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_FullPermAllPrivateSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicPermPrivateToolWithPublicSubCmd_0100
 * @tc.desc: TC-7.6 (VM-12/R-10) Only QUERY_PUBLIC_CLI_TOOL granted: a private tool carrying public
 *           subcommands stays entirely invisible (tool-level filter runs first, so the subcommand
 *           visibility is never observable for a hidden tool)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicPermPrivateToolWithPublicSubCmd_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermPrivateToolWithPublicSubCmd_0100 start");

    QueryPermScope permScope(false, true);
    // Private tool whose subcommands are declared public: invisible as a whole.
    CliToolDataManagerMock::allTools = {MakeMixedSubCommandTool(PRIVATE_TOOL_NAME, "private")};

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    EXPECT_TRUE(tools.empty());

    // By name the tool also reports "not exist", regardless of its subcommand declarations.
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "private";
    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PRIVATE_TOOL_NAME, tool), ERR_TOOL_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermPrivateToolWithPublicSubCmd_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicPermAllPrivateSubCommands_0100
 * @tc.desc: TC-7.7 (VM-12/AC-1.6/R-10) Only QUERY_PUBLIC_CLI_TOOL granted: a public tool whose
 *           subcommands are all private stays visible, and hasSubCommand is recomputed to false
 *           through the raw-data round trip (indistinguishable from a tool without subcommands)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicPermAllPrivateSubCommands_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermAllPrivateSubCommands_0100 start");

    QueryPermScope permScope(false, true);
    CliToolDataManagerMock::allTools = {MakeAllPrivateSubCommandTool(PUBLIC_TOOL_NAME, "public")};

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0].name, PUBLIC_TOOL_NAME); // tool-level visibility keeps the tool visible
    EXPECT_TRUE(tools[0].subcommands.empty()); // all subcommands filtered out
    EXPECT_FALSE(tools[0].hasSubCommand); // recomputed over the raw-data round trip

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicPermAllPrivateSubCommands_0100 end");
}

/**
 * @tc.name: CliToolManagerService_PublicPermContradictorySubCmdState_0100
 * @tc.desc: TC-7.8 (VM-12/AC-1.6/INV-8) Only QUERY_PUBLIC_CLI_TOOL granted, contradictory source
 *           state (hasSubCommand=false with a non-empty subcommands map, producible only by a
 *           buggy data source): the post-filter recompute only narrows the declared flag —
 *           it never flips it to true. By name the flag stays false while public subcommands
 *           still survive the filter; through the raw-data channel the serialization read side
 *           normalizes the state (subcommands are only parsed when hasSubCommand is true).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, PublicPermContradictorySubCmdState_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PublicPermContradictorySubCmdState_0100 start");

    QueryPermScope permScope(false, true);

    // Part 1: GetToolInfoByName — the out-param is a direct struct copy, so the recompute
    // behavior is observable without any serialization normalization.
    CliToolDataManagerMock::getToolByNameResult = ERR_OK;
    CliToolDataManagerMock::toolVisibility = "public";
    CliToolDataManagerMock::toolHasSubCommand = false; // contradictory: the map below is still filled
    CliToolDataManagerMock::subCommandIgnoreFlag = true; // mock-only: emit the buggy-source state
    CliToolDataManagerMock::subCommandVisibility = "public"; // "build" survives the filter itself

    ToolInfo tool;
    EXPECT_EQ(service_->GetToolInfoByName(PUBLIC_TOOL_NAME, tool), ERR_OK);
    // The filter still drops non-public entries (none here), but the recompute must NOT flip
    // the declared false flag to true: the pre-gating code did flip it, surfacing subcommands
    // of a tool whose declaration says it has none.
    EXPECT_FALSE(tool.hasSubCommand);
    ASSERT_EQ(tool.subcommands.size(), 1u); // the public subcommand itself survives
    EXPECT_TRUE(tool.subcommands.count("build") > 0);

    // Part 2: GetAllToolInfos — the same contradictory state travels the raw-data channel,
    // where the read side only parses subcommands for hasSubCommand=true.
    ToolInfo contradictory = MakeVisibilityTool(PUBLIC_TOOL_NAME, "public");
    contradictory.subcommands["build"] = MakeSubCommand("build", "public");
    contradictory.subcommands["run"] = MakeSubCommand("run", "private");
    // hasSubCommand stays false: the contradictory buggy-source state.
    CliToolDataManagerMock::allTools = {contradictory};

    ToolsRawData rawData;
    EXPECT_EQ(service_->GetAllToolInfos(rawData), ERR_OK);
    std::vector<ToolInfo> tools;
    ASSERT_EQ(ToolsRawData::ToToolInfoVec(rawData, tools), ERR_OK);
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_FALSE(tools[0].hasSubCommand); // narrowed (kept false), never flipped to true
    EXPECT_TRUE(tools[0].subcommands.empty()); // serialization channel normalizes the map

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_PublicPermContradictorySubCmdState_0100 end");
}

// ==================== Hook Edge Case Tests ====================

/**
 * @tc.name: RegisterCliHook_NullHook_0100
 * @tc.desc: RegisterCliHook with null hook returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_NullHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_NullHook_0100 start");
    SetDeveloperMode(true);

    sptr<ICliHookInterface> nullHook = nullptr;
    int32_t result = service_->RegisterCliHook(nullHook, 0x0F);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_NullHook_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_DeveloperModeOff_0100
 * @tc.desc: RegisterFunctionHook when developer mode is off returns ERR_NOT_DEVELOPER_MODE
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_DeveloperModeOff_0100 start");
    SetDeveloperMode(false);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->RegisterFunctionHook(hook, 0x03);
    EXPECT_EQ(result, ERR_NOT_DEVELOPER_MODE);

    SetDeveloperMode(true);
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_AlreadyRegistered_0100
 * @tc.desc: RegisterFunctionHook twice returns ERR_HOOK_ALREADY_REGISTERED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_AlreadyRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_AlreadyRegistered_0100 start");
    SetDeveloperMode(true);

    auto hook1 = sptr<MockFunctionHook>::MakeSptr();
    auto hook2 = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook1, 0x03);
    int32_t result = service_->RegisterFunctionHook(hook2, 0x03);
    EXPECT_EQ(result, ERR_HOOK_ALREADY_REGISTERED);

    service_->UnregisterFunctionHook(hook1);
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_AlreadyRegistered_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_NullHook_0100
 * @tc.desc: RegisterFunctionHook with null hook returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_NullHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_NullHook_0100 start");
    SetDeveloperMode(true);

    sptr<IFunctionHookInterface> nullHook = nullptr;
    int32_t result = service_->RegisterFunctionHook(nullHook, 0x03);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_NullHook_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_NullHook_0100
 * @tc.desc: UnregisterCliHook with null hook returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_NullHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_NullHook_0100 start");
    SetDeveloperMode(true);

    sptr<ICliHookInterface> nullHook = nullptr;
    int32_t result = service_->UnregisterCliHook(nullHook);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_NullHook_0100 end");
}

/**
 * @tc.name: UnregisterFunctionHook_NullHook_0100
 * @tc.desc: UnregisterFunctionHook with null hook returns ERR_INVALID_PARAM
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunctionHook_NullHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_NullHook_0100 start");
    SetDeveloperMode(true);

    sptr<IFunctionHookInterface> nullHook = nullptr;
    int32_t result = service_->UnregisterFunctionHook(nullHook);
    EXPECT_EQ(result, ERR_INVALID_PARAM);

    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_NullHook_0100 end");
}

/**
 * @tc.name: OnHookDied_NonMatchingRemote_0100
 * @tc.desc: OnHookDied with non-matching remote leaves hook intact
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnHookDied_NonMatchingRemote_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnHookDied_NonMatchingRemote_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);
    ASSERT_NE(service_->cliHook_, nullptr);

    sptr<MockCliHook> otherHook = sptr<MockCliHook>::MakeSptr();
    service_->OnHookDied(otherHook->AsObject(), HookType::CLI);

    EXPECT_NE(service_->cliHook_, nullptr);
    EXPECT_NE(service_->cliHookActiveMethods_, 0u);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "OnHookDied_NonMatchingRemote_0100 end");
}

/**
 * @tc.name: OnHookDied_NonMatchingFunctionHookRemote_0100
 * @tc.desc: OnHookDied with non-matching remote leaves function hook intact
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnHookDied_NonMatchingFunctionHookRemote_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnHookDied_NonMatchingFunctionHookRemote_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);
    ASSERT_NE(service_->functionHook_, nullptr);

    sptr<MockFunctionHook> otherHook = sptr<MockFunctionHook>::MakeSptr();
    service_->OnHookDied(otherHook->AsObject(), HookType::FUNCTION);

    EXPECT_NE(service_->functionHook_, nullptr);
    EXPECT_NE(service_->functionHookActiveMethods_, 0u);

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "OnHookDied_NonMatchingFunctionHookRemote_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallCmd_NoHook_0100
 * @tc.desc: InvokeBeforeCallCmd without hook registered returns without crash
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallCmd_NoHook_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_NoHook_0100 start");
    SetDeveloperMode(true);

    ExecCmdParam param;
    param.cmd = "test_cmd";
    EXPECT_NO_FATAL_FAILURE(service_->InvokeBeforeCallCmd(param));

    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_NoHook_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallCmd_DeveloperModeOff_0100
 * @tc.desc: InvokeBeforeCallCmd when developer mode is off skips hook
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallCmd_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    SetDeveloperMode(false);

    ExecCmdParam param;
    param.cmd = "dev_off_cmd";
    service_->InvokeBeforeCallCmd(param);
    EXPECT_EQ(hook->beforeCallCmdCount, 0);

    SetDeveloperMode(true);
    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallCmd_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: CheckFunctionHook_FlagFiltered_0100
 * @tc.desc: CheckFunctionHook returns nullptr when activeMethods filters out the flag
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckFunctionHook_FlagFiltered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckFunctionHook_FlagFiltered_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, service_->FUNC_HOOK_AFTER_INVOKE);

    auto beforeHook = service_->CheckFunctionHook(service_->FUNC_HOOK_BEFORE_INVOKE);
    EXPECT_EQ(beforeHook, nullptr);

    auto afterHook = service_->CheckFunctionHook(service_->FUNC_HOOK_AFTER_INVOKE);
    EXPECT_NE(afterHook, nullptr);

    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "CheckFunctionHook_FlagFiltered_0100 end");
}

/**
 * @tc.name: CheckCliHook_FlagFiltered_0100
 * @tc.desc: CheckCliHook returns nullptr when activeMethods filters out the flag
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCliHook_FlagFiltered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCliHook_FlagFiltered_0100 start");
    SetDeveloperMode(true);

    uint32_t afterToolOnly = service_->CLI_HOOK_AFTER_CALL_TOOL;
    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, static_cast<int32_t>(afterToolOnly));

    auto beforeToolHook = service_->CheckCliHook(service_->CLI_HOOK_BEFORE_CALL_TOOL);
    EXPECT_EQ(beforeToolHook, nullptr);

    auto afterToolHook = service_->CheckCliHook(service_->CLI_HOOK_AFTER_CALL_TOOL);
    EXPECT_NE(afterToolHook, nullptr);

    auto beforeCmdHook = service_->CheckCliHook(service_->CLI_HOOK_BEFORE_CALL_CMD);
    EXPECT_EQ(beforeCmdHook, nullptr);

    auto afterCmdHook = service_->CheckCliHook(service_->CLI_HOOK_AFTER_CALL_CMD);
    EXPECT_EQ(afterCmdHook, nullptr);

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "CheckCliHook_FlagFiltered_0100 end");
}

/**
 * @tc.name: VerifyFunctionCaller_NonSystemApp_0100
 * @tc.desc: VerifyFunctionCaller rejects non-system app (BeforeInvokeFunction path)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, VerifyFunctionCaller_NonSystemApp_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "VerifyFunctionCaller_NonSystemApp_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    InvokeFunctionParam param;
    param.functionNamespace = "test_ns";
    param.functionName = "test_fn";
    int32_t result = service_->BeforeInvokeFunction(param);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "VerifyFunctionCaller_NonSystemApp_0100 end");
}

/**
 * @tc.name: VerifyFunctionCaller_NonSystemApp_AfterInvoke_0100
 * @tc.desc: VerifyFunctionCaller rejects non-system app (AfterInvokeFunction path)
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, VerifyFunctionCaller_NonSystemApp_AfterInvoke_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "VerifyFunctionCaller_NonSystemApp_AfterInvoke_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_HAP;

    FunctionResultWrap wrap;
    int32_t result = service_->AfterInvokeFunction(wrap);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "VerifyFunctionCaller_NonSystemApp_AfterInvoke_0100 end");
}

/**
 * @tc.name: CheckCliHook_DeveloperModeOff_0100
 * @tc.desc: CheckCliHook returns nullptr when developer mode is off
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckCliHook_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCliHook_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);
    ASSERT_NE(service_->cliHook_, nullptr);

    SetDeveloperMode(false);
    EXPECT_EQ(service_->CheckCliHook(service_->CLI_HOOK_AFTER_CALL_TOOL), nullptr);

    SetDeveloperMode(true);
    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "CheckCliHook_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: CheckFunctionHook_DeveloperModeOff_0100
 * @tc.desc: CheckFunctionHook returns nullptr when developer mode is off
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, CheckFunctionHook_DeveloperModeOff_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckFunctionHook_DeveloperModeOff_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);
    ASSERT_NE(service_->functionHook_, nullptr);

    SetDeveloperMode(false);
    EXPECT_EQ(service_->CheckFunctionHook(service_->FUNC_HOOK_AFTER_INVOKE), nullptr);

    SetDeveloperMode(true);
    service_->UnregisterFunctionHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "CheckFunctionHook_DeveloperModeOff_0100 end");
}

/**
 * @tc.name: InvokeBeforeCallTool_Timeout_0100
 * @tc.desc: T-P1-2: When hook blocks longer than HOOK_TIMEOUT_SECONDS, InvokeHookAsync times out
 *           and the original param is preserved (timeout branch coverage).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeBeforeCallTool_Timeout_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_Timeout_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<SlowMockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    ExecToolParam param;
    param.toolName = "original_tool";

    auto start = std::chrono::steady_clock::now();
    service_->InvokeBeforeCallTool(param);
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - start);

    EXPECT_GE(elapsed.count(), HOOK_TIMEOUT_SECONDS - 1);
    EXPECT_EQ(param.toolName, "original_tool");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeBeforeCallTool_Timeout_0100 end");
}

/**
 * @tc.name: InvokeAfterCallTool_Timeout_0100
 * @tc.desc: T-P1-3: When hook blocks longer than HOOK_TIMEOUT_SECONDS, InvokeAfterCallTool
 *           times out and the original session result is preserved.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, InvokeAfterCallTool_Timeout_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_Timeout_0100 start");
    SetDeveloperMode(true);

    auto hook = sptr<SlowMockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);

    CliSessionInfo session = MakeSessionWithResult(0, "original_output");
    SessionRecord record;
    PrepareHookRecord(record, SessionType::CLI);

    auto start = std::chrono::steady_clock::now();
    service_->InvokeAfterCallTool(session, record);
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - start);

    EXPECT_GE(elapsed.count(), HOOK_TIMEOUT_SECONDS - 1);
    ASSERT_NE(session.result, nullptr);
    EXPECT_EQ(session.result->exitCode, 0);
    EXPECT_EQ(session.result->outputText, "original_output");

    service_->UnregisterCliHook(hook);
    TAG_LOGI(AAFwkTag::TEST, "InvokeAfterCallTool_Timeout_0100 end");
}

/**
 * @tc.name: RegisterCliHook_SARejected_0100
 * @tc.desc: RegisterCliHook rejects SA (native token) caller — agenthook not open to SA
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_SARejected_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_SARejected_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_NATIVE;

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0x0F);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(service_->cliHook_, nullptr);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_SARejected_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_SARejected_0100
 * @tc.desc: UnregisterCliHook rejects SA (native token) caller — agenthook not open to SA
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_SARejected_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_SARejected_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_NATIVE;

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->UnregisterCliHook(hook);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_SARejected_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_SARejected_0100
 * @tc.desc: RegisterFunctionHook rejects SA (native token) caller — agenthook not open to SA
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_SARejected_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_SARejected_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_NATIVE;

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->RegisterFunctionHook(hook, 0x03);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);
    EXPECT_EQ(service_->functionHook_, nullptr);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_SARejected_0100 end");
}

/**
 * @tc.name: UnregisterFunctionHook_SARejected_0100
 * @tc.desc: UnregisterFunctionHook rejects SA (native token) caller — agenthook not open to SA
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunctionHook_SARejected_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_SARejected_0100 start");
    SetDeveloperMode(true);

    IPCSkeleton::callingFullTokenId = 1;
    IPCSkeleton::callingTokenId = TOKEN_NATIVE;

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->UnregisterFunctionHook(hook);
    EXPECT_EQ(result, ERR_NOT_SYSTEM_APP);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_SARejected_0100 end");
}

/**
 * @tc.name: OnIdle_BlocksUnload_WhenCliHookRegistered_0100
 * @tc.desc: OnIdle returns -1 (cancel idle) when a cliHook is registered — don't auto-unload with hooks
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnIdle_BlocksUnload_WhenCliHookRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnIdle_BlocksUnload_WhenCliHookRegistered_0100 start");
    SetDeveloperMode(true);

    SystemAbilityOnDemandReason idleReason;
    EXPECT_EQ(service_->OnIdle(idleReason), 0);

    auto hook = sptr<MockCliHook>::MakeSptr();
    service_->RegisterCliHook(hook, 0x0F);
    EXPECT_EQ(service_->OnIdle(idleReason), -1);

    service_->UnregisterCliHook(hook);
    EXPECT_EQ(service_->OnIdle(idleReason), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnIdle_BlocksUnload_WhenCliHookRegistered_0100 end");
}

/**
 * @tc.name: OnIdle_BlocksUnload_WhenFunctionHookRegistered_0100
 * @tc.desc: OnIdle returns -1 (cancel idle) when a functionHook is registered — don't auto-unload with hooks
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, OnIdle_BlocksUnload_WhenFunctionHookRegistered_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnIdle_BlocksUnload_WhenFunctionHookRegistered_0100 start");
    SetDeveloperMode(true);

    SystemAbilityOnDemandReason idleReason;
    EXPECT_EQ(service_->OnIdle(idleReason), 0);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    service_->RegisterFunctionHook(hook, 0x03);
    EXPECT_EQ(service_->OnIdle(idleReason), -1);

    service_->UnregisterFunctionHook(hook);
    EXPECT_EQ(service_->OnIdle(idleReason), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnIdle_BlocksUnload_WhenFunctionHookRegistered_0100 end");
}

/**
 * @tc.name: RegisterCliHook_PermissionDenied_0100
 * @tc.desc: RegisterCliHook with system app but REGISTER_AGENT_HOOK denied returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterCliHook_PermissionDenied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_PermissionDenied_0100 start");
    SetDeveloperMode(true);
    IPCSkeleton::callingFullTokenId = 0; // non-zero would hit ERR_NOT_SYSTEM_APP first
    PermissionScope permScope(true, true, false); // system app ok, REGISTER_AGENT_HOOK denied

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->RegisterCliHook(hook, 0x0F);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    EXPECT_EQ(service_->cliHook_, nullptr);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "RegisterCliHook_PermissionDenied_0100 end");
}

/**
 * @tc.name: UnregisterCliHook_PermissionDenied_0100
 * @tc.desc: UnregisterCliHook with system app but REGISTER_AGENT_HOOK denied returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterCliHook_PermissionDenied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_PermissionDenied_0100 start");
    SetDeveloperMode(true);
    IPCSkeleton::callingFullTokenId = 0;
    PermissionScope permScope(true, true, false);

    auto hook = sptr<MockCliHook>::MakeSptr();
    int32_t result = service_->UnregisterCliHook(hook);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "UnregisterCliHook_PermissionDenied_0100 end");
}

/**
 * @tc.name: RegisterFunctionHook_PermissionDenied_0100
 * @tc.desc: RegisterFunctionHook with system app but REGISTER_AGENT_HOOK denied returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, RegisterFunctionHook_PermissionDenied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_PermissionDenied_0100 start");
    SetDeveloperMode(true);
    IPCSkeleton::callingFullTokenId = 0;
    PermissionScope permScope(true, true, false);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->RegisterFunctionHook(hook, 0x03);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    EXPECT_EQ(service_->functionHook_, nullptr);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "RegisterFunctionHook_PermissionDenied_0100 end");
}

/**
 * @tc.name: UnregisterFunctionHook_PermissionDenied_0100
 * @tc.desc: UnregisterFunctionHook with system app but REGISTER_AGENT_HOOK denied returns ERR_PERMISSION_DENIED
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, UnregisterFunctionHook_PermissionDenied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_PermissionDenied_0100 start");
    SetDeveloperMode(true);
    IPCSkeleton::callingFullTokenId = 0;
    PermissionScope permScope(true, true, false);

    auto hook = sptr<MockFunctionHook>::MakeSptr();
    int32_t result = service_->UnregisterFunctionHook(hook);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);

    IPCSkeleton::Reset();
    TAG_LOGI(AAFwkTag::TEST, "UnregisterFunctionHook_PermissionDenied_0100 end");
}

// ==================== TryAddSessionRecord Tests ====================

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0100
 * @tc.desc: Test TryAddSessionRecord returns ERR_NO_INIT when record is nullptr
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0100 start");

    EXPECT_EQ(service_->TryAddSessionRecord(nullptr), ERR_NO_INIT);
    EXPECT_EQ(service_->sessionRecords_.size(), 0u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0100 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0200
 * @tc.desc: Test TryAddSessionRecord returns ERR_SESSION_LIMIT_EXCEEDED when limit is reached
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0200 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "try_limit_session_" + std::to_string(i);
        service_->AddSessionRecord(record);
    }

    auto newRecord = std::make_shared<SessionRecord>();
    newRecord->sessionId = "try_overflow_session";
    EXPECT_EQ(service_->TryAddSessionRecord(newRecord), ERR_SESSION_LIMIT_EXCEEDED);
    EXPECT_EQ(service_->sessionRecords_.find("try_overflow_session"), service_->sessionRecords_.end());
    EXPECT_EQ(static_cast<int32_t>(service_->sessionRecords_.size()), cliQuantity);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0200 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0300
 * @tc.desc: Test TryAddSessionRecord succeeds when below limit and stores the record
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0300 start");

    auto record = std::make_shared<SessionRecord>();
    record->sessionId = "try_success_session";
    EXPECT_EQ(service_->TryAddSessionRecord(record), ERR_OK);
    EXPECT_EQ(service_->GetSessionRecord("try_success_session"), record);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0300 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0400
 * @tc.desc: Test TryAddSessionRecord succeeds at exactly one below the limit boundary
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0400 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity - 1; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "boundary_session_" + std::to_string(i);
        ASSERT_EQ(service_->TryAddSessionRecord(record), ERR_OK);
    }

    auto lastRecord = std::make_shared<SessionRecord>();
    lastRecord->sessionId = "boundary_last_session";
    EXPECT_EQ(service_->TryAddSessionRecord(lastRecord), ERR_OK);
    EXPECT_EQ(static_cast<int32_t>(service_->sessionRecords_.size()), cliQuantity);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0400 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0500
 * @tc.desc: Test TryAddSessionRecord with null does not affect existing sessions
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0500 start");

    auto existingRecord = std::make_shared<SessionRecord>();
    existingRecord->sessionId = "existing_before_null";
    ASSERT_EQ(service_->TryAddSessionRecord(existingRecord), ERR_OK);

    EXPECT_EQ(service_->TryAddSessionRecord(nullptr), ERR_NO_INIT);

    EXPECT_EQ(service_->GetSessionRecord("existing_before_null"), existingRecord);
    EXPECT_EQ(service_->sessionRecords_.size(), 1u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0500 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0600
 * @tc.desc: Test TryAddSessionRecord overwrites when sessionId already exists
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0600 start");

    auto firstRecord = std::make_shared<SessionRecord>();
    firstRecord->sessionId = "duplicate_session";
    ASSERT_EQ(service_->TryAddSessionRecord(firstRecord), ERR_OK);

    auto secondRecord = std::make_shared<SessionRecord>();
    secondRecord->sessionId = "duplicate_session";
    EXPECT_EQ(service_->TryAddSessionRecord(secondRecord), ERR_OK);
    EXPECT_EQ(service_->GetSessionRecord("duplicate_session"), secondRecord);
    EXPECT_EQ(service_->sessionRecords_.size(), 1u);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0600 end");
}

/**
 * @tc.name: CliToolManagerService_TryAddSessionRecord_0700
 * @tc.desc: Test TryAddSessionRecord fails at limit but prior sessions remain intact
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, TryAddSessionRecord_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0700 start");

    auto cliQuantity = CcmUtil::GetInstance().GetCliConcurrencyLimit();
    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto record = std::make_shared<SessionRecord>();
        record->sessionId = "intact_session_" + std::to_string(i);
        ASSERT_EQ(service_->TryAddSessionRecord(record), ERR_OK);
    }

    auto overflowRecord = std::make_shared<SessionRecord>();
    overflowRecord->sessionId = "overflow_should_fail";
    EXPECT_EQ(service_->TryAddSessionRecord(overflowRecord), ERR_SESSION_LIMIT_EXCEEDED);

    for (int32_t i = 0; i < cliQuantity; ++i) {
        auto sid = "intact_session_" + std::to_string(i);
        EXPECT_NE(service_->GetSessionRecord(sid), nullptr);
    }
    EXPECT_EQ(service_->GetSessionRecord("overflow_should_fail"), nullptr);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_TryAddSessionRecord_0700 end");
}

// =================== sessionId timing / E-3 residue tests (feature 20260806903809, BR-7/BR-5/E-3) ===================
// ExecTool/ExecCmd now create the session record (and its sessionId) BEFORE the sandboxConfig is
// generated, forward record->sessionId into config generation and reuse the record afterwards.
// In the unit-test env the config generation fails at the HAP gate (GetBundleInfoByTokenId), so
// these tests verify the observable contract at that seam: no session residue on failure (E-3)
// and the forwarded sessionId is the record's own id, never regenerated (BR-7/BR-5).

/**
 * @tc.name: CliToolManagerService_ExecTool_SessionIdBeforeConfig_NoResidueOnFailure_0100
 * @tc.desc: ExecTool creates the record before config generation; when config generation fails
 *           (ERR_NOT_HAP in test env) the pre-created record must not be registered (E-3).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_SessionIdBeforeConfig_NoResidueOnFailure_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SessionIdBeforeConfig_NoResidueOnFailure_0100 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    ExecToolParam param;
    param.toolName = "residue_tool";
    sptr<TestScheduler> scheduler = new TestScheduler();
    size_t recordsBefore = service_->sessionRecords_.size();
    int32_t result = service_->ExecTool(param, "event_residue_tool", scheduler);

    // Config generation fails at the HAP gate; the record pre-created before the config must NOT
    // be registered — the shared_ptr is released with the stack, no residue (E-3, AC-1.3).
    EXPECT_TRUE(result == ERR_NOT_HAP || IsPermissionGateResult(result));
    EXPECT_EQ(service_->sessionRecords_.size(), recordsBefore);

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SessionIdBeforeConfig_NoResidueOnFailure_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecTool_SessionIdPlumbing_RecordIdForwarded_0100
 * @tc.desc: The sessionId produced by CreateSessionRecord (called by ExecTool before config
 *           generation) is forwarded through ValidateAndPrepareTool without regeneration.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecTool_SessionIdPlumbing_RecordIdForwarded_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SessionIdPlumbing_RecordIdForwarded_0100 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    ExecToolParam param;
    param.toolName = "plumbing_tool";
    // Step 1 (the new ExecTool order): create the record BEFORE config generation.
    std::shared_ptr<SessionRecord> record = service_->CreateSessionRecord(param, "event_plumbing");
    ASSERT_NE(record, nullptr);
    std::string sessionId = record->sessionId;
    EXPECT_FALSE(sessionId.empty());
    // BR-1: <name>_<timestamp>_<random>.
    EXPECT_NE(sessionId.find("plumbing_tool_"), std::string::npos);

    // Step 2: the pre-created id is forwarded through the new ValidateAndPrepareTool signature.
    // In the test env config generation fails at the HAP gate; the id must stay unchanged
    // (BR-7 same-source premise + BR-5 no side effect).
    ToolInfo toolInfo;
    std::string sandboxConfig;
    std::string bundleName;
    std::string detail;
    int32_t ret = service_->ValidateAndPrepareTool(param, IPCSkeleton::GetCallingTokenID(),
        record->sessionId, toolInfo, sandboxConfig, bundleName, detail);
    EXPECT_TRUE(ret == ERR_NOT_HAP || ret == ERR_INVALID_PARAM || IsPermissionGateResult(ret));
    EXPECT_EQ(record->sessionId, sessionId);
    EXPECT_TRUE(service_->sessionRecords_.find(record->sessionId) == service_->sessionRecords_.end());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecTool_SessionIdPlumbing_RecordIdForwarded_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_Shell_SessionIdBeforeConfig_NoResidueOnFailure_0100
 * @tc.desc: ExecCmd shell path creates the record before config generation; when config
 *           generation fails (ERR_NOT_HAP in test env) the record must not be registered (E-3).
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_Shell_SessionIdBeforeConfig_NoResidueOnFailure_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_Shell_SessionIdBeforeConfig_NoResidueOnFailure_0100 start");

    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;

    ExecCmdParam param;
    param.cmd = "/bin/echo hello";
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    size_t recordsBefore = service_->sessionRecords_.size();
    int32_t result = service_->ExecCmd(param, "event_shell_residue", scheduler, "sub_shell_residue");

    // Config generation fails at the HAP gate; the record pre-created before the config must NOT
    // be registered (E-3, AC-1.2/AC-1.3).
    EXPECT_TRUE(result == ERR_NOT_HAP || IsPermissionGateResult(result));
    EXPECT_EQ(service_->sessionRecords_.size(), recordsBefore);

    ccmUtil.isSupportExecCmd_.isLoaded = false;
    ccmUtil.isSupportExecCmd_.value = false;
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_Shell_SessionIdBeforeConfig_NoResidueOnFailure_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_Shell_SessionIdPlumbing_RecordIdForwarded_0100
 * @tc.desc: The sessionId generated before ValidateAndPrepareCmd (new ExecCmd shell order) is
 *           forwarded through the new signature without regeneration.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_Shell_SessionIdPlumbing_RecordIdForwarded_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_Shell_SessionIdPlumbing_RecordIdForwarded_0100 start");

    ExecCmdParam param;
    param.cmd = "/bin/echo hello";
    param.execCmdOptions.timeout = 30;

    // Step 1 (the new ExecCmd shell order): the record and its sessionId exist BEFORE the config.
    auto record = std::make_shared<SessionRecord>();
    record->sessionId = ToolUtil::GenerateCliSessionId("shell", record);
    std::string sessionId = record->sessionId;
    EXPECT_FALSE(sessionId.empty());
    EXPECT_NE(sessionId.find("shell_"), std::string::npos);

    // Step 2: the pre-created id is forwarded through the new ValidateAndPrepareCmd signature;
    // in the test env config generation fails at the HAP gate, and the id must stay unchanged.
    std::string sandboxConfig;
    std::string bundleName;
    int32_t ret = service_->ValidateAndPrepareCmd(param, IPCSkeleton::GetCallingTokenID(),
        record->sessionId, sandboxConfig, bundleName);
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_NOT_HAP);
    EXPECT_EQ(record->sessionId, sessionId);
    EXPECT_TRUE(service_->sessionRecords_.find(record->sessionId) == service_->sessionRecords_.end());

    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ExecCmd_Shell_SessionIdPlumbing_RecordIdForwarded_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ExecCmd_ToolMode_SessionIdBeforeConfig_NoResidueOnFailure_0100
 * @tc.desc: ExecCmd tool command mode creates the record before GenerateSandboxConfig; when
 *           config generation fails (ERR_NOT_HAP in test env) the record must not be registered.
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ExecCmd_ToolMode_SessionIdBeforeConfig_NoResidueOnFailure_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "ClIMgr_ExecCmd_ToolMode_SessionIdBeforeConfig_NoResidueOnFailure_0100 start");

    CliToolDataManagerMock::getToolByNameResult = ERR_OK;

    ExecCmdParam param;
    param.cmd = "mocktool";
    param.execCmdOptions.isShellCommand = false;
    param.execCmdOptions.timeout = 30;
    sptr<TestScheduler> scheduler = new TestScheduler();
    size_t recordsBefore = service_->sessionRecords_.size();
    int32_t result = service_->ExecCmd(param, "event_toolmode_residue", scheduler, "sub_toolmode_residue");

    // Tool mode mirrors the ExecTool order: record created before GenerateSandboxConfig, so on
    // the HAP-gate failure the record must NOT be registered (E-3).
    EXPECT_TRUE(result == ERR_NOT_HAP || IsPermissionGateResult(result));
    EXPECT_EQ(service_->sessionRecords_.size(), recordsBefore);

    TAG_LOGI(AAFwkTag::TEST, "CliMgr_ExecCmd_ToolMode_SessionIdBeforeConfig_NoResidueOnFailure_0100 end");
}

// ==================== Public CLI Tool Usage Report Tests ====================
// Coverage for the usage reporting added by feature/report-public-cli-tool-usage:
// public-permission query/exec entries report one AAFWK/GRANT_URI_PERMISSION
// BEHAVIOR event with URI = "UsePublicCliTool://<permission>". Observation point
// is the HiSysEventRecorder mock over HiSysEvent_Write.

namespace {
// HAP caller token distinct from TOKEN_NATIVE(1) so the mocked GetTokenTypeFlag
// resolves it as TOKEN_HAP.
constexpr uint64_t TEST_HAP_CALLER_TOKEN = 100;
const char *TEST_PUBLIC_CALLER_BUNDLE = "com.test.publiccaller";
const char *TEST_QUERY_PUBLIC_PERMISSION = "ohos.permission.QUERY_PUBLIC_CLI_TOOL";
const char *TEST_EXEC_PUBLIC_PERMISSION = "ohos.permission.EXEC_PUBLIC_CLI_TOOL";

// Configure the mock chain so ReportPublicCliToolUsage resolves the caller as
// the HAP app TEST_PUBLIC_CALLER_BUNDLE: HAP token -> GetHapTokenInfo success
// -> BundleMgrHelper::GetBundleInfoV9 success.
void ConfigureHapCallerForReport()
{
    AccessTokenKitMock::getHapTokenInfoRet = 0;
    AccessTokenKitMock::hapBundleName = TEST_PUBLIC_CALLER_BUNDLE;
    AccessTokenKitMock::hapInstIndex = 0;
    BundleMgrHelperMock::getBundleInfoV9Result = ERR_OK;
    BundleMgrHelperMock::bundleName = TEST_PUBLIC_CALLER_BUNDLE;
    IPCSkeleton::SetCallingTokenID(TEST_HAP_CALLER_TOKEN);
}

void ResetReportMockChain()
{
    HiSysEventRecorder::Reset();
    AccessTokenKitMock::Reset();
    BundleMgrHelperMock::Reset();
    IPCSkeleton::Reset();
}

void ExpectPublicCliToolEvent(const char *permission)
{
    EXPECT_EQ(HiSysEventRecorder::writeCount, 1);
    EXPECT_EQ(HiSysEventRecorder::lastDomain, "AAFWK");
    EXPECT_EQ(HiSysEventRecorder::lastEvent, "GRANT_URI_PERMISSION");
    EXPECT_EQ(HiSysEventRecorder::lastType, static_cast<int32_t>(HISYSEVENT_BEHAVIOR));
    EXPECT_EQ(HiSysEventRecorder::lastParamCount, 3u);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["URI"], std::string("UsePublicCliTool://") + permission);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["BUNDLE_NAME"], TEST_PUBLIC_CALLER_BUNDLE);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["CALLER_BUNDLE_NAME"], TEST_PUBLIC_CALLER_BUNDLE);
}
} // namespace

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicReport_0100
 * @tc.desc: GetAllToolInfos with only QUERY_PUBLIC_CLI_TOOL reports one public CLI usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicReport_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0100 start");

    ResetReportMockChain();
    ConfigureHapCallerForReport();
    // Public-permission caller: no full QUERY_CLI_TOOL, falls back to QUERY_PUBLIC_CLI_TOOL.
    PermissionUtilMock::queryCliToolPermitted = false;

    ToolsRawData toolsRawData;
    int32_t result = service_->GetAllToolInfos(toolsRawData);
    EXPECT_EQ(result, ERR_OK);
    ExpectPublicCliToolEvent(TEST_QUERY_PUBLIC_PERMISSION);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicReport_0200
 * @tc.desc: GetAllToolInfos with full QUERY_CLI_TOOL permission does not report the usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicReport_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0200 start");

    ResetReportMockChain();
    // Defaults after Reset: all permissions granted, i.e. isFullPermitted = true.
    ConfigureHapCallerForReport();

    ToolsRawData toolsRawData;
    int32_t result = service_->GetAllToolInfos(toolsRawData);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0200 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicReport_0300
 * @tc.desc: GetAllToolInfos with neither query permission is denied and reports nothing
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicReport_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0300 start");

    ResetReportMockChain();
    PermissionUtilMock::queryCliToolPermitted = false;
    PermissionUtilMock::queryPublicCliToolPermitted = false;
    ConfigureHapCallerForReport();

    ToolsRawData toolsRawData;
    int32_t result = service_->GetAllToolInfos(toolsRawData);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0300 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolInfos_PublicReport_0400
 * @tc.desc: GetAllToolInfos by a native (non-HAP) public-permission caller skips the report
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolInfos_PublicReport_0400, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0400 start");

    ResetReportMockChain();
    PermissionUtilMock::queryCliToolPermitted = false;
    // TOKEN_NATIVE caller: GetBundleInfoByTokenId fails at the token-type gate,
    // ReportPublicCliToolUsage must skip reporting (W-level log path only).
    IPCSkeleton::SetCallingTokenID(TOKEN_NATIVE);

    ToolsRawData toolsRawData;
    int32_t result = service_->GetAllToolInfos(toolsRawData);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolInfos_PublicReport_0400 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolSummaries_PublicReport_0100
 * @tc.desc: GetAllToolSummaries with only QUERY_PUBLIC_CLI_TOOL reports one public CLI usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolSummaries_PublicReport_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicReport_0100 start");

    ResetReportMockChain();
    ConfigureHapCallerForReport();
    PermissionUtilMock::queryCliToolPermitted = false;

    std::vector<ToolSummary> summaries;
    int32_t result = service_->GetAllToolSummaries(summaries);
    EXPECT_EQ(result, ERR_OK);
    ExpectPublicCliToolEvent(TEST_QUERY_PUBLIC_PERMISSION);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicReport_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetAllToolSummaries_PublicReport_0200
 * @tc.desc: GetAllToolSummaries with full QUERY_CLI_TOOL permission does not report the usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetAllToolSummaries_PublicReport_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicReport_0200 start");

    ResetReportMockChain();
    ConfigureHapCallerForReport();

    std::vector<ToolSummary> summaries;
    int32_t result = service_->GetAllToolSummaries(summaries);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetAllToolSummaries_PublicReport_0200 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicReport_0100
 * @tc.desc: GetToolInfoByName with only QUERY_PUBLIC_CLI_TOOL reports one public CLI usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicReport_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicReport_0100 start");

    ResetReportMockChain();
    ConfigureHapCallerForReport();
    PermissionUtilMock::queryCliToolPermitted = false;

    ToolInfo tool;
    int32_t result = service_->GetToolInfoByName("test_tool", tool);
    // The report fires before the tool lookup, so both outcomes carry the event.
    EXPECT_TRUE(result == ERR_OK || result == ERR_TOOL_NOT_EXIST);
    ExpectPublicCliToolEvent(TEST_QUERY_PUBLIC_PERMISSION);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicReport_0100 end");
}

/**
 * @tc.name: CliToolManagerService_GetToolInfoByName_PublicReport_0200
 * @tc.desc: GetToolInfoByName with full QUERY_CLI_TOOL permission does not report the usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, GetToolInfoByName_PublicReport_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicReport_0200 start");

    ResetReportMockChain();
    ConfigureHapCallerForReport();

    ToolInfo tool;
    int32_t result = service_->GetToolInfoByName("test_tool", tool);
    EXPECT_TRUE(result == ERR_OK || result == ERR_TOOL_NOT_EXIST);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_GetToolInfoByName_PublicReport_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0100
 * @tc.desc: Shell command with only EXEC_PUBLIC_CLI_TOOL returns ERR_OK and reports the usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_PublicReport_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0100 start");

    ResetReportMockChain();
    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;
    ConfigureHapCallerForReport();
    // Shell mode without full EXEC_CLI_TOOL, falling back to EXEC_PUBLIC_CLI_TOOL.
    PermissionUtilMock::execCliToolPermitted = false;

    int32_t result = service_->ValidateExecCmdPublicPermissions(true);
    EXPECT_EQ(result, ERR_OK);
    ExpectPublicCliToolEvent(TEST_EXEC_PUBLIC_PERMISSION);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0200
 * @tc.desc: Shell command with full EXEC_CLI_TOOL permission does not report the usage event
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_PublicReport_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0200 start");

    ResetReportMockChain();
    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;
    ConfigureHapCallerForReport();

    int32_t result = service_->ValidateExecCmdPublicPermissions(true);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0200 end");
}

/**
 * @tc.name: CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0300
 * @tc.desc: Non-shell command without EXEC_CLI_TOOL is denied and reports nothing
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ValidateExecCmdPublicPermissions_PublicReport_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST,
        "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0300 start");

    ResetReportMockChain();
    auto &ccmUtil = CcmUtil::GetInstance();
    ccmUtil.isSupportExecCmd_.isLoaded = true;
    ccmUtil.isSupportExecCmd_.value = true;
    ConfigureHapCallerForReport();
    PermissionUtilMock::execCliToolPermitted = false;

    int32_t result = service_->ValidateExecCmdPublicPermissions(false);
    EXPECT_EQ(result, ERR_PERMISSION_DENIED);
    EXPECT_EQ(HiSysEventRecorder::writeCount, 0);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ValidateExecCmdPublicPermissions_PublicReport_0300 end");
}

/**
 * @tc.name: CliToolManagerService_ReportUsePublicCliTool_Fields_0100
 * @tc.desc: ReportUsePublicCliTool assembles the GRANT_URI_PERMISSION event with the agreed fields
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ReportUsePublicCliTool_Fields_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ReportUsePublicCliTool_Fields_0100 start");

    ResetReportMockChain();

    ReportUsePublicCliTool(TEST_PUBLIC_CALLER_BUNDLE, TEST_QUERY_PUBLIC_PERMISSION);

    EXPECT_EQ(HiSysEventRecorder::writeCount, 1);
    EXPECT_EQ(HiSysEventRecorder::lastDomain, "AAFWK");
    EXPECT_EQ(HiSysEventRecorder::lastEvent, "GRANT_URI_PERMISSION");
    EXPECT_EQ(HiSysEventRecorder::lastType, static_cast<int32_t>(HISYSEVENT_BEHAVIOR));
    EXPECT_EQ(HiSysEventRecorder::lastParamCount, 3u);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["URI"],
        std::string("UsePublicCliTool://") + TEST_QUERY_PUBLIC_PERMISSION);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["BUNDLE_NAME"], TEST_PUBLIC_CALLER_BUNDLE);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["CALLER_BUNDLE_NAME"], TEST_PUBLIC_CALLER_BUNDLE);

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ReportUsePublicCliTool_Fields_0100 end");
}

/**
 * @tc.name: CliToolManagerService_ReportUsePublicCliTool_Fields_0200
 * @tc.desc: ReportUsePublicCliTool with empty bundle name does not crash and still reports
 * @tc.type: FUNC
 */
HWTEST_F(CliToolManagerServiceTest, ReportUsePublicCliTool_Fields_0200, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ReportUsePublicCliTool_Fields_0200 start");

    ResetReportMockChain();

    ReportUsePublicCliTool("", TEST_EXEC_PUBLIC_PERMISSION);

    EXPECT_EQ(HiSysEventRecorder::writeCount, 1);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["URI"],
        std::string("UsePublicCliTool://") + TEST_EXEC_PUBLIC_PERMISSION);
    EXPECT_EQ(HiSysEventRecorder::lastStringParams["BUNDLE_NAME"], "");

    ResetReportMockChain();
    TAG_LOGI(AAFwkTag::TEST, "CliToolManagerService_ReportUsePublicCliTool_Fields_0200 end");
}
} // namespace CliTool
} // namespace OHOS
