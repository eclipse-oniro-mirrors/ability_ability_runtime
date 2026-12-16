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

#include "abilitypermissionutilthird_fuzzer.h"

#define private public
#define protected public
#include "ability_permission_util.h"
#undef protected
#undef private

#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>

#include "running_process_info.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace {
constexpr const char* IS_DELEGATOR_CALL = "isDelegatorCall";
}

namespace OHOS {
namespace AAFwk {
/*
 * IsDelegatorCall is declared in ability_permission_util.h but defined inline in
 * ability_permission_util.cpp and never odr-used inside that translation unit, so the
 * compiler does not emit a linkable symbol for it. Provide the definition here (mirroring
 * the production body) so the fuzzer can drive it directly.
 */
bool AbilityPermissionUtil::IsDelegatorCall(const AppExecFwk::RunningProcessInfo& processInfo,
    const AbilityRequest& abilityRequest) const
{
    /*
     * To make sure the AbilityDelegator is not counterfeited
     *   1. The caller-process must be test-process
     *   2. The callerToken must be nullptr
     */
    if (processInfo.isTestProcess &&
        !abilityRequest.callerToken && abilityRequest.want.GetBoolParam(IS_DELEGATOR_CALL, false)) {
        return true;
    }
    return false;
}
} // namespace AAFwk
} // namespace OHOS

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    AbilityPermissionUtil& util = AbilityPermissionUtil::GetInstance();

    AppExecFwk::RunningProcessInfo processInfo;
    processInfo.isTestProcess = fdp.ConsumeBool();

    AbilityRequest abilityRequest;
    abilityRequest.want.SetParam(IS_DELEGATOR_CALL, fdp.ConsumeBool());

    util.IsDelegatorCall(processInfo, abilityRequest);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}