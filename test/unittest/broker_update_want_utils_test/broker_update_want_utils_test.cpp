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

#include "mock_permission_verification.h"
#define private public
#define protected public
#include "utils/broker_update_want_utils.h"
#undef private
#undef protected
#include "errors.h"
#include "ipc_object_stub.h"

using namespace testing;
using namespace testing::ext;
namespace OHOS {
namespace AAFwk {
namespace {
constexpr const char* PENDING_WANT_PARAM_KEY = "ohos.anco.param.pendingWant";
constexpr int32_t TEST_USER_ID = 100;

sptr<IRemoteObject> MakeRemoteObject()
{
    return sptr<IRemoteObject>(new (std::nothrow) IPCObjectStub(u"pending.want.test"));
}

void AddPendingWantParam(Want &want)
{
    want.SetParam(PENDING_WANT_PARAM_KEY, MakeRemoteObject());
}
}  // namespace

class BrokerUpdateWantUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
};

void BrokerUpdateWantUtilsTest::SetUpTestCase() {}

void BrokerUpdateWantUtilsTest::TearDownTestCase() {}

void BrokerUpdateWantUtilsTest::SetUp()
{
    MyFlag::judgeCallerAllowedSystemApiRet = false;
}

void BrokerUpdateWantUtilsTest::TearDown()
{
    MyFlag::judgeCallerAllowedSystemApiRet = true;
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_RemoveRemoteObjectParams_0001
 * @tc.desc: RemoveRemoteObjectParams removes only RemoteObject-typed params.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, RemoveRemoteObjectParams_0001, TestSize.Level1)
{
    Want want;
    want.SetParam("normalParam", std::string("value"));
    AddPendingWantParam(want);
    want.SetParam("ohos.anco.param.callerSignInfo", std::string("sign"));

    BrokerUpdateWantUtils::RemoveRemoteObjectParams(want);
    EXPECT_FALSE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
    EXPECT_TRUE(want.HasParameter("ohos.anco.param.callerSignInfo"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0001
 * @tc.desc: Trusted caller (SA/shell/system app), for-result request, adapter so not
 *           deployed in the UT environment: the RemoteObject params are NEVER removed
 *           regardless of the broker so result.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0001, TestSize.Level1)
{
    MyFlag::judgeCallerAllowedSystemApiRet = true;
    Want want;
    AddPendingWantParam(want);

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, true, TEST_USER_ID);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0002
 * @tc.desc: Third-party for-result want without any RemoteObject param: params untouched.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0002, TestSize.Level1)
{
    Want want;
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, true, TEST_USER_ID);
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0003
 * @tc.desc: Non-for-result entry (whitelist flag not set) with a RemoteObject param and the
 *           client-stampable PARAM_RESV_FOR_RESULT want param present: untouched - the flag
 *           is an IPC-entry identity and cannot be forged by any want param.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0003, TestSize.Level1)
{
    Want want;
    AddPendingWantParam(want);
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, false, TEST_USER_ID);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0004
 * @tc.desc: Third-party for-result want with a RemoteObject param, broker adapter so not
 *           deployed in the UT environment: fail-closed strip (dlopen miss = miss).
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0004, TestSize.Level1)
{
    Want want;
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, true, TEST_USER_ID);
    EXPECT_FALSE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0005
 * @tc.desc: openLink-originated start (callback registered so the want carries the stamped
 *           PARAM_RESV_FOR_RESULT and a RemoteObject param, but the request enters via the
 *           openLink IPC entry - whitelist flag not set): untouched.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0005, TestSize.Level1)
{
    Want want;
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, false, TEST_USER_ID);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0006
 * @tc.desc: OpenAtomicService-with-result (JUMP screen mode plus the stamped
 *           PARAM_RESV_FOR_RESULT and a RemoteObject param, entering via the
 *           OpenAtomicService IPC entry - whitelist flag not set): untouched.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0006, TestSize.Level1)
{
    Want want;
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    want.SetParam(SCREEN_MODE_KEY, static_cast<int32_t>(ScreenMode::JUMP_SCREEN_MODE));
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, false, TEST_USER_ID);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}
}  // namespace AAFwk
}  // namespace OHOS
