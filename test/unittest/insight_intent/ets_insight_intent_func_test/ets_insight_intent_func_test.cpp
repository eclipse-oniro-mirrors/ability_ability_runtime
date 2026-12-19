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
#include <utility>
#include <vector>

#include "ability_transaction_callback_info.h"
#include "ani.h"
#include "ets_insight_intent_utils.h"
#include "ets_runtime.h"
#include "insight_intent_execute_param.h"
#include "insight_intent_execute_result.h"
#include "insight_intent_executor.h"
#include "insight_intent_executor_info.h"
#include "mock_ani_env.h"
#include "mock_ets_runtime.h"
#include "string_wrapper.h"
#include "want_params.h"

#include "ets_insight_intent_func.h"

extern "C" OHOS::AbilityRuntime::InsightIntentExecutor *OHOS_ETS_Insight_Intent_Func_Create(
    OHOS::AbilityRuntime::Runtime &runtime);

using namespace testing::ext;

namespace OHOS::AbilityRuntime {
class EtsInsightIntentFuncTestAccess {
private:
    std::unique_ptr<EtsInsightIntentFunc> owned_;
    EtsInsightIntentFunc *entry_;

public:
    explicit EtsInsightIntentFuncTestAccess(ETSRuntime &runtime)
        : owned_(std::make_unique<EtsInsightIntentFunc>(runtime)), entry_(owned_.get()),
          state_(entry_->state_), etsObj_(entry_->etsObj_), promiseHelperObj_(entry_->promiseHelperObj_),
          callback_(entry_->callback_), isAsync_(entry_->isAsync_)
    {
    }

    explicit EtsInsightIntentFuncTestAccess(EtsInsightIntentFunc &entry)
        : owned_(nullptr), entry_(&entry), state_(entry_->state_), etsObj_(entry_->etsObj_),
          promiseHelperObj_(entry_->promiseHelperObj_), callback_(entry_->callback_),
          isAsync_(entry_->isAsync_)
    {
    }

    EtsInsightIntentFunc *GetRaw() { return entry_; }
    EtsInsightIntentFunc &operator*() { return *entry_; }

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
    bool CreatePromiseHelper() { return entry_->CreatePromiseHelper(); }
    bool BindPromiseHelperMethods(ani_env *env, ani_class helperCls)
    {
        return entry_->BindPromiseHelperMethods(env, helperCls);
    }
    bool InitPromiseHelperReference(ani_env *env, ani_class helperCls)
    {
        return entry_->InitPromiseHelperReference(env, helperCls);
    }
    bool GetDecodedMethodParam(const std::string &encodedMethodParam,
        AppExecFwk::InsightIntentParam &methodParamInfo) const
    {
        return entry_->GetDecodedMethodParam(encodedMethodParam, methodParamInfo);
    }
    bool GetMethodArg(ani_env *env, ani_object wantParams, ani_method recordGetMethod,
        const std::string &encodedMethodParam, ani_ref &valueRef)
    {
        return entry_->GetMethodArg(env, wantParams, recordGetMethod, encodedMethodParam, valueRef);
    }
    bool BuildMethodArgs(ani_env *env, const std::shared_ptr<InsightIntentExecuteParam> &executeParam,
        std::vector<ani_value> &args)
    {
        return entry_->BuildMethodArgs(env, executeParam, args);
    }
    bool IsVoidReturnType(const std::shared_ptr<InsightIntentExecuteParam> &executeParam) const
    {
        return entry_->IsVoidReturnType(executeParam);
    }
    bool ExecuteInsightIntent(ani_env *env, const std::shared_ptr<InsightIntentExecuteParam> &executeParam,
        bool &isAsync)
    {
        return entry_->ExecuteInsightIntent(env, executeParam, isAsync);
    }
    bool HandleExecuteResult(ani_env *env, ani_ref result, bool &isAsync)
    {
        return entry_->HandleExecuteResult(env, result, isAsync);
    }
    bool HandleVoidExecuteResult() { return entry_->HandleVoidExecuteResult(); }
    bool HandleResultReturnedFromEtsFunc(ani_env *env, ani_ref result, bool isAsync)
    {
        return entry_->HandleResultReturnedFromEtsFunc(env, result, isAsync);
    }
    void ReplyFailedInner(InsightIntentInnerErr innerErr = InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED)
    {
        entry_->ReplyFailedInner(innerErr);
    }
    void ReplySucceededInner(std::shared_ptr<AppExecFwk::InsightIntentExecuteResult> resultCpp)
    {
        entry_->ReplySucceededInner(resultCpp);
    }
    bool ExecuteIntentCheckError() { return entry_->ExecuteIntentCheckError(); }
    static std::unique_ptr<AppExecFwk::ETSNativeReference> LoadEtsCode(
        const InsightIntentExecutorInfo &info, ETSRuntime &runtime)
    {
        return EtsInsightIntentFunc::LoadEtsCode(info, runtime);
    }
    static void ResolvePromiseCbCpp(ani_env *env, ani_object aniObj, ani_ref result)
    {
        EtsInsightIntentFunc::ResolvePromiseCbCpp(env, aniObj, result);
    }
    static void RejectPromiseCbCpp(ani_env *env, ani_object aniObj, ani_ref error)
    {
        EtsInsightIntentFunc::RejectPromiseCbCpp(env, aniObj, error);
    }

    EtsInsightIntentUtils::State &state_;
    std::unique_ptr<AppExecFwk::ETSNativeReference> &etsObj_;
    std::unique_ptr<AppExecFwk::ETSNativeReference> &promiseHelperObj_;
    std::unique_ptr<InsightIntentExecutorAsyncCallback> &callback_;
    bool &isAsync_;
};
namespace {
constexpr const char *BUNDLE_NAME = "com.example.func";
constexpr const char *MODULE_NAME = "entry";
constexpr const char *HAP_PATH = "/data/storage/el1/bundle/func.hap";
constexpr const char *SRC_ENTRANCE = "ets/func/Func";
constexpr const char *FUNC_CLASS_NAME = "@FuncClass";
constexpr const char *EXECUTOR_NAME = "FuncExecutor";
constexpr const char *METHOD_NAME = "doWork";
constexpr uint64_t EXECUTION_ID = 42;
constexpr const char *FUNCTION_UTILS_CLASS_NAME = "utils.AbilityUtils.InsightIntentFunctionUtils";
constexpr const char *ABILITY_UTILS_CLASS_NAME = "utils.AbilityUtils.AbilityUtils";
constexpr const char *RECORD_CLASS_NAME = "std.core.Record";

struct CallbackCapture {
    int callCount = 0;
    AppExecFwk::InsightIntentExecuteResult lastResult;
};

class EtsInsightIntentFuncTest : public testing::Test {
protected:
    void SetUp() override
    {
        g_mockFuncEtsRuntimeState.Reset();
        g_mockFuncEtsRuntimeState.env = &env_;
    }

    void TearDown() override
    {
        if (g_mockFuncEtsRuntimeState.env == &env_) {
            g_mockFuncEtsRuntimeState.Reset();
        }
    }

    InsightIntentExecutorInfo MakeInfo(uint64_t executionId = EXECUTION_ID)
    {
        InsightIntentExecutorInfo info;
        info.hapPath = HAP_PATH;
        info.esmodule = true;
        info.executeParam = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
        info.executeParam->moduleName_ = MODULE_NAME;
        info.executeParam->srcEntrance_ = SRC_ENTRANCE;
        info.executeParam->className_ = FUNC_CLASS_NAME;
        info.executeParam->methodName_ = METHOD_NAME;
        info.executeParam->methodReturnType_ = "String";
        info.executeParam->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
        info.executeParam->bundleName_ = BUNDLE_NAME;
        info.executeParam->insightIntentId_ = executionId;
        info.executeParam->insightIntentName_ = EXECUTOR_NAME;
        return info;
    }

    std::string EncodeParam(const std::string &name, AppExecFwk::ParamType type, bool required)
    {
        AppExecFwk::InsightIntentParam param;
        param.paramName = name;
        param.type = type;
        param.isRequired = required;
        return AppExecFwk::EncodeMethodParam(param);
    }

    std::unique_ptr<EtsInsightIntentFuncTestAccess> InitEntry(const InsightIntentExecutorInfo &info)
    {
        auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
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

    void PrepareDelivery(EtsInsightIntentFuncTestAccess &entry, const std::shared_ptr<CallbackCapture> &capture)
    {
        entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
        entry.callback_ = MakeCallback(capture);
    }

    std::unique_ptr<EtsInsightIntentFuncTestAccess> MakeEntryWithDelivery(const InsightIntentExecutorInfo &info,
        const std::shared_ptr<CallbackCapture> &capture)
    {
        auto entry = InitEntry(info);
        PrepareDelivery(*entry, capture);
        return entry;
    }

    void ExpectReplyFailed(const std::shared_ptr<CallbackCapture> &capture)
    {
        EXPECT_EQ(capture->callCount, 1);
        EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED);
    }

    ETSRuntime runtime_;
    MockInsightIntentAniEnv env_;
};
} // namespace

/**
 * @tc.name: CreateAndExport_0100
 * @tc.desc: Create and the exported ANI symbol return a non-null function executor; legacy overload stays false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, CreateAndExport_0100, TestSize.Level1)
{
    std::unique_ptr<InsightIntentExecutor> first(EtsInsightIntentFunc::Create(runtime_));
    ASSERT_NE(first, nullptr);
    auto *raw = static_cast<EtsInsightIntentFunc *>(first.get());
    EtsInsightIntentFuncTestAccess entry(*raw);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::CREATED);

    std::unique_ptr<InsightIntentExecutor> second(OHOS_ETS_Insight_Intent_Func_Create(runtime_));
    ASSERT_NE(second, nullptr);
    auto *exportedRaw = static_cast<EtsInsightIntentFunc *>(second.get());
    EtsInsightIntentFuncTestAccess exported(*exportedRaw);
    EXPECT_EQ(exported.state_, EtsInsightIntentUtils::State::CREATED);

    auto executeParam = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteIntent(executeParam, std::shared_ptr<NativeReference>(), nullptr, isAsync));
}

/**
 * @tc.name: DestructorDeletesReferences_0200
 * @tc.desc: Destruction releases both the ETS target object and the promise helper global references.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, DestructorDeletesReferences_0200, TestSize.Level1)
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
 * @tc.name: LoadEtsCodeNullParam_0100
 * @tc.desc: Null executeParam returns null without touching the runtime loader.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, LoadEtsCodeNullParam_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam = nullptr;
    EXPECT_EQ(EtsInsightIntentFuncTestAccess::LoadEtsCode(info, runtime_), nullptr);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: LoadEtsCodeBuildsSrcEntrance_0200
 * @tc.desc: LoadEtsCode appends className_ to srcEntrance and forwards module, hap and esmodule settings.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, LoadEtsCodeBuildsSrcEntrance_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->moduleName_ = "com.example.module";
    info.executeParam->srcEntrance_ = "ets/func/Func";
    info.executeParam->className_ = "@Class";
    auto reference = EtsInsightIntentFuncTestAccess::LoadEtsCode(info, runtime_);
    ASSERT_NE(reference, nullptr);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.moduleName, "com.example.module");
    EXPECT_EQ(g_mockFuncEtsRuntimeState.modulePath, "com.example.module");
    EXPECT_EQ(g_mockFuncEtsRuntimeState.hapPath, HAP_PATH);
    EXPECT_TRUE(g_mockFuncEtsRuntimeState.esmodule);
    EXPECT_FALSE(g_mockFuncEtsRuntimeState.useCommonChunk);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.srcEntrance, "ets/func/Func:@Class");
}

/**
 * @tc.name: InitSuccess_0100
 * @tc.desc: Init loads ETS code, binds promise helper callbacks, creates helper reference and stores executor pointer.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitSuccess_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.srcEntrance, std::string(SRC_ENTRANCE) + ":" + FUNC_CLASS_NAME);
    ASSERT_NE(entry->etsObj_, nullptr);
    ASSERT_NE(entry->etsObj_->aniObj, nullptr);
    ASSERT_NE(entry->promiseHelperObj_, nullptr);
    ASSERT_NE(entry->promiseHelperObj_->aniCls, nullptr);
    ASSERT_NE(entry->promiseHelperObj_->aniObj, nullptr);
    ASSERT_NE(entry->promiseHelperObj_->aniRef, nullptr);
    EXPECT_EQ(env_.setFieldLongStatus.size(), 0);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(entry->promiseHelperObj_->aniObj).numbers.at("nativeExecutor"),
        reinterpret_cast<ani_long>(entry->GetRaw()));
    std::vector<std::string> expected = {"nativeOnExecuteResult", "nativeOnExecuteError"};
    EXPECT_TRUE(env_.boundMethodNames == expected);
    EXPECT_EQ(env_.globalRefCreateCalls, 1);
    EXPECT_EQ(env_.globalRefDeleteCalls, 0);
}

/**
 * @tc.name: InitRejectedNotCreated_0100
 * @tc.desc: Init requires CREATED state and a repeated Init after success is rejected.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitRejectedNotCreated_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    entry->state_ = EtsInsightIntentUtils::State::INITIALIZED;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);

    auto first = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    ASSERT_TRUE(first->Init(info));
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_FALSE(first->Init(info));
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 1);
}

/**
 * @tc.name: InitNullExecuteParam_0200
 * @tc.desc: Null executeParam is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitNullExecuteParam_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam = nullptr;
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: InitNullEnv_0300
 * @tc.desc: Missing ANI environment is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitNullEnv_0300, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    g_mockFuncEtsRuntimeState.env = nullptr;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 0);
}

/**
 * @tc.name: InitLoadModuleFail_0400
 * @tc.desc: Failed module loading is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitLoadModuleFail_0400, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    g_mockFuncEtsRuntimeState.loadModuleFail = true;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(g_mockFuncEtsRuntimeState.loadModuleCalls, 1);
    EXPECT_EQ(entry->etsObj_.get(), nullptr);
}

/**
 * @tc.name: InitHelperFindClassFail_0500
 * @tc.desc: Failure to resolve InsightIntentFunctionUtils aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperFindClassFail_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.findClassStatus[FUNCTION_UTILS_CLASS_NAME] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ASSERT_NE(entry->etsObj_, nullptr);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
}

/**
 * @tc.name: InitHelperBindFail_0600
 * @tc.desc: Failed native method binding on the promise helper aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperBindFail_0600, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.bindNativeMethodsStatus = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
    EXPECT_EQ(env_.bindNativeMethodsCalls, 1);
}

/**
 * @tc.name: InitHelperBindAlreadyBinded_0610
 * @tc.desc: ANI_ALREADY_BINDED is accepted for promise helper method binding.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperBindAlreadyBinded_0610, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.bindNativeMethodsStatus = ANI_ALREADY_BINDED;
    ASSERT_TRUE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INITIALIZED);
    ASSERT_NE(entry->promiseHelperObj_, nullptr);
}

/**
 * @tc.name: InitHelperCtorFail_0700
 * @tc.desc: Failure to find the promise helper constructor aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperCtorFail_0700, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.findMethodStatus["<ctor>"] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
}

/**
 * @tc.name: InitHelperNewFail_0800
 * @tc.desc: Failed promise helper object creation aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperNewFail_0800, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.objectNewStatus = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
}

/**
 * @tc.name: InitHelperGlobalRefFail_0900
 * @tc.desc: Failed global reference creation for the promise helper aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperGlobalRefFail_0900, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.globalRefCreateStatus = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
}

/**
 * @tc.name: InitHelperSetExecutorFail_1000
 * @tc.desc: Failed nativeExecutor assignment removes the created global reference and aborts Init.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitHelperSetExecutorFail_1000, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    env_.setFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EXPECT_FALSE(entry->Init(info));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry->promiseHelperObj_.get(), nullptr);
    EXPECT_EQ(env_.globalRefCreateCalls, 1);
    EXPECT_EQ(env_.globalRefDeleteCalls, 1);
}

/**
 * @tc.name: CreatePromiseHelperNullEnv_0300
 * @tc.desc: CreatePromiseHelper rejects a null ANI environment.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, CreatePromiseHelperNullEnv_0300, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    g_mockFuncEtsRuntimeState.env = nullptr;
    EXPECT_FALSE(entry.CreatePromiseHelper());
}

/**
 * @tc.name: CreatePromiseHelperFindClassFail_0400
 * @tc.desc: CreatePromiseHelper returns false when the helper class lookup fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, CreatePromiseHelperFindClassFail_0400, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    env_.findClassStatus[FUNCTION_UTILS_CLASS_NAME] = ANI_ERROR;
    EXPECT_FALSE(entry.CreatePromiseHelper());
}

/**
 * @tc.name: BindPromiseHelperMethodsInvalidArgs_0100
 * @tc.desc: BindPromiseHelperMethods rejects null env or null class.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BindPromiseHelperMethodsInvalidArgs_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    EXPECT_FALSE(entry.BindPromiseHelperMethods(nullptr, nullptr));
    EXPECT_FALSE(entry.BindPromiseHelperMethods(&env_, nullptr));
    EXPECT_FALSE(entry.BindPromiseHelperMethods(nullptr, reinterpret_cast<ani_class>(1)));
}

/**
 * @tc.name: InitPromiseHelperReferenceInvalidArgs_0200
 * @tc.desc: InitPromiseHelperReference rejects null env or null class.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, InitPromiseHelperReferenceInvalidArgs_0200, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    EXPECT_FALSE(entry.InitPromiseHelperReference(nullptr, nullptr));
    EXPECT_FALSE(entry.InitPromiseHelperReference(&env_, nullptr));
    EXPECT_FALSE(entry.InitPromiseHelperReference(nullptr, reinterpret_cast<ani_class>(1)));
}

/**
 * @tc.name: HandleExecuteIntentRejectedState_0100
 * @tc.desc: HandleExecuteIntent requires INITIALIZED state and leaves CREATED state untouched.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentRejectedState_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = std::make_unique<EtsInsightIntentFuncTestAccess>(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::CREATED);
    EXPECT_EQ(env_.staticRefCalls, 0);
    EXPECT_EQ(env_.staticVoidCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentNullCallback_0200
 * @tc.desc: Null callback is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentNullCallback_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, nullptr, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleExecuteIntentEmptyCallback_0210
 * @tc.desc: Callback without pushed handlers is treated as empty and rejected.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentEmptyCallback_0210, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    std::unique_ptr<InsightIntentExecutorAsyncCallback> callback(
        InsightIntentExecutorAsyncCallback::Create());
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, std::move(callback), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleExecuteIntentNullParam_0300
 * @tc.desc: Null executeParam is rejected and state becomes INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentNullParam_0300, TestSize.Level1)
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
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentNullIntentParam_0400, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    info.executeParam->insightIntentParam_ = nullptr;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
}

/**
 * @tc.name: HandleExecuteIntentNullEnv_0500
 * @tc.desc: Missing ANI environment replies failure through callback and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentNullEnv_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    g_mockFuncEtsRuntimeState.env = nullptr;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 0);
    EXPECT_EQ(env_.staticVoidCalls, 0);
}

/**
 * @tc.name: HandleExecuteIntentNullEtsObj_0600
 * @tc.desc: Missing ETS object replies failure through callback and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentNullEtsObj_0600, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    entry->etsObj_.reset();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteIntentSyncSuccess_0700
 * @tc.desc: End-to-end synchronous function execution delivers an empty result with OK inner error.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentSyncSuccess_0700, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.staticRefResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = true;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_FALSE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    EXPECT_EQ(env_.staticRefCalls, 1);
    EXPECT_EQ(env_.staticRefACalls, 0);
    EXPECT_EQ(env_.isPromiseCalls, 1);
}

/**
 * @tc.name: HandleExecuteIntentAsyncSuccess_0800
 * @tc.desc: End-to-end promise function execution forwards the promise to callPromise and sets isAsync.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentAsyncSuccess_0800, TestSize.Level1)
{
    auto info = MakeInfo();
    auto entry = InitEntry(info);
    env_.isPromiseValue = ANI_TRUE;
    ani_ref promise = env_.NewObject();
    env_.staticRefResult = promise;
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_TRUE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTING);
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(env_.callPromiseCalls, 1);
    EXPECT_EQ(env_.lastPromiseArg, promise);
}

/**
 * @tc.name: HandleExecuteIntentVoidSuccess_0810
 * @tc.desc: End-to-end void function returns an empty WantParams result and completes execution.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteIntentVoidSuccess_0810, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodReturnType_ = "void";
    auto entry = InitEntry(info);
    auto capture = std::make_shared<CallbackCapture>();
    bool isAsync = false;
    ASSERT_TRUE(entry->HandleExecuteIntent(info.executeParam, nullptr, MakeCallback(capture), isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(env_.staticVoidCalls, 1);
    EXPECT_EQ(env_.staticVoidACalls, 0);
}

/**
 * @tc.name: GetDecodedMethodParamValid_0100
 * @tc.desc: EncodeMethodParam output is decoded back into the same parameter definition.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetDecodedMethodParamValid_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    AppExecFwk::InsightIntentParam param;
    const std::string encoded = EncodeParam("city", AppExecFwk::ParamType::STRING, true);
    ASSERT_TRUE(entry.GetDecodedMethodParam(encoded, param));
    EXPECT_EQ(param.paramName, "city");
    EXPECT_EQ(param.type, AppExecFwk::ParamType::STRING);
    EXPECT_TRUE(param.isRequired);
}

/**
 * @tc.name: GetDecodedMethodParamInvalid_0110
 * @tc.desc: Malformed and empty encoded definitions are rejected.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetDecodedMethodParamInvalid_0110, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    AppExecFwk::InsightIntentParam param;
    EXPECT_FALSE(entry.GetDecodedMethodParam(std::string("name") + METHOD_PARAM_SEPARATOR + "1", param));
    EXPECT_FALSE(entry.GetDecodedMethodParam("", param));
}

/**
 * @tc.name: GetMethodArgDecodeFail_0100
 * @tc.desc: GetMethodArg fails when the encoded parameter definition is invalid.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgDecodeFail_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_ref valueRef = nullptr;
    const std::string encoded = std::string("name") + METHOD_PARAM_SEPARATOR + "bad";
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(), encoded, valueRef));
}

/**
 * @tc.name: GetMethodArgKeyStringFail_0110
 * @tc.desc: GetMethodArg fails when creating the ANI key string fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgKeyStringFail_0110, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_ref valueRef = nullptr;
    env_.stringNewStatus = ANI_ERROR;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::STRING, true), valueRef));
}

/**
 * @tc.name: GetMethodArgRecordGetFail_0120
 * @tc.desc: GetMethodArg fails when the Record $_get call fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgRecordGetFail_0120, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_ref valueRef = nullptr;
    env_.recordGetStatus = ANI_ERROR;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::STRING, true), valueRef));
}

/**
 * @tc.name: GetMethodArgRequiredMissing_0130
 * @tc.desc: Required parameter absent in the Record makes GetMethodArg fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgRequiredMissing_0130, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_ref valueRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("missing", AppExecFwk::ParamType::STRING, true), valueRef));
    EXPECT_EQ(valueRef, nullptr);
}

/**
 * @tc.name: GetMethodArgOptionalMissing_0140
 * @tc.desc: Optional parameter absent in the Record is allowed with a null value reference.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgOptionalMissing_0140, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_ref valueRef = nullptr;
    EXPECT_TRUE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("optional", AppExecFwk::ParamType::STRING, false), valueRef));
    EXPECT_EQ(valueRef, nullptr);
}

/**
 * @tc.name: GetMethodArgUndefinedValue_0150
 * @tc.desc: Undefined property is treated as missing for required and optional parameters.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgUndefinedValue_0150, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["undef"] = env_.Undefined();
    ani_ref requiredRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("undef", AppExecFwk::ParamType::STRING, true), requiredRef));
    ani_ref optionalRef = nullptr;
    EXPECT_TRUE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("undef", AppExecFwk::ParamType::STRING, false), optionalRef));
    EXPECT_EQ(optionalRef, env_.Undefined());
}

/**
 * @tc.name: GetMethodArgUndefinedCheckFail_0160
 * @tc.desc: Failed Reference_IsUndefined check makes GetMethodArg fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgUndefinedCheckFail_0160, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["name"] = env_.NewString("abc");
    ani_ref valueRef = nullptr;
    env_.refIsUndefinedStatus = ANI_ERROR;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::STRING, true), valueRef));
}

/**
 * @tc.name: GetMethodArgTypeMismatch_0170
 * @tc.desc: Value whose type does not match the declared parameter type fails validation.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgTypeMismatch_0170, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["name"] = env_.NewString("abc");
    ani_ref valueRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::NUMBER, true), valueRef));
}

/**
 * @tc.name: GetMethodArgTypeValidationSuccess_0180
 * @tc.desc: All declared parameter types accept their matching ANI runtime types.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgTypeValidationSuccess_0180, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    const std::vector<std::pair<AppExecFwk::ParamType, std::string>> cases = {
        {AppExecFwk::ParamType::STRING, "std.core.String"},
        {AppExecFwk::ParamType::NUMBER, "std.core.Int"},
        {AppExecFwk::ParamType::NUMBER, "std.core.Long"},
        {AppExecFwk::ParamType::NUMBER, "std.core.Short"},
        {AppExecFwk::ParamType::NUMBER, "std.core.Float"},
        {AppExecFwk::ParamType::NUMBER, "std.core.Double"},
        {AppExecFwk::ParamType::INTEGER, "std.core.Int"},
        {AppExecFwk::ParamType::INTEGER, "std.core.Long"},
        {AppExecFwk::ParamType::INTEGER, "std.core.Short"},
        {AppExecFwk::ParamType::BOOLEAN, "std.core.Boolean"},
        {AppExecFwk::ParamType::OBJECT, "std.core.Record"},
        {AppExecFwk::ParamType::ARRAY, "std.core.Array"},
    };
    for (const auto &item : cases) {
        ani_object value = item.first == AppExecFwk::ParamType::STRING ?
            reinterpret_cast<ani_object>(env_.NewString("v")) : env_.NewTypedObject(item.second);
        MockInsightIntentAniEnv::Get(record).properties["arg"] = value;
        ani_ref valueRef = nullptr;
        ASSERT_TRUE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
            EncodeParam("arg", item.first, true), valueRef)) << item.second;
        EXPECT_EQ(valueRef, static_cast<ani_ref>(value));
    }
}

/**
 * @tc.name: GetMethodArgUnknownTypeSkipsValidation_0190
 * @tc.desc: UNKNOWN parameter type skips instanceof validation and accepts any value.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgUnknownTypeSkipsValidation_0190, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    ani_object value = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["any"] = value;
    ani_ref valueRef = nullptr;
    ASSERT_TRUE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("any", AppExecFwk::ParamType::UNKNOWN, true), valueRef));
    EXPECT_EQ(valueRef, value);
}

/**
 * @tc.name: GetMethodArgFindClassFail_0200
 * @tc.desc: Failure to resolve the expected type class makes type validation fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgFindClassFail_0200, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["name"] = env_.NewString("abc");
    env_.findClassStatus["std.core.String"] = ANI_ERROR;
    ani_ref valueRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::STRING, true), valueRef));
}

/**
 * @tc.name: GetMethodArgInstanceOfFail_0210
 * @tc.desc: Failed Object_InstanceOf call makes type validation fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgInstanceOfFail_0210, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["name"] = env_.NewString("abc");
    env_.instanceOfStatus = ANI_ERROR;
    ani_ref valueRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("name", AppExecFwk::ParamType::STRING, true), valueRef));
}

/**
 * @tc.name: GetMethodArgStringValueAsNumber_0220
 * @tc.desc: String value fails NUMBER validation through every numeric class check.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, GetMethodArgStringValueAsNumber_0220, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    ani_object record = env_.NewObject();
    MockInsightIntentAniEnv::Get(record).properties["num"] = env_.NewString("abc");
    ani_ref valueRef = nullptr;
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("num", AppExecFwk::ParamType::NUMBER, true), valueRef));
    EXPECT_FALSE(entry.GetMethodArg(&env_, record, env_.RecordGetMethod(),
        EncodeParam("num", AppExecFwk::ParamType::INTEGER, true), valueRef));
}

/**
 * @tc.name: BuildMethodArgsInvalidArgs_0100
 * @tc.desc: BuildMethodArgs rejects null env, null executeParam and null insightIntentParam_.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsInvalidArgs_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(nullptr, param, args));
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, nullptr, args));
    param->insightIntentParam_ = nullptr;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: BuildMethodArgsWrapFail_0110
 * @tc.desc: Failed WantParams wrapping makes BuildMethodArgs fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsWrapFail_0110, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    param->insightIntentParam_->SetParam("name", AAFwk::String::Box("v"));
    env_.objectNewStatus = ANI_ERROR;
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: BuildMethodArgsFindRecordClassFail_0120
 * @tc.desc: Failure to resolve Record during BuildMethodArgs returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsFindRecordClassFail_0120, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    env_.findClassStatus[RECORD_CLASS_NAME] = ANI_ERROR;
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: BuildMethodArgsFindRecordMethodFail_0130
 * @tc.desc: Failure to resolve Record $_get during BuildMethodArgs returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsFindRecordMethodFail_0130, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    env_.findMethodStatus["$_get"] = ANI_NOT_FOUND;
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: BuildMethodArgsEmptyParams_0140
 * @tc.desc: BuildMethodArgs succeeds with zero arguments when no method params are declared.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsEmptyParams_0140, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    std::vector<ani_value> args;
    ASSERT_TRUE(entry.BuildMethodArgs(&env_, param, args));
    EXPECT_TRUE(args.empty());
}

/**
 * @tc.name: BuildMethodArgsRequiredAndOptional_0150
 * @tc.desc: BuildMethodArgs resolves supplied required param and keeps optional missing param as null reference.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsRequiredAndOptional_0150, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    param->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    param->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::STRING, true));
    param->methodParams_.push_back(EncodeParam("optional", AppExecFwk::ParamType::STRING, false));
    std::vector<ani_value> args;
    ASSERT_TRUE(entry.BuildMethodArgs(&env_, param, args));
    ASSERT_EQ(args.size(), 2U);
    ASSERT_NE(args[0].r, nullptr);
    EXPECT_TRUE(MockInsightIntentAniEnv::Get(args[0].r).isString);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(args[0].r).text, "value");
    EXPECT_EQ(args[1].r, nullptr);
    EXPECT_EQ(env_.recordGetCalls, 2);
}

/**
 * @tc.name: BuildMethodArgsRequiredMissing_0160
 * @tc.desc: Missing required parameter makes BuildMethodArgs fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsRequiredMissing_0160, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    param->methodParams_.push_back(EncodeParam("missing", AppExecFwk::ParamType::STRING, true));
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: BuildMethodArgsInvalidEncodedParam_0170
 * @tc.desc: Invalid encoded parameter definition makes BuildMethodArgs fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, BuildMethodArgsInvalidEncodedParam_0170, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    param->insightIntentParam_ = std::make_shared<AAFwk::WantParams>();
    param->methodParams_.push_back(std::string("bad") + METHOD_PARAM_SEPARATOR + "1");
    std::vector<ani_value> args;
    EXPECT_FALSE(entry.BuildMethodArgs(&env_, param, args));
}

/**
 * @tc.name: IsVoidReturnTypeCases_0100
 * @tc.desc: IsVoidReturnType handles null, empty, void and non-void return types.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, IsVoidReturnTypeCases_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    EXPECT_FALSE(entry.IsVoidReturnType(nullptr));
    auto param = std::make_shared<AppExecFwk::InsightIntentExecuteParam>();
    EXPECT_FALSE(entry.IsVoidReturnType(param));
    param->methodReturnType_ = "void";
    EXPECT_TRUE(entry.IsVoidReturnType(param));
    param->methodReturnType_ = "String";
    EXPECT_FALSE(entry.IsVoidReturnType(param));
}

/**
 * @tc.name: ExecuteInsightIntentBuildArgsFail_0100
 * @tc.desc: BuildMethodArgs failure in ExecuteInsightIntent replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentBuildArgsFail_0100, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->insightIntentParam_ = nullptr;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: ExecuteInsightIntentNullEnv_0110
 * @tc.desc: Null env in ExecuteInsightIntent fails during argument building.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentNullEnv_0110, TestSize.Level1)
{
    auto info = MakeInfo();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(nullptr, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: ExecuteInsightIntentNullParam_0120
 * @tc.desc: Null executeParam in ExecuteInsightIntent fails during argument building.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentNullParam_0120, TestSize.Level1)
{
    auto info = MakeInfo();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, nullptr, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: ExecuteInsightIntentFindStaticMethodFail_0200
 * @tc.desc: Failure to resolve the target static method replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentFindStaticMethodFail_0200, TestSize.Level1)
{
    auto info = MakeInfo();
    env_.findStaticMethodStatus[METHOD_NAME] = ANI_NOT_FOUND;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 0);
    EXPECT_EQ(env_.staticVoidCalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentStaticMethodNull_0210
 * @tc.desc: Null static method handle from lookup replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentStaticMethodNull_0210, TestSize.Level1)
{
    auto info = MakeInfo();
    env_.staticMethodReturnNull = true;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: ExecuteInsightIntentVoidNoArgs_0300
 * @tc.desc: Void static method without arguments calls Class_CallStaticMethod_Void and completes.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentVoidNoArgs_0300, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodReturnType_ = "void";
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = true;
    ASSERT_TRUE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(env_.staticVoidCalls, 1);
    EXPECT_EQ(env_.staticVoidACalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentVoidWithArgs_0310
 * @tc.desc: Void static method with arguments calls Class_CallStaticMethod_Void_A with resolved argument values.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentVoidWithArgs_0310, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodReturnType_ = "void";
    info.executeParam->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::STRING, true));
    info.executeParam->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    ASSERT_TRUE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.staticVoidCalls, 0);
    EXPECT_EQ(env_.staticVoidACalls, 1);
    EXPECT_TRUE(env_.lastStaticCallHadArgs);
    ASSERT_NE(env_.lastStaticCallFirstArg, nullptr);
    EXPECT_TRUE(MockInsightIntentAniEnv::Get(env_.lastStaticCallFirstArg).isString);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(env_.lastStaticCallFirstArg).text, "value");
}

/**
 * @tc.name: ExecuteInsightIntentVoidCallFail_0320
 * @tc.desc: Failure from Class_CallStaticMethod_Void replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentVoidCallFail_0320, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodReturnType_ = "void";
    env_.staticVoidCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticVoidCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentVoidArgsCallFail_0330
 * @tc.desc: Failure from Class_CallStaticMethod_Void_A replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentVoidArgsCallFail_0330, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodReturnType_ = "void";
    info.executeParam->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::STRING, true));
    info.executeParam->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    env_.staticVoidCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticVoidACalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentRefNoArgs_0400
 * @tc.desc: Non-void static method without arguments calls Class_CallStaticMethod_Ref and returns sync result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentRefNoArgs_0400, TestSize.Level1)
{
    auto info = MakeInfo();
    env_.staticRefResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    ASSERT_TRUE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    EXPECT_EQ(env_.staticRefCalls, 1);
    EXPECT_EQ(env_.staticRefACalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentRefWithArgs_0410
 * @tc.desc: Non-void static method with arguments calls Class_CallStaticMethod_Ref_A with resolved values.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentRefWithArgs_0410, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::STRING, true));
    info.executeParam->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    env_.staticRefResult = env_.NewObject();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    ASSERT_TRUE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(env_.staticRefCalls, 0);
    EXPECT_EQ(env_.staticRefACalls, 1);
    EXPECT_TRUE(env_.lastStaticCallHadArgs);
    ASSERT_NE(env_.lastStaticCallFirstArg, nullptr);
    EXPECT_TRUE(MockInsightIntentAniEnv::Get(env_.lastStaticCallFirstArg).isString);
    EXPECT_EQ(MockInsightIntentAniEnv::Get(env_.lastStaticCallFirstArg).text, "value");
}

/**
 * @tc.name: ExecuteInsightIntentRefCallFail_0420
 * @tc.desc: Failure from Class_CallStaticMethod_Ref replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentRefCallFail_0420, TestSize.Level1)
{
    auto info = MakeInfo();
    env_.staticRefCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentRefResultNull_0430
 * @tc.desc: Null result reference from Class_CallStaticMethod_Ref replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentRefResultNull_0430, TestSize.Level1)
{
    auto info = MakeInfo();
    env_.staticRefResult = nullptr;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentRefArgsCallFail_0440
 * @tc.desc: Failure from Class_CallStaticMethod_Ref_A replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentRefArgsCallFail_0440, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::STRING, true));
    info.executeParam->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    env_.staticRefCallStatus = ANI_ERROR;
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefACalls, 1);
}

/**
 * @tc.name: ExecuteInsightIntentArgsRequiredMissing_0500
 * @tc.desc: Missing required method argument aborts ExecuteInsightIntent through BuildMethodArgs.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentArgsRequiredMissing_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodParams_.push_back(EncodeParam("missing", AppExecFwk::ParamType::STRING, true));
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 0);
}

/**
 * @tc.name: ExecuteInsightIntentArgTypeMismatch_0510
 * @tc.desc: Method argument type mismatch aborts ExecuteInsightIntent through BuildMethodArgs.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ExecuteInsightIntentArgTypeMismatch_0510, TestSize.Level1)
{
    auto info = MakeInfo();
    info.executeParam->methodParams_.push_back(EncodeParam("name", AppExecFwk::ParamType::BOOLEAN, true));
    info.executeParam->insightIntentParam_->SetParam("name", AAFwk::String::Box("value"));
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    bool isAsync = false;
    EXPECT_FALSE(entry->ExecuteInsightIntent(&env_, info.executeParam, isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.staticRefCalls, 0);
}

/**
 * @tc.name: HandleExecuteResultNullInputs_0100
 * @tc.desc: Null env and null result are rejected by HandleExecuteResult.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultNullInputs_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto first = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, first);
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(nullptr, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(first);

    auto second = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, second);
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, nullptr, isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(second);
}

/**
 * @tc.name: HandleExecuteResultFindAbilityUtilsFail_0200
 * @tc.desc: Failure to resolve AbilityUtils class replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultFindAbilityUtilsFail_0200, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.findClassStatus[ABILITY_UTILS_CLASS_NAME] = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteResultFindIsPromiseFail_0210
 * @tc.desc: Failure to resolve isPromise static method replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultFindIsPromiseFail_0210, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.findStaticMethodStatus["isPromise"] = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteResultIsPromiseCallFail_0220
 * @tc.desc: Failed isPromise invocation replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultIsPromiseCallFail_0220, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.isPromiseCallStatus = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.isPromiseCalls, 1);
}

/**
 * @tc.name: HandleExecuteResultSyncSuccess_0300
 * @tc.desc: Non-promise result follows the synchronous delivery path and returns the method result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultSyncSuccess_0300, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.isPromiseValue = ANI_FALSE;
    env_.objectNewWantParams.SetParam("value", AAFwk::String::Box("ok"));
    bool isAsync = true;
    EXPECT_TRUE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_FALSE(isAsync);
    EXPECT_FALSE(entry.isAsync_);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(capture->lastResult.result->GetStringParam("value"), "ok");
}

/**
 * @tc.name: HandleExecuteResultPromiseHelperNull_0400
 * @tc.desc: Promise result without a promise helper replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultPromiseHelperNull_0400, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.isPromiseValue = ANI_TRUE;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteResultPromiseHelperClsNull_0410
 * @tc.desc: Promise helper with null ANI class replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultPromiseHelperClsNull_0410, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    entry.promiseHelperObj_ = std::make_unique<AppExecFwk::ETSNativeReference>();
    entry.promiseHelperObj_->aniCls = nullptr;
    entry.promiseHelperObj_->aniObj = env_.NewObject();
    env_.isPromiseValue = ANI_TRUE;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteResultPromiseHelperObjNull_0420
 * @tc.desc: Promise helper with null ANI object replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultPromiseHelperObjNull_0420, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    entry.promiseHelperObj_ = std::make_unique<AppExecFwk::ETSNativeReference>();
    entry.promiseHelperObj_->aniCls = reinterpret_cast<ani_class>(1);
    entry.promiseHelperObj_->aniObj = nullptr;
    env_.isPromiseValue = ANI_TRUE;
    bool isAsync = false;
    EXPECT_FALSE(entry.HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: HandleExecuteResultFindCallPromiseFail_0500
 * @tc.desc: Failure to resolve callPromise on the promise helper replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultFindCallPromiseFail_0500, TestSize.Level1)
{
    auto info = MakeInfo();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    env_.isPromiseValue = ANI_TRUE;
    env_.findMethodStatus["callPromise"] = ANI_NOT_FOUND;
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.callPromiseCalls, 0);
}

/**
 * @tc.name: HandleExecuteResultCallPromiseVoidFail_0510
 * @tc.desc: Failed callPromise call on the promise helper replies failure and returns false.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultCallPromiseVoidFail_0510, TestSize.Level1)
{
    auto info = MakeInfo();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    env_.isPromiseValue = ANI_TRUE;
    env_.callPromiseStatus = ANI_ERROR;
    bool isAsync = false;
    EXPECT_FALSE(entry->HandleExecuteResult(&env_, env_.NewObject(), isAsync));
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::INVALID);
    ExpectReplyFailed(capture);
    EXPECT_EQ(env_.callPromiseCalls, 1);
}

/**
 * @tc.name: HandleExecuteResultPromiseSuccess_0600
 * @tc.desc: Promise result resolves the helper callPromise method and marks isAsync.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleExecuteResultPromiseSuccess_0600, TestSize.Level1)
{
    auto info = MakeInfo();
    auto capture = std::make_shared<CallbackCapture>();
    auto entry = MakeEntryWithDelivery(info, capture);
    env_.isPromiseValue = ANI_TRUE;
    ani_ref promise = env_.NewObject();
    bool isAsync = false;
    EXPECT_TRUE(entry->HandleExecuteResult(&env_, promise, isAsync));
    EXPECT_TRUE(isAsync);
    EXPECT_TRUE(entry->isAsync_);
    EXPECT_EQ(entry->state_, EtsInsightIntentUtils::State::EXECUTING);
    EXPECT_EQ(capture->callCount, 0);
    EXPECT_EQ(env_.callPromiseCalls, 1);
    EXPECT_EQ(env_.lastPromiseArg, promise);
}

/**
 * @tc.name: HandleVoidExecuteResultSuccess_0100
 * @tc.desc: HandleVoidExecuteResult creates an empty successful result and marks execution done.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleVoidExecuteResultSuccess_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    EXPECT_TRUE(entry.HandleVoidExecuteResult());
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_TRUE(capture->lastResult.result->GetParams().empty());
    EXPECT_EQ(entry.callback_.get(), nullptr);
}

/**
 * @tc.name: HandleResultReturnedNullArgs_0100
 * @tc.desc: Null env or result makes HandleResultReturnedFromEtsFunc fail and mark state INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedNullArgs_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(nullptr, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);

    entry.state_ = EtsInsightIntentUtils::State::EXECUTING;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, nullptr, false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordClassFail_0200
 * @tc.desc: Sync result fails when the Record class lookup in CreateMethodResultRecord fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordClassFail_0200, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.findClassStatus[RECORD_CLASS_NAME] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordCtorFail_0210
 * @tc.desc: Sync result fails when the Record constructor lookup fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordCtorFail_0210, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.findMethodStatus["<ctor>"] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordSetMethodFail_0220
 * @tc.desc: Sync result fails when the Record $_set method lookup fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordSetMethodFail_0220, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.findMethodStatus["$_set"] = ANI_NOT_FOUND;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordNewFail_0230
 * @tc.desc: Sync result fails when Object_New for the Record wrapper fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordNewFail_0230, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.objectNewStatus = ANI_ERROR;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordKeyStringFail_0240
 * @tc.desc: Sync result fails when creating the methodResult key string fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordKeyStringFail_0240, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.stringNewStatus = ANI_ERROR;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedRecordSetCallFail_0250
 * @tc.desc: Sync result fails when Record $_set invocation fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedRecordSetCallFail_0250, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.recordSetStatus = ANI_ERROR;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedUnwrapFail_0300
 * @tc.desc: Failed WantParams unwrapping aborts result delivery and marks state INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedUnwrapFail_0300, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.unwrapSuccess = ANI_FALSE;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, env_.NewObject(), false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedInteractionFail_0310
 * @tc.desc: Invalid interactionInfo type in the result object makes result delivery fail.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedInteractionFail_0310, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    ani_object result = env_.NewObject();
    ani_object intentObj = env_.NewObject();
    ani_object uiObj = env_.NewObject();
    MockInsightIntentAniEnv::Get(uiObj).properties["interactionUIType"] = env_.NewString("UNSUPPORTED");
    MockInsightIntentAniEnv::Get(intentObj).properties["interactionUI"] = uiObj;
    MockInsightIntentAniEnv::Get(result).properties["interactionInfo"] = intentObj;
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, result, false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: HandleResultReturnedInteractionSuccess_0320
 * @tc.desc: Valid TEXT interactionInfo is unwrapped into the execution result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedInteractionSuccess_0320, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    ani_object result = env_.NewObject();
    ani_object intentObj = env_.NewObject();
    ani_object uiObj = env_.NewObject();
    MockInsightIntentAniEnv::Get(uiObj).properties["interactionUIType"] = env_.NewString("TEXT");
    MockInsightIntentAniEnv::Get(intentObj).properties["interactionUI"] = uiObj;
    MockInsightIntentAniEnv::Get(result).properties["interactionInfo"] = intentObj;
    EXPECT_TRUE(entry.HandleResultReturnedFromEtsFunc(&env_, result, false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    EXPECT_NE(capture->lastResult.interactionInfo, nullptr);
}

/**
 * @tc.name: HandleResultReturnedSyncSuccess_0400
 * @tc.desc: Sync result creates the methodResult Record wrapper and delivers the unwrapped WantParams.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedSyncSuccess_0400, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.objectNewWantParams.SetParam("value", AAFwk::String::Box("ok"));
    ani_ref result = env_.NewObject();
    EXPECT_TRUE(entry.HandleResultReturnedFromEtsFunc(&env_, result, false));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTATION_DONE);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(capture->lastResult.result->GetStringParam("value"), "ok");
    EXPECT_EQ(entry.callback_.get(), nullptr);
}

/**
 * @tc.name: HandleResultReturnedAsyncSuccess_0410
 * @tc.desc: Async result unwraps the object directly and replies through the async callback.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedAsyncSuccess_0410, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    ani_ref result = env_.NewObject();
    MockInsightIntentAniEnv::Get(result).wantParams.SetParam("asyncValue", AAFwk::String::Box("ok"));
    EXPECT_TRUE(entry.HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::EXECUTING);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(capture->lastResult.result->GetStringParam("asyncValue"), "ok");
    EXPECT_EQ(entry.callback_.get(), nullptr);
}

/**
 * @tc.name: HandleResultReturnedAsyncUnwrapFail_0420
 * @tc.desc: Async result failing WantParams unwrapping marks state INVALID without invoking the callback.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, HandleResultReturnedAsyncUnwrapFail_0420, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    env_.unwrapSuccess = ANI_FALSE;
    ani_ref result = env_.NewObject();
    EXPECT_FALSE(entry.HandleResultReturnedFromEtsFunc(&env_, result, true));
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(capture->callCount, 0);
}

/**
 * @tc.name: ResolvePromiseInvalidInputs_0100
 * @tc.desc: ResolvePromiseCbCpp ignores null env, obj or result input.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ResolvePromiseInvalidInputs_0100, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    ani_object result = env_.NewObject();
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(nullptr, obj, result);
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, nullptr, result);
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, obj, nullptr);
    EXPECT_EQ(env_.getFieldLongStatus.size(), 0);
}

/**
 * @tc.name: ResolvePromiseGetExecutorFail_0110
 * @tc.desc: ResolvePromiseCbCpp returns when nativeExecutor field read fails or field is missing.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ResolvePromiseGetExecutorFail_0110, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    ani_object result = env_.NewObject();
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, obj, result);
    env_.getFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, obj, result);
}

/**
 * @tc.name: ResolvePromiseNullExecutor_0120
 * @tc.desc: Zero nativeExecutor pointer is ignored by ResolvePromiseCbCpp.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ResolvePromiseNullExecutor_0120, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = 0;
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, obj, env_.NewObject());
}

/**
 * @tc.name: ResolvePromiseSuccess_0130
 * @tc.desc: ResolvePromiseCbCpp resolves the native executor and delivers the async result.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ResolvePromiseSuccess_0130, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = reinterpret_cast<ani_long>(entry.GetRaw());
    ani_ref result = env_.NewObject();
    MockInsightIntentAniEnv::Get(result).wantParams.SetParam("asyncValue", AAFwk::String::Box("ok"));
    EtsInsightIntentFuncTestAccess::ResolvePromiseCbCpp(&env_, obj, result);
    EXPECT_EQ(capture->callCount, 1);
    EXPECT_EQ(capture->lastResult.innerErr, InsightIntentInnerErr::INSIGHT_INTENT_ERR_OK);
    ASSERT_NE(capture->lastResult.result, nullptr);
    EXPECT_EQ(capture->lastResult.result->GetStringParam("asyncValue"), "ok");
    EXPECT_EQ(entry.callback_.get(), nullptr);
}

/**
 * @tc.name: RejectPromiseInvalidInputs_0100
 * @tc.desc: RejectPromiseCbCpp ignores null env or obj input.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, RejectPromiseInvalidInputs_0100, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(nullptr, obj, nullptr);
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(&env_, nullptr, nullptr);
}

/**
 * @tc.name: RejectPromiseGetExecutorFail_0110
 * @tc.desc: RejectPromiseCbCpp returns when nativeExecutor field read fails.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, RejectPromiseGetExecutorFail_0110, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(&env_, obj, nullptr);
    env_.getFieldLongStatus["nativeExecutor"] = ANI_ERROR;
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(&env_, obj, nullptr);
}

/**
 * @tc.name: RejectPromiseNullExecutor_0120
 * @tc.desc: Zero nativeExecutor pointer is ignored by RejectPromiseCbCpp.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, RejectPromiseNullExecutor_0120, TestSize.Level1)
{
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = 0;
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(&env_, obj, nullptr);
}

/**
 * @tc.name: RejectPromiseSuccess_0130
 * @tc.desc: RejectPromiseCbCpp resolves the native executor and replies failure.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, RejectPromiseSuccess_0130, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    ani_object obj = env_.NewObject();
    MockInsightIntentAniEnv::Get(obj).numbers["nativeExecutor"] = reinterpret_cast<ani_long>(entry.GetRaw());
    EtsInsightIntentFuncTestAccess::RejectPromiseCbCpp(&env_, obj, nullptr);
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry.callback_.get(), nullptr);
    ExpectReplyFailed(capture);
}

/**
 * @tc.name: ReplyFailedInner_0100
 * @tc.desc: ReplyFailedInner forwards the supplied error and marks state INVALID.
 * @tc.type: FUNC
 */
HWTEST_F(EtsInsightIntentFuncTest, ReplyFailedInner_0100, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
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
HWTEST_F(EtsInsightIntentFuncTest, ReplySucceededInner_0200, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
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
HWTEST_F(EtsInsightIntentFuncTest, ExecuteIntentCheckError_0300, TestSize.Level1)
{
    EtsInsightIntentFuncTestAccess entry(runtime_);
    auto capture = std::make_shared<CallbackCapture>();
    PrepareDelivery(entry, capture);
    EXPECT_FALSE(entry.ExecuteIntentCheckError());
    EXPECT_EQ(entry.state_, EtsInsightIntentUtils::State::INVALID);
    EXPECT_EQ(entry.callback_.get(), nullptr);
    ExpectReplyFailed(capture);
}
} // namespace OHOS::AbilityRuntime
