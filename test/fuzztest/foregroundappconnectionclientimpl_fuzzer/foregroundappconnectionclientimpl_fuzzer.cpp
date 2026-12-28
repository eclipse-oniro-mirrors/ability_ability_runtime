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

#include "foregroundappconnectionclientimpl_fuzzer.h"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "foreground_app_connection.h"
#include "foreground_app_connection_client_impl.h"
#include "foreground_app_connection_data.h"

using namespace OHOS::AbilityRuntime;
using namespace OHOS;

namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

class ForegroundAppConnectionFuzz : public ForegroundAppConnection {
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

    auto client = std::make_shared<ForegroundAppConnectionClientImpl>();
    auto observer = std::make_shared<ForegroundAppConnectionFuzz>();

    client->RegisterObserver(observer);
    client->UnregisterObserver(observer);
    client->RegisterObserver(fdp.ConsumeBool() ? observer : nullptr);
    client->UnregisterObserver(fdp.ConsumeBool() ? observer : nullptr);

    ForegroundAppConnectionData fgData;
    fgData.callerPid_ = fdp.ConsumeIntegral<int32_t>();
    fgData.targetPid_ = fdp.ConsumeIntegral<int32_t>();
    fgData.callerUid_ = fdp.ConsumeIntegral<int32_t>();
    fgData.targetUid_ = fdp.ConsumeIntegral<int32_t>();
    fgData.callerBundleName_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    fgData.targetBundleName_ = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    client->HandleOnForegroundAppConnected(fgData);
    client->HandleOnForegroundAppDisconnected(fgData);
    client->HandleOnForegroundAppCallerStarted(fdp.ConsumeIntegral<int32_t>(),
        fdp.ConsumeIntegral<int32_t>(), fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));

    wptr<IRemoteObject> nullRemote;
    client->HandleRemoteDied(nullRemote);

    return true;
}
} // namespace OHOS

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}