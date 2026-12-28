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

#include "connectionobserverstubimpl_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <memory>

#include "connection_data.h"
#include "connection_observer_client_impl.h"
#include "connection_observer_stub_impl.h"
#include "fuzz_util.h"
#include "iconnection_observer.h"
#include "message_option.h"
#include "message_parcel.h"
#include "parcelable_constructors.h"

using namespace OHOS::AbilityRuntime;
using namespace OHOS;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
constexpr uint32_t CONNECTION_EVENT_COUNT = 4;
constexpr uint32_t CONNECTION_EVENT_CODES[CONNECTION_EVENT_COUNT] = {
    static_cast<uint32_t>(IConnectionObserver::ON_EXTENSION_CONNECTED),
    static_cast<uint32_t>(IConnectionObserver::ON_EXTENSION_DISCONNECTED),
    static_cast<uint32_t>(IConnectionObserver::ON_EXTENSION_SUSPENDED),
    static_cast<uint32_t>(IConnectionObserver::ON_EXTENSION_RESUMED),
};

ConnectionData BuildConnectionData(FuzzedDataProvider &fdp)
{
    ConnectionData data;
    data.isSuspended = fdp.ConsumeBool();
    data.extensionPid = fdp.ConsumeIntegral<int32_t>();
    data.extensionUid = fdp.ConsumeIntegral<int32_t>();
    data.callerUid = fdp.ConsumeIntegral<int32_t>();
    data.callerPid = fdp.ConsumeIntegral<int32_t>();
    data.extensionType = static_cast<AppExecFwk::ExtensionAbilityType>(fdp.ConsumeIntegral<int32_t>());
    data.extensionBundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    data.extensionModuleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    data.extensionName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    data.callerName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    return data;
}

void ExerciseConnectionCallbacks(ConnectionObserverStubImpl &stubImpl, FuzzedDataProvider &fdp)
{
    ConnectionData cd = BuildConnectionData(fdp);
    stubImpl.OnExtensionConnected(cd);
    stubImpl.OnExtensionDisconnected(cd);
    stubImpl.OnExtensionSuspended(cd);
    stubImpl.OnExtensionResumed(cd);
#ifdef WITH_DLP
    DlpStateData dlp;
    dlp.targetPid = fdp.ConsumeIntegral<int32_t>();
    dlp.targetUid = fdp.ConsumeIntegral<int32_t>();
    dlp.callerUid = fdp.ConsumeIntegral<int32_t>();
    dlp.callerPid = fdp.ConsumeIntegral<int32_t>();
    dlp.callerName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    dlp.targetBundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    dlp.targetModuleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    dlp.targetAbilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    stubImpl.OnDlpAbilityOpened(dlp);
    stubImpl.OnDlpAbilityClosed(dlp);
#endif // WITH_DLP
}

void ExerciseRemoteRequest(ConnectionObserverStubImpl &stubImpl, uint32_t code,
    FuzzedDataProvider &fdp)
{
    // Dispatch inherited concrete stub through OnRemoteRequest with a malicious parcel.
    uint32_t actualCode = CONNECTION_EVENT_CODES[code % CONNECTION_EVENT_COUNT];
    MessageParcel parcel;
    MessageParcel reply;
    MessageOption option;
    parcel.WriteInterfaceToken(std::u16string(FuzzUtil::Tokens::CONNECTION_OBSERVER));
    FuzzUtil::WriteMaliciousConnectionData(parcel, fdp);
    parcel.RewindRead(0);
    stubImpl.OnRemoteRequest(actualCode, parcel, reply, option);
}
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr || size < FuzzUtil::U32_AT_SIZE) {
        return false;
    }

    uint32_t code = FuzzUtil::GetU32Data(reinterpret_cast<const char *>(data));
    FuzzedDataProvider fdp(data + FuzzUtil::U32_AT_SIZE, size - FuzzUtil::U32_AT_SIZE);

    std::shared_ptr<ConnectionObserverClientImpl> owner = std::make_shared<ConnectionObserverClientImpl>();
    std::shared_ptr<ConnectionObserverClientImpl> emptyOwner;
    ConnectionObserverStubImpl stubImpl(fdp.ConsumeBool() ? owner : emptyOwner);

    ExerciseConnectionCallbacks(stubImpl, fdp);
    ExerciseRemoteRequest(stubImpl, code, fdp);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}