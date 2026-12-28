/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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
#include <chrono>
#include <functional>
#include <thread>
#include <unistd.h>

#include "hilog_tag_wrapper.h"
#include "insight_intent_execute_callback_stub.h"
#include "insight_intent_execute_manager.h"
#include "insight_intent_execute_param.h"
#include "insight_intent_will_execute_callback_proxy.h"
#include "insight_intent_query_param.h"
#include "extract_insight_intent_profile.h"
#include "iremote_stub.h"
#include "mock_ability_token.h"
#include "string_wrapper.h"
#include "want.h"

using namespace testing;
using namespace testing::ext;

namespace {
constexpr uint64_t NON_EXIST_ID = 12345;
constexpr int32_t WAIT_APP_DIED_CLEANUP_MS = 300;

class InsightIntentExecuteCallbackStubMock : public OHOS::AAFwk::InsightIntentExecuteCallbackStub {
public:
    void OnExecuteDone(uint64_t key, int32_t resultCode,
        const OHOS::AppExecFwk::InsightIntentExecuteResult &executeResult) override
    {
        callbackCount.fetch_add(1);
        lastKey = key;
        lastResultCode = resultCode;
        lastInnerErr = executeResult.innerErr;
    }

    std::atomic<int32_t> callbackCount = 0;
    uint64_t lastKey = 0;
    int32_t lastResultCode = 0;
    int32_t lastInnerErr = 0;
};

class InsightIntentWillExecuteCallbackMock : public OHOS::IRemoteStub<OHOS::AAFwk::IInsightIntentWillExecuteCallback> {
public:
    void OnWillInsightIntentExecute(const OHOS::AppExecFwk::InsightIntentExecutionInfo &info) override
    {
        callbackCount++;
        lastInfo = info;
    }

    int32_t OnRemoteRequest(uint32_t code, OHOS::MessageParcel &data, OHOS::MessageParcel &reply,
        OHOS::MessageOption &option) override
    {
        if (code != OHOS::AAFwk::IInsightIntentWillExecuteCallback::ON_WILL_INSIGHT_INTENT_EXECUTE) {
            return -1;
        }
        data.ReadInterfaceToken();
        auto info = data.ReadParcelable<OHOS::AppExecFwk::InsightIntentExecutionInfo>();
        if (info == nullptr) {
            return OHOS::ERR_INVALID_VALUE;
        }
        OnWillInsightIntentExecute(*info);
        delete info;
        return OHOS::ERR_OK;
    }

    int32_t callbackCount = 0;
    OHOS::AppExecFwk::InsightIntentExecutionInfo lastInfo;
};

bool WaitUntil(const std::function<bool()> &predicate, int32_t timeoutMs)
{
    constexpr int32_t intervalMs = 10;
    int32_t elapsedMs = 0;
    while (elapsedMs < timeoutMs) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        elapsedMs += intervalMs;
    }
    return predicate();
}
}
namespace OHOS {
namespace AAFwk {
class InsightIntentExecuteManagerSecondTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void InsightIntentExecuteManagerSecondTest::SetUpTestCase(void)
{}

void InsightIntentExecuteManagerSecondTest::TearDownTestCase(void)
{}

void InsightIntentExecuteManagerSecondTest::SetUp()
{}

void InsightIntentExecuteManagerSecondTest::TearDown()
{}

/**
 * @tc.name: CheckAndUpdateParam_0100
 * @tc.desc: CheckAndUpdateParam_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateParam(
        key, callerToken, paramPtr, ExecuteParam{.callerBundleName = callerBundleName});
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateParam_0200
 * @tc.desc: CheckAndUpdateParam_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken;
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateParam(
        key, callerToken, paramPtr, ExecuteParam{.callerBundleName = callerBundleName});
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateParam_0300
 * @tc.desc: CheckAndUpdateParam_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> paramPtr = nullptr;
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateParam(
        key, callerToken, paramPtr, ExecuteParam{.callerBundleName = callerBundleName});
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateParam_0400
 * @tc.desc: CheckAndUpdateParam_0400
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateParam(
        key, callerToken, paramPtr, ExecuteParam{.callerBundleName = callerBundleName});
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateParam_0500
 * @tc.desc: Test CheckAndUpdateParam with ignoreAbilityName true
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = ""; // 空abilityName
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken = nullptr;
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    auto ret = manager->CheckAndUpdateParam(key, callerToken, paramPtr,
        ExecuteParam{.callerBundleName = callerBundleName, .ignoreAbilityName = true});
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateParam_0600
 * @tc.desc: Test CheckAndUpdateParam with valid param and callerToken
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateParam_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateParam(
        key, callerToken, paramPtr, ExecuteParam{.callerBundleName = callerBundleName});
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateWant_0100
 * @tc.desc: CheckAndUpdateWant_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateWant_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    auto executeMode = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    std::string callerBundleName = "test";
    int32_t userId = 100;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateWant(
        want, executeMode, userId, callerBundleName);
    EXPECT_NE(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateWant_0200
 * @tc.desc: CheckAndUpdateWant_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateWant_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    want.SetParam(AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_NAME, std::string("com.example.test"));
    auto executeMode = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    std::string callerBundleName = "test";
    int32_t userId = 100;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateWant(
        want, executeMode, userId, callerBundleName);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateWant_0300
 * @tc.desc: CheckAndUpdateWant_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateWant_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    want.SetParam(AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_NAME, std::string("com.example.test"));
    auto executeMode = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    std::string callerBundleName = "test";
    int32_t userId = 100;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->CheckAndUpdateWant(
        want, executeMode, userId, callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: ExecuteIntentDone_0100
 * @tc.desc: ExecuteIntentDone_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, ExecuteIntentDone_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    int32_t resultCode = 0;
    AppExecFwk::InsightIntentExecuteResult result;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->ExecuteIntentDone(
        intentId, resultCode, result);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: ExecuteIntentDone_0200
 * @tc.desc: ExecuteIntentDone_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, ExecuteIntentDone_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    int32_t resultCode = 0;
    AppExecFwk::InsightIntentExecuteResult result;
    std::string bundle = "com.bundle.test";
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->AddRecord(
        InsightIntentExecuteRecordParam{.key = key, .callerToken = callerToken, .bundleName = param.bundleName_,
            .execParam = ExecuteParam{.callerBundleName = callerBundleName}}, intentId);
    intentId = 1;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->ExecuteIntentDone(
        intentId, resultCode, result);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: ExecuteIntentDone_0300
 * @tc.desc: ExecuteIntentDone_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, ExecuteIntentDone_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    int32_t resultCode = 0;
    AppExecFwk::InsightIntentExecuteResult result;
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->records_[intentId] = nullptr;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->ExecuteIntentDone(
        intentId, resultCode, result);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: ExecuteIntentDone_0400
 * @tc.desc: ExecuteIntentDone_0400
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, ExecuteIntentDone_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    int32_t resultCode = 0;
    AppExecFwk::InsightIntentExecuteResult result;
    auto record = std::make_shared<InsightIntentExecuteRecord>();
    record->state = InsightIntentExecuteState::UNKNOWN;
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->records_[intentId] = record;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->ExecuteIntentDone(
        intentId, resultCode, result);
    EXPECT_EQ(ret, ERR_INVALID_OPERATION);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetCallerBundleName_0100
 * @tc.desc: GetCallerBundleName_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetCallerBundleName_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    std::string callerBundleName = "com.bundlename.test";
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->records_.clear();
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->GetCallerBundleName(
        intentId, callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetCallerBundleName_0200
 * @tc.desc: GetCallerBundleName_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetCallerBundleName_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    std::string callerBundleName = "com.bundlename.test";
    auto record = std::make_shared<InsightIntentExecuteRecord>();
    record->state = InsightIntentExecuteState::UNKNOWN;
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->records_[intentId] = record;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->GetCallerBundleName(
        intentId, callerBundleName);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetCallerBundleName_0300
 * @tc.desc: GetCallerBundleName_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetCallerBundleName_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 0;
    std::string callerBundleName = "com.bundlename.test";
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->records_[intentId] = nullptr;
    auto ret = DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->GetCallerBundleName(
        intentId, callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: AddWantUirsAndFlagsFromParam_001
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, AddWantUirsAndFlagsFromParam_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> paramPtr = nullptr;
    auto ret = InsightIntentExecuteManager::AddWantUirsAndFlagsFromParam(paramPtr, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: AddWantUirsAndFlagsFromParam_002
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, AddWantUirsAndFlagsFromParam_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    paramPtr->uris_.emplace_back("testUri1");
    paramPtr->uris_.emplace_back("testUri2");
    auto ret = InsightIntentExecuteManager::AddWantUirsAndFlagsFromParam(paramPtr, want);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: RemoteDied_0100
 * @tc.desc: RemoteDied_0100
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RemoteDied_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    uint64_t nonExistentIntentId = NON_EXIST_ID;
    int32_t result = manager->RemoteDied(nonExistentIntentId);

    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: RemoteDied_0200
 * @tc.desc: RemoteDied_0200
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RemoteDied_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    uint64_t key = 1;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    EXPECT_NE(callToken, nullptr);
    std::string bundleName = "test.bundleName";
    std::string callerBundleName = "test.callerBundleName";
    uint64_t intentId = 1;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = callerBundleName}}, intentId);

    int32_t result = manager->RemoteDied(intentId);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetBundleName_0100
 * @tc.desc: GetBundleName_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetBundleName_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    uint64_t nonExistentIntentId = NON_EXIST_ID;
    std::string bundleName;

    int32_t result = manager->GetBundleName(nonExistentIntentId, bundleName);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetBundleName_0200
 * @tc.desc: GetBundleName_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetBundleName_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    uint64_t key = 1;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    EXPECT_NE(callToken, nullptr);
    std::string bundleName = "test.bundleName";
    std::string callerBundleName = "test.callerBundleName";
    uint64_t intentId = 1;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = callerBundleName}}, intentId);

    std::string retBundleName;
    int32_t result = manager->GetBundleName(intentId, retBundleName);
    EXPECT_EQ(result, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GenerateWant_0300
 * @tc.desc: GenerateWant_0300
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;
    auto ret = InsightIntentExecuteManager::GenerateWant(nullptr, decoratorInfo, extractInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GenerateWant_0400
 * @tc.desc: GenerateWant_0400
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "";
    param.insightIntentParam_ = nullptr;
    param.displayId_ = 2;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    Want want;
    std::string startTime = want.GetStringParam(Want::PARAM_RESV_START_TIME);
    EXPECT_TRUE(startTime.empty());
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want);
    startTime = want.GetStringParam(Want::PARAM_RESV_START_TIME);
    EXPECT_FALSE(startTime.empty());
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckIntentIsExemption_0100
 * @tc.desc: CheckIntentIsExemption_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckIntentIsExemption_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    int32_t uid = NON_EXIST_ID;

    bool result = manager->CheckIntentIsExemption(uid);
    EXPECT_FALSE(result);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckIntentIsExemption_0200
 * @tc.desc: CheckIntentIsExemption_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckIntentIsExemption_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    int32_t uid = 1;
    manager->SetIntentExemptionInfo(uid);

    bool result = manager->CheckIntentIsExemption(uid);
    EXPECT_TRUE(result);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetAllIntentExemptionInfo_0100
 * @tc.desc: GetAllIntentExemptionInfo_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetAllIntentExemptionInfo_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    EXPECT_NE(manager, nullptr);
    int32_t uid1 = 1;
    int32_t uid2 = 2;
    manager->SetIntentExemptionInfo(uid1);
    manager->SetIntentExemptionInfo(uid2);

    auto result = manager->GetAllIntentExemptionInfo();
    EXPECT_EQ(result.size(), 2);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0100
 * @tc.desc: UpdateFuncDecoratorParams_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo ententInfo;
    Want want;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, ententInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0200
 * @tc.desc: UpdateFuncDecoratorParams_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo ententInfo;
    Want want;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, ententInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0300
 * @tc.desc: UpdateFuncDecoratorParams_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo ententInfo;
    ententInfo.decoratorClass = "testClass";
    ententInfo.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, ententInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0400
 * @tc.desc: UpdateFuncDecoratorParams_0400
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo ententInfo;
    ententInfo.decoratorClass = "";
    ententInfo.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "testFunctionName";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, ententInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0500
 * @tc.desc: UpdateFuncDecoratorParams_0500
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo ententInfo;
    ententInfo.decoratorClass = "testClass";
    ententInfo.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "testFunctionName";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, ententInfo, want);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: GetMainElementName_0100
 * @tc.desc: GetMainElementName_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetMainElementName_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "";
    param.insightIntentParam_ = nullptr;
    param.displayId_ = 2;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    paramPtr->moduleName_ = "test.entry";
    std::string retString = InsightIntentExecuteManager::GetMainElementName(paramPtr->bundleName_,
        paramPtr->moduleName_);
    EXPECT_EQ(retString, "");
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0100
 * @tc.desc: UpdatePageDecoratorParams_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    Want want;
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, intentInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0200
 * @tc.desc: UpdatePageDecoratorParams_0200
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    Want want;
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, intentInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0300
 * @tc.desc: UpdatePageDecoratorParams_0300
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    intentInfo.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "testPagePath";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, intentInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0400
 * @tc.desc: UpdatePageDecoratorParams_0400
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    intentInfo.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "test.abilityName";
    intentInfo.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, intentInfo, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0500
 * @tc.desc: UpdatePageDecoratorParams_0500
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = nullptr;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    // other member has default value.
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    intentInfo.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "test.abilityName";
    intentInfo.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "test.abilityName";
    Want want;
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, intentInfo, want);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateEntryDecoratorParams_0100
 * @tc.desc: UpdateEntryDecoratorParams_0100
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateEntryDecoratorParams_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    auto mode = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    int32_t userId = 100;
    auto ret = InsightIntentExecuteManager::UpdateEntryDecoratorParams(want, mode, 100);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0600
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0700
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorClass = "";
    info.decoratorFile = "decorator.js";
    info.genericInfo.set<AbilityRuntime::InsightIntentFunctionInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "testFunction";
    info.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionParams = {"param1", "param2"};
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0800
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorClass = "com.example.Decorator";
    info.decoratorFile = "decorator.js";
    info.genericInfo.set<AbilityRuntime::InsightIntentFunctionInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "";
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_0900
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.insightIntentParam_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorClass = "com.example.Decorator";
    info.decoratorFile = "decorator.js";
    info.genericInfo.set<AbilityRuntime::InsightIntentFunctionInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionName = "testFunction";
    info.genericInfo.get<AbilityRuntime::InsightIntentFunctionInfo>().functionParams = {"param1", "param2"};
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdateFuncDecoratorParams_1000
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateFuncDecoratorParams_1000, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.abilityName_ = "";
    param.bundleName_ = "";
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    auto ret = InsightIntentExecuteManager::UpdateFuncDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0600
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.abilityName_ = "test.abilityName";
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorFile = "decorator.js";
    info.decoratorClass = "com.example.Decorator";
    info.genericInfo.set<AbilityRuntime::InsightIntentPageInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "testPagePath";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navigationId = "testNavigationId";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navDestinationName = "testNavDestinationName";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "testUIAbilityName";
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0700
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.abilityName_ = "test.abilityName";
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorFile = "decorator.js";
    info.decoratorClass = "com.example.Decorator";
    info.genericInfo.set<AbilityRuntime::InsightIntentPageInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navigationId = "testNavigationId";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navDestinationName = "testNavDestinationName";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "test.abilityName";
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: UpdatePageDecoratorParams_0800
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdatePageDecoratorParams_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND;
    param.abilityName_ = "test.abilityName";
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    info.decoratorFile = "decorator.js";
    info.decoratorClass = "com.example.Decorator";
    info.genericInfo.set<AbilityRuntime::InsightIntentPageInfo>();
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().pagePath = "";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navigationId = "testNavigationId";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().navDestinationName = "testNavDestinationName";
    info.genericInfo.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "test.abilityName";
    auto ret = InsightIntentExecuteManager::UpdatePageDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name:UpdateEntryDecoratorParams_0200
 * @tc.desc: basic function test of display id.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UpdateEntryDecoratorParams_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    AppExecFwk::InsightIntentExecuteParam param;
    param.executeMode_ = -1;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo info;
    auto ret = InsightIntentExecuteManager::UpdateEntryDecoratorParams(paramPtr, info, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: OnInsightAppDied_001
 * @tc.desc: OnInsightAppDied_001
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_001 start");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);
    uint64_t key = 1;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    std::string bundleName = "test.bundleName";
    std::string callerBundleName = "test.callerBundleName";
    uint64_t intentId = 1;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = callerBundleName}}, intentId);
    ASSERT_EQ(manager->records_.size(), 1);
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied(bundleName, 1234);

    EXPECT_TRUE(WaitUntil([&manager]() {
        return manager->records_.size() == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_001 end");
}

/**
 * @tc.name: OnInsightAppDied_002
 * @tc.desc: Test OnInsightAppDied with multiple records
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_002 start");
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key1 = 1;
    uint64_t key2 = 2;
    uint64_t key3 = 3;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key1, .callerToken = callToken,
        .bundleName = "test.bundle1", .execParam = ExecuteParam{.callerBundleName = "caller1"}}, key1);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key2, .callerToken = callToken,
        .bundleName = "test.bundle2", .execParam = ExecuteParam{.callerBundleName = "caller2"}}, key2);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key3, .callerToken = callToken,
        .bundleName = "test.bundle1", .execParam = ExecuteParam{.callerBundleName = "caller3"}}, key3);

    ASSERT_EQ(manager->records_.size(), 3);
    manager->SetTargetPid(key1, 1234);
    manager->SetTargetPid(key3, 1234);

    manager->OnInsightAppDied("test.bundle1", 1234);

    EXPECT_TRUE(WaitUntil([&manager]() {
        return manager->records_.size() == 1;
    }, WAIT_APP_DIED_CLEANUP_MS));
    auto findResult = manager->records_.find(key2);
    EXPECT_NE(findResult, manager->records_.end());
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_002 end");
}

/**
 * @tc.name: OnInsightAppDied_003
 * @tc.desc: Test delayed cleanup sends error callback when execute is still pending.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_003 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 11;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);

    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.callback",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.size(), 1);
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.callback", 1234);

    EXPECT_TRUE(WaitUntil([&callback, key]() {
        return callback->callbackCount.load() == 1 && callback->lastKey == key;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->callbackCount.load(), 1);
    EXPECT_EQ(callback->lastKey, key);
    EXPECT_EQ(callback->lastResultCode,
        static_cast<int32_t>(AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED));
    EXPECT_EQ(callback->lastInnerErr,
        static_cast<int32_t>(AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED));
    EXPECT_EQ(manager->records_.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_003 end");
}

/**
 * @tc.name: OnInsightAppDied_004
 * @tc.desc: Test delayed cleanup skips error callback after ExecuteIntentDone finishes first.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_004, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_004 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 12;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);

    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.race", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.size(), 1);
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.race", 1234);
    AppExecFwk::InsightIntentExecuteResult result;
    auto ret = manager->ExecuteIntentDone(intentId, ERR_OK, result);
    EXPECT_TRUE(ret == ERR_OK || ret == ERR_INVALID_VALUE);

    EXPECT_TRUE(WaitUntil([&manager]() {
        return manager->records_.size() == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->callbackCount.load(), 1);
    EXPECT_EQ(callback->lastKey, key);
    EXPECT_EQ(manager->records_.size(), 0);
    if (ret == ERR_OK) {
        EXPECT_EQ(callback->lastResultCode, ERR_OK);
        EXPECT_EQ(callback->lastInnerErr, 0);
    } else {
        EXPECT_EQ(callback->lastResultCode,
            static_cast<int32_t>(AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED));
        EXPECT_EQ(callback->lastInnerErr,
            static_cast<int32_t>(AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED));
    }
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_004 end");
}

/**
 * @tc.name: OnInsightAppDied_005
 * @tc.desc: Test delayed cleanup handles manager destruction safely.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_005, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_005 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 13;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);

    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.destroy", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    manager->SetTargetPid(intentId, 1234);
    manager->OnInsightAppDied("test.bundle.destroy", 1234);
    manager.reset();

    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_APP_DIED_CLEANUP_MS));
    SUCCEED();
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentExecuteManagerSecondTest OnInsightAppDied_005 end");
}

/**
 * @tc.name: OnInsightAppDied_010
 * @tc.desc: Test cleanup skips duplicate error callback after ExecuteIntentDone already succeeded.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_010, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_010 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 36;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.done", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    manager->SetTargetPid(intentId, 1234);

    AppExecFwk::InsightIntentExecuteResult result;
    auto ret = manager->ExecuteIntentDone(intentId, ERR_OK, result);
    ASSERT_EQ(ret, ERR_OK);
    ASSERT_EQ(callback->callbackCount.load(), 1);
    ASSERT_EQ(callback->lastKey, key);
    ASSERT_EQ(callback->lastResultCode, ERR_OK);
    ASSERT_EQ(callback->lastInnerErr, 0);

    manager->OnInsightAppDied("test.bundle.done", 1234);

    EXPECT_TRUE(WaitUntil([&manager]() {
        return manager->records_.size() == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->callbackCount.load(), 1);
    EXPECT_EQ(callback->lastResultCode, ERR_OK);
    EXPECT_EQ(callback->lastInnerErr, 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_010 end");
}

/**
 * @tc.name: OnInsightAppDied_011
 * @tc.desc: Test delayed cleanup erases record when caller token is not a callback stub.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_011, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_011 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);
    ASSERT_EQ(manager->records_.size(), 0);

    manager->OnInsightAppDied("test.bundle.empty", 1234);

    EXPECT_EQ(manager->records_.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_011 end");
}

/**
 * @tc.name: OnInsightAppDied_012
 * @tc.desc: Test delayed cleanup erases record when caller token becomes null before cleanup runs.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_012, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_012 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 38;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken,
        .bundleName = "test.bundle.norecipient",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    manager->records_[intentId]->deathRecipient = nullptr;
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.norecipient", 1234);

    EXPECT_TRUE(WaitUntil([&manager, intentId]() {
        return manager->records_.count(intentId) == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_012 end");
}

/**
 * @tc.name: OnInsightAppDied_013
 * @tc.desc: Test delayed cleanup clears a remote-died record without duplicate callback.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_013, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_013 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 39;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.remotedied",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    manager->SetTargetPid(intentId, 1234);

    ASSERT_EQ(manager->RemoteDied(intentId), ERR_OK);
    ASSERT_EQ(manager->records_[intentId]->state, InsightIntentExecuteState::REMOTE_DIED);
    ASSERT_EQ(manager->records_[intentId]->callerToken, nullptr);

    manager->OnInsightAppDied("test.bundle.remotedied", 1234);

    EXPECT_TRUE(WaitUntil([&manager, intentId]() {
        return manager->records_.count(intentId) == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->callbackCount.load(), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_013 end");
}

/**
 * @tc.name: OnInsightAppDied_014
 * @tc.desc: Test cleanup continues after a non-callback record and still notifies later matched record.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_014, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_014 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t firstIntentId = 0;
    uint64_t secondIntentId = 0;
    uint64_t thirdIntentId = 0;
    sptr<IRemoteObject> nonCallbackToken = new AppExecFwk::MockAbilityToken();
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    sptr<IRemoteObject> otherToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(nonCallbackToken, nullptr);
    ASSERT_NE(callback, nullptr);
    ASSERT_NE(otherToken, nullptr);

    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 40, .callerToken = nonCallbackToken,
        .bundleName = "test.bundle.mixed",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, firstIntentId);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 41, .callerToken = callback,
        .bundleName = "test.bundle.mixed",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, secondIntentId);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 42, .callerToken = otherToken,
        .bundleName = "test.bundle.other",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, thirdIntentId);
    manager->SetTargetPid(firstIntentId, 1234);
    manager->SetTargetPid(secondIntentId, 1234);

    manager->OnInsightAppDied("test.bundle.mixed", 1234);

    EXPECT_TRUE(WaitUntil([&manager, secondIntentId]() {
        return manager->records_.count(secondIntentId) == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->callbackCount.load(), 1);
    EXPECT_EQ(callback->lastKey, 41);
    EXPECT_EQ(manager->records_.count(firstIntentId), 0);
    EXPECT_EQ(manager->records_.count(secondIntentId), 0);
    EXPECT_EQ(manager->records_.count(thirdIntentId), 1);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_014 end");
}

/**
 * @tc.name: OnInsightAppDied_015
 * @tc.desc: Test cleanup continues to later records after removed and null entries are skipped.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_015, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_015 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t nullIntentId = 43;
    uint64_t callbackIntentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);

    manager->records_[nullIntentId] = nullptr;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 45, .callerToken = callback,
        .bundleName = "test.bundle.chain",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, callbackIntentId);
    manager->SetTargetPid(callbackIntentId, 1234);

    manager->OnInsightAppDied("test.bundle.chain", 1234);

    EXPECT_TRUE(WaitUntil([&callback]() {
        return callback->callbackCount.load() == 1;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->lastKey, 45);
    EXPECT_EQ(manager->records_.count(nullIntentId), 1);
    EXPECT_EQ(manager->records_[nullIntentId], nullptr);
    EXPECT_EQ(manager->records_.count(callbackIntentId), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_015 end");
}

/**
 * @tc.name: OnInsightAppDied_006
 * @tc.desc: Test app died scan skips null and non-matching records.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_006, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_006 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    manager->records_[31] = nullptr;
    uint64_t key = 32;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken,
        .bundleName = "test.bundle.other", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.size(), 2);

    manager->OnInsightAppDied("test.bundle.target", 1234);
    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(manager->records_.size(), 2);
    EXPECT_EQ(manager->records_.count(31), 1);
    EXPECT_EQ(manager->records_.count(intentId), 1);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_006 end");
}

/**
 * @tc.name: OnInsightAppDied_007
 * @tc.desc: Test delayed cleanup skips record that was removed before cleanup runs.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_007, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_007 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 33;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken,
        .bundleName = "test.bundle.remove", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.remove", 1234);
    manager->RemoveExecuteIntent(intentId);

    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(manager->records_.count(intentId), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_007 end");
}

/**
 * @tc.name: OnInsightAppDied_008
 * @tc.desc: Test delayed cleanup skips record that becomes null before cleanup runs.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_008, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_008 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 34;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken,
        .bundleName = "test.bundle.null", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.null", 1234);
    manager->records_[intentId] = nullptr;

    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId], nullptr);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_008 end");
}

/**
 * @tc.name: OnInsightAppDied_009
 * @tc.desc: Test delayed cleanup notifies callback even when death recipient is null.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_009, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_009 start");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 35;
    uint64_t intentId = 0;
    sptr<InsightIntentExecuteCallbackStubMock> callback = new InsightIntentExecuteCallbackStubMock();
    ASSERT_NE(callback, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callback,
        .bundleName = "test.bundle.deathrecipient",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    manager->records_[intentId]->deathRecipient = nullptr;
    manager->SetTargetPid(intentId, 1234);

    manager->OnInsightAppDied("test.bundle.deathrecipient", 1234);

    EXPECT_TRUE(WaitUntil([&callback, key]() {
        return callback->callbackCount.load() == 1 && callback->lastKey == key;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(callback->lastResultCode,
        static_cast<int32_t>(AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED));
    EXPECT_EQ(manager->records_.count(intentId), 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_009 end");
}

/**
 * @tc.name: IsValidCall_0100
 * @tc.desc: Test IsValidCall with empty name
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, IsValidCall_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    Want want;
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    auto ret = manager->IsValidCall(want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: RemoveExecuteIntent_0100
 * @tc.desc: Test RemoveExecuteIntent
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RemoveExecuteIntent_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    uint64_t intentId = 999;
    auto record = std::make_shared<InsightIntentExecuteRecord>();
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    manager->records_[intentId] = record;

    auto ret = manager->RemoveExecuteIntent(intentId);
    EXPECT_EQ(ret, ERR_OK);

    auto findResult = manager->records_.find(intentId);
    EXPECT_EQ(findResult, manager->records_.end());
    TAG_LOGI(AAFwkTag::TEST, "end.");
}

/**
 * @tc.name: CheckAndUpdateDecoratorParams_0100
 * @tc.desc: Test CheckAndUpdateDecoratorParams with different decorator types
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateDecoratorParams_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "begin.");
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "test.IntentName";
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    extractInfo.genericInfo.decoratorType = AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_LINK;
    Want want;
    
    std::shared_ptr<InsightIntentExecuteManager> manager = std::make_shared<InsightIntentExecuteManager>();
    auto ret = manager->CheckAndUpdateDecoratorParams(
        paramPtr, extractInfo, want);
    EXPECT_EQ(ret, ERR_OK);
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0100
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with null callerToken
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0100 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = nullptr;
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0100 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0200
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with null param
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0200 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    std::shared_ptr<AppExecFwk::InsightIntentQueryParam> paramPtr = nullptr;
    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0200 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0300
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with empty bundleName
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0300 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "";  // empty bundleName
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0300 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0400
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with empty moduleName
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0400 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0400 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0500
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with empty intentName
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0500 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "";
    param.className_ = "test.className";
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0500 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0600
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with empty className
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0600 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "";
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0600 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0700
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with valid params
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0700 begin.");

    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.userId_ = 100;
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 1001;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_NE(paramPtr->intentId_, 0);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0700 end.");
}

/**
 * @tc.name: GenerateQueryEntityWant_0100
 * @tc.desc: Test GenerateQueryEntityWant with null param
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateQueryEntityWant_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "GenerateQueryEntityWant_0100 begin.");

    std::shared_ptr<AppExecFwk::InsightIntentQueryParam> paramPtr = nullptr;
    Want want;

    auto ret = InsightIntentExecuteManager::GenerateQueryEntityWant(paramPtr, want);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "GenerateQueryEntityWant_0100 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0100
 * @tc.desc: Test CheckCanQueryEntity with empty className
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0100 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    std::string className = "";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0100 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0200
 * @tc.desc: Test CheckCanQueryEntity with empty entities
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0200 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    intentInfo.entities.clear();
    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0200 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0300
 * @tc.desc: Test CheckCanQueryEntity with entity not queryable
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0300 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "test.className";
    entity.parentClassName = "not.insightIntent.AppIntentEntity";
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0300 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0400
 * @tc.desc: Test CheckCanQueryEntity with className not match
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0400, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0400 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "other.className";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0400 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0500
 * @tc.desc: Test CheckCanQueryEntity with queryable entity
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0500, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0500 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "test.className";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    entity.supportedQueryProperties = {"prop1", "prop2"};
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_TRUE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0500 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0600
 * @tc.desc: Test CheckCanQueryEntity with multiple entities
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0600, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0600 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;

    AbilityRuntime::InsightIntentEntityInfo entity1;
    entity1.className = "test.className";
    entity1.parentClassName = "not.queryable";
    intentInfo.entities.push_back(entity1);

    AbilityRuntime::InsightIntentEntityInfo entity2;
    entity2.className = "test.className";
    entity2.parentClassName = "insightIntent.AppIntentEntity";
    entity2.supportedQueryProperties = {"prop1"};
    intentInfo.entities.push_back(entity2);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_TRUE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0600 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0700
 * @tc.desc: Test CheckCanQueryEntity with empty queryParams
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0700, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0700 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "test.className";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    entity.supportedQueryProperties = {"prop1", "prop2"};
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_TRUE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0700 end.");
}

/**
 * @tc.name: InsightIntentEntityInfo_IsQueryable_0100
 * @tc.desc: Test InsightIntentEntityInfo::isQueryable with matching parentClassName.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, InsightIntentEntityInfo_IsQueryable_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0100 begin.");

    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "TestClass";
    entity.entityId = "testId";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    EXPECT_TRUE(entity.isQueryable());

    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0100 end.");
}

/**
 * @tc.name: InsightIntentEntityInfo_IsQueryable_0200
 * @tc.desc: Test InsightIntentEntityInfo::isQueryable with non-matching parentClassName.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, InsightIntentEntityInfo_IsQueryable_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0200 begin.");

    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "TestClass";
    entity.entityId = "testId";
    entity.parentClassName = "other.ParentClass";
    EXPECT_FALSE(entity.isQueryable());

    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0200 end.");
}

/**
 * @tc.name: InsightIntentEntityInfo_IsQueryable_0300
 * @tc.desc: Test InsightIntentEntityInfo::isQueryable with empty parentClassName.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, InsightIntentEntityInfo_IsQueryable_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0300 begin.");

    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "TestClass";
    entity.entityId = "testId";
    entity.parentClassName = "";
    EXPECT_FALSE(entity.isQueryable());

    TAG_LOGI(AAFwkTag::TEST, "InsightIntentEntityInfo_IsQueryable_0300 end.");
}

/**
 * @tc.name: GenerateQueryEntityWant_0200
 * @tc.desc: Test GenerateQueryEntityWant with CheckCanQueryEntity returning false.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateQueryEntityWant_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "GenerateQueryEntityWant_0200 begin.");

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    Want want;
    auto ret = InsightIntentExecuteManager::GenerateQueryEntityWant(paramPtr, want);
    EXPECT_EQ(ret, INTENT_NOT_EXIST);

    TAG_LOGI(AAFwkTag::TEST, "GenerateQueryEntityWant_0200 end.");
}

/**
 * @tc.name: GetAbilityNameFromMatched_0100
 * @tc.desc: Test getting the configured ability name from an entry profile.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetAbilityNameFromMatched_0100, TestSize.Level1)
{
    AbilityRuntime::ExtractInsightIntentGenericInfo info;
    info.set<AbilityRuntime::InsightIntentEntryInfo>();
    info.get<AbilityRuntime::InsightIntentEntryInfo>().abilityName = "FeatureAbility";

    EXPECT_EQ(InsightIntentExecuteManager::GetAbilityNameFromMatched(info), "FeatureAbility");
}

/**
 * @tc.name: GetAbilityNameFromMatched_0200
 * @tc.desc: Test getting the configured UIAbility name from a page profile.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetAbilityNameFromMatched_0200, TestSize.Level1)
{
    AbilityRuntime::ExtractInsightIntentGenericInfo info;
    info.set<AbilityRuntime::InsightIntentPageInfo>();
    info.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility = "PageAbility";

    EXPECT_EQ(InsightIntentExecuteManager::GetAbilityNameFromMatched(info), "PageAbility");
}

/**
 * @tc.name: GetAbilityNameFromMatched_0300
 * @tc.desc: Test getting the configured ability name from a form profile.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetAbilityNameFromMatched_0300, TestSize.Level1)
{
    AbilityRuntime::ExtractInsightIntentGenericInfo info;
    info.set<AbilityRuntime::InsightIntentFormInfo>();
    info.get<AbilityRuntime::InsightIntentFormInfo>().abilityName = "FormAbility";

    EXPECT_EQ(InsightIntentExecuteManager::GetAbilityNameFromMatched(info), "FormAbility");
}

/**
 * @tc.name: GetAbilityNameFromMatched_0400
 * @tc.desc: Test a profile type without an ability name uses the fallback path.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GetAbilityNameFromMatched_0400, TestSize.Level1)
{
    AbilityRuntime::ExtractInsightIntentGenericInfo info;
    info.set<AbilityRuntime::InsightIntentFunctionInfo>();

    EXPECT_TRUE(InsightIntentExecuteManager::GetAbilityNameFromMatched(info).empty());
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0800
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with userId set to default value.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0800 begin.");

    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.userId_ = -1;
    param.queryEntityParam_.queryType_ = "all";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 2001;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_NE(paramPtr->userId_, -1);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0800 end.");
}

/**
 * @tc.name: CheckAndUpdateQueryEntityParam_0900
 * @tc.desc: Test CheckAndUpdateQueryEntityParam with invalid queryType
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckAndUpdateQueryEntityParam_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0900 begin.");

    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    AppExecFwk::InsightIntentQueryParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.module";
    param.intentName_ = "test.intent";
    param.className_ = "test.className";
    param.queryEntityParam_.queryType_ = "invalidType";
    param.queryEntityParam_.parameters_ = std::make_shared<WantParams>();
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentQueryParam>(param);

    sptr<IRemoteObject> callerToken = new AppExecFwk::MockAbilityToken();
    uint64_t key = 3001;
    std::string callerBundleName = "com.bundlename.test";

    auto ret = manager->CheckAndUpdateQueryEntityParam(key, callerToken, paramPtr,
        callerBundleName);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);

    TAG_LOGI(AAFwkTag::TEST, "CheckAndUpdateQueryEntityParam_0900 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0800
 * @tc.desc: Test CheckCanQueryEntity with query key not in supported properties.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0800, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0800 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "test.className";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    entity.supportedQueryProperties = {"prop1", "prop2"};
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    queryParams->SetParam("unsupportedKey", AAFwk::String::Box("value"));
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.queryType_ = "all";
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_TRUE(ret);

    param.queryType_ = "byProperty";
    param.parameters_ = queryParams;
    ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    param.queryType_ = "byProperty";
    param.parameters_ = nullptr;
    ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_FALSE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0800 end.");
}

/**
 * @tc.name: CheckCanQueryEntity_0900
 * @tc.desc: Test CheckCanQueryEntity with query key in supported properties.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, CheckCanQueryEntity_0900, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0900 begin.");

    AbilityRuntime::ExtractInsightIntentInfo intentInfo;
    AbilityRuntime::InsightIntentEntityInfo entity;
    entity.className = "test.className";
    entity.parentClassName = "insightIntent.AppIntentEntity";
    entity.supportedQueryProperties = {"prop1", "prop2"};
    intentInfo.entities.push_back(entity);

    std::string className = "test.className";
    auto queryParams = std::make_shared<WantParams>();
    queryParams->SetParam("prop1", AAFwk::String::Box("value"));
    AppExecFwk::InsightIntentQueryEntityParam param;
    param.parameters_ = queryParams;
    auto ret = InsightIntentExecuteManager::CheckEntityQueryable(intentInfo, className, param);
    EXPECT_TRUE(ret);

    TAG_LOGI(AAFwkTag::TEST, "CheckCanQueryEntity_0900 end.");
}

/**
 * @tc.name: SetTargetPid_0100
 * @tc.desc: Test SetTargetPid sets targetPid on an existing record.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetTargetPid_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 100;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    std::string bundleName = "test.bundle.setpid";
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId]->targetPid, 0);

    pid_t pid = 12345;
    manager->SetTargetPid(intentId, pid);
    EXPECT_EQ(manager->records_[intentId]->targetPid, pid);
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0100 end.");
}

/**
 * @tc.name: SetTargetPid_0200
 * @tc.desc: Test SetTargetPid ignores a non-existent intentId.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetTargetPid_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0200 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t invalidIntentId = 99999;
    manager->SetTargetPid(invalidIntentId, 12345);
    EXPECT_EQ(manager->records_.size(), 0);
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0200 end.");
}

/**
 * @tc.name: SetTargetPid_0300
 * @tc.desc: Test SetTargetPid ignores a null record.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetTargetPid_0300, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0300 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t intentId = 888;
    manager->records_[intentId] = nullptr;
    manager->SetTargetPid(intentId, 12345);
    EXPECT_EQ(manager->records_[intentId], nullptr);
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_0300 end.");
}

/**
 * @tc.name: SetTargetPid_RegisterAttribution_0100
 * @tc.desc: Test SetTargetPid with a taskId present runs the best-effort
 *           attribution path (AppScheduler IPC delegation; no appmgr service
 *           in UT, so registration degrades to attributionId 0 which is only
 *           logged) and still sets targetPid.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetTargetPid_RegisterAttribution_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_RegisterAttribution_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 100;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    std::string bundleName = "test.bundle.setpid.reattr";
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}, .taskId = "ohos_task_id_setpid_reattr",
        .initialState = InsightIntentExecuteState::EXECUTING, .callerUid = 1245}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);

    pid_t pid = 12345;
    manager->SetTargetPid(intentId, pid);
    EXPECT_EQ(manager->records_[intentId]->targetPid, pid);
    // No appmgr service is connected in UT: registration degrades to 0 (best-effort).
    EXPECT_EQ(manager->records_[intentId]->attributionId, 0);
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_RegisterAttribution_0100 end.");
}

/**
 * @tc.name: SetTargetPid_RegisterAttribution_0200
 * @tc.desc: Test SetTargetPid without a taskId skips the attribution call
 *           (guard returns early) and only sets targetPid.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetTargetPid_RegisterAttribution_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_RegisterAttribution_0200 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    uint64_t key = 100;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    std::string bundleName = "test.bundle.setpid.notaskid";
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);

    pid_t pid = 12345;
    manager->SetTargetPid(intentId, pid);
    EXPECT_EQ(manager->records_[intentId]->targetPid, pid);
    EXPECT_EQ(manager->records_[intentId]->attributionId, 0);
    TAG_LOGI(AAFwkTag::TEST, "SetTargetPid_RegisterAttribution_0200 end.");
}

/**
 * @tc.name: OnInsightAppDied_016
 * @tc.desc: Test cleanup only removes the record whose targetPid matches the died pid.
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_016, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_016 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    const std::string bundleName = "test.bundle.multiprocess";
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    uint64_t intentIdA = 0;
    uint64_t intentIdB = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 100, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentIdA);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 101, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentIdB);
    ASSERT_EQ(manager->records_.size(), 2);

    pid_t pidA = 1000;
    pid_t pidB = 2000;
    manager->SetTargetPid(intentIdA, pidA);
    manager->SetTargetPid(intentIdB, pidB);

    manager->OnInsightAppDied(bundleName, pidA);

    EXPECT_TRUE(WaitUntil([&manager, intentIdA]() {
        return manager->records_.count(intentIdA) == 0;
    }, WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(manager->records_.count(intentIdA), 0);
    EXPECT_EQ(manager->records_.count(intentIdB), 1);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_016 end.");
}

/**
 * @tc.name: OnInsightAppDied_017
 * @tc.desc: Test cleanup skips a record whose targetPid is still 0 (not dispatched).
 * @tc.type: FUNC
 * @tc.require: issueI8ZRAG
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, OnInsightAppDied_017, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_017 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    const std::string bundleName = "test.bundle.notdispatched";
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    uint64_t intentId = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 100, .callerToken = callToken, .bundleName = bundleName,
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId]->targetPid, 0);

    manager->OnInsightAppDied(bundleName, 3000);

    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_APP_DIED_CLEANUP_MS));
    EXPECT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId]->targetPid, 0);
    TAG_LOGI(AAFwkTag::TEST, "OnInsightAppDied_017 end.");
}

/**
 * @tc.name: AddRecord_WithTaskId_0100
 * @tc.desc: Test AddRecord stores the taskId passed through the last parameter.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, AddRecord_WithTaskId_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AddRecord_WithTaskId_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    uint64_t intentId = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 100, .callerToken = callToken,
        .bundleName = "test.bundle.taskid", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"},
        .taskId = "ohos_task_id_0100"}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId]->taskId, "ohos_task_id_0100");

    uint64_t intentIdDefault = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 101, .callerToken = callToken,
        .bundleName = "test.bundle.taskid",
        .execParam = ExecuteParam{.callerBundleName = "caller.bundle"}}, intentIdDefault);
    ASSERT_EQ(manager->records_.count(intentIdDefault), 1);
    EXPECT_TRUE(manager->records_[intentIdDefault]->taskId.empty());
    TAG_LOGI(AAFwkTag::TEST, "AddRecord_WithTaskId_0100 end.");
}

/**
 * @tc.name: RemoveExecuteIntent_Unregister_0100
 * @tc.desc: Test RemoveExecuteIntent removes the record even when taskId/attributionId are
 *           absent (helper guard no-op, no crash).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RemoveExecuteIntent_Unregister_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RemoveExecuteIntent_Unregister_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    uint64_t intentId = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 100, .callerToken = callToken,
        .bundleName = "test.bundle.remove", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"},
        .taskId = "ohos_task_id_remove"}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);

    // No attribution registered: unregister guard skips the call, removal still happens.
    auto ret = manager->RemoveExecuteIntent(intentId);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(manager->records_.count(intentId), 0);

    // Removing a non-existent intent is still safe (no record, no crash).
    ret = manager->RemoveExecuteIntent(999999);
    EXPECT_EQ(ret, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "RemoveExecuteIntent_Unregister_0100 end.");
}

/**
 * @tc.name: RemoveExecuteIntent_Unregister_0200
 * @tc.desc: Test RemoveExecuteIntent with taskId and targetPid both present: record removed and
 *           the unregister path runs without crash (no appmgr service in UT, the AppScheduler
 *           IPC delegation failure is only logged).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RemoveExecuteIntent_Unregister_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RemoveExecuteIntent_Unregister_0200 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);

    uint64_t intentId = 0;
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = 100, .callerToken = callToken,
        .bundleName = "test.bundle.remove2", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"},
        .taskId = "ohos_task_id_remove2", .initialState = InsightIntentExecuteState::EXECUTING,
        .callerUid = 1245}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    manager->SetTargetPid(intentId, 5678);
    EXPECT_EQ(manager->records_[intentId]->targetPid, 5678);

    auto ret = manager->RemoveExecuteIntent(intentId);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(manager->records_.count(intentId), 0);
    TAG_LOGI(AAFwkTag::TEST, "RemoveExecuteIntent_Unregister_0200 end.");
}

/**
 * @tc.name: UnregisterAttributedProcess_Guard_0100
 * @tc.desc: Test the unregister helper guard: empty taskId or non-positive attributionId
 *           returns directly.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UnregisterAttributedProcess_Guard_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterAttributedProcess_Guard_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    // Guarded cases must not reach the AppScheduler IPC channel or crash.
    manager->UnregisterAttributedProcess("", 0, 1234);
    manager->UnregisterAttributedProcess("ohos_task_id_guard", 0, 0);
    manager->UnregisterAttributedProcess("ohos_task_id_guard", 0, -1);
    TAG_LOGI(AAFwkTag::TEST, "UnregisterAttributedProcess_Guard_0100 end.");
}

/**
 * @tc.name: UnregisterAttributedProcess_Guard_0200
 * @tc.desc: Test the unregister helper with valid inputs runs the best-effort
 *           AppScheduler IPC path (no appmgr service in UT, the failure is
 *           only logged, no crash).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, UnregisterAttributedProcess_Guard_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "UnregisterAttributedProcess_Guard_0200 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    // No appmgr service is connected in UT, the AppScheduler IPC delegation
    // fails, the helper only logs and must not crash.
    manager->UnregisterAttributedProcess("ohos_task_id_ipc", 1245, 9999);
    TAG_LOGI(AAFwkTag::TEST, "UnregisterAttributedProcess_Guard_0200 end.");
}

/**
 * @tc.name: RegisterAttributedProcess_Guard_0100
 * @tc.desc: Test the register helper guard: empty taskId or non-positive pid returns directly
 *           and leaves attributionId 0.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RegisterAttributedProcess_Guard_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Guard_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    // Guarded cases must not reach the AppScheduler IPC channel or crash.
    int64_t attributionId = 0;
    manager->RegisterAttributedProcess("", 0, 1234, attributionId);
    EXPECT_EQ(attributionId, 0);
    manager->RegisterAttributedProcess("ohos_task_id_guard", 0, 0, attributionId);
    EXPECT_EQ(attributionId, 0);
    manager->RegisterAttributedProcess("ohos_task_id_guard", 0, -1, attributionId);
    EXPECT_EQ(attributionId, 0);
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Guard_0100 end.");
}

/**
 * @tc.name: RegisterAttributedProcess_Guard_0200
 * @tc.desc: Test the register helper with valid inputs runs the best-effort
 *           AppScheduler IPC path (no appmgr service in UT, the failure is
 *           only logged, attributionId stays 0, no crash).
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RegisterAttributedProcess_Guard_0200, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Guard_0200 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    // No appmgr service is connected in UT, the AppScheduler IPC delegation
    // fails, the helper only logs and must not crash.
    int64_t attributionId = 0;
    manager->RegisterAttributedProcess("ohos_task_id_ipc", 1245, 9999, attributionId);
    EXPECT_EQ(attributionId, 0);
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Guard_0200 end.");
}

/**
 * @tc.name: RegisterAttributedProcess_Positive_0100
 * @tc.desc: Test the attribution lifecycle through the AppScheduler IPC
 *           channel: AddRecord with an anchored callerUid -> SetTargetPid
 *           attempts registration; without an appmgr service in UT the
 *           best-effort IPC degrades to attributionId 0; RemoveExecuteIntent
 *           still unregisters without crash.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, RegisterAttributedProcess_Positive_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Positive_0100 begin.");
    auto manager = std::make_shared<InsightIntentExecuteManager>();
    ASSERT_NE(manager, nullptr);

    // A positive anchor uid lets the record reach the AppScheduler IPC path.
    const std::string taskId = "ohos_task_id_positive_0100";
    pid_t pid = static_cast<pid_t>(getpid());

    uint64_t key = 100;
    uint64_t intentId = 0;
    sptr<IRemoteObject> callToken = new AppExecFwk::MockAbilityToken();
    ASSERT_NE(callToken, nullptr);
    manager->AddRecord(InsightIntentExecuteRecordParam{.key = key, .callerToken = callToken,
        .bundleName = "test.bundle.positive", .execParam = ExecuteParam{.callerBundleName = "caller.bundle"},
        .taskId = taskId, .initialState = InsightIntentExecuteState::EXECUTING, .callerUid = 1245}, intentId);
    ASSERT_EQ(manager->records_.count(intentId), 1);

    manager->SetTargetPid(intentId, pid);
    EXPECT_EQ(manager->records_[intentId]->targetPid, pid);
    // No appmgr service is connected in UT: registration degrades to 0, which
    // keeps the intent flow unaffected (attribution is best-effort).
    EXPECT_EQ(manager->records_[intentId]->attributionId, 0);

    // Removal with a degraded attributionId is a guard no-op (no crash, record gone).
    auto ret = manager->RemoveExecuteIntent(intentId);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(manager->records_.count(intentId), 0);
    TAG_LOGI(AAFwkTag::TEST, "RegisterAttributedProcess_Positive_0100 end.");
}

/**
 * @tc.name: GenerateWant_DecoratorClassSrcEntrance_0800
 * @tc.desc: Empty srcEntry with a decoratorClass falls back to the SRC_ENTRANCE parameter.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_DecoratorClassSrcEntrance_0800, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "test.decoratorClassIntent";
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;
    want.SetParam(AppExecFwk::INSIGHT_INTENT_SRC_ENTRANCE, std::string("test.srcEntrance"));

    auto ret = InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_SRC_ENTRY), "test.srcEntrance");
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_DECORATOR_CLASS), "test.DecoratorClass");
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_ARKTS_MODE), "test.ArkTSMode");
}

/**
 * @tc.name: GenerateWant_DecoratorClassWithoutSrcEntrance_0801
 * @tc.desc: Empty srcEntry and empty SRC_ENTRANCE keep the intent valid without setting srcEntry.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_DecoratorClassWithoutSrcEntrance_0801, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "test.decoratorClassIntent";
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;

    auto ret = InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_SRC_ENTRY).empty());
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_DECORATOR_CLASS), "test.DecoratorClass");
}

/**
 * @tc.name: GenerateWant_NonEmptyDecoratorType_0802
 * @tc.desc: A non-empty decoratorType must not trigger the free-install on-demand fallback.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_NonEmptyDecoratorType_0802, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "";
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    decoratorInfo.decoratorType = AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_LINK;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;

    auto ret = InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(want.GetStringParam(Want::PARAM_RESV_START_TIME).empty());
    EXPECT_EQ(want.GetFlags() & Want::FLAG_INSTALL_ON_DEMAND, 0u);
}

/**
 * @tc.name: WillExecuteCallback_RegisterNotifyUnregister_0100
 * @tc.desc: A registered callback receives the execution info and stops receiving after unregister.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, WillExecuteCallback_RegisterNotifyUnregister_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    sptr<InsightIntentWillExecuteCallbackMock> callback = new InsightIntentWillExecuteCallbackMock();
    ASSERT_NE(callback, nullptr);
    const pid_t pid = 43210;
    ASSERT_EQ(manager->RegisterWillInsightIntentExecuteCallback(pid, callback->AsObject()), ERR_OK);
    AppExecFwk::InsightIntentExecutionInfo info;
    info.intentName = "PlayMusic";
    info.callerBundleName = "caller.bundle";
    info.callerTokenId = "1001";
    info.callerUid = 2001;
    manager->NotifyInsightIntentWillExecute(pid, info);
    EXPECT_EQ(callback->callbackCount, 1);
    EXPECT_EQ(callback->lastInfo.intentName, "PlayMusic");
    EXPECT_EQ(callback->lastInfo.callerBundleName, "caller.bundle");
    EXPECT_EQ(callback->lastInfo.callerUid, 2001);
    EXPECT_EQ(manager->UnregisterWillInsightIntentExecuteCallback(pid), ERR_OK);
    manager->NotifyInsightIntentWillExecute(pid, info);
    EXPECT_EQ(callback->callbackCount, 1);
}

/**
 * @tc.name: WillExecuteCallback_Remove_0200
 * @tc.desc: RemoveInsightIntentWillExecuteCallback removes the registered callback without delivering again.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, WillExecuteCallback_Remove_0200, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    sptr<InsightIntentWillExecuteCallbackMock> callback = new InsightIntentWillExecuteCallbackMock();
    ASSERT_NE(callback, nullptr);
    const pid_t pid = 43211;
    ASSERT_EQ(manager->RegisterWillInsightIntentExecuteCallback(pid, callback->AsObject()), ERR_OK);
    manager->RemoveInsightIntentWillExecuteCallback(pid);
    AppExecFwk::InsightIntentExecutionInfo info;
    info.intentName = "PlayMusic";
    manager->NotifyInsightIntentWillExecute(pid, info);
    EXPECT_EQ(callback->callbackCount, 0);
    EXPECT_EQ(manager->UnregisterWillInsightIntentExecuteCallback(pid), ERR_OK);
}

/**
 * @tc.name: SetInsightIntentExecutionInfo_0100
 * @tc.desc: Execution info is stored on the matching intent record only.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, SetInsightIntentExecutionInfo_0100, TestSize.Level1)
{
    auto manager = DelayedSingleton<InsightIntentExecuteManager>::GetInstance();
    uint64_t intentId = 0;
    sptr<IRemoteObject> callerToken = nullptr;
    ASSERT_EQ(manager->AddRecord(InsightIntentExecuteRecordParam{.key = 1001, .callerToken = callerToken,
        .bundleName = "test.bundle", .execParam = ExecuteParam{}}, intentId), ERR_OK);
    AppExecFwk::InsightIntentExecutionInfo info;
    info.intentName = "PlayMusic";
    info.callerBundleName = "caller.bundle";
    info.callerTokenId = "1001";
    info.callerUid = 2001;
    manager->SetInsightIntentExecutionInfo(intentId, info);
    ASSERT_EQ(manager->records_.count(intentId), 1);
    EXPECT_EQ(manager->records_[intentId]->executionInfo.intentName, "PlayMusic");
    EXPECT_EQ(manager->records_[intentId]->executionInfo.callerBundleName, "caller.bundle");
    EXPECT_EQ(manager->records_[intentId]->executionInfo.callerUid, 2001);
    EXPECT_EQ(manager->RemoveExecuteIntent(intentId), ERR_OK);
}

/**
 * @tc.name: GenerateWant_CallerIdentity_0900
 * @tc.desc: GenerateWant writes caller bundle/token/uid into the generated want.
 * @tc.type: FUNC
 */
HWTEST_F(InsightIntentExecuteManagerSecondTest, GenerateWant_CallerIdentity_0900, TestSize.Level1)
{
    AppExecFwk::InsightIntentExecuteParam param;
    param.bundleName_ = "test.bundleName";
    param.moduleName_ = "test.entry";
    param.abilityName_ = "test.abilityName";
    param.insightIntentName_ = "PlayMusic";
    param.executeMode_ = AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND;
    param.callerBundleName_ = "caller.bundle";
    param.callerTokenId_ = "1001";
    param.callerUid_ = 2001;
    auto paramPtr = std::make_shared<AppExecFwk::InsightIntentExecuteParam>(param);
    AbilityRuntime::ExtractInsightIntentGenericInfo decoratorInfo;
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    Want want;
    ASSERT_EQ(InsightIntentExecuteManager::GenerateWant(paramPtr, decoratorInfo, extractInfo, want), ERR_OK);
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_CALLER_BUNDLE_NAME), "caller.bundle");
    EXPECT_EQ(want.GetStringParam(AppExecFwk::INSIGHT_INTENT_CALLER_TOKEN_ID), "1001");
    EXPECT_EQ(want.GetIntParam(AppExecFwk::INSIGHT_INTENT_CALLER_UID, 0), 2001);
}

} // namespace AAFwk
} // namespace OHOS
