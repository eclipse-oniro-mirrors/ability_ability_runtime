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

#include "accesstoken_kit.h"
#include "accesstoken_kit_mock.h"
#include "ipc_skeleton.h"

namespace OHOS {
namespace CliTool {
int32_t AccessTokenKitMock::getHapTokenInfoRet = 1;  // non-zero default = failure
std::string AccessTokenKitMock::hapBundleName;
int32_t AccessTokenKitMock::hapInstIndex = 0;
int32_t AccessTokenKitMock::hapUserID = 0;

void AccessTokenKitMock::Reset()
{
    getHapTokenInfoRet = 1;
    hapBundleName.clear();
    hapInstIndex = 0;
    hapUserID = 0;
}
} // namespace CliTool
} // namespace OHOS

namespace OHOS {
namespace Security {
namespace AccessToken {

ATokenTypeEnum AccessTokenKit::GetTokenTypeFlag(uint64_t tokenID)
{
    // Return TOKEN_NATIVE for native tokens, TOKEN_HAP for others
    if (tokenID == TOKEN_NATIVE) {
        return ATokenTypeEnum::TOKEN_NATIVE;
    }
    return ATokenTypeEnum::TOKEN_HAP;
}

int32_t AccessTokenKit::VerifyAccessToken(AccessTokenID tokenID, const std::string &permissionName, bool crossIpc)
{
    (void)tokenID;
    (void)permissionName;
    (void)crossIpc;
    return PermissionState::PERMISSION_GRANTED;
}

int32_t AccessTokenKit::DeleteToolTokenByPid(int32_t pid)
{
    (void)pid;
    return 0;  // Mock implementation - return success
}

// Strong override of the libaccesstoken_sdk (shared) entry point
// ToolUtil::GetBundleInfoByTokenId calls after the token-type check. Linked
// ahead of the shared library, so this definition takes precedence for the
// test executable's own references; the SDK still supplies every other
// AccessTokenKit entry point. Default ret != 0 (see AccessTokenKitMock::Reset)
// preserves the pre-mock failure behavior the existing suites rely on.
int AccessTokenKit::GetHapTokenInfo(AccessTokenID tokenID, HapTokenInfo &hapInfo)
{
    (void)tokenID;
    if (OHOS::CliTool::AccessTokenKitMock::getHapTokenInfoRet != 0) {
        return OHOS::CliTool::AccessTokenKitMock::getHapTokenInfoRet;
    }
    hapInfo.bundleName = OHOS::CliTool::AccessTokenKitMock::hapBundleName;
    hapInfo.instIndex = OHOS::CliTool::AccessTokenKitMock::hapInstIndex;
    hapInfo.userID = OHOS::CliTool::AccessTokenKitMock::hapUserID;
    return 0;  // AccessTokenKitRet::RET_SUCCESS == 0
}

} // namespace AccessToken
} // namespace Security
} // namespace OHOS
