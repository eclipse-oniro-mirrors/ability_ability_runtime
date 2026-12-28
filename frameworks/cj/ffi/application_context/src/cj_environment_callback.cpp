/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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

#include "cj_environment_callback.h"

#include <vector>

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AbilityRuntime {
CjEnvironmentCallback::CjEnvironmentCallback()
{
}

namespace {
int32_t GenerateCallbackId(std::atomic<uint32_t> &serialNumber)
{
    return static_cast<int32_t>(serialNumber.fetch_add(1) & 0x7FFFFFFFu);
}
} // namespace

void CjEnvironmentCallback::CallConfigurationUpdatedInner(const AppExecFwk::Configuration &config,
    const std::vector<std::function<void(CConfiguration)>> &callbacks)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = onConfiguration");
    for (const auto &callback : callbacks) {
        if (!callback) {
            TAG_LOGE(AAFwkTag::APPKIT, " Invalid cjCallback");
            return;
        }
        auto cfg = CreateCConfiguration(config);
        callback(cfg);
    }
}

void CjEnvironmentCallback::CallConfigurationUpdatedInnerV2(const AppExecFwk::Configuration &config,
    const std::vector<std::function<void(CConfigurationV2)>> &callbacks)
{
    TAG_LOGD(AAFwkTag::APPKIT, "methodName = onConfigurationV2");
    auto cfg = CreateCConfigurationV2(config);
    for (const auto &callback : callbacks) {
        if (!callback) {
            TAG_LOGE(AAFwkTag::APPKIT, " Invalid cjCallback");
            break;
        }
        callback(cfg);
    }
    FreeCConfigurationV2(&cfg);
}

void CjEnvironmentCallback::OnConfigurationUpdated(const AppExecFwk::Configuration &config)
{
    std::shared_ptr<CjEnvironmentCallback> cjEnvCallback = shared_from_this();
    std::vector<std::function<void(CConfigurationV2)>> v2Callbacks;
    std::vector<std::function<void(CConfiguration)>> v1Callbacks;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        if (!onConfigurationUpdatedCallbacksV2_.empty()) {
            v2Callbacks.reserve(onConfigurationUpdatedCallbacksV2_.size());
            for (const auto &entry : onConfigurationUpdatedCallbacksV2_) {
                v2Callbacks.push_back(entry.second);
            }
        } else {
            v1Callbacks.reserve(onConfigurationUpdatedCallbacks_.size());
            for (const auto &entry : onConfigurationUpdatedCallbacks_) {
                v1Callbacks.push_back(entry.second);
            }
        }
    }
    if (!v2Callbacks.empty()) {
        cjEnvCallback->CallConfigurationUpdatedInnerV2(config, v2Callbacks);
    } else {
        cjEnvCallback->CallConfigurationUpdatedInner(config, v1Callbacks);
    }
}

void CjEnvironmentCallback::CallMemoryLevelInner(const int level,
    const std::vector<std::function<void(int32_t)>> &callbacks)
{
    TAG_LOGD(AAFwkTag::APPKIT, "onMemoryLevel");
    for (const auto &callback : callbacks) {
        if (!callback) {
            TAG_LOGE(AAFwkTag::APPKIT, "Invalid jsCallback");
            return;
        }
        callback(static_cast<int32_t>(level));
    }
}

void CjEnvironmentCallback::OnMemoryLevel(const int level)
{
    std::shared_ptr<CjEnvironmentCallback> cjEnvCallback = shared_from_this();
    std::vector<std::function<void(int32_t)>> callbacks;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        callbacks.reserve(onMemoryLevelCallbacks_.size());
        for (const auto &entry : onMemoryLevelCallbacks_) {
            callbacks.push_back(entry.second);
        }
    }
    cjEnvCallback->CallMemoryLevelInner(level, callbacks);
}

int32_t CjEnvironmentCallback::Register(std::function<void(CConfiguration)> cfgCallback,
    std::function<void(int32_t)> memCallback, bool isSync)
{
    if (isSync) {
        return -1;
    }
    int32_t callbackId = GenerateCallbackId(serialNumber_);
    std::lock_guard<std::mutex> lock(mapMutex_);
    onConfigurationUpdatedCallbacks_.emplace(callbackId, cfgCallback);
    onMemoryLevelCallbacks_.emplace(callbackId, memCallback);
    return callbackId;
}

int32_t CjEnvironmentCallback::RegisterV2(std::function<void(CConfigurationV2)> cfgCallback,
    std::function<void(int32_t)> memCallback, bool isSync)
{
    if (isSync) {
        return -1;
    }
    int32_t callbackId = GenerateCallbackId(serialNumber_);
    std::lock_guard<std::mutex> lock(mapMutex_);
    onConfigurationUpdatedCallbacksV2_.emplace(callbackId, cfgCallback);
    onMemoryLevelCallbacks_.emplace(callbackId, memCallback);
    return callbackId;
}

bool CjEnvironmentCallback::UnRegister(int32_t callbackId, bool isSync)
{
    TAG_LOGD(AAFwkTag::APPKIT, "callbackId : %{public}d", callbackId);
    if (isSync) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mapMutex_);
    bool found = false;
    auto itCfg = onConfigurationUpdatedCallbacks_.find(callbackId);
    if (itCfg != onConfigurationUpdatedCallbacks_.end()) {
        TAG_LOGD(AAFwkTag::APPKIT, "callbacks_.callbackId : %{public}d", itCfg->first);
        onConfigurationUpdatedCallbacks_.erase(itCfg);
        found = true;
    }
    auto itCfgV2 = onConfigurationUpdatedCallbacksV2_.find(callbackId);
    if (itCfgV2 != onConfigurationUpdatedCallbacksV2_.end()) {
        TAG_LOGD(AAFwkTag::APPKIT, "callbacksV2_.callbackId : %{public}d", itCfgV2->first);
        onConfigurationUpdatedCallbacksV2_.erase(itCfgV2);
        found = true;
    }
    auto itMem = onMemoryLevelCallbacks_.find(callbackId);
    if (itMem != onMemoryLevelCallbacks_.end()) {
        TAG_LOGD(AAFwkTag::APPKIT, "callbacks_.callbackId : %{public}d", itMem->first);
        onMemoryLevelCallbacks_.erase(itMem);
        found = true;
    }
    if (!found) {
        TAG_LOGE(AAFwkTag::APPKIT, "callbackId: %{public}d is not in callbacks_", callbackId);
        return false;
    }
    return true;
}

bool CjEnvironmentCallback::IsEmpty() const
{
    std::lock_guard<std::mutex> lock(mapMutex_);
    return onConfigurationUpdatedCallbacks_.empty() && onConfigurationUpdatedCallbacksV2_.empty() &&
        onMemoryLevelCallbacks_.empty();
}
}  // namespace AbilityRuntime
}  // namespace OHOS