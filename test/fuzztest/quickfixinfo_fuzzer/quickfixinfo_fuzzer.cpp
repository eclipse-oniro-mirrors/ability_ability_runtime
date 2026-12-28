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

#include "quickfixinfo_fuzzer.h"
#include "fuzz_util.h"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "parcel.h"
#include "quick_fix_info.h"

using namespace OHOS::AAFwk;
using namespace OHOS;

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr) {
        return false;
    }

    FuzzedDataProvider fdp(data, size);

    std::string bundleName = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    uint32_t versionCode = fdp.ConsumeIntegral<uint32_t>();
    std::string versionName = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);

    ApplicationQuickFixInfo info;
    info.bundleName = bundleName;
    info.bundleVersionCode = versionCode;
    info.bundleVersionName = versionName;

    // Marshalling -> Unmarshalling round-trip (Unmarshalling internally calls ReadFromParcel).
    Parcel parcel;
    info.Marshalling(parcel);
    std::unique_ptr<ApplicationQuickFixInfo> out(ApplicationQuickFixInfo::Unmarshalling(parcel));

    // ReadFromParcel on an empty parcel exercises the null AppqfInfo branch.
    Parcel emptyParcel;
    ApplicationQuickFixInfo readInfo;
    readInfo.ReadFromParcel(emptyParcel);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
