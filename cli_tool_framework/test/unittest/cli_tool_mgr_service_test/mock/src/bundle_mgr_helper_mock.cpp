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

#include "bundle_mgr_helper_mock.h"

namespace OHOS {
namespace AppExecFwk {
int32_t BundleMgrHelperMock::getBundleInfoV9Result = 0;
int32_t BundleMgrHelperMock::getCloneBundleInfoResult = 0;
std::string BundleMgrHelperMock::bundleName;

void BundleMgrHelperMock::Reset()
{
    getBundleInfoV9Result = 0;
    getCloneBundleInfoResult = 0;
    bundleName.clear();
}

// Strong overrides of the appkit_manager_helper (shared library) entry points
// ToolUtil::GetBundleInfoByTokenId calls. Linked ahead of the shared library,
// so the definitions here take precedence for the test executable's own
// references; the real library still supplies every other BundleMgrHelper
// method used by the sources compiled into this target.
ErrCode BundleMgrHelper::GetBundleInfoV9(
    const std::string &bundleName, int32_t flags, BundleInfo &bundleInfo, int32_t userId)
{
    bundleInfo.name = BundleMgrHelperMock::bundleName;
    return static_cast<ErrCode>(BundleMgrHelperMock::getBundleInfoV9Result);
}

ErrCode BundleMgrHelper::GetCloneBundleInfo(
    const std::string &bundleName, int32_t flags, int32_t appCloneIndex, BundleInfo &bundleInfo, int32_t userId)
{
    bundleInfo.name = BundleMgrHelperMock::bundleName;
    return static_cast<ErrCode>(BundleMgrHelperMock::getCloneBundleInfoResult);
}
} // namespace AppExecFwk
} // namespace OHOS
