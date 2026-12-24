/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_WANT_UTILS_H
#define OHOS_ABILITY_RUNTIME_WANT_UTILS_H

#include "want.h"

#ifdef APP_DOMAIN_VERIFY_ENABLED
#include "ag_convert_callback_impl.h"
#include "app_domain_verify_mgr_client.h"
#endif

namespace OHOS {
namespace AAFwk {
// Single source of truth for internal want markers shared between the
// third-party strip logic (WantUtils::Remove3rdInvalidParam) and the
// service-side readers/writers of the same markers. The strip and the
// read/write must match by exact string; keep them referencing these
// constants so a single-side spelling drift cannot silently break the
// anti-forgery invariant.
// - These markers are set only by in-process service flows
//   (EcologicalRuleInterceptor / ImplicitStartProcessor / embedded atomic
//   service rule queries) after the IPC boundary, so a third-party
//   IPC-carried copy is always forged.
// - supportCloseOnBlur is kept for system callers because the dialog want
//   round-trips between IPC, but has no legitimate third-party carrier.
constexpr const char* QUERY_WANT_FROM_ERMS = "queryWantFromErms";
constexpr const char* SEND_TO_ERMS_EMBEDDED = "send_to_erms_embedded";
constexpr const char* SEND_TO_ERMS_TARGET_LINK_FEATURE = "send_to_erms_targetLinkFeature";
constexpr const char* SEND_TO_ERMS_TARGET_LINK_TYPE = "send_to_erms_targetLinkType";
constexpr const char* SUPPORT_CLOSE_ON_BLUR = "supportCloseOnBlur";

/**
 * @class WantUtils
 * provides want utilities.
 */
class WantUtils final {
public:
    /**
     * ConvertToExplicitWant, convert implicit want and targetType to explicit.
     *
     * @param want The implicit want will be updated by AG.
     * @param targetType The targetType will be updated to specific type by AG.
     * @return Error code of calling the function.
     */
    static int32_t ConvertToExplicitWant(Want &want, uint32_t &targetType);

    /**
     * GetCallerBundleName, get caller bundle name.
     *
     * @param callerBundleName The caller bundle name.
     * @return Error code of calling the function.
     */
    static int32_t GetCallerBundleName(std::string &callerBundleName);

    /**
     * IsShortUrl, check if the want url is short url.
     *
     * @param want The implicit want.
     * @return Flag if the want url is short url.
     */
    static bool IsShortUrl(const Want &want);

    /**
     * IsAtomicService, check if the targetType is AtomicService.
     *
     * @param targetType targetType to be judged.
     * @return Flag if the targetType is AtomicService.
     */
    static bool IsAtomicService(uint32_t targetType);

    /**
     * IsNormalApp, check if the targetType is App.
     *
     * @param targetType targetType to be judged.
     * @return Flag if the targetType is App.
     */
    static bool IsNormalApp(uint32_t targetType);

    /**
     * RemoveInvalidParam, strip server-side-only parameters from the want that
     * must be removed for all callers at the IPC stub boundary.
     *
     * @param want The want to clean in place.
     */
    static void RemoveInvalidParam(Want &want);

    /**
     * Remove3rdInvalidParam, strip system-only parameters from the want that
     * must be removed for third-party (non-SystemAPI) callers.
     *
     * @param want The want to clean in place.
     */
    static void Remove3rdInvalidParam(Want &want);
};
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_WANT_UTILS_H
