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

#include "abilitymgrecologicalruleinterceptorfourth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "ecological_rule_interceptor.h"
#undef private

#include "ability_record.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LEN = 64;
constexpr int32_t BUNDLE_TYPE_MIN = 0;
constexpr int32_t BUNDLE_TYPE_MAX = 3;
constexpr int32_t INVALID_BUNDLE_TYPE = 99;

sptr<Token> GetFuzzAbilityToken()
{
    sptr<Token> token = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.name = "FuzzAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    abilityRequest.abilityInfo.bundleName = "com.example.fuzzTest";
    abilityRequest.abilityInfo.applicationInfo = abilityRequest.appInfo;
    auto abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (abilityRecord != nullptr) {
        token = abilityRecord->GetToken();
    }
    return token;
}

Want BuildWant(FuzzedDataProvider &fdp)
{
    Want want;
    std::string callerBundle = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundle);
    std::string targetBundle = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    std::string targetAbility = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    ElementName element("", targetBundle, targetAbility);
    want.SetElement(element);
    want.SetParam(Want::PARAM_RESV_CALLER_UID, fdp.ConsumeIntegral<int32_t>());
    want.SetParam(Want::PARAM_RESV_CALLER_PID, fdp.ConsumeIntegral<int32_t>());
    return want;
}

void DoProcessParam(EcologicalRuleInterceptor &interceptor, FuzzedDataProvider &fdp)
{
    Want want = BuildWant(fdp);
    int32_t requestCode = fdp.ConsumeIntegral<int32_t>();
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    bool isWithUI = fdp.ConsumeBool();
    bool isVisible = fdp.ConsumeBool();
    bool isStartAsCaller = fdp.ConsumeBool();
    bool isTargetPlugin = fdp.ConsumeBool();
    sptr<IRemoteObject> token = GetFuzzAbilityToken();

    auto abilityInfo = std::make_shared<AbilityInfo>();
    abilityInfo->bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    abilityInfo->name = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    abilityInfo->isStageBasedModel = fdp.ConsumeBool();
    abilityInfo->applicationInfo.bundleType =
        static_cast<BundleType>(fdp.ConsumeIntegralInRange<int32_t>(BUNDLE_TYPE_MIN, BUNDLE_TYPE_MAX));
    abilityInfo->applicationInfo.appDistributionType = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    abilityInfo->applicationInfo.appProvisionType = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    abilityInfo->applicationInfo.applicationReservedFlag = fdp.ConsumeIntegral<int32_t>();

    // Empty host bundle name: caller info is resolved normally.
    AbilityInterceptorParam param = InterceptorParamBuilder(want, requestCode, userId).WithUI(isWithUI)
        .Visible(isVisible).CallerToken(token).AbilityInfo(abilityInfo)
        .Context<AbilityInterceptorParam::EcologicalCtx>({isStartAsCaller, isTargetPlugin, ""})
        .Build();
    interceptor.DoProcess(param);

    // Non-empty host bundle name: InitErmsCallerInfo skips caller info and the
    // host bundle overrides callerInfo.packageName.
    param = InterceptorParamBuilder(want, requestCode, userId).WithUI(isWithUI)
        .Visible(isVisible).CallerToken(token).AbilityInfo(abilityInfo)
        .Context<AbilityInterceptorParam::EcologicalCtx>({true, false, "com.example.host"})
        .Build();
    interceptor.DoProcess(param);
}

void QueryAtomicRule(EcologicalRuleInterceptor &interceptor, FuzzedDataProvider &fdp)
{
    Want want = BuildWant(fdp);
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    sptr<IRemoteObject> token = GetFuzzAbilityToken();
    AtomicServiceStartupRule rule;
    sptr<Want> replaceWant = new (std::nothrow) Want();
    StartAbilityContext ctx;
    interceptor.QueryAtomicServiceStartupRule(ctx, want, token, userId, rule, replaceWant);

    // Same caller/target bundle -> ERR_INVALID_CALLER guard.
    std::string sameBundle = fdp.ConsumeRandomLengthString(STRING_MAX_LEN);
    Want sameWant;
    sameWant.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, sameBundle);
    ElementName element("", sameBundle, fdp.ConsumeRandomLengthString(STRING_MAX_LEN));
    sameWant.SetElement(element);
    interceptor.QueryAtomicServiceStartupRule(ctx, sameWant, token, userId, rule, replaceWant);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr || size < sizeof(int32_t)) {
        return false;
    }
    FuzzedDataProvider fdp(data, size);
    auto interceptor = std::make_shared<EcologicalRuleInterceptor>();
    if (interceptor == nullptr) {
        return false;
    }
    DoProcessParam(*interceptor, fdp);
    QueryAtomicRule(*interceptor, fdp);

    // Full bundle-type range for the static helper.
    (void)interceptor->GetAppTypeByBundleType(BUNDLE_TYPE_MIN);
    (void)interceptor->GetAppTypeByBundleType(BUNDLE_TYPE_MAX);
    (void)interceptor->GetAppTypeByBundleType(INVALID_BUNDLE_TYPE);
    return true;
}
} // namespace

} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == nullptr) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}