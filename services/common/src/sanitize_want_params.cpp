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

#include "sanitize_want_params.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "hilog_tag_wrapper.h"
#include "permission_verification.h"

#include "insight_intent/insight_intent_execute_param.h"
#include "skill/skill_execute_param.h"

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t MAX_SRC_ENTRIES_COUNT = 500;

// InsightIntent reserved keys. Keep in sync with
// InsightIntentExecuteParam::RemoveInsightIntent, which delegates here.
constexpr const char *INSIGHT_INTENT_PARAM_KEYS[] = {
    AppExecFwk::INSIGHT_INTENT_TOOL_CALL_ID,
    AppExecFwk::INSIGHT_INTENT_CALLER_BUNDLE_NAME,
    AppExecFwk::INSIGHT_INTENT_CALLER_TOKEN_ID,
    AppExecFwk::INSIGHT_INTENT_CALLER_UID,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_SIGNAL_ID,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_CANCELLABLE,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_NAME,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_ID,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_MODE,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_PARAM,
    AppExecFwk::INSIGHT_INTENT_SRC_ENTRY,
    AppExecFwk::INSIGHT_INTENT_ARKTS_MODE,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_URI,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_PARAM_FLAGS,
    AppExecFwk::INSIGHT_INTENT_EXECUTE_OPENLINK_FLAG,
    AppExecFwk::INSIGHT_INTENT_DECORATOR_TYPE,
    AppExecFwk::INSIGHT_INTENT_SRC_ENTRANCE,
    AppExecFwk::INSIGHT_INTENT_FUNC_PARAM_CLASSNAME,
    AppExecFwk::INSIGHT_INTENT_FUNC_PARAM_METHODNAME,
    AppExecFwk::INSIGHT_INTENT_FUNC_PARAM_RETURNTYPE,
    AppExecFwk::INSIGHT_INTENT_FUNC_PARAM_METHODPARAMS,
    AppExecFwk::INSIGHT_INTENT_PAGE_PARAM_PAGEPATH,
    AppExecFwk::INSIGHT_INTENT_PAGE_PARAM_NAVIGATIONID,
    AppExecFwk::INSIGHT_INTENT_PAGE_PARAM_NAVDESTINATIONNAME,
    AppExecFwk::INSIGHT_INTENT_QUERY_ENTITY_CLASS_NAME,
    AppExecFwk::INSIGHT_INTENT_QUERY_TYPE,
    AppExecFwk::INSIGHT_INTENT_DECORATOR_CLASS,
};

// Skill static reserved keys; the args.*/srcEntry.* dynamic keys are expanded at
// runtime from the metadata strings (see AppendSkillDynamicKeys). Keep in sync
// with SkillExecuteParam::RemoveSkillParam, which delegates here.
constexpr const char *SKILL_PARAM_KEYS[] = {
    AppExecFwk::SKILL_EXECUTE_PARAM_BUNDLE_NAME,
    AppExecFwk::SKILL_EXECUTE_PARAM_MODULE_NAME,
    AppExecFwk::SKILL_EXECUTE_PARAM_SKILL_NAME,
    AppExecFwk::SKILL_EXECUTE_PARAM_SCRIPT_PATH,
    AppExecFwk::SKILL_EXECUTE_PARAM_FUNCTION_NAME,
    AppExecFwk::SKILL_EXECUTE_PARAM_ARGS_KEYS,
    AppExecFwk::SKILL_EXECUTE_PARAM_SRC_ENTRIES_COUNT,
    AppExecFwk::SKILL_EXECUTE_PARAM_HAP_PATH,
    AppExecFwk::SKILL_EXECUTE_PARAM_REQUEST_CODE,
    AppExecFwk::SKILL_EXECUTE_PARAM_TOOL_CALL_ID,
};

// Server-side-only params, stripped for every caller at the IPC stub boundary.
constexpr const char *SERVER_SIDE_PARAM_KEYS[] = {
    "ability.params.picker.erms.policy",
    "component.startup.newRules",
    "ohos.ability.params.request.token",
    "ohos.ability.params.request.callback",
    "ohos.ability_runtime.reusing_window",
    "specifyTokenId",
    // Internal auto-startup markers: set only by in-process flows, so any
    // IPC-carried copy is forged regardless of caller identity.
    "ohos.param.hiddenStartAutoStartup",
    "ability.params.appAutoStartupLaunch",
    // aa-tool start-with-wait correlation id, injected service-side by
    // AbilityStartWithWaitObserverManager::RegisterObserver after the IPC
    // boundary; an IPC-carried copy is always forged.
    "ohos.ability.param.startWithWaitKey",
};

// system-only keys stripped from third-party (non-SystemAPI) callers.
constexpr const char *THIRD_PARTY_PARAM_KEYS[] = {
    "ancoPendingRequest",
    "com.ohos.param.sessionId",
    "dialogSessionId",
    "freeInstallFromRemote",
    "isCallBySCB",
    "isSelector",
    "isShellCall",
    "ohos.aafwk.param.callerToken",
    "ohos.abilityRuntime.pageConfig",
    "ohos.multiwindow.suggestionSource",
    "ohos.multiwindow.appLabel",
    "ohos.multiwindow.sourceBundleName",
    "ohos.multiwindow.sourceAbilityName",
    "coldStart",
    "com.ohos.param.isAppRunning",
    "ohos.ability.params.isSkipErmsFromSCB",
    "ohos.agentruntime.params.AgentExtensionHostProxy",
    "ohos.agentruntime.params.AgentId",
    "ohos.dlp.params.index",
    "ohos.dlp.params.securityFlag",
    "ohos.freeinstall.params.callingAppId",
    "ohos.freeinstall.params.callingBundleNames",
    "ohos.params.gamePrelaunch",
    // UIExtension host/bind/launch metadata injected by the system; third-party
    // callers must not be able to spoof them.
    "ohos.param.uiExtension.rootHostToken",
    "ability.want.params.is_preload_uiextension_ability",
    "ability.want.params.uiExtensionAbilityId",
    "ability.want.params.uiExtensionBindAbilityId",
    "ability.want.params.uiExtensionHostBundleName",
    "ability.want.params.uiExtensionHostPid",
    "ability.want.params.uiExtensionHostUid",
    "ability.want.params.uiExtensionRootHostPid",
    "ohos.ability.params.transferRootHostToken",
    "ohos.ability.params.uiExtensionLaunchTimestampHigh",
    "ohos.ability.params.uiExtensionLaunchTimestampLow",
    "ohos.ability.params.uiExtensionTargetUserId",
    "ohos.uiextension.params.notifyProcessBind",
    // Internal markers set only by in-process service flows (EcologicalRule /
    // ImplicitStartProcessor / embedded atomic-service rule queries) after the
    // IPC boundary, so a third-party IPC-carried copy is always forged.
    "queryWantFromErms",
    "send_to_erms_embedded",
    "send_to_erms_targetLinkFeature",
    "send_to_erms_targetLinkType",
    // Scene correlation ids: the legitimate values travel as AbilitySessionInfo
    // struct fields and are re-injected service-side after the IPC boundary
    // (ui_ability_lifecycle_manager), so a want-param copy is always forged.
    "ohos.aafwk.param.app.requestId",
    "ohos.aafwk.param.scb.requestId",
    // Assert-fault dialog session id, injected service-side when building the
    // assert dialog want (RequestAssertFaultDialog); kept for system callers
    // because the dialog want round-trips through IPC entries.
    "ohos.ability.params.asssertFaultSessionId",
    // System dialog / scene-board session markers.
    "supportCloseOnBlur",
    // Share-router info is vouched by system share flows; the service-side
    // RemoveAtomicServiceShareRouterIfNeeded still decides by target type and
    // permission for system callers, third-party callers are stripped here.
    "ohos.params.atomicservice.shareRouter",
};

int32_t ParseSrcCount(const std::string &countStr)
{
    errno = 0;
    char *endPtr = nullptr;
    long value = std::strtol(countStr.c_str(), &endPtr, 10);
    if (errno == ERANGE || endPtr == countStr.c_str() || *endPtr != '\0' ||
        value < 0 || value > MAX_SRC_ENTRIES_COUNT) {
        return 0;
    }
    return static_cast<int32_t>(value);
}

// Appends the skill dynamic keys (args.<key> / srcEntry.<i>) driven by the
// metadata strings, so the erase list remains a single shared source of truth.
void AppendSkillDynamicKeys(const std::string &argsKeys, const std::string &srcCount,
    std::vector<std::string> &keys)
{
    if (!argsKeys.empty()) {
        std::istringstream stream(argsKeys);
        std::string key;
        while (std::getline(stream, key, ';')) {
            if (key.empty()) {
                continue;
            }
            keys.emplace_back(std::string(AppExecFwk::SKILL_EXECUTE_PARAM_ARGS_PREFIX) + key);
        }
    }
    if (!srcCount.empty()) {
        int32_t count = ParseSrcCount(srcCount);
        for (int32_t i = 0; i < count; ++i) {
            keys.emplace_back(
                std::string(AppExecFwk::SKILL_EXECUTE_PARAM_SRC_ENTRY_PREFIX) + std::to_string(i));
        }
    }
}

std::vector<std::string> BuildSkillKeys(const std::string &argsKeys, const std::string &srcCount)
{
    std::vector<std::string> keys;
    keys.reserve(sizeof(SKILL_PARAM_KEYS) / sizeof(SKILL_PARAM_KEYS[0]) + MAX_SRC_ENTRIES_COUNT);
    for (const char *key : SKILL_PARAM_KEYS) {
        keys.emplace_back(key);
    }
    AppendSkillDynamicKeys(argsKeys, srcCount, keys);
    return keys;
}

bool IsThirdPartyCaller()
{
    return !PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI();
}

bool HasExemption(const std::vector<SanitizeExemption> &exemptions, SanitizeExemption flag)
{
    return std::find(exemptions.begin(), exemptions.end(), flag) != exemptions.end();
}
} // namespace

void SanitizeInsightIntent(Want &want)
{
    for (const char *key : INSIGHT_INTENT_PARAM_KEYS) {
        want.RemoveParam(key);
    }
}

void SanitizeSkill(Want &want)
{
    // Read the skill dynamic-key metadata before stripping the metadata keys.
    const auto &params = want.GetParams();
    std::string argsKeys = params.GetStringParam(AppExecFwk::SKILL_EXECUTE_PARAM_ARGS_KEYS);
    std::string srcCount = params.GetStringParam(AppExecFwk::SKILL_EXECUTE_PARAM_SRC_ENTRIES_COUNT);

    auto keys = BuildSkillKeys(argsKeys, srcCount);
    for (const auto &key : keys) {
        want.RemoveParam(key);
    }
}

void SanitizeWantParams(Want &want, const std::vector<SanitizeExemption> &exemptions)
{
    if (!HasExemption(exemptions, SanitizeExemption::INSIGHT_INTENT)) {
        SanitizeInsightIntent(want);
    }
    if (!HasExemption(exemptions, SanitizeExemption::SKILL)) {
        SanitizeSkill(want);
    }
    for (const char *key : SERVER_SIDE_PARAM_KEYS) {
        want.RemoveParam(key);
    }

    // Pass-through of non-standard scheme uri is only allowed for system apps
    // and native processes. Third-party apps cannot set this flag, so the raw
    // uri is cleared here as the final interception point on the server side.
    if (want.GetBoolParam(Want::PARAM_SET_URI_WITH_ORIGIN_STRING, false)) {
        if (!PermissionVerification::GetInstance()->IsSACall() &&
            !PermissionVerification::GetInstance()->IsSystemAppCall()) {
            want.RemoveParam(Want::PARAM_SET_URI_WITH_ORIGIN_STRING);
            // Re-set the uri so that the Uri constructor re-runs scheme validation:
            // non-standard scheme uri is cleared, valid uri is kept.
            want.SetUri(want.GetUriString());
            TAG_LOGI(AAFwkTag::ABILITYMGR, "third-party want uri pass-through blocked");
        }
    }

    if (IsThirdPartyCaller()) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "3rd want rm multiwindow");
        for (const char *key : THIRD_PARTY_PARAM_KEYS) {
            want.RemoveParam(key);
        }
    }
}

void SanitizeWantParams(WantParams &wantParams, const std::vector<SanitizeExemption> &exemptions)
{
    if (!HasExemption(exemptions, SanitizeExemption::INSIGHT_INTENT)) {
        for (const char *key : INSIGHT_INTENT_PARAM_KEYS) {
            wantParams.Remove(key);
        }
    }

    if (!HasExemption(exemptions, SanitizeExemption::SKILL)) {
        // Read the skill dynamic-key metadata before stripping the metadata keys.
        std::string argsKeys = wantParams.GetStringParam(AppExecFwk::SKILL_EXECUTE_PARAM_ARGS_KEYS);
        std::string srcCount = wantParams.GetStringParam(AppExecFwk::SKILL_EXECUTE_PARAM_SRC_ENTRIES_COUNT);
        auto skillKeys = BuildSkillKeys(argsKeys, srcCount);
        for (const auto &key : skillKeys) {
            wantParams.Remove(key);
        }
    }

    for (const char *key : SERVER_SIDE_PARAM_KEYS) {
        wantParams.Remove(key);
    }

    // A bare WantParams carries no uri, but the pass-through flag must still be
    // stripped from third-party callers for consistency with the Want path.
    if (!PermissionVerification::GetInstance()->IsSACall() &&
        !PermissionVerification::GetInstance()->IsSystemAppCall()) {
        wantParams.Remove(Want::PARAM_SET_URI_WITH_ORIGIN_STRING);
    }

    if (IsThirdPartyCaller()) {
        for (const char *key : THIRD_PARTY_PARAM_KEYS) {
            wantParams.Remove(key);
        }
    }
}
} // namespace AAFwk
} // namespace OHOS
