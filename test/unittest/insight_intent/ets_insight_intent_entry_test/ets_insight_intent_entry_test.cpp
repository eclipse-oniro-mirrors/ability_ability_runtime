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

#include <memory>
#include <string>
#include <vector>

#include "ability_transaction_callback_info.h"
#include "ani.h"
#include "ets_insight_intent_context.h"
#include "ets_insight_intent_utils.h"
#include "ets_runtime.h"
#include "insight_intent_delay_result_callback_mgr.h"
#include "insight_intent_execute_result.h"
#include "insight_intent_executor.h"
#include "insight_intent_executor_info.h"
#include "mock_ani_env.h"
#include "mock_ets_runtime.h"
#include "string_wrapper.h"
#include "want_params.h"

#include "ets_insight_intent_entry.h"

extern "C" OHOS::AbilityRuntime::InsightIntentExecutor *OHOS_ETS_Insight_Intent_Entry_Create(
    OHOS::AbilityRuntime::Runtime &runtime);

using namespace testing::ext;

namespace OHOS::AbilityRuntime {
class EtsInsightIntentEntryTestAccess {
private:
    std::unique_ptr<EtsInsightIntentEntry> owned_;
    EtsInsightIntentEntry *entry_;

public:
    explicit EtsInsightIntentEntryTestAccess(ETSRuntime &runtime)
        : owned_(std::make_unique<EtsInsightIntentEntry>(runtime)), entry_(owned_.get()),
          state_(entry_->state_), etsObj_(entry_->etsObj_), contextObj_(entry_->contextObj_),
          contextCpp_(entry_->contextCpp_), callback_(entry_->callback_), isAsync_(entry_->isAsync_)
    {
    }

    explicit EtsInsightIntentEntryTestAccess(EtsInsightIntentEntry &entry)
        : owned_(nullptr), entry_(&entry), state_(entry_->state_), etsObj_(entry_->etsObj_),
          contextObj_(entry_->contextObj_), contextCpp_(entry_->contextCpp_),
          callback_(entry_->callback_), isAsync_(entry_->isAsync_)
    {
    }

    EtsInsightIntentEntry *GetRaw() { return entry_; }
    EtsInsightIntentEntry &operator*() { return *entry_; }

    bool Init(const InsightIntentExecutorInfo &info) { return entry_->Init(info); }
    bool HandleExecuteIntent(std::shared_ptr<InsightIntentExecuteParam> executeParam,
        const std::shared_ptr<NativeReference> &pageLoader,
        std::unique_ptr<InsightIntentExecutorAsyncCallback> callback, bool &isAsync)
    {
        return entry_->HandleExecuteIntent(executeParam, pageLoader, std::move(callback), isAsync);
    }
    bool HandleExecuteIntent(std::shared_ptr<InsightIntentExecuteParam> executeParam, void *pageLoader,
        std::unique_ptr<InsightIntentExecutorAsyncCallback> callback, bool &isAsync)
    {
        return entry_->HandleExecuteIntent(executeParam, pageLoader, std::move(callback), isAsync);
    }
    std::shared_ptr<InsightIntentContext> GetContext() { return entry_->GetContext(); }
    bool AssignObject(ani_env *env, const AAFwk::WantParams &wantParams)
    {
        return entry_->AssignObject(env, wantParams);
    }
    bool HasDeclaredProperty(ani_env *env, const std::string &name)
    {
        return entry_->HasDeclaredProperty(env, name);
    }
    bool PrepareExecuteEnvironment(ani_env *env, InsightIntentExecuteMode mode, void *pageLoader)
    {
        return entry_->PrepareExecuteEnvironment(env, mode, pageLoader);
    }
    bool ExecuteInsightIntent(ani_env *env, bool &isAsync) { return entry_->ExecuteInsightIntent(env, isAsync); }
    void ReplyFailedInner(InsightIntentInnerErr innerErr = InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED)
    {
        entry_->ReplyFailedInner(innerErr);
    }
    void ReplySucceededInner(std::shared_ptr<AppExecFwk::InsightIntentExecuteResult> resultCpp)
    {
        entry_->ReplySucceededInner(resultCpp);
    }
    bool ExecuteIntentCheckError() { return entry_->ExecuteIntentCheckError(); }
    bool HandleResultReturnedFromEtsFunc(ani_env *env, ani_ref result, bool isAsync)
    {
        return entry_->HandleResultReturnedFromEtsFunc(env, result, isAsync);
    }
    static std::unique_ptr<AppExecFwk::ETSNativeReference> LoadEtsCode(
        const InsightIntentExecutorInfo &info, ETSRuntime &runtime)
    {
        return EtsInsightIntentEntry::LoadEtsCode(info, runtime);
    }
    static void OnExecuteResult(ani_env *env, ani_object aniObj, ani_object result)
    {
        EtsInsightIntentEntry::OnExecuteResult(env, aniObj, result);
    }
    static void OnExecuteError(ani_env *env, ani_object aniObj, ani_object error)
    {
        EtsInsightIntentEntry::OnExecuteError(env, aniObj, error);
    }

    EtsInsightIntentUtils::State &state_;
    std::unique_ptr<AppExecFwk::ETSNativeReference> &etsObj_;
    std::unique_ptr<AppExecFwk::ETSNativeReference> &contextObj_;
    std::shared_ptr<EtsInsightIntentContext> &contextCpp_;
    std::unique_ptr<InsightIntentExecutorAsyncCallback> &callback_;
    bool &isAsync_;
};
namespace {
constexpr const char *BUNDLE_NAME = "com.example.insight";
constexpr const char *MODULE_NAME = "entry";
constexpr const char *HAP_PATH = "/data/storage/el1/bundle/entry.hap";
constexpr const char *SRC_ENTRANCE = "ets/entry/Entry";
constexpr const char *DECORATOR_CLASS = "@EntryDecorator";
constexpr const char *EXECUTOR_NAME = "EntryExecutor";
constexpr uint64_t EXECUTION_ID = 42;
constexpr const char *ENTRY_EXECUTOR_CLASS_NAME =
    "@ohos.app.ability.InsightIntentEntryExecutor.InsightIntentEntryExecutor";
constexpr const char *EXECUTE_MODE_ENUM_NAME =
    "@ohos.app.ability.insightIntent.insightIntent.ExecuteMode";
constexpr const char *RECORD_CLASS_NAME = "std.core.Record";

struct CallbackCapture {
    int callCount = 0;
    AppExecFwk::InsightIntentExecuteResult lastResult;
};

class EtsInsightIntentEntryTest : public testing::Test {
protected:
    void SetUp() override
    {
        g_mockEtsRuntimeState.Reset();
        g_mockEtsRuntimeState.env = &env_;
    }

    void TearDown() override
    {
        if (g_mockEtsRuntimeState.env == &env_) {
            g_mockEtsRuntimeState.Reset();
        }
    }

    InsightIntentExecutorInfo MakeInfo(
        InsightIntentExecuteMode mode = InsightIntentExecuteMode::UIABILITY_BACKGROUND,
        uint64_t executionId = EXECUTION_ID)
    {
        InsightIntentExecutorInfo info;
        info.hapPath = HAP_PATH;
        info.esmodule = true;
        info.decoratorClass = DECORATOR_CLASS;
        info.executeParam = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
        info.executeParam->moduleName_ = MODULE_NAME;
        info.executeParam->srcEntrance_ = SRC_ENTRANCE;
        info.executeParam->executeMode_ = static_cast<int32_t>(mode);
        info.executeParam->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
        info.executeParam->bundleName_ = BUNDLE_NAME;
        info.executeParam->insightIntentId_ = executionId;
        info.executeParam->insightIntentName_ = EXECUTOR_NAME;
        return info;
    }

    std::unique_ptr<EtsInsightIntentEntryTestAccess> InitEntry(const InsightIntentExecutorInfo &info)
    {
        auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
        EXPECT_TRUE(entry->Init(info));
        return entry;
    }

    std::unique_ptr<InsightIntentExecutorAsyncCallback> MakeCallback(
        const std::shared_ptr<CallbackCapture> &capture)
    {
        auto callback = std::unique_ptr<InsightIntentExecutorAsyncCallback>(
            InsightIntentExecutorAsyncCallback::Create());
        callback->Push([capture](AppExecFwk::InsightIntentExecuteResult &result) {
            if (capture != nullptr) {
                ++capture->callCount;
                capture->lastResult = result;
            }
        });
        return callback;
    }

    void PrepareEntryObject(EtsInsightIntentEntryTestAccess &entry, ani_object object = nullptr)
    {
        entry.etsObj_ = std::make_unique<AppExecFwk::ETSNativeReference>();
        entry.etsObj_->aniCls = reinterpret_cast<ani_class>(1);
        entry.etsObj_->aniObj = object != nullptr ? object : env_.NewObject();
        entry.etsObj_->aniRef = entry.etsObj_->aniObj;
    }

    void PrepareResultDelivery(EtsInsightIntentEntryTestAccess &entry, const std::shared_ptr<CallbackCapture> &capture,
        InsightIntentReturnMode returnMode)
    {
        entry.GetContext()->SetDelayReturnMode(returnMode);
        entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
        entry.callback_ = MakeCallback(capture);
    }

    ETSRuntime runtime_;
    MockInsightIntentAniEnv env_;
};
} // namespace

/**
 * @tc.name: CreateEntry_0100
 * @tc.desc: Create returns a non-null entry executor while older HandleExecuteIntent overload stays false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, CreateEntry_0100, TestSize.Level1)
{
    std::unique_ptr<InsightIntentExecutor> executor(EtsInsightIntentEntry::Create(runtime_));
    ASSERT_NE(executor, nullptr);
    auto *raw = static_cast<EtsInsightIntentEntry *>(executor.get());
    EtsInsightIntentEntryTestAccess entry(*raw);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::CREATED);

    auto executeParam = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteIntent(executeParam, std::shared_ptr<NativeReference>(), nullptr, isAsync));
}

/**
 * @tc.name: ExportCreateEntry_0200
 * @tc.desc: Exported C symbol creates the ETS entry executor for the ANI loader.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExportCreateEntry_0200, TestSize.Level1)
{
    std::unique_ptr<InsightIntentExecutor> executor(OHOS_ETS_Insight_Intent_Entry_Create(runtime_));
    ASSERT_NE(executor, nullptr);
    auto *raw = static_cast<EtsInsightIntentEntry *>(executor.get());
    EtsInsightIntentEntryTestAccess entry(*raw);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::CREATED);
}

/**
 * @tc.name: LoadEtsCodeNullParam_0100
 * @tc.desc: Null executeParam returns null without touching the runtime loader.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, LoadEtsCodeNullParam_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam = nullptr;
    EXPECT_EQ(EtsInsightIntentEntryTestAccess::LoadEtsCode(info, runtime_), nullptr);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: LoadEtsCodeBuildsSrcEntrance_0200
 * @tc.desc: LoadEtsCode forwards module/path/hap/esmodule and combines srcEntrance with decoratorClass.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, LoadEtsCodeBuildsSrcEntrance_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    info.decoratorClass = "@Decorator";
    info.executeParam->moduleName_ = "com.example.module";
    info.executeParam->srcEntrance_ = "ets/entry/Entry";
    auto reference = EtsInsightIntentEntryTestAccess::LoadEtsCode(info, runtime_);
    ASSERT_NE(reference, nullptr);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(g_mockEtsRuntimeState.moduleName, "com.example.module");
    EXPECT_EQ(g_mockEtsRuntimeState.modulePath, "com.example.module");
    EXPECT_EQ(g_mockEtsRuntimeState.hapPath, HAP_PATH);
    EXPECT_TRUE(g_mockEtsRuntimeState.esmodule);
    EXPECT_FALSE(g_mockEtsRuntimeState.useCommonChunk);
    EXPECT_EQ(g_mockEtsRuntimeState.srcEntrance, "ets/entry/Entry:@Decorator");
}

/**
 * @tc.name: InitSuccess_0100
 * @tc.desc: Init loads ETS code, binds context and native callbacks, stores executor pointer and execute mode.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitSuccess_0100, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_BACKGROUND);
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    ASSERT_TRUE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(g_mockEtsRuntimeState.srcEntrance, std::string(SRC_ENTRANCE) + ":" + DECORATOR_CLASS);
    ASSERT_NE(entry->etsObj_, nullptr);
    ASSERT_NE(entry->etsObj_->aniObj, nullptr);
    ASSERT_NE(entry->contextObj_, nullptr);
    ASSERT_NE(entry->contextCpp_, nullptr);
    ASSERT_NE(entry->GetContext(), nullptr);
    EXPECT_EQ(entry->GetContext()->GetExecuteMode(),
        static_cast<int32_t>(InsightIntentExecuteMode::UIABILITY_BACKGROUND));
    EXPECT_EQ(env_.setContextFieldCalls, 1);
    EXPECT_EQ(env_.setNativeExecutorCalls, 1);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(entry->etsObj_->aniObj).properties.at("context"),
        entry->contextObj_->aniRef);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(entry->etsObj_->aniObj).numbers.at("nativeExecutor"),
        reinterpret_cast<ani_long>(entry->GetRaw()));
    std::vector<std::string> expected = {
        "nativeStartAbilitySync", "nativeStartAbilitySyncCheck", "setReturnModeForUIAbilityForeground",
        "setReturnModeForUIExtensionAbility", "nativeGetInsightIntentExecutionInfo",
        "nativeOnExecuteResult", "nativeOnExecuteError"};
    EXPECT_TRUE(env_.boundMethodNames == expected);
    EXPECT_FALSE(entry->isAsync_);
    EXPECT_EQ(entry->callback_.get(), nullptr);
}

/**
 * @tc.name: InitRejectedWhenNotCreated_0100
 * @tc.desc: Init requires CREATED state and a second Init is rejected after the first succeeds.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitRejectedWhenNotCreated_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    entry->state_ = EtsInsightIntentUtils::State::INITIALIZED;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);

    auto first = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    ASSERT_TRUE(first->Init(info));
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_FALSE(first->Init(info));
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 1);
}

/**
 * @tc.name: InitNullExecuteParam_0200
 * @tc.desc: Null executeParam is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitNullExecuteParam_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam = nullptr;
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: InitNullEnv_0300
 * @tc.desc: Null ANI environment is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitNullEnv_0300, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    g_mockEtsRuntimeState.env = nullptr;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: InitLoadModuleFail_0400
 * @tc.desc: Failed ETS module loading is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitLoadModuleFail_0400, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    g_mockEtsRuntimeState.loadModuleFail = true;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(entry->etsObj_.get(), nullptr);
}

/**
 * @tc.name: InitContextCreateFail_0500
 * @tc.desc: Failed ETS context creation aborts Init and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitContextCreateFail_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.globalRefCreateStatus = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.setContextFieldCalls, 0);
    EXPECT_EQ(entry->contextObj_.get(), nullptr);
}

/**
 * @tc.name: InitSetContextFieldFail_0600
 * @tc.desc: Failed assignment of the context field aborts Init and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitSetContextFieldFail_0600, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.setFieldRefStatus["context"] = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.setContextFieldCalls, 1);
}

/**
 * @tc.name: InitFindExecutorClassFail_0700
 * @tc.desc: Failure to resolve the executor class aborts Init and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitFindExecutorClassFail_0700, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.findClassStatus[ENTRY_EXECUTOR_CLASS_NAME] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.setNativeExecutorCalls, 0);
}

/**
 * @tc.name: InitBindNativeMethodsFail_0800
 * @tc.desc: Failed native method binding for the executor class aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitBindNativeMethodsFail_0800, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.bindNativeMethodsStatusQueue = {ANI_OK, ANI_ERROR};
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.bindNativeMethodsCalls, 2);
    EXPECT_EQ(env_.setNativeExecutorCalls, 0);
}

/**
 * @tc.name: InitBindNativeMethodsAlreadyBinded_0900
 * @tc.desc: ANI_ALREADY_BINDED is accepted when binding executor native methods.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitBindNativeMethodsAlreadyBinded_0900, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.bindNativeMethodsStatusQueue = {ANI_OK, ANI_ALREADY_BINDED};
    ASSERT_TRUE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);
    EXPECT_EQ(env_.setContextFieldCalls, 1);
}

/**
 * @tc.name: InitSetNativeExecutorFail_1000
 * @tc.desc: Failed assignment of nativeExecutor aborts Init and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitSetNativeExecutorFail_1000, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    env_.setFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.setNativeExecutorCalls, 1);
}

/**
 * @tc.name: InitWithExistingEtsObject_1100
 * @tc.desc: An existing ETS object reference is reused without loading the module again.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, InitWithExistingEtsObject_1100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    PrepareEntryObject(*entry);
    auto *existing = entry->etsObj_.get();
    ASSERT_TRUE(entry->Init(info));
    EXPECT_EQ(entry->etsObj_.get(), existing);
    EXPECT_EQ(g_mockEtsRuntimeState.loadModuleCalls, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);
}

/**
 * @tc.name: DestructorDeletesReferences_0100
 * @tc.desc: Destruction releases both the contexts and ETS object global references.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, DestructorDeletesReferences_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    const int deleteBefore = env_.globalRefDeleteCalls;
    {
        auto entry = InitEntry(info);
        ASSERT_NE(entry, nullptr);
        EXPECT_EQ(env_.globalRefDeleteCalls, deleteBefore);
    }
    EXPECT_EQ(env_.globalRefDeleteCalls, deleteBefore + 2);
}

/**
 * @tc.name: HandleExecuteIntentRejectedState_0100
 * @tc.desc: HandleExecuteIntent requires INITIALIZED state and leaves CREATED state untouched when rejected.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentRejectedState_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentEntryTestAccess>(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::CREATED);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentNullCallback_0200
 * @tc.desc: Null callback is rejected and state becomes INVALID before touching the runtime.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNullCallback_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, nullptr, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentEmptyCallback_0210
 * @tc.desc: A callback without any pushed handler is treated as empty and rejected.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentEmptyCallback_0210, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    std::unique_ptr<InsightIntentExecutorAsyncCallback> callback(
        InsightIntentExecutorAsyncCallback::Create());
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, std::move(callback), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentNullParam_0300
 * @tc.desc: Null executeParam is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNullParam_0300, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(nullptr, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleExecuteIntentNullIntentParam_0400
 * @tc.desc: Null insightIntentParam_ is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNullIntentParam_0400, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto executeParam = info.executeParam;
    executeParam->insightIntentParam_ = nullptr;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleExecuteIntentNullEnv_0500
 * @tc.desc: Missing ANI environment replies failure through the callback and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNullEnv_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    g_mockEtsRuntimeState.env = nullptr;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentNullEtsObj_0600
 * @tc.desc: Missing ETS object replies failure through the callback and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNullEtsObj_0600, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    entry->etsObj_.reset();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
}

/**
 * @tc.name: HandleExecuteIntentEnumConvertFail_0700
 * @tc.desc: Failed executeMode enum conversion replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentEnumConvertFail_0700, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    env_.findEnumStatus[EXECUTE_MODE_ENUM_NAME] = ANI_NOT_FOUND;
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentSetExecuteModeFail_0800
 * @tc.desc: Failed executeMode property assignment replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentSetExecuteModeFail_0800, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    env_.setPropertyStatus["executeMode"] = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentPageLoaderNull_0900
 * @tc.desc: Foreground mode requires a non-null pageLoader.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentPageLoaderNull_0900, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_FOREGROUND);
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentForegroundSuccess_0910
 * @tc.desc: Foreground mode stores windowStage and calls onExecute/checkPromise/callPromise.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentForegroundSuccess_0910, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_FOREGROUND);
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    ASSERT_NE(etsObj, nullptr);
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    env_.onExecuteResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, pageLoader, MakeCallback(capture), isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_TRUE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTING);
    EXPECT_EQ(env_.onExecuteCalls, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 1);
    EXPECT_EQ(env_.callPromiseCalls, 1);
    EXPECT_EQ(env_.lastPromiseArg, env_.onExecuteResult);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.at("windowStage"),
        reinterpret_cast<ani_ref>(pageLoader));
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.count("uiExtensionSession"), 0);
    EXPECT_NE(MockInsightIntentAniEnv::Get(etsObj).properties.count("executeMode"), 0);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleExecuteIntentUiExtensionSuccess_0920
 * @tc.desc: UIExtension mode stores uiExtensionSession instead of windowStage.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentUiExtensionSuccess_0920, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::UIEXTENSION_ABILITY);
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    env_.onExecuteResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, pageLoader, MakeCallback(capture), isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.at("uiExtensionSession"),
        reinterpret_cast<ani_ref>(pageLoader));
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.count("windowStage"), 0);
}

/**
 * @tc.name: HandleExecuteIntentServiceExtensionSuccess_0930
 * @tc.desc: Service extension mode needs no pageLoader and still calls onExecute and callPromise.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentServiceExtensionSuccess_0930, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::SERVICE_EXTENSION_ABILITY);
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    env_.onExecuteResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_EQ(env_.callPromiseCalls, 1);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.count("windowStage"), 0);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.count("uiExtensionSession"), 0);
    EXPECT_NE(MockInsightIntentAniEnv::Get(etsObj).properties.count("executeMode"), 0);
}

/**
 * @tc.name: HandleExecuteIntentSetPageLoaderFail_0940
 * @tc.desc: Failed pageLoader property assignment replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentSetPageLoaderFail_0940, TestSize.Level1)
{
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_FOREGROUND);
    auto entry = InitEntry(info);
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    env_.setPropertyStatus["windowStage"] = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, pageLoader, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentWrapParamsFail_1000
 * @tc.desc: Failed WantParams wrapping aborts AssignObject and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentWrapParamsFail_1000, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_->SetParam("city", AAFwk::String::Box("Shanghai"));
    auto entry = InitEntry(info);
    env_.objectNewStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentKeyStringFail_1010
 * @tc.desc: Failed ANI string creation while reading a declared property aborts AssignObject.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentKeyStringFail_1010, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_->SetParam("city", AAFwk::String::Box("Shanghai"));
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    MockInsightIntentAniEnv::Get(etsObj).properties["city"] = env_.NewString("");
    env_.stringNewStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentRecordGetFail_1020
 * @tc.desc: Failed Record property lookup aborts AssignObject and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentRecordGetFail_1020, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_->SetParam("city", AAFwk::String::Box("Shanghai"));
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    MockInsightIntentAniEnv::Get(etsObj).properties["city"] = env_.NewString("");
    env_.recordGetStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentSetPropertyFail_1030
 * @tc.desc: Failed property injection into the ETS object aborts AssignObject and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentSetPropertyFail_1030, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_->SetParam("city", AAFwk::String::Box("Shanghai"));
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    MockInsightIntentAniEnv::Get(etsObj).properties["city"] = env_.NewString("");
    env_.setPropertyStatus["city"] = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentDeclaredPropertySuccess_1040
 * @tc.desc: Declared properties receive WantParams values while undeclared properties are skipped.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentDeclaredPropertySuccess_1040, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_->SetParam("city", AAFwk::String::Box("Shanghai"));
    info.executeParam->insightIntentParam_->SetParam("undeclared", AAFwk::String::Box("ignored"));
    auto entry = InitEntry(info);
    ani_object etsObj = g_mockEtsRuntimeState.lastLoadedObject;
    MockInsightIntentAniEnv::Get(etsObj).properties["city"] = env_.NewString("");
    env_.onExecuteResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    ani_ref cityValue = MockInsightIntentAniEnv::Get(etsObj).properties.at("city");
    ASSERT_TRUE(MockInsightIntentAniEnv::Get(cityValue).isString);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(cityValue).text, "Shanghai");
    EXPECT_EQ(MockInsightIntentAniEnv::Get(etsObj).properties.count("undeclared"), 0);
    EXPECT_EQ(env_.onExecuteCalls, 1);
}

/**
 * @tc.name: HandleExecuteIntentOnExecuteNullResult_1100
 * @tc.desc: Null onExecute result replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentOnExecuteNullResult_1100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.onExecuteReturnNull = true;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentOnExecuteCallFail_1110
 * @tc.desc: Failed onExecute invocation replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentOnExecuteCallFail_1110, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.onExecuteCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentFindCheckPromiseFail_1120
 * @tc.desc: Missing checkPromise method replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentFindCheckPromiseFail_1120, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.findMethodStatus["checkPromise"] = ANI_NOT_FOUND;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentCheckPromiseCallFail_1130
 * @tc.desc: Failed checkPromise call replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentCheckPromiseCallFail_1130, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.checkPromiseCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 1);
}

/**
 * @tc.name: HandleExecuteIntentNonPromise_1140
 * @tc.desc: Non-promise onExecute result replies failure and clears isAsync.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentNonPromise_1140, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.isPromiseResult = ANI_FALSE;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = true;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_FALSE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentFindCallPromiseFail_1150
 * @tc.desc: Missing callPromise method replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentFindCallPromiseFail_1150, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.findMethodStatus["callPromise"] = ANI_NOT_FOUND;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentCallPromiseFail_1160
 * @tc.desc: Failed callPromise invocation replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentCallPromiseFail_1160, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.callPromiseCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 1);
}

/**
 * @tc.name: HandleExecuteIntentPrepareNullAniObj_1170
 * @tc.desc: A null ANI object inside the ETS reference is rejected during environment preparation.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleExecuteIntentPrepareNullAniObj_1170, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    entry->etsObj_->aniObj = nullptr;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 0);
}

/**
 * @tc.name: AssignObjectNullArgs_0100
 * @tc.desc: AssignObject rejects null env or null ETS object references.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, AssignObjectNullArgs_0100, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    AAFwk::WantParams wantParams;
    wantParams.SetParam("city", AAFwk::String::Box("Shanghai"));
    EXPECT_FALSE(entry.AssignObject(nullptr, wantParams));
    EXPECT_FALSE(entry.AssignObject(&env_, wantParams));
    PrepareEntryObject(entry);
    ani_object obj = entry.etsObj_->aniObj;
    entry.etsObj_->aniObj = nullptr;
    EXPECT_FALSE(entry.AssignObject(&env_, wantParams));
    entry.etsObj_->aniObj = obj;
}

/**
 * @tc.name: AssignObjectWrapFail_0110
 * @tc.desc: Failed WantParams wrapping is reported by AssignObject.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, AssignObjectWrapFail_0110, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    AAFwk::WantParams wantParams;
    wantParams.SetParam("city", AAFwk::String::Box("Shanghai"));
    env_.objectNewStatus = ANI_ERROR;
    EXPECT_FALSE(entry.AssignObject(&env_, wantParams));
}

/**
 * @tc.name: AssignObjectFindRecordMethodFail_0120
 * @tc.desc: Failure to resolve Record $_get is reported by AssignObject.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, AssignObjectFindRecordMethodFail_0120, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).properties["city"] = env_.NewString("");
    PrepareEntryObject(entry, obj);
    AAFwk::WantParams wantParams;
    wantParams.SetParam("city", AAFwk::String::Box("Shanghai"));
    env_.findMethodStatus["$_get"] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry.AssignObject(&env_, wantParams));
}

/**
 * @tc.name: AssignObjectDeclaredFiltering_0130
 * @tc.desc: Declared properties are injected, undefined and missing properties are skipped.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, AssignObjectDeclaredFiltering_0130, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    ani_object obj = env_.NewObject();
    auto &properties = MockInsightIntentAniEnv::Get(obj).properties;
    properties["declared"] = env_.NewString("");
    properties["undefinedProp"] = env_.Undefined();
    PrepareEntryObject(entry, obj);
    AAFwk::WantParams wantParams;
    wantParams.SetParam("declared", AAFwk::String::Box("NewValue"));
    wantParams.SetParam("undefinedProp", AAFwk::String::Box("Ignored"));
    wantParams.SetParam("missing", AAFwk::String::Box("Ignored"));
    ASSERT_TRUE(entry.AssignObject(&env_, wantParams));
    ani_ref declared = properties.at("declared");
    ASSERT_TRUE(MockInsightIntentAniEnv::Get(declared).isString);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(declared).text, "NewValue");
    EXPECT_EQ(properties.at("undefinedProp"), env_.Undefined());
    EXPECT_EQ(properties.count("missing"), 0);
    EXPECT_EQ(env_.recordSetCalls, 3);
    EXPECT_EQ(env_.recordGetCalls, 1);
}

/**
 * @tc.name: HasDeclaredPropertyInvalidArgs_0140
 * @tc.desc: Invalid env or ETS object references make HasDeclaredProperty return false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HasDeclaredPropertyInvalidArgs_0140, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    EXPECT_FALSE(entry.HasDeclaredProperty(nullptr, "city"));
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "city"));
    PrepareEntryObject(entry);
    ani_object obj = entry.etsObj_->aniObj;
    entry.etsObj_->aniObj = nullptr;
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "city"));
    entry.etsObj_->aniObj = obj;
}

/**
 * @tc.name: HasDeclaredPropertyGetPropertyFail_0150
 * @tc.desc: Failed property read in HasDeclaredProperty returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HasDeclaredPropertyGetPropertyFail_0150, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    env_.getPropertyStatus["city"] = ANI_ERROR;
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "city"));
}

/**
 * @tc.name: HasDeclaredPropertyUndefinedCheckFail_0160
 * @tc.desc: Failed Reference_IsUndefined in HasDeclaredProperty returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HasDeclaredPropertyUndefinedCheckFail_0160, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).properties["city"] = env_.NewString("");
    PrepareEntryObject(entry, obj);
    env_.refIsUndefinedStatus = ANI_ERROR;
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "city"));
}

/**
 * @tc.name: HasDeclaredPropertyStates_0170
 * @tc.desc: Defined property returns true while undefined and missing properties return false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HasDeclaredPropertyStates_0170, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).properties["declared"] = env_.NewString("value");
    MockInsightIntentAniEnv::Get(obj).properties["undefinedProp"] = env_.Undefined();
    PrepareEntryObject(entry, obj);
    EXPECT_TRUE(entry.HasDeclaredProperty(&env_, "declared"));
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "undefinedProp"));
    EXPECT_FALSE(entry.HasDeclaredProperty(&env_, "missing"));
}

/**
 * @tc.name: PrepareExecuteEnvironmentInvalidArgs_0100
 * @tc.desc: Null env or missing ETS object is rejected by PrepareExecuteEnvironment.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentInvalidArgs_0100, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(nullptr, InsightIntentExecuteMode::UIABILITY_BACKGROUND, nullptr));
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_BACKGROUND, nullptr));
    PrepareEntryObject(entry);
    ani_object obj = entry.etsObj_->aniObj;
    entry.etsObj_->aniObj = nullptr;
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_BACKGROUND, nullptr));
    entry.etsObj_->aniObj = obj;
}

/**
 * @tc.name: PrepareExecuteEnvironmentEnumFail_0110
 * @tc.desc: Failed executeMode enum conversion returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentEnumFail_0110, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    env_.findEnumStatus[EXECUTE_MODE_ENUM_NAME] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_BACKGROUND, nullptr));
}

/**
 * @tc.name: PrepareExecuteEnvironmentSetModeFail_0120
 * @tc.desc: Failed executeMode property assignment returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentSetModeFail_0120, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    env_.setPropertyStatus["executeMode"] = ANI_ERROR;
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_BACKGROUND, nullptr));
}

/**
 * @tc.name: PrepareExecuteEnvironmentBackgroundModes_0130
 * @tc.desc: Background UIAbility and ServiceExtension modes succeed without pageLoader.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentBackgroundModes_0130, TestSize.Level1)
{
    for (auto mode : {InsightIntentExecuteMode::UIABILITY_BACKGROUND,
        InsightIntentExecuteMode::SERVICE_EXTENSION_ABILITY}) {
        EtsInsightIntentEntryTestAccess entry(runtime_);
        PrepareEntryObject(entry);
        ASSERT_TRUE(entry.PrepareExecuteEnvironment(&env_, mode, nullptr));
        auto &properties = MockInsightIntentAniEnv::Get(entry.etsObj_->aniObj).properties;
        EXPECT_NE(properties.count("executeMode"), 0);
        EXPECT_EQ(properties.count("windowStage"), 0);
        EXPECT_EQ(properties.count("uiExtensionSession"), 0);
    }
}

/**
 * @tc.name: PrepareExecuteEnvironmentForegroundModes_0140
 * @tc.desc: Foreground mode requires pageLoader and stores windowStage.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentForegroundModes_0140, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_FOREGROUND, nullptr));
    ASSERT_TRUE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_FOREGROUND, pageLoader));
    auto &properties = MockInsightIntentAniEnv::Get(entry.etsObj_->aniObj).properties;
    EXPECT_EQ(properties.at("windowStage"), reinterpret_cast<ani_ref>(pageLoader));
    EXPECT_EQ(properties.count("uiExtensionSession"), 0);
}

/**
 * @tc.name: PrepareExecuteEnvironmentUiExtension_0150
 * @tc.desc: UIExtension mode requires pageLoader and stores uiExtensionSession.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentUiExtension_0150, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    PrepareEntryObject(entry);
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIEXTENSION_ABILITY, nullptr));
    ASSERT_TRUE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIEXTENSION_ABILITY, pageLoader));
    auto &properties = MockInsightIntentAniEnv::Get(entry.etsObj_->aniObj).properties;
    EXPECT_EQ(properties.at("uiExtensionSession"), reinterpret_cast<ani_ref>(pageLoader));
    EXPECT_EQ(properties.count("windowStage"), 0);
}

/**
 * @tc.name: PrepareExecuteEnvironmentSetPageLoaderFail_0160
 * @tc.desc: Failed pageLoader property assignment returns false for both windowStage and uiExtensionSession.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, PrepareExecuteEnvironmentSetPageLoaderFail_0160, TestSize.Level1)
{
    void *pageLoader = reinterpret_cast<void *>(env_.NewObject());
    {
        EtsInsightIntentEntryTestAccess entry(runtime_);
        PrepareEntryObject(entry);
        env_.setPropertyStatus["windowStage"] = ANI_ERROR;
        EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIABILITY_FOREGROUND,
            pageLoader));
    }
    env_.setPropertyStatus.clear();
    {
        EtsInsightIntentEntryTestAccess entry(runtime_);
        PrepareEntryObject(entry);
        env_.setPropertyStatus["uiExtensionSession"] = ANI_ERROR;
        EXPECT_FALSE(entry.PrepareExecuteEnvironment(&env_, InsightIntentExecuteMode::UIEXTENSION_ABILITY,
            pageLoader));
    }
}

/**
 * @tc.name: ExecuteInsightIntentNullEnv_0100
 * @tc.desc: Direct ExecuteInsightIntent with null env replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentNullEnv_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(nullptr, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
}

/**
 * @tc.name: ExecuteInsightIntentNullResult_0110
 * @tc.desc: Null onExecute result replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentNullResult_0110, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.onExecuteReturnNull = true;
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentFindCheckPromiseFail_0120
 * @tc.desc: Missing checkPromise returns false and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentFindCheckPromiseFail_0120, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.findMethodStatus["checkPromise"] = ANI_NOT_FOUND;
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.onExecuteCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentCheckPromiseCallFail_0130
 * @tc.desc: Failed checkPromise call returns false and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentCheckPromiseCallFail_0130, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.checkPromiseCallStatus = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentNonPromise_0140
 * @tc.desc: Non-promise return value sets isAsync false and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentNonPromise_0140, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.isPromiseResult = ANI_FALSE;
    bool isAsync = true;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_FALSE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentFindCallPromiseFail_0150
 * @tc.desc: Missing callPromise returns false and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentFindCallPromiseFail_0150, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.findMethodStatus["callPromise"] = ANI_NOT_FOUND;
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentCallPromiseFail_0160
 * @tc.desc: Failed callPromise invocation returns false and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentCallPromiseFail_0160, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    entry->state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry->callback_ = MakeCallback(capture);
    env_.callPromiseCallStatus = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.callPromiseCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentSuccess_0170
 * @tc.desc: Promise result sets isAsync true and forwards the promise to callPromise.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteInsightIntentSuccess_0170, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.onExecuteResult = env_.NewObject();
    bool isAsync = false;
    EXPECT_TRUE(entry->ExecuteInsightIntent(&env_, isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_TRUE(entry->isAsync_);
    EXPECT_EQ(env_.onExecuteCalls, 1);
    EXPECT_EQ(env_.checkPromiseCalls, 1);
    EXPECT_EQ(env_.callPromiseCalls, 1);
    EXPECT_EQ(env_.lastPromiseArg, env_.onExecuteResult);
}

/**
 * @tc.name: ReplyFailedInner_0100
 * @tc.desc: ReplyFailedInner forwards the supplied error and marks state INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ReplyFailedInner_0100, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry.callback_ = MakeCallback(capture);
    entry.ReplyFailedInner(InsightIntentInnerErr::INSIGHT_INTENT_INTERNAL_ERROR);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry.callback_.get(), nullptr);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_INTERNAL_ERROR);
}

/**
 * @tc.name: ReplySucceededInner_0200
 * @tc.desc: ReplySucceededInner returns the result and marks state EXECUTATION_DONE.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ReplySucceededInner_0200, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry.callback_ = MakeCallback(capture);
    auto result = std::make_shared<AppExecFwk::InsightIntentExecuteResult>();
    result->code = 7;
    entry.ReplySucceededInner(result);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(entry.callback_.get(), nullptr);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.code, 7);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
}

/**
 * @tc.name: ExecuteIntentCheckError_0300
 * @tc.desc: ExecuteIntentCheckError replies the default failure and marks state INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, ExecuteIntentCheckError_0300, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    entry.callback_ = MakeCallback(capture);
    EXPECT_FALSE(entry.ExecuteIntentCheckError());
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry.callback_.get(), nullptr);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
}

/**
 * @tc.name: HandleResultReturnedNullArgs_0100
 * @tc.desc: Null env or null result marks state INVALID and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedNullArgs_0100, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    ani_object result = env_.NewObject();
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(nullptr, result, true));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, nullptr, true));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleResultReturnedUnwrapFail_0110
 * @tc.desc: Failed result unwrapping rejects the callback without replying.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedUnwrapFail_0110, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::CALLBACK);
    env_.unwrapSuccess = ANI_FALSE;
    ani_object result = env_.NewObject();
    EXPECT_FALSE(entry->HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedNullContext_0120
 * @tc.desc: Missing native context rejects the returned ETS result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedNullContext_0120, TestSize.Level1)
{
    EtsInsightIntentEntryTestAccess entry(runtime_);
    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    auto capture = std::make_shared<CallbackCapture>();
    entry.callback_ = MakeCallback(capture);
    ani_object result = env_.NewObject();
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedDelayFunctionMode_0130
 * @tc.desc: FUNCTION delay mode marks isNeedDelayResult and keeps the registered delay callback.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedDelayFunctionMode_0130, TestSize.Level1)
{
    constexpr uint64_t executionId = 4242;
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_BACKGROUND, executionId);
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::FUNCTION);

    int32_t delayCalled = 0;
    InsightIntentDelayResultCallbackWrapper wrapper;
    wrapper.callback = [&delayCalled](const AppExecFwk::InsightIntentExecuteResult &) -> int32_t {
        ++delayCalled;
        return 0;
    };
    wrapper.isDecorator = false;
    auto &mgr = InsightIntentDelayResultCallbackMgr::GetInstance();
    mgr.AddDelayResultCallback(executionId, wrapper);

    ani_object result = env_.NewObject();
    ASSERT_TRUE(entry->HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_TRUE(capture->lastResult.isNeedDelayResult);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    AppExecFwk::InsightIntentExecuteResult delayResult;
    EXPECT_EQ(mgr.HandleExecuteDone(executionId, delayResult), 0);
    EXPECT_EQ(delayCalled, 1);
}

/**
 * @tc.name: HandleResultReturnedCallbackModeAsync_0140
 * @tc.desc: CALLBACK mode removes the delay callback and delivers result via the async callback.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedCallbackModeAsync_0140, TestSize.Level1)
{
    constexpr uint64_t executionId = 4343;
    auto info = MakeInfo(InsightIntentExecuteMode::UIABILITY_BACKGROUND, executionId);
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::CALLBACK);

    InsightIntentDelayResultCallbackWrapper wrapper;
    wrapper.callback = [](const AppExecFwk::InsightIntentExecuteResult &) -> int32_t { return 0; };
    wrapper.isDecorator = false;
    auto &mgr = InsightIntentDelayResultCallbackMgr::GetInstance();
    mgr.AddDelayResultCallback(executionId, wrapper);

    ani_object result = env_.NewObject();
    ASSERT_TRUE(entry->HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_FALSE(capture->lastResult.isNeedDelayResult);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    AppExecFwk::InsightIntentExecuteResult delayResult;
    EXPECT_NE(mgr.HandleExecuteDone(executionId, delayResult), 0);
    mgr.RemoveDelayResultCallback(executionId);
}

/**
 * @tc.name: HandleResultReturnedCallbackModeSync_0150
 * @tc.desc: Synchronous return in CALLBACK mode marks state EXECUTATION_DONE.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedCallbackModeSync_0150, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::CALLBACK);
    ani_object result = env_.NewObject();
    ASSERT_TRUE(entry->HandleResultReturnedFromEtsFunc(&env_, result, false));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_FALSE(capture->lastResult.isNeedDelayResult);
}

/**
 * @tc.name: HandleResultReturnedFunctionModeSync_0160
 * @tc.desc: Synchronous return in FUNCTION mode keeps isNeedDelayResult and marks EXECUTATION_DONE.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, HandleResultReturnedFunctionModeSync_0160, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::FUNCTION);
    ani_object result = env_.NewObject();
    ASSERT_TRUE(entry->HandleResultReturnedFromEtsFunc(&env_, result, false));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_TRUE(capture->lastResult.isNeedDelayResult);
}

/**
 * @tc.name: OnExecuteResultInvalidInputs_0100
 * @tc.desc: Static result callback ignores null env/object/result inputs.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteResultInvalidInputs_0100, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    ani_object result = env_.NewObject();
    EtsInsightIntentEntryTestAccess::OnExecuteResult(nullptr, obj, result);
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, nullptr, result);
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, obj, nullptr);
    EtsInsightIntentEntryTestAccess::OnExecuteError(nullptr, obj, nullptr);
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, nullptr, nullptr);
    EXPECT_EQ(env_.getFieldLongStatus.size(), 0);
}

/**
 * @tc.name: OnExecuteResultNativeExecutorFail_0110
 * @tc.desc: Missing nativeExecutor field prevents result delivery.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteResultNativeExecutorFail_0110, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    ani_object result = env_.NewObject();
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, obj, result);
    env_.getFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, obj, result);
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, obj, nullptr);
}

/**
 * @tc.name: OnExecuteResultNullExecutor_0120
 * @tc.desc: Zero nativeExecutor pointer is treated as absent.
 * @tc.type
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteResultNullExecutor_0120, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = 0;
    ani_object result = env_.NewObject();
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, obj, result);
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, obj, nullptr);
}

/**
 * @tc.name: OnExecuteResultSuccess_0130
 * @tc.desc: Static result callback resolves the native executor and delivers the result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteResultSuccess_0130, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::CALLBACK);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = reinterpret_cast<ani_long>(entry->GetRaw());
    ani_object result = env_.NewObject();
    EtsInsightIntentEntryTestAccess::OnExecuteResult(&env_, obj, result);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    EXPECT_EQ(entry->callback_.get(), nullptr);
}

/**
 * @tc.name: OnExecuteErrorSuccess_0140
 * @tc.desc: Static error callback resolves the native executor and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteErrorSuccess_0140, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareResultDelivery(*entry, capture, InsightIntentReturnMode::CALLBACK);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = reinterpret_cast<ani_long>(entry->GetRaw());
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, obj, nullptr);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->callback_.get(), nullptr);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
}

/**
 * @tc.name: OnExecuteErrorGetNativeExecutorFail_0150
 * @tc.desc: Missing nativeExecutor field prevents error reply.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentEntryTest, OnExecuteErrorGetNativeExecutorFail_0150, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    env_.getFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, obj, nullptr);
    env_.getFieldLongStatus.clear();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = 0;
    EtsInsightIntentEntryTestAccess::OnExecuteError(&env_, obj, nullptr);
}
} // namespace OHOS::AbilityRuntime
