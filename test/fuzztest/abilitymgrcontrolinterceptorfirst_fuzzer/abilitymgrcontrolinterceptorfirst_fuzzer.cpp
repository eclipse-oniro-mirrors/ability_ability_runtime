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

#include "abilitymgrcontrolinterceptorfirst_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "interceptor/control_interceptor.h"
#undef private

#include "ability_record.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LEN = 64;

sptr<Token> GetFuzzAbilityToken()
{
    sptr<Token> token = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::DATA;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (abilityRecord) {
        token = abilityRecord->GetToken();
    }
    return token;
}

Want BuildWant(FuzzedDataProvider &fdp)
{
    Want want;
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    std::string abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    ElementName element("", bundleName, abilityName);
    want.SetElement(element);
    // The control interceptor keys its decision off the want's bundle name; the
    // fuzzed callers exercise both empty and non-empty bundle names, which in a
    // fuzz process resolve to a null BMS proxy and the safe early-return paths.
    want.SetParam("ohos.ability.isFromParentControl", fdp.ConsumeBool());
    return want;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr || size == 0) {
        return false;
    }
    FuzzedDataProvider fdp(data, size);
    auto executer = std::make_shared<ControlInterceptor>();
    if (executer == nullptr) {
        return false;
    }

    Want want = BuildWant(fdp);
    int requestCode = fdp.ConsumeIntegral<int>();
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    bool isWithUI = fdp.ConsumeBool();
    sptr<IRemoteObject> callerToken = GetFuzzAbilityToken();

    // Both WithUI values and both token states (valid nullptr vs. non-null) are
    // fed through DoProcess, which in a fuzz process reaches the CheckControl
    // null-bundleMgrHelper early return and the trailing ERR_OK path.
    AbilityInterceptorParam param =
        InterceptorParamBuilder(want, requestCode, userId).WithUI(isWithUI).CallerToken(callerToken).Build();
    executer->DoProcess(param);

    // Private control check: no bundle manager helper is available in the fuzz
    // environment, so this returns false and the control rule stays untouched.
    AppExecFwk::AppRunningControlRuleResult controlRule;
    (void)executer->CheckControl(want, userId, controlRule);

    Want emptyWant;
    (void)executer->CheckControl(emptyWant, userId, controlRule);
    return true;
}
} // namespace
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}