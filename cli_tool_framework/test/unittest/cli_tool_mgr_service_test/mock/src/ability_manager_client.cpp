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

#include "ability_manager_client.h"

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AAFwk {

std::shared_ptr<AbilityManagerClient> AbilityManagerClient::GetInstance()
{
    static std::shared_ptr<AbilityManagerClient> instance = std::make_shared<AbilityManagerClient>();
    return instance;
}

ErrCode AbilityManagerClient::QuerySkillType(const std::string &bundleName, const std::string &moduleName,
    const std::string &skillName, int32_t userId, uint32_t callerTokenId, int32_t &skillType)
{
    TAG_LOGI(AAFwkTag::TEST,
        "mock QuerySkillType: bundle:%{public}s skill:%{public}s userId:%{public}d callerTokenId:%{public}u",
        bundleName.c_str(), skillName.c_str(), userId, callerTokenId);
    skillType = mockSkillTypeValue_;
    return mockQueryRet_;
}

ErrCode AbilityManagerClient::ExecuteInAppSkillWithTokenId(const AppExecFwk::SkillExecuteRequest &request,
    const sptr<ISkillExecuteCallback> &callback)
{
    TAG_LOGI(AAFwkTag::TEST, "mock ExecuteInAppSkillWithTokenId: bundle:%{public}s taskId:%{public}s",
        request.bundleName.c_str(), request.taskId.c_str());
    executeCalled_ = true;
    lastRequest_ = request;
    lastCallback_ = callback;
    return mockExecuteRet_;
}

} // namespace AAFwk
} // namespace OHOS
