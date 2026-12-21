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

#include "mock_ets_runtime.h"

#include <memory>

#include "ets_native_reference.h"
#include "ets_runtime.h"
#include "mock_ani_env.h"

namespace OHOS::AbilityRuntime {
MockFuncEtsRuntimeState g_mockFuncEtsRuntimeState;

ani_env *ETSRuntime::GetAniEnv() const
{
    return g_mockFuncEtsRuntimeState.env;
}

std::unique_ptr<AppExecFwk::ETSNativeReference> ETSRuntime::LoadModule(
    const std::string &moduleName, const std::string &modulePath, const std::string &hapPath,
    bool esmodule, bool useCommonChunk, const std::string &srcEntrance)
{
    ++g_mockFuncEtsRuntimeState.loadModuleCalls;
    g_mockFuncEtsRuntimeState.moduleName = moduleName;
    g_mockFuncEtsRuntimeState.modulePath = modulePath;
    g_mockFuncEtsRuntimeState.hapPath = hapPath;
    g_mockFuncEtsRuntimeState.esmodule = esmodule;
    g_mockFuncEtsRuntimeState.useCommonChunk = useCommonChunk;
    g_mockFuncEtsRuntimeState.srcEntrance = srcEntrance;

    if (g_mockFuncEtsRuntimeState.loadModuleFail || g_mockFuncEtsRuntimeState.env == nullptr) {
        return nullptr;
    }

    auto reference = std::make_unique<AppExecFwk::ETSNativeReference>();
    ani_object object = g_mockFuncEtsRuntimeState.nextLoadedObject != nullptr ?
        g_mockFuncEtsRuntimeState.nextLoadedObject : g_mockFuncEtsRuntimeState.env->NewObject();
    reference->aniCls = reinterpret_cast<ani_class>(1);
    reference->aniObj = object;
    reference->aniRef = object;
    g_mockFuncEtsRuntimeState.lastLoadedObject = object;
    return reference;
}
} // namespace OHOS::AbilityRuntime
