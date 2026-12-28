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

#include "startupparam_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>

#include "fuzz_util.h"
#include "param.h"

using namespace OHOS::AbilityRuntime;

namespace OHOS {
LoadParam BuildLoadParam(FuzzedDataProvider& fdp)
{
    LoadParam loadParam;
    loadParam.abilityRecordId = fdp.ConsumeIntegral<int32_t>();
    loadParam.isShellCall = fdp.ConsumeBool();
    loadParam.instanceKey = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    loadParam.isKeepAlive = fdp.ConsumeBool();
    loadParam.isMainElementRunning = fdp.ConsumeBool();
    loadParam.isKeepAliveAppService = fdp.ConsumeBool();
    loadParam.extensionProcessMode = fdp.ConsumeIntegral<uint32_t>();
    loadParam.isStartupHide = fdp.ConsumeBool();
    loadParam.callingPid = fdp.ConsumeIntegral<int32_t>();
    loadParam.loadAbilityCallbackId = fdp.ConsumeIntegral<uint64_t>();
    loadParam.isPrelaunch = fdp.ConsumeBool();
    loadParam.isPreloadStart = fdp.ConsumeBool();
    loadParam.loadTimeout = fdp.ConsumeIntegral<int32_t>();
    loadParam.byCallStatus = fdp.ConsumeIntegral<int32_t>();
    loadParam.reusePid = fdp.ConsumeIntegral<int32_t>();
    loadParam.processMode = fdp.ConsumeIntegral<int32_t>();
    loadParam.requestId = fdp.ConsumeIntegral<int32_t>();
    loadParam.promotePriority = fdp.ConsumeBool();
    loadParam.callerUid = fdp.ConsumeIntegral<int32_t>();
    loadParam.callerPid = fdp.ConsumeIntegral<int32_t>();
    return loadParam;
}

bool ExerciseLoadParamRoundTrip(LoadParam& loadParam)
{
    // MarshallingTwo path.
    MessageParcel parcelTwo;
    (void)loadParam.MarshallingTwo(parcelTwo);

    // Full marshalling + unmarshalling round-trip.
    MessageParcel parcel;
    if (!loadParam.Marshalling(parcel)) {
        return false;
    }
    parcel.RewindRead(0);
    LoadParam* unmarshalled = LoadParam::Unmarshalling(parcel);
    if (unmarshalled != nullptr) {
        delete unmarshalled;
        unmarshalled = nullptr;
    }

    // ReadFromParcel path.
    MessageParcel readParcel;
    (void)loadParam.Marshalling(readParcel);
    readParcel.RewindRead(0);
    LoadParam readParam;
    (void)readParam.ReadFromParcel(readParcel);
    return true;
}

void ExerciseStartSpecifiedParam(FuzzedDataProvider& fdp)
{
    StartSpecifiedParam startSpecifiedParam;
    startSpecifiedParam.requestId = fdp.ConsumeIntegral<int32_t>();
    startSpecifiedParam.customProcess = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    startSpecifiedParam.processMode = fdp.ConsumeIntegral<int32_t>();
    startSpecifiedParam.isPreloadStart = fdp.ConsumeBool();

    MessageParcel specifiedParcel;
    (void)startSpecifiedParam.Marshalling(specifiedParcel);
    specifiedParcel.RewindRead(0);
    StartSpecifiedParam* unmarshalledSpecified = StartSpecifiedParam::Unmarshalling(specifiedParcel);
    if (unmarshalledSpecified != nullptr) {
        delete unmarshalledSpecified;
        unmarshalledSpecified = nullptr;
    }
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    LoadParam loadParam = BuildLoadParam(fdp);
    if (!ExerciseLoadParamRoundTrip(loadParam)) {
        return false;
    }
    ExerciseStartSpecifiedParam(fdp);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}