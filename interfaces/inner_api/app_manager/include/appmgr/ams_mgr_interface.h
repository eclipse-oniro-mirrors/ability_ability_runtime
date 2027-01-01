/*
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_AMS_MGR_INTERFACE_H
#define OHOS_ABILITY_RUNTIME_AMS_MGR_INTERFACE_H

#include "ui_ability_last_caller_info.h"
#include "ability_debug_response_interface.h"
#include "ability_info.h"
#include "app_debug_listener_interface.h"
#include "app_record_id.h"
#include "application_info.h"
#include "configuration.h"
#include "iapp_state_callback.h"
#include "iremote_broker.h"
#include "iremote_object.h"
#include "istart_specified_ability_response.h"
#include "running_process_info.h"
#include "user_callback.h"
#include "i_task_state_callback.h"

namespace OHOS {
namespace AbilityRuntime {
struct LoadParam;
struct StartSpecifiedParam;
}
namespace AppExecFwk {
class IAmsMgr : public IRemoteBroker {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.appexecfwk.IAmsMgr");

    /**
     * LoadAbility, call LoadAbility() through proxy project, load the ability that needed to be started.
     *
     * @param token, the unique identification to start the ability.
     * @param preToken, the unique identification to call the ability.
     * @param abilityInfo, the ability information.
     * @param appInfo, the app information.
     * @return
     */
    virtual void LoadAbility(const std::shared_ptr<AbilityInfo> &abilityInfo,
        const std::shared_ptr<ApplicationInfo> &appInfo, const std::shared_ptr<AAFwk::Want> &want,
        std::shared_ptr<AbilityRuntime::LoadParam> loadParam) {};

    /**
     * notify load ability finished.
     *
     * @param callingPid, the pid of the caller.
     * @param targetPid, the pid of the target ability.
     * @param callbackId, the id of the callback.
     */
    virtual void NotifyLoadAbilityFinished(pid_t callingPid, pid_t targetPid, uint64_t callbackId) {};

    /**
     * TerminateAbility, call TerminateAbility() through the proxy object, terminate the token ability.
     *
     * @param token, token, he unique identification to terminate the ability.
     * @param clearMissionFlag, indicates whether terminate the ability when clearMission.
     * @return
     */
    virtual void TerminateAbility(const sptr<IRemoteObject> &token, bool clearMissionFlag) = 0;

    /**
     * UpdateAbilityState, call UpdateAbilityState() through the proxy object, update the ability status.
     *
     * @param token, the unique identification to update the ability.
     * @param state, ability status that needs to be updated.
     * @param isFromScreenOffBackground Whether from screen off background.
     * @param callerInfo The caller info including uid and bundle name.
     * @return
     */
    virtual void UpdateAbilityState(const sptr<IRemoteObject> &token, const AbilityState state,
        bool isFromScreenOffBackground = false, const UiAbilityLastCallerInfo &callerInfo = {}) = 0;

    /**
     * UpdateExtensionState, call UpdateExtensionState() through the proxy object, update the extension status.
     *
     * @param token, the unique identification to update the extension.
     * @param state, extension status that needs to be updated.
     * @return
     */
    virtual void UpdateExtensionState(const sptr<IRemoteObject> &token, const ExtensionState state) = 0;

    /**
     * RegisterAppStateCallback, call RegisterAppStateCallback() through the proxy object, register the callback.
     *
     * @param callback, Ams register the callback.
     * @return
     */
    virtual void RegisterAppStateCallback(const sptr<IAppStateCallback> &callback) = 0;

    /**
     * RegisterTaskStateCallback, register a task state callback through the proxy object,
     * so that TaskManagerService can notify task-finished events to AbilityManagerService.
     *
     * @param callback, the task state callback to register.
     */
    virtual void RegisterTaskStateCallback(const sptr<ITaskStateCallback> &callback) {}

    /**
     * KillProcessByAbilityToken, call KillProcessByAbilityToken() through proxy object,
     * kill the process by ability token.
     *
     * @param token, the unique identification to the ability.
     * @return
     */
    virtual void KillProcessByAbilityToken(const sptr<IRemoteObject> &token) = 0;

    /**
     * SetGameSAPrelaunch, set game SA prelaunch flag through proxy object.
     *
     * @param token, the unique identification to the ability.
     * @param isGameSAPrelaunch, the game SA prelaunch flag to set.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t SetGameSAPrelaunch(const sptr<IRemoteObject> &token, bool isGameSAPrelaunch) = 0;

    /**
     * NotifyGamePrelaunchForeground, notify that a game prelaunched to the foreground lifecycle
     * is started to the foreground display again, for example the user clicks the icon to launch the preloaded game.
     *
     * @param token, the unique identification to the ability.
     * @return
     */
    virtual void NotifyGamePrelaunchForeground(const sptr<IRemoteObject> &token) = 0;

    /**
     * AttributeProcessForAbility, report task attribution for a start-ability call (the cold
     * case reports at attach time through the same method); caller identity is system-stamped.
     * The tool is derived by the service from displayId; callers cannot directly choose it.
     *
     * @param taskId, the attribution key of the task.
     * @param callerUid, the uid of the start caller (system stamped).
     * @param callerPid, the pid of the start caller (system stamped).
     * @param targetUid, the uid of the target application; zero is valid, negative means missing.
     * @param targetPid, the pid of the target process.
     * @param displayId, the target display id used to derive ABILITY or VIRTUAL_SCREEN_ABILITY.
     * @param attributionId, the server-assigned handle of the created attribution, handed
     *        back to the caller for later unregistration.
     * @return Returns ERR_OK on success, others on failure (attribution never blocks startup).
     */
    virtual int32_t AttributeProcessForAbility(const std::string &taskId, int32_t callerUid, pid_t callerPid,
        int32_t targetUid, pid_t targetPid, uint64_t displayId, int64_t &attributionId) = 0;

    /**
     * UpdateTaskAttributionForAbility, update uid/display id in place without changing the attribution handle.
     * Only records in the ABILITY/VIRTUAL_SCREEN_ABILITY family may be updated.
     *
     * @param taskId, the attribution key of the task.
     * @param attributionId, the handle returned by AttributeProcessForAbility.
     * @param targetUid, the uid of the target application; zero is valid, negative means missing.
     * @param displayId, the target display id used to derive ABILITY or VIRTUAL_SCREEN_ABILITY.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t UpdateTaskAttributionForAbility(const std::string &taskId, int64_t attributionId,
        int32_t targetUid, uint64_t displayId) = 0;

    /**
     * UnregisterTaskAttribution, remove an attribution by its handle; called when the
     * attributed ability dies unexpectedly so the attribution does not outlive the process.
     *
     * @param taskId, the attribution key of the task.
     * @param attributionId, the handle returned by AttributeProcessForAbility.
     * @return Returns ERR_OK on success, others on failure (idempotent on missing record).
     */
    virtual int32_t UnregisterTaskAttribution(const std::string &taskId, int64_t attributionId) = 0;

    /**
     * KillProcessesByUserId, call KillProcessesByUserId() through proxy object,
     * kill the processes by userId.
     * Send appSpawn uninstall debug hap message.
     *
     * @param userId, the user id.
     * @param isNeedSendAppSpawnMsg, true send appSpawn message otherwise not send.
     * @return
     */
    virtual void KillProcessesByUserId(int32_t userId, bool isNeedSendAppSpawnMsg = false,
        sptr<AAFwk::IUserCallback> callback = nullptr) = 0;

    /**
     * KillProcessesByPids, only in process call is allowed,
     * kill the processes by pid list given.
     *
     * @param pids, the pid list of processes are going to be killed.
     * @param reason, the reason to kill the processes.
     * @param subProcess, kill SubProcess or not.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int32_t KillProcessesByPids(const std::vector<int32_t> &pids,
        const std::string &reason = "KillProcessesByPids", bool subProcess = false,
        bool isKillPrecedeStart = false) = 0;

    /**
     * CheckProcessAvailable, async query memmgr whether the process is available.
     * If memmgr is unreachable, tolerate and return true.
     *
     * @param pid, the process id to check.
     * @return true if process is available or memmgr unreachable; false if being killed.
     */
    virtual bool CheckProcessAvailable(int32_t pid) { return true; }

    /**
     * Set child and parent relationship
     * @param token child process
     * @param callerToken parent process
     */
    virtual void AttachPidToParent(const sptr<IRemoteObject> &token, const sptr<IRemoteObject> &callerToken) {}

    /**
     * KillProcessWithAccount, call KillProcessWithAccount() through proxy object,
     * kill the process.
     *
     * @param bundleName, bundle name in Application record.
     * @param accountId, account ID.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int KillProcessWithAccount(const std::string &bundleName, const int accountId,
        const bool clearPageStack = false, int32_t appIndex = 0) = 0;

    /**
     * Safely kills the processes of the specified application. If the application is protected by an MDM
     * keep-alive configuration, the processes are not killed.
     *
     * @param bundleName, bundle name in Application record.
     * @param accountId, account ID.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int32_t KillProcessWithAccountSafely(const std::string &bundleName, const int accountId,
        const bool clearPageStack = false, int32_t appIndex = 0) = 0;

    /**
     * KillProcessesInBatch, kill processes in batch, call KillProcessesInBatch() through proxy object;
     * the killed bundle won't be started by the watcher.
     *
     * @param pids, the pid list of processes are going to be killed.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int32_t KillProcessesInBatch(const std::vector<int32_t> &pids) = 0;

    /**
     * UpdateApplicationInfoInstalled, call UpdateApplicationInfoInstalled() through proxy object,
     * update the application info after new module installed.
     *
     * @param bundleName, bundle name in Application record.
     * @param  uid, uid.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int UpdateApplicationInfoInstalled(const std::string &bundleName, const int uid,
        const std::string &moduleName, bool isPlugin) = 0;

    /**
     * KillApplication, call KillApplication() through proxy object, kill the application.
     *
     * @param  bundleName, bundle name in Application record.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int KillApplication(const std::string &bundleName, bool clearPageStack = false, int32_t appIndex = 0,
        const std::string &reason = "KillApplication", int32_t userId = -1) = 0;

    /**
     * ForceKillApplication, call ForceKillApplication() through proxy object, force kill the application.
     *
     * @param  bundleName, bundle name in Application record.
     * @param  userId, userId.
     * @param  appIndex, appIndex.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int ForceKillApplication(const std::string &bundleName, const int userId = -1, const int appIndex = 0) = 0;

    /**
     * KillApplicationWithUserId, call KillApplicationWithUserId() through proxy object, kill the application.
     *
     * @param  bundleName, bundle name in Application record.
     * @param  userId, userId.
     * @param  appIndex, appIndex.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int KillApplicationWithUserId(const std::string &bundleName,
        const int userId = -1, const int appIndex = -1) = 0;

    /**
     * KillProcessesByAccessTokenId, call KillProcessesByAccessTokenId() through proxy object,
     * force kill the application.
     *
     * @param  accessTokenId, accessTokenId.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int KillProcessesByAccessTokenId(const uint32_t accessTokenId) = 0;

    /**
     * KillApplicationByUid, call KillApplicationByUid() through proxy object, kill the application.
     *
     * @param  bundleName, bundle name in Application record.
     * @param  userId, userId.
     * @param  reason, caller function name.
     * @return ERR_OK, return back success, others fail.
     */
    virtual int KillApplicationByUid(const std::string &bundleName, const int uid,
        const std::string& reason = "KillApplicationByUid") = 0;
    
    virtual int NotifyUninstallOrUpgradeApp(const std::string &bundleName, int32_t uid, bool isUpgrade)
    {
        return ERR_OK;
    }
    
    virtual void NotifyUninstallOrUpgradeAppEnd(int32_t uid) {}

    /**
     * Kill the application self.
     *
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int KillApplicationSelf(const bool clearPageStack = false,
        const std::string& reason = "KillApplicationSelf")
    {
        return ERR_OK;
    }

    /**
     * Ability attach timeout. If start ability encounter failure, attach timeout to terminate.
     *
     * @param token Ability identify.
     */
    virtual void AbilityAttachTimeOut(const sptr<IRemoteObject> &token) = 0;

    /**
     * Prepare terminate.
     *
     * @param token Ability identify.
     * @param clearMissionFlag Clear mission flag.
     */
    virtual void PrepareTerminate(const sptr<IRemoteObject> &token, bool clearMissionFlag = false) = 0;

    /**
     * Get running process information by ability token.
     *
     * @param token Ability identify.
     * @param info Running process info.
     */
    virtual void GetRunningProcessInfoByToken(
        const sptr<IRemoteObject> &token, OHOS::AppExecFwk::RunningProcessInfo &info) = 0;

    /**
     * Set AbilityForegroundingFlag of an app-record to true.
     *
     * @param pid, pid.
     *
     */
    virtual void SetAbilityForegroundingFlagToAppRecord(const pid_t pid) = 0;

    /**
     * Start specified ability.
     *
     * @param want Want contains information of the ability to start.
     * @param abilityInfo Ability information.
     * @param requestId request id to callback
     */
    virtual void StartSpecifiedAbility(const AAFwk::Want &want, const AppExecFwk::AbilityInfo &abilityInfo,
        const AbilityRuntime::StartSpecifiedParam &param) = 0;

    /**
     * Register response of start specified ability.
     *
     * @param response Response of start specified ability.
     */
    virtual void RegisterStartSpecifiedAbilityResponse(const sptr<IStartSpecifiedAbilityResponse> &response) = 0;

    /**
     * Prepare terminate application
     *
     * @param pid Process ID
     * @param moduleName Module name
     */
    virtual void PrepareTerminateApp(const pid_t pid, const std::string &moduleName) = 0;

    /**
     * Start specified process.
     *
     * @param want Want contains information wish to start.
     * @param abilityInfo Ability information.
     * @param requestId for callback
     */
    virtual void StartSpecifiedProcess(const AAFwk::Want &want, const AppExecFwk::AbilityInfo &abilityInfo,
        int32_t requestId = 0, const std::string &customProcess = "") = 0;

    /**
     * Get application info by process id.
     *
     * @param pid Process id.
     * @param application Application information got.
     * @param debug Whether IsDebugApp.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int GetApplicationInfoByProcessID(const int pid, AppExecFwk::ApplicationInfo &application, bool &debug) = 0;

    /**
     * Record process exit reason to appRunningRecord
     * @param pid pid
     * @param reason reason enum
     * @param exitMsg exitMsg
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t NotifyAppMgrRecordExitReason(int32_t pid, int32_t reason, const std::string &exitMsg) = 0;

    /**
     * Record process exit reason to appRunningRecord.
     * @param pid Pid.
     * @param killId Kill reason enum.
     * @param killMsg Kill message.
     * @param innerMsg Inner message.
     * @param reason reason enum
     * @param callerPid caller pid
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t NotifyAppMgrRecordExitReasonCompability(
        int32_t pid, int32_t killId, const std::string &killMsg, const std::string &innerMsg,
        int32_t reason, int32_t callerPid = -1) = 0;

    /**
     * Set enable start process flag by userId
     * @param userId the user id.
     * @param enableStartProcess enable start process.
     * @return
     */
    virtual void SetEnableStartProcessFlagByUserId(int32_t userId, bool enableStartProcess) {}

    /**
     * Stop agent launch service processes of the user.
     * @param userId the user id.
     * @return
     */
    virtual void StopUserLaunchServices(int32_t userId) {}

    /**
     * Get bundleName by pid.
     *
     * @param pid process id.
     * @param bundleName Output parameters, return bundleName.
     * @param uid Output parameters, return userId.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t GetBundleNameByPid(const int pid, std::string &bundleName, int32_t &uid) = 0;

    /**
     * @brief Register app debug listener.
     * @param listener App debug listener.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t RegisterAppDebugListener(const sptr<IAppDebugListener> &listener) = 0;

    /**
     * @brief Unregister app debug listener.
     * @param listener App debug listener.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t UnregisterAppDebugListener(const sptr<IAppDebugListener> &listener) = 0;

    /**
     * @brief Attach app debug.
     * @param bundleName The application bundle name.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t AttachAppDebug(const std::string &bundleName, bool isDebugFromLocal) = 0;

    /**
     * @brief Detach app debug.
     * @param bundleName The application bundle name.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t DetachAppDebug(const std::string &bundleName) = 0;

    /**
     * @brief Set app waiting debug mode.
     * @param bundleName The application bundle name.
     * @param isPersist The persist flag.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t SetAppWaitingDebug(const std::string &bundleName, bool isPersist) = 0;

    /**
     * @brief Cancel app waiting debug mode.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t CancelAppWaitingDebug() = 0;

    /**
     * @brief Get waiting debug mode application.
     * @param debugInfoList The debug info list, including bundle name and persist flag.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t GetWaitingDebugApp(std::vector<std::string> &debugInfoList) = 0;

    /**
     * @brief Determine whether it is a waiting debug application based on the bundle name.
     * @return Returns true if it is a waiting debug application, otherwise it returns false.
     */
    virtual bool IsWaitingDebugApp(const std::string &bundleName) = 0;

    /**
     * @brief Clear non persist waiting debug flag.
     */
    virtual void ClearNonPersistWaitingDebugFlag() = 0;

    /**
     * @brief Registering ability debug mode response.
     * @param response Response for ability debug object.
     * @return Returns ERR_OK on success, others on failure.
     */
    virtual int32_t RegisterAbilityDebugResponse(const sptr<IAbilityDebugResponse> &response) = 0;

    /**
     * @brief Determine whether it is an attachment debug application based on the bundle name.
     * @param bundleName The application bundle name.
     * @return Returns true if it is an attach debug application, otherwise it returns false.
     */
    virtual bool IsAttachDebug(const std::string &bundleName) = 0;

    /**
     * @brief Set resident process enable status.
     * @param bundleName The application bundle name.
     * @param enable The current updated enable status.
     * @param uid indicates user, 0 for all users
     */
    virtual void SetKeepAliveEnableState(const std::string &bundleName, bool enable, int32_t uid) {};

    /**
     * @brief Set non-resident keep-alive process status.
     * @param bundleName The application bundle name.
     * @param enable The current updated enable status.
     * @param uid indicates user, 0 for all users
     */
    virtual void SetKeepAliveDkv(const std::string &bundleName, bool enable, int32_t uid) {};

    /**
     * @brief Set non-resident keep-alive app service extension status.
     * @param bundleName The application bundle name.
     * @param enable The current updated enable status.
     * @param uid indicates user.
     */
    virtual void SetKeepAliveAppService(const std::string &bundleName, bool enable, int32_t uid) {};

    /**
     * To clear the process by ability token.
     *
     * @param token the unique identification to the ability.
     */
    virtual void ClearProcessByToken(sptr<IRemoteObject> token) {}

    /**
     * whether memory size is sufficient.
     * @return Returns true is sufficient memory size, others return false.
     */
    virtual bool IsMemorySizeSufficient() = 0;

    /**
     * whether or not require a big memory
     * @return Returens true is no big memory, others return false.
     */
    virtual bool IsNoRequireBigMemory() { return true; }

    /**
     * Notifies that one ability is attached to status bar.
     *
     * @param token the token of the abilityRecord that is attached to status bar.
     */
    virtual void AttachedToStatusBar(const sptr<IRemoteObject> &token) {}

    /**
     * Temporarily block the process cache feature.
     *
     * @param pids the pids of the processes that should be blocked.
     */
    virtual void BlockProcessCacheByPids(const std::vector<int32_t> &pids) {}

    /**
     * whether killed for upgrade web.
     *
     * @param bundleName the bundle name is killed for upgrade web.
     * @return Returns true is killed for upgrade web, others return false.
     */
    virtual bool IsKilledForUpgradeWeb(const std::string &bundleName)
    {
        return true;
    }

    /**
     * Request to clean uiability from user.
     *
     * @param token the token of ability.
     * @return Returns true if clean success, others return false.
     */
    virtual bool CleanAbilityByUserRequest(const sptr<IRemoteObject> &token)
    {
        return false;
    }

    /**
     * whether the abilities of process specified by pid type only UIAbility.
     * @return Returns true is only UIAbility, otherwise return false
     */
    virtual bool IsProcessContainsOnlyUIAbility(const pid_t pid)
    {
        return false;
    }

    /**
     * Whether a process is attached, refer to AttachApplication
     */
    virtual bool IsProcessAttached(sptr<IRemoteObject> token)
    {
        return false;
    }

    virtual bool IsCallerKilling(const std::string& callerKey)
    {
        return false;
    }

    virtual int32_t PreloadApplicationByPhase(const std::string &bundleName, int32_t userId, int32_t appIndex,
        AppExecFwk::PreloadPhase preloadPhase)
    {
        return ERR_OK;
    }

    virtual int32_t NotifyPreloadAbilityStateChanged(sptr<IRemoteObject> token, bool isPreForeground)
    {
        return ERR_OK;
    }

    virtual int32_t CheckPreloadAppRecordExist(const std::string &bundleName, int32_t userId, int32_t appIndex,
        bool &isExist)
    {
        return ERR_OK;
    }

    virtual int32_t VerifyKillProcessPermission(const std::string &bundleName)
    {
        return ERR_OK;
    }

    enum class Message {
        LOAD_ABILITY = 0,
        TERMINATE_ABILITY,
        UPDATE_ABILITY_STATE,
        UPDATE_EXTENSION_STATE,
        REGISTER_APP_STATE_CALLBACK,
        KILL_PEOCESS_BY_ABILITY_TOKEN,
        SET_GAME_SA_PRELAUNCH,
        KILL_PROCESSES_BY_USERID,
        KILL_PROCESS_WITH_ACCOUNT,
        KILL_APPLICATION,
        ABILITY_ATTACH_TIMEOUT,
        PREPARE_TERMINATE_ABILITY,
        KILL_APPLICATION_BYUID,
        GET_RUNNING_PROCESS_INFO_BY_TOKEN,
        START_SPECIFIED_ABILITY,
        REGISTER_START_SPECIFIED_ABILITY_RESPONSE,
        UPDATE_CONFIGURATION,
        GET_CONFIGURATION,
        GET_APPLICATION_INFO_BY_PROCESS_ID,
        KILL_APPLICATION_SELF,
        UPDATE_APPLICATION_INFO_INSTALLED,
        Get_BUNDLE_NAME_BY_PID = 21,
        SET_ABILITY_FOREGROUNDING_FLAG,
        REGISTER_APP_DEBUG_LISTENER,
        UNREGISTER_APP_DEBUG_LISTENER,
        ATTACH_APP_DEBUG,
        DETACH_APP_DEBUG,
        SET_APP_WAITING_DEBUG,
        CANCEL_APP_WAITING_DEBUG,
        GET_WAITING_DEBUG_APP,
        IS_WAITING_DEBUG_APP,
        CLEAR_NON_PERSIST_WAITING_DEBUG_FLAG,
        REGISTER_ABILITY_DEBUG_RESPONSE,
        IS_ATTACH_DEBUG,
        START_SPECIFIED_PROCESS,
        CLEAR_PROCESS_BY_TOKEN,
        REGISTER_ABILITY_MS_DELEGATE,
        KILL_PROCESSES_BY_PIDS,
        CHECK_PROCESS_AVAILABLE,
        ATTACH_PID_TO_PARENT,
        IS_MEMORY_SIZE_SUFFICIENT,
        NOTIFY_APP_MGR_RECORD_EXIT_REASON,
        SET_KEEP_ALIVE_ENABLE_STATE,
        ATTACHED_TO_STATUS_BAR,
        BLOCK_PROCESS_CACHE_BY_PIDS,
        IS_KILLED_FOR_UPGRADE_WEB,
        IS_PROCESS_CONTAINS_ONLY_UI_EXTENSION,
        FORCE_KILL_APPLICATION,
        CLEAN_UIABILITY_BY_USER_REQUEST,
        FORCE_KILL_APPLICATION_BY_ACCESS_TOKEN_ID = 49,
        IS_PROCESS_ATTACHED,
        IS_CALLER_KILLING,
        ENABLE_START_PROCESS_FLAG_BY_USER_ID,
        SET_KEEP_ALIVE_DKV,
        SET_KEEP_ALIVE_APP_SERVICE,
        KILL_PROCESSES_IN_BATCH,
        PREPARE_TERMINATE_APP,
        KILL_PROCESSES_BY_USERID_WITH_CALLBACK,
        IS_NO_REQUIRE_BIG_MEMORY,
        NOTIFY_UNINSTALL_OR_UPGRADE_APP,
        NOTIFY_UNINSTALL_OR_UPGRADE_APP_END,
        PRELOAD_APPLICATION_BY_PHASE,
        NOTIFY_PRELOAD_ABILITY_STATE_CHANGED,
        CHECK_PRELOAD_APP_RECORD_EXIST,
        VERIFY_KILL_PROCESS_PERMISSION,
        NOTIFY_LOAD_ABILITY_FINISHED,
        NOTIFY_APP_MGR_RECORD_EXIT_REASON_COMPABILITY,
        KILL_APPLICATION_WITH_USER_ID,
        KILL_PROCESS_WITH_ACCOUNT_SAFELY,
        ATTRIBUTE_PROCESS_FOR_ABILITY,
        UNREGISTER_TASK_ATTRIBUTION,
        REGISTER_TASK_STATE_CALLBACK,
        NOTIFY_GAME_PRELAUNCH_FOREGROUND,
        UPDATE_TASK_ATTRIBUTION_FOR_ABILITY,
        STOP_USER_LAUNCH_SERVICES,
        // Add enumeration values above
        END
    };
};
}  // namespace AppExecFwk
}  // namespace OHOS

#endif  // OHOS_ABILITY_RUNTIME_AMS_MGR_INTERFACE_H
