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

#include "launchserviceinfo_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#include "launch_service_info.h"
#include "parcel.h"

using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

void FuzzLaunchServiceDescriptor(FuzzedDataProvider &fdp)
{
    LaunchServiceDescriptor descriptor;
    descriptor.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.serviceName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.userId = fdp.ConsumeIntegral<int32_t>();
    descriptor.appIndex = fdp.ConsumeIntegral<int32_t>();

    (void)descriptor.IsValid();

    Parcel parcel;
    (void)descriptor.Marshalling(parcel);
    parcel.RewindRead(0);
    (void)descriptor.ReadFromParcel(parcel);
    parcel.RewindRead(0);
    LaunchServiceDescriptor *descriptorPtr = LaunchServiceDescriptor::Unmarshalling(parcel);
    delete descriptorPtr;
}

void FuzzLaunchServiceInformation(FuzzedDataProvider &fdp)
{
    LaunchServiceDescriptor descriptor;
    descriptor.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.serviceName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.userId = fdp.ConsumeIntegral<int32_t>();
    descriptor.appIndex = fdp.ConsumeIntegral<int32_t>();

    LaunchServiceInformation information;
    information.descriptor = descriptor;
    information.state = static_cast<LaunchServiceState>(fdp.ConsumeIntegral<int32_t>());
    information.pid = fdp.ConsumeIntegral<int32_t>();

    Parcel parcel;
    (void)information.Marshalling(parcel);
    parcel.RewindRead(0);
    (void)information.ReadFromParcel(parcel);
    parcel.RewindRead(0);
    LaunchServiceInformation *informationPtr = LaunchServiceInformation::Unmarshalling(parcel);
    delete informationPtr;
}

void FuzzLaunchServiceStateData(FuzzedDataProvider &fdp)
{
    LaunchServiceDescriptor descriptor;
    descriptor.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.serviceName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.userId = fdp.ConsumeIntegral<int32_t>();
    descriptor.appIndex = fdp.ConsumeIntegral<int32_t>();

    LaunchServiceStateData data;
    data.descriptor = descriptor;
    data.state = static_cast<LaunchServiceState>(fdp.ConsumeIntegral<int32_t>());

    Parcel parcel;
    (void)data.Marshalling(parcel);
    parcel.RewindRead(0);
    (void)data.ReadFromParcel(parcel);
    parcel.RewindRead(0);
    LaunchServiceStateData *dataPtr = LaunchServiceStateData::Unmarshalling(parcel);
    delete dataPtr;
}

void FuzzLaunchServiceProcessStateData(FuzzedDataProvider &fdp)
{
    LaunchServiceDescriptor descriptor;
    descriptor.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.serviceName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    descriptor.userId = fdp.ConsumeIntegral<int32_t>();
    descriptor.appIndex = fdp.ConsumeIntegral<int32_t>();

    LaunchServiceProcessStateData data;
    data.descriptor = descriptor;
    data.pid = fdp.ConsumeIntegral<int32_t>();
    data.state = static_cast<LaunchServiceProcessState>(fdp.ConsumeIntegral<int32_t>());

    Parcel parcel;
    (void)data.Marshalling(parcel);
    parcel.RewindRead(0);
    (void)data.ReadFromParcel(parcel);
    parcel.RewindRead(0);
    LaunchServiceProcessStateData *dataPtr = LaunchServiceProcessStateData::Unmarshalling(parcel);
    delete dataPtr;
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    FuzzLaunchServiceDescriptor(fdp);
    FuzzLaunchServiceInformation(fdp);
    FuzzLaunchServiceStateData(fdp);
    FuzzLaunchServiceProcessStateData(fdp);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}