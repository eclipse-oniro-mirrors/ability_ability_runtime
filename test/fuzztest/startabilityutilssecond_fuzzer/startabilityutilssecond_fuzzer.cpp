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

#include "startabilityutilssecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <memory>
#include <string>
#include <vector>

#define private public
#define protected public
#include "start_ability_context.h"
#include "start_ability_utils.h"
#undef protected
#undef private

#include "ability_record.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
constexpr size_t ABILITY_INFO_MAX = 2;
constexpr uint8_t LINK_TYPE_MAX = static_cast<uint8_t>(AppExecFwk::LinkType::DEFAULT_APP);
constexpr uint8_t BUNDLE_TYPE_MAX = static_cast<uint8_t>(AppExecFwk::BundleType::SHARED);
}

Want BuildFuzzWant(FuzzedDataProvider& fdp)
{
    Want want;
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    ElementName element(bundleName, abilityName, "entry");
    want.SetElement(element);
    want.SetBundle(bundleName);
    if (fdp.ConsumeBool()) {
        want.SetParam(Want::PARAM_APP_CLONE_INDEX_KEY, fdp.ConsumeIntegral<int32_t>());
    }
    if (fdp.ConsumeBool()) {
        want.SetParam(Want::ATOMIC_SERVICE_SHARE_ROUTER, fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    }
    return want;
}

void ExerciseSelfRedirection(FuzzedDataProvider& fdp)
{
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    size_t infoCount = fdp.ConsumeIntegralInRange<size_t>(0, ABILITY_INFO_MAX);
    for (size_t i = 0; i < infoCount; ++i) {
        AppExecFwk::AbilityInfo info;
        info.allowSelfRedirect = fdp.ConsumeBool();
        info.linkType = static_cast<AppExecFwk::LinkType>(
            fdp.ConsumeIntegralInRange<uint8_t>(0, LINK_TYPE_MAX));
        info.applicationInfo.uid = fdp.ConsumeIntegral<int32_t>();
        info.applicationInfo.bundleType = static_cast<AppExecFwk::BundleType>(
            fdp.ConsumeIntegralInRange<uint8_t>(0, BUNDLE_TYPE_MAX));
        info.bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
        abilityInfos.emplace_back(info);
    }
    StartAbilityUtils::HandleSelfRedirection(fdp.ConsumeBool(), abilityInfos);
}

void ExerciseStartOptions(FuzzedDataProvider& fdp, Want& want,
    const sptr<IRemoteObject>& callerToken, int32_t userId)
{
    // GenerateAsCallerForAncoSessionId
    StartAbilityUtils::GenerateAsCallerForAncoSessionId();

    // GetVouchedCallerTokenId
    StartAbilityUtils::GetVouchedCallerTokenId(want, fdp.ConsumeBool());

    // RemoveAtomicServiceShareRouterIfNeeded
    AppExecFwk::AbilityInfo targetAbilityInfo;
    targetAbilityInfo.applicationInfo.bundleType = static_cast<AppExecFwk::BundleType>(
        fdp.ConsumeIntegralInRange<uint8_t>(0, BUNDLE_TYPE_MAX));
    StartAbilityUtils::RemoveAtomicServiceShareRouterIfNeeded(want, targetAbilityInfo,
        fdp.ConsumeIntegral<uint32_t>());

    // IsCallFromAncoShellOrBroker
    StartAbilityContext ctx;
    StartAbilityUtils::IsCallFromAncoShellOrBroker(callerToken, ctx);

    // ResolveTargetAppCloneIndex
    StartAbilityUtils::ResolveTargetAppCloneIndex(want, callerToken, userId);

    // StartUIAbilitiesProcessAppIndex
    int32_t appIndex = 0;
    StartAbilityUtils::StartUIAbilitiesProcessAppIndex(want, callerToken, userId, appIndex);

    // CreateStartExtensionInfo
    StartAbilityInfo::CreateStartExtensionInfo(want, userId, appIndex,
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));

    // FindExtensionInfo + GetAppBundleName
    auto abilityInfo = std::make_shared<StartAbilityInfo>();
    StartAbilityInfo::FindExtensionInfo(want, 0, userId, appIndex, abilityInfo,
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    if (abilityInfo != nullptr) {
        std::string appBundleName = abilityInfo->GetAppBundleName();
        (void)appBundleName;
    }
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    Want want = BuildFuzzWant(fdp);
    sptr<IRemoteObject> callerToken = nullptr;
    int32_t userId = fdp.ConsumeIntegral<int32_t>();

    ExerciseSelfRedirection(fdp);
    ExerciseStartOptions(fdp, want, callerToken, userId);

    return true;
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}