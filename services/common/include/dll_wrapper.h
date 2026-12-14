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

#ifndef OHOS_ABILITY_RUNTIME_DLL_WRAPPER_H
#define OHOS_ABILITY_RUNTIME_DLL_WRAPPER_H

#include <dlfcn.h>

#include <mutex>

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AAFwk {
/**
 * Generic lazy dlopen wrapper, generalized from the original DllWrapper that loads
 * "libams_broker_ext.z.so" in FilePermissionManager. FuncT is the dlsym-resolved
 * function pointer type; the log tag is injected at construction so each service
 * keeps its own log domain.
 */
template<typename FuncT>
class DllWrapper {
public:
    DllWrapper() = default;
    explicit DllWrapper(AAFwkTag logTag) : logTag_(logTag) {}
    ~DllWrapper()
    {
        if (handle_ != nullptr) {
            dlclose(handle_);
        }
        func_ = nullptr;
    }

    bool InitDlSymbol(const char* name, const char* funcName)
    {
        std::lock_guard<std::mutex> lock(funcLock_);
        if (func_ != nullptr) {
            TAG_LOGD(logTag_, "func is valid.");
            return true;
        }
        if (handle_ == nullptr) {
            if (name == nullptr) {
                TAG_LOGE(logTag_, "dlopen failed: name is nullptr");
                return false;
            }
            handle_ = dlopen(name, RTLD_NOW);
            if (handle_ == nullptr) {
                TAG_LOGE(logTag_, "dlopen failed %{public}s, %{public}s", name, dlerror());
                return false;
            }
        }
        func_ = reinterpret_cast<FuncT>(dlsym(handle_, funcName));
        if (func_ == nullptr) {
            TAG_LOGE(logTag_, "dlsym failed %{public}s, %{public}s", funcName, dlerror());
            dlclose(handle_);
            handle_ = nullptr;
            return false;
        }
        return true;
    }

    FuncT GetFunc()
    {
        std::lock_guard<std::mutex> lock(funcLock_);
        return func_;
    }

private:
    AAFwkTag logTag_ = AAFwkTag::DEFAULT;
    void* handle_ = nullptr;
    FuncT func_ = nullptr;
    std::mutex funcLock_;
};
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_DLL_WRAPPER_H
