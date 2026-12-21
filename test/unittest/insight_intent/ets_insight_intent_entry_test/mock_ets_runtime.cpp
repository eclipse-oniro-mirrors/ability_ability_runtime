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
MockEtsRuntimeState g_mockEtsRuntimeState;

ani_env *ETSRuntime::GetAniEnv() const
{
    return g_mockEtsRuntimeState.env;
}

std::unique_ptr<AppExecFwk::ETSNativeReference> ETSRuntime::LoadModule(
    const std::string &moduleName, const std::string &modulePath, const std::string &hapPath,
    bool esmodule, bool useCommonChunk, const std::string &srcEntrance)
{
    ++g_mockEtsRuntimeState.loadModuleCalls;
    g_mockEtsRuntimeState.moduleName = moduleName;
    g_mockEtsRuntimeState.modulePath = modulePath;
    g_mockEtsRuntimeState.hapPath = hapPath;
    g_mockEtsRuntimeState.esmodule = esmodule;
    g_mockEtsRuntimeState.useCommonChunk = useCommonChunk;
    g_mockEtsRuntimeState.srcEntrance = srcEntrance;

    if (g_mockEtsRuntimeState.loadModuleFail || g_mockEtsRuntimeState.env == nullptr) {
        return nullptr;
    }

    auto reference = std::make_unique<AppExecFwk::ETSNativeReference>();
    ani_object object = g_mockEtsRuntimeState.nextLoadedObject != nullptr ?
        g_mockEtsRuntimeState.nextLoadedObject : g_mockEtsRuntimeState.env->NewObject();
    reference->aniCls = reinterpret_cast<ani_class>(1);
    reference->aniObj = object;
    reference->aniRef = object;
    g_mockEtsRuntimeState.lastLoadedObject = object;
    return reference;
}
} // namespace OHOS::AbilityRuntime
