/*
 * Copyright (c) 2023-2025 Huawei Device Co., Ltd.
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

#ifndef MOCK_MY_STATUS_H
#define MOCK_MY_STATUS_H

#include <functional>
#include <string>
#include <vector>

#include "appmgr/running_process_info.h"
#include "hap_token_info.h"
#include "iremote_object.h"
#include "scene_board/ui_ability_record.h"
#include "base_extension_record.h"

namespace OHOS {
namespace AAFwk {
class MyStatus {
public:
    static MyStatus &GetInstance()
    {
        static MyStatus instance;
        return instance;
    };

    bool auIsLaunchEmbededUIAbility_ = true;
    bool auIsForbidStart_ = false;
    int atkGetTokenTypeFlag_ = 0;
    int atkGetHapTokenInfo_ = -1;
    Security::AccessToken::HapTokenInfo atkHapTokenInfo_;
    uint32_t atkQueriedTokenId_ = 0;
    int atkVerifyAccessToken_ = -1;
    uint32_t atkVerifiedTokenId_ = 0;
    bool smhGetUIAbilityManagerByUid_ = true;
    bool smhGetUIAbilityManagerByUserId_ = true;
    bool smhGetMissionListManagerByUserId_ = true;
    bool smhGetCurrentDataAbilityManager_ = true;
    bool smhGetConnectManagerByToken_ = true;
    bool smhVerificationAllToken_ = true;
    std::shared_ptr<UIAbilityRecord> ualmGetAbilityRecordByToken_ = nullptr;
    int ualmGetSessionIdByAbilityToken_ = 0;
    bool ualmIsBackToCallerApp_ = false;
    bool ualmHandleAppDataClearedCalled_ = false;
    std::string ualmHandleAppDataClearedBundle_ = "";
    uint32_t ualmHandleAppDataClearedTokenId_ = 0;
    int fimStartFreeInstall_ = ERR_OK;
    int eriQueryAtomicServiceStartupRule_ = ERR_OK;
    std::shared_ptr<AbilityRecord> arGetAbilityRecord_ = nullptr;
    AppExecFwk::AbilityInfo arGetAbilityInfo_ = {};
    bool sbjIsSceneBoardEnabled_ = false;
    int ipcGetCallingUid_ = 1;
    int ipcGetCallingPid_ = 1;
    uint32_t ipcGetCallingTokenID_ = 1;
    uint32_t ipcGetSelfTokenID_ = 1;
    std::string bundleNameForUid_;
    int getNameForUidRet_ = -1;
    bool mockGetJsonProfileSuccess_ = false;
    int permPermission_ = 1;
    // -1: IsSACallByTokenId falls back to (permPermission_ & IS_SA_CALL), keep legacy behavior.
    int permIsSACallByTokenId_ = -1;
    int permConnectAgentFromBackground_ = 0;
    bool permVerifyBlockAllAppStartPermission_ = false;
    bool perJudgeCallerIsAllowedToUseSystemAPI_ = true;
    bool paramGetBoolParameter_ = true;
    std::shared_ptr<BaseExtensionRecord> acmGetUIExtensionBySessionInfo_ = nullptr;
    std::shared_ptr<BaseExtensionRecord> acmGetUIExtensionBySessionFromServiceMap_ = nullptr;
    bool isSupportStartAbilities_ = true;
    bool isSupportMultiInstance_ = true;
    bool isSystemAppCall_ = true;
    bool fimConnectFreeInstallCalled_ = false;
    int32_t fimConnectFreeInstall_ = ERR_OK;
    int32_t fimConnectExtensionType_ = -1;
    std::string fimConnectLocalDeviceId_;
    int32_t softbusGetLocalNodeDeviceInfo_ = ERR_OK;
    bool auIsAppServiceFullCapability_ = true;
    bool auIsSupportDelayedProcessExit_ = false;
    // AppMgrUtil::GetAppMgr mock: return a mock IAppMgr object only when enabled, so that
    // other tests keep getting nullptr (the same as the real implementation without samgr).
    bool mockEnableAppMgr_ = false;
    // IAppMgr mock: result of IsDelayedProcessEnabled for the server-side pending check.
    bool mockDelayedExitEnabled_ = false;
    bool auIsSupportBlockAllAppStart_ = true;
    int32_t oeuValidateCallerResult_ = ERR_OK;
    int32_t oeuValidateCallerUserId_ = 0;
    std::string oeuValidateCallerHostBundleName_;
    int32_t amcGetProcessInfoRet_ = ERR_OK;
    AppExecFwk::AppProcessState amcProcessState_ = AppExecFwk::AppProcessState::APP_STATE_FOREGROUND;
    // AppScheduler mock: tokens returned by GetAbilityRecordsByProcessID and the call
    // counter of NotifyAppMgrRecordExitReasonCompability, for kill-info gating tests.
    std::vector<sptr<IRemoteObject>> asGetAbilityRecordsTokens_;
    int asNotifyExitReasonCompabilityCount_ = 0;
    // AppScheduler mock: managed-process (skill attribution) observability.
    int asRegisterManagedCount_ = 0;
    std::string asRegisterManagedTaskId_;
    int32_t asRegisterManagedPid_ = 0;
    int32_t asRegisterManagedTool_ = 0;
    int32_t asRegisterManagedCallerUid_ = 0;
    int32_t asRegisterManagedRet_ = ERR_OK;
    int64_t asRegisterManagedAttributionId_ = 1;
    // Sequential issuing (multi-record batch tests): when enabled, the n-th register
    // hands out asRegisterManagedAttributionId_ + n so concurrent records hold
    // distinct handles.
    bool asSequentialAttributionId_ = false;
    // Synchronous hook fired inside RegisterManagedProcess before the counters update;
    // lets a test act while the register call is still in flight (deterministic window).
    std::function<void()> asRegisterManagedHook_ = nullptr;
    int asUnregisterManagedCount_ = 0;
    std::string asUnregisterManagedTaskId_;
    int64_t asUnregisterManagedAttributionId_ = 0;
    int32_t asUnregisterManagedCallerUid_ = 0;
    // Batch detach observability: every unregister attribution handle, append-only,
    // so multi-record sweeps can assert on unordered collections.
    std::vector<int64_t> asUnregisterManagedAttributionIds_;
    // AccessTokenKit mock: GetHapTokenInfo result for the skill notify path (-1 = keep the
    // legacy "lookup fails" behavior).
    int atkGetHapTokenInfoRet_ = -1;
    std::string atkHapTokenInfoBundleName_;
    // UIAbilityLifecycleManager mock: record returned by GetUIAbilityRecordBySessionInfo.
    std::shared_ptr<UIAbilityRecord> ualmGetUIAbilityRecordBySessionInfo_ = nullptr;
};
} // namespace AAFwk
} // namespace OHOS
#endif // MOCK_MY_STATUS_H
