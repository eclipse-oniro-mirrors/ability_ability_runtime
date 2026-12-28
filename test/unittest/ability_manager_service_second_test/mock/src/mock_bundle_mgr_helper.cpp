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

#include "bundle_mgr_helper.h"

#include "mock_my_status.h"

namespace OHOS {
namespace AppExecFwk {
ErrCode BundleMgrHelper::GetDualModeBundleInfo(const std::string &bundleName, int32_t userId, int32_t &appIndex)
{
    if (!AAFwk::MyStatus::GetInstance().bmhMockDualMode_) {
        appIndex = 0;
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    appIndex = AAFwk::MyStatus::GetInstance().bmhDualModeAppIndex_;
    return ERR_OK;
}

ErrCode BundleMgrHelper::QueryCloneExtensionAbilityInfoWithAppIndex(const ElementName &element, int32_t flags,
    int32_t appCloneIndex, ExtensionAbilityInfo &extensionInfo, int32_t userId)
{
    if (!AAFwk::MyStatus::GetInstance().bmhMockQueryCloneExtension_) {
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    extensionInfo.bundleName = element.GetBundleName();
    extensionInfo.name = element.GetAbilityName();
    extensionInfo.moduleName = element.GetModuleName();
    extensionInfo.appIndex = appCloneIndex;
    extensionInfo.type = ExtensionAbilityType::SERVICE;
    extensionInfo.applicationInfo.name = element.GetBundleName();
    extensionInfo.applicationInfo.bundleName = element.GetBundleName();
    extensionInfo.applicationInfo.appIndex = appCloneIndex;
    return ERR_OK;
}
}  // namespace AppExecFwk
}  // namespace OHOS