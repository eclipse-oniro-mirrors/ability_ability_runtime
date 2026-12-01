/*
 * Copyright (c) 2023-2024 Huawei Device Co., Ltd.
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

#include "insight_intent_executor_mgr.h"

#include <cinttypes>

#include "ability_business_error.h"
#include "ability_manager_client.h"
#include "hilog_tag_wrapper.h"
#include "insight_intent/insight_intent_cancel_listener_stub.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
// Reverse IPC listener that AbilityManagerService calls back into (from the system server process)
// to notify this app process that an in-flight insight intent was cancelled. It
// forwards the notification to the singleton InsightIntentExecutorMgr keyed by
// intentId. The executor may not be registered yet (cold start); the mgr buffers
// the cancellation until the executor exists.
class InsightIntentExecutorCancelListener : public AAFwk::InsightIntentCancelListenerStub {
public:
    InsightIntentExecutorCancelListener(uint64_t intentId, const std::weak_ptr<InsightIntentExecutorMgr>& mgr)
        : intentId_(intentId), mgr_(mgr)
    {}

    ~InsightIntentExecutorCancelListener() override = default;

    void OnCanceled(int32_t reason) override
    {
        TAG_LOGI(AAFwkTag::INTENT, "executor cancel listener OnCanceled, intentId: %{public}" PRIu64
            ", reason: %{public}d", intentId_, reason);
        auto mgr = mgr_.lock();
        if (mgr == nullptr) {
            TAG_LOGW(AAFwkTag::INTENT, "executor mgr already destroyed, drop cancel");
            return;
        }
        mgr->OnExecutorCanceled(intentId_, reason);
    }

private:
    uint64_t intentId_ = 0;
    std::weak_ptr<InsightIntentExecutorMgr> mgr_;
};
} // namespace

InsightIntentExecutorMgr::InsightIntentExecutorMgr()
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
}

InsightIntentExecutorMgr::~InsightIntentExecutorMgr()
{
    TAG_LOGI(AAFwkTag::INTENT, "called");
}

bool InsightIntentExecutorMgr::ExecuteInsightIntent(Runtime& runtime, const InsightIntentExecutorInfo& executeInfo,
    std::unique_ptr<InsightIntentExecutorAsyncCallback> callback)
{
    auto executeParam = executeInfo.executeParam;
    if (callback == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "null callback");
        return false;
    }
    if (executeParam == nullptr || executeParam->insightIntentParam_ == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null executeParam or insightIntentParam_");
        TriggerCallbackInner(std::move(callback), static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INVALID_PARAM));
        return false;
    }

    RegisterAsyncCleanupCallback(callback, executeParam->insightIntentId_);

    // Notify AbilityManagerService that this intent execution has started, attaching a reverse IPC
    // listener so AbilityManagerService can request cancellation. The listener only holds a weak
    // reference to this singleton to avoid a reference cycle.
    sptr<InsightIntentExecutorCancelListener> cancelListener =
        sptr<InsightIntentExecutorCancelListener>::MakeSptr(executeParam->insightIntentId_, weak_from_this());
    AAFwk::AbilityManagerClient::GetInstance()->NotifyInsightIntentExecute(
        executeParam->insightIntentId_, cancelListener);

    // Create insight intent executor
    InsightIntentType type = static_cast<InsightIntentType>(executeParam->decoratorType_);
    auto intentExecutor = CreateExecutor(runtime, type, executeInfo);
    if (intentExecutor == nullptr) {
        TriggerCallbackInner(std::move(callback), static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INVALID_PARAM));
        return false;
    }

    // The cancellation may have arrived before the executor was inserted into the
    // map (the listener is attached above, but the executor is only registered
    // inside CreateExecutor). Stop here without executing if so.
    if (ConsumePendingCancel(executeParam->insightIntentId_, intentExecutor)) {
        TriggerCallbackInner(std::move(callback), static_cast<int32_t>(AAFwk::INTENT_CANCELED));
        return false;
    }

    TAG_LOGI(AAFwkTag::INTENT, "execute insight intent, type: %{public}hhu", type);
    bool isAsync = false;
    bool ret = false;
    if (runtime.GetLanguage() == AbilityRuntime::Runtime::Language::ETS) {
        ret = intentExecutor->HandleExecuteIntent(executeParam, executeInfo.etsPageLoader,
            std::move(callback), isAsync);
    } else {
        ret = intentExecutor->HandleExecuteIntent(executeParam, executeInfo.pageLoader, std::move(callback), isAsync);
    }
    if (!ret) {
        TAG_LOGE(AAFwkTag::INTENT, "Handle Execute intent failed");
        // callback has removed, if execute insight intent failed, call in sub function.
        return false;
    }

    return true;
}

void InsightIntentExecutorMgr::RegisterAsyncCleanupCallback(
    std::unique_ptr<InsightIntentExecutorAsyncCallback> &callback, uint64_t intentId)
{
    auto asyncCallback =
        [weak = weak_from_this(), intentId](InsightIntentExecuteResult& result) {
            // erase map when called
            TAG_LOGD(AAFwkTag::INTENT, "called");
            auto executorMgr = weak.lock();
            if (executorMgr == nullptr) {
                TAG_LOGE(AAFwkTag::INTENT, "null executorMgr");
                return;
            }
            executorMgr->RemoveInsightIntentExecutor(intentId);
        };
    callback->Push(asyncCallback);
}

std::shared_ptr<InsightIntentExecutor> InsightIntentExecutorMgr::CreateExecutor(
    Runtime& runtime, InsightIntentType type, const InsightIntentExecutorInfo &executeInfo)
{
    auto executeParam = executeInfo.executeParam;
    auto intentExecutor = InsightIntentExecutor::Create(runtime, type);
    if (intentExecutor == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null intentExecutor");
        return nullptr;
    }
    if (!intentExecutor->Init(executeInfo)) {
        TAG_LOGE(AAFwkTag::INTENT, "Init intent executor failed");
        return nullptr;
    }
    AddInsightIntentExecutor(executeParam->insightIntentId_, intentExecutor);
    return intentExecutor;
}

void InsightIntentExecutorMgr::AddInsightIntentExecutor(uint64_t intentId,
    const std::shared_ptr<InsightIntentExecutor>& executor)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    std::lock_guard<std::mutex> lock(mutex_);
    insightIntentExecutors_[intentId] = executor;
}

void InsightIntentExecutorMgr::RemoveInsightIntentExecutor(uint64_t intentId)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    std::lock_guard<std::mutex> lock(mutex_);
    insightIntentExecutors_.erase(intentId);
    pendingCancel_.erase(intentId);
}

void InsightIntentExecutorMgr::OnExecutorCanceled(uint64_t intentId, int32_t reason)
{
    TAG_LOGI(AAFwkTag::INTENT, "OnExecutorCanceled, intentId: %{public}" PRIu64 ", reason: %{public}d",
        intentId, reason);
    std::shared_ptr<InsightIntentExecutor> executor = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = insightIntentExecutors_.find(intentId);
        if (it == insightIntentExecutors_.end()) {
            // Executor not registered yet; buffer the cancellation and let
            // ExecuteInsightIntent consume it after CreateExecutor returns.
            pendingCancel_[intentId] = reason;
            return;
        }
        executor = it->second;
    }
    // Do not call Cancel while holding the lock: Cancel may settle the callback,
    // whose async handler calls back into RemoveInsightIntentExecutor.
    if (executor != nullptr) {
        executor->Cancel(reason);
    }
}

bool InsightIntentExecutorMgr::ConsumePendingCancel(uint64_t intentId,
    const std::shared_ptr<InsightIntentExecutor>& executor)
{
    int32_t reason = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = pendingCancel_.find(intentId);
        if (it == pendingCancel_.end()) {
            return false;
        }
        reason = it->second;
        pendingCancel_.erase(it);
    }
    if (executor != nullptr) {
        executor->Cancel(reason);
    }
    return true;
}

void InsightIntentExecutorMgr::TriggerCallbackInner(
    std::unique_ptr<InsightIntentExecutorAsyncCallback> callback, int32_t errCode)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    AppExecFwk::InsightIntentExecuteResult result;
    result.innerErr = errCode;
    if (callback) {
        callback->Call(result);
    }
    callback.reset();
}
} // namespace AbilityRuntime
} // namespace OHOS
