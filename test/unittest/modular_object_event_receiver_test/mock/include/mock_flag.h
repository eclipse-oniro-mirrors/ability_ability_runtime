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

#ifndef MOCK_FLAG_H
#define MOCK_FLAG_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "bundle_info.h"

class MockFlag {
public:
    static void Reset();

    // DelayedSingleton instances return nullptr when true
    static bool singletonNull;

    // BundleMgrHelper
    static bool getBundleInfosRet;
    static std::vector<OHOS::AppExecFwk::BundleInfo> bundleInfos;
    static bool getBundleInfoRet;
    static OHOS::AppExecFwk::BundleInfo bundleInfo;

    // ModularObjectExtensionRdbStorageMgr
    static std::map<std::string, uint32_t> versionRecords;
    static int32_t insertOrUpdateRet;

    // OsAccountManagerWrapper
    static int32_t currentActiveAccountId;
};
#endif  // MOCK_FLAG_H
