/*
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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

#include "ability_manager_errors.h"
#include "ability_util.h"
#include "app_scheduler.h"
#include "appmgr/app_mgr_constants.h"
#include "hilog_tag_wrapper.h"
#include "mock_my_status.h"

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t MOCK_FAILED_PID = 654321;
}
AppScheduler::AppScheduler()
{
    TAG_LOGI(AAFwkTag::TEST, " Test AppScheduler::AppScheduler()");
}

AppScheduler::~AppScheduler()
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::~AppScheduler()");
}

bool AppScheduler::Init(const std::weak_ptr<AppStateCallback>& callback)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::Init()");
    if (!callback.lock()) {
        return false;
    }
    return true;
}

int AppScheduler::LoadAbility(const AbilityRuntime::LoadParam& loadParam, const AppExecFwk::AbilityInfo& abilityInfo,
    const AppExecFwk::ApplicationInfo& applicationInfo, const AAFwk::Want& want)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::LoadAbility()");
    if (applicationInfo.bundleName.find("com.ix.First.Test") != std::string::npos) {
        return INNER_ERR;
    }
    return ERR_OK;
}

int AppScheduler::TerminateAbility(const sptr<IRemoteObject>& token, bool isClearMissionFlag)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::TerminateAbility()");
    return ERR_OK;
}

void AppScheduler::MoveToForeground(const sptr<IRemoteObject>& token,
    const AppExecFwk::UiAbilityLastCallerInfo& callerInfo)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::MoveToForeground()");
}

void AppScheduler::MoveToBackground(const sptr<IRemoteObject>& token, bool isFromScreenOffBackground)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::MoveToBackground()");
}

void AppScheduler::KillProcessByAbilityToken(const sptr<IRemoteObject>& token)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::KillProcessByAbilityToken()");
}

void AppScheduler::KillProcessesByUserId(
    int32_t userId, bool isNeedSendAppSpawnMsg, sptr<AAFwk::IUserCallback> callback)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::KillProcessesByUserId()");
}

AppAbilityState AppScheduler::ConvertToAppAbilityState(const int32_t state)
{
    AppExecFwk::AbilityState abilityState = static_cast<AppExecFwk::AbilityState>(state);
    switch (abilityState) {
        case AppExecFwk::AbilityState::ABILITY_STATE_FOREGROUND: {
            return AppAbilityState::ABILITY_STATE_FOREGROUND;
        }
        case AppExecFwk::AbilityState::ABILITY_STATE_BACKGROUND: {
            return AppAbilityState::ABILITY_STATE_BACKGROUND;
        }
        default:
            return AppAbilityState::ABILITY_STATE_UNDEFINED;
    }
}

AppAbilityState AppScheduler::GetAbilityState() const
{
    return appAbilityState_;
}

void AppScheduler::OnAbilityRequestDone(const sptr<IRemoteObject>& token, const AppExecFwk::AbilityState state)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::OnAbilityRequestDone()");
}

int AppScheduler::KillApplication(const std::string& bundleName, bool clearPageStack, int32_t appIndex,
    const std::string& reason, int32_t userId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::KillApplication()");
    return ERR_OK;
}

int AppScheduler::ForceKillApplication(const std::string &bundleName, const int userId, const int appIndex)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::ForceKillApplication()");
    return ERR_OK;
}


int AppScheduler::KillApplicationWithUserId(const std::string &bundleName, const int userId, const int appIndex)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::KillApplicationWithUserId()");
    return ERR_OK;
}

void AppScheduler::AttachTimeOut(const sptr<IRemoteObject>& token)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::AttachTimeOut()");
}

void AppScheduler::PrepareTerminate(const sptr<IRemoteObject>& token, bool clearMissionFlag)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::PrepareTerminate()");
}

void AppScheduler::OnAppStateChanged(const AppExecFwk::AppProcessData& appData)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::OnAppStateChanged()");
}

void AppScheduler::NotifyConfigurationChange(const AppExecFwk::Configuration& config, int32_t userId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyConfigurationChange()");
}

void AppScheduler::NotifyStartResidentProcess(std::vector<AppExecFwk::BundleInfo>& bundleInfos)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyStartResidentProcess()");
}

void AppScheduler::NotifyStartKeepAliveProcess(std::vector<AppExecFwk::BundleInfo>& bundleInfos,
    pid_t diedPid)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyStartKeepAliveProcess()");
}

void AppScheduler::OnAppRemoteDied(const std::vector<sptr<IRemoteObject>>& abilityTokens)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::OnAppRemoteDied()");
}

void AppScheduler::NotifyTerminateAbility(const sptr<IRemoteObject> &token)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyTerminateAbility()");
}

void AppScheduler::OnStartProcessFailed(const std::vector<sptr<IRemoteObject>> &abilityTokens)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::OnStartProcessFailed()");
}

void AppScheduler::NotifyAppPreCache(int32_t pid, int32_t userId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyAppPreCache()");
}

void AppScheduler::RecordAppExitSignalReason(int32_t pid, int32_t uid, int32_t signal, std::string &bundleName)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::RecordAppExitSignalReason()");
}

void AppScheduler::NotifyAppDataCleared(int32_t userId, const std::string &bundleName, uint32_t accessTokenId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::NotifyAppDataCleared()");
}

void AppScheduler::UpdateAbilityState(const sptr<IRemoteObject>& token, const AppExecFwk::AbilityState state)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::UpdateAbilityState()");
}

void AppScheduler::UpdateExtensionState(const sptr<IRemoteObject>& token, const AppExecFwk::ExtensionState state)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::UpdateExtensionState()");
}

void AppScheduler::StartupResidentProcess(const std::vector<AppExecFwk::BundleInfo>& bundleInfos)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::StartupResidentProcess()");
}

int AppScheduler::GetProcessRunningInfos(std::vector<AppExecFwk::RunningProcessInfo>& info)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::GetProcessRunningInfos()");
    return 0;
}

void AppScheduler::GetRunningProcessInfoByToken(const sptr<IRemoteObject>& token, AppExecFwk::RunningProcessInfo& info)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::GetRunningProcessInfoByToken()");
}

void AppScheduler::GetRunningProcessInfoByPid(const pid_t pid, OHOS::AppExecFwk::RunningProcessInfo& info) const
{
    if (pid == MOCK_FAILED_PID) {
        info.isAbilityForegrounding = false;
        info.isFocused = false;
    } else {
        info.isAbilityForegrounding = true;
        info.isFocused = true;
    }
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::GetRunningProcessInfoByPid()");
}

bool AppScheduler::IsMemorySizeSufficient() const
{
    return true;
}

void AppScheduler::StartSpecifiedAbility(const AAFwk::Want&, const AppExecFwk::AbilityInfo&,
    const AbilityRuntime::StartSpecifiedParam&) {}

int AppScheduler::StartUserTest(
    const Want& want, const sptr<IRemoteObject>& observer, const AppExecFwk::BundleInfo& bundleInfo, int32_t userId)
{
    return 0;
}

int AppScheduler::GetApplicationInfoByProcessID(const int pid, AppExecFwk::ApplicationInfo& application, bool& debug)
{
    if (pid < 0) {
        return -1;
    }

    return 0;
}

int32_t AppScheduler::NotifyAppMgrRecordExitReason(int32_t pid, int32_t reason, const std::string& exitMsg)
{
    if (pid < 0) {
        return -1;
    }

    return 0;
}

int32_t AppScheduler::NotifyAppMgrRecordExitReasonCompability(
    int32_t pid, int32_t killId, const std::string &killMsg, const std::string &innerMsg,
    int32_t reason, int32_t callerPid)
{
    MyStatus::GetInstance().asNotifyExitReasonCompabilityCount_++;
    return 0;
}

int AppScheduler::GetAbilityRecordsByProcessID(const int pid, std::vector<sptr<IRemoteObject>>& tokens)
{
    tokens = MyStatus::GetInstance().asGetAbilityRecordsTokens_;
    return 0;
}

int32_t AppScheduler::RegisterAppDebugListener(const sptr<AppExecFwk::IAppDebugListener>& listener)
{
    return 0;
}

int32_t AppScheduler::UnregisterAppDebugListener(const sptr<AppExecFwk::IAppDebugListener>& listener)
{
    return 0;
}

int32_t AppScheduler::AttachAppDebug(const std::string& bundleName, bool isDebugFromLocal)
{
    return 0;
}

int32_t AppScheduler::DetachAppDebug(const std::string& bundleName)
{
    return 0;
}

int32_t AppScheduler::RegisterAbilityDebugResponse(const sptr<AppExecFwk::IAbilityDebugResponse>& response)
{
    return 0;
}

int32_t AppScheduler::GetBundleNameByPid(const int pid, std::string &bundleName, int32_t &uid)
{
    return 0;
}

int AppScheduler::UpdateApplicationInfoInstalled(const std::string &bundleName, const int32_t uid,
    const std::string &moduleName, bool isPlugin)
{
    return 0;
}

void AppScheduler::StartSpecifiedProcess(const AAFwk::Want &want, const AppExecFwk::AbilityInfo &abilityInfo,
    int32_t requestId, const std::string &customProcess) {}

void AppScheduler::SetEnableStartProcessFlagByUserId(int32_t userId, bool enableStartProcess) {}

int AppScheduler::FinishUserTest(const std::string &msg, const int64_t &resultCode, const std::string &bundleName)
{
    return 0;
}

int32_t AppScheduler::KillProcessesByPids(const std::vector<int32_t> &pids, const std::string &reason, bool subProcess,
    bool isKillPrecedeStart)
{
    return 0;
}

int AppScheduler::KillProcessesByAccessTokenId(const uint32_t accessTokenId)
{
    return 0;
}

bool AppScheduler::IsProcessContainsOnlyUIAbility(const pid_t pid)
{
    return true;
}

void AppScheduler::GetRunningProcessInfoByChildProcessPid(const pid_t childPid,
    OHOS::AppExecFwk::RunningProcessInfo &info) const {}

int AppScheduler::NotifyUninstallOrUpgradeApp(const std::string &bundleName, int32_t uid,
    bool isUpgrade)
{
    return 0;
}

int AppScheduler::GetProcessRunningInfosByUserId(std::vector<AppExecFwk::RunningProcessInfo> &info, int32_t userId)
{
    return 0;
}

int AppScheduler::GetProcessRunningInfosByAccessTokenId(uint32_t accessTokenId,
    std::vector<AppExecFwk::RunningProcessInfo> &info)
{
    return 0;
}

std::string AppScheduler::ConvertAppState(const AppState &state)
{
    return "INVALIDSTATE";
}

bool AppScheduler::IsAttachDebug(const std::string &bundleName)
{
    return 0;
}

bool AppScheduler::IsMainProcessDebug(int32_t uid)
{
    return false;
}

bool AppScheduler::IsCorrespondingProcessAttachDebug(const AppExecFwk::AbilityInfo &abilityInfo)
{
    return false;
}

void AppScheduler::OnCacheExitInfo(uint32_t accessTokenId, const AppExecFwk::RunningProcessInfo &exitInfo,
    const std::string &bundleName, const std::vector<std::string> &abilityNames,
    const std::vector<std::string> &uiExtensionNames) {}

bool AppScheduler::IsNoRequireBigMemory() const
{
    return 0;
}

int32_t AppScheduler::CheckPreloadAppRecordExist(const std::string &bundleName, int32_t userId, int32_t appIndex,
    bool &isExist)
{
    return 0;
}

int32_t AppScheduler::PreloadApplicationByPhase(const std::string &bundleName, int32_t userId, int32_t appIndex,
    AppExecFwk::PreloadPhase preloadPhase)
{
    return 0;
}

int32_t AppScheduler::VerifyKillProcessPermission(const std::string &bundleName) const
{
    return 0;
}

void AppScheduler::ClearProcessByToken(sptr<IRemoteObject> token) const
{
}

bool AppScheduler::IsKilledForUpgradeWeb(const std::string &bundleName)
{
    return true;
}

bool AppScheduler::CheckProcessAvailable(int32_t pid)
{
    return true;
}

int32_t AppScheduler::UnregisterTaskAttribution(const std::string &taskId, int64_t attributionId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::UnregisterTaskAttribution, taskId: %{public}s, "
        "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
    return ERR_OK;
}

int32_t AppScheduler::RegisterManagedProcess(const std::string &taskId, int32_t pid, int32_t tool,
    int32_t callerUid, int64_t &attributionId)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::RegisterManagedProcess, taskId: %{public}s, pid: %{public}d",
        taskId.c_str(), pid);
    auto &status = MyStatus::GetInstance();
    // Synchronous re-entrancy hook: fired before the counters update so a test can act
    // while the register call is in flight (e.g. remove the record to open the
    // record-gone-before-write-back window deterministically).
    if (status.asRegisterManagedHook_ != nullptr) {
        auto hook = status.asRegisterManagedHook_;
        status.asRegisterManagedHook_ = nullptr;
        hook();
    }
    status.asRegisterManagedCount_++;
    status.asRegisterManagedTaskId_ = taskId;
    status.asRegisterManagedPid_ = pid;
    status.asRegisterManagedTool_ = tool;
    status.asRegisterManagedCallerUid_ = callerUid;
    attributionId = status.asSequentialAttributionId_
        ? status.asRegisterManagedAttributionId_ + status.asRegisterManagedCount_
        : status.asRegisterManagedAttributionId_;
    return status.asRegisterManagedRet_;
}

int32_t AppScheduler::UnregisterManagedProcess(const std::string &taskId, int64_t attributionId,
    int32_t callerUid)
{
    TAG_LOGI(AAFwkTag::TEST, "Test AppScheduler::UnregisterManagedProcess, taskId: %{public}s, "
        "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
    auto &status = MyStatus::GetInstance();
    status.asUnregisterManagedCount_++;
    status.asUnregisterManagedTaskId_ = taskId;
    status.asUnregisterManagedAttributionId_ = attributionId;
    status.asUnregisterManagedCallerUid_ = callerUid;
    status.asUnregisterManagedAttributionIds_.emplace_back(attributionId);
    return ERR_OK;
}
} // namespace AAFwk
} // namespace OHOS
