/*
 * Copyright (c) 2023 Huawei Device Co., Ltd.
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


#ifndef OHOS_ABILITY_RUNTIME_INSIGHT_INTENT_CONTEXT_H
#define OHOS_ABILITY_RUNTIME_INSIGHT_INTENT_CONTEXT_H

#include "insight_intent_cancellation_signal.h"
#include "insight_intent_constant.h"
#include "insight_intent_execution_info.h"
#include "iremote_object.h"
#include "want.h"

namespace OHOS {
namespace AbilityRuntime {
/**
 * @struct InsightIntentContextExecParam
 * The execution metadata of an insight intent context.
 */
struct InsightIntentContextExecParam {
    uint64_t intentId = 0;
    std::string toolCallId;
    AppExecFwk::InsightIntentExecutionInfo executionInfo;
};

/**
 * @class InsightIntentContext
 * InsightIntentContext provides a context for insightintent to execute certain tasks.
 */
class InsightIntentContext final {
public:
    InsightIntentContext(const sptr<IRemoteObject>& token, const std::string& bundleName, int32_t winMode,
        const InsightIntentContextExecParam& execParam)
        : token_(token), bundleName_(bundleName), winMode_(winMode), intentId_(execParam.intentId),
          toolCallId_(execParam.toolCallId), executionInfo_(execParam.executionInfo) {}

    InsightIntentContext(const sptr<IRemoteObject>& token, const std::string& bundleName, int32_t winMode,
        uint64_t intentId, const std::string& toolCallId = "")
        : token_(token), bundleName_(bundleName), winMode_(winMode), intentId_(intentId), toolCallId_(toolCallId) {}
    ~InsightIntentContext() = default;

    /**
     * Starts a new ability. Only such ability in the same application with the caller
     * can be started.
     *
     * @param want Indicates the Want containing information about the target ability to start.
     * @return result of StartAbility.
     */
    ErrCode StartAbilityByInsightIntent(const AAFwk::Want &want);

    /**
     * Gets the insight intent execution info of this context.
     *
     * @param info Indicates the insight intent execution info.
     * @return result of GetInsightIntentExecutionInfo.
     */
    ErrCode GetInsightIntentExecutionInfo(AppExecFwk::InsightIntentExecutionInfo &info);

    std::string GetBundleName() const
    {
        return bundleName_;
    }

    int32_t GetCurrentWindowMode() const
    {
        return winMode_;
    }

    uint64_t GetIntentId() const
    {
        return intentId_;
    }

    std::string GetToolCallId() const
    {
        return toolCallId_;
    }

    void SetExecuteMode(const int32_t executeMode)
    {
        executeMode_ = executeMode;
    }

    int32_t GetExecuteMode()
    {
        return executeMode_;
    }

    void SetDelayReturnMode(const InsightIntentReturnMode delayReturnMode)
    {
        delayReturnMode_ = delayReturnMode;
    }

    InsightIntentReturnMode GetDelayReturnMode() const
    {
        return delayReturnMode_;
    }

    /**
     * @brief Gets the cancellation signal of this context.
     *
     * The signal is the observability surface handed to the target app code.
     * The executor flips it (via InsightIntentExecutor::Cancel) when AbilityManagerService cancels
     * this intent, so the app can poll IsCanceled or subscribe to the callback
     * to stop its long running work early.
     *
     * @return The shared cancellation signal; never null.
     */
    std::shared_ptr<InsightIntentCancellationSignal> GetCancellationSignal()
    {
        return cancellationSignal_;
    }

    /**
     * @brief Poll whether this execution has been cancelled.
     *
     * Backing store of the polling alternative to setOnCancelListener. Reads the
     * same flag that the executor flips via InsightIntentExecutor::Cancel.
     */
    bool IsExecutionCancelled() const
    {
        return cancellationSignal_ != nullptr && cancellationSignal_->IsCanceled();
    }

private:
    sptr<IRemoteObject> token_ = nullptr;
    std::string bundleName_ = "";
    int32_t winMode_ = 0;
    uint64_t intentId_ = 0;
    std::string toolCallId_ = "";
    AppExecFwk::InsightIntentExecutionInfo executionInfo_;
    int32_t executeMode_ = -1;
    InsightIntentReturnMode delayReturnMode_ = InsightIntentReturnMode::CALLBACK;
    std::shared_ptr<InsightIntentCancellationSignal> cancellationSignal_ =
        std::make_shared<InsightIntentCancellationSignal>();
};
} // namespace AbilityRuntime
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_JS_INSIGHT_INTENT_CONTEXT_H
