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

#include <atomic>
#include <thread>

#include "insight_intent_cancellation_signal.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
namespace {
// Aligned with AAFwk::InsightIntentCancelReason
// (interfaces/inner_api/ability_manager/include/insight_intent/insight_intent_cancel_listener_interface.h).
constexpr int32_t REASON_USER_CANCELLED = 0;
constexpr int32_t REASON_SYSTEM = 1;
} // namespace

class InsightIntentCancellationSignalTest : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

/**
 * @tc.name: InsightIntentCancellationSignal_Cancel_0100
 * @tc.desc: Cancel flips the flag, records the first-come reason, and fires the
 *           registered callback exactly once while not holding the lock.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_Cancel_0100, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    int32_t callCount = 0;
    int32_t callReason = -1;
    signal.SetOnCancel([&callCount, &callReason](int32_t reason) {
        ++callCount;
        callReason = reason;
    });

    EXPECT_FALSE(signal.IsCanceled());
    signal.Cancel(REASON_USER_CANCELLED);

    EXPECT_TRUE(signal.IsCanceled());
    EXPECT_EQ(signal.GetReason(), REASON_USER_CANCELLED);
    EXPECT_EQ(callCount, 1);
    EXPECT_EQ(callReason, REASON_USER_CANCELLED);
}

/**
 * @tc.name: InsightIntentCancellationSignal_CancelIdempotent_0200
 * @tc.desc: The first cancellation wins; subsequent Cancel calls neither change
 *           the recorded reason nor re-fire the callback.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_CancelIdempotent_0200, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    int32_t callCount = 0;
    signal.SetOnCancel([&callCount](int32_t) { ++callCount; });

    signal.Cancel(REASON_USER_CANCELLED);
    signal.Cancel(REASON_SYSTEM);
    signal.Cancel(REASON_USER_CANCELLED);

    EXPECT_TRUE(signal.IsCanceled());
    EXPECT_EQ(signal.GetReason(), REASON_USER_CANCELLED);
    EXPECT_EQ(callCount, 1);
}

/**
 * @tc.name: InsightIntentCancellationSignal_DefaultState_0300
 * @tc.desc: A freshly constructed signal is not cancelled and reports reason 0.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_DefaultState_0300, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    EXPECT_FALSE(signal.IsCanceled());
    EXPECT_EQ(signal.GetReason(), 0);
}

/**
 * @tc.name: InsightIntentCancellationSignal_LateRegistration_0400
 * @tc.desc: A subscriber registered after the signal is already cancelled is
 *           invoked immediately so it never silently misses the cancellation.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_LateRegistration_0400, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    signal.Cancel(REASON_SYSTEM);

    int32_t callCount = 0;
    int32_t callReason = -1;
    signal.SetOnCancel([&callCount, &callReason](int32_t reason) {
        ++callCount;
        callReason = reason;
    });

    EXPECT_EQ(callCount, 1);
    EXPECT_EQ(callReason, REASON_SYSTEM);
}

/**
 * @tc.name: InsightIntentCancellationSignal_ClearCallback_0500
 * @tc.desc: SetOnCancel(nullptr) clears the callback; a later Cancel flips the
 *           flag but fires nothing.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_ClearCallback_0500, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    int32_t callCount = 0;
    signal.SetOnCancel([&callCount](int32_t) { ++callCount; });
    signal.SetOnCancel(nullptr);

    signal.Cancel(REASON_USER_CANCELLED);

    EXPECT_TRUE(signal.IsCanceled());
    EXPECT_EQ(callCount, 0);
}

/**
 * @tc.name: InsightIntentCancellationSignal_DestructorDoesNotFire_0600
 * @tc.desc: Destroying the signal with a registered callback neither invokes it
 *           nor crashes (the destructor clears the callback first).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_DestructorDoesNotFire_0600, TestSize.Level1)
{
    int32_t callCount = 0;
    {
        InsightIntentCancellationSignal signal;
        signal.SetOnCancel([&callCount](int32_t) { ++callCount; });
    }
    EXPECT_EQ(callCount, 0);
}

/**
 * @tc.name: InsightIntentCancellationSignal_CancelConcurrent_0700
 * @tc.desc: Cancel fired from a worker thread while the flag is read cross-thread
 *           keeps the atomic visible to the reader (no tear).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancellationSignalTest, InsightIntentCancellationSignal_CancelConcurrent_0700, TestSize.Level1)
{
    InsightIntentCancellationSignal signal;
    std::atomic<bool> callbackFired { false };
    signal.SetOnCancel([&callbackFired](int32_t) { callbackFired.store(true); });

    std::thread worker([&signal]() { signal.Cancel(REASON_SYSTEM); });
    worker.join();

    EXPECT_TRUE(signal.IsCanceled());
    EXPECT_EQ(signal.GetReason(), REASON_SYSTEM);
    EXPECT_TRUE(callbackFired.load());
}
} // namespace AbilityRuntime
} // namespace OHOS