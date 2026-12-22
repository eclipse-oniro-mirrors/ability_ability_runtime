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

// Test-only shadow of the real inner-api "ability_manager_client.h": this directory sits
// FIRST on the include search path of cli_tool_mgr_service_test, so the production
// cli_tool_manager_service.cpp compiled into that target resolves this trimmed mock.
// Only the skill-dispatch face used by climgr is modeled (QuerySkillType /
// ExecuteInAppSkillWithTokenId); the mock captures the SkillExecuteRequest handed over
// the "IPC" seam so tests can assert the climgr-side stamping contract.

#ifndef OHOS_ABILITY_RUNTIME_ABILITY_MANAGER_CLIENT_MOCK_H
#define OHOS_ABILITY_RUNTIME_ABILITY_MANAGER_CLIENT_MOCK_H

#include <memory>
#include <string>

#include "errors.h"
#include "skill/skill_execute_param.h"
#include "skill_execute_callback_stub.h"

namespace OHOS {
namespace AAFwk {

class AbilityManagerClient {
public:
    static std::shared_ptr<AbilityManagerClient> GetInstance();
    ~AbilityManagerClient() = default;

    /**
     * @brief Mock of the bundle-backed skill type query; returns mockQueryRet_ and
     *        writes mockSkillTypeValue_ to the out-param.
     */
    ErrCode QuerySkillType(const std::string &bundleName, const std::string &moduleName,
        const std::string &skillName, int32_t userId, uint32_t callerTokenId, int32_t &skillType);

    /**
     * @brief Mock of the skill dispatch entry; captures the request and callback, then
     *        returns mockExecuteRet_.
     */
    ErrCode ExecuteInAppSkillWithTokenId(const AppExecFwk::SkillExecuteRequest &request,
        const sptr<ISkillExecuteCallback> &callback);

    // ---- capture / knobs (reset by the test fixture SetUp) ----
    ErrCode mockQueryRet_ = ERR_OK;
    int32_t mockSkillTypeValue_ = 0; // 0 = APP_SKILL (non-independent) by default
    ErrCode mockExecuteRet_ = ERR_OK;
    bool executeCalled_ = false;
    AppExecFwk::SkillExecuteRequest lastRequest_;
    sptr<ISkillExecuteCallback> lastCallback_;
};

} // namespace AAFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_ABILITY_MANAGER_CLIENT_MOCK_H
