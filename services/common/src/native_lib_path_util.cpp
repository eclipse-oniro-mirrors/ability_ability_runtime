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

#include "native_lib_path_util.h"

#include "constants.h"
#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AppExecFwk {

std::string GetDefaultAppLibPath(const std::string &nativeLibraryPath)
{
    if (nativeLibraryPath.empty()) {
        return "";
    }
    std::string path = nativeLibraryPath;
    if (path.back() == '/') {
        path.pop_back();
    }
    std::string libPath = AbilityBase::Constants::LOCAL_CODE_PATH;
    libPath += (libPath.back() == '/') ? path : "/" + path;
    TAG_LOGD(AAFwkTag::APPMGR, "default app lib path: %{private}s", libPath.c_str());
    return libPath;
}

} // namespace AppExecFwk
} // namespace OHOS
