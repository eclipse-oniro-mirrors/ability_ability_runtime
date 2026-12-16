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

#include "ability_manager_errors.h"
#include "extract_insight_intent_profile.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent_cancel_listener_interface.h"
#include "insight_intent_execute_callback_stub.h"
#include "insight_intent_execute_manager.h"
#include "insight_intent_execute_param.h"
#include "iremote_stub.h"
#include "mock_ability_token.h"
#include "want.h"

using namespace testing;
using namespace testing::ext;

namespace {
// A cancellable intent is recognised by its non-empty signalId. The value is
// only used as a map key, so any unique string works.
constexpr const char *SIGNAL_ID = "test-signal-id";
constexpr uint64_t TEST_KEY = 1001;
constexpr uint64_t NON_EXIST_ID = 987654321;

// Records any cancel notification delivered to the target app.
class InsightIntentCancelListenerStubMock : public OHOS::IRemoteStub<OHOS::AAFwk::IInsightIntentCancelListener> {
public:
    void OnCanceled(int32_t reason) override
    {
        callbackCount++;
        lastReason = reason;
    }

    int32_t OnRemoteRequest(uint32_t code, OHOS::MessageParcel &data, OHOS::MessageParcel &reply,
        OHOS::MessageOption &option) override
    {
        if (code != OHOS::AAFwk::IInsightIntentCancelListener::ON_CANCELED) {
            return -1;
        }
        data.ReadInterfaceToken();
        OnCanceled(data.ReadInt32());
        return OHOS::ERR_OK;
    }

    int32_t callbackCount = 0;
    int32_t lastReason = -1;
};

// Records any execute-done notification delivered to the caller.
class InsightIntentExecuteCallbackStubMock : public OHOS::AAFwk::InsightIntentExecuteCallbackStub {
public:
    void OnExecuteDone(uint64_t key, int32_t resultCode,
        const OHOS::AppExecFwk::InsightIntentExecuteResult &executeResult) override
    {
        callbackCount++;
        lastKey = key;
        lastResultCode = resultCode;
        lastInnerErr = executeResult.innerErr;
    }

    int32_t callbackCount = 0;
    uint64_t lastKey = 0;
    int32_t lastResultCode = 0;
    int32_t lastInnerErr = 0;
};
} // namespace

namespace OHOS {
namespace AAFwk {
class InsightIntentExecuteManagerCancelTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    // Creates a fresh EXECUTING record addressed by `signalId` through the public
    // AcquireExecuteRecord entry and returns the allocated intentId.
    uint64_t AddExecutingRecord(const std::string &signalId, const sptr<IRemoteObject> &callerToken,
        bool isDistributed = false);
};

void InsightIntentExecuteManagerCancelTest::SetUpTestCase(void)
{}

void InsightIntentExecuteManagerCancelTest::TearDownTestCase(void)
{}

void InsightIntentExecuteManagerCancelTest::SetUp()
{
    // The manager is a process-wide singleton; reset all of its mutable state so
    // every test starts from a clean slate (no signalId/intentId bleed-over).
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);
    manager->records_.clear();
    manager->signalIdToIntentId_.clear();
    manager->stickyCanceledSignalIds_.clear();
    manager->intentIdCount_ = 0;
}

void InsightIntentExecuteManagerCancelTest::TearDown()
{}

uint64_t InsightIntentExecuteManagerCancelTest::AddExecutingRecord(
    const std::string &signalId, const sptr<IRemoteObject> &callerToken, bool isDistributed)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    EXPECT_TRUE(manager != nullptr);

    ExecuteParam execParam;
    execParam.callerBundleName = "caller.bundle";
    execParam.isDistributed = isDistributed;

    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundle";
    param.moduleName_ = "test.module";
    param.abilityName_ = "test.ability";
    param.insightIntentName_ = "TestIntent";
    param.insightIntentId_ = 0;
    param.taskId_ = "task-1";
    param.signalId_ = signalId;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);

    EXPECT_EQ(manager->AcquireExecuteRecord(TEST_KEY, callerToken, paramPtr, execParam), ERR_OK);
    return paramPtr->insightIntentId_;
}

/**
 * @tc.name: CancelIntent_0100
 * @tc.desc: Cancelling with an empty signalId is an idempotent no-op.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);
    EXPECT_EQ(manager->CancelIntent(""), ERR_OK);
    EXPECT_EQ(manager->CancelIntent(std::string()), ERR_OK);
}

/**
 * @tc.name: CancelIntent_0200
 * @tc.desc: A cancel arriving before the execute IPC records a sticky mark, which
 *           then rejects the follow-up execute with INTENT_CANCELED.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    // Unknown signalId: no-op, but records a sticky cancellation mark.
    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    EXPECT_EQ(manager->stickyCanceledSignalIds_.count(SIGNAL_ID), 1u);

    // The subsequent execute with the same signalId must be rejected.
    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    ExecuteParam execParam;
    execParam.callerBundleName = "caller.bundle";
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundle";
    param.moduleName_ = "test.module";
    param.abilityName_ = "test.ability";
    param.insightIntentName_ = "TestIntent";
    param.signalId_ = SIGNAL_ID;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    EXPECT_EQ(manager->AcquireExecuteRecord(TEST_KEY, callerToken, paramPtr, execParam), INTENT_CANCELED);
    // No record was allocated.
    EXPECT_EQ(manager->records_.size(), 0u);
}

/**
 * @tc.name: CancelIntent_0300
 * @tc.desc: Cancelling a known EXECUTING record notifies both the attached cancel
 *           listener and the caller callback, and transitions the state to CANCELED.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0300, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<InsightIntentExecuteCallbackStubMock> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);

    sptr<InsightIntentCancelListenerStubMock> listener = new InsightIntentCancelListenerStubMock();
    EXPECT_EQ(manager->AttachCancelListener(intentId, listener), ERR_OK);

    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);

    EXPECT_EQ(listener->callbackCount, 1);
    EXPECT_EQ(listener->lastReason, static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED));

    EXPECT_EQ(callerToken->callbackCount, 1);
    EXPECT_EQ(callerToken->lastKey, TEST_KEY);
    EXPECT_EQ(callerToken->lastResultCode, INTENT_CANCELED);
    EXPECT_EQ(callerToken->lastInnerErr, INTENT_CANCELED);

    auto it = manager->records_.find(intentId);
    ASSERT_NE(it, manager->records_.end());
    EXPECT_EQ(it->second->state, InsightIntentExecuteState::CANCELED);
}

/**
 * @tc.name: CancelIntent_0400
 * @tc.desc: Cancelling a record that is no longer EXECUTING is a no-op that does
 *           not notify the caller callback.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0400, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<InsightIntentExecuteCallbackStubMock> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);
    ASSERT_EQ(manager->UpdateRecordState(intentId, InsightIntentExecuteState::EXECUTING,
        InsightIntentExecuteState::EXECUTE_DONE), ERR_OK);

    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    EXPECT_EQ(callerToken->callbackCount, 0);
}

/**
 * @tc.name: CancelIntent_0500
 * @tc.desc: Distributed intent cancellation is not supported and is a no-op.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0500, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken, true);

    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    auto it = manager->records_.find(intentId);
    ASSERT_NE(it, manager->records_.end());
    EXPECT_EQ(it->second->state, InsightIntentExecuteState::EXECUTING);
}

/**
 * @tc.name: CancelIntent_0600
 * @tc.desc: A stale signalId->intentId mapping (record already removed) is dropped
 *           on cancel instead of leaking.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, CancelIntent_0600, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    manager->signalIdToIntentId_[SIGNAL_ID] = NON_EXIST_ID;
    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    EXPECT_EQ(manager->signalIdToIntentId_.count(SIGNAL_ID), 0u);
}

/**
 * @tc.name: AttachCancelListener_0100
 * @tc.desc: Attaching a null listener is rejected with ERR_INVALID_VALUE.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);
    sptr<IRemoteObject> nullListener = nullptr;
    EXPECT_EQ(manager->AttachCancelListener(NON_EXIST_ID, nullListener), ERR_INVALID_VALUE);
}

/**
 * @tc.name: AttachCancelListener_0200
 * @tc.desc: Attaching a remote object that is not a cancel listener is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);

    sptr<IRemoteObject> wrongType = new AppExecFwk::MockAbilityToken();
    EXPECT_EQ(manager->AttachCancelListener(intentId, wrongType), ERR_INVALID_VALUE);
}

/**
 * @tc.name: AttachCancelListener_0300
 * @tc.desc: Attaching to a missing intentId returns INTENT_NOT_EXIST.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0300, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);
    sptr<IRemoteObject> listener = new InsightIntentCancelListenerStubMock();
    EXPECT_EQ(manager->AttachCancelListener(NON_EXIST_ID, listener), INTENT_NOT_EXIST);
}

/**
 * @tc.name: AttachCancelListener_0400
 * @tc.desc: Attaching a valid listener to an EXECUTING record succeeds and binds
 *           the listener without an immediate notification.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0400, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);

    sptr<InsightIntentCancelListenerStubMock> listener = new InsightIntentCancelListenerStubMock();
    EXPECT_EQ(manager->AttachCancelListener(intentId, listener), ERR_OK);

    EXPECT_EQ(listener->callbackCount, 0);

    auto it = manager->records_.find(intentId);
    ASSERT_NE(it, manager->records_.end());
    EXPECT_NE(it->second->cancelListener, nullptr);
}

/**
 * @tc.name: AttachCancelListener_0500
 * @tc.desc: Attaching a second listener is idempotent: it returns ERR_OK but only
 *           the first listener receives the cancel notification.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0500, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);

    sptr<InsightIntentCancelListenerStubMock> firstListener = new InsightIntentCancelListenerStubMock();
    sptr<InsightIntentCancelListenerStubMock> secondListener = new InsightIntentCancelListenerStubMock();
    ASSERT_EQ(manager->AttachCancelListener(intentId, firstListener), ERR_OK);
    EXPECT_EQ(manager->AttachCancelListener(intentId, secondListener), ERR_OK);

    EXPECT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);

    EXPECT_EQ(firstListener->callbackCount, 1);
    EXPECT_EQ(secondListener->callbackCount, 0);
}

/**
 * @tc.name: AttachCancelListener_0600
 * @tc.desc: Attaching after cancellation already happened notifies the listener
 *           immediately (closing the cold-start gap).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AttachCancelListener_0600, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);

    // Cancel first, then attach: the late listener must be told immediately.
    ASSERT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    sptr<InsightIntentCancelListenerStubMock> listener = new InsightIntentCancelListenerStubMock();
    EXPECT_EQ(manager->AttachCancelListener(intentId, listener), ERR_OK);

    EXPECT_EQ(listener->callbackCount, 1);
    EXPECT_EQ(listener->lastReason, static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED));
}

/**
 * @tc.name: OnCancelListenerDied_0100
 * @tc.desc: The cancel-listener death handler tolerates a missing record.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, OnCancelListenerDied_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);
    EXPECT_NO_FATAL_FAILURE(manager->OnCancelListenerDied(NON_EXIST_ID));
}

/**
 * @tc.name: OnCancelListenerDied_0200
 * @tc.desc: The cancel-listener death handler clears the listener and its death
 *           recipient from the record.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, OnCancelListenerDied_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);
    sptr<IRemoteObject> listener = new InsightIntentCancelListenerStubMock();
    ASSERT_EQ(manager->AttachCancelListener(intentId, listener), ERR_OK);

    auto it = manager->records_.find(intentId);
    ASSERT_NE(it, manager->records_.end());
    ASSERT_NE(it->second->cancelListener, nullptr);

    manager->OnCancelListenerDied(intentId);
    EXPECT_EQ(it->second->cancelListener, nullptr);
    EXPECT_EQ(it->second->cancelListenerDeathRecipient, nullptr);
}

/**
 * @tc.name: StickyCancel_0100
 * @tc.desc: Empty signalIds are ignored by both sticky-record and sticky-consume.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, StickyCancel_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    manager->RecordStickyCancel("", InsightIntentCancelReason::USER_CANCELLED);
    EXPECT_EQ(manager->stickyCanceledSignalIds_.size(), 0u);
    EXPECT_FALSE(manager->ConsumeStickyCancelLocked(""));
}

/**
 * @tc.name: StickyCancel_0200
 * @tc.desc: A recorded sticky mark is consumed exactly once.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, StickyCancel_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    manager->RecordStickyCancel(SIGNAL_ID, InsightIntentCancelReason::USER_CANCELLED);
    EXPECT_EQ(manager->stickyCanceledSignalIds_.count(SIGNAL_ID), 1u);

    EXPECT_TRUE(manager->ConsumeStickyCancelLocked(SIGNAL_ID));
    EXPECT_FALSE(manager->ConsumeStickyCancelLocked(SIGNAL_ID));
    EXPECT_EQ(manager->stickyCanceledSignalIds_.count(SIGNAL_ID), 0u);
}

/**
 * @tc.name: StickyCancel_0300
 * @tc.desc: A sticky mark past its TTL is treated as absent (still erased).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, StickyCancel_0300, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    manager->RecordStickyCancel(SIGNAL_ID, InsightIntentCancelReason::USER_CANCELLED);
    ASSERT_EQ(manager->stickyCanceledSignalIds_.count(SIGNAL_ID), 1u);
    // Force the mark to be already expired.
    manager->stickyCanceledSignalIds_[SIGNAL_ID].expireTimeMs = 0;

    EXPECT_FALSE(manager->ConsumeStickyCancelLocked(SIGNAL_ID));
    EXPECT_EQ(manager->stickyCanceledSignalIds_.count(SIGNAL_ID), 0u);
}

/**
 * @tc.name: AddRecordReuse_0100
 * @tc.desc: Re-executing with the same signalId reuses the existing record instead
 *           of allocating a duplicate.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AddRecordReuse_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t firstId = AddExecutingRecord(SIGNAL_ID, callerToken);
    EXPECT_EQ(manager->records_.size(), 1u);

    // Re-execute with the same signalId (fresh insightIntentId_): must reuse.
    ExecuteParam execParam;
    execParam.callerBundleName = "caller.bundle";
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundle";
    param.moduleName_ = "test.module";
    param.abilityName_ = "test.ability";
    param.insightIntentName_ = "TestIntent";
    param.signalId_ = SIGNAL_ID;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    EXPECT_EQ(manager->AcquireExecuteRecord(TEST_KEY, callerToken, paramPtr, execParam), ERR_OK);
    EXPECT_EQ(paramPtr->insightIntentId_, firstId);
    EXPECT_EQ(manager->records_.size(), 1u);
}

/**
 * @tc.name: AddRecordReuse_0200
 * @tc.desc: Re-executing with a signalId whose record was already cancelled is
 *           rejected with INTENT_CANCELED.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, AddRecordReuse_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    uint64_t intentId = AddExecutingRecord(SIGNAL_ID, callerToken);
    ASSERT_EQ(manager->CancelIntent(SIGNAL_ID), ERR_OK);
    auto it = manager->records_.find(intentId);
    ASSERT_NE(it, manager->records_.end());
    ASSERT_EQ(it->second->state, InsightIntentExecuteState::CANCELED);

    ExecuteParam execParam;
    execParam.callerBundleName = "caller.bundle";
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundle";
    param.moduleName_ = "test.module";
    param.abilityName_ = "test.ability";
    param.insightIntentName_ = "TestIntent";
    param.signalId_ = SIGNAL_ID;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    EXPECT_EQ(manager->AcquireExecuteRecord(TEST_KEY, callerToken, paramPtr, execParam), INTENT_CANCELED);
}

/**
 * @tc.name: EvictOverflow_0100
 * @tc.desc: EvictOverflowRecordLocked is a no-op below the max size and evicts the
 *           oldest record once the window is exceeded.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, EvictOverflow_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_TRUE(manager != nullptr);

    sptr<IRemoteObject> callerToken = new InsightIntentExecuteCallbackStubMock();
    // Pre-populate record id 1, then evict the window [1, 256] by passing id 257.
    InsightIntentExecuteRecordParam addParam;
    addParam.key = TEST_KEY;
    addParam.callerToken = callerToken;
    addParam.bundleName = "test.bundle";
    addParam.initialState = InsightIntentExecuteState::EXECUTING;
    auto record = manager->CreateExecuteRecord(addParam, 1);
    manager->records_[1] = record;

    // Below threshold: nothing evicted.
    manager->EvictOverflowRecordLocked(256);
    EXPECT_NE(manager->records_.find(1), manager->records_.end());

    // Above threshold: id 257 evicts id 1.
    manager->EvictOverflowRecordLocked(257);
    EXPECT_EQ(manager->records_.find(1), manager->records_.end());
}

/**
 * @tc.name: GenerateWantSignal_0100
 * @tc.desc: Attaching a cancellation signal to a non-cancellable intent is rejected
 *           with INVALID_PARAMETERS_ERR.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, GenerateWantSignal_0100, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundle";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.ability";
    param.insightIntentName_ = "PlayMusic";
    param.cancellable_ = false;
    param.signalId_ = SIGNAL_ID;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);

    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;
    EXPECT_EQ(InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want),
        INVALID_PARAMETERS_ERR);
}

/**
 * @tc.name: GenerateWantSignal_0200
 * @tc.desc: A cancellation signal on a cancellable intent is accepted, and a
 *           signal-less non-cancellable intent keeps working.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerCancelTest, GenerateWantSignal_0200, TestSize.Level1)
{
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;

    // Cancellable + signal: passes the reject gate.
    AppExecFwk::InsightIntentExecuteParam cancellableParam;
    cancellableParam.bundleName_ = "test.bundle";
    cancellableParam.moduleName_ = "test.entry";
    cancellableParam.abilityName_ = "test.ability";
    cancellableParam.insightIntentName_ = "PlayMusic";
    cancellableParam.cancellable_ = true;
    cancellableParam.signalId_ = SIGNAL_ID;
    auto cancellablePtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(cancellableParam);
    Want cancellableWant;
    EXPECT_NE(InsightIntentExecuteManager::GenerateWant(cancellablePtr, decoratorInfo, extractInfo, cancellableWant),
        INVALID_PARAMETERS_ERR);

    // Non-cancellable without signal: passes the reject gate.
    AppExecFwk::InsightIntentExecuteParam plainParam;
    plainParam.bundleName_ = "test.bundle";
    plainParam.moduleName_ = "test.entry";
    plainParam.abilityName_ = "test.ability";
    plainParam.insightIntentName_ = "PlayMusic";
    plainParam.cancellable_ = false;
    auto plainPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(plainParam);
    Want plainWant;
    EXPECT_NE(InsightIntentExecuteManager::GenerateWant(plainPtr, decoratorInfo, extractInfo, plainWant),
        INVALID_PARAMETERS_ERR);
}
} // namespace AAFwk
} // namespace OHOS