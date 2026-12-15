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

#ifndef OHOS_ABILITY_RUNTIME_BROKER_UPDATE_WANT_UTILS_H
#define OHOS_ABILITY_RUNTIME_BROKER_UPDATE_WANT_UTILS_H

#include "want.h"

namespace OHOS {
namespace AAFwk {
struct BrokerUpdateWantUtils {
    /**
     * Consult the broker adapter so (UpdatePendingWant) for a startAbilityForResult request:
     * the so updates the want to the resolved display component itself and returns 0 on hit,
     * non-0 on miss. The RemoteObject (PendingWant) params are kept on hit; on miss (or when
     * the adapter is unavailable) they are removed - but only for third-party callers.
     * Trusted callers (SA / shell / system app) go through the same consult yet never have
     * the RemoteObject params removed, regardless of the so result.
     * Gating: the isStartAbilityForResult whitelist flag is set only by the dedicated
     * StartAbilityForResult IPC entry (and its internal propagation), so every other
     * start family entry (plain startAbility, openLink, OpenAtomicService, as-caller, ...)
     * is excluded structurally; the flag cannot be forged by any client-stampable want param.
     * The resolved (valid) target userId is forwarded to the so so it can resolve user-scoped components.
     */
    static void ProcessBrokerPendingWant(Want &want, bool isStartAbilityForResult, int32_t userId);

    /**
     * Remove every RemoteObject-typed param from the want.
     */
    static void RemoveRemoteObjectParams(Want &want);
};
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_BROKER_UPDATE_WANT_UTILS_H
