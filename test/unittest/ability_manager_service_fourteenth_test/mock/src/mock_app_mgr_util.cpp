/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 *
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

#include "utils/app_mgr_util.h"

#include "mock_app_mgr_service.h"
#include "mock_my_status.h"

namespace OHOS {
namespace AAFwk {
namespace {
// Reuse the complete gmock MockAppMgrService (implements all IAppMgr pure virtuals)
// and only customize IsDelayedProcessEnabled.
class MockAppMgrForDelayedExit : public AppExecFwk::MockAppMgrService {
public:
    bool IsDelayedProcessEnabled(int32_t pid) override
    {
        return MyStatus::GetInstance().mockDelayedExitEnabled_;
    }
};
} // namespace

sptr<OHOS::AppExecFwk::IAppMgr> AppMgrUtil::appMgr_ = nullptr;

// Link-time replacement of AppMgrUtil::GetAppMgr: returns a usable mock object only when
// mockEnableAppMgr_ is set (so other tests keep getting nullptr), and the mock object's
// IsDelayedProcessEnabled follows MyStatus::mockDelayedExitEnabled_.
OHOS::sptr<OHOS::AppExecFwk::IAppMgr> AppMgrUtil::GetAppMgr()
{
    if (!MyStatus::GetInstance().mockEnableAppMgr_) {
        return nullptr;
    }
    return sptr<OHOS::AppExecFwk::IAppMgr>(new MockAppMgrForDelayedExit());
}
}  // namespace AAFwk
}  // namespace OHOS
