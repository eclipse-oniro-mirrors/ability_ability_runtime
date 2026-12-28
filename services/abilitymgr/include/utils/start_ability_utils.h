/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_START_ABILITY_UTILS_H
#define OHOS_ABILITY_RUNTIME_START_ABILITY_UTILS_H

#include <memory>
#include <string>

#include "ability_info.h"
#include "extension_ability_info.h"
#include "irequest_start_ability_callback.h"
#include "sandbox_clone_params.h"
#include "start_ability_context.h"
#include "start_specified_ability_params.h"
#include "want.h"

namespace OHOS {
namespace AAFwk {

struct StartAbilityInfo {
    /**
     * Create the target ability info by querying BMS for the given want.
     */
    static std::shared_ptr<StartAbilityInfo> CreateStartAbilityInfo(const Want &want, int32_t userId,
        int32_t appIndex, sptr<IRemoteObject> callerToken);
    /**
     * Create the caller ability info from the caller token.
     */
    static std::shared_ptr<AppExecFwk::AbilityInfo> CreateCallerAbilityInfo(const sptr<IRemoteObject> &callerToken);

    /**
     * Create the target extension ability info by querying BMS.
     */
    static std::shared_ptr<StartAbilityInfo> CreateStartExtensionInfo(const Want &want, int32_t userId,
        int32_t appIndex, const std::string &hostBundleName = "");

    /**
     * Query extension info when ability info is empty, used for app clone scenarios.
     */
    static void FindExtensionInfo(const Want &want, int32_t flags, int32_t userId,
        int32_t appIndex, std::shared_ptr<StartAbilityInfo> abilityInfo, const std::string &hostBundleName = "");

    std::string GetAppBundleName() const
    {
        return abilityInfo.applicationInfo.bundleName;
    }

    AppExecFwk::AbilityInfo abilityInfo;
    std::string customProcess;
    int32_t status = ERR_OK;
    AppExecFwk::ExtensionProcessMode extensionProcessMode = AppExecFwk::ExtensionProcessMode::UNDEFINED;
    bool isTargetPlugin = false;
    bool skipAbilityStageLifecycle = false;
};

struct StartAbilityUtils {
    static bool GetAppIndex(const Want &want, sptr<IRemoteObject> callerToken, int userId, int32_t &appIndex);
    static bool GetApplicationInfo(const StartAbilityContext &ctx,
        const std::string &bundleName, int32_t userId, AppExecFwk::ApplicationInfo &appInfo);
    /**
     * Get the caller ability info from the cached info or the caller token.
     */
    static bool GetCallerAbilityInfo(const StartAbilityContext &ctx,
        const sptr<IRemoteObject> &callerToken, AppExecFwk::AbilityInfo &abilityInfo);
    /**
     * Check whether the target app is in debug provision mode.
     */
    static int32_t CheckAppProvisionMode(const Want& want, int32_t userId, sptr<IRemoteObject> callerToken);
    /**
     * Get the clone app indexes for the given bundle.
     */
    static std::vector<int32_t> GetCloneAppIndexes(const std::string &bundleName, int32_t userId);

    /**
     * Check whether the call is from the Anco shell or a broker delegate.
     * ctx is optional: a default-constructed ctx (cache empty) bypasses the caller-ability cache
     * (Token fallback is equivalent).
     */
    static bool IsCallFromAncoShellOrBroker(const sptr<IRemoteObject> &callerToken,
        const StartAbilityContext &ctx = StartAbilityContext{});
    /**
     * Set the clone index on the want when caller and target are in the same bundle.
     */
    static void SetTargetCloneIndexInSameBundle(const Want &want, sptr<IRemoteObject> callerToken);
    /**
     * Resolve the target app clone index from the caller, want, or preference.
     */
    static void ResolveTargetAppCloneIndex(const Want &want, sptr<IRemoteObject> callerToken, int32_t userId);
    /**
     * Process the app clone index for a UI ability start.
     */
    static int32_t StartUIAbilitiesProcessAppIndex(Want &want,
        sptr<IRemoteObject> callerToken, int userId, int32_t &appIndex);
    static int32_t HandleSelfRedirection(bool isFromOpenLink,
        const std::vector<AppExecFwk::AbilityInfo> &abilityInfos);
    /**
     * Generate a unique session id for Anco as-caller.
     */
    static std::string GenerateAsCallerForAncoSessionId();
    /**
     * Remove the atomic service share router param when the target is not an atomic service
     * or the caller lacks the start-ability-to-page permission.
     */
    static void RemoveAtomicServiceShareRouterIfNeeded(Want &want, const AppExecFwk::AbilityInfo &targetAbilityInfo,
        uint32_t callerTokenId);
    /**
     * Resolve the server-proven caller token id for permission gates on the start paths.
     * AsCaller flows keep the Want param (system-app gated and rewritten by UpdateAsCallerSourceInfo);
     * every other flow must use the real IPC calling identity, because the client-supplied
     * Want param is forgeable and would let a caller borrow another token's permissions.
     */
    static uint32_t GetVouchedCallerTokenId(const Want &want, bool isStartAsCaller);
    /**
     * Resolve and cache the target and caller ability info for the current start operation into ctx.
     */
    static void ResolveAndCacheStartAbilityInfo(StartAbilityContext &ctx, const Want &want, int32_t validUserId,
        int32_t appIndex, const sptr<IRemoteObject> &callerToken, bool isExtension = false);
    /**
     * Set the cached start ability info from an existing AbilityInfo.
     */
    static void SetStartAbilityInfo(StartAbilityContext &ctx, const AppExecFwk::AbilityInfo &abilityInfo);
};

struct StartAbilityWrapParam {
    Want want;
    sptr<IRemoteObject> callerToken = nullptr;
    int requestCode = -1;
    bool isPendingWantCaller = false;
    int32_t userId = -1;
    bool isStartAsCaller = false;
    uint32_t specifyTokenId = 0;
    bool isForegroundToRestartApp = false;
    bool isImplicit = false;
    bool isUIAbilityOnly = false;
    bool isAppCloneSelector = false;
    bool hideFailureTipDialog = false;
    bool isBySCB = false;
    bool isFreeInstallFromService = false;
    bool removeInsightIntentFlag = false;
    bool isFromOpenLink = false;
    // Positive whitelist: set only by the dedicated StartAbilityForResult IPC entry.
    bool isStartAbilityForResult = false;
    uint64_t specifiedFullTokenId = 0;
    std::shared_ptr<StartSpecifiedAbilityParams> startSpecifiedParams = nullptr;
    std::string hostBundleName;
    bool isStartByOEExt = false;
    std::string specifiedFlag;
    bool isGamePrelaunch = false;
    sptr<IRequestStartAbilityCallback> requestCallback = nullptr;
    std::shared_ptr<SandboxCloneParams> sandboxCloneParams = nullptr;
    bool isLaunchSCB = false;
    bool isDirectBootStartup = false;
    StartAbilityContext startAbilityCtx;
};
}
}
#endif // OHOS_ABILITY_RUNTIME_START_ABILITY_UTILS_H
