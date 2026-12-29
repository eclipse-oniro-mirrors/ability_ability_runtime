/*
 * Copyright (c) 2024-2025 Huawei Device Co., Ltd.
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

#include "utils/ability_permission_util.h"

#include <unistd.h>

#include "ability_info.h"
#include "ability_manager_errors.h"
#include "ability_manager_service.h"
#include "ability_util.h"
#include "app_utils.h"
#include "accesstoken_kit.h"
#include "global_constant.h"
#include "hitrace_meter.h"
#include "insight_intent_execute_param.h"
#include "ipc_skeleton.h"
#include "multi_instance_utils.h"
#include "permission_constants.h"
#include "permission_verification.h"
#include "start_ability_utils.h"
#include "user_controller/user_controller.h"
#include "utils/app_mgr_util.h"
#ifdef SUPPORT_SCREEN
#include "scene_board_judgement.h"
#include "session_manager_lite.h"
#endif // SUPPORT_SCREEN

using OHOS::Security::AccessToken::AccessTokenKit;
using OHOS::Security::AccessToken::HapTokenInfo;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr const char* IS_DELEGATOR_CALL = "isDelegatorCall";
constexpr int32_t INDEX_PID = 0;
constexpr int32_t INDEX_TID = 1;
constexpr int32_t INDEX_TOKENID = 2;
constexpr int32_t INDEX_COUNT = 3;
}

StartSelfUIAbilityRecordGuard::StartSelfUIAbilityRecordGuard(pid_t pid, int32_t tokenId)
    : pid_(pid), tid_(static_cast<pid_t>(gettid()))
{
    AbilityPermissionUtil::GetInstance().AddStartSelfUIAbilityRecord(pid, tid_, tokenId);
}

StartSelfUIAbilityRecordGuard::~StartSelfUIAbilityRecordGuard()
{
    AbilityPermissionUtil::GetInstance().RemoveStartSelfUIAbilityRecord(pid_, tid_);
}

AbilityPermissionUtil &AbilityPermissionUtil::GetInstance()
{
    static AbilityPermissionUtil instance;
    return instance;
}

int32_t AbilityPermissionUtil::GetClosestHapTokenId(uint32_t tokenId, uint32_t &hapTokenId)
{
    HapTokenInfo hapInfo;
    int32_t ret = AccessTokenKit::GetHapTokenInfo(tokenId, hapInfo);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "failed to get hap token info: %{public}d", ret);
        hapTokenId = 0;
        return ERR_INVALID_VALUE;
    }
    hapTokenId = hapInfo.tokenID;
    return ERR_OK;
}

inline bool AbilityPermissionUtil::IsDelegatorCall(const AppExecFwk::RunningProcessInfo &processInfo,
    const AbilityRequest &abilityRequest) const
{
    /*  To make sure the AbilityDelegator is not counterfeited
     *   1. The caller-process must be test-process
     *   2. The callerToken must be nullptr
     */
    if (processInfo.isTestProcess &&
        !abilityRequest.callerToken && abilityRequest.want.GetBoolParam(IS_DELEGATOR_CALL, false)) {
        return true;
    }
    return false;
}

bool AbilityPermissionUtil::IsDominateScreen(const Want &want, bool isPendingWantCaller)
{
    if (!isPendingWantCaller &&
        !PermissionVerification::GetInstance()->IsSACall() && !PermissionVerification::GetInstance()->IsShellCall()) {
        auto callerPid = IPCSkeleton::GetCallingPid();
        AppExecFwk::RunningProcessInfo processInfo;
        DelayedSingleton<AppScheduler>::GetInstance()->GetRunningProcessInfoByPid(callerPid, processInfo);
        bool isDelegatorCall = processInfo.isTestProcess && want.GetBoolParam(IS_DELEGATOR_CALL, false);
        if (isDelegatorCall || AppExecFwk::InsightIntentExecuteParam::IsInsightIntentExecute(want)) {
            TAG_LOGD(AAFwkTag::ABILITYMGR, "not dominate screen.");
            return false;
        }
        if (IsStartSelfUIAbility()) {
            TAG_LOGI(AAFwkTag::ABILITYMGR, "caller from capi.");
            return false;
        }
        bool isAppProcess = processInfo.pid_ != 0 || !processInfo.processName_.empty();
        if (isAppProcess) {
            auto abilityMs = DelayedSingleton<AbilityManagerService>::GetInstance();
            if (abilityMs != nullptr && abilityMs->IsProcessHasForegroundAbility(callerPid, processInfo.uid_)) {
                TAG_LOGD(AAFwkTag::ABILITYMGR, "caller process has foreground ability, not dominate screen.");
                return false;
            }
            TAG_LOGE(AAFwkTag::ABILITYMGR, "app process without foreground ability, dominate screen.");
            return true;
        }
        // The caller is not an app process, or AppMs failed to resolve it: allow a hap-token
        // caller (e.g. a cli-fork child carrying the app's hap token), reject others.
        uint32_t hapTokenId = 0;
        if (GetClosestHapTokenId(IPCSkeleton::GetCallingTokenID(), hapTokenId) == ERR_OK && hapTokenId != 0) {
            TAG_LOGD(AAFwkTag::ABILITYMGR, "caller resolves to a hap token, not dominate screen.");
            return false;
        }
        TAG_LOGE(AAFwkTag::ABILITYMGR, "dominate screen.");
        return true;
    }
    TAG_LOGD(AAFwkTag::ABILITYMGR, "not dominate screen.");
    return false;
}

int32_t AbilityPermissionUtil::CheckMultiInstanceAndAppClone(Want &want, int32_t userId, int32_t appIndex,
    sptr<IRemoteObject> callerToken, bool isScbCall, const StartAbilityContext &ctx)
{
    auto instanceKey = want.GetStringParam(Want::APP_INSTANCE_KEY);
    auto isCreating = want.GetBoolParam(Want::CREATE_APP_INSTANCE_KEY, false);
    AppExecFwk::ApplicationInfo appInfo;
    auto isSupportMultiInstance = AppUtils::GetInstance().IsSupportMultiInstance();
    if (isSupportMultiInstance) {
        if (!StartAbilityUtils::GetApplicationInfo(ctx, want.GetBundleNameRef(), userId, appInfo)) {
            TAG_LOGI(AAFwkTag::ABILITYMGR, "implicit start");
            return ERR_OK;
        }
        if (appInfo.multiAppMode.multiAppModeType == AppExecFwk::MultiAppModeType::UNSPECIFIED) {
            if (!instanceKey.empty() || isCreating ||
                (appIndex != 0 && appIndex != AbilityRuntime::GlobalConstant::PC_TABLET_INDEX &&
                AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex))) {
                TAG_LOGE(AAFwkTag::ABILITYMGR, "Not support multi-instance or appClone");
                return ERR_MULTI_APP_NOT_SUPPORTED;
            }
        }
        if (appInfo.multiAppMode.multiAppModeType == AppExecFwk::MultiAppModeType::MULTI_INSTANCE) {
            // Note the appindex processing here
            if (appIndex != 0 && appIndex != AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
                TAG_LOGE(AAFwkTag::ABILITYMGR, "Not support appClone");
                return ERR_NOT_SUPPORT_APP_CLONE;
            }
            return CheckMultiInstance(want, callerToken, appInfo.multiAppMode.maxCount, isScbCall);
        }
    }
    if (!isSupportMultiInstance || appInfo.multiAppMode.multiAppModeType == AppExecFwk::MultiAppModeType::APP_CLONE) {
        if (!instanceKey.empty() || isCreating) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "Not support multi-instance");
            return ERR_MULTI_INSTANCE_NOT_SUPPORTED;
        }
    }
    return ERR_OK;
}

int32_t AbilityPermissionUtil::CheckMultiInstance(Want &want, sptr<IRemoteObject> callerToken,
    int32_t maxCount, bool isScbCall)
{
    auto appMgr = AppMgrUtil::GetAppMgr();
    if (appMgr == nullptr) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "null appMgr");
        return ERR_INVALID_VALUE;
    }
    auto callerRecord = Token::GetAbilityRecordByToken(callerToken);
    std::vector<std::string> instanceKeyArray;
    auto result = IN_PROCESS_CALL(appMgr->GetAllRunningInstanceKeysByBundleName(want.GetBundleNameRef(),
        instanceKeyArray));
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "Failed to get instance key");
        return ERR_INVALID_VALUE;
    }
    auto instanceKey = want.GetStringParam(Want::APP_INSTANCE_KEY);
    auto isCreating = want.GetBoolParam(Want::CREATE_APP_INSTANCE_KEY, false);
    // in-app launch
    if ((callerRecord != nullptr && callerRecord->GetAbilityInfo().bundleName == want.GetBundleNameRef()) ||
        IsStartSelfUIAbility()) {
        if (isCreating) {
            if (!instanceKey.empty()) {
                TAG_LOGE(AAFwkTag::ABILITYMGR, "Not allow to set instanceKey");
                return ERR_APP_INSTANCE_KEY_NOT_SUPPORT;
            }
            if (static_cast<int32_t>(instanceKeyArray.size()) == maxCount) {
                TAG_LOGE(AAFwkTag::ABILITYMGR, "reach upper limit");
                return ERR_UPPER_LIMIT;
            }
            return ERR_OK;
        }
        if (callerRecord != nullptr) {
            return UpdateInstanceKey(want, instanceKey, instanceKeyArray, callerRecord->GetInstanceKey());
        }
        TAG_LOGI(AAFwkTag::ABILITYMGR, "native c call set instanceKey");
        return UpdateInstanceKey(want, instanceKey, instanceKeyArray, instanceKey);
    }
    // inter-app launch
    if (isCreating) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "not support to create a new instance");
        return ERR_CREATE_NEW_INSTANCE_NOT_SUPPORT;
    }
    if (!isScbCall) {
        std::string defaultInstanceKey = "app_instance_0";
        return UpdateInstanceKey(want, instanceKey, instanceKeyArray, defaultInstanceKey);
    }
    return ERR_OK;
}

int32_t AbilityPermissionUtil::UpdateInstanceKey(Want &want, const std::string &originInstanceKey,
    const std::vector<std::string> &instanceKeyArray, const std::string &instanceKey)
{
    if (originInstanceKey.empty()) {
        want.SetParam(Want::APP_INSTANCE_KEY, instanceKey);
        return ERR_OK;
    }
    for (const auto& key : instanceKeyArray) {
        if (key == originInstanceKey) {
            return ERR_OK;
        }
    }
    TAG_LOGE(AAFwkTag::ABILITYMGR, "invalid instanceKey");
    return ERR_INVALID_APP_INSTANCE_KEY;
}

int32_t AbilityPermissionUtil::CheckMultiInstanceKeyForExtension(const AbilityRequest &abilityRequest)
{
    if (abilityRequest.want.GetBoolParam(Want::CREATE_APP_INSTANCE_KEY, false)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "not support to create a new instance");
        return ERR_CREATE_NEW_INSTANCE_NOT_SUPPORT;
    }
    auto instanceKey = MultiInstanceUtils::GetInstanceKey(abilityRequest.want);
    if (instanceKey.empty()) {
        return ERR_OK;
    }
    TAG_LOGI(AAFwkTag::ABILITYMGR, "instanceKey:%{public}s", instanceKey.c_str());
    if (!AppUtils::GetInstance().IsSupportMultiInstance()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "not support multi-instance");
        return ERR_CAPABILITY_NOT_SUPPORT;
    }
    if (!MultiInstanceUtils::IsMultiInstanceApp(abilityRequest.appInfo)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "not multi-instance app");
        return ERR_MULTI_INSTANCE_NOT_SUPPORTED;
    }
    if (MultiInstanceUtils::IsDefaultInstanceKey(instanceKey)) {
        return ERR_OK;
    }
    if (!MultiInstanceUtils::IsSupportedExtensionType(abilityRequest.abilityInfo.extensionAbilityType)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "invalid extension type");
        return ERR_INVALID_EXTENSION_TYPE;
    }
    if (!MultiInstanceUtils::IsInstanceKeyExist(abilityRequest.want.GetBundleNameRef(), instanceKey)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "key not found");
        return ERR_INVALID_APP_INSTANCE_KEY;
    }
    return ERR_OK;
}

int32_t AbilityPermissionUtil::CheckStartRecentAbility(const Want &want, AbilityRequest &request)
{
    bool startRecent = want.GetBoolParam(Want::PARAM_RESV_START_RECENT, false);
    if (!startRecent) {
        return ERR_OK;
    }
    if (!AAFwk::PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "caller no system-app, can not use system-api");
        return ERR_NOT_SYSTEM_APP;
    }
    if (AAFwk::PermissionVerification::GetInstance()->VerifyStartRecentAbilityPermission()) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "Set start recent.");
        request.startRecent = true;
    }
    return ERR_OK;
}

#ifdef SUPPORT_SCREEN
int32_t AbilityPermissionUtil::CheckStartCallHasFloatingWindow(const sptr<IRemoteObject> &callerToken)
{
    if (Rosen::SceneBoardJudgement::IsSceneBoardEnabled()) {
        auto callerRecord = Token::GetAbilityRecordByToken(callerToken);
        int32_t userId = callerRecord ? callerRecord->GetOwnerMissionUserId() : -1;
        auto sceneSessionManager = Rosen::SessionManagerLite::GetInstance(userId).GetSceneSessionManagerLiteProxy();
        CHECK_POINTER_AND_RETURN_LOG(sceneSessionManager, CHECK_PERMISSION_FAILED, "sceneSessionManager is nullptr");
        bool hasFloatingWindow = false;
        auto err = sceneSessionManager->HasFloatingWindowForeground(callerToken, hasFloatingWindow);
        TAG_LOGI(AAFwkTag::ABILITYMGR,
            "check floatingwindow permission. Ret: %{public}d, hasFloatingWindow: %{public}d",
            static_cast<int32_t>(err), hasFloatingWindow);
        if (err != Rosen::WMError::WM_OK) {
            TAG_LOGE(AAFwkTag::ABILITYMGR,
                "checking floatingwindow err: %{public}d", static_cast<int32_t>(err));
        } else if (hasFloatingWindow) {
            return ERR_OK;
        }
    }
    return CHECK_PERMISSION_FAILED;
}
#endif // SUPPORT_SCREEN

void AbilityPermissionUtil::AddStartSelfUIAbilityRecord(pid_t pid, pid_t tid, int32_t tokenId)
{
    std::lock_guard<ffrt::mutex> guard(startSelfUIAbilityRecordsMutex_);
    auto iter = startSelfUIAbilityRecords_.begin();
    for (; iter != startSelfUIAbilityRecords_.end(); iter++) {
        if ((*iter)[INDEX_PID] == pid && (*iter)[INDEX_TID] == tid) {
            break;
        }
    }
    if (iter != startSelfUIAbilityRecords_.end()) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "found");
        (*iter)[INDEX_COUNT]++;
        return;
    }
    TAG_LOGI(AAFwkTag::ABILITYMGR, "create new record");
    startSelfUIAbilityRecords_.push_back({pid, tid, tokenId, 1});
}

void AbilityPermissionUtil::RemoveStartSelfUIAbilityRecord(pid_t pid, pid_t tid)
{
    std::lock_guard<ffrt::mutex> guard(startSelfUIAbilityRecordsMutex_);
    auto iter = startSelfUIAbilityRecords_.begin();
    for (; iter != startSelfUIAbilityRecords_.end(); iter++) {
        if ((*iter)[INDEX_PID] == pid && (*iter)[INDEX_TID] == tid) {
            break;
        }
    }
    if (iter == startSelfUIAbilityRecords_.end()) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "not found");
        return;
    }
    if ((*iter)[INDEX_COUNT] == 1) {
        TAG_LOGI(AAFwkTag::ABILITYMGR, "last one");
        startSelfUIAbilityRecords_.erase(iter);
        return;
    }
    (*iter)[INDEX_COUNT]--;
}

int AbilityPermissionUtil::GetTokenIdByPid(pid_t pid, pid_t tid)
{
    std::lock_guard<ffrt::mutex> guard(startSelfUIAbilityRecordsMutex_);
    auto iter = startSelfUIAbilityRecords_.begin();
    for (; iter != startSelfUIAbilityRecords_.end(); iter++) {
        if ((*iter)[INDEX_PID] == pid && (*iter)[INDEX_TID] == tid) {
            return (*iter)[INDEX_TOKENID];
        }
    }
    return -1;
}

bool AbilityPermissionUtil::IsStartSelfUIAbility()
{
    if (!AppUtils::GetInstance().IsStartOptionsWithAnimation()) {
        return false;
    }
    auto callerPid = IPCSkeleton::GetCallingPid();
    auto tokenId = GetTokenIdByPid(callerPid, static_cast<pid_t>(gettid()));
    if (tokenId < 0) {
        return false;
    }
    return PermissionVerification::GetInstance()->VerifyStartSelfUIAbility(tokenId);
}

int32_t AbilityPermissionUtil::CheckPrepareTerminateEnable(std::shared_ptr<AbilityRecord> abilityRecord)
{
    if (!AppUtils::GetInstance().IsPrepareTerminateEnabled()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "prepare terminate not supported");
        return ERR_INVALID_VALUE; // ERR_NOT_SUPPORTED_PRODUCT_TYPE;
    }
    if (abilityRecord == nullptr || abilityRecord->IsTerminating()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "ability record not exist/ on terminating");
        return ERR_INVALID_VALUE;
    }
    auto type = abilityRecord->GetAbilityInfo().type;
    bool isStageBasedModel = abilityRecord->GetAbilityInfo().isStageBasedModel;
    if (!isStageBasedModel || type != AppExecFwk::AbilityType::PAGE) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "ability mode not support.");
        return RESOLVE_CALL_ABILITY_TYPE_ERR;
    }
    auto tokenId = abilityRecord->GetApplicationInfo().accessTokenId;
    if (!AAFwk::PermissionVerification::GetInstance()->VerifyPrepareTerminatePermission(tokenId)) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "failed, please apply permission ohos.permission.PREPARE_APP_TERMINATE");
        return ERR_INVALID_VALUE; // CHECK_PERMISSION_FAILED;
    }
    return ERR_OK;
}

bool AbilityPermissionUtil::NeedCheckStatusBar(std::shared_ptr<AbilityRecord> abilityRecord,
    const AbilityRequest &abilityRequest)
{
    if (abilityRecord == nullptr) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "abilityRecord is nullptr");
        return false;
    }
    if (abilityRequest.abilityInfo.type != AppExecFwk::AbilityType::PAGE ||
        abilityRequest.abilityInfo.uid != abilityRecord->GetUid()) {
            TAG_LOGD(AAFwkTag::ABILITYMGR, "not uiAbility or not the same uid.");
            return false;
    }
    bool isMultiInstance =
        abilityRequest.appInfo.multiAppMode.multiAppModeType == AppExecFwk::MultiAppModeType::MULTI_INSTANCE;
    auto callerInstanceKey = abilityRecord->GetInstanceKey();
    // if not creating new instance, requestInstanceKey should be updated by CheckMultiInstanceAndAppClone.
    auto requestInstanceKey = abilityRequest.want.GetStringParam(Want::APP_INSTANCE_KEY);
    if (isMultiInstance && callerInstanceKey != requestInstanceKey) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "is multiInstance but not the same instanceKey.");
        return false;
    }
    return true;
}

bool AbilityPermissionUtil::CheckStartUIAbilityByUserLockStatus(const std::string &bundleName)
{
    if (bundleName.empty()) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "empty name");
        return true;
    }
    auto userId = IPCSkeleton::GetCallingUid() / BASE_USER_RANGE;
    auto userLockStatus = AbilityRuntime::UserController::GetInstance().GetUserLockStatus(userId);
    if (userLockStatus == AbilityRuntime::UserController::UserLockStatus::USER_UNLOCKED) {
        return true;
    }
    auto bms = AbilityUtil::GetBundleManagerHelper();
    if (bms == nullptr) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "null helper");
        return false;
    }
    AppExecFwk::BundleInfo bundleInfo;
    auto ret =
        IN_PROCESS_CALL(bms->GetBundleInfo(bundleName,
            static_cast<int32_t>(AppExecFwk::GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION), bundleInfo, userId));
    if (!ret) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "GetBundleInfo failed");
        return false;
    }
    bool isSystemApp = bundleInfo.applicationInfo.isSystemApp;
    if (!isSystemApp) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "not system app");
        auto tokenId = bundleInfo.applicationInfo.accessTokenId;
        if (PermissionVerification::GetInstance()->VerifyPermissionByTokenId(
            tokenId, PermissionConstants::PERMISSION_ALLOW_DIRECT_BOOT)) {
            return true;
        }
    }
    return isSystemApp;
}
} // AAFwk
} // OHOS
