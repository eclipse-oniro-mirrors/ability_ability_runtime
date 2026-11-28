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

#include "launch_service_key.h"

#include <functional>
#include <tuple>

namespace OHOS {
namespace AppExecFwk {
bool LaunchServiceKey::operator==(const LaunchServiceKey &other) const
{
    return std::tie(bundleName, moduleName, serviceName, userId, appIndex) ==
        std::tie(other.bundleName, other.moduleName, other.serviceName, other.userId, other.appIndex);
}

bool LaunchServiceKey::operator<(const LaunchServiceKey &other) const
{
    return std::tie(bundleName, moduleName, serviceName, userId, appIndex) <
        std::tie(other.bundleName, other.moduleName, other.serviceName, other.userId, other.appIndex);
}

size_t LaunchServiceKey::Hash::operator()(const LaunchServiceKey &key) const
{
    // boost::hash_combine style, kept identical to the previous in-class implementation.
    size_t seed = 0;
    auto combine = [&seed](size_t value) { seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2); };
    combine(std::hash<std::string>{}(key.bundleName));
    combine(std::hash<std::string>{}(key.moduleName));
    combine(std::hash<std::string>{}(key.serviceName));
    combine(std::hash<int32_t>{}(key.userId));
    combine(std::hash<int32_t>{}(key.appIndex));
    return seed;
}
} // namespace AppExecFwk
} // namespace OHOS
