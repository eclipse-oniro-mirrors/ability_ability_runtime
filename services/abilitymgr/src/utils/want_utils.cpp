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

#include "utils/want_utils.h"

#include "ability_util.h"
#include "global_constant.h"
#include "in_process_call_wrapper.h"
#include "server_constant.h"
#include "utils/app_mgr_util.h"

namespace OHOS {
namespace AAFwk {
constexpr int32_t CONVERT_CALLBACK_TIMEOUT_SECONDS = 2; // 2s
namespace {
// invalid params for all callers
constexpr const char* PICKER_ERMS_POLICY = "ability.params.picker.erms.policy";
constexpr const char* COMPONENT_STARTUP_NEW_RULES = "component.startup.newRules";
constexpr const char* REQUEST_TOKEN_KEY = "ohos.ability.params.request.token";
constexpr const char* REQUEST_CALLBACK_KEY = "ohos.ability.params.request.callback";
constexpr const char* REUSING_WINDOW = "ohos.ability_runtime.reusing_window";
constexpr const char* SPECIFY_TOKEN_ID = "specifyTokenId";
// invalid params for third-party callers
constexpr const char* ANCO_PENDING_REQUEST = "ancoPendingRequest";
constexpr const char* KEY_SESSION_ID = "com.ohos.param.sessionId";
constexpr const char* DIALOG_SESSION_ID = "dialogSessionId";
constexpr const char* PARAM_FREE_INSTALL_FROM_REMOTE_KEY = "freeInstallFromRemote";
constexpr const char* IS_CALL_BY_SCB = "isCallBySCB";
constexpr const char* IS_SELECTOR = "isSelector";
constexpr const char* IS_SHELL_CALL = "isShellCall";
constexpr const char* PARAM_CALLER_TOKEN = "ohos.aafwk.param.callerToken";
constexpr const char* PAGE_CONFIG = "ohos.abilityRuntime.pageConfig";
constexpr const char* WINDOW_PARAMS_SUGGESTION_SOURCE = "ohos.multiwindow.suggestionSource";
constexpr const char* WINDOW_PARAMS_APP_LABEL = "ohos.multiwindow.appLabel";
constexpr const char* WINDOW_PARAMS_SOURCE_BUNDLENAME = "ohos.multiwindow.sourceBundleName";
constexpr const char* WINDOW_PARAMS_SOURCE_ABILITYNAME = "ohos.multiwindow.sourceAbilityName";
constexpr const char* COLD_START = "coldStart";
constexpr const char* KEY_IS_APP_RUNNING = "com.ohos.param.isAppRunning";
constexpr const char* PARAM_IS_SKIP_ERMS_FORM_SCB = "ohos.ability.params.isSkipErmsFromSCB";
constexpr const char* PARAM_AGENT_EXTENSION_HOST_PROXY = "ohos.agentruntime.params.AgentExtensionHostProxy";
constexpr const char* PARAM_AGENT_ID = "ohos.agentruntime.params.AgentId";
constexpr const char* DLP_PARAMS_INDEX = "ohos.dlp.params.index";
constexpr const char* DLP_PARAMS_SECURITY_FLAG = "ohos.dlp.params.securityFlag";
constexpr const char* PARAM_FREEINSTALL_CALLING_APPID = "ohos.freeinstall.params.callingAppId";
constexpr const char* PARAM_FREEINSTALL_CALLING_BUNDLENAMES = "ohos.freeinstall.params.callingBundleNames";
}

int32_t WantUtils::GetCallerBundleName(std::string &callerBundleName)
{
    auto bundleMgrHelper = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bundleMgrHelper, ERR_INVALID_VALUE);

    int32_t callerUid = IPCSkeleton::GetCallingUid();
    return IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(callerUid, callerBundleName));
}

int32_t WantUtils::ConvertToExplicitWant(Want& want, uint32_t &targetType)
{
    int32_t retCode = ERR_OK;
#ifdef APP_DOMAIN_VERIFY_ENABLED
    bool isUsed = false;
    ffrt::condition_variable callbackDoneCv;
    ffrt::mutex callbackDoneMutex;
    ConvertCallbackTask task = [&retCode, &isUsed, &callbackDoneCv, &callbackDoneMutex, &convertedWant = want,
        &convertedType = targetType](int resultCode, AppDomainVerify::TargetInfo &targetInfo) {
        TAG_LOGI(AAFwkTag::ABILITYMGR,
            "in convert callback task, resultCode=%{public}d, targetType=%{public}u",
            resultCode, targetInfo.targetType);
        retCode = resultCode;
        convertedWant = targetInfo.targetWant;
        convertedType = targetInfo.targetType;
        {
            std::lock_guard<ffrt::mutex> lock(callbackDoneMutex);
            isUsed = true;
        }
        TAG_LOGI(AAFwkTag::ABILITYMGR, "start notify");
        callbackDoneCv.notify_all();
        TAG_LOGI(AAFwkTag::ABILITYMGR, "convert callback task finished");
    };
    sptr<ConvertCallbackImpl> callbackTask = new ConvertCallbackImpl(std::move(task));
    sptr<OHOS::AppDomainVerify::IConvertCallback> callback = callbackTask;
    AppDomainVerify::AppDomainVerifyMgrClient::GetInstance()->ConvertToExplicitWant(want, callback);
    auto condition = [&isUsed] { return isUsed; };
    std::unique_lock<ffrt::mutex> lock(callbackDoneMutex);
    TAG_LOGI(AAFwkTag::ABILITYMGR, "wait for condition");
    if (!callbackDoneCv.wait_for(lock, std::chrono::seconds(CONVERT_CALLBACK_TIMEOUT_SECONDS), condition)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "convert callback timeout");
        callbackTask->Cancel();
        retCode = ERR_TIMED_OUT;
    }
    TAG_LOGI(AAFwkTag::ABILITYMGR, "finish wait condition");
#endif
    return retCode;
}

bool WantUtils::IsShortUrl(const Want &want)
{
    std::string url = want.GetUriString();
    bool isShortUrl = false;
#ifdef APP_DOMAIN_VERIFY_ENABLED
    isShortUrl = AppDomainVerify::AppDomainVerifyMgrClient::GetInstance()->IsShortUrl(url);
#endif
    if (!isShortUrl) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "not short url");
    }
    return isShortUrl;
}

bool WantUtils::IsAtomicService(uint32_t targetType)
{
#ifdef APP_DOMAIN_VERIFY_ENABLED
    if (targetType == AppDomainVerify::TargetType::ATOMIC_SERVICE) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "targetType is ATOMIC_SERVICE");
        return true;
    }
#endif
    return false;
}

bool WantUtils::IsNormalApp(uint32_t targetType)
{
#ifdef APP_DOMAIN_VERIFY_ENABLED
    if (targetType == AppDomainVerify::TargetType::APP) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "targetType is APP");
        return true;
    }
#endif
    return false;
}

void WantUtils::RemoveInvalidParam(Want &want)
{
    // invalid params for all callers
    want.RemoveParam(PICKER_ERMS_POLICY);
    want.RemoveParam(COMPONENT_STARTUP_NEW_RULES);
    want.RemoveParam(REQUEST_TOKEN_KEY);
    want.RemoveParam(REQUEST_CALLBACK_KEY);
    want.RemoveParam(REUSING_WINDOW);
    want.RemoveParam(SPECIFY_TOKEN_ID);
    // Internal auto-startup markers, set only by in-process flows (HiddenStartAutoStartupApp
    // / StartAutoStartupApps), so any IPC-carried copy is forged regardless of caller
    // identity (privileged callers included). All IPC entries strip them, including the
    // relay callback entries: the window-returned want is never trusted, and legitimate
    // markers survive the round trip only through the requestId-keyed snapshot restored
    // by the default callback handler.
    want.RemoveParam(AbilityRuntime::ServerConstant::HIDDEN_START_AUTOSTARTUP);
    want.RemoveParam(Want::PARAM_APP_AUTO_STARTUP_LAUNCH_REASON);
    // aa-tool start-with-wait correlation id, injected service-side by
    // AbilityStartWithWaitObserverManager::RegisterObserver after the IPC boundary;
    // an IPC-carried copy is always forged.
    want.RemoveParam(Want::START_ABILITY_WITH_WAIT_OBSERVER_ID_KEY);
}

void WantUtils::Remove3rdInvalidParam(Want &want)
{
    // invalid params for third-party callers
    want.RemoveParam(ANCO_PENDING_REQUEST);
    want.RemoveParam(KEY_SESSION_ID);
    want.RemoveParam(DIALOG_SESSION_ID);
    want.RemoveParam(PARAM_FREE_INSTALL_FROM_REMOTE_KEY);
    want.RemoveParam(IS_CALL_BY_SCB);
    want.RemoveParam(IS_SELECTOR);
    want.RemoveParam(IS_SHELL_CALL);
    want.RemoveParam(PARAM_CALLER_TOKEN);
    want.RemoveParam(PAGE_CONFIG);
    want.RemoveParam(WINDOW_PARAMS_SUGGESTION_SOURCE);
    want.RemoveParam(WINDOW_PARAMS_APP_LABEL);
    want.RemoveParam(WINDOW_PARAMS_SOURCE_BUNDLENAME);
    want.RemoveParam(WINDOW_PARAMS_SOURCE_ABILITYNAME);
    want.RemoveParam(COLD_START);
    want.RemoveParam(KEY_IS_APP_RUNNING);
    want.RemoveParam(PARAM_IS_SKIP_ERMS_FORM_SCB);
    want.RemoveParam(PARAM_AGENT_EXTENSION_HOST_PROXY);
    want.RemoveParam(PARAM_AGENT_ID);
    want.RemoveParam(DLP_PARAMS_INDEX);
    want.RemoveParam(DLP_PARAMS_SECURITY_FLAG);
    want.RemoveParam(PARAM_FREEINSTALL_CALLING_APPID);
    want.RemoveParam(PARAM_FREEINSTALL_CALLING_BUNDLENAMES);
    want.RemoveParam(AbilityRuntime::GlobalConstant::GAME_PRELAUNCH);
    // Internal markers (see constant block above): stripped for third-party
    // callers; system callers keep them.
    want.RemoveParam(QUERY_WANT_FROM_ERMS);
    want.RemoveParam(SEND_TO_ERMS_EMBEDDED);
    want.RemoveParam(SEND_TO_ERMS_TARGET_LINK_FEATURE);
    want.RemoveParam(SEND_TO_ERMS_TARGET_LINK_TYPE);
    // Scene correlation ids: the legitimate values travel as AbilitySessionInfo
    // struct fields and are re-injected service-side after the IPC boundary
    // (ui_ability_lifecycle_manager), so a want-param copy is always forged.
    want.RemoveParam(Want::PARAM_RESV_APP_REQUEST_ID);
    want.RemoveParam(Want::PARAM_RESV_SCB_REQUEST_ID);
    // Assert-fault dialog session id: injected service-side when build
    // the assert dialog want (RequestAssertFaultDialog); kept for system
    // callers because the dialog want round-trips through IPC entries.
    want.RemoveParam(Want::PARAM_ASSERT_FAULT_SESSION_ID);
    // System dialog / scene-board session markers (see constant block above).
    want.RemoveParam(SUPPORT_CLOSE_ON_BLUR);
    // Share-router info is vouched by system share flows; the service-side
    // RemoveAtomicServiceShareRouterIfNeeded still decides by target type and
    // permission for system callers, third-party callers are stripped here.
    want.RemoveParam(Want::ATOMIC_SERVICE_SHARE_ROUTER);
}
}  // namespace AAFwk
}  // namespace OHOS
