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
#include "ability_manager_interface.h"
#include "ability_runtime_error_util.h"
#include "iremote_stub.h"
#include "message_parcel.h"
#include "mock_system_ability_manager.h"
#include "string_ex.h"
#include "system_ability_definition.h"
#include "want_receiver_interface.h"
#include "want_sender_interface.h"
#include "want_sender_info.h"

#include "iservice_registry.h"
#include "want_agent_client.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t TEST_UID = 12345;
constexpr int32_t TEST_REQUEST_CODE = 7;
constexpr uint32_t TEST_FLAGS = 0x1000;
constexpr int32_t TEST_RESULT_CODE = 77;
constexpr int32_t TEST_SENDER_CODE = 99;
constexpr int32_t TEST_INVALID_SEND_RESULT = -1;
constexpr int32_t TEST_OPER_TYPE = 3;
constexpr int32_t TEST_NEGATIVE_TYPE = -3;
constexpr int32_t TEST_USER_ID = 100;
constexpr int32_t TEST_PENDING_UID = 1001;
constexpr int32_t TEST_PENDING_TYPE = 5;
constexpr int32_t TEST_PENDING_FIELD_COUNT = 5;
constexpr int32_t TEST_INITIAL_TYPE = 7;
constexpr int32_t TEST_FOUR_REQUESTS = 4;

class MockWantAgentRemote : public IRemoteObject {
public:
    MockWantAgentRemote() : IRemoteObject(u"mock_want_agent_remote") {}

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
        ++addDeathRecipientCount_;
        return addDeathResult_;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        ++removeDeathRecipientCount_;
        return removeDeathResult_;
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
    bool addDeathResult_ = true;
    bool removeDeathResult_ = true;
};

class MockWantSender : public IRemoteStub<IWantSender> {
public:
    MockWantSender() = default;
    ~MockWantSender() override = default;

    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &option) override
    {
        return NO_ERROR;
    }
};

class MockWantReceiver : public IRemoteStub<IWantReceiver> {
public:
    MockWantReceiver() = default;
    ~MockWantReceiver() override = default;

    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &option) override
    {
        return NO_ERROR;
    }

    void Send(const int32_t resultCode) override
    {
        lastResultCode_ = resultCode;
    }

    void PerformReceive(const Want &want, int resultCode, const std::string &data, const WantParams &extras,
        bool serialized, bool sticky, int sendingUser) override
    {
        lastResultCode_ = resultCode;
    }

    int32_t lastResultCode_ = 0;
};

class MockDeathRecipient : public IRemoteObject::DeathRecipient {
public:
    void OnRemoteDied(const wptr<IRemoteObject> &remote) override
    {
        ++diedCount_;
    }

    int32_t diedCount_ = 0;
};
} // namespace

class WantAgentClientTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    WantAgentClient &client_ = WantAgentClient::GetInstance();
    sptr<ISystemAbilityManager> savedSam_ = nullptr;
    sptr<AppExecFwk::MockSystemAbilityManager> mockSam_ = nullptr;
    sptr<MockWantAgentRemote> remote_ = nullptr;
    sptr<MockWantSender> sender_ = nullptr;
    sptr<MockWantReceiver> receiver_ = nullptr;
};

void WantAgentClientTest::SetUpTestCase()
{}

void WantAgentClientTest::TearDownTestCase()
{}

void WantAgentClientTest::SetUp()
{
    savedSam_ = SystemAbilityManagerClient::GetInstance().systemAbilityManager_;
    mockSam_ = new (std::nothrow) AppExecFwk::MockSystemAbilityManager();
    ASSERT_NE(mockSam_, nullptr);
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSam_;

    remote_ = new (std::nothrow) MockWantAgentRemote();
    ASSERT_NE(remote_, nullptr);
    sender_ = new (std::nothrow) MockWantSender();
    ASSERT_NE(sender_, nullptr);
    receiver_ = new (std::nothrow) MockWantReceiver();
    ASSERT_NE(receiver_, nullptr);

    client_.proxy_ = remote_;
    client_.deathRecipient_ = nullptr;
}

void WantAgentClientTest::TearDown()
{
    client_.proxy_ = nullptr;
    client_.deathRecipient_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = savedSam_;
}

WantSenderInfo MakeWantSenderInfo()
{
    WantSenderInfo info;
    info.type = 1;
    info.requestCode = TEST_REQUEST_CODE;
    info.flags = TEST_FLAGS;
    info.userId = TEST_USER_ID;
    info.appIndex = 0;
    info.bundleName = "com.test.wantagent";
    info.resultWho = "resultWho";
    return info;
}

SenderInfo MakeSenderInfo()
{
    SenderInfo info;
    info.code = TEST_SENDER_CODE;
    info.resolvedType = "text/plain";
    info.requiredPermission = "ohos.permission.TEST";
    info.operType = TEST_OPER_TYPE;
    info.uid = TEST_UID;
    return info;
}

/**
 * @tc.name: GetWantSender_NoAbilityManager_001
 * @tc.desc: GetWantSender returns SERVICE_BUSY when ability manager is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSender_NoAbilityManager_001, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    sptr<IWantSender> sender = nullptr;

    auto ret = client_.GetWantSender(MakeWantSenderInfo(), nullptr, sender);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(sender, nullptr);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetWantSender_WithCallerToken_002
 * @tc.desc: GetWantSender marshals the request with caller token and uid and returns the reply sender.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSender_WithCallerToken_002, TestSize.Level1)
{
    auto info = MakeWantSenderInfo();
    sptr<IRemoteObject> callerToken = receiver_->AsObject();
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_SENDER));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        std::unique_ptr<WantSenderInfo> received(data.ReadParcelable<WantSenderInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->bundleName, info.bundleName);
        EXPECT_EQ(received->requestCode, info.requestCode);
        EXPECT_EQ(received->flags, info.flags);
        EXPECT_EQ(received->userId, info.userId);
        EXPECT_TRUE(data.ReadBool());
        EXPECT_EQ(data.ReadRemoteObject(), callerToken);
        EXPECT_EQ(data.ReadInt32(), TEST_UID);
        reply.WriteRemoteObject(sender_->AsObject());
        return NO_ERROR;
    };
    sptr<IWantSender> wantSender = nullptr;

    auto ret = client_.GetWantSender(info, callerToken, wantSender, TEST_UID);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_NE(wantSender, nullptr);
    EXPECT_EQ(wantSender->AsObject(), sender_->AsObject());
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetWantSender_WithoutCallerToken_003
 * @tc.desc: GetWantSender writes a false caller-token flag when caller token is null.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSender_WithoutCallerToken_003, TestSize.Level1)
{
    auto info = MakeWantSenderInfo();
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        std::unique_ptr<WantSenderInfo> received(data.ReadParcelable<WantSenderInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_FALSE(data.ReadBool());
        EXPECT_EQ(data.ReadInt32(), -1);
        reply.WriteRemoteObject(sender_->AsObject());
        return NO_ERROR;
    };
    sptr<IWantSender> wantSender = nullptr;

    auto ret = client_.GetWantSender(info, nullptr, wantSender);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_NE(wantSender, nullptr);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetWantSender_SendFailure_004
 * @tc.desc: GetWantSender maps a remote request failure to INVALID_WANTAGENT.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSender_SendFailure_004, TestSize.Level1)
{
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;
    sptr<IWantSender> wantSender = nullptr;

    auto ret = client_.GetWantSender(MakeWantSenderInfo(), nullptr, wantSender);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(wantSender, nullptr);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendWantSender_InvalidParams_005
 * @tc.desc: SendWantSender rejects null sender before touching IPC.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_InvalidParams_005, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();

    auto ret = client_.SendWantSender(nullptr, senderInfo);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: SendWantSender_NoAbilityManager_006
 * @tc.desc: SendWantSender returns SERVICE_BUSY when ability manager is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_NoAbilityManager_006, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    auto senderInfo = MakeSenderInfo();

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: SendWantSender_Success_007
 * @tc.desc: SendWantSender forwards sender info and replaces it with the reply sender info.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_Success_007, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    SenderInfo replyInfo = MakeSenderInfo();
    replyInfo.code = TEST_RESULT_CODE;
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::SEND_PENDING_WANT_SENDER));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        std::unique_ptr<SenderInfo> received(data.ReadParcelable<SenderInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->code, TEST_SENDER_CODE);
        EXPECT_EQ(received->resolvedType, senderInfo.resolvedType);
        reply.WriteParcelable(&replyInfo);
        reply.WriteInt32(ERR_OK);
        return NO_ERROR;
    };

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(senderInfo.code, TEST_RESULT_CODE);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendWantSender_Canceled_008
 * @tc.desc: SendWantSender maps ERR_WANTAGENT_CANCELED from the reply to WANTAGENT_CANCELED.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_Canceled_008, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    SenderInfo replyInfo = MakeSenderInfo();
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteParcelable(&replyInfo);
        reply.WriteInt32(ERR_WANTAGENT_CANCELED);
        return NO_ERROR;
    };

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_WANTAGENT_CANCELED);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendWantSender_InvalidValue_009
 * @tc.desc: SendWantSender maps ERR_INVALID_VALUE from the reply to INVALID_WANTAGENT.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_InvalidValue_009, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    SenderInfo replyInfo = MakeSenderInfo();
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteParcelable(&replyInfo);
        reply.WriteInt32(ERR_INVALID_VALUE);
        return NO_ERROR;
    };

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendWantSender_MissingReply_010
 * @tc.desc: SendWantSender returns INNER_ERR when reply has no SenderInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_MissingReply_010, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    remote_->sendResult_ = NO_ERROR;

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, INNER_ERR);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendWantSender_RequestFailure_011
 * @tc.desc: SendWantSender maps a transport failure to SERVICE_TIMEOUT.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendWantSender_RequestFailure_011, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;

    auto ret = client_.SendWantSender(sender_, senderInfo);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendLocalWantSender_Success_012
 * @tc.desc: SendLocalWantSender forwards local sender info and returns reply result code.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendLocalWantSender_Success_012, TestSize.Level1)
{
    auto senderInfo = MakeSenderInfo();
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::SEND_LOCAL_PENDING_WANT_SENDER));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        std::unique_ptr<SenderInfo> received(data.ReadParcelable<SenderInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->resolvedType, senderInfo.resolvedType);
        reply.WriteInt32(ERR_OK);
        return NO_ERROR;
    };

    auto ret = client_.SendLocalWantSender(senderInfo);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendLocalWantSender_PermissionDenied_013
 * @tc.desc: SendLocalWantSender converts CHECK_PERMISSION_FAILED into NO_ACCESS_PERMISSION.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendLocalWantSender_PermissionDenied_013, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        reply.WriteInt32(CHECK_PERMISSION_FAILED);
        return NO_ERROR;
    };

    auto ret = client_.SendLocalWantSender(MakeSenderInfo());

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_NO_ACCESS_PERMISSION);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: SendLocalWantSender_RequestFailure_014
 * @tc.desc: SendLocalWantSender maps request failure to SERVICE_TIMEOUT.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, SendLocalWantSender_RequestFailure_014, TestSize.Level1)
{
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;

    auto ret = client_.SendLocalWantSender(MakeSenderInfo());

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: CancelWantSender_InvalidParams_015
 * @tc.desc: CancelWantSender rejects a null sender without IPC.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelWantSender_InvalidParams_015, TestSize.Level1)
{
    auto ret = client_.CancelWantSender(nullptr, TEST_FLAGS);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: CancelWantSender_Success_016
 * @tc.desc: CancelWantSender marshals sender and flags and returns ERR_OK.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelWantSender_Success_016, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::CANCEL_PENDING_WANT_SENDER));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        EXPECT_EQ(data.ReadUint32(), TEST_FLAGS);
        return NO_ERROR;
    };

    auto ret = client_.CancelWantSender(sender_, TEST_FLAGS);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: CancelWantSender_RequestFailure_017
 * @tc.desc: CancelWantSender returns SERVICE_BUSY when the remote request fails.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelWantSender_RequestFailure_017, TestSize.Level1)
{
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;

    auto ret = client_.CancelWantSender(sender_, TEST_FLAGS);

    EXPECT_EQ(ret, ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetPendingWantFields_Success_018
 * @tc.desc: Pending want query methods deserialize uid, user id, bundle name, code and type.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingWantFields_Success_018, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        switch (code) {
            case static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_UID):
                reply.WriteInt32(TEST_PENDING_UID);
                break;
            case static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_USERID):
                reply.WriteInt32(TEST_USER_ID);
                break;
            case static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_BUNDLENAME):
                reply.WriteString16(Str8ToStr16("com.test.bundle"));
                break;
            case static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_CODE):
                reply.WriteInt32(TEST_REQUEST_CODE);
                break;
            case static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_TYPE):
                reply.WriteInt32(TEST_PENDING_TYPE);
                break;
            default:
                break;
        }
        return NO_ERROR;
    };
    int32_t uid = 0;
    int32_t userId = 0;
    std::string bundleName;
    int32_t code = 0;
    int32_t type = 0;

    EXPECT_EQ(client_.GetPendingWantUid(sender_, uid), ERR_OK);
    EXPECT_EQ(client_.GetPendingWantUserId(sender_, userId), ERR_OK);
    EXPECT_EQ(client_.GetPendingWantBundleName(sender_, bundleName), ERR_OK);
    EXPECT_EQ(client_.GetPendingWantCode(sender_, code), ERR_OK);
    EXPECT_EQ(client_.GetPendingWantType(sender_, type), ERR_OK);

    EXPECT_EQ(uid, TEST_PENDING_UID);
    EXPECT_EQ(userId, TEST_USER_ID);
    EXPECT_EQ(bundleName, "com.test.bundle");
    EXPECT_EQ(code, TEST_REQUEST_CODE);
    EXPECT_EQ(type, TEST_PENDING_TYPE);
    EXPECT_EQ(remote_->sendCount_, TEST_PENDING_FIELD_COUNT);
}

/**
 * @tc.name: GetPendingWantFields_InvalidParams_019
 * @tc.desc: Pending want query methods reject null sender and null ability manager.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingWantFields_InvalidParams_019, TestSize.Level1)
{
    int32_t value = 0;
    std::string bundleName;

    EXPECT_EQ(client_.GetPendingWantUid(nullptr, value), ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(client_.GetPendingWantUserId(nullptr, value), INVALID_PARAMETERS_ERR);
    EXPECT_EQ(client_.GetPendingWantBundleName(nullptr, bundleName),
        ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(client_.GetPendingWantCode(nullptr, value), ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    EXPECT_EQ(client_.GetPendingWantType(nullptr, value), ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);

    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetPendingWantUid(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantUserId(sender_, value), ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(client_.GetPendingWantBundleName(sender_, bundleName),
        ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantCode(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantType(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetPendingWantFields_RequestFailures_020
 * @tc.desc: Pending want query methods map remote failures with their documented error codes.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingWantFields_RequestFailures_020, TestSize.Level1)
{
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;
    int32_t value = 0;
    std::string bundleName;

    EXPECT_EQ(client_.GetPendingWantUid(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantUserId(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantBundleName(sender_, bundleName),
        ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(client_.GetPendingWantCode(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);
    EXPECT_EQ(client_.GetPendingWantType(sender_, value), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);
    EXPECT_EQ(remote_->sendCount_, TEST_PENDING_FIELD_COUNT);
}

/**
 * @tc.name: GetPendingWantType_NegativeValue_021
 * @tc.desc: GetPendingWantType clamps a negative reply type to zero.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingWantType_NegativeValue_021, TestSize.Level1)
{
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &, MessageParcel &reply, MessageOption &) {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_TYPE));
        reply.WriteInt32(TEST_NEGATIVE_TYPE);
        return NO_ERROR;
    };
    int32_t type = TEST_INITIAL_TYPE;

    auto ret = client_.GetPendingWantType(sender_, type);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(type, 0);
}

/**
 * @tc.name: CancelListener_InvalidParams_022
 * @tc.desc: Cancel listener registration methods ignore null sender or receiver.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelListener_InvalidParams_022, TestSize.Level1)
{
    client_.RegisterCancelListener(nullptr, receiver_);
    client_.RegisterCancelListener(sender_, nullptr);
    client_.UnregisterCancelListener(nullptr, receiver_);
    client_.UnregisterCancelListener(sender_, nullptr);

    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: CancelListener_NoAbilityManager_023
 * @tc.desc: Cancel listener registration methods are no-ops when ability manager is unavailable.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelListener_NoAbilityManager_023, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;

    client_.RegisterCancelListener(sender_, receiver_);
    client_.UnregisterCancelListener(sender_, receiver_);

    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: CancelListener_RegisterAndUnregister_024
 * @tc.desc: Cancel listener methods send the expected IPC codes with sender and receiver objects.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CancelListener_RegisterAndUnregister_024, TestSize.Level1)
{
    std::vector<uint32_t> codes;
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        codes.emplace_back(code);
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        EXPECT_EQ(data.ReadRemoteObject(), receiver_->AsObject());
        return NO_ERROR;
    };

    client_.RegisterCancelListener(sender_, receiver_);
    client_.UnregisterCancelListener(sender_, receiver_);

    ASSERT_EQ(codes.size(), 2U);
    EXPECT_EQ(codes[0], static_cast<uint32_t>(AbilityManagerInterfaceCode::REGISTER_CANCEL_LISTENER));
    EXPECT_EQ(codes[1], static_cast<uint32_t>(AbilityManagerInterfaceCode::UNREGISTER_CANCEL_LISTENER));
}

/**
 * @tc.name: GetPendingRequestWant_InvalidParams_025
 * @tc.desc: GetPendingRequestWant rejects null target, null want, and missing ability manager.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingRequestWant_InvalidParams_025, TestSize.Level1)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();

    EXPECT_EQ(client_.GetPendingRequestWant(nullptr, want), ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    std::shared_ptr<Want> nullWant = nullptr;
    EXPECT_EQ(client_.GetPendingRequestWant(sender_, nullWant), INVALID_PARAMETERS_ERR);
    EXPECT_EQ(client_.GetPendingRequestWant(nullptr, nullWant), ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetPendingRequestWant(sender_, want), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetPendingRequestWant_FromProxy_InvalidParams_026
 * @tc.desc: GetPendingRequestWantFromProxy rejects null target, null want, and missing ability manager.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingRequestWant_FromProxy_InvalidParams_026, TestSize.Level1)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();

    EXPECT_EQ(client_.GetPendingRequestWantFromProxy(nullptr, want),
        ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_WANTAGENT);
    std::shared_ptr<Want> nullWant = nullptr;
    EXPECT_EQ(client_.GetPendingRequestWantFromProxy(sender_, nullWant), INVALID_PARAMETERS_ERR);
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetPendingRequestWantFromProxy(sender_, want),
        ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_BUSY);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetPendingRequestWant_Success_027
 * @tc.desc: GetPendingRequestWant round-trips want data through request and reply parcels.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingRequestWant_Success_027, TestSize.Level1)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();
    want->SetAction("action.in");
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_REQUEST_WANT));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        std::unique_ptr<Want> received(data.ReadParcelable<Want>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->GetAction(), "action.in");
        Want replyWant;
        replyWant.SetAction("action.out");
        reply.WriteParcelable(&replyWant);
        return NO_ERROR;
    };

    auto ret = client_.GetPendingRequestWant(sender_, want);

    EXPECT_EQ(ret, NO_ERROR);
    ASSERT_NE(want, nullptr);
    EXPECT_EQ(want->GetAction(), "action.out");
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetPendingRequestWant_FromProxy_Success_028
 * @tc.desc: GetPendingRequestWantFromProxy round-trips want data through request and reply parcels.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingRequestWant_FromProxy_Success_028, TestSize.Level1)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();
    want->SetAction("proxy.in");
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_REQUEST_WANT_FROM_PROXY));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        std::unique_ptr<Want> received(data.ReadParcelable<Want>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->GetAction(), "proxy.in");
        Want replyWant;
        replyWant.SetAction("proxy.out");
        reply.WriteParcelable(&replyWant);
        return NO_ERROR;
    };

    auto ret = client_.GetPendingRequestWantFromProxy(sender_, want);

    EXPECT_EQ(ret, NO_ERROR);
    ASSERT_NE(want, nullptr);
    EXPECT_EQ(want->GetAction(), "proxy.out");
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetPendingRequestWant_Errors_029
 * @tc.desc: GetPendingRequestWant variants map transport and missing-reply failures.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetPendingRequestWant_Errors_029, TestSize.Level1)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;
    EXPECT_EQ(client_.GetPendingRequestWant(sender_, want), ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);
    EXPECT_EQ(client_.GetPendingRequestWantFromProxy(sender_, want),
        ERR_ABILITY_RUNTIME_EXTERNAL_SERVICE_TIMEOUT);

    remote_->sendResult_ = NO_ERROR;
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        return NO_ERROR;
    };
    EXPECT_EQ(client_.GetPendingRequestWant(sender_, want),
        ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER);
    EXPECT_EQ(client_.GetPendingRequestWantFromProxy(sender_, want),
        ERR_ABILITY_RUNTIME_EXTERNAL_INVALID_PARAMETER);
    EXPECT_EQ(remote_->sendCount_, TEST_FOUR_REQUESTS);
}

/**
 * @tc.name: GetWantSenderInfo_InvalidParams_030
 * @tc.desc: GetWantSenderInfo rejects null target and null output info.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSenderInfo_InvalidParams_030, TestSize.Level1)
{
    std::shared_ptr<WantSenderInfo> info = std::make_shared<WantSenderInfo>();
    EXPECT_EQ(client_.GetWantSenderInfo(nullptr, info), INVALID_PARAMETERS_ERR);
    std::shared_ptr<WantSenderInfo> nullInfo = nullptr;
    EXPECT_EQ(client_.GetWantSenderInfo(sender_, nullInfo), INVALID_PARAMETERS_ERR);
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetWantSenderInfo(sender_, info), ABILITY_SERVICE_NOT_CONNECTED);
    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetWantSenderInfo_Success_031
 * @tc.desc: GetWantSenderInfo marshals target and info and returns the reply WantSenderInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSenderInfo_Success_031, TestSize.Level1)
{
    auto info = std::make_shared<WantSenderInfo>(MakeWantSenderInfo());
    info->bundleName = "request.bundle";
    WantSenderInfo replyInfo = MakeWantSenderInfo();
    replyInfo.bundleName = "reply.bundle";
    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::GET_PENDING_WANT_SENDER_INFO));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        std::unique_ptr<WantSenderInfo> received(data.ReadParcelable<WantSenderInfo>());
        EXPECT_NE(received, nullptr);
        if (received == nullptr) {
            return -1;
        }
        EXPECT_EQ(received->bundleName, "request.bundle");
        reply.WriteParcelable(&replyInfo);
        return NO_ERROR;
    };

    auto ret = client_.GetWantSenderInfo(sender_, info);

    EXPECT_EQ(ret, NO_ERROR);
    ASSERT_NE(info, nullptr);
    EXPECT_EQ(info->bundleName, "reply.bundle");
    EXPECT_EQ(remote_->sendCount_, 1);
}

/**
 * @tc.name: GetWantSenderInfo_Failures_032
 * @tc.desc: GetWantSenderInfo propagates transport failure and maps missing reply to INNER_ERR.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetWantSenderInfo_Failures_032, TestSize.Level1)
{
    auto info = std::make_shared<WantSenderInfo>(MakeWantSenderInfo());
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;
    EXPECT_EQ(client_.GetWantSenderInfo(sender_, info), TEST_INVALID_SEND_RESULT);

    remote_->sendResult_ = NO_ERROR;
    remote_->sendHandler_ = [&](uint32_t, MessageParcel &, MessageParcel &reply, MessageOption &) {
        return NO_ERROR;
    };
    EXPECT_EQ(client_.GetWantSenderInfo(sender_, info), INNER_ERR);
    EXPECT_EQ(remote_->sendCount_, 2);
}

/**
 * @tc.name: RegisterWantAgentHolder_ValidAndInvalid_033
 * @tc.desc: RegisterWantAgentHolder sends the target and tolerates null target or send failure.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, RegisterWantAgentHolder_ValidAndInvalid_033, TestSize.Level1)
{
    client_.RegisterWantAgentHolder(nullptr);
    EXPECT_EQ(remote_->sendCount_, 0);

    remote_->sendHandler_ = [&](uint32_t code, MessageParcel &data, MessageParcel &reply,
        MessageOption &) -> int32_t {
        EXPECT_EQ(code, static_cast<uint32_t>(AbilityManagerInterfaceCode::REGISTER_WANT_AGENT_HOLDER));
        EXPECT_EQ(data.ReadInterfaceToken(), IAbilityManager::GetDescriptor());
        EXPECT_EQ(data.ReadRemoteObject(), sender_->AsObject());
        return NO_ERROR;
    };
    client_.RegisterWantAgentHolder(sender_);
    EXPECT_EQ(remote_->sendCount_, 1);

    remote_->sendHandler_ = nullptr;
    remote_->sendResult_ = TEST_INVALID_SEND_RESULT;
    client_.RegisterWantAgentHolder(sender_);
    EXPECT_EQ(remote_->sendCount_, 2);
}

/**
 * @tc.name: RegisterWantAgentHolder_NoAbilityManager_034
 * @tc.desc: RegisterWantAgentHolder returns without sending when ability manager is null.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, RegisterWantAgentHolder_NoAbilityManager_034, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;

    client_.RegisterWantAgentHolder(sender_);

    EXPECT_EQ(remote_->sendCount_, 0);
}

/**
 * @tc.name: GetAbilityManager_ConnectAndCache_035
 * @tc.desc: GetAbilityManager connects once, registers death recipient and caches the proxy.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetAbilityManager_ConnectAndCache_035, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));

    auto first = client_.GetAbilityManager();
    auto second = client_.GetAbilityManager();

    EXPECT_EQ(first.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_EQ(second.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_NE(client_.deathRecipient_, nullptr);
    EXPECT_EQ(remote_->addDeathRecipientCount_, 1);
}

/**
 * @tc.name: GetAbilityManager_Failures_036
 * @tc.desc: GetAbilityManager returns null when samgr or system ability object is missing.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetAbilityManager_Failures_036, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;
    EXPECT_EQ(client_.GetAbilityManager(), nullptr);

    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSam_;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(sptr<IRemoteObject>()));
    EXPECT_EQ(client_.GetAbilityManager(), nullptr);
    EXPECT_EQ(client_.proxy_, nullptr);
}

/**
 * @tc.name: GetAbilityManager_DeathRecipientFailure_037
 * @tc.desc: GetAbilityManager still caches proxy when AddDeathRecipient fails.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, GetAbilityManager_DeathRecipientFailure_037, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    remote_->addDeathResult_ = false;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));

    auto proxy = client_.GetAbilityManager();

    EXPECT_EQ(proxy.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_EQ(client_.proxy_.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_EQ(remote_->addDeathRecipientCount_, 1);
}

/**
 * @tc.name: RemoveDeathRecipient_AllBranches_038
 * @tc.desc: RemoveDeathRecipient handles missing fields and clears only after successful removal.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, RemoveDeathRecipient_AllBranches_038, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    client_.deathRecipient_ = nullptr;
    client_.RemoveDeathRecipient();
    EXPECT_EQ(client_.proxy_, nullptr);

    client_.proxy_ = remote_;
    client_.deathRecipient_ = nullptr;
    client_.RemoveDeathRecipient();
    EXPECT_EQ(client_.proxy_.GetRefPtr(), remote_.GetRefPtr());

    sptr<MockDeathRecipient> recipient = new (std::nothrow) MockDeathRecipient();
    ASSERT_NE(recipient, nullptr);
    client_.deathRecipient_ = recipient;
    remote_->removeDeathResult_ = false;
    client_.RemoveDeathRecipient();
    EXPECT_EQ(client_.proxy_.GetRefPtr(), remote_.GetRefPtr());
    EXPECT_EQ(client_.deathRecipient_.GetRefPtr(), recipient.GetRefPtr());

    remote_->removeDeathResult_ = true;
    client_.RemoveDeathRecipient();
    EXPECT_EQ(client_.proxy_, nullptr);
    EXPECT_EQ(client_.deathRecipient_, nullptr);
    EXPECT_EQ(remote_->removeDeathRecipientCount_, 2);
}

/**
 * @tc.name: ResetProxy_AllBranches_039
 * @tc.desc: ResetProxy removes death recipient only for matching remote and always clears proxy.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, ResetProxy_AllBranches_039, TestSize.Level1)
{
    sptr<MockDeathRecipient> recipient = new (std::nothrow) MockDeathRecipient();
    ASSERT_NE(recipient, nullptr);
    client_.deathRecipient_ = recipient;
    client_.proxy_ = remote_;

    sptr<MockWantAgentRemote> otherRemote = new (std::nothrow) MockWantAgentRemote();
    ASSERT_NE(otherRemote, nullptr);
    wptr<IRemoteObject> otherRemoteWptr = otherRemote->AsObject();
    client_.ResetProxy(otherRemoteWptr);
    EXPECT_EQ(client_.proxy_, nullptr);
    EXPECT_EQ(remote_->removeDeathRecipientCount_, 0);

    client_.proxy_ = remote_;
    wptr<IRemoteObject> remoteWptr = remote_->AsObject();
    client_.ResetProxy(remoteWptr);
    EXPECT_EQ(client_.proxy_, nullptr);
    EXPECT_EQ(remote_->removeDeathRecipientCount_, 1);

    client_.proxy_ = nullptr;
    client_.ResetProxy(remoteWptr);
    EXPECT_EQ(remote_->removeDeathRecipientCount_, 1);
}

/**
 * @tc.name: CheckSenderAndReceiver_040
 * @tc.desc: CheckSenderAndRecevier validates both sender and receiver pointers.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, CheckSenderAndReceiver_040, TestSize.Level1)
{
    EXPECT_FALSE(client_.CheckSenderAndRecevier(nullptr, receiver_));
    EXPECT_FALSE(client_.CheckSenderAndRecevier(sender_, nullptr));
    EXPECT_FALSE(client_.CheckSenderAndRecevier(nullptr, nullptr));
    EXPECT_TRUE(client_.CheckSenderAndRecevier(sender_, receiver_));
}

/**
 * @tc.name: DeathRecipient_Callback_041
 * @tc.desc: WantAgentDeathRecipient forwards remote-death notification to client proxy reset.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(WantAgentClientTest, DeathRecipient_Callback_041, TestSize.Level1)
{
    client_.proxy_ = nullptr;
    EXPECT_CALL(*mockSam_, GetSystemAbility(ABILITY_MGR_SERVICE_ID))
        .WillOnce(Return(remote_->AsObject()));
    ASSERT_EQ(client_.GetAbilityManager().GetRefPtr(), remote_.GetRefPtr());
    ASSERT_NE(client_.deathRecipient_, nullptr);
    wptr<IRemoteObject> remoteWptr = remote_->AsObject();

    client_.deathRecipient_->OnRemoteDied(remoteWptr);

    EXPECT_EQ(client_.proxy_, nullptr);
    EXPECT_EQ(remote_->removeDeathRecipientCount_, 1);
}
} // namespace AAFwk
} // namespace OHOS
