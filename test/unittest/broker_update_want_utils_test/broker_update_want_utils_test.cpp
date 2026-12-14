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
constexpr int32_t FOR_RESULT_REQUEST_CODE = 1;
constexpr int32_t NON_FOR_RESULT_REQUEST_CODE = -1;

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
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE);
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

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE);
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0003
 * @tc.desc: Third-party non-for-result request (requestCode not positive): untouched
 *           (the keep/remove handling applies ONLY to startAbilityForResult requests;
 *           the client-stampable PARAM_RESV_FOR_RESULT want param is not the gate).
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0003, TestSize.Level1)
{
    Want want;
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, NON_FOR_RESULT_REQUEST_CODE);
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
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE);
    EXPECT_FALSE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0005
 * @tc.desc: Third-party request with a positive requestCode but without the
 *           framework-stamped PARAM_RESV_FOR_RESULT flag: untouched (dual gate:
 *           only the for-result API path reaches the broker so consult).
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0005, TestSize.Level1)
{
    Want want;
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0006
 * @tc.desc: openLink-originated start (isFromOpenLink, callback registered so a positive
 *           requestCode and PARAM_RESV_FOR_RESULT are both present): untouched - the
 *           consult applies ONLY to startAbilityForResult requests.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0006, TestSize.Level1)
{
    Want want;
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE, true);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}

/**
 * @tc.name: BrokerUpdateWantUtilsTest_ProcessBrokerPendingWant_0007
 * @tc.desc: OpenAtomicService-with-result (JUMP screen mode, the only writer, plus a
 *           positive requestCode and PARAM_RESV_FOR_RESULT): untouched - the consult
 *           applies ONLY to startAbilityForResult requests.
 * @tc.type: FUNC
 */
HWTEST_F(BrokerUpdateWantUtilsTest, ProcessBrokerPendingWant_0007, TestSize.Level1)
{
    Want want;
    want.SetParam(Want::PARAM_RESV_FOR_RESULT, true);
    want.SetParam(SCREEN_MODE_KEY, static_cast<int32_t>(ScreenMode::JUMP_SCREEN_MODE));
    AddPendingWantParam(want);
    want.SetParam("normalParam", std::string("value"));

    BrokerUpdateWantUtils::ProcessBrokerPendingWant(want, FOR_RESULT_REQUEST_CODE);
    EXPECT_TRUE(want.HasParameter(PENDING_WANT_PARAM_KEY));
    EXPECT_TRUE(want.HasParameter("normalParam"));
}
}  // namespace AAFwk
}  // namespace OHOS
