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
#ifndef OHOS_ABILITY_RUNTIME_BUNDLE_MGR_HELPER_H
#define OHOS_ABILITY_RUNTIME_BUNDLE_MGR_HELPER_H

#include "bundle_mgr_interface.h"

namespace OHOS {
namespace AppExecFwk {
using Want = OHOS::AAFwk::Want;

class BundleMgrHelper {
public:
    BundleMgrHelper();
    ~BundleMgrHelper();
    static std::shared_ptr<BundleMgrHelper> GetInstance();

    bool QueryEnabledAbilityInfo(const Want &want, int32_t userId, AbilityInfo &abilityInfo);

    bool QueryEnabledExtensionAbilityInfo(const Want &want, int32_t userId, ExtensionAbilityInfo &extensionInfo);
    ErrCode GetDualModeBundleInfo(const std::string &bundleName, int32_t userId, int32_t &appIndex);

    bool GetBundleInfo(const std::string &bundleName, const BundleFlag flag, BundleInfo &bundleInfo, int32_t userId);

    ErrCode GetSignatureInfoByBundleName(const std::string &bundleName, SignatureInfo &signatureInfo);

    static bool isBundleManagerHelperNull;
    static bool retQueryEnabledAbilityInfo;
    static bool retQueryEnabledExtensionAbilityInfo;
    static AbilityInfo abilityInfoResult;
    static ExtensionAbilityInfo extensionInfoResult;
    static int32_t dualModeBundleAppIndex;
    static bool retGetBundleInfo;
    static ErrCode retGetSignatureInfoByBundleName;
    static BundleInfo bundleInfoResult;
    static SignatureInfo signatureInfoResult;
};
}  // namespace AppExecFwk
}  // namespace OHOS
#endif
