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

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ability_manager_errors.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent_execution_info.h"
#include "insight_intent_will_execute_callback_proxy.h"
#include "insight_intent_will_execute_callback_stub.h"
#include "insight_intent_will_execute_callback_mgr.h"
#include "iremote_object.h"
#include "message_parcel.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr int32_t TEST_FAILURE = -1;
constexpr int32_t TEST_CALLER_UID = 2001;
constexpr uint32_t WILL_EXECUTE_CALLBACK_CODE = 1U;
constexpr uint32_t REGISTER_CALL_COUNT = 3U;
constexpr uint32_t THIRD_CALLBACK_ID = 3U;
constexpr uint32_t PRESET_CALLBACK_ID = 100U;
constexpr uint32_t PRESET_FIVE_CALLBACK_ID = 5U;
constexpr uint32_t UNKNOWN_CALLBACK_ID = 99U;
constexpr uint32_t INVALID_CALLBACK_ID = 999U;
constexpr uint32_t INITIAL_SERIAL_NUMBER = 7U;
constexpr uint32_t NEXT_SERIAL_NUMBER = 8U;
constexpr size_t EXPECTED_FOUR_CALLBACKS = 4U;

class MockWillExecuteRemote : public IRemoteObject {
public:
    MockWillExecuteRemote() : IRemoteObject(u"mock_will_execute_remote") {}

    int32_t GetObjectRefCount() override
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        ++sendCount_;
        lastCode_ = code;
        if (sendHandler_ != nullptr) {
            return sendHandler_(code, data, reply, option);
        }
        return sendResult_;
    }

    bool IsProxyObject() const override
    {
        return true;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        return true;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        return true;
    }

    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        return 0;
    }

    std::function<int32_t(uint32_t, MessageParcel &, MessageParcel &, MessageOption &)> sendHandler_;
    int32_t sendResult_ = NO_ERROR;
    int32_t sendCount_ = 0;
    uint32_t lastCode_ = 0;
};

AppExecFwk::InsightIntentExecutionInfo MakeExecutionInfo(const std::string &intentName =
    "com.test.bundle.Run")
{
    AppExecFwk::InsightIntentExecutionInfo info;
    info.intentName = intentName;
    info.callerBundleName = "com.test.caller";
    info.callerTokenId = "token-id";
    info.callerUid = TEST_CALLER_UID;
    return info;
}
} // namespace

class InsightIntentWillExecuteCallbackTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    sptr<InsightIntentWillExecuteCallbackMgr> mgr_ = nullptr;
};

void InsightIntentWillExecuteCallbackTest::SetUpTestCase()
{}

void InsightIntentWillExecuteCallbackTest::TearDownTestCase()
{}

void InsightIntentWillExecuteCallbackTest::SetUp()
{
    mgr_ = InsightIntentWillExecuteCallbackMgr::GetInstance();
    ASSERT_NE(mgr_, nullptr);
    std::lock_guard<std::mutex> lock(mgr_->callbackMutex_);
    mgr_->callbacks_.clear();
    mgr_->serialNumber_ = 0;
}

void InsightIntentWillExecuteCallbackTest::TearDown()
{
    if (mgr_ != nullptr) {
        std::lock_guard<std::mutex> lock(mgr_->callbackMutex_);
        mgr_->callbacks_.clear();
        mgr_->serialNumber_ = 0;
    }
}

/**
 * @tc.name: GetInstance_Singleton_001
 * @tc.desc: GetInstance returns the same manager instance.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, GetInstance_Singleton_001, TestSize.Level1)
{
    EXPECT_EQ(InsightIntentWillExecuteCallbackMgr::GetInstance(), mgr_);
}

/**
 * @tc.name: OnWillInsightIntentExecute_DispatchesAllCallbacks_002
 * @tc.desc: OnWillInsightIntentExecute dispatches the execution info to all callbacks in id order.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, OnWillInsightIntentExecute_DispatchesAllCallbacks_002, TestSize.Level1)
{
    std::vector<int32_t> order;
    std::string receivedIntent;
    mgr_->callbacks_[2] = [&](const InsightIntentExecutionInfo &info) {
        order.emplace_back(2);
        receivedIntent = info.intentName;
    };
    mgr_->callbacks_[1] = [&](const InsightIntentExecutionInfo &info) {
        order.emplace_back(1);
        EXPECT_EQ(info.callerBundleName, "com.test.caller");
        EXPECT_EQ(info.callerTokenId, "token-id");
        EXPECT_EQ(info.callerUid, TEST_CALLER_UID);
    };
    auto info = MakeExecutionInfo();

    mgr_->OnWillInsightIntentExecute(info);

    ASSERT_EQ(order.size(), 2U);
    EXPECT_EQ(order[0], 1);
    EXPECT_EQ(order[1], 2);
    EXPECT_EQ(receivedIntent, "com.test.bundle.Run");
}

/**
 * @tc.name: OnWillInsightIntentExecute_EmptyAndNullCallbacks_003
 * @tc.desc: OnWillInsightIntentExecute handles an empty callback map and skips null functions.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, OnWillInsightIntentExecute_EmptyAndNullCallbacks_003, TestSize.Level1)
{
    auto info = MakeExecutionInfo();
    EXPECT_NO_FATAL_FAILURE(mgr_->OnWillInsightIntentExecute(info));

    int32_t calledCount = 0;
    mgr_->callbacks_[1] = nullptr;
    mgr_->callbacks_[2] = [&](const InsightIntentExecutionInfo &) { ++calledCount; };
    EXPECT_NO_FATAL_FAILURE(mgr_->OnWillInsightIntentExecute(info));
    EXPECT_EQ(calledCount, 1);
}

/**
 * @tc.name: Register_WhenCallbacksAlreadyExist_004
 * @tc.desc: Register appends a callback and increments the callback id when no ability manager registration is needed.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Register_WhenCallbacksAlreadyExist_004, TestSize.Level1)
{
    int32_t firstCalled = 0;
    mgr_->callbacks_[PRESET_CALLBACK_ID] = [&](const InsightIntentExecutionInfo &) { ++firstCalled; };
    mgr_->serialNumber_ = INITIAL_SERIAL_NUMBER;
    uint32_t callbackId = INVALID_CALLBACK_ID;

    int32_t ret = mgr_->Register([&](const InsightIntentExecutionInfo &) { ++firstCalled; }, callbackId);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(callbackId, INITIAL_SERIAL_NUMBER);
    EXPECT_EQ(mgr_->serialNumber_, NEXT_SERIAL_NUMBER);
    EXPECT_EQ(mgr_->callbacks_.size(), 2U);
    EXPECT_TRUE(mgr_->callbacks_.count(INITIAL_SERIAL_NUMBER) == 1U);
    mgr_->OnWillInsightIntentExecute(MakeExecutionInfo());
    EXPECT_EQ(firstCalled, 2);
}

/**
 * @tc.name: Register_MultipleIdsIncrement_005
 * @tc.desc: Consecutive Register calls allocate monotonically increasing callback ids.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Register_MultipleIdsIncrement_005, TestSize.Level1)
{
    mgr_->callbacks_[PRESET_CALLBACK_ID] = [](const InsightIntentExecutionInfo &) {};
    uint32_t id1 = 0;
    uint32_t id2 = 0;
    uint32_t id3 = 0;

    EXPECT_EQ(mgr_->Register([](const InsightIntentExecutionInfo &) {}, id1), ERR_OK);
    EXPECT_EQ(mgr_->Register([](const InsightIntentExecutionInfo &) {}, id2), ERR_OK);
    EXPECT_EQ(mgr_->Register([](const InsightIntentExecutionInfo &) {}, id3), ERR_OK);

    EXPECT_EQ(id1, 0U);
    EXPECT_EQ(id2, 1U);
    EXPECT_EQ(id3, 2U);
    EXPECT_EQ(mgr_->callbacks_.size(), EXPECTED_FOUR_CALLBACKS);
    EXPECT_EQ(mgr_->serialNumber_, REGISTER_CALL_COUNT);
}

/**
 * @tc.name: Unregister_RemovesOnlyTarget_006
 * @tc.desc: Unregister removes only the requested callback id when other callbacks remain.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Unregister_RemovesOnlyTarget_006, TestSize.Level1)
{
    int32_t count1 = 0;
    int32_t count2 = 0;
    mgr_->callbacks_[1] = [&](const InsightIntentExecutionInfo &) { ++count1; };
    mgr_->callbacks_[2] = [&](const InsightIntentExecutionInfo &) { ++count2; };

    mgr_->Unregister(1);

    EXPECT_EQ(mgr_->callbacks_.size(), 1U);
    EXPECT_EQ(mgr_->callbacks_.count(1U), 0U);
    EXPECT_EQ(mgr_->callbacks_.count(2U), 1U);
    mgr_->OnWillInsightIntentExecute(MakeExecutionInfo());
    EXPECT_EQ(count1, 0);
    EXPECT_EQ(count2, 1);
}

/**
 * @tc.name: Unregister_UnknownIdNoChange_007
 * @tc.desc: Unregister with an unknown id leaves existing callbacks untouched.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Unregister_UnknownIdNoChange_007, TestSize.Level1)
{
    mgr_->callbacks_[PRESET_FIVE_CALLBACK_ID] = [](const InsightIntentExecutionInfo &) {};

    mgr_->Unregister(UNKNOWN_CALLBACK_ID);

    EXPECT_EQ(mgr_->callbacks_.size(), 1U);
    EXPECT_EQ(mgr_->callbacks_.count(PRESET_FIVE_CALLBACK_ID), 1U);
}

/**
 * @tc.name: UnregisterAll_EmptyMap_008
 * @tc.desc: UnregisterAll on an empty map is a no-op and does not attempt unregister IPC.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, UnregisterAll_EmptyMap_008, TestSize.Level1)
{
    EXPECT_NO_FATAL_FAILURE(mgr_->UnregisterAll());
    EXPECT_TRUE(mgr_->callbacks_.empty());
}

/**
 * @tc.name: OnWillInsightIntentExecute_ReentrantUnregister_009
 * @tc.desc: A callback may unregister itself while the manager dispatches a snapshot of callbacks.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, OnWillInsightIntentExecute_ReentrantUnregister_009, TestSize.Level1)
{
    int32_t count1 = 0;
    int32_t count2 = 0;
    int32_t count3 = 0;
    mgr_->callbacks_[1] = [&](const InsightIntentExecutionInfo &) {
        ++count1;
        mgr_->Unregister(1);
    };
    mgr_->callbacks_[2] = [&](const InsightIntentExecutionInfo &) { ++count2; };
    mgr_->callbacks_[THIRD_CALLBACK_ID] = [&](const InsightIntentExecutionInfo &) { ++count3; };

    mgr_->OnWillInsightIntentExecute(MakeExecutionInfo());

    EXPECT_EQ(count1, 1);
    EXPECT_EQ(count2, 1);
    EXPECT_EQ(count3, 1);
    EXPECT_EQ(mgr_->callbacks_.size(), 2U);
    EXPECT_EQ(mgr_->callbacks_.count(2U), 1U);
    EXPECT_EQ(mgr_->callbacks_.count(THIRD_CALLBACK_ID), 1U);
}

/**
 * @tc.name: Proxy_OnWillInsightIntentExecute_ForwardsInfo_010
 * @tc.desc: The proxy marshals the interface token and execution info and sends the expected IPC command.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Proxy_OnWillInsightIntentExecute_ForwardsInfo_010, TestSize.Level1)
{
    sptr<MockWillExecuteRemote> remote = new (std::nothrow) MockWillExecuteRemote();
    ASSERT_NE(remote, nullptr);
    auto info = MakeExecutionInfo();
    remote->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code,
            WILL_EXECUTE_CALLBACK_CODE);
        EXPECT_EQ(data.ReadInterfaceToken(), AAFwk::IInsightIntentWillExecuteCallback::GetDescriptor());
        std::unique_ptr<AppExecFwk::InsightIntentExecutionInfo> received(
            data.ReadParcelable<AppExecFwk::InsightIntentExecutionInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->intentName, info.intentName);
        EXPECT_EQ(received->callerBundleName, info.callerBundleName);
        EXPECT_EQ(received->callerTokenId, info.callerTokenId);
        EXPECT_EQ(received->callerUid, info.callerUid);
        return NO_ERROR;
    };
    sptr<AAFwk::InsightIntentWillExecuteCallbackProxy> proxy =
        new (std::nothrow) AAFwk::InsightIntentWillExecuteCallbackProxy(remote);
    ASSERT_NE(proxy, nullptr);

    proxy->OnWillInsightIntentExecute(info);

    EXPECT_EQ(remote->sendCount_, 1);
    EXPECT_EQ(remote->lastCode_,
        WILL_EXECUTE_CALLBACK_CODE);
}

/**
 * @tc.name: Proxy_OnWillInsightIntentExecute_NullRemote_011
 * @tc.desc: The proxy safely returns when no remote object is attached.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Proxy_OnWillInsightIntentExecute_NullRemote_011, TestSize.Level1)
{
    sptr<AAFwk::InsightIntentWillExecuteCallbackProxy> proxy =
        new (std::nothrow) AAFwk::InsightIntentWillExecuteCallbackProxy(nullptr);
    ASSERT_NE(proxy, nullptr);

    EXPECT_NO_FATAL_FAILURE(proxy->OnWillInsightIntentExecute(MakeExecutionInfo()));
}

/**
 * @tc.name: Proxy_OnWillInsightIntentExecute_SendFailure_012
 * @tc.desc: The proxy tolerates a remote SendRequest failure without throwing.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, Proxy_OnWillInsightIntentExecute_SendFailure_012, TestSize.Level1)
{
    sptr<MockWillExecuteRemote> remote = new (std::nothrow) MockWillExecuteRemote();
    ASSERT_NE(remote, nullptr);
    remote->sendResult_ = TEST_FAILURE;
    sptr<AAFwk::InsightIntentWillExecuteCallbackProxy> proxy =
        new (std::nothrow) AAFwk::InsightIntentWillExecuteCallbackProxy(remote);
    ASSERT_NE(proxy, nullptr);

    EXPECT_NO_FATAL_FAILURE(proxy->OnWillInsightIntentExecute(MakeExecutionInfo()));
    EXPECT_EQ(remote->sendCount_, 1);
}

/**
 * @tc.name: ExecutionInfo_MarshallingRoundTrip_013
 * @tc.desc: InsightIntentExecutionInfo round-trips all caller fields through a parcel.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, ExecutionInfo_MarshallingRoundTrip_013, TestSize.Level1)
{
    auto info = MakeExecutionInfo("com.test.Insight.Name");
    MessageParcel parcel;

    ASSERT_TRUE(info.Marshalling(parcel));
    std::unique_ptr<AppExecFwk::InsightIntentExecutionInfo> result(
        AppExecFwk::InsightIntentExecutionInfo::Unmarshalling(parcel));

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->intentName, "com.test.Insight.Name");
    EXPECT_EQ(result->callerBundleName, "com.test.caller");
    EXPECT_EQ(result->callerTokenId, "token-id");
    EXPECT_EQ(result->callerUid, TEST_CALLER_UID);
}

/**
 * @tc.name: ExecutionInfo_EmptyFieldsRoundTrip_014
 * @tc.desc: InsightIntentExecutionInfo round-trips empty fields and default uid.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, ExecutionInfo_EmptyFieldsRoundTrip_014, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecutionInfo info;
    MessageParcel parcel;

    ASSERT_TRUE(info.Marshalling(parcel));
    std::unique_ptr<AppExecFwk::InsightIntentExecutionInfo> result(
        AppExecFwk::InsightIntentExecutionInfo::Unmarshalling(parcel));

    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->intentName.empty());
    EXPECT_TRUE(result->callerBundleName.empty());
    EXPECT_TRUE(result->callerTokenId.empty());
    EXPECT_EQ(result->callerUid, 0);
}

/**
 * @tc.name: ExecutionInfo_EmptyParcelUnmarshalling_015
 * @tc.desc: InsightIntentExecutionInfo::Unmarshalling handles an empty parcel with default values.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentWillExecuteCallbackTest, ExecutionInfo_EmptyParcelUnmarshalling_015, TestSize.Level1)
{
    MessageParcel parcel;

    std::unique_ptr<AppExecFwk::InsightIntentExecutionInfo> result(
        AppExecFwk::InsightIntentExecutionInfo::Unmarshalling(parcel));

    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->intentName.empty());
    EXPECT_EQ(result->callerUid, 0);
}
} // namespace AbilityRuntime
} // namespace OHOS
