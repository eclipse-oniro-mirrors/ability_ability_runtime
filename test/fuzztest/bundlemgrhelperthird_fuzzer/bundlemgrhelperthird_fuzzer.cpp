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

#include "bundlemgrhelperthird_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <memory>
#include <string>
#include <vector>
#define private public
#define protected public
#include "bundle_mgr_helper.h"
#include "bundle_info.h"
#undef protected
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t U32_AT_SIZE = 4;
constexpr size_t STRING_MAX_LENGTH = 128;
}

void BundleMgrHelperFuzztest3(bool boolParam, const std::string &stringParam, int32_t int32Param)
{
    std::shared_ptr<BundleMgrHelper> bmHelper = std::make_shared<BundleMgrHelper>();

    std::string bundleName;
    int32_t appIndex = 0;
    bmHelper->GetNameAndIndexForUid(int32Param, bundleName, appIndex);

    Want want;
    ExtensionAbilityInfo extensionInfo;
    bmHelper->GetSandboxExtAbilityInfoOptimal(want, int32Param, int32Param, int32Param, extensionInfo);
    bmHelper->QueryExtensionAbilityInfoOptimal(want, int32Param, int32Param, extensionInfo);

    std::vector<BundleInfo> bundleInfos;
    bmHelper->GetBundleInfosV9(int32Param, bundleInfos, int32Param);

    bmHelper->QueryExtensionAbilityInfoByUriOptimal(stringParam, int32Param, extensionInfo);

    std::vector<IpcGroupInfo> ipcGroupInfos;
    bmHelper->QueryIpcGroupInfos(stringParam, int32Param, ipcGroupInfos);

    AppProvisionInfo appProvisionInfo;
    bmHelper->GetAppProvisionInfo(stringParam, int32Param, appProvisionInfo);

    LaunchServicesResult launchServicesResult;
    bmHelper->GetLaunchServices(stringParam, stringParam, int32Param, launchServicesResult);

    bool forbidden = false;
    bmHelper->IsApplicationDisableForbidden(stringParam, int32Param, int32Param, forbidden);

    ElementName element;
    AbilityInfo abilityInfo;
    bmHelper->QuerySandboxCloneAbilityInfo(stringParam, element, int32Param, int32Param, abilityInfo, int32Param);

    AppClonePreference preference;
    bmHelper->GetAppClonePreference(stringParam, int32Param, preference);

    int32_t dualAppIndex = 0;
    bmHelper->GetDualModeBundleInfo(stringParam, int32Param, dualAppIndex);

    bmHelper->GetPluginAbilityInfo(stringParam, stringParam, stringParam, stringParam, int32Param, abilityInfo);

    BundleInfo bundleInfo;
    bmHelper->GetCloneBundleInfoExt(stringParam, static_cast<uint32_t>(int32Param), int32Param, int32Param,
        bundleInfo);

    std::vector<AbilityInfo> abilityInfos;
    bmHelper->GetLauncherAbilityInfoSync(stringParam, int32Param, abilityInfos);

    bmHelper->QueryAbilityInfos(want, int32Param, abilityInfos);
    bmHelper->QueryEnabledAbilityInfo(want, int32Param, abilityInfo);

    std::vector<ExtensionAbilityInfo> extensionInfos;
    bmHelper->QueryExtensionAbilityInfosV9(want, int32Param, extensionInfos);
    bmHelper->QueryEnabledExtensionAbilityInfo(want, int32Param, extensionInfo);

    bmHelper->SetBundleFirstLaunch(stringParam, int32Param, int32Param, boolParam);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    if (data == nullptr) {
        return false;
    }

    FuzzedDataProvider fdp(data, size);
    bool boolParam = fdp.ConsumeBool();
    std::string stringParam = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t int32Param = fdp.ConsumeIntegral<int32_t>();
    BundleMgrHelperFuzztest3(boolParam, stringParam, int32Param);
    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr) {
        return 0;
    }

    if (size < OHOS::U32_AT_SIZE) {
        return 0;
    }

    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
