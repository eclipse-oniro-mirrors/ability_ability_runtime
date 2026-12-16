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

#include "abilitykeepaliveservicesecond_fuzzer.h"

#define private public
#include "ability_keep_alive_service.h"
#include "ability_fuzz_util.h"
#undef private

#include "keep_alive_info.h"

#include <fuzzer/FuzzedDataProvider.h>

namespace OHOS {
using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;
namespace {

void SanitizeBundleName(KeepAliveInfo &info)
{
    // bundleName is serialized into a JSON key by the data manager; the raw fuzz
    // bytes may be invalid UTF-8, which makes nlohmann::json::dump() throw and
    // abort the process. Keep it 7-bit ASCII so the string is always valid UTF-8.
    for (auto &ch : info.bundleName) {
        ch = static_cast<char>(static_cast<unsigned char>(ch) & 0x7F);
    }
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto &abilityKeepAliveService = AbilityKeepAliveService::GetInstance();

    KeepAliveInfo info;
    AbilityFuzzUtil::GetRandomKeepAliveInfo(fdp, info);
    SanitizeBundleName(info);

    // Exercise the set / unset entry points and the private SetKeepAliveTrue helper.
    (void)abilityKeepAliveService.SetApplicationKeepAlive(info, fdp.ConsumeBool());
    (void)abilityKeepAliveService.SetApplicationKeepAlive(info, false);
    (void)abilityKeepAliveService.SetKeepAliveTrue(info);
    (void)abilityKeepAliveService.SetAppServiceExtensionKeepAlive(info, fdp.ConsumeBool());
    (void)abilityKeepAliveService.SetAppServiceExtensionKeepAlive(info, false);

    // A negative user id triggers the GetValidUserId fallback inside SetApplicationKeepAlive.
    KeepAliveInfo negativeUserInfo = info;
    negativeUserInfo.userId = -1;
    (void)abilityKeepAliveService.SetApplicationKeepAlive(negativeUserInfo, true);

    return true;
}
} // namespace
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}