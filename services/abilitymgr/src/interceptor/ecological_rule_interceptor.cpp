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

#include "interceptor/ecological_rule_interceptor.h"

#include "ability_record.h"
#include "ability_util.h"
#include "ecological_rule/ability_ecological_rule_mgr_service.h"
#include "hitrace_meter.h"
#include "parameters.h"
#include "start_ability_context.h"
#include "start_ability_utils.h"
#include "utils/want_utils.h"

namespace OHOS {
namespace AAFwk {
namespace {
constexpr const char* ABILITY_SUPPORT_ECOLOGICAL_RULEMGRSERVICE =
    "persist.sys.abilityms.support.ecologicalrulemgrservice";
constexpr const char* BUNDLE_NAME_SCENEBOARD = "com.ohos.sceneboard";
constexpr int32_t ERMS_ISALLOW_EMBED_RESULTCODE = 1;
}
ErrCode EcologicalRuleInterceptor::DoProcess(AbilityInterceptorParam &param)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (param.GetContext<AbilityInterceptorParam::RemoteDispatchCtx>() != nullptr) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "remote dispatch, defer to remote device");
        return ERR_OK;
    }
    if (param.abilityInfo == nullptr) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "ecological abilityInfo is nullptr, skip");
        return ERR_OK;
    }
    if (NoNeedErms(param)) {
        return ERR_OK;
    }
    ErmsCallerInfo callerInfo;
    ExperienceRule rule;
    AAFwk::Want newWant = param.want;
    newWant.RemoveAllFd();
    const auto *ecoCtx = param.GetContext<AbilityInterceptorParam::EcologicalCtx>();
    if (ecoCtx && ecoCtx->isStartAsCaller) {
        callerInfo.isAsCaller = true;
    }

    std::string hostBundleName = ecoCtx ? ecoCtx->hostBundleName : "";
    InitErmsCallerInfo(param.startAbilityCtx, newWant, param.abilityInfo, callerInfo, param.userId,
        param.callerToken, !hostBundleName.empty());
    if (!hostBundleName.empty()) {
        callerInfo.packageName = hostBundleName;
    }

    int ret = IN_PROCESS_CALL(AbilityEcologicalRuleMgrServiceClient::GetInstance()->QueryStartExperience(newWant,
        callerInfo, rule));
    if (ret != ERR_OK) {
        param.startAbilityCtx.ermsSupportBackToCallerFlag = true;
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "check ecological rule failed");
        return ERR_OK;
    }
    TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "query erms suc, isBackSkuExempt: %{public}d.", rule.isBackSkuExempt);
    param.startAbilityCtx.ermsResultCode = rule.resultCode;
    param.startAbilityCtx.ermsSupportBackToCallerFlag = rule.isBackSkuExempt;
    if (rule.resultCode == ERMS_ISALLOW_RESULTCODE) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "allow ecological rule");
        return ERR_OK;
    }

    std::string supportErms = OHOS::system::GetParameter(ABILITY_SUPPORT_ECOLOGICAL_RULEMGRSERVICE, "true");
    if (supportErms == "false") {
        TAG_LOGE(AAFwkTag::ECOLOGICAL_RULE, "not support erms");
        return ERR_OK;
    }
#ifdef SUPPORT_GRAPHICS
    if (param.isVisible && rule.replaceWant) {
        param.want = *rule.replaceWant;
        param.want.SetParam(QUERY_WANT_FROM_ERMS, true);
    }
#endif
    return ERR_ECOLOGICAL_CONTROL_STATUS;
}

bool EcologicalRuleInterceptor::NoNeedErms(AbilityInterceptorParam &param)
{
    if (param.startAbilityCtx.ConsumeSkipErms()) {
        return true;
    }
    if (param.want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME) ==
        param.want.GetBundleNameRef()) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "same bundle");
        param.startAbilityCtx.ermsSupportBackToCallerFlag = true;
        return true;
    }
    const auto *ecoCtx = param.GetContext<AbilityInterceptorParam::EcologicalCtx>();
    if (ecoCtx && ecoCtx->isTargetPlugin) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "start plugin ability");
        return true;
    }
    return false;
}

bool EcologicalRuleInterceptor::DoProcess(StartAbilityContext &ctx, Want &want, int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME) == want.GetBundleNameRef()) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "same bundle");
        ctx.ermsSupportBackToCallerFlag = true;
        return true;
    }
    std::string supportErms = OHOS::system::GetParameter(ABILITY_SUPPORT_ECOLOGICAL_RULEMGRSERVICE, "true");
    if (supportErms == "false") {
        TAG_LOGE(AAFwkTag::ECOLOGICAL_RULE, "not support erms");
        return true;
    }

    auto bundleMgrHelper = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bundleMgrHelper, false);
    Want launchWant;
    auto errCode = IN_PROCESS_CALL(bundleMgrHelper->GetLaunchWantForBundle(want.GetBundleNameRef(),
        launchWant, userId));
    if (errCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::ECOLOGICAL_RULE, "GetLaunchWantForBundle err: %{public}d", errCode);
        return false;
    }
    want.SetElement(launchWant.GetElement());

    int32_t appIndex = 0;
    bundleMgrHelper->GetDualModeBundleInfo(want.GetBundleNameRef(), userId, appIndex);
    auto startAbilityInfo = StartAbilityInfo::CreateStartAbilityInfo(want, userId, appIndex, nullptr);
    if (startAbilityInfo == nullptr || startAbilityInfo->status != ERR_OK) {
        TAG_LOGE(AAFwkTag::ECOLOGICAL_RULE, "Get targetApplicationInfo failed");
        return false;
    }

    ErmsCallerInfo callerInfo;
    InitErmsCallerInfo(ctx, want, std::make_shared<AppExecFwk::AbilityInfo>(startAbilityInfo->abilityInfo),
        callerInfo, userId);

    ExperienceRule rule;
    auto ret = IN_PROCESS_CALL(AbilityEcologicalRuleMgrServiceClient::GetInstance()->QueryStartExperience(want,
        callerInfo, rule));
    if (ret != ERR_OK) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "check ecological rule failed");
        return true;
    }
    return rule.resultCode == ERMS_ISALLOW_RESULTCODE;
}

ErrCode EcologicalRuleInterceptor::QueryAtomicServiceStartupRule(
    StartAbilityContext &ctx, Want &want, sptr<IRemoteObject> callerToken,
    int32_t userId, AtomicServiceStartupRule &rule, sptr<Want> &replaceWant)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    CHECK_TRUE_RETURN_RET(want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME) == want.GetBundleNameRef(),
        ERR_INVALID_CALLER, "same bundle");
    std::string supportErms = OHOS::system::GetParameter(ABILITY_SUPPORT_ECOLOGICAL_RULEMGRSERVICE, "true");
    CHECK_TRUE_RETURN_RET(supportErms == "false", ERR_CAPABILITY_NOT_SUPPORT, "not support erms");

    auto bundleMgrHelper = AbilityUtil::GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN(bundleMgrHelper, BMS_NOT_CONNECTED);
    Want launchWant;
    auto errCode = IN_PROCESS_CALL(bundleMgrHelper->GetLaunchWantForBundle(want.GetBundleNameRef(),
        launchWant, userId));
    CHECK_RET_RETURN_RET(errCode, "GetLaunchWantForBundle failed");
    want.SetElement(launchWant.GetElement());

    int32_t appIndex = 0;
    bundleMgrHelper->GetDualModeBundleInfo(want.GetBundleNameRef(), userId, appIndex);
    auto startAbilityInfo = StartAbilityInfo::CreateStartAbilityInfo(want, userId, appIndex, nullptr);
    CHECK_POINTER_AND_RETURN_LOG(startAbilityInfo, INNER_ERR, "null startAbilityInfo");
    CHECK_RET_RETURN_RET(startAbilityInfo->status, "Get targetApplicationInfo failed");

    ErmsCallerInfo callerInfo;
    InitErmsCallerInfo(ctx, want, std::make_shared<AppExecFwk::AbilityInfo>(
        startAbilityInfo->abilityInfo), callerInfo, userId);

    ExperienceRule _rule;
    auto ret = IN_PROCESS_CALL(AbilityEcologicalRuleMgrServiceClient::GetInstance()->QueryStartExperience(want,
        callerInfo, _rule));
    CHECK_RET_RETURN_RET(ret, "check ecological rule failed");

    ctx.ermsResultCode = _rule.resultCode;
    ctx.ermsSupportBackToCallerFlag = _rule.isBackSkuExempt;
    rule.isOpenAllowed = _rule.resultCode == ERMS_ISALLOW_RESULTCODE;
    rule.isEmbeddedAllowed = _rule.embedResultCode == ERMS_ISALLOW_EMBED_RESULTCODE;
    TAG_LOGI(AAFwkTag::ECOLOGICAL_RULE, "query erms suc, open: %{public}d, hasWant: %{public}d.",
        rule.isOpenAllowed, _rule.replaceWant != nullptr);
    if (rule.isOpenAllowed) {
        return ERR_OK;
    }

#ifdef SUPPORT_GRAPHICS
    if (_rule.replaceWant != nullptr) {
        replaceWant = _rule.replaceWant;
        replaceWant->SetParam(QUERY_WANT_FROM_ERMS, true);
        return ERR_ECOLOGICAL_CONTROL_STATUS;
    }
#endif
    return ERR_OK;
}

void EcologicalRuleInterceptor::GetEcologicalTargetInfo(const StartAbilityContext &ctx,
    const Want &want, const std::shared_ptr<AppExecFwk::AbilityInfo> &abilityInfo, ErmsCallerInfo &callerInfo)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    callerInfo.targetLinkFeature = want.GetStringParam(SEND_TO_ERMS_TARGET_LINK_FEATURE);
    callerInfo.targetLinkType = want.GetIntParam(SEND_TO_ERMS_TARGET_LINK_TYPE, 0);
    if (ctx.startAbilityInfo &&
        ctx.startAbilityInfo->abilityInfo.bundleName == want.GetBundleNameRef() &&
        ctx.startAbilityInfo->abilityInfo.name == want.GetAbilityNameRef()) {
        AppExecFwk::AbilityInfo targetAbilityInfo = ctx.startAbilityInfo->abilityInfo;
        callerInfo.targetAppDistType = targetAbilityInfo.applicationInfo.appDistributionType;
        callerInfo.targetAppProvisionType = targetAbilityInfo.applicationInfo.appProvisionType;
        callerInfo.targetAppType = GetAppTypeByBundleType(static_cast<int32_t>(
            targetAbilityInfo.applicationInfo.bundleType));
        callerInfo.targetAbilityType = targetAbilityInfo.type;
        callerInfo.targetExtensionAbilityType = targetAbilityInfo.extensionAbilityType;
        callerInfo.targetApplicationReservedFlag = static_cast<int32_t>(
            targetAbilityInfo.applicationInfo.applicationReservedFlag);
    } else if (abilityInfo != nullptr) {
        callerInfo.targetAppDistType = abilityInfo->applicationInfo.appDistributionType;
        callerInfo.targetAppProvisionType = abilityInfo->applicationInfo.appProvisionType;
        callerInfo.targetAppType = GetAppTypeByBundleType(static_cast<int32_t>(
            abilityInfo->applicationInfo.bundleType));
        callerInfo.targetAbilityType = abilityInfo->type;
        callerInfo.targetExtensionAbilityType = abilityInfo->extensionAbilityType;
        callerInfo.targetApplicationReservedFlag = static_cast<int32_t>(
            abilityInfo->applicationInfo.applicationReservedFlag);
    }
}

void EcologicalRuleInterceptor::GetEcologicalCallerInfo(const StartAbilityContext &ctx,
    const Want &want, ErmsCallerInfo &callerInfo, int32_t userId, const sptr<IRemoteObject> &callerToken)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);

    AppExecFwk::ApplicationInfo callerAppInfo;
    AppExecFwk::AbilityInfo callerAbilityInfo;
    if (StartAbilityUtils::GetCallerAbilityInfo(ctx, callerToken, callerAbilityInfo)) {
        callerAppInfo = callerAbilityInfo.applicationInfo;
        callerInfo.callerAbilityType = callerAbilityInfo.type;
        callerInfo.callerExtensionAbilityType = callerAbilityInfo.extensionAbilityType;
    } else {
        auto bundleMgrHelper = AbilityUtil::GetBundleManagerHelper();
        if (bundleMgrHelper == nullptr) {
            TAG_LOGE(AAFwkTag::ECOLOGICAL_RULE, "null bundleMgrHelper");
            return;
        }

        std::string callerBundleName;
        ErrCode err = IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(callerInfo.uid, callerBundleName));
        if (err != ERR_OK) {
            TAG_LOGW(AAFwkTag::ECOLOGICAL_RULE, "failUID %{public}d", callerInfo.uid);
            return;
        }
        bool getCallerResult = IN_PROCESS_CALL(bundleMgrHelper->GetApplicationInfo(callerBundleName,
            AppExecFwk::ApplicationFlag::GET_BASIC_APPLICATION_INFO, userId, callerAppInfo));
        if (!getCallerResult) {
            TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "Get callerAppInfo failed");
            return;
        }
    }

    callerInfo.callerAppProvisionType = callerAppInfo.appProvisionType;
    if (callerAppInfo.bundleType == AppExecFwk::BundleType::ATOMIC_SERVICE) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "atomic service caller type");
        callerInfo.callerAppType = ErmsCallerInfo::TYPE_ATOM_SERVICE;
    } else if (callerAppInfo.bundleType == AppExecFwk::BundleType::APP) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "app caller type");
        callerInfo.callerAppType = ErmsCallerInfo::TYPE_HARMONY_APP;
        if (callerInfo.packageName == "" && callerAppInfo.name == BUNDLE_NAME_SCENEBOARD) {
            callerInfo.packageName = BUNDLE_NAME_SCENEBOARD;
        }
    } else if (callerAppInfo.bundleType == AppExecFwk::BundleType::APP_SERVICE_FWK) {
        TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "app service caller type");
        callerInfo.callerAppType = ErmsCallerInfo::TYPE_APP_SERVICE;
    }
}

void EcologicalRuleInterceptor::InitErmsCallerInfo(const StartAbilityContext &ctx,
    const Want &want, const std::shared_ptr<AppExecFwk::AbilityInfo> &abilityInfo,
    ErmsCallerInfo &callerInfo, int32_t userId, const sptr<IRemoteObject> &callerToken,
    bool skipCallerInfo)
{
    if (callerToken != nullptr) {
        auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
        if (abilityRecord && !abilityRecord->GetAbilityInfo().isStageBasedModel) {
            TAG_LOGD(AAFwkTag::ECOLOGICAL_RULE, "FA callerModelType");
            callerInfo.callerModelType = ErmsCallerInfo::MODEL_FA;
        }
    }

    if (!skipCallerInfo) {
        callerInfo.packageName = want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME);
        callerInfo.uid = want.GetIntParam(Want::PARAM_RESV_CALLER_UID, IPCSkeleton::GetCallingUid());
        callerInfo.pid = want.GetIntParam(Want::PARAM_RESV_CALLER_PID, IPCSkeleton::GetCallingPid());
        callerInfo.embedded = want.GetIntParam(SEND_TO_ERMS_EMBEDDED, 0);
    }

    callerInfo.userId = userId;
    if (want.GetBundleNameRef().empty() && abilityInfo != nullptr) {
        callerInfo.targetBundleName = abilityInfo->bundleName;
    }

    GetEcologicalTargetInfo(ctx, want, abilityInfo, callerInfo);

    if (!skipCallerInfo) {
        GetEcologicalCallerInfo(ctx, want, callerInfo, userId, callerToken);
    }

    TAG_LOGI(AAFwkTag::ECOLOGICAL_RULE, "caller:%{public}s_%{public}d_%{public}d",
        callerInfo.packageName.c_str(), callerInfo.uid, callerInfo.pid);
}

int32_t EcologicalRuleInterceptor::GetAppTypeByBundleType(int32_t bundleType)
{
    if (bundleType == static_cast<int32_t>(AppExecFwk::BundleType::ATOMIC_SERVICE)) {
        return ErmsCallerInfo::TYPE_ATOM_SERVICE;
    }
    if (bundleType == static_cast<int32_t>(AppExecFwk::BundleType::APP)) {
        return ErmsCallerInfo::TYPE_HARMONY_APP;
    }
    if (bundleType == static_cast<int32_t>(AppExecFwk::BundleType::APP_SERVICE_FWK)) {
        return ErmsCallerInfo::TYPE_APP_SERVICE;
    }
    return ErmsCallerInfo::TYPE_INVALID;
}
} // namespace AAFwk
} // namespace OHOS
