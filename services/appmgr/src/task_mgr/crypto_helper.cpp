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

#include "task_mgr/crypto_helper.h"

#include <cstdint>
#include <vector>

#include "ability_manager_errors.h"
#include "el5_filekey_manager_kit.h"
#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "iservice_registry.h"
#include "istorage_manager.h"
#include "system_ability_definition.h"

namespace OHOS {
namespace AppExecFwk {

CryptoHelper &CryptoHelper::GetInstance()
{
    static CryptoHelper instance;
    return instance;
}

sptr<StorageManager::IStorageManager> CryptoHelper::GetStorageManager()
{
    auto systemAbilityMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityMgr == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null systemAbilityMgr");
        return nullptr;
    }
    return iface_cast<StorageManager::IStorageManager>(
        systemAbilityMgr->GetSystemAbility(STORAGE_MANAGER_MANAGER_ID));
}

int32_t CryptoHelper::DecryptUserKey(uint32_t userId, const std::vector<uint8_t> &token)
{
    auto mgr = GetStorageManager();
    if (mgr == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null storageManager, userId: %{public}d", static_cast<int32_t>(userId));
        return AAFwk::INNER_ERR;
    }
    // token-only unlock: the secret stays empty by storage-side contract
    return mgr->DecryptEl5UserKey(userId, token, std::vector<uint8_t>());
}

int32_t CryptoHelper::AcquireUserAccess(int32_t userId)
{
    return OHOS::Security::AccessToken::El5FilekeyManagerKit::AcquireUserAccess(userId);
}

int32_t CryptoHelper::ReleaseUserAccess(int32_t userId)
{
    return OHOS::Security::AccessToken::El5FilekeyManagerKit::ReleaseUserAccess(userId);
}
}  // namespace AppExecFwk
}  // namespace OHOS
