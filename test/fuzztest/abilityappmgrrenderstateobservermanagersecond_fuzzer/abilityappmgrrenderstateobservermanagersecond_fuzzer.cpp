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

#include "abilityappmgrrenderstateobservermanagersecond_fuzzer.h"

#include <memory>
#include <string>

#include "fuzz_util.h"
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "render_state_observer_manager.h"
#undef private

#include "render_state_observer_stub.h"
#include "app_running_record.h"
#include "render_record.h"

using namespace OHOS::AppExecFwk;
using namespace OHOS::AAFwk;

namespace OHOS {
namespace {
class MockRenderStateObserver : public RenderStateObserverStub {
public:
    void OnRenderStateChanged(const RenderStateData &renderStateData) override {}
};

std::shared_ptr<RenderRecord> BuildRenderRecord(const std::string &renderParam, pid_t hostPid)
{
    auto host = std::make_shared<AppRunningRecord>(nullptr, 0, "com.example.fuzzTest");
    FdGuard ipcFd;
    FdGuard sharedFd;
    FdGuard crashFd;
    return std::make_shared<RenderRecord>(
        hostPid, renderParam, std::move(ipcFd), std::move(sharedFd), std::move(crashFd), host);
}
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto manager = std::make_shared<RenderStateObserverManager>();

    manager->Init();

    // Directly exercise the private handlers on the calling thread only
    // (no async queue submission, to keep observerList_ access single-threaded).
    sptr<IRenderStateObserver> observer = new (std::nothrow) MockRenderStateObserver();
    int32_t state = fdp.ConsumeIntegral<int32_t>();
    manager->HandleRegisterRenderStateObserver(observer);
    manager->HandleRegisterRenderStateObserver(observer);

    std::string renderParam = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    if (renderParam.empty()) {
        renderParam = "renderParam";
    }
    pid_t hostPid = fdp.ConsumeIntegralInRange<pid_t>(1, 100000);
    auto record = BuildRenderRecord(renderParam, hostPid);
    manager->HandleOnRenderStateChanged(record, state);
    manager->HandleOnRenderStateChanged(nullptr, state);

    RenderStateData renderStateData = manager->WrapRenderStateData(record, state);
    (void)renderStateData;

    manager->HandleUnregisterRenderStateObserver(observer);

    // OnObserverDied (null remote) and RenderStateObserverRecipient::OnRemoteDied.
    wptr<IRemoteObject> remote(nullptr);
    manager->OnObserverDied(remote);

    RenderStateObserverRecipient recipient([](const wptr<IRemoteObject> &) {});
    recipient.OnRemoteDied(remote);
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