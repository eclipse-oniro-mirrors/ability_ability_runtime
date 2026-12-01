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

#include "cj_ability_lifecycle_callback_impl.h"

#include <vector>

#include "cj_lambda.h"
#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr size_t CJ_LIFECYCLE_FUNC_NUM = 22;

template<typename FuncT, typename... Args>
void DispatchSnapshot(const std::map<int32_t, std::function<FuncT>> &callbackMap,
    std::mutex &mapMutex, Args... args)
{
    std::vector<std::function<FuncT>> callbacks;
    {
        std::lock_guard<std::mutex> lock(mapMutex);
        callbacks.reserve(callbackMap.size());
        for (const auto &entry : callbackMap) {
            callbacks.push_back(entry.second);
        }
    }
    for (const auto &callback : callbacks) {
        if (!callback) {
            TAG_LOGE(AAFwkTag::APPKIT, "Invalid cjCallback");
            return;
        }
        callback(args...);
    }
}
} // namespace

void EmplaceAbilityFunc(int32_t callbackId, int64_t cFuncId, std::map<int32_t, std::function<void(int64_t)>> &cFuncMap)
{
    auto callback = CJLambda::Create(reinterpret_cast<void (*)(int64_t)>(cFuncId));
    cFuncMap.emplace(callbackId, callback);
}

void EmplaceAbilityWindowStageFunc(int32_t callbackId, int64_t cFuncId,
                                   std::map<int32_t, std::function<void(int64_t, WindowStagePtr)>> &cFuncMap)
{
    auto callback = CJLambda::Create(reinterpret_cast<void (*)(int64_t, WindowStagePtr)>(cFuncId));
    cFuncMap.emplace(callbackId, callback);
}

int32_t CjAbilityLifecycleCallbackImpl::Register(std::vector<int64_t> &cFuncIds, bool isSync)
{
    if (isSync || cFuncIds.size() != CJ_LIFECYCLE_FUNC_NUM) {
        TAG_LOGE(AAFwkTag::APPKIT, "invalid params, isSync: %{public}d, size: %{public}zu",
            static_cast<int32_t>(isSync), cFuncIds.size());
        return -1;
    }
    int32_t callbackId = static_cast<int32_t>(serialNumber_.fetch_add(1) & 0x7FFFFFFFu);
    std::lock_guard<std::mutex> lock(mapMutex_);
    size_t i = 0;
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityCreatecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageCreatecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageActivecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageInactivecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageDestroycallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityDestroycallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityForegroundcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityBackgroundcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityContinuecallbacks_);
    // optional callbacks
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillCreatecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageWillCreatecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageWillDestroycallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillForegroundcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillDestroycallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillBackgroundcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onWillNewWantcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onNewWantcallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillContinuecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageWillRestorecallbacks_);
    EmplaceAbilityWindowStageFunc(callbackId, cFuncIds[i++], onWindowStageRestorecallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilityWillSaveStatecallbacks_);
    EmplaceAbilityFunc(callbackId, cFuncIds[i++], onAbilitySaveStatecallbacks_);
    return callbackId;
}

bool CjAbilityLifecycleCallbackImpl::UnRegister(int32_t callbackId, bool isSync)
{
    TAG_LOGI(AAFwkTag::APPKIT, "callbackId : %{public}d", callbackId);
    if (isSync) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mapMutex_);
    if (onAbilityCreatecallbacks_.find(callbackId) == onAbilityCreatecallbacks_.end()) {
        TAG_LOGE(AAFwkTag::APPKIT, "callbackId: %{public}d is not in callbacks_", callbackId);
        return false;
    }
    onAbilityCreatecallbacks_.erase(callbackId);
    onWindowStageCreatecallbacks_.erase(callbackId);
    onWindowStageActivecallbacks_.erase(callbackId);
    onWindowStageInactivecallbacks_.erase(callbackId);
    onWindowStageDestroycallbacks_.erase(callbackId);
    onAbilityDestroycallbacks_.erase(callbackId);
    onAbilityForegroundcallbacks_.erase(callbackId);
    onAbilityBackgroundcallbacks_.erase(callbackId);
    onAbilityContinuecallbacks_.erase(callbackId);
    // optional callbacks
    onAbilityWillCreatecallbacks_.erase(callbackId);
    onWindowStageWillCreatecallbacks_.erase(callbackId);
    onWindowStageWillDestroycallbacks_.erase(callbackId);
    onAbilityWillForegroundcallbacks_.erase(callbackId);
    onAbilityWillDestroycallbacks_.erase(callbackId);
    onAbilityWillBackgroundcallbacks_.erase(callbackId);
    onWillNewWantcallbacks_.erase(callbackId);
    onNewWantcallbacks_.erase(callbackId);
    onAbilityWillContinuecallbacks_.erase(callbackId);
    onWindowStageWillRestorecallbacks_.erase(callbackId);
    onWindowStageRestorecallbacks_.erase(callbackId);
    onAbilityWillSaveStatecallbacks_.erase(callbackId);
    onAbilitySaveStatecallbacks_.erase(callbackId);
    return true;
}

bool CjAbilityLifecycleCallbackImpl::IsEmpty() const
{
    std::lock_guard<std::mutex> lock(mapMutex_);
    return onAbilityCreatecallbacks_.empty() && onWindowStageCreatecallbacks_.empty() &&
        onWindowStageActivecallbacks_.empty() && onWindowStageInactivecallbacks_.empty() &&
        onWindowStageDestroycallbacks_.empty() && onAbilityDestroycallbacks_.empty() &&
        onAbilityForegroundcallbacks_.empty() && onAbilityBackgroundcallbacks_.empty() &&
        onAbilityContinuecallbacks_.empty() && onAbilityWillCreatecallbacks_.empty() &&
        onWindowStageWillCreatecallbacks_.empty() && onWindowStageWillDestroycallbacks_.empty() &&
        onAbilityWillForegroundcallbacks_.empty() && onAbilityWillDestroycallbacks_.empty() &&
        onAbilityWillBackgroundcallbacks_.empty() && onWillNewWantcallbacks_.empty() &&
        onNewWantcallbacks_.empty() && onAbilityWillContinuecallbacks_.empty() &&
        onWindowStageWillRestorecallbacks_.empty() && onWindowStageRestorecallbacks_.empty() &&
        onAbilityWillSaveStatecallbacks_.empty() && onAbilitySaveStatecallbacks_.empty();
}

void CjAbilityLifecycleCallbackImpl::OnAbilityCreate(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityCreate");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityCreatecallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageCreate(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageCreate");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageCreatecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageActive(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageActive");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageActivecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageInactive(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageInactive");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageInactivecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageDestroy(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageDestroy");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageDestroycallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityDestroy(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityDestroy");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityDestroycallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityForeground(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityForeground");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityForegroundcallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityBackground(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityBackground");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityBackgroundcallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityContinue(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityContinue");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityContinuecallbacks_, mapMutex_, ability);
}

// optional callbacks
void CjAbilityLifecycleCallbackImpl::OnAbilityWillCreate(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillCreate");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillCreatecallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageWillCreate(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageWillCreate");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageWillCreatecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageWillDestroy(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageWillDestroy");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageWillDestroycallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityWillDestroy(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillDestroy");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillDestroycallbacks_, mapMutex_, ability);
}
void CjAbilityLifecycleCallbackImpl::OnAbilityWillForeground(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillForeground");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillForegroundcallbacks_, mapMutex_, ability);
}
void CjAbilityLifecycleCallbackImpl::OnAbilityWillBackground(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillBackground");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillBackgroundcallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnNewWant(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnNewWant");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onNewWantcallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnWillNewWant(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWillNewWant");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onWillNewWantcallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityWillContinue(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillContinue");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillContinuecallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageWillRestore(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageWillRestore");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageWillRestorecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnWindowStageRestore(const int64_t &ability, WindowStagePtr windowStage)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnWindowStageRestore");
    if (!ability || !windowStage) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability or windowStage is nullptr");
        return;
    }
    DispatchSnapshot(onWindowStageRestorecallbacks_, mapMutex_, ability, windowStage);
}

void CjAbilityLifecycleCallbackImpl::OnAbilityWillSaveState(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilityWillSaveState");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilityWillSaveStatecallbacks_, mapMutex_, ability);
}

void CjAbilityLifecycleCallbackImpl::OnAbilitySaveState(const int64_t &ability)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = OnAbilitySaveState");
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPKIT, "ability is nullptr");
        return;
    }
    DispatchSnapshot(onAbilitySaveStatecallbacks_, mapMutex_, ability);
}

} // namespace AbilityRuntime
} // namespace OHOS
