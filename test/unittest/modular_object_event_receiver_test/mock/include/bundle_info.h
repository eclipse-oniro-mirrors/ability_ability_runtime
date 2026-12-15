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

#ifndef MOCK_BUNDLE_INFO_H
#define MOCK_BUNDLE_INFO_H

#include <cstdint>
#include <string>
#include <vector>

namespace OHOS {
namespace AppExecFwk {

enum BundleFlag {
    GET_BUNDLE_INFO_DEFAULT = 0x00000000,
    GET_BUNDLE_WITH_ABILITIES = 0x00000001,
    GET_BUNDLE_WITH_EXTENSION_INFO = 0x00000002,
};

enum class ExtensionAbilityType {
    UNSPECIFIED = 0,
    WORK_SCHEDULER = 1,
    INPUT_METHOD = 2,
    MODULAR_OBJECT = 3,
};

struct Metadata {
    std::string name;
    std::string value;
};

struct ExtensionInfo {
    std::string bundleName;
    std::string moduleName;
    std::string name;
    int32_t appIndex = 0;
    ExtensionAbilityType type = ExtensionAbilityType::UNSPECIFIED;
    std::vector<Metadata> metadata;
};

struct BundleInfo {
    std::string name;
    int32_t appIndex = 0;
    uint32_t versionCode = 0;
    std::vector<ExtensionInfo> extensionInfos;
};
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // MOCK_BUNDLE_INFO_H
