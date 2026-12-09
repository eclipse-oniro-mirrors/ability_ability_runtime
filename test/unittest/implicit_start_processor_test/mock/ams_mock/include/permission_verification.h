/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef OHOS_ABILITY_RUNTIME_PERMISSION_VERIFICATION_H
#define OHOS_ABILITY_RUNTIME_PERMISSION_VERIFICATION_H

#include <string>

#include "singleton.h"
#include "want.h"

namespace OHOS {
namespace AAFwk {
class PermissionVerification : public DelayedSingleton<PermissionVerification> {
public:
    PermissionVerification() = default;
    ~PermissionVerification() = default;

    static bool verifyCallingPermissionRet_;
    static bool verifyBackgroundCallPermissionRet_;

    // Call recording for the invisible-ability permission gate assertions.
    static int verifyCallingPermissionCount_;
    static std::string lastPermissionName_;
    static uint32_t lastSpecifyTokenId_;
    static bool isSaCallByTokenIdRet_;

    bool VerifyCallingPermission(const std::string &permissionName, const uint32_t specifyTokenId = 0) const;

    bool VerifyBackgroundCallPermission(const bool isBackgroundCall) const;

    bool IsSystemAppCall() const;

    bool IsSACall() const;

    bool IsSACallByTokenId(uint32_t callerTokenId) const;

    bool VerifyDlpPermission(Want &want) const;
};
} // namespace AAFwk
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_PERMISSION_VERIFICATION_H
