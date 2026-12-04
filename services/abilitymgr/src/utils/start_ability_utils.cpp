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

#include "start_ability_utils.h"

#include "start_ability_context.h"

#include <random>
#include "ability_record.h"
#include "ability_util.h"
#include "app_scheduler.h"
#include "app_utils.h"
#include "extension_query_event_util.h"
#include "global_constant.h"
#include "hitrace_meter.h"
#include "ipc_skeleton.h"
#include "multi_app_utils.h"
#include "permission_constants.h"
#include "permission_verification.h"
#include "server_constant.h"
#include "startup_util.h"

namespace OHOS {
namespace AAFwk {
namespace {
constexpr const char* PARAM_RESV_ANCO_CALLER_UID = "ohos.anco.param.callerUid";
constexpr const char* PARAM_RESV_ANCO_CALLER_BUNDLENAME = "ohos.anco.param.callerBundleName";
constexpr const char* PARAM_RESV_ANCO_CALLER_SIGNINFO = "ohos.anco.param.callerSignInfo";

bool HasAppInstanceSelector(const Want &want)
{
    return want.HasParameter(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY) ||
        want.HasParameter(AbilityRuntime::ServerConstant::DLP_INDEX);
}
}

bool StartAbilityUtils::GetAppIndex(const Want &want, sptr<IRemoteObject> callerToken, int32_t userId,
                                    int32_t &appIndex)
{
    TAG_LOGD(AAFwkTag::ABILITYMGR, "GetDualModeBundleInfo appIndex:%{public}d", appIndex);
    auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
    if (abilityRecord && abilityRecord->GetApplicationInfo().bundleName == want.GetBundleNameRef() &&
        AbilityRuntime::GlobalConstant::IsDlpIndex(abilityRecord->GetAppIndex())) {
        appIndex = abilityRecord->GetAppIndex();
        return true;
    }
    if (want.HasParameter(AbilityRuntime::ServerConstant::DLP_INDEX)) {
        appIndex = want.GetIntParam(AbilityRuntime::ServerConstant::DLP_INDEX, 0);
        return AbilityRuntime::GlobalConstant::IsDlpIndex(appIndex);
    }

    int32_t defaultAppIndex = -1;
    auto bundleMgrHelper = AbilityUtil::GetBundleManagerHelper();
    bundleMgrHelper->GetDualModeBundleInfo(want.GetBundleNameRef(), userId, defaultAppIndex);
    if (defaultAppIndex != 0) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "GetDualModeBundleInfo defaultAppIndex:%{public}d", defaultAppIndex);
    }
    
    if (want.HasParameter(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY)) {
        appIndex = want.GetIntParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, defaultAppIndex);
        if (appIndex == 0) {
            appIndex = defaultAppIndex;
            const_cast<Want &>(want).SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, appIndex);
        }
        return AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
            appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX;
    }
    appIndex = defaultAppIndex;
    const_cast<Want &>(want).SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, appIndex);
    return true;
}

bool StartAbilityUtils::GetApplicationInfo(const StartAbilityContext &ctx,
    const std::string &bundleName, int32_t userId, AppExecFwk::ApplicationInfo &appInfo)
{
    if (ctx.startAbilityInfo &&
        ctx.startAbilityInfo->GetAppBundleName() == bundleName) {
        appInfo = ctx.startAbilityInfo->abilityInfo.applicationInfo;
        return true;
    }
    if (bundleName.empty()) {
        return false;
    }
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bms, false);
    bool result = IN_PROCESS_CALL(
        bms->GetApplicationInfo(bundleName, AppExecFwk::ApplicationFlag::GET_BASIC_APPLICATION_INFO,
            userId, appInfo)
    );
    if (!result) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "failed: %{public}s", bundleName.c_str());
        return false;
    }
    return true;
}

bool StartAbilityUtils::GetCallerAbilityInfo(const StartAbilityContext &ctx,
    const sptr<IRemoteObject> &callerToken, AppExecFwk::AbilityInfo &abilityInfo)
{
    if (ctx.callerAbilityInfo) {
        abilityInfo = *ctx.callerAbilityInfo;
    } else {
        if (callerToken == nullptr) {
            return false;
        }
        auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
        if (abilityRecord == nullptr) {
            return false;
        }
        abilityInfo = abilityRecord->GetAbilityInfo();
    }
    return true;
}

std::vector<int32_t> StartAbilityUtils::GetCloneAppIndexes(const std::string &bundleName, int32_t userId)
{
    std::vector<int32_t> appIndexes;
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bms, appIndexes);
    IN_PROCESS_CALL_WITHOUT_RET(bms->GetCloneAppIndexes(bundleName, appIndexes, userId));
    return appIndexes;
}

int32_t StartAbilityUtils::CheckAppProvisionMode(const Want& want, int32_t userId, sptr<IRemoteObject> callerToken)
{
    int32_t appIndex = 0;
    if (!GetAppIndex(want, callerToken, userId, appIndex)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "invalid app clone index");
        return ERR_APP_CLONE_INDEX_INVALID;
    }
    auto abilityInfo = StartAbilityInfo::CreateStartAbilityInfo(want, userId, appIndex, nullptr);
    CHECK_POINTER_AND_RETURN(abilityInfo, GET_ABILITY_SERVICE_FAILED);
    if (abilityInfo->status != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "unexpected abilityInfo status: %{public}d", abilityInfo->status);
        return abilityInfo->status;
    }
    if ((abilityInfo->abilityInfo).applicationInfo.appProvisionType !=
        AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "window options invalid");
        return ERR_NOT_IN_APP_PROVISION_MODE;
    }
    return ERR_OK;
}

void StartAbilityUtils::ResolveAndCacheStartAbilityInfo(StartAbilityContext &ctx,
    const Want &want, int32_t validUserId, int32_t appIndex,
    const sptr<IRemoteObject> &callerToken, bool isExtension)
{
    if (ctx.startAbilityInfo != nullptr) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "startAbilityInfo created");
    }
    if (ctx.isSandBoxClone) {
        return;
    }

    Want localWant = want;
    if (!StartAbilityUtils::IsCallFromAncoShellOrBroker(callerToken, ctx)) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "not call from anco or broker.");
        localWant.RemoveParam(PARAM_RESV_ANCO_CALLER_UID);
        localWant.RemoveParam(PARAM_RESV_ANCO_CALLER_BUNDLENAME);
        // callerSignInfo is only trusted the anco shell/broker.
        localWant.RemoveParam(PARAM_RESV_ANCO_CALLER_SIGNINFO);
        localWant.RemoveParam(Want::PARAM_RESV_CALLER_TOKEN);
        localWant.RemoveParam(Want::PARAM_RESV_CALLER_UID);
        localWant.RemoveParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME);
        localWant.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(IPCSkeleton::GetCallingTokenID()));
        localWant.SetParam(Want::PARAM_RESV_CALLER_UID, IPCSkeleton::GetCallingUid());
    }
    if (isExtension) {
        ctx.startAbilityInfo = StartAbilityInfo::CreateStartExtensionInfo(localWant, validUserId, appIndex);
    } else {
        ctx.startAbilityInfo = StartAbilityInfo::CreateStartAbilityInfo(localWant, validUserId, appIndex, callerToken);
    }
    if (ctx.startAbilityInfo != nullptr &&
        ctx.startAbilityInfo->abilityInfo.type == AppExecFwk::AbilityType::EXTENSION) {
        ctx.skipCrowTest = true;
    }

    if (ctx.callerAbilityInfo != nullptr) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "callerAbilityInfo created");
    }
    ctx.callerAbilityInfo = StartAbilityInfo::CreateCallerAbilityInfo(callerToken);
    if (want.HasParameter(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY) && appIndex >= 0 &&
        appIndex < AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        ctx.isWantWithAppCloneIndex = true;
    }
}

void StartAbilityUtils::SetStartAbilityInfo(StartAbilityContext &ctx,
    const AppExecFwk::AbilityInfo &abilityInfo)
{
    if (ctx.startAbilityInfo != nullptr) {
        return;
    }
    ctx.startAbilityInfo = std::make_shared<StartAbilityInfo>();
    ctx.startAbilityInfo->abilityInfo = abilityInfo;
    TAG_LOGD(AAFwkTag::ABILITYMGR, "SetStartAbilityInfo: cache set, bundle = %{public}s, appIndex = %{public}d",
        abilityInfo.bundleName.c_str(), abilityInfo.applicationInfo.appIndex);
}

namespace {
std::shared_ptr<StartAbilityInfo> QueryAbilityInfo(const Want &want, int32_t userId, int32_t abilityInfoFlag,
    int32_t appIndex, sptr<IRemoteObject> callerToken)
{
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bms, nullptr);
    abilityInfoFlag |= static_cast<uint32_t>(AppExecFwk::AbilityInfoFlag::GET_ABILITY_INFO_WITH_FUSION);
    auto request = std::make_shared<StartAbilityInfo>();
    if (AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
        appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        IN_PROCESS_CALL_WITHOUT_RET(bms->QueryCloneAbilityInfo(want.GetElement(), abilityInfoFlag, appIndex,
            request->abilityInfo, userId));
        if (appIndex != request->abilityInfo.applicationInfo.appIndex) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "query appIndex no equal: want_%{public}d, bundle_%{public}d",
                appIndex, request->abilityInfo.applicationInfo.appIndex);
        }
        return request;
    }
    if (appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        if (AbilityRuntime::StartupUtil::IsStartPlugin(want)) {
            auto caller = Token::GetAbilityRecordByToken(callerToken);
            if (caller == nullptr) {
                TAG_LOGE(AAFwkTag::ABILITYMGR, "caller is nullptr");
                request->status = RESOLVE_ABILITY_ERR;
                return request;
            }
            std::string hostBundleName = caller->GetAbilityInfo().bundleName;
            TAG_LOGI(AAFwkTag::ABILITYMGR, "hostBundleName: %{public}s", hostBundleName.c_str());
            auto element = want.GetElement();
            auto pluginRet = IN_PROCESS_CALL(bms->GetPluginAbilityInfo(hostBundleName, element.GetBundleName(),
                element.GetModuleNameRef(), element.GetAbilityName(), userId, request->abilityInfo));
            if (pluginRet != ERR_OK) {
                TAG_LOGW(AAFwkTag::ABILITYMGR, "GetPluginAbilityInfo failed %{public}d", pluginRet);
                request->status = RESOLVE_ABILITY_ERR;
            }
            request->isTargetPlugin = true;
        } else {
            IN_PROCESS_CALL_WITHOUT_RET(bms->QueryAbilityInfo(want, abilityInfoFlag, userId, request->abilityInfo));
        }
    } else {
        IN_PROCESS_CALL_WITHOUT_RET(bms->GetSandboxAbilityInfo(want, appIndex,
            abilityInfoFlag, userId, request->abilityInfo));
    }
    return request;
}
}
std::shared_ptr<StartAbilityInfo> StartAbilityInfo::CreateStartAbilityInfo(const Want &want, int32_t userId,
    int32_t appIndex, sptr<IRemoteObject> callerToken)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bms, nullptr);
    auto abilityInfoFlag = static_cast<uint32_t>(AbilityRuntime::StartupUtil::BuildAbilityInfoFlag()) |
        static_cast<uint32_t>(AppExecFwk::AbilityInfoFlag::GET_ABILITY_INFO_WITH_SKILL);
    auto request = QueryAbilityInfo(want, userId, abilityInfoFlag, appIndex, callerToken);
    if (request == nullptr || request->status != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "QueryAbilityInfo error");
        return request;
    }
    request->customProcess = request->abilityInfo.process;
    if (AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex)) {
        if (request->abilityInfo.name.empty() || request->abilityInfo.bundleName.empty()) {
            std::string hostBundleName = "";
            auto caller = Token::GetAbilityRecordByToken(callerToken);
            if (caller) {
                hostBundleName = caller->GetAbilityInfo().bundleName;
            }
            FindExtensionInfo(want, abilityInfoFlag, userId, appIndex, request, hostBundleName);
        }
        return request;
    }
    TAG_LOGD(AAFwkTag::ABILITYMGR, "abilityInfo customProcess: %{public}s", request->customProcess.c_str());
    if (request->abilityInfo.name.empty() || request->abilityInfo.bundleName.empty()) {
        // try to find extension
        AppExecFwk::ExtensionAbilityInfo extensionInfo;
        ErrCode res = ERR_OK;
        if (appIndex == 0) {
            res = IN_PROCESS_CALL(bms->QueryExtensionAbilityInfoOptimal(want, abilityInfoFlag,
                userId, extensionInfo));
        } else if (appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
            IN_PROCESS_CALL_WITHOUT_RET(bms->QueryCloneExtensionAbilityInfoWithAppIndex(want.GetElement(),
                abilityInfoFlag, appIndex, extensionInfo, userId));
        } else {
            res = IN_PROCESS_CALL(bms->GetSandboxExtAbilityInfoOptimal(want, appIndex,
                abilityInfoFlag, userId, extensionInfo));
        }
        if (res != ERR_OK) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "extensionInfo empty");
            request->status = RESOLVE_ABILITY_ERR;
            return request;
        }
        if (extensionInfo.bundleName.empty() || extensionInfo.name.empty()) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "extensionInfo empty.");
            request->status = RESOLVE_ABILITY_ERR;
            return request;
        }
        request->extensionProcessMode = extensionInfo.extensionProcessMode;
        request->skipAbilityStageLifecycle = extensionInfo.skipAbilityStageLifecycle;
        // For compatibility translates to AbilityInfo
        AbilityRuntime::StartupUtil::InitAbilityInfoFromExtension(extensionInfo, request->abilityInfo);
    }
    return request;
}

std::shared_ptr<StartAbilityInfo> StartAbilityInfo::CreateStartExtensionInfo(const Want &want, int32_t userId,
    int32_t appIndex, const std::string &hostBundleName)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bms, nullptr);
    auto abilityInfoFlag = AbilityRuntime::StartupUtil::BuildAbilityInfoFlag() |
        AppExecFwk::AbilityInfoFlag::GET_ABILITY_INFO_WITH_SKILL;
    auto abilityInfo = std::make_shared<StartAbilityInfo>();
    if (AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex)) {
        FindExtensionInfo(want, abilityInfoFlag, userId, appIndex, abilityInfo, hostBundleName);
        return abilityInfo;
    }

    AppExecFwk::ExtensionAbilityInfo extensionInfo;
    ErrCode res = ERR_OK;
    if (appIndex == 0) {
        if (AbilityRuntime::StartupUtil::IsStartPlugin(want)) {
            res = IN_PROCESS_CALL(bms->GetPluginExtensionInfo(hostBundleName, want, userId, extensionInfo));
        } else {
            res = IN_PROCESS_CALL(bms->QueryExtensionAbilityInfoOptimal(want, abilityInfoFlag, userId, extensionInfo));
        }
    } else if (appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
            IN_PROCESS_CALL_WITHOUT_RET(bms->QueryCloneExtensionAbilityInfoWithAppIndex(want.GetElement(),
                abilityInfoFlag, appIndex, extensionInfo, userId));
    } else {
        res = IN_PROCESS_CALL(bms->GetSandboxExtAbilityInfoOptimal(
            want, appIndex, abilityInfoFlag, userId, extensionInfo));
    }
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "extensionInfo empty");
        abilityInfo->status = RESOLVE_ABILITY_ERR;
        return abilityInfo;
    }
    
    if (extensionInfo.bundleName.empty() || extensionInfo.name.empty()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "extensionInfo empty");
        abilityInfo->status = RESOLVE_ABILITY_ERR;
        return abilityInfo;
    }
    abilityInfo->extensionProcessMode = extensionInfo.extensionProcessMode;
    abilityInfo->customProcess = extensionInfo.customProcess;
    TAG_LOGD(AAFwkTag::ABILITYMGR, "extensionInfo customProcess: %{public}s", abilityInfo->customProcess.c_str());
    // For compatibility translates to AbilityInfo
    AbilityRuntime::StartupUtil::InitAbilityInfoFromExtension(extensionInfo, abilityInfo->abilityInfo);

    return abilityInfo;
}

void StartAbilityInfo::FindExtensionInfo(const Want &want, int32_t flags, int32_t userId,
    int32_t appIndex, std::shared_ptr<StartAbilityInfo> abilityInfo, const std::string &hostBundleName)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    CHECK_POINTER_LOG(abilityInfo, "abilityInfo is invalid.");
    auto bms = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_LOG(bms, "bms is invalid.");
    AppExecFwk::ExtensionAbilityInfo extensionInfo;
    if (AbilityRuntime::StartupUtil::IsStartPlugin(want)) {
        IN_PROCESS_CALL_WITHOUT_RET(bms->GetPluginExtensionInfo(hostBundleName, want, userId, extensionInfo));
    } else {
        IN_PROCESS_CALL_WITHOUT_RET(bms->QueryCloneExtensionAbilityInfoWithAppIndex(want.GetElement(),
            flags, appIndex, extensionInfo, userId));
    }
    if (extensionInfo.bundleName.empty() || extensionInfo.name.empty()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "extensionInfo empty");
        abilityInfo->status = RESOLVE_ABILITY_ERR;
        return;
    }
    abilityInfo->customProcess = extensionInfo.customProcess;
    abilityInfo->skipAbilityStageLifecycle = extensionInfo.skipAbilityStageLifecycle;
    TAG_LOGD(AAFwkTag::ABILITYMGR, "extensionInfo customProcess: %{public}s", abilityInfo->customProcess.c_str());
    if (AbilityRuntime::StartupUtil::IsSupportAppClone(extensionInfo.type)) {
        abilityInfo->extensionProcessMode = extensionInfo.extensionProcessMode;
        // For compatibility translates to AbilityInfo
        AbilityRuntime::StartupUtil::InitAbilityInfoFromExtension(extensionInfo, abilityInfo->abilityInfo);
    } else {
        abilityInfo->status = ERR_APP_CLONE_INDEX_INVALID;
    }
}

std::shared_ptr<AppExecFwk::AbilityInfo> StartAbilityInfo::CreateCallerAbilityInfo(
    const sptr<IRemoteObject> &callerToken)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (callerToken == nullptr) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "not call from context.");
        return nullptr;
    }
    auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
    if (abilityRecord == nullptr) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "abilityRecord empty");
        return nullptr;
    }
    return std::make_shared<AppExecFwk::AbilityInfo>(abilityRecord->GetAbilityInfo());
}

bool StartAbilityUtils::IsCallFromAncoShellOrBroker(const sptr<IRemoteObject> &callerToken,
    const StartAbilityContext &ctx)
{
    auto callingUid = IPCSkeleton::GetCallingUid();
    if (callingUid == AppUtils::GetInstance().GetCollaboratorBrokerUID()) {
        return true;
    }
    AppExecFwk::AbilityInfo callerAbilityInfo;
    if (GetCallerAbilityInfo(ctx, callerToken, callerAbilityInfo)) {
        return callerAbilityInfo.bundleName == AppUtils::GetInstance().GetBrokerDelegateBundleName();
    }
    return false;
}

void StartAbilityUtils::SetTargetCloneIndexInSameBundle(const Want &want, sptr<IRemoteObject> callerToken)
{
    auto callerRecord = Token::GetAbilityRecordByToken(callerToken);
    CHECK_POINTER(callerRecord);
    if (callerRecord->GetAbilityInfo().bundleName != want.GetBundleNameRef()) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "not the same bundle");
        return;
    }
    if (want.HasParameter(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY)) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "want with app clone index.");
        return;
    }
    int32_t appIndex = callerRecord->GetApplicationInfo().appIndex;
    if (appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
        AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex)) {
        (const_cast<Want &>(want)).SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, appIndex);
    }
}

void StartAbilityUtils::ResolveTargetAppCloneIndex(const Want &want, sptr<IRemoteObject> callerToken, int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (HasAppInstanceSelector(want)) {
        return;
    }

    SetTargetCloneIndexInSameBundle(want, callerToken);
    if (HasAppInstanceSelector(want)) {
        return;
    }

    int32_t appIndex = 0;
    if (MultiAppUtils::GetPreferredAppCloneIndex(want.GetBundleNameRef(), userId, appIndex)) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "resolve app clone preference, bundle:%{public}s appIndex:%{public}d",
            want.GetBundleNameRef().c_str(), appIndex);
        (const_cast<Want &>(want)).SetParam(AAFwk::Want::PARAM_APP_CLONE_INDEX_KEY, appIndex);
    }
}

int32_t StartAbilityUtils::StartUIAbilitiesProcessAppIndex(Want &want,
    sptr<IRemoteObject> callerToken, int userId, int32_t &appIndex)
{
    SetTargetCloneIndexInSameBundle(want, callerToken);
    if (!StartAbilityUtils::GetAppIndex(want, callerToken, userId, appIndex)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "StartUIAbilities GetAppIndex failed.");
        return ERR_APP_CLONE_INDEX_INVALID;
    }
    return ERR_OK;
}

int32_t StartAbilityUtils::HandleSelfRedirection(bool isFromOpenLink,
    const std::vector<AppExecFwk::AbilityInfo> &abilityInfos)
{
    if (!isFromOpenLink || abilityInfos.empty() || abilityInfos.size() > 1) {
        return ERR_OK;
    }
    const AppExecFwk::AbilityInfo &abilityInfo = abilityInfos[0];
    if (abilityInfo.allowSelfRedirect || abilityInfo.linkType != AppExecFwk::LinkType::APP_LINK) {
        return ERR_OK;
    }
    AppExecFwk::RunningProcessInfo processInfo;
    DelayedSingleton<AppScheduler>::GetInstance()->GetRunningProcessInfoByPid(
        IPCSkeleton::GetCallingPid(), processInfo);
    if (processInfo.uid_ != abilityInfo.applicationInfo.uid) {
        return ERR_OK;
    }
    return ERR_SELF_REDIRECTION_DISALLOWED;
}

std::string StartAbilityUtils::GenerateAsCallerForAncoSessionId()
{
    auto timestamp = std::chrono::system_clock::now().time_since_epoch();
    auto time = std::chrono::duration_cast<std::chrono::seconds>(timestamp).count();
    std::random_device seed;
    std::mt19937 rng(seed());
    std::uniform_int_distribution<int> uni(0, INT_MAX);
    int randomDigit = uni(rng);
    std::string asCallerForAncoSessionId = std::to_string(time) + "_" + std::to_string(randomDigit);
    return asCallerForAncoSessionId;
}

uint32_t StartAbilityUtils::GetVouchedCallerTokenId(const Want &want, bool isStartAsCaller)
{
    if (isStartAsCaller) {
        // AsCaller entries are system-app gated and the caller identity param was already
        // rewritten server-side by UpdateAsCallerSourceInfo, so the Want param is vouched.
        return static_cast<uint32_t>(want.GetIntParam(Want::PARAM_RESV_CALLER_TOKEN, 0));
    }
    // The client-supplied Want param is forgeable: any app can set it to another token's id
    // and borrow that token's permissions. Use the proven IPC calling identity instead
    // (the same source UpdateCallerInfo writes into the Want afterwards).
    return IPCSkeleton::GetCallingTokenID();
}

void StartAbilityUtils::RemoveAtomicServiceShareRouterIfNeeded(Want &want,
    const AppExecFwk::AbilityInfo &targetAbilityInfo, uint32_t callerTokenId)
{
    if (!want.HasParameter(Want::ATOMIC_SERVICE_SHARE_ROUTER)) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "No ATOMIC_SERVICE_SHARE_ROUTER parameter, skip check");
        return;
    }

    bool isAtomicService = (targetAbilityInfo.applicationInfo.bundleType ==
        AppExecFwk::BundleType::ATOMIC_SERVICE);
    if (isAtomicService) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "Keep ATOMIC_SERVICE_SHARE_ROUTER");
        return;
    }

    bool hasStartAbilityToPagePermission = PermissionVerification::GetInstance()->VerifyCallingPermission(
        PermissionConstants::PERMISSION_START_ABILITY_TO_PAGE, callerTokenId);
    if (!hasStartAbilityToPagePermission) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "Remove ATOMIC_SERVICE_SHARE_ROUTER: hasPermission=%{public}d",
            hasStartAbilityToPagePermission);
        want.RemoveParam(Want::ATOMIC_SERVICE_SHARE_ROUTER);
    }
}
}
}
