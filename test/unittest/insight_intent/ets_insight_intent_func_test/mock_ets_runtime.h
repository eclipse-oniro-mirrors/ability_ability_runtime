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

#ifndef OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_FUNC_MOCK_ETS_RUNTIME_H
#define OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_FUNC_MOCK_ETS_RUNTIME_H

#include <string>

#include "ani.h"

namespace OHOS::AbilityRuntime {
class MockInsightIntentAniEnv;

// Shared state for the ETSRuntime::GetAniEnv and ETSRuntime::LoadModule test doubles.
struct MockFuncEtsRuntimeState {
    MockInsightIntentAniEnv *env = nullptr;

    int loadModuleCalls = 0;
    std::string moduleName;
    std::string modulePath;
    std::string hapPath;
    bool esmodule = false;
    bool useCommonChunk = true;
    std::string srcEntrance;

    bool loadModuleFail = false;
    ani_object nextLoadedObject = nullptr;
    ani_object lastLoadedObject = nullptr;

    void Reset()
    {
        env = nullptr;
        loadModuleCalls = 0;
        moduleName.clear();
        modulePath.clear();
        hapPath.clear();
        esmodule = false;
        useCommonChunk = true;
        srcEntrance.clear();
        loadModuleFail = false;
        nextLoadedObject = nullptr;
        lastLoadedObject = nullptr;
    }
};

extern MockFuncEtsRuntimeState g_mockFuncEtsRuntimeState;
} // namespace OHOS::AbilityRuntime
#endif // OHOS_ABILITY_RUNTIME_ETS_INSIGHT_INTENT_FUNC_MOCK_ETS_RUNTIME_H
