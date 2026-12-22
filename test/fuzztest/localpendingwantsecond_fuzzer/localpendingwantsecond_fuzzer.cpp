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

#include "localpendingwantsecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <memory>

#include "local_pending_want.h"
#include "parcel.h"

using namespace OHOS::AbilityRuntime::WantAgent;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::shared_ptr<AAFwk::Want> want = std::make_shared<AAFwk::Want>();
    int32_t operType = fdp.ConsumeIntegral<int32_t>();

    LocalPendingWant localPendingWant = LocalPendingWant(bundleName, want, operType);

    // Setters not covered by the reference fuzzer
    localPendingWant.SetUid(fdp.ConsumeIntegral<int32_t>());
    localPendingWant.SetHashCode(fdp.ConsumeIntegral<int32_t>());
    localPendingWant.SetTokenId(fdp.ConsumeIntegral<uint32_t>());
    localPendingWant.SetWant(nullptr);

    // Marshalling / Unmarshalling round-trip
    Parcel parcel;
    localPendingWant.Marshalling(parcel);
    std::unique_ptr<LocalPendingWant> unmarshalled(LocalPendingWant::Unmarshalling(parcel));
    if (unmarshalled != nullptr) {
        unmarshalled->GetBundleName();
        unmarshalled->GetUid();
        unmarshalled->GetType();
        unmarshalled->GetWant();
        unmarshalled->GetHashCode();
        unmarshalled->GetTokenId();
    }

    // IsEquals null-branch coverage
    std::shared_ptr<LocalPendingWant> nullWant;
    std::shared_ptr<LocalPendingWant> realWant = std::make_shared<LocalPendingWant>(bundleName, want, operType);
    LocalPendingWant::IsEquals(nullWant, nullWant);
    LocalPendingWant::IsEquals(realWant, nullWant);
    LocalPendingWant::IsEquals(nullWant, realWant);
    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}