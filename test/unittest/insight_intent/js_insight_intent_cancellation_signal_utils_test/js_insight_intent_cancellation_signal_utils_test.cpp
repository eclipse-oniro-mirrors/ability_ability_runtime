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
#include <cctype>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "hilog_tag_wrapper.h"
#include "js_insight_intent_cancellation_signal_utils.h"
#include "js_runtime_lite.h"
#include "js_runtime_utils.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr size_t UUID_LENGTH = 36;
constexpr size_t DASH_COUNT = 4;

bool IsLowerHex(char c)
{
    return std::isdigit(static_cast<unsigned char>(c)) ||
        (c >= 'a' && c <= 'f');
}
} // namespace

class JsInsightIntentCancellationSignalUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

static napi_env env_ = nullptr;

void JsInsightIntentCancellationSignalUtilsTest::SetUpTestCase()
{
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::Runtime::Options options;
    (void)JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    if (jsEnv != nullptr) {
        env_ = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    }
}

void JsInsightIntentCancellationSignalUtilsTest::TearDownTestCase() {}

void JsInsightIntentCancellationSignalUtilsTest::SetUp() {}

void JsInsightIntentCancellationSignalUtilsTest::TearDown() {}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GenerateSignalId_Format_0100
 * @tc.desc: GenerateSignalId returns a RFC 4122 version-4 UUID string: 36 chars,
 *           four dashes at fixed offsets, version nibble '4', variant nibble in
 *           [89ab], and lowercase hex elsewhere.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GenerateSignalId_Format_0100,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    for (int round = 0; round < 32; ++round) {
        std::string id = GenerateSignalId();
        ASSERT_EQ(id.length(), UUID_LENGTH);

        size_t dashCount = 0;
        for (size_t i = 0; i < id.length(); ++i) {
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                EXPECT_EQ(id[i], '-');
                ++dashCount;
                continue;
            }
            EXPECT_TRUE(IsLowerHex(id[i])) << "non-hex at " << i << " in " << id;
        }
        EXPECT_EQ(dashCount, DASH_COUNT);

        // RFC 4122 version nibble (13th hex digit, index 14) must be 4.
        EXPECT_EQ(id[14], '4');
        // Variant nibble (17th hex digit, index 19) must be 8/9/a/b.
        EXPECT_TRUE(id[19] == '8' || id[19] == '9' || id[19] == 'a' || id[19] == 'b') << id;
    }
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GenerateSignalId_Unique_0200
 * @tc.desc: a burst of generated signal ids are all distinct (no collision).
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GenerateSignalId_Unique_0200,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    constexpr int32_t count = 1000;
    std::set<std::string> seen;
    for (int32_t i = 0; i < count; ++i) {
        std::string id = GenerateSignalId();
        EXPECT_FALSE(id.empty());
        EXPECT_TRUE(seen.insert(id).second);
    }
    EXPECT_EQ(seen.size(), static_cast<size_t>(count));
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GenerateSignalId_CrossThread_0300
 * @tc.desc: concurrent generation across multiple threads (each with its own
 *           thread_local engine) yields no collisions.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GenerateSignalId_CrossThread_0300,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    constexpr int32_t threadCount = 4;
    constexpr int32_t perThread = 250;
    std::vector<std::thread> workers;
    std::vector<std::string> all;
    all.reserve(static_cast<size_t>(threadCount * perThread));
    std::mutex mutex;
    for (int32_t t = 0; t < threadCount; ++t) {
        workers.emplace_back([perThread, &mutex, &all]() {
            for (int32_t i = 0; i < perThread; ++i) {
                std::string id = GenerateSignalId();
                std::lock_guard<std::mutex> lock(mutex);
                all.emplace_back(std::move(id));
            }
        });
    }
    for (auto &worker : workers) {
        worker.join();
    }
    std::set<std::string> seen(all.begin(), all.end());
    EXPECT_EQ(seen.size(), all.size());
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_DataDefault_0400
 * @tc.desc: a default-constructed JsCancellationSignalData has an empty signalId
 *           and null flags.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_DataDefault_0400,
    TestSize.Level1)
{
    JsCancellationSignalData data;
    EXPECT_TRUE(data.signalId.empty());
    EXPECT_EQ(data.canceled, nullptr);
    EXPECT_EQ(data.bound, nullptr);
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_Null_0500
 * @tc.desc: GetCancellationSignalId rejects a null napi_value.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_Null_0500,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);
    std::string signalId = "sentinel";
    EXPECT_FALSE(GetCancellationSignalId(env_, nullptr, signalId));
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_UndefinedNull_0600
 * @tc.desc: GetCancellationSignalId rejects undefined and JS null inputs.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_UndefinedNull_0600,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value undefined = nullptr;
    ASSERT_EQ(napi_get_undefined(env_, &undefined), napi_ok);
    std::string signalId = "sentinel";
    EXPECT_FALSE(GetCancellationSignalId(env_, undefined, signalId));

    napi_value null = nullptr;
    ASSERT_EQ(napi_get_null(env_, &null), napi_ok);
    EXPECT_FALSE(GetCancellationSignalId(env_, null, signalId));
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_NonObject_0700
 * @tc.desc: GetCancellationSignalId rejects primitive values (number/string/boolean)
 *           that carry no wrapped native data.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_NonObject_0700,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);
    std::string signalId = "sentinel";

    napi_value numberValue = nullptr;
    ASSERT_EQ(napi_create_int32(env_, 42, &numberValue), napi_ok);
    EXPECT_FALSE(GetCancellationSignalId(env_, numberValue, signalId));

    napi_value stringValue = nullptr;
    ASSERT_EQ(napi_create_string_utf8(env_, "signal", NAPI_AUTO_LENGTH, &stringValue), napi_ok);
    EXPECT_FALSE(GetCancellationSignalId(env_, stringValue, signalId));

    napi_value boolValue = nullptr;
    ASSERT_EQ(napi_get_boolean(env_, true, &boolValue), napi_ok);
    EXPECT_FALSE(GetCancellationSignalId(env_, boolValue, signalId));
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_UnwrappedObject_0800
 * @tc.desc: GetCancellationSignalId rejects a plain JS object without wrapped
 *           JsCancellationSignalData.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_UnwrappedObject_0800,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value plainObject = nullptr;
    ASSERT_EQ(napi_create_object(env_, &plainObject), napi_ok);

    std::string signalId = "sentinel";
    EXPECT_FALSE(GetCancellationSignalId(env_, plainObject, signalId));
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_Valid_0900
 * @tc.desc: GetCancellationSignalId unwraps a wrapped JsCancellationSignalData and
 *           returns its signalId.
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_Valid_0900,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value object = nullptr;
    ASSERT_EQ(napi_create_object(env_, &object), napi_ok);

    auto *data = new (std::nothrow) JsCancellationSignalData();
    ASSERT_NE(data, nullptr);
    data->signalId = "sig-12345";
    data->canceled = std::make_shared<std::atomic<bool>>(false);
    data->bound = std::make_shared<std::atomic<bool>>(false);
    ASSERT_EQ(napi_wrap(env_, object, data, [](napi_env env, void* nativeData, void* hint) {}, nullptr, nullptr),
        napi_ok);

    std::string signalId;
    EXPECT_TRUE(GetCancellationSignalId(env_, object, signalId));
    EXPECT_EQ(signalId, "sig-12345");

    delete data;
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}

/**
 * @tc.name: JsInsightIntentCancellationSignalUtils_GetSignalId_EmptyId_1000
 * @tc.desc: a wrapped data with an empty signalId is still a valid signal and
 *           extracts as an empty string (not "no signal").
 * @tc.type: FUNC
 */
HWTEST_F(JsInsightIntentCancellationSignalUtilsTest, JsInsightIntentCancellationSignalUtils_GetSignalId_EmptyId_1000,
    TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "testcase begin");
    ASSERT_NE(env_, nullptr);

    napi_value object = nullptr;
    ASSERT_EQ(napi_create_object(env_, &object), napi_ok);

    auto *data = new (std::nothrow) JsCancellationSignalData();
    ASSERT_NE(data, nullptr);
    ASSERT_EQ(napi_wrap(env_, object, data, [](napi_env env, void* nativeData, void* hint) {}, nullptr, nullptr),
        napi_ok);

    std::string signalId = "sentinel";
    EXPECT_TRUE(GetCancellationSignalId(env_, object, signalId));
    EXPECT_TRUE(signalId.empty());

    delete data;
    TAG_LOGI(AAFwkTag::TEST, "testcase end");
}
} // namespace AbilityRuntime
} // namespace OHOS