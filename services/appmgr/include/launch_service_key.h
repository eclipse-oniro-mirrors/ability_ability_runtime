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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_KEY_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_KEY_H

#include <cstdint>
#include <string>

namespace OHOS {
namespace AppExecFwk {
// Identity of a launch service instance. Extracted from LaunchServiceManager so that
// LaunchServiceConnectManager (and other server-side components) can key connection state on the
// same identity without depending on LaunchServiceManager internals.
struct LaunchServiceKey {
    std::string bundleName;
    std::string moduleName;
    std::string serviceName;
    int32_t userId = 0;
    int32_t appIndex = 0;

    bool operator==(const LaunchServiceKey &other) const;
    // Ordering so the key can be used as std::map key (used by LaunchServiceConnectManager).
    bool operator<(const LaunchServiceKey &other) const;

    struct Hash {
        size_t operator()(const LaunchServiceKey &key) const;
    };
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_KEY_H
