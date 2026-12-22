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

#ifndef MOCK_BUNDLE_MGR_HELPER_H
#define MOCK_BUNDLE_MGR_HELPER_H

#include <cstdint>
#include <string>
#include <vector>

#include "bundle_info.h"
#include "mock_flag.h"
#include "singleton.h"

namespace OHOS {
namespace AppExecFwk {

class BundleMgrHelper {
    DECLARE_DELAYED_SINGLETON(BundleMgrHelper);
public:
    BundleMgrHelper() = default;
    ~BundleMgrHelper() = default;

    void Reset()
    {
        getBundleInfosCount = 0;
        getBundleInfoCount = 0;
        lastGetBundleInfosUserId = -1;
        lastGetBundleInfosFlags = 0;
        lastGetBundleInfoName.clear();
        lastGetBundleInfoUserId = -1;
    }

    bool GetBundleInfos(int32_t flags, std::vector<BundleInfo> &bundleInfos, int32_t userId)
    {
        getBundleInfosCount++;
        lastGetBundleInfosFlags = flags;
        lastGetBundleInfosUserId = userId;
        if (!MockFlag::getBundleInfosRet) {
            return false;
        }
        bundleInfos = MockFlag::bundleInfos;
        return true;
    }

    bool GetBundleInfo(const std::string &bundleName, int32_t flags, BundleInfo &bundleInfo, int32_t userId)
    {
        getBundleInfoCount++;
        lastGetBundleInfoName = bundleName;
        lastGetBundleInfoUserId = userId;
        if (!MockFlag::getBundleInfoRet) {
            return false;
        }
        bundleInfo = MockFlag::bundleInfo;
        return true;
    }

    int32_t getBundleInfosCount = 0;
    int32_t getBundleInfoCount = 0;
    int32_t lastGetBundleInfosUserId = -1;
    int32_t lastGetBundleInfosFlags = 0;
    std::string lastGetBundleInfoName;
    int32_t lastGetBundleInfoUserId = -1;
};
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // MOCK_BUNDLE_MGR_HELPER_H
