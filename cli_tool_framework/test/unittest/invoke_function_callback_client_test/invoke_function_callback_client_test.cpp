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
#include <memory>
#include <optional>

#include "ability_manager_errors.h"
#include "array_wrapper.h"
#include "cli_error_code.h"
#include "insight_intent_execute_result.h"
#include "invoke_function_callback_client.h"
#include "invoke_session.h"
#include "string_wrapper.h"

using namespace testing::ext;

namespace OHOS {
namespace CliTool {
namespace {
constexpr int32_t APP_CODE_42 = 42;
}

class InvokeFunctionCallbackClientTest : public testing::Test {
protected:
    void SetUp() override
    {
        completed_ = std::make_shared<std::atomic<bool>>(false);
        callCount_ = 0;
        captured_.reset();
        client_ = std::make_shared<InvokeFunctionCallbackClient>(completed_,
            [this](const FunctionResultHolder &holder) {
                captured_ = holder;
                ++callCount_;
            });
    }

    AppExecFwk::InsightIntentExecuteResult BuildIntentResult(int32_t code,
        std::shared_ptr<AAFwk::WantParams> wantParam = nullptr)
    {
        AppExecFwk::InsightIntentExecuteResult result;
        result.code = code;
        result.result = wantParam;
        return result;
    }

    std::shared_ptr<std::atomic<bool>> completed_;
    std::shared_ptr<InvokeFunctionCallbackClient> client_;
    int32_t callCount_ = 0;
    std::optional<FunctionResultHolder> captured_;
};

/**
 * @tc.name: InvokeFunctionCallbackClient_Success_0100
 * @tc.desc: framework resultCode == 0 and app code == 0 -> success path.
 *           With a null input result, the reply is wrapped into a non-empty
 *           WantParams carrying only flags (no result/uris keys).
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_Success_0100, TestSize.Level1)
{
    client_->ProcessInsightIntentExecute(0, BuildIntentResult(0));
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    EXPECT_TRUE(captured_->result.success);
    EXPECT_EQ(captured_->result.errorCode, 0);
    EXPECT_EQ(captured_->innerError, 0);
    ASSERT_NE(captured_->result.data, nullptr);
    EXPECT_TRUE(captured_->result.data->HasParam("flags"));
    EXPECT_EQ(captured_->result.data->GetIntParam("flags", -1), 0);
    EXPECT_FALSE(captured_->result.data->HasParam("uris"));
    EXPECT_FALSE(captured_->result.data->HasParam("result"));
}

/**
 * @tc.name: InvokeFunctionCallbackClient_AppBusinessFailure_0200
 * @tc.desc: framework delivered ok (resultCode == 0) but app business code != 0:
 *           success=false (follows executeResult.code), errorCode surfaces the
 *           app-level code, innerError=0 (no framework reject).
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_AppBusinessFailure_0200,
    TestSize.Level1)
{
    client_->ProcessInsightIntentExecute(0, BuildIntentResult(APP_CODE_42));
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    EXPECT_FALSE(captured_->result.success);
    EXPECT_EQ(captured_->result.errorCode, APP_CODE_42);
    EXPECT_EQ(captured_->innerError, 0);
}

/**
 * @tc.name: InvokeFunctionCallbackClient_FrameworkFailure_0300
 * @tc.desc: framework resultCode != 0 -> innerError=EXECUTE_FAILED (promise
 *           reject path); success follows executeResult.code (==0 -> true),
 *           errorCode=0.
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_FrameworkFailure_0300,
    TestSize.Level1)
{
    client_->ProcessInsightIntentExecute(1, BuildIntentResult(0));
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    EXPECT_TRUE(captured_->result.success);
    EXPECT_EQ(captured_->innerError, ERR_FUNCTION_EXECUTE_FAILED);
    EXPECT_EQ(captured_->result.errorCode, 0);
}

/**
 * @tc.name: InvokeFunctionCallbackClient_ResultPassthrough_0400
 * @tc.desc: the input result is wrapped into a fresh WantParams: the original
 *           WantParams is nested under the "result" key (not pointer-shared),
 *           alongside the "flags" key.
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_ResultPassthrough_0400,
    TestSize.Level1)
{
    auto want = std::make_shared<AAFwk::WantParams>();
    want->SetParam("k", AAFwk::String::Box("v"));
    client_->ProcessInsightIntentExecute(0, BuildIntentResult(0, want));
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    ASSERT_NE(captured_->result.data, nullptr);
    EXPECT_NE(captured_->result.data.get(), want.get());
    EXPECT_TRUE(captured_->result.data->HasParam("flags"));
    EXPECT_TRUE(captured_->result.data->HasParam("result"));
    EXPECT_TRUE(captured_->result.data->GetWantParams("result") == *want);
    EXPECT_EQ(captured_->result.data->GetWantParams("result").GetStringParam("k"), "v");
}

/**
 * @tc.name: InvokeFunctionCallbackClient_AlreadyCompleted_0500
 * @tc.desc: when completed flag is already set (timeout/failure won first), the
 *           callback is NOT invoked.
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_AlreadyCompleted_0500,
    TestSize.Level1)
{
    completed_->store(true); // simulate timeout/failure settling first
    client_->ProcessInsightIntentExecute(0, BuildIntentResult(0));
    EXPECT_EQ(callCount_, 0);
}

/**
 * @tc.name: InvokeFunctionCallbackClient_OnlyOnce_0600
 * @tc.desc: a second invocation after the first settle yields (CAS guard).
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_OnlyOnce_0600, TestSize.Level1)
{
    client_->ProcessInsightIntentExecute(0, BuildIntentResult(0));
    client_->ProcessInsightIntentExecute(1, BuildIntentResult(0));
    EXPECT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    EXPECT_TRUE(captured_->result.success); // first winner's result is retained
}

/**
 * @tc.name: InvokeFunctionCallbackClient_NullCompleted_0700
 * @tc.desc: a null completed flag must not crash and must not invoke the callback.
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_NullCompleted_0700,
    TestSize.Level1)
{
    auto client = std::make_shared<InvokeFunctionCallbackClient>(nullptr,
        [](const FunctionResultHolder &) { FAIL(); });
    client->ProcessInsightIntentExecute(0, BuildIntentResult(0)); // no crash, no callback
    SUCCEED();
}

/**
 * @tc.name: InvokeFunctionCallbackClient_ResultWrapsFlagsAndUris_0800
 * @tc.desc: flags value and the uris string array are packed into the result
 *           WantParams alongside the nested result (full three-field wrap).
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_ResultWrapsFlagsAndUris_0800,
    TestSize.Level1)
{
    auto want = std::make_shared<AAFwk::WantParams>();
    AppExecFwk::InsightIntentExecuteResult intentResult;
    intentResult.code = 0;
    intentResult.flags = 7;
    intentResult.uris = { "uri1", "uri2" };
    intentResult.result = want;
    client_->ProcessInsightIntentExecute(0, intentResult);
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    ASSERT_NE(captured_->result.data, nullptr);
    EXPECT_EQ(captured_->result.data->GetIntParam("flags", -1), 7);
    EXPECT_TRUE(captured_->result.data->HasParam("result"));
    EXPECT_TRUE(captured_->result.data->GetWantParams("result") == *want);
    sptr<AAFwk::IInterface> urisVal = captured_->result.data->GetParam("uris");
    ASSERT_NE(urisVal, nullptr);
    auto *urisArr = AAFwk::IArray::Query(urisVal);
    ASSERT_NE(urisArr, nullptr);
    EXPECT_TRUE(AAFwk::Array::IsStringArray(urisArr));
    long len = 0;
    EXPECT_EQ(urisArr->GetLength(len), 0);
    EXPECT_EQ(len, 2);
}
/**
 * @tc.name: InvokeFunctionCallbackClient_Canceled_0900
 * @tc.desc: a framework cancellation (resultCode == AAFwk::INTENT_CANCELED) is
 *           reported distinctly: innerError becomes ERR_FUNCTION_EXECUTE_CANCELED
 *           instead of the generic ERR_FUNCTION_EXECUTE_FAILED.
 * @tc.type: FUNC
 */
HWTEST_F(InvokeFunctionCallbackClientTest, InvokeFunctionCallbackClient_Canceled_0900,
    TestSize.Level1)
{
    client_->ProcessInsightIntentExecute(AAFwk::INTENT_CANCELED, BuildIntentResult(0));
    ASSERT_EQ(callCount_, 1);
    ASSERT_TRUE(captured_.has_value());
    EXPECT_TRUE(captured_->result.success);
    EXPECT_EQ(captured_->result.errorCode, 0);
    EXPECT_EQ(captured_->innerError, ERR_FUNCTION_EXECUTE_CANCELED);
}

} // namespace CliTool
} // namespace OHOS
