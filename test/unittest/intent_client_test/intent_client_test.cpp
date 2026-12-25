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
#include <gmock/gmock.h>

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ability_manager_errors.h"
#include "ability_manager_ipc_interface_code.h"
#include "function_call_execute_param.h"
#include "insight_intent_callback_interface.h"
#include "insight_intent_execute_param.h"
#include "insight_intent_execute_result.h"
#include "insight_intent_host_client.h"
#include "ipc_object_stub.h"
#include "long_wrapper.h"
#include "message_parcel.h"
#include "mock_system_ability_manager.h"
#include "remote_object_wrapper.h"
#include "string_ex.h"
#include "string_wrapper.h"
#include "system_ability_definition.h"
#include "want_params.h"
#include "want_params_wrapper.h"

#include "intent_client.h"
#include "iservice_registry.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t TEST_RECORD_ID = 1234;
constexpr int32_t TEST_INITIAL_RECORD_ID = 123;
constexpr int32_t TEST_PRESET_RECORD_ID = 99;
constexpr int32_t TEST_REPLY_ERROR = -1;
constexpr uint32_t EXECUTE_FUNCTION_CALL_CODE = 1146;
constexpr uint32_t PRE_REGISTER_RECORD_CODE = 6194;
constexpr uint32_t REMOVE_RECORD_CODE = 6196;
constexpr char CALLER_TOKEN_KEY[] = "ohos.insightIntent.callerToken";
constexpr char EXECUTE_RECORD_KEY[] = "ohos.insightIntent.executeRecordId";

class MockIntentRemote : public IRemoteObject {
public:
    MockIntentRemote() : IRemoteObject(u"mock_client_remote") {}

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
        return isProxy_;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        ++addDeathRecipientCount_;
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        ++removeDeathRecipientCount_;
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

    sptr<IRemoteObject> AsObject()
    {
        return this;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        return 0;
    }

    std::function<int32_t(uint32_t, MessageParcel &, MessageParcel &, MessageOption &)> sendHandler_;
    int32_t sendResult_ = NO_ERROR;
    int32_t sendCount_ = 0;
    uint32_t lastCode_ = 0;
    int32_t addDeathRecipientCount_ = 0;
    int32_t removeDeathRecipientCount_ = 0;
    bool isProxy_ = true;
};

class MockCallerToken : public IPCObjectStub {
public:
    MockCallerToken() : IPCObjectStub(u"mock_caller_token") {}
    ~MockCallerToken() override = default;

    sptr<IRemoteObject> AsObject()
    {
        return this;
    }

    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &option) override
    {
        return NO_ERROR;
    }
};

class TestIntentCallback : public AbilityRuntime::InsightIntentExecuteCallbackInterface {
public:
    virtual ~TestIntentCallback() = default;

    void ProcessInsightIntentExecute(int32_t resultCode, AppExecFwk::InsightIntentExecuteResult executeResult) override
    {
        ++callCount_;
        lastResultCode_ = resultCode;
        lastResult_ = executeResult;
    }

    int32_t callCount_ = 0;
    int32_t lastResultCode_ = 0;
    AppExecFwk::InsightIntentExecuteResult lastResult_;
};

void AddCallerTokenToWantParams(WantParams &wantParams, const sptr<IRemoteObject> &token)
{
    WantParams wrapper;
    wrapper.SetParam(AAFwk::VALUE_PROPERTY, AAFwk::RemoteObjectWrap::Box(token));
    wantParams.SetParam(CALLER_TOKEN_KEY, AAFwk::WantParamWrapper::Box(wrapper));
}
} // namespace

class IntentClientTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    IntentClient &client_ = IntentClient::GetInstance();
    sptr<ISystemAbilityManager> savedSam_ = nullptr;
    sptr<AppExecFwk::MockSystemAbilityManager> mockSam_ = nullptr;
    sptr<MockIntentRemote> remote_ = nullptr;
};

void IntentClientTest::SetUpTestCase()
{}

void IntentClientTest::TearDownTestCase()
{}

void IntentClientTest::SetUp()
{
    savedSam_ = SystemAbilityManagerClient::GetInstance().systemAbilityManager_;
    mockSam_ = new (std::nothrow) AppExecFwk::MockSystemAbilityManager();
    ASSERT_NE(mockSam_, nullptr);
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSam_;

    remote_ = new (std::nothrow) MockIntentRemote();
    ASSERT_NE(remote_, nullptr);
    client_.remoteObj_ = remote_;
    client_.deathRecipient_ = nullptr;
}

void IntentClientTest::TearDown()
{
    client_.remoteObj_ = nullptr;
    client_.deathRecipient_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = savedSam_;
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_NullCallback_001
 * @tc.desc: ExecuteIntentByFunctionCall rejects a null callback before touching IPC.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_NullCallback_001, TestSize.Level1)
{
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Insight";

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_NoRemote_002
 * @tc.desc: ExecuteIntentByFunctionCall returns NOT_CONNECTED when ability manager is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_NoRemote_002, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    auto callback = std::make_shared<TestIntentCallback>();
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Insight";
    param.callback = callback;

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(callback->callCount_, 0);
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_Success_003
 * @tc.desc: ExecuteIntentByFunctionCall forwards bundles, InsightIntent name, params and callback key over IPC.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_Success_003, TestSize.Level1)
{
    auto callback = std::make_shared<TestIntentCallback>();
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Run";
    param.wantParam.SetParam("city", String::Box("Shanghai"));
    param.callback = callback;
    auto hostClient = AbilityRuntime::InsightIntentHostClient::GetInstance();
    ASSERT_NE(hostClient, nullptr);
    uint64_t capturedKey = 0;
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &) {
        EXPECT_EQ(code, EXECUTE_FUNCTION_CALL_CODE);
        EXPECT_EQ(data.ReadInterfaceToken(), Str8ToStr16("ohos.aafwk.AbilityManager"));
        capturedKey = data.ReadUint64();
        EXPECT_GT(capturedKey, 0U);
        EXPECT_EQ(data.ReadRemoteObject(), hostClient->AsObject());
        std::unique_ptr<AppExecFwk::FunctionCallExecuteParam> received(
            data.ReadParcelable<AppExecFwk::FunctionCallExecuteParam>());
        EXPECT_NE(received, nullptr);
        if (received != nullptr) {
            EXPECT_EQ(received->bundleName, param.bundleName);
            EXPECT_EQ(received->intentName, param.intentName);
            EXPECT_EQ(received->intentId, 0);
            EXPECT_EQ(received->callerAbilityToken, nullptr);
            EXPECT_EQ(received->wantParam.GetStringParam("city"), "Shanghai");
        }
        reply.WriteInt32(ERR_OK);
        return NO_ERROR;
    };

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(remote_->sendCount_, 1);
    AppExecFwk::InsightIntentExecuteResult result;
    result.code = ERR_OK;
    hostClient->OnExecuteDone(capturedKey, ERR_OK, result);
    EXPECT_EQ(callback->callCount_, 1);
    EXPECT_EQ(callback->lastResultCode_, ERR_OK);
    EXPECT_EQ(callback->lastResult_.code, ERR_OK);
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_StripsSystemParams_004
 * @tc.desc: ExecuteIntentByFunctionCall moves caller token and execute record id into dedicated IPC fields.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_StripsSystemParams_004, TestSize.Level1)
{
    auto callback = std::make_shared<TestIntentCallback>();
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Run";
    param.callback = callback;
    auto hostClient = AbilityRuntime::InsightIntentHostClient::GetInstance();
    ASSERT_NE(hostClient, nullptr);
    sptr<MockCallerToken> callerToken = new (std::nothrow) MockCallerToken();
    ASSERT_NE(callerToken, nullptr);
    AddCallerTokenToWantParams(param.wantParam, callerToken->AsObject());
    param.wantParam.SetParam(EXECUTE_RECORD_KEY, Long::Box64(TEST_RECORD_ID));
    param.wantParam.SetParam("business", String::Box("value"));
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &data, MessageParcel &reply, MessageOption &) {
        EXPECT_EQ(data.ReadInterfaceToken(), Str8ToStr16("ohos.aafwk.AbilityManager"));
        EXPECT_GT(data.ReadUint64(), 0U);
        EXPECT_EQ(data.ReadRemoteObject(), hostClient->AsObject());
        std::unique_ptr<AppExecFwk::FunctionCallExecuteParam> received(
            data.ReadParcelable<AppExecFwk::FunctionCallExecuteParam>());
        EXPECT_NE(received, nullptr);
        if (received != nullptr) {
            EXPECT_EQ(received->intentId, TEST_RECORD_ID);
            EXPECT_EQ(received->callerAbilityToken, callerToken->AsObject());
            EXPECT_EQ(received->wantParam.GetStringParam("business"), "value");
            EXPECT_EQ(received->wantParam.GetParam(CALLER_TOKEN_KEY), nullptr);
            EXPECT_EQ(received->wantParam.GetParam(EXECUTE_RECORD_KEY), nullptr);
        }
        reply.WriteInt32(ERR_OK);
        return NO_ERROR;
    };

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, ERR_OK);
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_SendFailure_005
 * @tc.desc: ExecuteIntentByFunctionCall returns the transport error and drops the pending callback.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_SendFailure_005, TestSize.Level1)
{
    auto callback = std::make_shared<TestIntentCallback>();
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Run";
    param.callback = callback;
    remote_->sendResult_ = TEST_REPLY_ERROR;

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, TEST_REPLY_ERROR);
    EXPECT_EQ(remote_->sendCount_, 1);
    EXPECT_EQ(callback->callCount_, 0);
}

/**
 * @tc.name: ExecuteIntentByFunctionCall_RemoteError_006
 * @tc.desc: ExecuteIntentByFunctionCall returns the remote result code from the reply parcel.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ExecuteIntentByFunctionCall_RemoteError_006, TestSize.Level1)
{
    auto callback = std::make_shared<TestIntentCallback>();
    ExecuteIntentParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "com.test.bundle.Run";
    param.callback = callback;
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteInt32(CHECK_PERMISSION_FAILED);
        return NO_ERROR;
    };

    auto ret = client_.ExecuteIntentByFunctionCall(param);

    EXPECT_EQ(ret, CHECK_PERMISSION_FAILED);
}

/**
 * @tc.name: RemoveIntentRecord_NoRemote_007
 * @tc.desc: RemoveIntentRecord returns NOT_CONNECTED when ability manager is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, RemoveIntentRecord_NoRemote_007, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;

    auto ret = client_.RemoveIntentRecord(TEST_RECORD_ID);

    EXPECT_EQ(ret, ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: RemoveIntentRecord_Success_008
 * @tc.desc: RemoveIntentRecord marshals the record id and returns the remote result code.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, RemoveIntentRecord_Success_008, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &) {
        EXPECT_EQ(code, REMOVE_RECORD_CODE);
        EXPECT_EQ(data.ReadInterfaceToken(), Str8ToStr16("ohos.aafwk.AbilityManager"));
        EXPECT_EQ(data.ReadInt32(), TEST_RECORD_ID);
        reply.WriteInt32(ERR_OK);
        return NO_ERROR;
    };

    auto ret = client_.RemoveIntentRecord(TEST_RECORD_ID);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: RemoveIntentRecord_Errors_009
 * @tc.desc: RemoveIntentRecord propagates transport and remote failure codes.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, RemoveIntentRecord_Errors_009, TestSize.Level1)
{
    remote_->sendResult_ = TEST_REPLY_ERROR;
    EXPECT_EQ(client_.RemoveIntentRecord(TEST_RECORD_ID), TEST_REPLY_ERROR);

    remote_->sendResult_ = NO_ERROR;
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteInt32(ERR_INVALID_VALUE);
        return NO_ERROR;
    };
    EXPECT_EQ(client_.RemoveIntentRecord(TEST_RECORD_ID), ERR_INVALID_VALUE);
    EXPECT_EQ(remote_->sendCount_, 2);
}

/**
 * @tc.name: PreRegisterIntentRecord_NoRemote_010
 * @tc.desc: PreRegisterIntentRecord resets the record id and returns NOT_CONNECTED when service is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, PreRegisterIntentRecord_NoRemote_010, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    int32_t intentId = TEST_INITIAL_RECORD_ID;

    auto ret = client_.PreRegisterIntentRecord("com.test.bundle", "Run", intentId);

    EXPECT_EQ(ret, ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(intentId, 0);
}

/**
 * @tc.name: PreRegisterIntentRecord_Success_011
 * @tc.desc: PreRegisterIntentRecord marshals names and reads result and record id from reply.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, PreRegisterIntentRecord_Success_011, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &) {
        EXPECT_EQ(code, PRE_REGISTER_RECORD_CODE);
        EXPECT_EQ(data.ReadInterfaceToken(), Str8ToStr16("ohos.aafwk.AbilityManager"));
        EXPECT_EQ(data.ReadString(), "com.test.bundle");
        EXPECT_EQ(data.ReadString(), "Run");
        reply.WriteInt32(ERR_OK);
        reply.WriteInt32(TEST_RECORD_ID);
        return NO_ERROR;
    };
    int32_t intentId = 0;

    auto ret = client_.PreRegisterIntentRecord("com.test.bundle", "Run", intentId);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(intentId, TEST_RECORD_ID);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: PreRegisterIntentRecord_Errors_012
 * @tc.desc: PreRegisterIntentRecord propagates transport and reply failures while returning reply record id.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, PreRegisterIntentRecord_Errors_012, TestSize.Level1)
{
    int32_t intentId = TEST_PRESET_RECORD_ID;
    remote_->sendResult_ = TEST_REPLY_ERROR;
    EXPECT_EQ(client_.PreRegisterIntentRecord("com.test.bundle", "Run", intentId), TEST_REPLY_ERROR);
    EXPECT_EQ(intentId, 0);

    remote_->sendResult_ = NO_ERROR;
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteInt32(CHECK_PERMISSION_FAILED);
        reply.WriteInt32(TEST_RECORD_ID);
        return NO_ERROR;
    };
    EXPECT_EQ(client_.PreRegisterIntentRecord("com.test.bundle", "Run", intentId), CHECK_PERMISSION_FAILED);
    EXPECT_EQ(intentId, TEST_RECORD_ID);
    EXPECT_EQ(remote_->sendCount_, 2);
}

/**
 * @tc.name: GetAbilityManagerRemote_ConnectAndCache_013
 * @tc.desc: GetAbilityManagerRemote caches the proxy and registers a death recipient for proxy objects.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, GetAbilityManagerRemote_ConnectAndCache_013, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));

    auto first = client_.GetAbilityManagerRemote();
    auto second = client_.GetAbilityManagerRemote();

    EXPECT_EQ(first.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_EQ(second.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_NE(client_.deathRecipient_, nullptr);
    EXPECT_EQ(remote_->addDeathRecipientCount_, 1);
}

/**
 * @tc.name: GetAbilityManagerRemote_NonProxy_014
 * @tc.desc: GetAbilityManagerRemote skips death-recipient registration for a non-proxy remote object.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, GetAbilityManagerRemote_NonProxy_014, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    remote_->isProxy_ = false;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));

    auto proxy = client_.GetAbilityManagerRemote();

    EXPECT_EQ(proxy.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_NE(client_.deathRecipient_, nullptr);
    EXPECT_EQ(remote_->addDeathRecipientCount_, 0);
}

/**
 * @tc.name: GetAbilityManagerRemote_Missing_015
 * @tc.desc: GetAbilityManagerRemote returns null when samgr or the ability manager is missing.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, GetAbilityManagerRemote_Missing_015, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetAbilityManagerRemote(), nullptr);

    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSam_;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(sptr<IRemoteObject>()));
    EXPECT_EQ(client_.GetAbilityManagerRemote(), nullptr);
    EXPECT_EQ(client_.remoteObj_, nullptr);
}

/**
 * @tc.name: ResetRemote_AllBranches_016
 * @tc.desc: ResetRemote clears only a matching remote and ignores a non-matching remote.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, ResetRemote_AllBranches_016, TestSize.Level1)
{
    sptr<MockIntentRemote> other = new (std::nothrow) MockIntentRemote();
    ASSERT_NE(other, nullptr);
    client_.remoteObj_ = remote_;
    wptr<IRemoteObject> otherWptr = other->AsObject();
    wptr<IRemoteObject> remoteWptr = remote_->AsObject();

    client_.ResetRemote(otherWptr);
    EXPECT_EQ(client_.remoteObj_.GetRefPtr(), remote_.GetRefPtr());

    client_.ResetRemote(remoteWptr);
    EXPECT_EQ(client_.remoteObj_, nullptr);
}

/**
 * @tc.name: DeathRecipient_OnRemoteDied_017
 * @tc.desc: DeathRecipient clears the cached remote when the matching remote dies.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, DeathRecipient_OnRemoteDied_017, TestSize.Level1)
{
    client_.remoteObj_ = nullptr;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));
    ASSERT_EQ(client_.GetAbilityManagerRemote().GetRefPtr(), remote_.GetRefPtr());
    ASSERT_NE(client_.deathRecipient_, nullptr);
    wptr<IRemoteObject> remoteWptr = remote_->AsObject();

    client_.deathRecipient_->OnRemoteDied(remoteWptr);

    EXPECT_EQ(client_.remoteObj_, nullptr);
}

/**
 * @tc.name: FunctionCallExecuteParam_RoundTrip_018
 * @tc.desc: FunctionCallExecuteParam marshals and unmarshals all fields including caller token.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, FunctionCallExecuteParam_RoundTrip_018, TestSize.Level1)
{
    sptr<MockCallerToken> callerToken = new (std::nothrow) MockCallerToken();
    ASSERT_NE(callerToken, nullptr);
    AppExecFwk::FunctionCallExecuteParam param;
    param.bundleName = "com.test.bundle";
    param.intentName = "Run";
    param.wantParam.SetParam("key", String::Box("value"));
    param.callerAbilityToken = callerToken->AsObject();
    param.intentId = TEST_RECORD_ID;
    MessageParcel parcel;

    ASSERT_TRUE(param.Marshalling(parcel));
    std::unique_ptr<AppExecFwk::FunctionCallExecuteParam> result(
        AppExecFwk::FunctionCallExecuteParam::Unmarshalling(parcel));

    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->bundleName, "com.test.bundle");
    EXPECT_EQ(result->intentName, "Run");
    EXPECT_EQ(result->wantParam.GetStringParam("key"), "value");
    EXPECT_EQ(result->callerAbilityToken, callerToken->AsObject());
    EXPECT_EQ(result->intentId, TEST_RECORD_ID);
}

/**
 * @tc.name: FunctionCallExecuteParam_EmptyFields_019
 * @tc.desc: FunctionCallExecuteParam round-trips empty strings and null caller token.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, FunctionCallExecuteParam_EmptyFields_019, TestSize.Level1)
{
    AppExecFwk::FunctionCallExecuteParam param;
    MessageParcel parcel;

    ASSERT_TRUE(param.Marshalling(parcel));
    std::unique_ptr<AppExecFwk::FunctionCallExecuteParam> result(
        AppExecFwk::FunctionCallExecuteParam::Unmarshalling(parcel));

    ASSERT_NE(result, nullptr);
    EXPECT_TRUE(result->bundleName.empty());
    EXPECT_TRUE(result->intentName.empty());
    EXPECT_EQ(result->callerAbilityToken, nullptr);
    EXPECT_EQ(result->intentId, 0);
}

/**
 * @tc.name: FunctionCallExecuteParam_UnmarshallingFailure_020
 * @tc.desc: FunctionCallExecuteParam::Unmarshalling returns nullptr for an incomplete parcel.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, FunctionCallExecuteParam_UnmarshallingFailure_020, TestSize.Level1)
{
    MessageParcel parcel;
    parcel.WriteString16(u"com.test.bundle");
    parcel.WriteString16(u"Run");
    parcel.WriteInt32(0);

    std::unique_ptr<AppExecFwk::FunctionCallExecuteParam> result(
        AppExecFwk::FunctionCallExecuteParam::Unmarshalling(parcel));

    EXPECT_EQ(result, nullptr);
}

/**
 * @tc.name: FunctionCallExecuteParam_ReadFromParcelFailure_021
 * @tc.desc: FunctionCallExecuteParam::ReadFromParcel returns false when the want params parcelable is missing.
 * @tc.type: FUNC
 * @require: issueI5OD2E
 */
HWTEST_F(IntentClientTest, FunctionCallExecuteParam_ReadFromParcelFailure_021, TestSize.Level1)
{
    MessageParcel parcel;
    parcel.WriteString16(u"com.test.bundle");
    parcel.WriteString16(u"Run");
    AppExecFwk::FunctionCallExecuteParam param;

    EXPECT_FALSE(param.ReadFromParcel(parcel));
}
} // namespace AAFwk
} // namespace OHOS
