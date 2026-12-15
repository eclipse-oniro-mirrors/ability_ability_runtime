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

#ifndef MOCK_WANT_SENDER_CONTROL_H
#define MOCK_WANT_SENDER_CONTROL_H

#include <string>

namespace OHOS {
namespace AppExecFwk {
/*
 * Controllable flags for the minimal mocks that let AbilityManagerService::GetWantSender
 * reach its publisherUid computation in a unit-test environment. Defaults mirror the
 * real (IPC-backed) helpers failing in a UT process, so existing tests are unaffected.
 */
class WantSenderMockControl {
public:
    // OsAccountManagerWrapper::GetOsAccountLocalIdFromUid return value.
    // 0 => success (id = 0); non-zero => failure (mirrors real UT behavior).
    static int32_t osAccountLocalIdRet_;
    // BundleMgrHelper::GetCloneBundleInfo: -1 => fail (real-like); >= 0 => success with this uid.
    static int32_t cloneBundleInfoUid_;
    // BundleMgrHelper::GetNameForUid: empty => fail; non-empty => success returning this name.
    static std::string nameForUid_;
};
} // namespace AppExecFwk
} // namespace OHOS
#endif // MOCK_WANT_SENDER_CONTROL_H
