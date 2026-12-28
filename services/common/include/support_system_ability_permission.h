/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_SUPPORT_SYSTEM_ABILITY_PERMISSION_H
#define OHOS_ABILITY_SUPPORT_SYSTEM_ABILITY_PERMISSION_H

namespace OHOS {
namespace AAFwk {
namespace SupportSystemAbilityPermission {
/**
 * Checks whether the calling uid is in the supported system ability call uid whitelist.
 *
 * The whitelist is loaded from the 'supportedSaCallUids' item of
 * /system/etc/ams_service_config.json on first use, and falls back to the built-in
 * default list when the item is absent or invalid. Retiring a uid from the whitelist
 * only requires pushing the updated config file and restarting the service process.
 */
bool IsSupportSaCallPermission();

/**
 * Checks whether the calling uid is in the supported system ability kill uid list.
 */
bool IsSupportSaKillPermission();
}  // namespace SupportSystemAbilityPermission
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_SUPPORT_SYSTEM_ABILITY_PERMISSION_H
