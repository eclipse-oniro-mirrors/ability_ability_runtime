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

#ifndef OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_BUNDLE_MGR_HELPER_MOCK_H
#define OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_BUNDLE_MGR_HELPER_MOCK_H

#include <string>

namespace OHOS {
namespace AppExecFwk {
// Test-only toggles consumed by the strong overrides of
// BundleMgrHelper::GetBundleInfoV9 / GetCloneBundleInfo
// (mock/src/bundle_mgr_helper_mock.cpp).
class BundleMgrHelperMock {
public:
    static int32_t getBundleInfoV9Result;
    static int32_t getCloneBundleInfoResult;
    static std::string bundleName;

    static void Reset();
};
} // namespace AppExecFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_BUNDLE_MGR_HELPER_MOCK_H
