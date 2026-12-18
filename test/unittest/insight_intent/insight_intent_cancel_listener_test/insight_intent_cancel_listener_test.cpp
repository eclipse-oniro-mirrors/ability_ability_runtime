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
#include "global_constant.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent_cancel_listener_interface.h"
#include "insight_intent_cancel_listener_proxy.h"
#include "insight_intent_cancel_listener_stub.h"
#include "ipc_skeleton.h"
#include "iremote_object.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
// Foundation process uid used for trust dispatch; references the shared codebase
// constant so the test does not carry an independent literal that can drift.
constexpr int32_t FOUNDATION_UID = OHOS::AbilityRuntime::GlobalConstant::FOUNDATION_UID;
constexpr int32_t NON_FOUNDATION_UID = 0;
}  // namespace

// Concrete subclass that satisfies the pure-virtual OnCanceled so the stub can be
// instantiated. Trust dispatch is driven entirely by mock IPCSkeleton state in each
// test case (SetCallingUid), not by subclassing. OnCanceled captures the forwarded
// reason so success-path cases can verify the stub actually deserializes and forwards
// the payload to the listener.
class InsightIntentCancelListenerStubTestImpl : public InsightIntentCancelListenerStub {
public:
    InsightIntentCancelListenerStubTestImpl() = default;
    ~InsightIntentCancelListenerStubTestImpl() override = default;
    void OnCanceled(int32_t reason) override
    {
        onCanceledCalled_ = true;
        lastReason_ = reason;
    }

    bool IsOnCanceledCalled() const
    {
        return onCanceledCalled_;
    }

    int32_t GetLastReason() const
    {
        return lastReason_;
    }

private:
    bool onCanceledCalled_ = false;
    int32_t lastReason_ = 0;
};

class InsightIntentCancelListenerStubTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void InsightIntentCancelListenerStubTest::SetUpTestCase(void)
{}

void InsightIntentCancelListenerStubTest::TearDownTestCase(void)
{}

void InsightIntentCancelListenerStubTest::SetUp()
{
    // Default to a trusted (foundation) caller; individual cases that exercise the
    // rejection path override this with a non-foundation uid.
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
}

void InsightIntentCancelListenerStubTest::TearDown()
{
    IPCSkeleton::SetCallingUid(NON_FOUNDATION_UID);
}

/**
 * @tc.name: OnRemoteRequest_0100
 * @tc.desc: OnRemoteRequest with an empty parcel (missing interface token) returns ERR_INVALID_STATE.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnRemoteRequest_0100, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0100 begin.");
    std::shared_ptr<InsightIntentCancelListenerStub> stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    uint32_t code = IInsightIntentCancelListener::ON_CANCELED;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    int32_t result = stub->OnRemoteRequest(code, data, reply, option);
    EXPECT_EQ(result, ERR_INVALID_STATE);
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0100 end.");
}

/**
 * @tc.name: OnRemoteRequest_0200
 * @tc.desc: OnRemoteRequest rejects a non-foundation caller (valid token) with CHECK_PERMISSION_FAILED.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnRemoteRequest_0200, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0200 begin.");
    IPCSkeleton::SetCallingUid(NON_FOUNDATION_UID);  // simulate a non-foundation caller
    std::shared_ptr<InsightIntentCancelListenerStub> stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    uint32_t code = IInsightIntentCancelListener::ON_CANCELED;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    data.WriteInterfaceToken(IInsightIntentCancelListener::GetDescriptor());
    int32_t result = stub->OnRemoteRequest(code, data, reply, option);
    EXPECT_EQ(result, CHECK_PERMISSION_FAILED);
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0200 end.");
}

/**
 * @tc.name: OnRemoteRequest_0300
 * @tc.desc: OnRemoteRequest success path forwards the reason to OnCanceled for a foundation caller.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnRemoteRequest_0300, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0300 begin.");
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    auto stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    uint32_t code = IInsightIntentCancelListener::ON_CANCELED;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    data.WriteInterfaceToken(IInsightIntentCancelListener::GetDescriptor());
    data.WriteInt32(static_cast<int32_t>(InsightIntentCancelReason::SYSTEM));
    int32_t result = stub->OnRemoteRequest(code, data, reply, option);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_TRUE(stub->IsOnCanceledCalled());
    EXPECT_EQ(stub->GetLastReason(), static_cast<int32_t>(InsightIntentCancelReason::SYSTEM));
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0300 end.");
}

/**
 * @tc.name: OnRemoteRequest_0400
 * @tc.desc: OnRemoteRequest with a non-target code falls back to the base stub handler.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnRemoteRequest_0400, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0400 begin.");
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    std::shared_ptr<InsightIntentCancelListenerStub> stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    uint32_t code = 9999;  // not ON_CANCELED
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    data.WriteInterfaceToken(IInsightIntentCancelListener::GetDescriptor());
    int32_t result = stub->OnRemoteRequest(code, data, reply, option);
    EXPECT_NE(result, ERR_INVALID_STATE);
    EXPECT_NE(result, CHECK_PERMISSION_FAILED);
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0400 end.");
}

/**
 * @tc.name: OnRemoteRequest_0500
 * @tc.desc: OnRemoteRequest with a wrong interface token returns ERR_INVALID_STATE.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnRemoteRequest_0500, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0500 begin.");
    IPCSkeleton::SetCallingUid(FOUNDATION_UID);
    std::shared_ptr<InsightIntentCancelListenerStub> stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    uint32_t code = IInsightIntentCancelListener::ON_CANCELED;
    MessageParcel data;
    MessageParcel reply;
    MessageOption option;
    data.WriteInterfaceToken(u"ohos.AAFwk.WrongToken");
    int32_t result = stub->OnRemoteRequest(code, data, reply, option);
    EXPECT_EQ(result, ERR_INVALID_STATE);
    TAG_LOGD(AAFwkTag::TEST, "OnRemoteRequest_0500 end.");
}

/**
 * @tc.name: OnCanceledInner_0100
 * @tc.desc: OnCanceledInner deserializes the reason and forwards it to OnCanceled.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerStubTest, OnCanceledInner_0100, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnCanceledInner_0100 begin.");
    auto stub = std::make_shared<InsightIntentCancelListenerStubTestImpl>();
    MessageParcel data;
    MessageParcel reply;
    data.WriteInt32(static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED));
    int32_t result = stub->OnCanceledInner(data, reply);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_TRUE(stub->IsOnCanceledCalled());
    EXPECT_EQ(stub->GetLastReason(), static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED));
    TAG_LOGD(AAFwkTag::TEST, "OnCanceledInner_0100 end.");
}

// Hand-written remote-object double used by the proxy tests. SendRequest captures the
// marshalled payload (interface token + reason) and returns a configurable result, so
// the proxy's marshalling and forwarding can be verified without crossing a DSO
// boundary.
class MockRemoteObject : public IRemoteObject {
public:
    MockRemoteObject() : IRemoteObject(u"mock_cancel_listener_object") {}
    ~MockRemoteObject() override = default;

    int32_t GetObjectRefCount() override
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        sendRequestCount_++;
        lastCode_ = code;
        lastToken_ = data.ReadInterfaceToken();
        lastReason_ = data.ReadInt32();
        return sendRequestResult_;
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

    int sendRequestCount_ = 0;
    uint32_t lastCode_ = 0;
    int32_t sendRequestResult_ = ERR_OK;
    std::u16string lastToken_;
    int32_t lastReason_ = 0;
};

class InsightIntentCancelListenerProxyTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    sptr<MockRemoteObject> mockRemoteObject_ { nullptr };
    sptr<InsightIntentCancelListenerProxy> proxy_ { nullptr };
};

void InsightIntentCancelListenerProxyTest::SetUpTestCase(void)
{}

void InsightIntentCancelListenerProxyTest::TearDownTestCase(void)
{}

void InsightIntentCancelListenerProxyTest::SetUp()
{
    mockRemoteObject_ = new MockRemoteObject();
}

void InsightIntentCancelListenerProxyTest::TearDown()
{
    mockRemoteObject_ = nullptr;
    proxy_ = nullptr;
}

/**
 * @tc.name: OnCanceled_0100
 * @tc.desc: OnCanceled with a null remote object is a no-op (no crash).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerProxyTest, OnCanceled_0100, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0100 begin.");
    sptr<IRemoteObject> nullObject = nullptr;
    proxy_ = new InsightIntentCancelListenerProxy(nullObject);
    EXPECT_NO_FATAL_FAILURE(proxy_->OnCanceled(static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED)));
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0100 end.");
}

/**
 * @tc.name: OnCanceled_0200
 * @tc.desc: OnCanceled marshals the interface token and reason and forwards them via SendRequest.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerProxyTest, OnCanceled_0200, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0200 begin.");
    proxy_ = new InsightIntentCancelListenerProxy(mockRemoteObject_);
    mockRemoteObject_->sendRequestResult_ = ERR_OK;
    proxy_->OnCanceled(static_cast<int32_t>(InsightIntentCancelReason::SYSTEM));
    EXPECT_EQ(mockRemoteObject_->sendRequestCount_, 1);
    EXPECT_EQ(mockRemoteObject_->lastCode_, static_cast<uint32_t>(IInsightIntentCancelListener::ON_CANCELED));
    EXPECT_EQ(mockRemoteObject_->lastToken_, IInsightIntentCancelListener::GetDescriptor());
    EXPECT_EQ(mockRemoteObject_->lastReason_, static_cast<int32_t>(InsightIntentCancelReason::SYSTEM));
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0200 end.");
}

/**
 * @tc.name: OnCanceled_0300
 * @tc.desc: OnCanceled tolerates a SendRequest failure without crashing.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentCancelListenerProxyTest, OnCanceled_0300, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0300 begin.");
    proxy_ = new InsightIntentCancelListenerProxy(mockRemoteObject_);
    mockRemoteObject_->sendRequestResult_ = -1;  // simulate an IPC failure
    EXPECT_NO_FATAL_FAILURE(proxy_->OnCanceled(static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED)));
    EXPECT_EQ(mockRemoteObject_->sendRequestCount_, 1);
    EXPECT_EQ(mockRemoteObject_->lastCode_, static_cast<uint32_t>(IInsightIntentCancelListener::ON_CANCELED));
    TAG_LOGD(AAFwkTag::TEST, "OnCanceled_0300 end.");
}
} // namespace AAFwk
} // namespace OHOS