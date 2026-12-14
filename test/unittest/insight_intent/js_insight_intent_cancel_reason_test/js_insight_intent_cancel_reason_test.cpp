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

#include "hilog_tag_wrapper.h"
#include "js_insight_intent.h"
#include "js_runtime_lite.h"
#include "js_runtime_utils.h"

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

class JsInsightIntentCancelReasonTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

static napi_env env_ = nullptr;

void JsInsightIntentCancelReasonTest::SetUpTestCase()
{
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::Runtime::Options options;
    (void)JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    if (jsEnv != nullptr) {
        env_ = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    }
}

void JsInsightIntentCancelReasonTest::TearDownTestCase() {}

void JsInsightIntentCancelReasonTest::SetUp() {}

void JsInsightIntentCancelReasonTest::TearDown() {}

/**
 * @tc.name: JsInsightIntentCancelReason_CancelReasonInit_0100
 * @tc.desc: CancelReasonInit exports a two-valued enum object whose values are
 *           aligned with AAFwk::InsightIntentCancelReason (0/1).
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancelReasonTest, JsInsightIntentCancelReason_CancelReasonInit_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value objValue = CancelReasonInit(env_);
    ASSERT_NE(objValue, nullptr);

    napi_value userCancelled = nullptr;
    napi_value system = nullptr;
    ASSERT_EQ(napi_get_named_property(env_, objValue, "USER_CANCELLED", &userCancelled), napi_ok);
    ASSERT_EQ(napi_get_named_property(env_, objValue, "SYSTEM", &system), napi_ok);

    int32_t userVal = -1;
    int32_t systemVal = -1;
    ASSERT_EQ(napi_get_value_int32(env_, userCancelled, &userVal), napi_ok);
    ASSERT_EQ(napi_get_value_int32(env_, system, &systemVal), napi_ok);

    EXPECT_EQ(userVal, REASON_USER_CANCELLED);
    EXPECT_EQ(systemVal, REASON_SYSTEM);
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancelReason_JsInsightIntentInit_0200
 * @tc.desc: JsInsightIntentInit exports all four enum objects on the given
 *           object, including CancelReason with USER_CANCELLED == 0.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancelReasonTest, JsInsightIntentCancelReason_JsInsightIntentInit_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value exportObj = nullptr;
    ASSERT_EQ(napi_create_object(env_, &exportObj), napi_ok);
    ASSERT_NE(JsInsightIntentInit(env_, exportObj), nullptr);

    napi_value executeMode = nullptr;
    napi_value returnMode = nullptr;
    napi_value queryType = nullptr;
    napi_value cancelReason = nullptr;
    ASSERT_EQ(napi_get_named_property(env_, exportObj, "ExecuteMode", &executeMode), napi_ok);
    ASSERT_EQ(napi_get_named_property(env_, exportObj, "ReturnMode", &returnMode), napi_ok);
    ASSERT_EQ(napi_get_named_property(env_, exportObj, "QueryType", &queryType), napi_ok);
    ASSERT_EQ(napi_get_named_property(env_, exportObj, "CancelReason", &cancelReason), napi_ok);
    EXPECT_NE(executeMode, nullptr);
    EXPECT_NE(returnMode, nullptr);
    EXPECT_NE(queryType, nullptr);
    EXPECT_NE(cancelReason, nullptr);

    napi_value userCancelled = nullptr;
    ASSERT_EQ(napi_get_named_property(env_, cancelReason, "USER_CANCELLED", &userCancelled), napi_ok);
    int32_t userVal = -1;
    ASSERT_EQ(napi_get_value_int32(env_, userCancelled, &userVal), napi_ok);
    EXPECT_EQ(userVal, REASON_USER_CANCELLED);
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancelReason_CancelReasonInit_NullEnv_0300
 * @tc.desc: CancelReasonInit guards a null env and returns null instead of
 *           crashing.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancelReasonTest, JsInsightIntentCancelReason_CancelReasonInit_NullEnv_0300, TestSize.Level1)
{
    EXPECT_EQ(CancelReasonInit(nullptr), nullptr);
    EXPECT_EQ(JsInsightIntentInit(nullptr, nullptr), nullptr);
}
} // namespace AbilityRuntime
} // namespace OHOS