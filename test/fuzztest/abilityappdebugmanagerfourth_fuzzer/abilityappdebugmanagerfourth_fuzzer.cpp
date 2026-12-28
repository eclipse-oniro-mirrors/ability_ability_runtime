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

#include "abilityappdebugmanagerfourth_fuzzer.h"

#include <memory>
#include <string>
#include <vector>

#include "fuzz_util.h"
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "app_debug_manager.h"
#undef private

#include "app_debug_listener_stub.h"

using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
class MockAppDebugListener : public AppDebugListenerStub {
public:
    void OnAppDebugStarted(const std::vector<AppDebugInfo> &debugInfos) override {}
    void OnAppDebugStoped(const std::vector<AppDebugInfo> &debugInfos) override {}
};
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    std::shared_ptr<AppDebugManager> manager = std::make_shared<AppDebugManager>();
    if (!manager) {
        return false;
    }

    sptr<IAppDebugListener> listener = new (std::nothrow) MockAppDebugListener();
    manager->RegisterAppDebugListener(listener);
    manager->RegisterAppDebugListener(nullptr);

    std::vector<AppDebugInfo> infos;
    int32_t count = fdp.ConsumeIntegralInRange<int32_t>(0, FuzzUtil::VEC_MAX_SIZE);
    for (int32_t i = 0; i < count; ++i) {
        AppDebugInfo info;
        info.pid = fdp.ConsumeIntegral<int32_t>();
        info.uid = fdp.ConsumeIntegral<int32_t>();
        info.bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
        info.isDebugStart = fdp.ConsumeBool();
        infos.emplace_back(info);
    }

    // StartDebug twice to exercise the increment detection and the
    // 'finder != end' branch in GetIncrementAppDebugInfos.
    manager->StartDebug(infos);
    manager->StartDebug(infos);
    manager->StopDebug(infos);

    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    manager->IsAttachDebug(bundleName);

    if (!infos.empty()) {
        manager->RemoveAppDebugInfo(infos[0]);
    }
    AppDebugInfo emptyInfo;
    manager->RemoveAppDebugInfo(emptyInfo);

    std::vector<AppDebugInfo> incrementInfos;
    manager->GetIncrementAppDebugInfos(infos, incrementInfos);

    manager->UnregisterAppDebugListener(listener);
    manager->UnregisterAppDebugListener(nullptr);
    return true;
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}