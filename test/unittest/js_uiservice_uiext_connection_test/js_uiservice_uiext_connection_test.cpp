/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
#include "ability_business_error.h"
#include "ui_extension_servicehost_stub_impl.h"
#define private public
#include "js_uiservice_uiext_connection.h"
#undef private
#include "js_runtime_lite.h"
#include "js_runtime_utils.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace AbilityRuntime {
class JsUiserviceUiextConnectionTest : public testing::Test {
public:
    void SetUp();
    void TearDown();
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
};

void JsUiserviceUiextConnectionTest::SetUpTestCase(void)
{}
void JsUiserviceUiextConnectionTest::TearDownTestCase(void)
{}
void JsUiserviceUiextConnectionTest::SetUp()
{}
void JsUiserviceUiextConnectionTest::TearDown()
{}

/**
 * @tc.number: HandleOnAbilityConnectDone_0100
 * @tc.desc: HandleOnAbilityConnectDone
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, HandleOnAbilityConnectDone_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    AppExecFwk::ElementName element;
    sptr<IRemoteObject> remoteObject;
    int resultCode = 0;
    connection->HandleOnAbilityConnectDone(element, remoteObject, resultCode);
    EXPECT_EQ(connection->napiAsyncTask_, nullptr);
}

/**
 * @tc.number: HandleOnAbilityDisconnectDone_0100
 * @tc.desc: HandleOnAbilityDisconnectDone
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, HandleOnAbilityDisconnectDone_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    AppExecFwk::ElementName element;
    int resultCode = 0;
    connection->HandleOnAbilityDisconnectDone(element, resultCode);
    EXPECT_EQ(connection->serviceProxyObject_, nullptr);
}

/**
 * @tc.number: ResolveDuplicatedPendingTask_0100
 * @tc.desc: ResolveDuplicatedPendingTask
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, ResolveDuplicatedPendingTask_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    napi_value proxy = nullptr;
    connection->ResolveDuplicatedPendingTask(env, proxy);
    EXPECT_EQ(connection->duplicatedPendingTaskList_.size(), 0);
}

/**
 * @tc.number: RejectDuplicatedPendingTask_0100
 * @tc.desc: RejectDuplicatedPendingTask
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, RejectDuplicatedPendingTask_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    napi_value error = nullptr;
    connection->RejectDuplicatedPendingTask(env, error);
    EXPECT_EQ(connection->duplicatedPendingTaskList_.size(), 0);
}

/**
 * @tc.number: SetProxyObject_0100
 * @tc.desc: SetProxyObject
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, SetProxyObject_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    napi_value proxy = nullptr;
    connection->SetProxyObject(proxy);
    EXPECT_EQ(connection->serviceProxyObject_, nullptr);
}

/**
 * @tc.number: GetProxyObject_0100
 * @tc.desc: GetProxyObject
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, GetProxyObject_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    EXPECT_EQ(connection->GetProxyObject(), nullptr);
}

/**
 * @tc.number: OnSendData_0100
 * @tc.desc: OnSendData
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, OnSendData_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    OHOS::AAFwk::WantParams data;
    EXPECT_EQ(connection->OnSendData(data), ERR_OK);
}

/**
 * @tc.number: OnSendData_0200
 * @tc.desc: OnSendData decrements count back when scheduling task failed
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, OnSendData_0200, TestSize.Level1)
{
    napi_env env = nullptr;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    OHOS::AAFwk::WantParams data;
    EXPECT_EQ(connection->OnSendData(data), ERR_OK);
    EXPECT_EQ(connection->OnSendData(data), ERR_OK);
    EXPECT_EQ(connection->pendingTaskCount_.load(), 0);
}

/**
 * @tc.number: OnSendData_0300
 * @tc.desc: OnSendData drops data when pending task count reaches limit
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, OnSendData_0300, TestSize.Level1)
{
    constexpr int32_t maxPendingTaskCount = 200;
    napi_env env = nullptr;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);
    connection->pendingTaskCount_.store(maxPendingTaskCount);

    OHOS::AAFwk::WantParams data;
    EXPECT_EQ(connection->OnSendData(data), static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_SERVICE_BUSY));
    EXPECT_EQ(connection->OnSendData(data), static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_SERVICE_BUSY));
    EXPECT_EQ(connection->pendingTaskCount_.load(), maxPendingTaskCount);
}

/**
 * @tc.number: OnSendData_0400
 * @tc.desc: OnSendData increments count when task is scheduled successfully
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, OnSendData_0400, TestSize.Level1)
{
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    ASSERT_EQ(JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv), napi_status::napi_ok);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    OHOS::AAFwk::WantParams data;
    EXPECT_EQ(connection->OnSendData(data), ERR_OK);
    EXPECT_EQ(connection->pendingTaskCount_.load(), 1);

    connection = nullptr;
    JsRuntimeLite::GetInstance().RemoveJsEnv(env);
}

/**
 * @tc.number: ScheduleWithResult_0100
 * @tc.desc: ScheduleWithResult returns false when env is null and true when task is scheduled
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, ScheduleWithResult_0100, TestSize.Level1)
{
    napi_ref callback = nullptr;
    std::unique_ptr<NapiAsyncTask::ExecuteCallback> execute = nullptr;
    std::unique_ptr<NapiAsyncTask::CompleteCallback> complete = nullptr;
    EXPECT_FALSE(NapiAsyncTask::ScheduleWithResult("ScheduleWithResultTest", nullptr,
        std::make_unique<NapiAsyncTask>(callback, std::move(execute), std::move(complete))));

    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    ASSERT_EQ(JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv), napi_status::napi_ok);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);
    napi_ref validCallback = nullptr;
    std::unique_ptr<NapiAsyncTask::ExecuteCallback> validExecute = nullptr;
    std::unique_ptr<NapiAsyncTask::CompleteCallback> validComplete = nullptr;
    EXPECT_TRUE(NapiAsyncTask::ScheduleWithResult("ScheduleWithResultTest", env,
        std::make_unique<NapiAsyncTask>(validCallback, std::move(validExecute), std::move(validComplete))));

    JsRuntimeLite::GetInstance().RemoveJsEnv(env);
}

/**
 * @tc.number: IsJsCallbackObjectEquals_0100
 * @tc.desc: IsJsCallbackObjectEquals
 * @tc.type: FUNC
 */
HWTEST_F(JsUiserviceUiextConnectionTest, IsJsCallbackObjectEquals_0100, TestSize.Level1)
{
    napi_env env;
    sptr<JSUIServiceUIExtConnection> connection = sptr<JSUIServiceUIExtConnection>::MakeSptr(env);
    EXPECT_NE(connection, nullptr);

    std::unique_ptr<NativeReference> callback;
    napi_value value = nullptr;
    EXPECT_TRUE(connection->IsJsCallbackObjectEquals(env, callback, value));
}
}  // namespace AAFwk
}  // namespace OHOS
