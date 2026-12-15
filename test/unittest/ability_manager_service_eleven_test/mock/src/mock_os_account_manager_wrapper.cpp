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

#include "os_account_manager_wrapper.h"

#include "mock_want_sender_control.h"

namespace OHOS {
namespace AppExecFwk {
int32_t WantSenderMockControl::osAccountLocalIdRet_ = -1;
int32_t WantSenderMockControl::cloneBundleInfoUid_ = -1;
std::string WantSenderMockControl::nameForUid_ = "";

ErrCode OsAccountManagerWrapper::GetOsAccountLocalIdFromUid(const int32_t uid, int32_t &id)
{
    if (WantSenderMockControl::osAccountLocalIdRet_ == 0) {
        id = 0;
        return static_cast<ErrCode>(0);
    }
    return static_cast<ErrCode>(-1);
}
} // namespace AppExecFwk
} // namespace OHOS