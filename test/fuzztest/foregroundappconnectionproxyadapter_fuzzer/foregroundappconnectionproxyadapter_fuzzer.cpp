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

#include "foregroundappconnectionproxyadapter_fuzzer.h"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "foreground_app_connection_proxy_adapter.h"
#include "foreground_app_connection_stub.h"
#include "iforeground_app_connection.h"

using namespace OHOS::AbilityRuntime;
using namespace OHOS;

namespace {
class ForegroundAppConnectionProxyAdapterFuzz : public ForegroundAppConnectionStub {
public:
    void OnForegroundAppConnected(const ForegroundAppConnectionData &data) override {}
    void OnForegroundAppDisconnected(const ForegroundAppConnectionData &data) override {}
    void OnForegroundAppCallerStarted(int32_t callerPid, int32_t callerUid,
        const std::string &bundleName) override {}
};
} // namespace

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr) {
        return false;
    }

    FuzzedDataProvider fdp(data, size);

    sptr<ForegroundAppConnectionProxyAdapterFuzz> stub = new ForegroundAppConnectionProxyAdapterFuzz();
    sptr<IForegroundAppConnection> observer = stub;

    // Invalid observer -> ERR_INVALID_OBSERVER.
    auto adapterNoRemote = std::make_shared<ForegroundAppConnectionProxyAdapter>(nullptr);
    adapterNoRemote->RegisterObserver(nullptr);
    adapterNoRemote->UnregisterObserver(nullptr);

    // Valid observer + null remote -> ERR_NO_PROXY.
    adapterNoRemote->RegisterObserver(observer);
    adapterNoRemote->UnregisterObserver(observer);

    // Valid observer + valid remote -> full SendRequest path.
    auto adapter = std::make_shared<ForegroundAppConnectionProxyAdapter>(stub->AsObject());
    adapter->RegisterObserver(observer);
    adapter->UnregisterObserver(observer);

    // GetProxyObject.
    (void)adapter->GetProxyObject();
    (void)adapterNoRemote->GetProxyObject();

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    /* Run your code on data */
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
