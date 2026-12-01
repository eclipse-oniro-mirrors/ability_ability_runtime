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

#include "cj_application_state_change_callback.h"

#include <vector>

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AbilityRuntime {

namespace {
template<typename FuncT>
void DispatchSnapshot(const std::map<int32_t, std::function<FuncT>> &callbackMap, std::mutex &mapMutex)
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
        if (callback) {
            callback();
        }
    }
}
} // namespace

CjApplicationStateChangeCallback::CjApplicationStateChangeCallback()
{
}

void CjApplicationStateChangeCallback::NotifyApplicationForeground()
{
    TAG_LOGD(AAFwkTag::APPKIT, "MethodName = onApplicationForeground");
    DispatchSnapshot(foregroundCallbacks_, mapMutex_);
}

void CjApplicationStateChangeCallback::NotifyApplicationBackground()
{
    TAG_LOGD(AAFwkTag::APPKIT, "MethodName = onApplicationBackground");
    DispatchSnapshot(backgroundCallbacks_, mapMutex_);
}

int32_t CjApplicationStateChangeCallback::Register(std::function<void(void)> foregroundCallback,
    std::function<void(void)> backgroundCallback)
{
    int32_t callbackId = static_cast<int32_t>(serialNumber_.fetch_add(1) & 0x7FFFFFFFu);
    std::lock_guard<std::mutex> lock(mapMutex_);
    foregroundCallbacks_.emplace(callbackId, foregroundCallback);
    backgroundCallbacks_.emplace(callbackId, backgroundCallback);
    return callbackId;
}

bool CjApplicationStateChangeCallback::UnRegister(int32_t callbackId)
{
    std::lock_guard<std::mutex> lock(mapMutex_);
    if (callbackId < 0) {
        TAG_LOGI(AAFwkTag::APPKIT, "delete all callback");
        foregroundCallbacks_.clear();
        backgroundCallbacks_.clear();
        return true;
    }
    if (foregroundCallbacks_.find(callbackId) == foregroundCallbacks_.end()) {
        TAG_LOGE(AAFwkTag::APPKIT, "callbackId: %{public}d is not in callbacks_", callbackId);
        return false;
    }
    TAG_LOGD(AAFwkTag::APPKIT, "callbacks_.callbackId : %{public}d", callbackId);
    foregroundCallbacks_.erase(callbackId);
    backgroundCallbacks_.erase(callbackId);
    return true;
}

bool CjApplicationStateChangeCallback::IsEmpty() const
{
    std::lock_guard<std::mutex> lock(mapMutex_);
    return foregroundCallbacks_.empty() && backgroundCallbacks_.empty();
}
} // namespace AbilityRuntime
} // namespace OHOS