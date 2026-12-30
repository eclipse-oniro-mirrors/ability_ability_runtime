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

#include "app_mgr_service_inner.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cinttypes>
#include <csignal>
#include <cstdint>
#include <cerrno>
#include <fcntl.h>
#include <mutex>
#include <queue>
#include <securec.h>
#include <sstream>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ability_manager_errors.h"
#include "ability_state.h"
#include "ability_window_configuration.h"
#include "accesstoken_kit.h"
#include "app_config_data_manager.h"
#include "app_hybrid_spawn_manager.h"
#include "app_mem_info.h"
#include "app_mgr_service.h"
#include "app_mgr_event.h"
#include "app_process_data.h"
#include "app_recovery_mgr.h"
#include "app_state_observer_manager.h"
#include "app_utils.h"
#include "appfreeze_manager.h"
#ifdef ABILITY_CLOUD_PUSH_ENABLE
#include "param_update/ability_cloud_push_manager.h"
#endif
#include "application_state_filter.h"
#include "application_state_observer_stub.h"
#include "hisysevent.h"
#include "appspawn_util.h"
#include "bundle_constants.h"
#include "bundle_mgr_helper.h"
#include "child_process_state_observer_manager.h"
#include "common_event.h"
#include "common_event_manager.h"
#include "common_event_support.h"
#include "datetime_ex.h"
#include "display_util.h"
#include "distributed_data_mgr.h"
#include "extension_ability_info.h"
#include "ffrt.h"
#include "focused_application_info.h"
#include "freeze_util.h"
#include "global_constant.h"
#include "hap_token_info.h"
#include "hilog_tag_wrapper.h"
#include "hitrace_meter.h"
#include "in_process_call_wrapper.h"
#include "ipc_skeleton.h"
#include "iremote_object.h"
#include "iservice_registry.h"
#include "itest_observer.h"
#include "killing_process_manager.h"
#include "last_exit_detail_info.h"
#include "launch_service_manager.h"
#include "os_account_manager.h"
#include "app_native_spawn_manager.h"
#include "app_pidfd_manager.h"
#include "sub_spawn_manager.h"
#include "native_lib_path_util.h"
#ifdef SUPPORT_SCREEN
#include "locale_config.h"
#endif
#include "mem_mgr_client.h"
#include "process_state_callback.h"
#include "mem_mgr_process_state_info.h"
#include "os_account_manager_wrapper.h"
#ifdef OHOS_ACCOUNT_ENABLED
#include "ohos_account_kits.h"
#endif // OHOS_ACCOUNT_ENABLED
#include "parameter.h"
#include "parameters.h"
#include "perf_profile.h"
#include "permission_constants.h"
#include "permission_verification.h"
#include "process_uid_define.h"
#include "record_cost_time_util.h"
#include "render_state_observer_manager.h"
#include "res_sched_util.h"
#include "startup_util.h"
#include "string_ex.h"
#ifdef ABILITY_RUNTIME_FEATURE_SANDBOXMANAGER
#include "sandbox_manager_kit.h"
#endif
#include "system_ability_definition.h"
#include "task_mgr/task_manager_service.h"
#include "time_util.h"
#include "ui_extension_wrapper.h"
#ifdef SUPPORT_UPMS
#include "uri_permission_manager_client.h"
#endif // SUPPORT_UPMS
#include "user_record_manager.h"
#ifdef APP_MGR_SERVICE_APPMS
#include "net_conn_client.h"
#endif
#include "application_info.h"
#include "meminfo.h"
#include "app_mgr_service_const.h"
#include "app_mgr_service_dump_error_code.h"
#include "param.h"
#include "all_users_window_manager.h"
#include "window_focus_changed_listener.h"
#include "window_visibility_changed_listener.h"
#include "window_pid_visibility_changed_listener.h"
#include "cache_process_manager.h"
#include "res_sched_util.h"
#include "session_manager_lite.h"
#include "user_controller/user_controller.h"
#ifdef APP_NO_RESPONSE_DIALOG
#include "fault_data.h"
#include "modal_system_app_freeze_uiextension.h"
#endif
#include "xcollie/process_kill_reason.h"
#ifdef APP_MGR_SERVICE_HICOLLIE_ENABLE
#include "xcollie/xcollie.h"
#include "xcollie/xcollie_define.h"
#endif
#include "ability_manager_client.h"
#ifdef APP_MGR_KILL_REASON_TAG
#include "ability_state.h"
#include "exit_reason.h"
#endif

namespace OHOS {
namespace AppExecFwk {
#ifdef SUPPORT_SCREEN
using namespace OHOS::Rosen;
#endif //SUPPORT_SCREEN
using namespace OHOS::AbilityRuntime;
using namespace OHOS::Security;
using namespace OHOS::Rosen;

namespace {
constexpr int32_t PROCESS_AVAILABLE_QUERY_TIMEOUT_MS = 100;

#define CHECK_CALLER_IS_SYSTEM_APP                                                             \
    if (!AAFwk::PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI()) { \
        TAG_LOGE(AAFwkTag::APPMGR, "can't use SA");    \
        return AAFwk::ERR_NOT_SYSTEM_APP;                                                      \
    }

#define CHECK_IS_SA_CALL(listener)                                                                              \
    auto instance = AAFwk::PermissionVerification::GetInstance();                                               \
    if ((listener) == nullptr || instance == nullptr || appRunningStatusModule_ == nullptr) {                     \
        TAG_LOGE(AAFwkTag::APPMGR, "null listener, getInstance or appRunningStatusModule_"); \
        return ERR_INVALID_VALUE;                                                                               \
    }                                                                                                           \
    if (!instance->IsSACall()) {                                                                                \
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");                                                      \
        return ERR_PERMISSION_DENIED;                                                                           \
    }

#define CHECK_POINTER_AND_RETURN_LOG(object, log)      \
    if (!object) {                                     \
        TAG_LOGE(AAFwkTag::APPMGR, "%{public}s", log); \
        return;                                        \
    }

#define CHECK_POINTER_AND_RETURN_VALUE(object, value) \
    if (!object) {                              \
        TAG_LOGE(AAFwkTag::APPMGR, "nullptr");  \
        return value;                           \
    }

// NANOSECONDS mean 10^9 nano second
constexpr int64_t NANOSECONDS = 1000000000;
// MICROSECONDS mean 10^6 milli second
constexpr int64_t MICROSECONDS = 1000000;
// Kill process timeout setting
constexpr int KILL_PROCESS_TIMEOUT_MICRO_SECONDS = 1000;
// Kill process delay time setting
constexpr int KILL_PROCESS_DELAYTIME_MICRO_SECONDS = 200;
// kill process for logout user time out setting
constexpr int LOGOUT_USER_TIMEOUT_MILLISION_SECONDS = 5000;
// delay register focus listener to wms
constexpr int REGISTER_FOCUS_DELAY = 5000;
constexpr int REGISTER_VISIBILITY_DELAY = 5000;
constexpr int REGISTER_PID_VISIBILITY_DELAY = 5000;
// Max render process number limitation for phone device.
constexpr int PHONE_MAX_RENDER_PROCESS_NUM = 40;
constexpr int PROCESS_RESTART_MARGIN_MICRO_SECONDS = 2000;
constexpr int32_t DFX_TASKWORKER_NUM = 2;
constexpr int32_t RSS_TASKWORKER_NUM = 3;
constexpr const int32_t API10 = 10;
constexpr const int32_t API15 = 15;
constexpr const int32_t API_VERSION_MOD = 100;
constexpr const int32_t U0_USER_ID = 0;
constexpr const int32_t U1_USER_ID = 1;
constexpr const char* ABS_CODE_PATH = "/data/app/el1/bundle/public";
constexpr const char* LOCAL_CODE_PATH = "/data/storage/el1/bundle";
constexpr const char* FILE_SEPARATOR = "/";
constexpr const char* CLASS_NAME = "ohos.app.MainThread";
constexpr const char* FUNC_NAME = "main";
constexpr const char* RENDER_PARAM = "invalidparam";
constexpr const char* COLD_START = "coldStart";
constexpr const char* PERF_CMD = "perfCmd";
constexpr const char* ERROR_INFO_ENHANCE = "errorInfoEnhance";
constexpr const char* MULTI_THREAD = "multiThread";
constexpr const char* DEBUG_CMD = "debugCmd";
constexpr const char* ENTER_SANDBOX = "sandboxApp";
constexpr const char* PERMISSION_INTERNET = "ohos.permission.INTERNET";
constexpr const char* PERMISSION_MANAGE_VPN = "ohos.permission.MANAGE_VPN";
constexpr const char* PERMISSION_ACCESS_BUNDLE_DIR = "ohos.permission.ACCESS_BUNDLE_DIR";
constexpr const char* PERMISSION_EXEC_CLI_TOOL = "ohos.permission.EXEC_CLI_TOOL";
constexpr const char* PERMISSION_EXEC_PUBLIC_CLI_TOOL = "ohos.permission.EXEC_PUBLIC_CLI_TOOL";
constexpr const char* PERMISSION_PROTECT_SCREEN_LOCK_DATA = "ohos.permission.PROTECT_SCREEN_LOCK_DATA";
constexpr const char* PERMISSION_TEMP_JIT_ALLOW = "TEMPJITALLOW";
constexpr const char* TARGET_UID_KEY = "ohos.aafwk.param.targetUid";
constexpr const char* REUSING_WINDOW = "ohos.ability_runtime.reusing_window";
constexpr const char* PROCESS_ISOLATE_ON_START_METADATA_NAME = "ohos.ability.ability.processIsolateOnStart";
constexpr const char* SPECIFED_PROCESS_CALLER_PROCESS = "ohoSpecifiedProcessCallerProcess";
constexpr const int32_t KILL_PROCESS_BY_USER_INTERVAL = 20;
constexpr const int32_t KILL_PROCESS_BY_USER_DELAY_BASE = 500;
constexpr const int64_t PRELOAD_FREEZE_TIMEOUT = 60000;
constexpr size_t MAX_PROCESS_NAME_LENGTH = 64;
constexpr const int32_t DEFAULT_APPFREEZE_KILL_WAIT_TIME = 3500; // 3.5s
constexpr const int32_t BETA_APPFREEZE_KILL_WAIT_TIME = 6000; // 6s
constexpr const int64_t PROCESS_KILL_DELAY_TIME = 600 * 1000; // 600ms
constexpr const int32_t COLLABORATOR_TYPE_RESERVE = 1;
constexpr const int32_t COLLABORATOR_TYPE_OTHERS = 2;

#ifdef WITH_DLP
constexpr const char* DLP_PARAMS_SECURITY_FLAG = "ohos.dlp.params.securityFlag";
#endif // WITH_DLP

constexpr const char* SUPPORT_ISOLATION_MODE = "persist.bms.supportIsolationMode";
constexpr const char* SUPPORT_SERVICE_EXT_MULTI_PROCESS = "component.startup.extension.multiprocess.enable";
constexpr const char* SERVICE_EXT_MULTI_PROCESS_WHITE_LIST = "component.startup.extension.multiprocess.whitelist";
constexpr const char* SCENE_BOARD_BUNDLE_NAME = "com.ohos.sceneboard";
constexpr const char* DEBUG_APP = "debugApp";
constexpr const char* NATIVE_DEBUG = "nativeDebug";
constexpr const char* DEBUG_FROM = "ohos.param.debugFrom";
constexpr const char* SERVICE_EXTENSION = ":ServiceExtension";
constexpr const char* KEEP_ALIVE = ":KeepAlive";
constexpr const char* PARAM_SPECIFIED_PROCESS_FLAG = "ohoSpecifiedProcessFlag";
constexpr const char* TSAN_FLAG_NAME = "tsanEnabled";
constexpr const char* HWASAN_FLAG_NAME = "hwasanEnabled";
constexpr const char* UBSAN_FLAG_NAME = "ubsanEnabled";
constexpr const char* UIEXTENSION_ABILITY_ID = "ability.want.params.uiExtensionAbilityId";
constexpr const char* UIEXTENSION_ROOT_HOST_PID = "ability.want.params.uiExtensionRootHostPid";
constexpr const char* UIEXTENSION_HOST_PID = "ability.want.params.uiExtensionHostPid";
constexpr const char* UIEXTENSION_HOST_UID = "ability.want.params.uiExtensionHostUid";
constexpr const char* UIEXTENSION_HOST_BUNDLENAME = "ability.want.params.uiExtensionHostBundleName";
constexpr const char* UIEXTENSION_BIND_ABILITY_ID = "ability.want.params.uiExtensionBindAbilityId";
constexpr const char* UIEXTENSION_NOTIFY_BIND = "ohos.uiextension.params.notifyProcessBind";
constexpr const char* MEMMGR_PROC_NAME = "memmgrservice";
constexpr const char* ISOLATED_SANDBOX = "isolatedSandbox";
constexpr const char* RENDER_PROCESS_NAME = ":render";
constexpr const char* RENDER_PROCESS_TYPE = "render";
constexpr const char* GPU_PROCESS_NAME = ":gpu";
constexpr const char* GPU_PROCESS_TYPE = "gpu";
constexpr const char* KILL_REASON_USER_REQUEST = "User Request";
constexpr const char* KILL_REASON_LOW_MEMORY = "LowMemoryKill";
constexpr const char* MEMMGR_POOL_MEMORY_PREPARE = "resourceschedule.memmgr.pool.memory.prepare";
constexpr int32_t LOW_MEM_THRESHOLD = 10;
constexpr int64_t LOW_MEM_KILL_COOLDOWN_MS = 10000;

const std::chrono::hours REPORT_INTERVAL{6};
const int32_t REPORT_THRESHOLD = 10;
const std::string TOKEN_ID = "TOKEN_ID";
const int32_t SIGNAL_KILL = 9;
constexpr int32_t USER_SCALE = 200000;
#define ENUM_TO_STRING(s) #s
#define APP_ACCESS_BUNDLE_DIR 0x20
#define APP_OVERLAY_FLAG 0x100

constexpr int32_t MAX_RESTART_COUNT = 3;
constexpr int32_t RESTART_INTERVAL_TIME = 120000;

constexpr ErrCode APPMGR_ERR_OFFSET = ErrCodeOffset(SUBSYS_APPEXECFWK, 0x01);
 // Error code for already exist render.
constexpr ErrCode ERR_ALREADY_EXIST_RENDER = APPMGR_ERR_OFFSET + 100;
 // Error code for reaching render process number limitation.
constexpr ErrCode ERR_REACHING_MAXIMUM_RENDER_PROCESS_LIMITATION = APPMGR_ERR_OFFSET + 101;
constexpr const char* EVENT_KEY_UID = "UID";
constexpr const char* EVENT_KEY_PID = "PID";
constexpr const char* EVENT_KEY_PACKAGE_NAME = "PACKAGE_NAME";
constexpr const char* EVENT_KEY_PROCESS_NAME = "PROCESS_NAME";
constexpr const char* EVENT_KEY_BUNDLE_NAME = "BUNDLE_NAME";
constexpr const char* EVENT_KEY_MESSAGE = "MSG";
constexpr const char* EVENT_KEY_REASON = "REASON";
constexpr const char* EVENT_KEY_FOREGROUND = "FOREGROUND";
constexpr const char* EVENT_KEY_APP_RUNNING_UNIQUE_ID = "APP_RUNNING_UNIQUE_ID";
constexpr const char* EVENT_KEY_VERSIONCODE = "VERSIONCODE";
constexpr const char* EVENT_KEY_VERSIONNAME = "VERSIONNAME";
constexpr const char* EVENT_KEY_CALLING_PID = "CALLING_PID";
constexpr const char* EVENT_KEY_CALLING_PROCESS_NAME = "CALLING_PROCESS_NAME";
constexpr const char* EVENT_KEY_INNER_MSG = "INNER_MSG";
constexpr const char* EVENT_KEY_KILL_ID = "PROCESS_KILL_ID";
constexpr const char* EVENT_KEY_ADJ = "ADJ";
constexpr const char* EVENT_KEY_TIMESTAMP = "TIMESTAMP";
constexpr const char* EVENT_KEY_RSS = "RSS";
constexpr const char* EVENT_KEY_PSS = "PSS";
constexpr const char* EVENT_KEY_PROCESS_STATE = "PROCESS_STATE";
constexpr const char* EVENT_KEY_QUICK_PARAM_FIRST = "EVENT_PARAM_FIRST";
constexpr const char* EVENT_KEY_QUICK_PARAM_SECOND = "EVENT_PARAM_SECOND";
constexpr const char* EVENT_KEY_QUICK_PARAM_THIRD = "EVENT_PARAM_THIRD";
constexpr const char* EVENT_KEY_QUICK_PARAM_FOURTH = "EVENT_PARAM_FOURTH";
constexpr const char* EVENT_KEY_QUICK_PARAM_FIFTH = "EVENT_PARAM_FIFTH";
constexpr const char* EVENT_KEY_QUICK_PARAM_SIXTH = "EVENT_PARAM_SIXTH";
constexpr const char* EVENT_KEY_QUICK_PARAM_SEVENTH = "EVENT_PARAM_SEVENTH";

// Developer mode param
constexpr const char* DEVELOPER_MODE_STATE = "const.security.developermode.state";
constexpr const char* PRODUCT_ASSERT_FAULT_DIALOG_ENABLED = "persisit.sys.abilityms.support_assert_fault_dialog";

// Msg length is less than 48 characters
constexpr const char* EVENT_MESSAGE_TERMINATE_ABILITY_TIMEOUT = "Terminate Ability TimeOut!";
constexpr const char* EVENT_MESSAGE_TERMINATE_APPLICATION_TIMEOUT = "Terminate Application TimeOut!";
constexpr const char* EVENT_MESSAGE_ADD_ABILITY_STAGE_INFO_TIMEOUT = "Add Ability Stage TimeOut!";
constexpr const char* EVENT_MESSAGE_START_SPECIFIED_PROCESS_TIMEOUT = "Start Specified Process Timeout!";
constexpr const char* EVENT_MESSAGE_START_SPECIFIED_ABILITY_TIMEOUT = "Start Specified Ability TimeOut!";
constexpr const char* EVENT_MESSAGE_START_PROCESS_SPECIFIED_ABILITY_TIMEOUT =
    "Start Process Specified Ability TimeOut!";
constexpr const char* EVENT_MESSAGE_DEFAULT = "AppMgrServiceInner HandleTimeOut!";

constexpr const char* SYSTEM_BASIC = "system_basic";
constexpr const char* SYSTEM_CORE = "system_core";
constexpr const char* PROCESS_EXIT_EVENT_TASK = "Send Process Exit Event Task";
constexpr const char* KILL_PROCESS_REASON_PREFIX = "Kill Reason:";
constexpr const char* PRELOAD_APPLIATION_TASK = "PreloadApplicactionTask";
constexpr const char* PRELOAD_EXTENSION_TASK = "PreloadExtensionTask";
constexpr const char* KEY_WATERMARK_BUSINESS_NAME = "com.ohos.param.watermarkBusinessName";
constexpr const char* KEY_IS_WATERMARK_ENABLED = "com.ohos.param.isWatermarkEnabled";
constexpr const char* KILL_SUB_PROCESS_REASON_PREFIX = "Kill SubProcess Reason:";
constexpr const char* MAKE_IMAGE_TIMEOUT_EVENT = "MakeImageTimeout";
constexpr const char* NEED_DESTROY_TEMPLATE = "ohos.ability.runtime.needDestroyTemplate";

constexpr const char* PROC_SELF_TASK_PATH = "/proc/self/task/";
constexpr const char* DLP_INDEX = "ohos.dlp.params.index";

// AppRecovery notify app over limit
constexpr int32_t APPRECOVERY_NOTIFYAPP_OVER_LIMIT_ID = 3041;
constexpr const char* REASON_APPRECOVERY_NOTIFYAPP_OVER_LIMIT = "AppRecoveryNotifyAppOverLimit";

#define CHECKPOINT_IOCTL_KILL_ALL                _IOR(0xE0, 0x4, int)
#define CHECKPOINT_MONITOR_IOCTL_MARK_TEMPLATE   _IOR(0xE0, 0x7, struct HMCheckpointMarkS)
#define CHECKPOINT_MONITOR_IOCTL_UNMARK_TEMPLATE _IOR(0xE0, 0x8, struct HMCheckpointUnMarkS)
#define CHECKPOINT_IOCTL_GET_LAST_ERROR          _IOWR(0xE0, 0xC, struct HmCheckpointErrMsgS)

constexpr int32_t ROOT_UID = 0;
constexpr int32_t FOUNDATION_UID = 5523;
constexpr int32_t QUICKFIX_UID = 5524;
constexpr int32_t DEFAULT_USER_ID = 0;
constexpr int32_t RESOURCE_MANAGER_UID = 1096;
constexpr int32_t FILE_SYSTEM_SERVICE_UID = 7100;

constexpr int32_t BLUETOOTH_GROUPID = 1002;

#ifdef APP_MGR_SERVICE_APPMS
constexpr int32_t NETSYS_SOCKET_GROUPID = 1097;
#endif

constexpr int32_t SHADER_CACHE_GROUPID = 3099;
constexpr int32_t DEFAULT_INVAL_VALUE = -1;
constexpr int32_t DEFAULT_KILL_ID = -1;
constexpr int32_t NO_ABILITY_RECORD_ID = -1;
constexpr int64_t IPC_LATENCY_THREAD_BLOCK = 0;
constexpr int32_t EXIT_REASON_UNKNOWN = 0;
constexpr int32_t PROCESS_START_FAILED_SUB_REASON_UNKNOWN = 0;
constexpr int32_t ATTACH_TIMEOUT_SUB_REASON_TIMEOUT = 0;

constexpr int32_t MAX_SPECIFIED_PROCESS_NAME_LENGTH = 255;

constexpr int32_t NWEB_PRELOAD_DELAY = 10000000;
constexpr uint64_t DEFAULT_DISPLAY_ID = 0;

constexpr const char* APP_INSTANCE_KEY_0 = "app_instance_0";

//listen fd use
constexpr int32_t PIPE_MSG_READ_BUFFER = 1024;
constexpr const char* NATIVESPAWN_STARTED = "startup.service.ctl.nativespawn.pid";

// Max child process number limitation for pc device.
constexpr int32_t PC_MAX_CHILD_PROCESS_NUM = 50;
constexpr int32_t USER100 = 100;
const std::string LARGE_SCREEN = "large_screen";

// runtime language arkts version
const std::string CODE_LANGUAGE_ARKTS_1_2 = "static";
const std::string CODE_LANGUAGE_ARKTS_HYBRID = "hybrid";

constexpr int32_t MAX_EXTENSION_CHILD_PROCESS = 1;
constexpr int32_t MAX_EXTENSION_CHILD_PROCESS_DEV_MODE = 3;

constexpr const char* AGENT_EXTENSION_TYPE = "agent";

// kill resaon
constexpr int32_t PROCESS_KILL_PARAM = 26; // PROCESS_KILL params
constexpr int32_t PROCESS_KILL_EXIT_PARAM = 10; // PROCESS_KILL exit params

constexpr int32_t FORK_ALL_LIVING_BEGIN = 0;
constexpr int32_t FORK_ALL_LIVING_END = 1;

constexpr int32_t CHILD_PROCESS_STATE_ACTIVE = 0;
constexpr int32_t CHILD_PROCESS_STATE_INACTIVE = 1;

constexpr const char* TEMPLATE_MONITOR_PATH = "/proc/checkpoint/monitor";

// Precomputed bundle info flag combinations to avoid repeated runtime OR operations.
constexpr int32_t BUNDLE_INFO_FLAG_WITH_APP_EXT_HAP_PERM =
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_EXTENSION_ABILITY) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_HAP_MODULE) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_REQUESTED_PERMISSION);
constexpr int32_t BUNDLE_INFO_FLAG_CLONE_WITH_APP_HAP_ABILITY_EXT =
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_HAP_MODULE) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_ABILITY) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_EXTENSION_ABILITY);
constexpr int32_t BUNDLE_INFO_FLAG_CLONE_WITH_APP_PERM =
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_REQUESTED_PERMISSION);
constexpr int32_t BUNDLE_INFO_FLAG_WITH_HAP_APP_METADATA =
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_HAP_MODULE) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION) |
    static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_METADATA);

bool IsCjAbility(const std::string& info)
{
    // in cj application, the srcEntry format should be packageName.AbilityClassName.
    std::string pattern = "^([a-zA-Z0-9_]+\\.)+[a-zA-Z0-9_]+$";
    return std::regex_match(info, std::regex(pattern));
}

bool IsCjApplication(const BundleInfo &bundleInfo)
{
    bool findEntryHapModuleInfo = false;
    AppExecFwk::HapModuleInfo entryHapModuleInfo;
    if (!bundleInfo.hapModuleInfos.empty()) {
        for (auto hapModuleInfo : bundleInfo.hapModuleInfos) {
            if (hapModuleInfo.moduleType == AppExecFwk::ModuleType::ENTRY) {
                findEntryHapModuleInfo = true;
                entryHapModuleInfo = hapModuleInfo;
                break;
            }
        }
        if (!findEntryHapModuleInfo) {
            TAG_LOGW(AAFwkTag::APPMGR, "not find hap module");
            entryHapModuleInfo = bundleInfo.hapModuleInfos.back();
        }
        if (entryHapModuleInfo.srcEntrance.length() > 0) {
            return IsCjAbility(entryHapModuleInfo.srcEntrance);
        }
    }
    return false;
}

std::string GetEventName(int32_t eventId)
{
    switch (eventId) {
        case AMSEventHandler::TERMINATE_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::TERMINATE_APPLICATION_TIMEOUT_MSG:
        case AMSEventHandler::ADD_ABILITY_STAGE_INFO_TIMEOUT_MSG:
        case AMSEventHandler::START_PROCESS_SPECIFIED_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_PROCESS_TIMEOUT_MSG:
            return AppExecFwk::AppFreezeType::LIFECYCLE_TIMEOUT;
        default:
            return AppExecFwk::AppFreezeType::LIFECYCLE_HALF_TIMEOUT;
    }
}

std::pair<int, std::string> GetEventTypeAndMsg(int32_t eventId)
{
    std::pair<int, std::string> result{AppExecFwk::AppfreezeManager::TypeAttribute::NORMAL_TIMEOUT, ""};
    switch (eventId) {
        case AMSEventHandler::TERMINATE_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::TERMINATE_ABILITY_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_TERMINATE_ABILITY_TIMEOUT;
            break;
        case AMSEventHandler::TERMINATE_APPLICATION_TIMEOUT_MSG:
        case AMSEventHandler::TERMINATE_APPLICATION_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_TERMINATE_APPLICATION_TIMEOUT;
            break;
        case AMSEventHandler::ADD_ABILITY_STAGE_INFO_TIMEOUT_MSG:
        case AMSEventHandler::ADD_ABILITY_STAGE_INFO_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_ADD_ABILITY_STAGE_INFO_TIMEOUT;
            result.first = AppExecFwk::AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT;
            break;
        case AMSEventHandler::START_PROCESS_SPECIFIED_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::START_PROCESS_SPECIFIED_ABILITY_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_START_PROCESS_SPECIFIED_ABILITY_TIMEOUT;
            result.first = AppExecFwk::AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT;
            break;
        case AMSEventHandler::START_SPECIFIED_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_ABILITY_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_START_SPECIFIED_ABILITY_TIMEOUT;
            result.first = AppExecFwk::AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT;
            break;
        case AMSEventHandler::START_SPECIFIED_PROCESS_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_PROCESS_HALF_TIMEOUT_MSG:
            result.second = EVENT_MESSAGE_START_SPECIFIED_PROCESS_TIMEOUT;
            result.first = AppExecFwk::AppfreezeManager::TypeAttribute::CRITICAL_TIMEOUT;
            break;
        default:
            result.second = EVENT_MESSAGE_DEFAULT;
            break;
    }
    return result;
}
}  // namespace

std::atomic<int32_t> AppMgrServiceInner::memoryPoolValue_{0};
std::atomic<int64_t> AppMgrServiceInner::lastLowMemKillTimeMs_{0};

using OHOS::AppExecFwk::Constants::PERMISSION_GRANTED;
using OHOS::AppExecFwk::Constants::PERMISSION_NOT_GRANTED;

AppMgrServiceInner::AppMgrServiceInner()
    : remoteClientManager_(std::make_shared<RemoteClientManager>()),
      appRunningManager_(std::make_shared<AppRunningManager>()),
      appDebugManager_(std::make_shared<AppDebugManager>()),
      appRunningStatusModule_(std::make_shared<AbilityRuntime::AppRunningStatusModule>()),
      securityModeManager_(std::make_shared<AdvancedSecurityModeManager>()),
      appPreloader_(std::make_shared<AppPreloader>(remoteClientManager_)),
      multiUserConfigurationMgr_(std::make_shared<MultiUserConfigurationMgr>())
{
    appQueryHelper_.Init(appRunningManager_, remoteClientManager_,
        multiUserConfigurationMgr_, appPreloader_);
}

void AppMgrServiceInner::Init()
{
    appQueryHelper_.SetRemoveRenderRecordCallback(
        [this](const std::shared_ptr<AppRunningRecord> &hostRecord, int32_t renderPid) {
            RemoveRenderRecordNoAttach(hostRecord, renderPid);
        });
    InitGlobalConfiguration();
    AddWatchParameter();
    supportIsolationMode_ = OHOS::system::GetParameter(SUPPORT_ISOLATION_MODE, "false");
    supportServiceExtMultiProcess_ = OHOS::system::GetParameter(SUPPORT_SERVICE_EXT_MULTI_PROCESS, "false");
    ParseServiceExtMultiProcessWhiteList();
    DelayedSingleton<AppStateObserverManager>::GetInstance()->Init();
    DelayedSingleton<RenderStateObserverManager>::GetInstance()->Init();
    DelayedSingleton<ChildProcessStateObserverManager>::GetInstance()->Init();
    dfxTaskHandler_ = AAFwk::TaskHandlerWrap::CreateConcurrentQueueHandler(
        "dfx_freeze_task_queue", DFX_TASKWORKER_NUM, AAFwk::TaskQoS::USER_INITIATED);
    dfxTaskHandler_->SetPrintTaskLog(true);
    rssTaskHandler_ = AAFwk::TaskHandlerWrap::CreateConcurrentQueueHandler(
        "rss_report_task_queue", RSS_TASKWORKER_NUM, AAFwk::TaskQoS::USER_INITIATED);
    rssTaskHandler_->SetPrintTaskLog(true);
    willKillPidsNum_ = 0;
    if (securityModeManager_) {
        securityModeManager_->Init();
    }
    ffrt::submit([pThis = shared_from_this()]() {
        pThis->nwebPreloadSet_ = AAFwk::ResSchedUtil::GetInstance().GetNWebPreloadSet();
        }, ffrt::task_attr().delay(NWEB_PRELOAD_DELAY)
        .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
    AppNativeSpawnManager::GetInstance().InitNativeSpawnMsgPipe(appRunningManager_);
    AppHybridSpawnManager::GetInstance().InitHybridSpawnMsgPipe(weak_from_this());
    AppPidFdManager::GetInstance().Init(weak_from_this(), taskHandler_);
    SubscribeUserEvent();
#ifdef ABILITY_CLOUD_PUSH_ENABLE
    ffrt::submit([]() {
        AAFwk::AbilityCloudPushManager::GetInstance().InitParam();
        AAFwk::AbilityCloudPushManager::GetInstance().SubscribeEvent();
    }, ffrt::task_attr().name("InitAbilityCloudPushTask")
        .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
#endif
}

AppMgrServiceInner::~AppMgrServiceInner()
{}

void AppMgrServiceInner::StartSpecifiedProcess(const AAFwk::Want &want, const AppExecFwk::AbilityInfo &abilityInfo,
    int32_t requestId, const std::string &customProcess)
{
    TAG_LOGI(AAFwkTag::APPMGR, "StartSpecifiedProcess, requestId = %{public}d, customProcess = %{public}s", requestId,
        customProcess.c_str());
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "call.");
    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo.applicationInfo);

    int32_t appIndex = 0;
    if (want.HasParameter(DLP_INDEX)) {
        int32_t defaultAppIndex = 0;
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
        appIndex = want.GetIntParam(DLP_INDEX, defaultAppIndex);
    } else {
        appIndex = abilityInfo.appIndex;
    }
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
        return;
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return;
    }

    std::string processName;
    auto abilityInfoPtr = std::make_shared<AbilityInfo>(abilityInfo);
    MakeProcessName(abilityInfoPtr, appInfo, hapModuleInfo, appIndex, "", processName);
    TAG_LOGD(AAFwkTag::APPMGR, "processName = %{public}s", processName.c_str());
    auto instanceKey = want.GetStringParam(Want::APP_INSTANCE_KEY);
    std::lock_guard guard(exitMasterProcessRoleLock_);
    auto masterAppRecord = appRunningManager_->FindMasterProcessAppRunningRecord(appInfo->name, abilityInfo,
        appInfo->uid);
    std::string customProcessFlag = "";
    if (masterAppRecord == nullptr) {
        if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo.extensionAbilityType)) {
            customProcessFlag = customProcess;
        } else {
            customProcessFlag = abilityInfo.process;
        }
        masterAppRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name, processName, appInfo->uid,
            bundleInfo, "", nullptr, instanceKey, customProcessFlag);
        if(masterAppRecord != nullptr){
            masterAppRecord->SetMasterProcess(true);
        }
    }
    if (masterAppRecord != nullptr) {
        TAG_LOGI(AAFwkTag::APPMGR, "master process exists: %{public}s.", masterAppRecord->GetProcessName().c_str());
        masterAppRecord->SetScheduleNewProcessRequestState(requestId, want, hapModuleInfo.moduleName);
        auto moduleRecord = masterAppRecord->GetModuleRecordByModuleName(appInfo->bundleName, hapModuleInfo.moduleName);
        if (!moduleRecord) {
            TAG_LOGI(AAFwkTag::APPMGR, "module record is nullptr, add modules");
            std::vector<HapModuleInfo> hapModules = { hapModuleInfo };
            masterAppRecord->AddModules(appInfo, hapModules);
            if (masterAppRecord->GetApplicationClient() != nullptr) {
                masterAppRecord->AddAbilityStageBySpecifiedProcess(appInfo->bundleName);
            }
            return;
        }
        TAG_LOGD(AAFwkTag::APPMGR, "schedule new process request.");
        masterAppRecord->ScheduleNewProcessRequest(want, hapModuleInfo.moduleName);
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "main process do not exists.");
    std::shared_ptr<AppRunningRecord> appRecord = nullptr;
    if (abilityInfo.type == AppExecFwk::AbilityType::PAGE) {
        appRecord = !AAFwk::AppUtils::GetInstance().InOnNewProcessEnableList(bundleInfo.name) ? nullptr :
            appRunningManager_->CheckAppRunningRecordForSpecifiedProcess(appInfo->uid, instanceKey, customProcessFlag);
    }
    if (appRecord != nullptr) {
        TAG_LOGI(AAFwkTag::APPMGR, "starting process [%{public}s]", processName.c_str());
        AbilityRuntime::LoadParam loadParam;
        loadParam.instanceKey = instanceKey;
        auto newAppRecord = CreateAppRunningRecord(std::make_shared<AbilityRuntime::LoadParam>(loadParam),
            appInfo, std::make_shared<AbilityInfo>(abilityInfo), processName, bundleInfo, hapModuleInfo,
            std::make_shared<AAFwk::Want>(want), false);
        if (newAppRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "create new appRecord failed");
            return;
        }
        newAppRecord->SetMasterProcess(true);
        newAppRecord->SetScheduleNewProcessRequestState(requestId, want, hapModuleInfo.moduleName);
        bool appExistFlag = appRunningManager_->IsAppExist(bundleInfo.applicationInfo.accessTokenId);
        auto ret = StartProcess(abilityInfo.applicationName, processName, 0, newAppRecord,
            appInfo->uid, bundleInfo, appInfo->bundleName, 0, appExistFlag);
        TAG_LOGI(AAFwkTag::APPMGR, "start process ret %{public}d, schedule new process request", ret);
        return;
    }
    if (startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnNewProcessRequestResponse("", GetUserIdByUid(appInfo->uid), requestId);
    }
}

int32_t AppMgrServiceInner::PreloadApplicationByPhase(const std::string &bundleName, int32_t userId, int32_t appIndex,
    AppExecFwk::PreloadPhase preloadPhase)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "PreloadApplicationByPhase bundleName:%{public}s, userId:%{public}d, \
    appIndex:%{public}d, preloadPhase:%{public}d", bundleName.c_str(), userId, appIndex,
        static_cast<int32_t>(preloadPhase));
    if (!AAFwk::AppUtils::GetInstance().IsPreloadApplicationEnabled()) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "preload application not supported");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    Want want;
    want.SetBundle(bundleName);
    return PreloadApplication(want, userId, appIndex, AppExecFwk::PreloadMode::PRELOAD_BY_PHASE, preloadPhase);
}

int32_t AppMgrServiceInner::PreloadApplication(const std::string &bundleName, int32_t userId,
    AppExecFwk::PreloadMode preloadMode, int32_t appIndex)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    if (!AAFwk::PermissionVerification::GetInstance()->VerifyPreloadApplicationPermission()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verify fail");
        return ERR_PERMISSION_DENIED;
    }
    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    }
    if (!(appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
        AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
        AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(appIndex))) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid appIndex for preload: %{public}d", appIndex);
        return ERR_INVALID_VALUE;
    }
    Want want;
    want.SetBundle(bundleName);
    return PreloadApplication(want, userId, appIndex, preloadMode, AppExecFwk::PreloadPhase::UNSPECIFIED);
}

int32_t AppMgrServiceInner::PreloadApplication(const AAFwk::Want &want, int32_t userId, int32_t appIndex,
    AppExecFwk::PreloadMode preloadMode, AppExecFwk::PreloadPhase preloadPhase, bool needMakeImage,
    sptr<IImageErrorHandler> errorHandler)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::string bundleName = want.GetBundle();
    std::string abilityName = want.GetElement().GetAbilityName();
    TAG_LOGI(AAFwkTag::APPMGR, "PreloadApplication %{public}s#%{public}d userId:%{public}d \
        preloadMode:%{public}d preloadPhase:%{public}d", bundleName.c_str(), appIndex, userId,
        static_cast<int32_t>(preloadMode), static_cast<int32_t>(preloadPhase));

    if (!appPreloader_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appPreloader");
        return ERR_INVALID_VALUE;
    }
    if (userId == DEFAULT_INVAL_VALUE) {
        userId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
        if (userId == U0_USER_ID || userId == U1_USER_ID) {
            userId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(userId)) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    bool skipPreCheck = (preloadMode == AppExecFwk::PreloadMode::PRESS_DOWN) ?
        IsImageMakeSuccess(bundleName, abilityName, userId, appIndex) : false;
    if (!skipPreCheck && !appPreloader_->PreCheck(bundleName, preloadMode)) {
        TAG_LOGI(AAFwkTag::APPMGR, "bundleName: %{public}s preload preCheck:unallow", bundleName.c_str());
        return AAFwk::ERR_NOT_ALLOW_PRELOAD_BY_RSS;
    }

    PreloadRequest request;
    request.preloadMode = preloadMode;
    request.preloadPhase = preloadPhase;
    request.needMakeImage = needMakeImage;
    request.abilityName = abilityName;
    // Check if need to destroy template process after image creation
    if (want.HasParameter(NEED_DESTROY_TEMPLATE)) {
        request.needDestroyTemplate = want.GetBoolParam(NEED_DESTROY_TEMPLATE, false);
        const_cast<Want&>(want).RemoveParam(NEED_DESTROY_TEMPLATE);
        TAG_LOGI(AAFwkTag::APPMGR, "needDestroyTemplate: %{public}d", request.needDestroyTemplate);
    }
    int32_t ret {0};
    if (abilityName.empty()) {
        ret = appPreloader_->GeneratePreloadRequest(bundleName, userId, appIndex, request);
    } else {
        ret = appPreloader_->GeneratePreloadExtensionRequest(want, userId, appIndex, request);
    }
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "generatePreloadRequest fail, ret:%{public}d", ret);
        return ret;
    }
    if (needMakeImage) {
        if (request.abilityInfo == nullptr) {
            return ERR_INVALID_VALUE;
        }
        if (request.abilityInfo->isolationProcess) {
            TAG_LOGE(AAFwkTag::APPMGR, "not support isolationProcess");
            return ERR_INVALID_VALUE;
        }
        if (AAFwk::UIExtensionWrapper::IsUIExtension(request.abilityInfo->extensionAbilityType)) {
            switch (request.extensionProcessMode) {
                case ExtensionProcessMode::UNDEFINED:
                case ExtensionProcessMode::BUNDLE:
                    break;
                case ExtensionProcessMode::TYPE:
                    request.abilityInfo->process = bundleName + ":" + abilityName;
                    break;
                default:
                    TAG_LOGE(AAFwkTag::APPMGR, "UIExtension only supports BUNDLE/TYPE mode for image creation");
                    return ERR_INVALID_VALUE;
            }
        }
        request.imageName = abilityName.empty() ? bundleName : (bundleName + ":" + abilityName);
        auto imageInfoId = PreAddImageInfo(bundleName, userId, appIndex, errorHandler, request);
        auto timeoutTask = [innerServiceWeak = weak_from_this(), bundleName, abilityName, userId, appIndex] () {
            TAG_LOGE(AAFwkTag::APPMGR, "make image time out");
            auto innerService = innerServiceWeak.lock();
            CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
            innerService->HandleMakeImageTimeout(bundleName, abilityName, userId, appIndex);
        };
        std::string taskName = std::string(MAKE_IMAGE_TIMEOUT_EVENT) + std::to_string(imageInfoId);
        TAG_LOGI(AAFwkTag::APPMGR, "submit task:%{public}s", taskName.c_str());
        AAFwk::TaskHandlerWrap::GetFfrtHandler()->SubmitTask(timeoutTask, taskName, 120000);
    }
    SetPreloadDebugApp(request.want, request.appInfo);
    auto task = [innerServiceWeak = weak_from_this(), request] () {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->HandlePreloadApplication(request);
    };
    if (!taskHandler_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null taskHandler_");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "submit task, bundleName:%{public}s, userId:%{public}d",
        bundleName.c_str(), userId);
    taskHandler_->SubmitTask(task, AAFwk::TaskAttribute{
        .taskName_ = PRELOAD_APPLIATION_TASK,
        .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
    });
    return ERR_OK;
}

int32_t AppMgrServiceInner::GetValidUserId(int32_t userId)
{
    if (userId == DEFAULT_INVAL_VALUE) {
        userId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
        if (userId == U0_USER_ID || userId == U1_USER_ID) {
            userId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "userId:%{public}d", userId);
    return userId;
}

int32_t AppMgrServiceInner::NotifyImageOperationFailed(sptr<IImageErrorHandler> errorHandler, ImageError errorCode)
{
    if (errorHandler == nullptr) {
        return -1;
    }
    errorHandler->OnError(static_cast<int32_t>(errorCode));
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyMakeImageFailed(int32_t uid,
    sptr<IImageErrorHandler> errorHandler, ImageError errorCode)
{
    if (uid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "NotifyMakeImageFailed invalid uid:%{public}d", uid);
    } else {
        if (errorCode != ImageError::ERR_FORKALL_BUSY && errorCode != ImageError::ERR_FORKALL_FAILED) {
            SaveHyperSnapError(uid, HyperSnapErrorType::CREATE_SNAPSHOT, ConvertImageErrorToHyperSnapCode(errorCode));
        }
    }

    if (errorHandler == nullptr) {
        return -1;
    }

    errorHandler->OnError(static_cast<int32_t>(errorCode));
    return ERR_OK;
}

void AppMgrServiceInner::MakeImage(const AAFwk::Want &want, int32_t userId,
    AppExecFwk::PreloadMode preloadMode, int32_t appIndex, sptr<IImageErrorHandler> errorHandler)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto ret = MakeImageInner(want, userId, preloadMode, appIndex, errorHandler);
    if (ret != ImageError::ERR_OK) {
        auto bundleMgrHelper = remoteClientManager_ ? remoteClientManager_->GetBundleManagerHelper() : nullptr;
        int32_t uid = -1;
        if (bundleMgrHelper != nullptr) {
            uid = IN_PROCESS_CALL(bundleMgrHelper->GetUidByBundleName(
                want.GetBundle(), GetValidUserId(userId), appIndex));
        } else {
            TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        }
        NotifyMakeImageFailed(uid, errorHandler, ret);
    }
}

ImageError AppMgrServiceInner::MakeImageInner(const AAFwk::Want &want, int32_t userId,
    AppExecFwk::PreloadMode preloadMode, int32_t appIndex, sptr<IImageErrorHandler> errorHandler)
{
    std::string bundleName = want.GetBundle();
    std::string abilityName = want.GetElement().GetAbilityName();
    TAG_LOGI(AAFwkTag::APPMGR, "make image, bundleName:%{public}s, abilityName:%{public}s, userId:%{public}d, appIndex:%{public}d",
        bundleName.c_str(), abilityName.c_str(), userId, appIndex);
    if (preloadMode != PreloadMode::PRELOAD_MODULE) {
        TAG_LOGE(AAFwkTag::APPMGR, "only support preloadModule");
        return ImageError::ERR_INVALID_PRELOAD_TYPE;
    }
    if (appIndex == -1) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    }
    if (appIndex != 0 && appIndex != AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        TAG_LOGE(AAFwkTag::APPMGR, "not support appIndex yet");
        return ImageError::ERR_INNER;
    }
    userId = GetValidUserId(userId);
    // Check image existence: if abilityName is empty, it's a general image
    if (IsImageInfoExist(bundleName, abilityName, userId, appIndex)) {
        TAG_LOGE(AAFwkTag::APPMGR, "image exist");
        return ImageError::ERR_IMAGE_INFO_EXIST;
    }
    if (PreloadApplication(want, userId, appIndex, preloadMode, AppExecFwk::PreloadPhase::UNSPECIFIED,
        true, errorHandler) != ERR_OK) {
        return ImageError::ERR_PRELOAD_FAILED;
    }
    return ImageError::ERR_OK;
}

void AppMgrServiceInner::DestroyImage(uint64_t checkpointId, sptr<IImageErrorHandler> errorHandler)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "destroy image, checkpointId:%{public}" PRIu64"", checkpointId);
    auto ret = DestroyImageByCheckpointId(checkpointId);
    if (ret != ImageError::ERR_OK) {
        NotifyImageOperationFailed(errorHandler, ret);
    }
}

ImageError AppMgrServiceInner::DestroyImageByCheckpointId(uint64_t checkpointId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::lock_guard guard(imageSerialLock_);
    auto imageInfo = GetImageInfoByCheckPointId(checkpointId);
    if (imageInfo == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "image not exist");
        //There must be no return;
    }
    RemoveImageInfoByCheckpointId(checkpointId);
    auto ret = KillImageProcess(checkpointId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill process failed");
        return ImageError::ERR_KILL_IMAGE_PROCESS_FAILED;
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnImageProcessStateChanged(
        imageInfo, ImageProcessState::IMAGE_PROCESS_TERMINATED);
    return ImageError::ERR_OK;
}

ImageError AppMgrServiceInner::DestroyImageForUninstallOrUpgrade(int32_t uid)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "destroy image, uid:%{public}d", uid);
    auto imageInfoList = GetImageInfosByUid(uid);
    for (auto& imageInfo: imageInfoList) {
        DestroyImageByImageInfo(imageInfo);
    }
    return ImageError::ERR_OK;
}

ImageError AppMgrServiceInner::DestroyImageByImageInfo(std::shared_ptr<ForkImageInfo> imageInfo)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::lock_guard guard(imageSerialLock_);
    if (imageInfo == nullptr) {
        return ImageError::ERR_IMAGE_INFO_NOT_EXIST;
    }
    auto imagePid = imageInfo->imagePid;
    auto appRecord = imageInfo->baseAppRecord;
    if (imagePid < 0 || appRecord == nullptr) {
        return ImageError::ERR_IMAGE_INFO_NOT_READY;
    }
    RemoveImageDeathRecipient(imageInfo);
    RemoveImageInfo(appRecord);
    auto ret = KillImageProcess(imageInfo->checkpointId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill process failed");
        return ImageError::ERR_KILL_IMAGE_PROCESS_FAILED;
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnImageProcessStateChanged(
        imageInfo, ImageProcessState::IMAGE_PROCESS_TERMINATED);
    return ImageError::ERR_OK;
}

ImageError AppMgrServiceInner::DestroyImageForFault(const std::shared_ptr<AppRunningRecord> appRecord)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::lock_guard guard(imageSerialLock_);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appRecord");
        return ImageError::ERR_INNER;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "%{public}s %{public}s[%{public}s]_%{public}d_%{public}d",
        __func__, appRecord->GetBundleName().c_str(), appRecord->GetPreloadAbilityName().c_str(),
        appRecord->GetUserId(), appRecord->GetAppIndex());
    auto imageInfo = GetImageInfo(appRecord);
    if (imageInfo == nullptr) {
        return ImageError::ERR_IMAGE_INFO_NOT_EXIST;
    }
    auto imagePid = imageInfo->imagePid;
    auto baseAppRecord = imageInfo->baseAppRecord;
    if (imagePid < 0 || baseAppRecord == nullptr) {
        return ImageError::ERR_IMAGE_INFO_NOT_READY;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "destroy image, bundleName:%{public}s imagePid:%{public}d",
        appRecord->GetBundleName().c_str(), imagePid);
    RemoveImageInfo(appRecord);
    auto ret = KillImageProcess(imageInfo->checkpointId);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill process failed");
        return ImageError::ERR_KILL_IMAGE_PROCESS_FAILED;
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnImageProcessStateChanged(
        imageInfo, ImageProcessState::IMAGE_PROCESS_TERMINATED);
    return ImageError::ERR_OK;
}

#define CHECKPOINT_NAME_LEN 256
constexpr int32_t CHECKPOINT_MONITOR_APP_TYPE = 1;
constexpr int32_t CHECKPOINT_DEBUG_APP_TYPE_FLAG = 0x100;

struct HMCheckpointMarkS {
    int32_t pid = -1;
    int32_t type = CHECKPOINT_MONITOR_APP_TYPE;
    char name[CHECKPOINT_NAME_LEN];
};

struct HMCheckpointUnMarkS {
    int32_t pid = -1;
};

#define CHECKPOINT_ERRMSG_MSG_LEN 256

enum CheckpointErrorType : int32_t {
    CHECKPOINT_ERR_NOERROR = 0,
    CHECKPOINT_ERR_BINDER,
    CHECKPOINT_ERR_FS,
    CHECKPOINT_ERR_NETWORK,
    CHECKPOINT_ERR_DRIVER,
    CHECKPOINT_ERR_PROCESS,
    CHECKPOINT_ERR_UNKNOWN,
    CHECKPOINT_ERR_MAX
};

struct HmCheckpointErrMsgS {
    pid_t pid;
    int32_t type;
    char checkpointName[CHECKPOINT_NAME_LEN];
    uint32_t errNo;
    char msg[CHECKPOINT_ERRMSG_MSG_LEN];
};

int32_t AppMgrServiceInner::KillImageProcess(uint64_t checkpointId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (checkpointId == 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid checkpointId");
        return -1;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "checkpointId=%{public}" PRIu64"", checkpointId);
    std::string path = "/proc/checkpoint/checkpoint";
    int32_t fd = open(path.c_str(), O_RDWR);
    if (fd < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "open error, %{public}s", strerror(errno));
        return -1;
    }
    FdGuard fdGuard(fd);
    TAG_LOGI(AAFwkTag::APPMGR, "ioctl, %{public}d", fd);
    int32_t err = ioctl(fd, CHECKPOINT_IOCTL_KILL_ALL, &checkpointId);
    if (err < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "ioctl error, %{public}s", strerror(errno));
        return -1;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "end");
    return ERR_OK;
}

int32_t AppMgrServiceInner::HandlePreTemplateProcessDeepFrozen(int32_t pid)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "HandlePreTemplateProcessDeepFrozen, pid:%{public}d", pid);
    if (pid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid");
        return ERR_INVALID_VALUE;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        return ERR_INVALID_VALUE;
    }
    appRecord->PreTemplateProcessDeepFrozen();
    return ERR_OK;
}

void AppMgrServiceInner::HandleNotifyTemplateProcessReadyDone(int32_t pid)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "HandleNotifyTemplateProcessReadyDone, pid:%{public}d", pid);
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord is nullptr");
        return;
    }
    if (appRecord->GetImageProcessType() != ImageProcessType::TEMPLATE) {
        TAG_LOGE(AAFwkTag::APPMGR, "not template process, skip report");
        return;
    }
    int32_t uid = appRecord->GetUid();
    std::string bundleName = appRecord->GetBundleName();
    AAFwk::ResSchedUtil::GetInstance().ReportTemplateProcessReadyToRSS(pid, uid, bundleName);
}

int32_t AppMgrServiceInner::HandleForkAll(int32_t pid)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "HandleForkAll call, pid:%{public}d", pid);
    auto appRecord = GetAppRunningRecordByPid(pid);
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, -1);
    auto ret = HandleForkAllInner(appRecord, pid);
    if (ret != ImageError::ERR_OK) {
        HandleMakeImageFailed(appRecord, ret);
        return -1;
    }
    return ERR_OK;
}

ImageError AppMgrServiceInner::HandleForkAllInner(std::shared_ptr<AppRunningRecord> appRecord, int32_t pid)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::lock_guard guard(imageSerialLock_);
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, ImageError::ERR_INNER);
    if (appRecord->GetMakeImageState() != MakeImageState::MAKE_PRELOAD_FINISH || !IsImageInfoExist(appRecord)) {
        TAG_LOGE(AAFwkTag::APPMGR, "template has been used");
        return ImageError::ERR_TEMPLATE_HAS_BEEN_USED;
    }
    auto imageInfo = GetImageInfo(appRecord);
    CHECK_POINTER_AND_RETURN_VALUE(imageInfo, ImageError::ERR_INNER);
    auto appScheduler = appRecord->GetApplicationClient();
    CHECK_POINTER_AND_RETURN_VALUE(appScheduler, ImageError::ERR_INNER);
    auto object = appScheduler->AsObject();
    if (!object || !object->AddRefreshRecipient(imageInfo->appRefreshRecipient)) {
        TAG_LOGE(AAFwkTag::APPMGR, "add RefreshRecipient for %{public}s fail", appRecord->GetProcessName().c_str());
        return ImageError::ERR_INNER;
    }
    int32_t imagePid = -1;
    uint64_t checkpointId = 0;
    auto startMsg = appRecord->GetStartMsg();
    startMsg.code = static_cast<int32_t>(MSG_SPAWN_IMAGE_PROCESS);
    startMsg.templatePid = pid;
    startMsg.flags |= (START_FLAG_BASE << AppFlagsIndex::APP_FLAGS_SPAWN_IMAGE_PROCESS);
    startMsg.imageName = imageInfo->imageName;
    auto spawnClient = remoteClientManager_->GetSpawnClient();
    if (spawnClient == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawn client null");
        return ImageError::ERR_INNER;
    }
    auto errCode = spawnClient->StartImageProcess(startMsg, imagePid, checkpointId);
    TAG_LOGI(AAFwkTag::APPMGR, "forkall after preload, name:%{public}s, errCode:%{public}d,"
        " pid:%{public}d, imagePid:%{public}d", appRecord->GetProcessName().c_str(), errCode, pid, imagePid);
    if (errCode != ERR_OK || imagePid <= 0) {
        auto imageError = GetCheckpointRestoreError(pid, imageInfo->imageName);
        SaveHyperSnapError(appRecord->GetUid(), HyperSnapErrorType::CREATE_SNAPSHOT, 
            ConvertImageErrorToHyperSnapCode(imageError));

        if (errCode == EBUSY) {
            return ImageError::ERR_FORKALL_BUSY;
        } else {
            return ImageError::ERR_FORKALL_FAILED;
        }  
    }
    appRecord->SetMakeImageState(MakeImageState::MAKE_IMAGE_FINISH);
    UpdateImageInfo(imagePid, checkpointId, appRecord);

    ClearHyperSnapError(appRecord->GetUid(), HyperSnapErrorType::CREATE_SNAPSHOT);

    std::string taskName = std::string(MAKE_IMAGE_TIMEOUT_EVENT) + std::to_string(imageInfo->imageInfoId);
    TAG_LOGI(AAFwkTag::APPMGR, "cancel task:%{public}s", taskName.c_str());
    AAFwk::TaskHandlerWrap::GetFfrtHandler()->CancelTask(taskName);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnImageProcessStateChanged(
        imageInfo, ImageProcessState::IMAGE_PROCESS_CREATE);

    // Check if need to destroy template process after image creation
    if (imageInfo->needDestroyTemplate) {
        TAG_LOGI(AAFwkTag::APPMGR, "Destroying template process after image creation, templatePid:%{public}d",
            imageInfo->templatePid);
        auto appRecord = GetAppRunningRecordByPid(pid);
        if (appRecord) {
            appRecord->SetKilling();
        }
        int32_t ret = KillProcessByPid(imageInfo->templatePid, "Destroy template after image creation");
        if (ret != ERR_OK) {
            TAG_LOGW(AAFwkTag::APPMGR, "Failed to destroy template process, ret:%{public}d", ret);
        } else {
            TAG_LOGI(AAFwkTag::APPMGR, "Successfully destroyed template process");
        }
    }

    return ImageError::ERR_OK;
}

void AppMgrServiceInner::HandleMakeImageTimeout(const std::string& bundleName, const std::string& abilityName,
    int32_t userId, int32_t appIndex)
{
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ null");
        return;
    }
    auto task = [weakService = weak_from_this(), bundleName, abilityName, userId, appIndex]() {
        auto innerService = weakService.lock();
        if (innerService) {
            innerService->HandleMakeImageFailed(bundleName, abilityName, userId, appIndex, ImageError::ERR_TIMEOUT);
        }
    };
    taskHandler_->SubmitTask(task, AAFwk::TaskAttribute{
        .taskName_ = "HandleMakeImageFailedTask",
        .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
    });
}

void AppMgrServiceInner::CheckMakeImageState(std::shared_ptr<AppRunningRecord> appRecord, ImageError error)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appInfo null");
    if (appRecord->GetMakeImageState() > MakeImageState::NONE &&
        appRecord->GetMakeImageState() < MakeImageState::MAKE_IMAGE_FINISH) {
        HandleMakeImageFailed(appRecord, error);
    }
    appRecord->SetMakeImageState(MakeImageState::NONE);
}

void AppMgrServiceInner::HandleMakeImageFailed(std::shared_ptr<AppRunningRecord> appRecord, ImageError error)
{
    if (appRecord == nullptr) {
        return;
    }
    HandleMakeImageFailed(appRecord->GetBundleName(), appRecord->GetPreloadAbilityName(),
        appRecord->GetUserId(), appRecord->GetAppIndex(), error);
}

void AppMgrServiceInner::HandleMakeImageFailed(const std::string& bundleName, const std::string& abilityName,
    int32_t userId, int32_t appIndex, ImageError err)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "HandleMakeImageFailed, bundleName:%{public}s, abilityName:%{public}s, err:%{public}d",
        bundleName.c_str(), abilityName.c_str(), static_cast<int32_t>(err));
    auto imageInfo = GetImageInfo(bundleName, abilityName, userId, appIndex);
    if (imageInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null imageInfo");
        return;
    }
    if (imageInfo->imagePid > 0) {
        TAG_LOGI(AAFwkTag::APPMGR, "already success");
        return;
    }
    if (err != ImageError::ERR_TIMEOUT) {
        std::string taskName = std::string(MAKE_IMAGE_TIMEOUT_EVENT) + std::to_string(imageInfo->imageInfoId);
        TAG_LOGI(AAFwkTag::APPMGR, "cancel task:%{public}s", taskName.c_str());
        AAFwk::TaskHandlerWrap::GetFfrtHandler()->CancelTask(taskName);
    }
    UnMarkTemplateProcess(imageInfo->templatePid);
    RemoveImageInfo(bundleName, abilityName, userId, appIndex);
    NotifyMakeImageFailed(imageInfo->bundleInfo.uid, imageInfo->errorHandler, err);
    auto appRecord = GetAppRunningRecordByPid(imageInfo->templatePid);
    if (appRecord != nullptr) {
        appRecord->SetMakeImageState(MakeImageState::NONE);
    }
}

int32_t AppMgrServiceInner::PreAddImageInfo(const std::string& bundleName, int32_t userId, int32_t appIndex,
    sptr<IImageErrorHandler> errorHandler, const PreloadRequest& preloadRequest)
{
    // For general image, abilityName in request should be empty
    // For ability-specific image, use the abilityName from want
    MakeImageRequest request {
        .bundleName = bundleName,
        .abilityName = preloadRequest.abilityName,
        .userId = userId,
        .appCloneIndex = appIndex,
        .preloadMode = preloadRequest.preloadMode
    };
    auto imageInfo = std::make_shared<ForkImageInfo>();
    imageInfo->abilityInfo = preloadRequest.abilityInfo;
    imageInfo->bundleInfo = preloadRequest.bundleInfo;
    imageInfo->hapModuleInfo = preloadRequest.hapModuleInfo;
    imageInfo->want = preloadRequest.want;
    imageInfo->errorHandler = errorHandler;
    imageInfo->imageName = preloadRequest.imageName;
    imageInfo->abilityName = preloadRequest.abilityName;
    imageInfo->needDestroyTemplate = preloadRequest.needDestroyTemplate;

    sptr<AppRefreshRecipient> appRefreshRecipient = sptr<AppRefreshRecipient>::MakeSptr();
    if (appRefreshRecipient) {
        appRefreshRecipient->SetTaskHandler(taskHandler_);
        appRefreshRecipient->SetAppMgrServiceInner(shared_from_this());
    }
    imageInfo->appRefreshRecipient = appRefreshRecipient;
    std::lock_guard guard(imageInfoLock_);
    TAG_LOGI(AAFwkTag::APPMGR, "add image info, b_n:%{public}s, a_n:%{public}s, u:%{public}d, a:%{public}d, size:%{public}zu",
        bundleName.c_str(), preloadRequest.abilityName.c_str(), userId, appIndex, imageInfoMap_.size());
    imageInfoMap_.emplace(request, imageInfo);
    return imageInfo->imageInfoId;
}

void AppMgrServiceInner::SetTemplatePid(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord null");
    MakeImageRequest request {
        .bundleName = appRecord->GetBundleName(),
        .abilityName = appRecord->GetPreloadAbilityName(),
        .userId = appRecord->GetUserId(),
        .appCloneIndex = appRecord->GetAppIndex()
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(request);
    if (iter == imageInfoMap_.end() || iter->second == nullptr) {
        return;
    }
    iter->second->templatePid = appRecord->GetPid();
}

void AppMgrServiceInner::UpdateImageInfo(int32_t imagePid, uint64_t checkpointId,
    std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord null");
    MakeImageRequest request {
        .bundleName = appRecord->GetBundleName(),
        .abilityName = appRecord->GetPreloadAbilityName(),
        .userId = appRecord->GetUserId(),
        .appCloneIndex = appRecord->GetAppIndex()
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(request);
    if (iter == imageInfoMap_.end() || iter->second == nullptr) {
        return;
    }
    auto imageInfo = iter->second;
    imageInfo->imagePid = imagePid;
    imageInfo->checkpointId = checkpointId;
    imageInfo->appScheduler = appRecord->GetApplicationClient();
    imageInfo->baseAppRecord = appRecord;

    auto appDeathRecipient = appRecord->GetAppDeathRecipient();
    if (appDeathRecipient) {
        appDeathRecipient->SetIsImageProcess(true);
    }
    appRecord->SetNeedRemoveDeathRecipient(false);
}

void AppMgrServiceInner::RemoveImageInfo(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRecord == nullptr) {
        return;
    }
    RemoveImageInfo(appRecord->GetBundleName(), appRecord->GetPreloadAbilityName(),
        appRecord->GetUserId(), appRecord->GetAppIndex());
}

void AppMgrServiceInner::RemoveImageInfo(const std::string &bundleName, const std::string &abilityName,
    int32_t userId, int32_t appIndex)
{
    MakeImageRequest request {
        .bundleName = bundleName,
        .abilityName = abilityName,
        .userId = userId,
        .appCloneIndex = appIndex
    };
    std::lock_guard guard(imageInfoLock_);
    TAG_LOGI(AAFwkTag::APPMGR, "remove image info, b_n:%{public}s, u:%{public}d, a:%{public}d, size:%{public}zu",
        bundleName.c_str(), userId, appIndex, imageInfoMap_.size());
    auto ret = imageInfoMap_.erase(request);
    if (ret == 0) {
        TAG_LOGW(AAFwkTag::APPMGR, "not find");
    }
}

void AppMgrServiceInner::RemoveImageInfoByCheckpointId(uint64_t checkpointId)
{
    std::lock_guard guard(imageInfoLock_);
    TAG_LOGI(AAFwkTag::APPMGR, "remove image info, checkpointId:%{public}" PRIu64", size:%{public}zu",
        checkpointId, imageInfoMap_.size());
    for (auto iter = imageInfoMap_.begin(); iter != imageInfoMap_.end(); iter++) {
        if (iter->second && iter->second->checkpointId == checkpointId) {
            imageInfoMap_.erase(iter);
            return;
        }
    }
    TAG_LOGW(AAFwkTag::APPMGR, "not find");
}

bool AppMgrServiceInner::IsImageInfoExist(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRecord == nullptr) {
        return false;
    }
    return IsImageInfoExist(appRecord->GetBundleName(), appRecord->GetPreloadAbilityName(),
        appRecord->GetUserId(), appRecord->GetAppIndex());
}

bool AppMgrServiceInner::IsImageInfoExist(const std::string &bundleName, const std::string &abilityName,
    int32_t userId, int32_t appIndex)
{
    MakeImageRequest request {
        .bundleName = bundleName,
        .abilityName = abilityName,
        .userId = userId,
        .appCloneIndex = appIndex
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(request);
    if (iter == imageInfoMap_.end()) {
        return false;
    }
    return true;
}

std::shared_ptr<ForkImageInfo> AppMgrServiceInner::GetImageInfo(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRecord == nullptr) {
        return nullptr;
    }
    return GetImageInfo(appRecord->GetBundleName(), appRecord->GetPreloadAbilityName(), 
        appRecord->GetUserId(), appRecord->GetAppIndex());
}

std::shared_ptr<ForkImageInfo> AppMgrServiceInner::GetImageInfo(
    const std::string &bundleName, const std::string &abilityName, int32_t userId, int32_t appIndex)
{
    MakeImageRequest abilityRequest {
        .bundleName = bundleName,
        .abilityName = abilityName,
        .userId = userId,
        .appCloneIndex = appIndex
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(abilityRequest);
    if (iter != imageInfoMap_.end()) {
        TAG_LOGI(AAFwkTag::APPMGR, "Found image for bundle:%{public}s, ability:%{public}s",
            bundleName.c_str(), abilityName.c_str());
        return iter->second;
    }
    return nullptr;
}

std::shared_ptr<ForkImageInfo> AppMgrServiceInner::FindImageInfo(
    const std::string &bundleName, const std::string &abilityName, int32_t userId, int32_t appIndex)
{
    // First try to find ability-specific image (exact match)
    MakeImageRequest abilityRequest {
        .bundleName = bundleName,
        .abilityName = abilityName,
        .userId = userId,
        .appCloneIndex = appIndex
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(abilityRequest);
    if (iter != imageInfoMap_.end()) {
        TAG_LOGI(AAFwkTag::APPMGR, "Found ability-specific image for bundle:%{public}s, ability:%{public}s",
            bundleName.c_str(), abilityName.c_str());
        return iter->second;
    }

    // If ability-specific image not found, try to find general image (empty abilityName)
    if (!abilityName.empty()) {
        MakeImageRequest generalRequest {
            .bundleName = bundleName,
            .abilityName = "",
            .userId = userId,
            .appCloneIndex = appIndex
        };
        iter = imageInfoMap_.find(generalRequest);
        if (iter != imageInfoMap_.end()) {
            TAG_LOGI(AAFwkTag::APPMGR, "Found general image for bundle:%{public}s", bundleName.c_str());
            return iter->second;
        }
    }

    return nullptr;
}

std::shared_ptr<ForkImageInfo> AppMgrServiceInner::GetImageInfoByCheckPointId(uint64_t checkpointId)
{
    if (checkpointId == 0) {
        return nullptr;
    }
    std::lock_guard guard(imageInfoLock_);
    for (auto& item: imageInfoMap_) {
        if (item.second && item.second->checkpointId == checkpointId) {
            return item.second;
        }
    }
    return nullptr;
}

std::list<std::shared_ptr<ForkImageInfo>> AppMgrServiceInner::GetImageInfosByUid(int32_t uid)
{
    std::lock_guard guard(imageInfoLock_);
    std::list<std::shared_ptr<ForkImageInfo>> imageInfos;
    for (auto& item: imageInfoMap_) {
        if (item.second && item.second->baseAppRecord && item.second->baseAppRecord->GetUid() == uid) {
            imageInfos.emplace_back(item.second);
        }
    }
    return imageInfos;
}

std::shared_ptr<ForkImageInfo> AppMgrServiceInner::GetImageInfoByRemoteObject(sptr<IRemoteObject> object)
{
    std::lock_guard guard(imageInfoLock_);
    for (auto& item: imageInfoMap_) {
        if (item.second && item.second->appScheduler) {
            auto appScheduler = item.second->appScheduler->AsObject();
            if (appScheduler && appScheduler == object) {
                return item.second;
            }
        }
    }
    return nullptr;
}

bool AppMgrServiceInner::IsImageMakeSuccess(const std::string &bundleName, const std::string &abilityName,
    int32_t userId, int32_t appIndex)
{
    MakeImageRequest request {
        .bundleName = bundleName,
        .abilityName = abilityName,
        .userId = userId,
        .appCloneIndex = appIndex
    };
    std::lock_guard guard(imageInfoLock_);
    auto iter = imageInfoMap_.find(request);
    if (iter == imageInfoMap_.end()) {
        return false;
    }
    auto imageInfo = iter->second;
    if (imageInfo == nullptr) {
        return false;
    }
    return imageInfo->imagePid > 0;
}

bool AppMgrServiceInner::IsImageInfoMatched(std::shared_ptr<ForkImageInfo> imageInfo, int32_t appIndex,
    const std::string &processName, const std::string &instanceKey, const std::string &specifiedProcessFlag,
    const std::string &customProcessFlag)
{
    if (imageInfo == nullptr) {
        return false;
    }
    if (imageInfo->imagePid <= 0) {
        return false;
    }
    auto appRecord = imageInfo->baseAppRecord;
    if (!appRecord) {
        TAG_LOGD(AAFwkTag::APPMGR, "apprecord is null");
        return false;
    }
    /* reset preload mode for extension ability to image starting */
    appRecord->SetPreloadMode(PreloadMode::PRELOAD_MODULE);
    if (AppRunningManager::CheckAppProcessNameIsSame(appRecord, processName, false) &&
        appRecord->GetInstanceKey() == instanceKey &&
        (specifiedProcessFlag.empty() || appRecord->GetSpecifiedProcessFlag() == specifiedProcessFlag) &&
        (appRecord->GetCustomProcessFlag() == customProcessFlag)) {
        return true;
    }
    return false;
}

void AppMgrServiceInner::RemoveImageDeathRecipient(std::shared_ptr<ForkImageInfo> imageInfo)
{
    if (imageInfo == nullptr || imageInfo->appScheduler == nullptr || imageInfo->baseAppRecord == nullptr) {
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "RemoveImageDeathRecipient");
    auto object = imageInfo->appScheduler->AsObject();
    if (object) {
        if (!object->RemoveDeathRecipient(imageInfo->baseAppRecord->GetAppDeathRecipient())) {
            TAG_LOGD(AAFwkTag::APPMGR, "Failed to remove deathRecipient.");
        }
        if (!object->RemoveRefreshRecipient(imageInfo->appRefreshRecipient)) {
            TAG_LOGD(AAFwkTag::APPMGR, "Failed to remove refreshRecipient.");
        }
    }
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::CreateAppRunningRecordFromImageInfo(
    std::shared_ptr<ForkImageInfo> imageInfo)
{
    if (imageInfo == nullptr) {
        return nullptr;
    }
    auto imageAppRecord = imageInfo->baseAppRecord;
    if (imageAppRecord == nullptr) {
        return nullptr;
    }
    auto loadParam = std::make_shared<AbilityRuntime::LoadParam>();
    auto appRecord = CreateAppRunningRecord(loadParam, imageAppRecord->GetApplicationInfo(), imageInfo->abilityInfo,
        imageAppRecord->GetProcessName(), imageInfo->bundleInfo, imageInfo->hapModuleInfo, imageInfo->want);
    if (appRecord != nullptr) {
        appRecord->SetExtensionSandBoxFlag(imageAppRecord->GetExtensionSandBoxFlag());
        appRecord->SetMainProcess(imageAppRecord->IsMainProcess());
        appRecord->SetJITEnabled(imageAppRecord->IsJITEnabled());
        appRecord->SetStartMsg(imageAppRecord->GetStartMsg());
        appRecord->SetAppMgrServiceInner(weak_from_this());
        appRecord->SetDebugApp(imageAppRecord->IsDebugApp());
        appRecord->SetAppDeathRecipient(imageAppRecord->GetAppDeathRecipient());
        appRecord->SetApplicationClient(imageInfo->appScheduler);
        appRecord->SetNWebPreload(imageAppRecord->IsNWebPreload());
        appRecord->SetState(ApplicationState::APP_STATE_READY);
        appRecord->SetRestartResidentProcCount(imageAppRecord->GetRestartResidentProcCount());
        appRecord->SetPreloadAbilityName(imageAppRecord->GetPreloadAbilityName());

        // mark create form image
        appRecord->SetIsCreateFromImage(true);
        appRecord->SetImageProcessType(ImageProcessType::WORK);
        appRecord->SetNeedUpdate(true);
        appRecord->SetNeedRemoveDeathRecipient(false);
    }
    return appRecord;
}

int32_t AppMgrServiceInner::TryToUseImageInfo(std::shared_ptr<AbilityInfo> abilityInfo,
    std::shared_ptr<ApplicationInfo> appInfo, sptr<IRemoteObject> token, const std::string& callerKey,
    int32_t appIndex, const std::string& processName, const std::string& instanceKey,
    const std::string& specifiedProcessFlag, const std::string& customProcessFlag,
    std::shared_ptr<AppRunningRecord>& appRecord, AppExecFwk::PreloadMode preloadMode)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (appRunningManager_ == nullptr || appInfo == nullptr || abilityInfo == nullptr) {
        return ERR_OK;
    }
    auto imageInfo = FindImageInfo(appInfo->bundleName, abilityInfo->name, appInfo->uid / BASE_USER_RANGE, appIndex);
    if (imageInfo == nullptr) {
        return ERR_OK;
    }
    if (!IsImageInfoMatched(imageInfo, appIndex, processName, instanceKey, specifiedProcessFlag, customProcessFlag)) {
        return ERR_OK;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "fork from image");
    if (KillingProcessManager::GetInstance().IsCallerKilling(callerKey)) {
        TAG_LOGE(AAFwkTag::APPMGR, "caller is killing");
        NotifyLoadAbilityFailed(token);
        return ERR_INVALID_VALUE;
    }
    auto ret = PreCheckStartProcess(appInfo->bundleName, appInfo->uid, appIndex);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "precheck failed");
        NotifyStartProcessFailed(token);
        return ret;
    }
    bool appExistFlag = appRunningManager_->IsAppExist(appInfo->accessTokenId);
    bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(appInfo->uid);
    if (!appMultiUserExistFlag) {
        NotifyAppRunningStatusEvent(
            appInfo->bundleName, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
    }
    appRecord = CreateAppRunningRecordFromImageInfo(imageInfo);
    if (appRecord == nullptr) {
        SnapshotErrorReport(appInfo->uid, appInfo->bundleName, appInfo->versionName, -1, "appRecord not exist");
        SaveHyperSnapError(appInfo->uid, HyperSnapErrorType::FORK_FROM_SNAPSHOT, HyperSnapErrorCode::ERR_SYSTEM_INNER);
        TAG_LOGE(AAFwkTag::APPMGR, "Saved FORK_FROM_SNAPSHOT error: CreateAppRunningRecordFromImageInfo failed");
        return ERR_OK;
    }
    appRecord->SetPreloadMode(preloadMode);
    int32_t originalPid = imageInfo->baseAppRecord->GetPid();
    int32_t workPid = -1;
    AAFwk::ResSchedUtil::GetInstance().ReportForkAllEventToRSS(imageInfo->imagePid, originalPid,
        imageInfo->abilityInfo, FORK_ALL_LIVING_BEGIN);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnPreForkAllWorkProcess(imageInfo);
    auto startMsg = appRecord->GetStartMsg();
    startMsg.code = static_cast<int32_t>(MSG_SPAWN_WORKER_PROCESS);
    startMsg.imagePid = imageInfo->imagePid;
    startMsg.checkpointId = imageInfo->checkpointId;
    startMsg.imageName = imageInfo->imageName;
    TAG_LOGI(AAFwkTag::APPMGR, "StartProcess");
    auto spawnClient = remoteClientManager_->GetSpawnClient();
    if (spawnClient == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawn client null");
        return ERR_NO_INIT;
    }
    auto errCode = spawnClient->StartProcess(startMsg, workPid);
    AAFwk::ResSchedUtil::GetInstance().ReportForkAllEventToRSS(imageInfo->imagePid, originalPid,
        imageInfo->abilityInfo, FORK_ALL_LIVING_END);
    if (errCode == ERR_OK && workPid != originalPid) {
        errCode = EINVAL;
        TAG_LOGE(AAFwkTag::APPMGR, "workPid is not right");
    }
    if (errCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "fork from image failed, imagePid:%{public}d,workpid:%{public}d,errCode:%{public}d",
            imageInfo->imagePid, workPid, errCode);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnForkAllWorkProcessFailed(imageInfo, errCode);
        appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
        appRecord = nullptr;
        SnapshotErrorReport(-1, appInfo->bundleName, appInfo->versionName, errCode, "forkall failed");

        auto imageError = GetCheckpointRestoreError(imageInfo->imagePid, imageInfo->imageName);
        SaveHyperSnapError(appInfo->uid, HyperSnapErrorType::FORK_FROM_SNAPSHOT, ConvertImageErrorToHyperSnapCode(imageError));

        return ERR_OK;
    }
    appRecord->GetPriorityObject()->SetPid(workPid);
    appRecord->SetUid(imageInfo->baseAppRecord->GetUid());
    appRecord->SetSpawned();
    TAG_LOGI(AAFwkTag::APPMGR, "fork from image success, imagePid:%{public}d, workpid:%{public}d", imageInfo->imagePid,
        workPid);

    ClearHyperSnapError(appInfo->uid, HyperSnapErrorType::FORK_FROM_SNAPSHOT);

    std::string key = std::to_string(workPid) + ":" + std::to_string(appRecord->GetUid());
    KillingProcessManager::GetInstance().RemoveKillingCallerKey(key);
    OnAppStateChanged(appRecord, ApplicationState::APP_STATE_CREATE, false, false, false);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessCreated(appRecord, false);
    if (!appExistFlag) {
        OnAppStarted(appRecord);
    }
    SendProcessStartEvent(appRecord, preloadMode != PreloadMode::PRELOAD_NONE, appRecord->GetPreloadMode());
    ffrt::submit([appRecord, abilityInfo, innerServiceWeak = weak_from_this()]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->OnAppStateChanged(appRecord, ApplicationState::APP_STATE_SET_COLD_START, false, false, false);
    }, ffrt::task_attr().name("AppStateChangedNotify")
    .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
    SnapshotStartReport(appRecord->GetUid(), appInfo->bundleName, appInfo->versionName, 0, "");
    return ERR_OK;
}

void AppMgrServiceInner::SnapshotStartReport(int32_t uid, const std::string &bundleName,
    const std::string &appVersionName, int32_t result, const std::string &reason)
{
    if (result != 0) {
        return;
    }
    std::string bundleVersionName = bundleName + "_" + std::to_string(uid) + "@" + appVersionName;
    std::map<std::string, std::pair<int32_t, int32_t>> reportMap;
    auto now = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> guard(imageReportLock_);
        auto iter = imageStartReportMap_.find(bundleVersionName);
        if (iter == imageStartReportMap_.end()) {
            imageStartReportMap_.emplace(bundleVersionName, std::make_pair(0, 0));
        }
        imageStartReportMap_[bundleVersionName].first++;
        imageStartCount_++;

        if (now - lastReportTime_ < REPORT_INTERVAL && imageStartCount_ < REPORT_THRESHOLD) {
            return;
        }
        reportMap.swap(imageStartReportMap_);
        lastReportTime_ = now;
        imageStartCount_ = 0;
    }

    AAFwk::SnapshotInfo snapshotInfo;
    snapshotInfo.snapshotEvent = "ImageStart";
    for (const auto &item : reportMap) {
        if (item.second.first > 0 || item.second.second > 0) {
            snapshotInfo.snapshotReason += item.first + ":" + std::to_string(item.second.first) + "|" +
                std::to_string(item.second.second) + ";";
        }
    }
    TAG_LOGD(AAFwkTag::APPMGR,
        "SnapshotStartReport: event=%{public}s, reason=%{public}s",
        snapshotInfo.snapshotEvent.c_str(), snapshotInfo.snapshotReason.c_str());
    AAFwk::EventReport::SendSnapshotEvent(AAFwk::EventName::SNAPSHOT_REPORT, snapshotInfo);
}

void AppMgrServiceInner::SnapshotErrorReport(int32_t uid, const std::string &bundleName,
    const std::string &appVersionName, int32_t result, const std::string &reason)
{
    std::string bundleVersionName = bundleName + "_" + std::to_string(uid) + "@" + appVersionName;
    {
        std::lock_guard<std::mutex> guard(imageReportLock_);
        auto iter = imageStartReportMap_.find(bundleVersionName);
        if (iter == imageStartReportMap_.end()) {
            imageStartReportMap_.emplace(bundleVersionName, std::make_pair(0, 0));
        }
        imageStartReportMap_[bundleVersionName].second++;
    }

    AAFwk::SnapshotInfo snapshotInfo;
    snapshotInfo.uid = uid;
    snapshotInfo.bundleName = bundleName;
    snapshotInfo.appVersionName = appVersionName;
    snapshotInfo.snapshotCond = "";
    snapshotInfo.snapshotEvent = "ImageStartError";
    snapshotInfo.snapshotResult = result;
    snapshotInfo.snapshotReason = reason;
    TAG_LOGI(AAFwkTag::APPMGR,
        "SnapshotErrorReport: uid=%{public}d, bundleName=%{public}s, appVersionName=%{public}s, "
        "result=%{public}d, reason=%{public}s",
        snapshotInfo.uid, snapshotInfo.bundleName.c_str(), snapshotInfo.appVersionName.c_str(),
        snapshotInfo.snapshotResult, snapshotInfo.snapshotReason.c_str());
    AAFwk::EventReport::SendSnapshotEvent(AAFwk::EventName::SNAPSHOT_REPORT, snapshotInfo);
}

void AppMgrServiceInner::MarkTemplateProcess(const std::shared_ptr<AppRunningRecord> &appRecord, std::string imageName)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "MarkTemplateProcess null appRecord");
        return;
    }
    int fd = open(TEMPLATE_MONITOR_PATH, O_RDWR, 0);
    if (fd < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "MarkTemplateProcess template openfile fail: %{public}s", strerror(errno));
        return;
    }
    FdGuard fdGuard(fd);
    int32_t templatePid = appRecord->GetPid();
    struct HMCheckpointMarkS mark {
        .pid = templatePid,
        .type = CHECKPOINT_MONITOR_APP_TYPE
    };
    int32_t beginIndex = static_cast<int32_t>(imageName.size() - (CHECKPOINT_NAME_LEN - 1));
    beginIndex = beginIndex > 0 ? beginIndex : 0;
    std::size_t length = imageName.copy(mark.name, CHECKPOINT_NAME_LEN - 1, beginIndex);
    mark.name[length] = '\0';
    /* In developer mode, set a specific flag for debug app */
    std::shared_ptr<ApplicationInfo> applicationInfo = appRecord->GetApplicationInfo();
    bool isDebugApp = applicationInfo != nullptr && applicationInfo->debug &&
            (applicationInfo->appProvisionType == AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG);
    if (system::GetBoolParameter(DEVELOPER_MODE_STATE, false) && isDebugApp) {
        mark.type |= CHECKPOINT_DEBUG_APP_TYPE_FLAG;
    }
    int ret = ioctl(fd, CHECKPOINT_MONITOR_IOCTL_MARK_TEMPLATE, &mark);
    if (ret < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "MarkTemplateProcess template monitor error: %{public}s", strerror(errno));
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "MarkTemplateProcess %{public}d ret: %{public}d", templatePid, ret);
    return;
}

void AppMgrServiceInner::UnMarkTemplateProcess(int32_t templatePid)
{
    if (templatePid < 0) {
        TAG_LOGW(AAFwkTag::APPMGR, "Invalid templatePid");
        return;
    }
    int fd = open(TEMPLATE_MONITOR_PATH, O_RDWR, 0);
    if (fd < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "UnMarkTemplateProcess template openfile fail: %{public}s", strerror(errno));
        return;
    }
    FdGuard fdGuard(fd);
    struct HMCheckpointUnMarkS unMark {
        .pid = templatePid
    };
    int ret = ioctl(fd, CHECKPOINT_MONITOR_IOCTL_UNMARK_TEMPLATE, &unMark);
    if (ret < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "UnMarkTemplateProcess template monitor error: %{public}s", strerror(errno));
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "UnMarkTemplateProcess %{public}d ret: %{public}d", templatePid, ret);
    return;
}

void AppMgrServiceInner::PreloadModuleFinished(const int32_t pid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "AppMgrServiceInner PreloadModuleFinished call.");
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord not found by pid %{public}d", pid);
        return;
    }
    if (appRecord->GetMakeImageState() == MakeImageState::MAKE_PRELOAD_START) {
        appRecord->SetMakeImageState(MakeImageState::MAKE_PRELOAD_FINISH);
    }
}

int32_t AppMgrServiceInner::PreloadExtension(const AAFwk::Want &want, int32_t appIndex, int32_t userId)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    if (!AAFwk::PermissionVerification::GetInstance()->VerifyPreloadApplicationPermission()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verify fail");
        return ERR_PERMISSION_DENIED;
    }
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::string bundleName = want.GetElement().GetBundleName();
    std::string abilityName = want.GetElement().GetAbilityName();

    TAG_LOGI(AAFwkTag::APPMGR, "PreloadExtension %{public}s#%{public}s#%{public}d userId:%{public}d",
        bundleName.c_str(), abilityName.c_str(), appIndex, userId);

    if (userId == DEFAULT_INVAL_VALUE) {
        userId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
        if (userId == U0_USER_ID || userId == U1_USER_ID) {
            userId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(userId)) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    if (!appPreloader_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appPreloader");
        return ERR_INVALID_VALUE;
    }
    PreloadRequest request;
    request.preloadMode = PreloadMode::PRELOAD_MODULE;
    auto ret = appPreloader_->GeneratePreloadExtensionRequest(want, userId, appIndex, request);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "generatePreloadRequest fail, ret:%{public}d", ret);
        return ret;
    }
    auto task = [innerServiceWeak = weak_from_this(), request] () {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->HandlePreloadApplication(request);
    };
    if (!taskHandler_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null taskHandler_");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "submit task, bundleName:%{public}s, userId:%{public}d",
        bundleName.c_str(), userId);
    taskHandler_->SubmitTask(task, AAFwk::TaskAttribute{
        .taskName_ = PRELOAD_EXTENSION_TASK,
        .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
    });
    return ERR_OK;
}

void AppMgrServiceInner::SetPreloadDebugApp(std::shared_ptr<AAFwk::Want> want, std::shared_ptr<ApplicationInfo> appInfo)
{
    CHECK_POINTER_AND_RETURN_LOG(want, "SetPreloadDebugApp want null");
    CHECK_POINTER_AND_RETURN_LOG(appInfo, "SetPreloadDebugApp appInfo null");
    if (!appInfo->debug ||
        appInfo->appProvisionType != AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG ||
        !system::GetBoolParameter(DEVELOPER_MODE_STATE, false) ||
        !IsWaitingDebugAppInner(appInfo->bundleName)) {
        TAG_LOGD(AAFwkTag::ABILITYMGR, "Not meeting the set debugging conditions.");
        return;
    }
    want->SetParam(DEBUG_APP, true);
}

void AppMgrServiceInner::HandlePreloadApplication(const PreloadRequest &request)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto abilityInfo = request.abilityInfo;
    if (!abilityInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "null request");
        return;
    }
    auto bundleInfo = request.bundleInfo;
    TAG_LOGI(AAFwkTag::APPMGR, "bundleName:%{public}s, abilityName:%{public}s, \
    appIndex:%{public}d", bundleInfo.name.c_str(), abilityInfo->name.c_str(), request.appIndex);

    CHECK_POINTER_AND_RETURN_LOG(appRunningManager_, "handlePreloadApplication fail, appRunningManager null");
    std::string processName;
    std::string specifiedProcessFlag;
    if (CheckAppRecordExistByPreloadRequest(request, processName, specifiedProcessFlag)) {
        TAG_LOGW(AAFwkTag::APPMGR, "appRecord already exists when preload application");
        if (request.needMakeImage) {
            HandleMakeImageFailed(request.appInfo->bundleName, request.abilityName,
                request.appInfo->uid / BASE_USER_RANGE, request.appIndex, ImageError::ERR_APP_RECORD_EXIST);
        }
        return;
    }

    auto appInfo = request.appInfo;
    auto hapModuleInfo = request.hapModuleInfo;
    auto want = request.want;

    bool isExtensionSandBox = IsIsolateExtensionSandBox(abilityInfo, hapModuleInfo);
    TAG_LOGD(AAFwkTag::APPMGR, "HandlePreloadApplication processName = %{public}s", processName.c_str());
    CHECK_POINTER_AND_RETURN_LOG(appInfo, "appInfo null");
    AAFwk::ResSchedUtil::GetInstance().ReportPreloadApplicationToRSS(abilityInfo,
        static_cast<int32_t>(request.preloadMode));
    bool appExistFlag = appRunningManager_->IsAppExist(appInfo->accessTokenId);
    bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(bundleInfo.uid);
    if (!appMultiUserExistFlag) {
        NotifyAppRunningStatusEvent(
            bundleInfo.name, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
    }
    std::shared_ptr<AppRunningRecord> appRecord;
    if (request.preloadMode == AppExecFwk::PreloadMode::PRESS_DOWN) {
        auto ret = TryToUseImageInfo(abilityInfo, appInfo, nullptr, "", request.appIndex, processName,
            "", specifiedProcessFlag, "", appRecord, PreloadMode::PRELOAD_MODULE);
        if (ret != ERR_OK) {
            return;
        }
        if (appRecord != nullptr) {
            TAG_LOGI(AAFwkTag::APPMGR, "press_down, use image");
            appRecord->SetPreloadState(PreloadState::PRELOADED);
            ReportEventToRSS(*abilityInfo, appRecord);
            return;
        }
    }
    auto loadParam = std::make_shared<AbilityRuntime::LoadParam>();
    appRecord = CreateAppRunningRecord(loadParam, appInfo, abilityInfo, processName, bundleInfo, hapModuleInfo, want);
    if (appRecord != nullptr) {
        appRecord->SetPreloadState(PreloadState::PRELOADING);
        appRecord->SetPreloadMode(request.preloadMode);
        appRecord->SetPreloadPhase(request.preloadPhase);
        appRecord->SetMakeImageState(request.needMakeImage ? MakeImageState::MAKE_PRELOAD_START : MakeImageState::NONE);
        appRecord->SetImageProcessType(request.needMakeImage ? ImageProcessType::TEMPLATE : ImageProcessType::UNSPECIFIED);
        appRecord->SetNeedPreloadModule(request.preloadMode == AppExecFwk::PreloadMode::PRELOAD_MODULE ||
            request.preloadPhase == AppExecFwk::PreloadPhase::ABILITY_STAGE_CREATED);
        appRecord->SetNeedLimitPrio(request.preloadMode != PreloadMode::PRESS_DOWN);
        appRecord->SetExtensionSandBoxFlag(isExtensionSandBox);
        appRecord->SetPreloadAbilityName(request.abilityName);

        LoadAbilityNoAppRecord(appRecord, false, appInfo, abilityInfo, processName, specifiedProcessFlag, bundleInfo,
            hapModuleInfo, want, appExistFlag, true, request.preloadMode);
        if (request.needMakeImage && appRecord->GetPid() > 0) {
            SetTemplatePid(appRecord);
            MarkTemplateProcess(appRecord, request.imageName);
        }
        appRecord->SetNeedLimitPrio(false);
        if (request.preloadMode == AppExecFwk::PreloadMode::PRELOAD_MODULE) {
            reportpreLoadTask(appRecord);
        }
    }
}

bool AppMgrServiceInner::CheckPreloadAppRecordExist(const std::string &bundleName, int32_t userId, int32_t appIndex)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "CheckPreload, bundleName:%{public}s, userId:%{public}d, appIndex:%{public}d",
        bundleName.c_str(), userId, appIndex);
    if (!appPreloader_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appPreloader");
        return false;
    }
    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    }
    PreloadRequest request;
    auto ret = appPreloader_->GeneratePreloadRequest(bundleName, userId, appIndex, request);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "generatePreloadRequest fail, ret:%{public}d", ret);
        return false;
    }
    std::string processName;
    std::string specifiedProcessFlag;
    return CheckAppRecordExistByPreloadRequest(request, processName, specifiedProcessFlag);
}

bool AppMgrServiceInner::CheckAppRecordExistByPreloadRequest(const PreloadRequest &request, std::string &processName,
    std::string &specifiedProcessFlag)
{
    auto &abilityInfo = request.abilityInfo;
    auto &appInfo = request.appInfo;
    CHECK_POINTER_AND_RETURN_VALUE(appInfo, false);

    specifiedProcessFlag = GetSpecifiedProcessFlag(abilityInfo, request.want);
    MakeProcessName(abilityInfo, appInfo, request.hapModuleInfo, request.appIndex, specifiedProcessFlag, processName);

    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return false;
    }
    auto appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name, processName, appInfo->uid, request.bundleInfo,
        specifiedProcessFlag, nullptr, "", "", true, false);
    return appRecord != nullptr;
}

void AppMgrServiceInner::reportpreLoadTask(const std::shared_ptr<AppRunningRecord> appRecord)
{
    auto reportLoadTask = [appRecord]() {
        if (appRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
            return;
        }
        auto priorityObj = appRecord->GetPriorityObject();
        if (priorityObj) {
            AAFwk::ResSchedUtil::GetInstance().ReportLoadingEventToRss(AAFwk::LoadingStage::PRELOAD_BEGIN,
                priorityObj->GetPid(), appRecord->GetUid(), PRELOAD_FREEZE_TIMEOUT, 0);
        }
    };
    if (rssTaskHandler_) {
        rssTaskHandler_->SubmitTask(reportLoadTask, "reportpreLoadTask");
    }
}

int32_t AppMgrServiceInner::NotifyPreloadAbilityStateChanged(sptr<IRemoteObject> token, bool isPreForeground)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "NotifyPreloadAbilityStateChanged");
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return AAFwk::INVALID_CALLER_TOKEN;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord not exist");
        return ERR_NULL_OBJECT;
    }
    if (appRecord->IsPreForeground() == isPreForeground) {
        TAG_LOGI(AAFwkTag::APPMGR,"NotifyPreloadAbilityStateChanged, pid:%{public}d, isPreForeground Same:%{public}d",
            appRecord->GetPid(), isPreForeground);
        return AAFwk::ERR_NOTIFY_PRELOAD_ABILITY_NO_CHANGE;
    }
    if (isPreForeground && appRecord->GetAbilities().size() > 1) {
        TAG_LOGI(AAFwkTag::APPMGR,"NotifyPreloadAbilityStateChanged, has other ability, pid:%{public}d",
            appRecord->GetPid());
        return AAFwk::ERR_NOTIFY_PRELOAD_ABILITY_HAS_OTHER;
    }
    TAG_LOGI(AAFwkTag::APPMGR,
        "NotifyPreloadAbilityStateChanged bundle:%{public}s, pid:%{public}d, isPreForeground:%{public}d",
        appRecord->GetBundleName().c_str(), appRecord->GetPid(), isPreForeground);
    appRecord->SetPreForeground(isPreForeground);
    if (!isPreForeground) {
        appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessPreForegroundChanged(appRecord);
    return ERR_OK;
}

int32_t AppMgrServiceInner::MakeKiaProcess(std::shared_ptr<AAFwk::Want> want, bool &isKia,
    std::string &watermarkBusinessName, bool &isWatermarkEnabled,
    bool &isFileUri, std::string &processName)
{
    if (!AAFwk::AppUtils::GetInstance().IsStartOptionsWithAnimation()) {
        return ERR_OK;
    }
    if (want == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "want is nullptr");
        return ERR_INVALID_VALUE;
    }
#ifdef INCLUDE_ZURI
    isFileUri = !want->GetUriString().empty() && want->GetUri().GetScheme() == "file";
#endif
    std::lock_guard<std::mutex> lock(kiaInterceptorMutex_);
    if (isFileUri && kiaInterceptor_ != nullptr) {
        auto resultCode = kiaInterceptor_->OnIntercept(*want);
        watermarkBusinessName = want->GetStringParam(KEY_WATERMARK_BUSINESS_NAME);
        isWatermarkEnabled = want->GetBoolParam(KEY_IS_WATERMARK_ENABLED, false);
        TAG_LOGI(AAFwkTag::APPMGR, "After calling kiaInterceptor_->OnIntercept,"
            "resultCode=%{public}d,watermarkBusinessName=%{private}s,isWatermarkEnabled=%{private}d",
            resultCode, watermarkBusinessName.c_str(),
            static_cast<int>(isWatermarkEnabled));
        isKia = (resultCode == ERR_OK && !watermarkBusinessName.empty() && isWatermarkEnabled);
        if (isKia) {
            processName += "_KIA";
        }
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::ProcessKia(bool isKia, std::shared_ptr<AppRunningRecord> appRecord,
    const std::string& watermarkBusinessName, bool isWatermarkEnabled)
{
    if (!AAFwk::AppUtils::GetInstance().IsStartOptionsWithAnimation() || !isKia) {
        return ERR_OK;
    }
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord is nullptr");
        return ERR_INVALID_VALUE;
    }
#ifdef SUPPORT_SCREEN
    TAG_LOGI(AAFwkTag::APPMGR, "Openning KIA file, start setting watermark");
    int32_t resultCode = static_cast<int32_t>(WindowManager::GetInstance(appRecord->GetUserId()).SetProcessWatermark(
        appRecord->GetPid(), watermarkBusinessName, isWatermarkEnabled));
    if (resultCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "setting watermark fails with result code:%{public}d", resultCode);
        return resultCode;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "setting watermark succeeds, start setting snapshot skip");
    resultCode = static_cast<int32_t>(WindowManager::GetInstance(appRecord->GetUserId()).SkipSnapshotForAppProcess(
        appRecord->GetPid(), isWatermarkEnabled));
    if (resultCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "setting snapshot skip fails with result code:%{public}d", resultCode);
        return resultCode;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "setting snapshot skip succeeds");
#endif // SUPPORT_SCREEN
    return ERR_OK;
}

void AppMgrServiceInner::ReportEventToRSS(const AppExecFwk::AbilityInfo &abilityInfo,
    const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (taskHandler_ == nullptr || appRecord == nullptr || appRecord->GetPid() <= 0) {
        return;
    }

    std::string reason = AAFwk::ResSchedUtil::GetInstance().GetThawReasonByAbilityType(abilityInfo);
    const int32_t uid = abilityInfo.applicationInfo.uid;
    const std::string bundleName = abilityInfo.applicationInfo.bundleName;
    const int32_t pid = appRecord->GetPid();
    const int32_t callerPid = appRecord->GetCallerPid();
    const bool isCreateFromImage = appRecord->GetIsCreateFromImage();
    TAG_LOGD(AAFwkTag::APPMGR, "%{public}d_%{public}s_%{public}d reason=%{public}s callerPid=%{public}d", uid,
        bundleName.c_str(), pid, reason.c_str(), callerPid);
    taskHandler_->SubmitTask([uid, bundleName, reason, pid, callerPid, isCreateFromImage]() {
        AAFwk::ResSchedUtil::GetInstance().ReportEventToRSS(uid, bundleName, reason, pid, callerPid,
            isCreateFromImage);
    }, AAFwk::TaskQoS::USER_INTERACTIVE);
}

AppMgrServiceInner::LoadAbilityCallbackGuard::~LoadAbilityCallbackGuard()
{
    if (callbackId_ == 0 || callingPid_ < 0) {
        return;
    }
    auto serviceInner = serviceInner_.lock();
    CHECK_POINTER_AND_RETURN_LOG(serviceInner, "null serviceInner");
    int32_t resultPid = (appRecord_ == nullptr || appRecord_->GetPriorityObject() == nullptr) ?
        targetPid_ : appRecord_->GetPriorityObject()->GetPid();
    TAG_LOGI(AAFwkTag::APPMGR, "loadability callback, callingPid: %{public}d, targetPid:%{public}d",
        callingPid_, resultPid);
    auto callingAppRecord = serviceInner->GetAppRunningRecordByPid(callingPid_);
    if (callingAppRecord != nullptr) {
        auto client = callingAppRecord->GetApplicationClient();
        CHECK_POINTER_AND_RETURN_LOG(client, "null application client");
        client->OnLoadAbilityFinished(callbackId_, resultPid);
        return;
    }
    CHECK_POINTER_AND_RETURN_LOG(serviceInner->appRunningManager_, "null appRunningManager");
    callingAppRecord = serviceInner->appRunningManager_->GetAppRunningRecordByChildProcessPid(callingPid_);
    CHECK_POINTER_AND_RETURN_LOG(callingAppRecord, "null callingAppRecord");
    auto childAppRecord = callingAppRecord->GetChildProcessRecordByPid(callingPid_);
    CHECK_POINTER_AND_RETURN_LOG(childAppRecord, "null childAppRecord");
    auto childScheduler = childAppRecord->GetScheduler();
    CHECK_POINTER_AND_RETURN_LOG(childScheduler, "null childScheduler");

    TAG_LOGI(AAFwkTag::APPMGR, "loadability from child process");
    childScheduler->OnLoadAbilityFinished(callbackId_, resultPid);
}

void AppMgrServiceInner::NotifyLoadAbilityFinished(pid_t callingPid, pid_t targetPid, uint64_t callbackId)
{
    LoadAbilityCallbackGuard guard(callbackId, callingPid, weak_from_this());
    guard.targetPid_ = targetPid;
}

void AppMgrServiceInner::LoadAbility(std::shared_ptr<AbilityInfo> abilityInfo, std::shared_ptr<ApplicationInfo> appInfo,
    std::shared_ptr<AAFwk::Want> want, std::shared_ptr<AbilityRuntime::LoadParam> loadParam)
{
    if (AAFwk::AppUtils::GetInstance().IsForbidStart()) {
        TAG_LOGW(AAFwkTag::APPMGR, "forbid start: %{public}s", abilityInfo ? abilityInfo->bundleName.c_str() : "");
        return;
    }
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (loadParam == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null loadParam");
        return;
    }
    BundleInfo bundleInfo;
    bool isProcCache = false;
    HapModuleInfo hapModuleInfo;
    int32_t appIndex = appInfo->appIndex;
    LoadAbilityCallbackGuard guard(loadParam->loadAbilityCallbackId, loadParam->callingPid, weak_from_this());
    if (!CheckLoadAbilityConditions(loadParam->token, abilityInfo, appInfo)) {
        TAG_LOGE(AAFwkTag::APPMGR, "checkLoadAbilityConditions fail");
        return;
    }
    if (abilityInfo->type == AbilityType::PAGE || abilityInfo->type == AbilityType::EXTENSION) {
        std::string entry = "AppMgrServiceInner::LoadAbility";
        AbilityRuntime::FreezeUtil::GetInstance().AddLifecycleEvent(loadParam->token, entry);
    }

    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appRunningManager_");
        return;
    }

    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return;
    }

    if (loadParam->selfPid > 0) {
        if (!GetBundleAndHapInfo(*abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
            TAG_LOGE(AAFwkTag::APPMGR, "getBundleAndHapInfo fail");
            NotifyStartProcessFailed(loadParam->token);
            return;
        }
        std::shared_ptr<AppRunningRecord> appRecord =
            appRunningManager_->GetAppRunningRecordByPid(loadParam->selfPid);
        if (appRecord == nullptr) {
            TAG_LOGW(AAFwkTag::APPMGR, "appRecord not found by pid %{public}d", loadParam->selfPid);
            NotifyStartProcessFailed(loadParam->token);
            return;
        }
        isProcCache = DelayedSingleton<CacheProcessManager>::GetInstance()->ReuseCachedProcess(appRecord);
        HandleExistingAppRecordAfterFound(appRecord, abilityInfo, hapModuleInfo, want, isProcCache, loadParam);
        return;
    }

    std::string callerKey;
    std::string processName;
    std::string specifiedProcessFlag = GetSpecifiedProcessFlag(abilityInfo, want); // for isolation process
    bool isKia = false;
    std::string watermarkBusinessName;
    bool isWatermarkEnabled = false;
    bool isFileUri = false;
    std::string customProcessFlag = loadParam->customProcessFlag;
    bool isExtensionSandBox = false;
    if (want != nullptr) {
        if (want->HasParameter(DLP_INDEX)) {
            int32_t defaultAppIndex = 0;
            auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
            bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
            appIndex = want->GetIntParam(DLP_INDEX, defaultAppIndex);
        } else {
            appIndex = abilityInfo->appIndex;
        }
        callerKey = want->GetStringParam(Want::PARAMS_REAL_CALLER_KEY);
        want->RemoveParam(Want::PARAMS_REAL_CALLER_KEY);
    }
    std::shared_ptr<AppRunningRecord> appRecord;
    if (loadParam->reusePid > 0) {
        appRecord = appRunningManager_->GetValidAppRunningRecordByPid(loadParam->reusePid);
        if (!appRecord) {
            TAG_LOGE(AAFwkTag::APPMGR,
                "reusePid %{public}d process not found, load failed", loadParam->reusePid);
            NotifyStartProcessFailed(loadParam->token);
            return;
        }
        isProcCache = DelayedSingleton<CacheProcessManager>::GetInstance()->ReuseCachedProcess(appRecord);
    } else if (want && (want->GetBoolParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, false))) {
        TAG_LOGI(AAFwkTag::APPMGR, "load plugin ability");
        if (abilityInfo->extensionAbilityType != ExtensionAbilityType::EMBEDDED_UI) {
            appRecord = GetAppRunningRecordByAbilityToken(loadParam->preToken);
            while (appRecord && appRecord->GetProcessType() != ProcessType::NORMAL) {
                auto callerPid = appRecord->GetCallerPid();
                TAG_LOGI(AAFwkTag::APPMGR, "pre host: %{public}d", callerPid);
                appRecord = GetAppRunningRecordByPid(callerPid);
            }
            if (!appRecord) {
                TAG_LOGE(AAFwkTag::APPMGR, "plugin appRecord null");
                return;
            }
            auto element = want->GetElement();
            auto pluginRet = DelayedSingleton<BundleMgrHelper>::GetInstance()->GetPluginHapModuleInfo(
                appRecord->GetBundleName(), element.GetBundleName(), element.GetModuleName(),
                appRecord->GetUserId(), hapModuleInfo);
            if (pluginRet != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "GetPluginHapModuleInfo failed: %{public}d", pluginRet);
                return;
            }
            isProcCache = DelayedSingleton<CacheProcessManager>::GetInstance()->ReuseCachedProcess(appRecord);
        } else {
            MakeProcessName(abilityInfo, appInfo, hapModuleInfo, appIndex, specifiedProcessFlag,
                processName);
            auto element = want->GetElement();
            auto hostBundleName = want->GetStringParam(UIEXTENSION_HOST_BUNDLENAME);
            auto userId = want->GetIntParam(UIEXTENSION_HOST_UID, -1) / BASE_USER_RANGE;
            appInfo->bundleName = hostBundleName;
            if (!hostBundleName.empty()) {
                abilityInfo->hapPath = GetStoragePath(abilityInfo->hapPath);
                abilityInfo->resourcePath = GetStoragePath(abilityInfo->resourcePath);
            }
            GetBundleAndHapInfo(*abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex);
            appInfo = std::make_shared<ApplicationInfo>(bundleInfo.applicationInfo);
            auto pluginRet = DelayedSingleton<BundleMgrHelper>::GetInstance()->GetPluginHapModuleInfo(
                hostBundleName, element.GetBundleName(), element.GetModuleName(),
                userId, hapModuleInfo);
            if (pluginRet != ERR_OK) {
                TAG_LOGW(AAFwkTag::APPMGR, "GetPluginHapModuleInfo failed: %{public}d", pluginRet);
            }
            AAFwk::Want pwant;
            AppExecFwk::ElementName pElement("", abilityInfo->bundleName, abilityInfo->name, abilityInfo->moduleName);
            pwant.SetElement(pElement);
            auto pluginExtensionInfo = std::make_shared<AppExecFwk::ExtensionAbilityInfo>();
            if (DelayedSingleton<BundleMgrHelper>::GetInstance()->GetPluginExtensionInfo(hostBundleName,
                pwant, userId, *pluginExtensionInfo) != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "GetPluginExtensionInfo failed");
                return;
            }
            if (pluginExtensionInfo) {
                hapModuleInfo.extensionInfos.push_back(*pluginExtensionInfo);
                bundleInfo.extensionInfos.push_back(*pluginExtensionInfo);
            }

            isExtensionSandBox = IsIsolateExtensionSandBox(abilityInfo, hapModuleInfo);
            appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name,
                processName, appInfo->uid, bundleInfo, specifiedProcessFlag, &isProcCache, loadParam->instanceKey,
                customProcessFlag);
        }
    } else {
        if (!GetBundleAndHapInfo(*abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
            TAG_LOGE(AAFwkTag::APPMGR, "getBundleAndHapInfo fail");
            return;
        }
        ResolveProcessName(abilityInfo, appInfo, hapModuleInfo, appIndex,
            specifiedProcessFlag, loadParam->processMode, loadParam->requestId, processName);
        isExtensionSandBox = IsIsolateExtensionSandBox(abilityInfo, hapModuleInfo);
        TAG_LOGI(AAFwkTag::PROCESSMGR, "name:%{public}s proc=%{public}s",
            abilityInfo->name.c_str(), processName.c_str());
        if (MakeKiaProcess(want, isKia, watermarkBusinessName, isWatermarkEnabled, isFileUri, processName) != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "MakeKiaProcess failed");
            return;
        }
        appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name,
            processName, appInfo->uid, bundleInfo, specifiedProcessFlag, &isProcCache, loadParam->instanceKey,
            customProcessFlag);
    }

    if (appRecord && appRecord->IsCaching()) {
        auto priorityObj = appRecord->GetPriorityObject();
        if (priorityObj) {
            int32_t pid = priorityObj->GetPid();
            TAG_LOGI(AAFwkTag::APPMGR, "process %{public}s is caching start ability set to blocked pid %{public}d",
                processName.c_str(), pid);
        }
        appRecord->SetProcessCacheBlocked(true);
        appRecord = nullptr;
    }
    if (appRecord && appRecord->GetProcessCacheLocked()) {
        TAG_LOGI(AAFwkTag::APPMGR, "process %{public}s is locked", processName.c_str());
        DelayedSingleton<CacheProcessManager>::GetInstance()->OnAppProcessCacheBlocked(appRecord);
        appRecord = nullptr;
    }
    if (appRecord && !CheckProcessAvailable(appRecord)) {
        TAG_LOGD(AAFwkTag::APPMGR, "process %{public}s is being killed by memmgr, skip reuse", processName.c_str());
        appRecord = nullptr;
    }
    if (appRecord && abilityInfo->type == AppExecFwk::AbilityType::PAGE) {
        NotifyMemMgrPriorityChanged(appRecord);
        if (appRecord->GetPreloadMode() == AppExecFwk::PreloadMode::GAME_PRELAUNCH) {
            (void)KillProcessByPid(appRecord->GetPid(), "GameSAPreLaunch kill Process");
            appRecord = nullptr;
        }
    }

    if (AAFwk::UIExtensionWrapper::IsAgentUIExtension(abilityInfo->extensionAbilityType) &&
        (appRecord == nullptr || !appRecord->HasAgentExtensionAbility())) {
        TAG_LOGE(AAFwkTag::APPMGR, "agentUI start denied, agentExtension process not found");
        NotifyStartProcessFailed(loadParam->token);
        return;
    }

    if ((loadParam->reusePid > 0) && !appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "reusePid %{public}d process invalid, load failed", loadParam->reusePid);
        NotifyStartProcessFailed(loadParam->token);
        return;
    }

    bool isProcessReuse = false;
    if (!appRecord) {
        auto ret = TryToUseImageInfo(abilityInfo, appInfo, loadParam->token, callerKey, appIndex, processName,
            loadParam->instanceKey, specifiedProcessFlag, customProcessFlag, appRecord,
            loadParam->isPrelaunch ? PreloadMode::PRE_LAUNCH : PreloadMode::PRELOAD_NONE);
        if (ret != ERR_OK) {
            return;
        }
    }

    if (!appRecord) {
        TAG_LOGI(AAFwkTag::APPMGR, "no record,bundle:%{public}s", appInfo->bundleName.c_str());
        if (KillingProcessManager::GetInstance().IsCallerKilling(callerKey)) {
            TAG_LOGE(AAFwkTag::APPMGR, "caller is killing");
            NotifyLoadAbilityFailed(loadParam->token);
            return;
        }
        bool appExistFlag = appRunningManager_->IsAppExist(appInfo->accessTokenId);
        bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(bundleInfo.uid);
        if (!appMultiUserExistFlag) {
            NotifyAppRunningStatusEvent(
                bundleInfo.name, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
        }
        appRecord = CreateAppRunningRecord(loadParam, appInfo, abilityInfo,
            processName, bundleInfo, hapModuleInfo, want, isKia);

        if (abilityInfo->isolationProcess) {
            bool isMasterProcessExist = appRunningManager_->CheckMasterProcessAppRunningRecordIsExist(
                                    appInfo->name, *abilityInfo, appInfo->uid);
            if (!isMasterProcessExist) {
                appRecord->SetMasterProcess(true);
            }
        }

        if (appRecord != nullptr) {
            appRecord->SetExtensionSandBoxFlag(isExtensionSandBox);
            if (loadParam->isPrelaunch) {
                appRecord->SetPreloadMode(PreloadMode::PRE_LAUNCH);
            }
            if (loadParam->isPreloadStart) {
                UpdateWindowStageCreatedPreloadState(appRecord);
            }
        }
        ReportUIExtensionProcColdStartToRss(abilityInfo, want, loadParam->isPreloadUIExtension);
        if (loadParam->isPreloadUIExtension) {
            UpdateUIExtensionPreloadState(appRecord, true);
        }
        ReportAbilityStartInfoForSpecified(appRecord, *abilityInfo);
        LoadAbilityNoAppRecord(appRecord, loadParam->isShellCall, appInfo, abilityInfo, processName,
            specifiedProcessFlag, bundleInfo, hapModuleInfo, want, appExistFlag, false,
            AppExecFwk::PreloadMode::PRESS_DOWN, loadParam->token, customProcessFlag, loadParam->isStartupHide);
        if (appRecord != nullptr) {
            ReportPromotePriorityToRss(appRecord, abilityInfo, appInfo, loadParam);
        }
        if (ProcessKia(isKia, appRecord, watermarkBusinessName, isWatermarkEnabled) != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "ProcessKia failed");
            return;
        }
    } else {
        isProcessReuse = true;
        ReportPromotePriorityToRss(appRecord, abilityInfo, appInfo, loadParam);
        ReportAbilityStartInfoForSpecified(appRecord, *abilityInfo);
        HandleExistingAppRecordAfterFound(appRecord, abilityInfo, hapModuleInfo, want, isProcCache, loadParam);
        if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
            AddUIExtensionBindItem(want, appRecord, loadParam->token);
            AddUIExtensionLauncherItem(want, appRecord, loadParam->token);
        }
    }

    if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType) &&
        appRecord != nullptr && want != nullptr) {
        auto abilityRunningRecord = appRecord->GetAbilityRunningRecordByToken(loadParam->token);
        auto uiExtensionAbilityId = want->GetIntParam(UIEXTENSION_ABILITY_ID, -1);
        auto uiExtensionBindAbilityId = want->GetIntParam(UIEXTENSION_BIND_ABILITY_ID, -1);
        if (abilityRunningRecord != nullptr) {
            abilityRunningRecord->SetUIExtensionAbilityId(uiExtensionAbilityId);
            abilityRunningRecord->SetUIExtensionBindAbilityId(uiExtensionBindAbilityId);
        }
        want->RemoveParam(UIEXTENSION_BIND_ABILITY_ID);
    }
    guard.appRecord_ = appRecord;
    AfterLoadAbility(appRecord, abilityInfo, loadParam, isProcessReuse);
}

void AppMgrServiceInner::ReportUIExtensionProcColdStartToRss(const std::shared_ptr<AbilityInfo>& abilityInfo,
    const std::shared_ptr<AAFwk::Want>& want, bool isPreloadUIExtension)
{
    if (abilityInfo == nullptr || want == nullptr) {
        return;
    }

    if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
        int32_t extensionAbilityType = static_cast<int32_t>(abilityInfo->extensionAbilityType);
        int hostPid = want->GetIntParam(UIEXTENSION_ROOT_HOST_PID, -1);
        auto hostAppRecord = appRunningManager_->GetAppRunningRecordByPid(hostPid);
        std::string hostBundleName;
        if (hostAppRecord) {
            hostBundleName = hostAppRecord->GetBundleName();
        }
        std::string bundleName = want->GetElement().GetBundleName();
        std::string abilityName = want->GetElement().GetAbilityName();
        std::string moduleName = want->GetElement().GetModuleName();
        AAFwk::ResSchedUtil::GetInstance().ReportUIExtensionProcColdStartToRss(extensionAbilityType,
            hostPid, hostBundleName, bundleName, abilityName, moduleName, isPreloadUIExtension);
    }
}

void AppMgrServiceInner::ReportPromotePriorityToRss(const std::shared_ptr<AppRunningRecord>& appRecord,
    const std::shared_ptr<AbilityInfo>& abilityInfo, const std::shared_ptr<ApplicationInfo>& appInfo,
    const std::shared_ptr<AbilityRuntime::LoadParam>& loadParam)
{
    if (!loadParam->promotePriority ||
        abilityInfo->extensionAbilityType != AppExecFwk::ExtensionAbilityType::SERVICE) {
        return;
    }
    AAFwk::ExtensionPromoteInfo info {
        loadParam->callerUid, loadParam->callerPid,
        appInfo->uid, appRecord->GetPid(), appInfo->bundleName,
        static_cast<int32_t>(abilityInfo->extensionAbilityType)
    };
    AAFwk::ResSchedUtil::GetInstance().PromoteExtensionPriorityToRSS(info);
}

void AppMgrServiceInner::AfterLoadAbility(std::shared_ptr<AppRunningRecord> appRecord,
    std::shared_ptr<AbilityInfo> abilityInfo, std::shared_ptr<AbilityRuntime::LoadParam> loadParam,
    bool isProcessReuse)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRecord || !abilityInfo || !loadParam) {
        return;
    }
    if (abilityInfo->type == AppExecFwk::AbilityType::PAGE) {
        appRecord->SetUIAbilityLaunched(true);
    }
    PerfProfile::GetInstance().SetAbilityLoadEndTime(GetTickCount());
    PerfProfile::GetInstance().Dump();
    PerfProfile::GetInstance().Reset();

    auto reportLoadTask = [appRecord, abilityRecordId = loadParam->abilityRecordId,
        loadTimeout = loadParam->loadTimeout, extensionType = abilityInfo->extensionAbilityType,
        isProcessReuse, isStartupHide = loadParam->isStartupHide, isStartedByCall = (loadParam->byCallStatus != 0)]() {
        auto priorityObj = appRecord->GetPriorityObject();
        if (priorityObj) {
            auto timeOut = AppMgrServiceInner::GetLoadTimeout(loadTimeout);
            if (appRecord->GetExtensionType() == ExtensionAbilityType::SERVICE) {
                timeOut = AbilityRuntime::GlobalConstant::GetLoadAndInactiveTimeout() *
                    AAFwk::AppUtils::GetInstance().GetTimeoutUnitTimeRatio();
            }
            TAG_LOGD(AAFwkTag::APPMGR, "report load,timeout:%{public}d", timeOut);
            std::unordered_map<std::string, std::string> eventParams;
            eventParams["extensionType"] = std::to_string(static_cast<int32_t>(extensionType));
            eventParams["isProcessReuse"] = std::to_string(isProcessReuse);
            bool isStartVisibleUIAbility = isProcessReuse && !isStartupHide && !isStartedByCall &&
                (extensionType == ExtensionAbilityType::UNSPECIFIED || static_cast<int32_t>(extensionType) < 0);
            eventParams["isStartVisibleUIAbility"] = std::to_string(isStartVisibleUIAbility);
            AAFwk::ResSchedUtil::GetInstance().ReportLoadingEventToRss(AAFwk::LoadingStage::LOAD_BEGIN,
                priorityObj->GetPid(), appRecord->GetUid(), timeOut, static_cast<int64_t>(abilityRecordId),
                eventParams);
        }
    };
    if (rssTaskHandler_) {
        rssTaskHandler_->SubmitTask(reportLoadTask, "reportLoadTask");
    }
    //UIExtension notifies Extension & Ability state changes
    if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
        UpdateExtensionState(loadParam->token, ExtensionState::EXTENSION_STATE_CREATE);
    }
    appRecord->UpdateAbilityState(loadParam->token, AbilityState::ABILITY_STATE_CREATE);
}

int32_t AppMgrServiceInner::GetLoadTimeout(int32_t loadTimeout)
{
    if (loadTimeout > 0) {
        return loadTimeout;
    }
    return AbilityRuntime::GlobalConstant::GetLoadTimeOutBase() *
        AAFwk::AppUtils::GetInstance().GetTimeoutUnitTimeRatio();
}

void AppMgrServiceInner::HandleExistingAppRecordAfterFound(std::shared_ptr<AppRunningRecord> appRecord,
    std::shared_ptr<AbilityInfo> abilityInfo, const HapModuleInfo &hapModuleInfo,
    std::shared_ptr<AAFwk::Want> want, bool isProcCache, const std::shared_ptr<AbilityRuntime::LoadParam> &loadParam)
{
    TAG_LOGI(AAFwkTag::APPMGR, "have rec");
    CheckMakeImageState(appRecord, ImageError::ERR_TEMPLATE_HAS_BEEN_USED);
    if (!appRecord->IsKeepAliveDkv()) {
        TAG_LOGD(AAFwkTag::APPMGR, "appRecord setKeepAlive");
        appRecord->SetKeepAliveDkv(loadParam->isKeepAlive);
    }
    if (!appRecord->IsMainElementRunning()) {
        TAG_LOGD(AAFwkTag::APPMGR, "appRecord SetMainElementRunning");
        appRecord->SetMainElementRunning(loadParam->isMainElementRunning);
    }
    if (appRecord->GetProcessType() == ProcessType::EXTENSION &&
        appRecord->GetExtensionType() != abilityInfo->extensionAbilityType) {
        appRecord->SetProcessType(ProcessType::NORMAL);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessTypeChanged(appRecord);
    }
    ReportEventToRSS(*abilityInfo, appRecord);
    appRunningManager_->UpdateConfigurationDelayed(appRecord);
    if (!isProcCache) {
        SendPreloadAppStartupTypeEvent(appRecord, abilityInfo);
    } else {
        SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::SUGGEST_CACHE);
    }
    if (!loadParam->isPrelaunch && appRecord->GetPreloadMode() == PreloadMode::PRE_LAUNCH) {
        appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
    }
    if (appRecord->IsPreloaded() || appRecord->IsPreloading()) {
        if (appRecord->GetPreloadPhase() != PreloadPhase::WINDOW_STAGE_CREATED ||
            appRecord->GetAbilities().size() > 1) {
            appRecord->SetPreloadState(PreloadState::NONE);
            appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
        }
    }
    UpdateUIExtensionPreloadState(appRecord, false);
    int32_t requestProcCode = (want == nullptr) ? 0 : want->GetIntParam(Want::PARAM_RESV_REQUEST_PROC_CODE, 0);
    if (requestProcCode != 0 && appRecord->GetRequestProcCode() == 0) {
        appRecord->SetRequestProcCode(requestProcCode);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessReused(appRecord);
    }
    StartAbility(loadParam->token, loadParam->preToken, abilityInfo, appRecord, hapModuleInfo, want,
        loadParam->abilityRecordId);
}

void AppMgrServiceInner::AddUIExtensionLauncherItem(std::shared_ptr<AAFwk::Want> want,
    std::shared_ptr<AppRunningRecord> appRecord, sptr<IRemoteObject> token)
{
    if (want == nullptr || appRecord == nullptr || token == nullptr || appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid input params");
        return;
    }

    auto uiExtensionAbilityId = want->GetIntParam(UIEXTENSION_ABILITY_ID, -1);
    auto hostPid = want->GetIntParam(UIEXTENSION_ROOT_HOST_PID, -1);
    pid_t providerPid = -1;
    if (appRecord->GetPriorityObject() != nullptr) {
        providerPid = appRecord->GetPid();
    }
    if (uiExtensionAbilityId == -1 || hostPid == -1 || providerPid == -1) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid want params");
        return;
    }

    TAG_LOGI(AAFwkTag::APPMGR, "uiExtensionAbilityId: %{public}d, hostPid: %{public}d, "
        "providerPid: %{public}d", uiExtensionAbilityId, hostPid, providerPid);
    appRunningManager_->AddUIExtensionLauncherItem(uiExtensionAbilityId, hostPid, providerPid);

    want->RemoveParam(UIEXTENSION_ABILITY_ID);
    want->RemoveParam(UIEXTENSION_ROOT_HOST_PID);
}

void AppMgrServiceInner::RemoveUIExtensionLauncherItem(std::shared_ptr<AppRunningRecord> appRecord,
    sptr<IRemoteObject> token)
{
    if (appRecord == nullptr || token == nullptr || appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid input params");
        return;
    }

    auto abilityRunningRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (abilityRunningRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid ability");
        return;
    }

    auto abilityInfo = abilityRunningRecord->GetAbilityInfo();
    if (abilityInfo == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid ability");
        return;
    }

    if (!AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
        return;
    }

    auto uiExtensionAbilityId = abilityRunningRecord->GetUIExtensionAbilityId();
    appRunningManager_->RemoveUIExtensionLauncherItemById(uiExtensionAbilityId);
}

bool AppMgrServiceInner::CheckLoadAbilityConditions(const sptr<IRemoteObject> &token,
    const std::shared_ptr<AbilityInfo> &abilityInfo, const std::shared_ptr<ApplicationInfo> &appInfo)
{
    if (!token || !abilityInfo || !appInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "param error");
        return false;
    }
    if (abilityInfo->name.empty() || appInfo->name.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "error abilityInfo or appInfo");
        return false;
    }
    if (abilityInfo->applicationName != appInfo->name) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityInfo and appInfo have diff appName");
        return false;
    }

    return true;
}

void AppMgrServiceInner::MakeServiceExtProcessName(const std::shared_ptr<AbilityInfo> &abilityInfo,
    const std::shared_ptr<ApplicationInfo> &appInfo, std::string &processName) const
{
    if (abilityInfo == nullptr || appInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null ability or app info");
        return;
    }

    if (supportServiceExtMultiProcess_.compare("true") != 0) {
        return;
    }

    if (processName == appInfo->bundleName &&
        abilityInfo->extensionAbilityType == ExtensionAbilityType::SERVICE) {
        auto iter = std::find(
            serviceExtensionWhiteList_.begin(), serviceExtensionWhiteList_.end(), processName);
        if (iter != serviceExtensionWhiteList_.end()) {
            TAG_LOGD(AAFwkTag::APPMGR, "Application is in whiteList, skipping!");
            return;
        }

        processName += SERVICE_EXTENSION;
        if (appInfo->keepAlive) {
            processName += KEEP_ALIVE;
        }
    }
}

void AppMgrServiceInner::MakeProcessName(const std::shared_ptr<AbilityInfo> &abilityInfo,
    const std::shared_ptr<ApplicationInfo> &appInfo, const HapModuleInfo &hapModuleInfo, int32_t appIndex,
    const std::string &specifiedProcessFlag, std::string &processName) const
{
    if (!abilityInfo || !appInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "param error");
        return;
    }
    if (abilityInfo->type == AppExecFwk::AbilityType::EXTENSION &&
        abilityInfo->extensionAbilityType == AppExecFwk::ExtensionAbilityType::AGENT) {
        processName = appInfo->bundleName + ":" + AGENT_EXTENSION_TYPE;
        return;
    }
    if (!abilityInfo->process.empty() && specifiedProcessFlag.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "Process not null");
        if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType) ||
            abilityInfo->extensionAbilityType == AppExecFwk::ExtensionAbilityType::MODULAR_OBJECT) {
            processName = abilityInfo->process;
            return;
        }
        if (abilityInfo->type == AppExecFwk::AbilityType::PAGE && abilityInfo->isStageBasedModel) {
            processName = appInfo->bundleName + abilityInfo->process;
        } else {
            processName = abilityInfo->process;
        }
        if (appIndex != 0) {
            processName += ":" + std::to_string(appIndex);
        }
        return;
    }
    MakeProcessName(appInfo, hapModuleInfo, processName);
    MakeServiceExtProcessName(abilityInfo, appInfo, processName);
    if (appIndex >= AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        processName += ":" + std::to_string(appIndex);
    } else if (appIndex != 0) {
        processName += std::to_string(appIndex);
    }

    if (!specifiedProcessFlag.empty()) {
        if (static_cast<int32_t>(specifiedProcessFlag.size()) > MAX_SPECIFIED_PROCESS_NAME_LENGTH) {
            TAG_LOGW(AAFwkTag::APPMGR, "specifiedProcessFlag truncated to %{public}d chars: %{public}s",
                MAX_SPECIFIED_PROCESS_NAME_LENGTH, specifiedProcessFlag.c_str());
        }
        processName += ":" + specifiedProcessFlag.substr(0, MAX_SPECIFIED_PROCESS_NAME_LENGTH);
        TAG_LOGI(AAFwkTag::APPMGR, "specifiedProcessFlag: %{public}s, processName: %{public}s",
            specifiedProcessFlag.c_str(), processName.c_str());
    }
}

void AppMgrServiceInner::MakeProcessName(
    const std::shared_ptr<ApplicationInfo> &appInfo, const HapModuleInfo &hapModuleInfo, std::string &processName) const
{
    if (!appInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
        return;
    }
    // check after abilityInfo, because abilityInfo contains extension process.
    if (hapModuleInfo.isStageBasedModel && !hapModuleInfo.process.empty()
        && hapModuleInfo.process != appInfo->bundleName) {
        processName = hapModuleInfo.process;
        TAG_LOGI(AAFwkTag::APPMGR, "processName:%{public}s", processName.c_str());
        return;
    }
    bool isRunInIsolationMode = CheckIsolationMode(hapModuleInfo);
    if (hapModuleInfo.isStageBasedModel && isRunInIsolationMode) {
        processName = appInfo->bundleName;
        processName.append(":");
        processName.append(hapModuleInfo.name);
        return;
    }
    if (!appInfo->process.empty()) {
        processName = appInfo->process;
        return;
    }
    processName = appInfo->bundleName;
}

std::string AppMgrServiceInner::GenerateNewProcessName(const AppExecFwk::AbilityInfo &abilityInfo,
    int32_t requestId)
{
    std::string processName = abilityInfo.bundleName + abilityInfo.bundleName + ":" +
        abilityInfo.moduleName + ":" + abilityInfo.name + ":" + std::to_string(requestId);
    TAG_LOGI(AAFwkTag::APPMGR, "NewProcessMode processName: %{public}s", processName.c_str());
    return processName;
}

void AppMgrServiceInner::ResolveProcessName(
    std::shared_ptr<AbilityInfo> abilityInfo,
    std::shared_ptr<ApplicationInfo> appInfo, const HapModuleInfo &hapModuleInfo,
    int32_t appIndex, const std::string &specifiedProcessFlag,
    int32_t processMode, int32_t requestId, std::string &processName)
{
    auto mode = AAFwk::ProcessOptions::ConvertInt32ToProcessMode(processMode);
    if (AAFwk::ProcessOptions::IsNewProcessMode(mode)) {
        if (!abilityInfo) {
            TAG_LOGE(AAFwkTag::APPMGR, "null abilityInfo");
            return;
        }
        processName = GenerateNewProcessName(*abilityInfo, requestId);
    } else {
        MakeProcessName(abilityInfo, appInfo, hapModuleInfo, appIndex, specifiedProcessFlag, processName);
    }
}

void AppMgrServiceInner::LoadAbilityNoAppRecord(const std::shared_ptr<AppRunningRecord> appRecord, bool isShellCall,
    std::shared_ptr<ApplicationInfo> appInfo, std::shared_ptr<AbilityInfo> abilityInfo, const std::string &processName,
    const std::string &specifiedProcessFlag, const BundleInfo &bundleInfo, const HapModuleInfo &hapModuleInfo,
    std::shared_ptr<AAFwk::Want> want, bool appExistFlag, bool isPreload, AppExecFwk::PreloadMode preloadMode,
    sptr<IRemoteObject> token, const std::string &customProcessFlag, bool isStartupHide)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::PROCESSMGR, "proc:%{public}s,preload:%{public}d", processName.c_str(), isPreload);
    if (!appRecord || !abilityInfo || !appInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appRecord or abilityInfo or appInfo");
        return;
    }
    if (!specifiedProcessFlag.empty()) {
        appRecord->SetSpecifiedProcessFlag(specifiedProcessFlag);
    }
    if (!customProcessFlag.empty()) {
        appRecord->SetCustomProcessFlag(customProcessFlag);
    }
    if (hapModuleInfo.isStageBasedModel && !IsMainProcess(appInfo, processName)) {
        appRecord->SetEmptyKeepAliveAppState(false);
        appRecord->SetMainProcess(false);
        TAG_LOGD(AAFwkTag::PROCESSMGR, "%{public}s will not alive", hapModuleInfo.process.c_str());
    }
    uint64_t startFlags = (want == nullptr) ? 0 : AppspawnUtil::BuildStartFlags(*want, *abilityInfo);
    int32_t bundleIndex = 0;
    if (want != nullptr) {
        if (want->HasParameter(DLP_INDEX)) {
            bundleIndex = want->GetIntParam(DLP_INDEX, 0);
        } else {
            bundleIndex = abilityInfo->appIndex;
        }
    } else {
        TAG_LOGE(AAFwkTag::APPMGR, "startFlags is default");
    }
    if (CheckProcessIsolateOnStart(hapModuleInfo)) {
        KillClearMissionTerminatingAppRecord(appInfo->uid);
    }
    if (StartProcess(abilityInfo->applicationName, processName, startFlags, appRecord,
        appInfo->uid, bundleInfo, appInfo->bundleName, bundleIndex, appExistFlag, isPreload, preloadMode,
        abilityInfo->moduleName, abilityInfo->name, token, want, abilityInfo->extensionAbilityType) != ERR_OK) {
        NotifyStartProcessFailed(token);
    }

    ffrt::submit([appRecord, abilityInfo, innerServiceWeak = weak_from_this(), isStartupHide]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->OnAppStateChanged(appRecord, ApplicationState::APP_STATE_SET_COLD_START, false, false, false);
        if (appRecord && appRecord->IsAlreadyHaveAbility()) {
            AppStartReason startReason = isStartupHide ? AppStartReason::STARTUP_HIDE : AppStartReason::NONE;
            innerService->SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::COLD, startReason);
        }
        }, ffrt::task_attr().name("AppStateChangedNotify")
        .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));

    if (isShellCall) {
        std::string perfCmd = (want == nullptr) ? "" : want->GetStringParam(PERF_CMD);
        bool isSandboxApp = (want == nullptr) ? false : want->GetBoolParam(ENTER_SANDBOX, false);
        (void)StartPerfProcess(appRecord, perfCmd, "", isSandboxApp);
    }
}

std::string AppMgrServiceInner::GetSpecifiedProcessFlag(std::shared_ptr<AbilityInfo> abilityInfo,
    std::shared_ptr<AAFwk::Want> want)
{
    if (!abilityInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityInfo null");
        return "";
    }
    if (!want) {
        TAG_LOGE(AAFwkTag::APPMGR, "want null");
        return "";
    }
    return GetSpecifiedProcessFlag(*abilityInfo, *want);
}

std::string AppMgrServiceInner::GetSpecifiedProcessFlag(const AbilityInfo &abilityInfo, const AAFwk::Want &want)
{
    std::string specifiedProcessFlag;
    bool isUIAbility = (abilityInfo.type == AppExecFwk::AbilityType::PAGE && abilityInfo.isStageBasedModel);
    bool isSpecifiedProcess = abilityInfo.isolationProcess &&
        AAFwk::AppUtils::GetInstance().IsStartSpecifiedProcess() && isUIAbility;
    if (isSpecifiedProcess) {
        specifiedProcessFlag = want.GetStringParam(PARAM_SPECIFIED_PROCESS_FLAG);
        TAG_LOGI(AAFwkTag::APPMGR, "specifiedProcessFlag: %{public}s", specifiedProcessFlag.c_str());
    }
    if (abilityInfo.isolationProcess && AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo.extensionAbilityType) &&
        AAFwk::AppUtils::GetInstance().IsStartSpecifiedProcess()) {
        specifiedProcessFlag = want.GetStringParam(PARAM_SPECIFIED_PROCESS_FLAG);
        TAG_LOGI(AAFwkTag::APPMGR, "UIExtension process, specifiedProcessFlag: %{public}s",
            specifiedProcessFlag.c_str());
    }
    return specifiedProcessFlag;
}

bool AppMgrServiceInner::IsMainProcess(const std::shared_ptr<ApplicationInfo> &appInfo,
    const std::string &processName) const
{
    if (!appInfo) {
        return true;
    }
    if (!appInfo->process.empty()) {
        if (processName == appInfo->process) {
            return true;
        }
    } else {
        if (processName == appInfo->bundleName) {
            return true;
        }
    }
    return false;
}

bool AppMgrServiceInner::CheckIsolationMode(const HapModuleInfo &hapModuleInfo) const
{
    IsolationMode isolationMode = hapModuleInfo.isolationMode;
    if (supportIsolationMode_.compare("true") == 0) {
        switch (isolationMode) {
            case IsolationMode::ISOLATION_FIRST:
                return true;
            case IsolationMode::ISOLATION_ONLY:
                return true;
            default:
                return false;
        }
    }
    return false;
}

bool AppMgrServiceInner::CheckProcessIsolateOnStart(const HapModuleInfo &hapModuleInfo) const
{
    if (hapModuleInfo.moduleType != ModuleType::ENTRY) {
        return false;
    }
    for (const auto &metadata : hapModuleInfo.metadata) {
        if (metadata.name == PROCESS_ISOLATE_ON_START_METADATA_NAME && metadata.value == "true") {
            return true;
        }
    }
    return false;
}

bool AppMgrServiceInner::GetBundleAndHapInfo(const AbilityInfo &abilityInfo,
    const std::shared_ptr<ApplicationInfo> &appInfo, BundleInfo &bundleInfo, HapModuleInfo &hapModuleInfo,
    int32_t appIndex) const
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (appInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
        return false;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return false;
    }

    auto userId = GetUserIdByUid(appInfo->uid);
    TAG_LOGD(AAFwkTag::APPMGR, "userId: %{public}d, bundleName: %{public}s, appIndex: %{public}d", userId,
        appInfo->bundleName.c_str(), appIndex);
    int32_t bundleMgrResult;
    if (appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetBundleInfoV9(appInfo->bundleName,
            BUNDLE_INFO_FLAG_WITH_APP_EXT_HAP_PERM, bundleInfo, userId));
    } else if (AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
        AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(appIndex)) {
        bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetCloneBundleInfo(appInfo->bundleName,
            BUNDLE_INFO_FLAG_CLONE_WITH_APP_PERM,
            appIndex, bundleInfo, userId));
    } else {
        bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetSandboxBundleInfo(appInfo->bundleName,
            appIndex, userId, bundleInfo));
    }

    if (bundleMgrResult != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBundleInfo fail");
        return false;
    }
    ErrCode hapQueryResult = ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    if (appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
        AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
        AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(appIndex)) {
        hapQueryResult = IN_PROCESS_CALL(bundleMgrHelper->GetHapModuleInfo(abilityInfo, userId, hapModuleInfo));
    } else {
        hapQueryResult = IN_PROCESS_CALL(bundleMgrHelper->GetSandboxHapModuleInfo(abilityInfo, appIndex, userId, hapModuleInfo));
    }
    if (hapQueryResult != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "getHapModuleInfo fail, err = %{public}d", hapQueryResult);
        return false;
    }
    return true;
}

void AppMgrServiceInner::AttachApplication(const pid_t pid, const sptr<IAppScheduler> &appScheduler)
{
    TAG_LOGD(AAFwkTag::APPMGR, "%{public}s called", __func__);
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid:%{public}d", pid);
        return;
    }
    if (eventHandler_) {
        eventHandler_->RemoveEvent(AMSEventHandler::PRELOAD_ATTACH_TIMEOUT_MSG, pid);
    }
    AbilityRuntime::FreezeUtil::GetInstance().AddAppLifecycleEvent(pid, "ServiceInner::AttachApplication");
    auto appRecord = GetAppRunningRecordByPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "no such appRecord");
    auto applicationInfo = appRecord->GetApplicationInfo();
    AAFwk::EventInfo eventInfo;
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appInfo");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
    }
    std::string connector = "##";
    std::string traceName = __PRETTY_FUNCTION__ + connector + eventInfo.bundleName;
    HITRACE_METER_NAME(HITRACE_TAG_APP, traceName);
    if (appScheduler == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "attach null, pid: %{public}d, bundleName: %{public}s", pid,
            eventInfo.bundleName.c_str());
        NotifyAppAttachFailed(appRecord);
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "attach %{public}s pid:%{public}d", eventInfo.bundleName.c_str(), pid);
    sptr<AppDeathRecipient> appDeathRecipient = sptr<AppDeathRecipient>::MakeSptr();
    CHECK_POINTER_AND_RETURN_LOG(appDeathRecipient, "Failed to create death recipient.");
    appDeathRecipient->SetTaskHandler(taskHandler_);
    appDeathRecipient->SetAppMgrServiceInner(shared_from_this());
    auto object = appScheduler->AsObject();
    if (!object || !object->AddDeathRecipient(appDeathRecipient)) {
        TAG_LOGE(AAFwkTag::APPMGR, "add DeathRecipient for %{public}s fail", appRecord->GetProcessName().c_str());
        return;
    }

    appRecord->SetAppDeathRecipient(appDeathRecipient);
    appRecord->SetApplicationClient(appScheduler);
    if (appRecord->GetState() == ApplicationState::APP_STATE_CREATE) {
        LaunchApplicationExt(appRecord);
    }

    // submit cached load ability task after scene board attach
    if (appRecord->GetBundleName() == SCENE_BOARD_BUNDLE_NAME) {
        sceneBoardAttachFlag_ = true;
        SubmitCacheLoadAbilityTask();
    }
    eventInfo.pid = appRecord->GetPid();
    eventInfo.processName = appRecord->GetProcessName();
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_ATTACH, HISYSEVENT_BEHAVIOR, eventInfo);
}

void AppMgrServiceInner::LaunchApplicationExt(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    auto isPreload = IsAllowedNWebPreload(appRecord->GetProcessName());
    appRecord->SetNWebPreload(isPreload);
    LaunchApplication(appRecord);
}

bool AppMgrServiceInner::IsAllowedNWebPreload(const std::string &processName)
{
    // nwebPreloadSet_ only be initialized in Init(), no lock required.
    return nwebPreloadSet_.count(processName);
}

void AppMgrServiceInner::NotifyAppAttachFailed(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "AppRecord null.");
    std::vector<sptr<IRemoteObject>> abilityTokens;
    for (const auto &token : appRecord->GetAbilities()) {
        abilityTokens.emplace_back(token.first);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "attach fail name: %{public}s %{public}zu", appRecord->GetProcessName().c_str(),
        abilityTokens.size());
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->OnAppRemoteDied(abilityTokens);
        }
    }
}

void AppMgrServiceInner::NotifyTerminateAbility(const sptr<IRemoteObject> token)
{
    CHECK_POINTER_AND_RETURN_LOG(token, "token null.");
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->NotifyTerminateAbility(token);
        }
    }
}

void AppMgrServiceInner::NotifyLoadAbilityFailed(sptr<IRemoteObject> token)
{
    CHECK_POINTER_AND_RETURN_LOG(token, "token null.");
    std::vector<sptr<IRemoteObject>> abilityTokens;
    abilityTokens.emplace_back(token);
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->OnAppRemoteDied(abilityTokens);
        }
    }
}

void AppMgrServiceInner::NotifyStartProcessFailed(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "AppRecord null.");
    std::vector<sptr<IRemoteObject>> abilityTokens;
    for (const auto &token : appRecord->GetAbilities()) {
        abilityTokens.emplace_back(token.first);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "start process fail name: %{public}s %{public}zu", appRecord->GetProcessName().c_str(),
        abilityTokens.size());
    if (abilityTokens.empty()) {
        return;
    }
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->OnStartProcessFailed(abilityTokens);
        }
    }
}

void AppMgrServiceInner::NotifyStartProcessFailed(sptr<IRemoteObject> token)
{
    CHECK_POINTER_AND_RETURN_LOG(token, "token null.");
    std::vector<sptr<IRemoteObject>> abilityTokens;
    abilityTokens.emplace_back(token);
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->OnStartProcessFailed(abilityTokens);
        }
    }
}

void AppMgrServiceInner::LaunchApplication(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord null");
    appRecord->AddAppLifecycleEvent("ServiceInner::LaunchApplication");
    auto applicationInfo = appRecord->GetApplicationInfo();
    std::string bundleName = "";
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
    } else {
        bundleName = applicationInfo->name;
    }
    std::string connector = "##";
    std::string traceName = __PRETTY_FUNCTION__ + connector + bundleName;
    HITRACE_METER_NAME(HITRACE_TAG_APP, traceName);

    if (appRecord->GetState() != ApplicationState::APP_STATE_CREATE) {
        TAG_LOGE(AAFwkTag::APPMGR, "wrong app state:%{public}d", appRecord->GetState());
        return;
    }
    if (multiUserConfigurationMgr_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "multiUserConfigurationMgr_ null");
        return;
    }
    int32_t userId = appRecord->GetUid() / BASE_USER_RANGE;
    auto config = multiUserConfigurationMgr_->GetConfigurationByUserId(userId);
    if (config == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "config null");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "LaunchApplication configuration:%{public}s", config->GetName().c_str());
    appRecord->LaunchApplication(*config);
    appRecord->SetState(ApplicationState::APP_STATE_READY);
    int restartResidentProcCount = MAX_RESTART_COUNT;
    appRecord->SetRestartResidentProcCount(restartResidentProcCount);

    // There is no ability when the empty resident process starts
    // The status of all resident processes is ready
    // There is no process of switching the foreground, waiting for his first ability to start
    if (appRecord->IsEmptyKeepAliveApp()) {
        appRecord->AddAbilityStage();
        return;
    }
    appRecord->LaunchPendingAbilities();
    AddAbilityStageForSpecified(appRecord);

    if (appRecord->IsPreloading()) {
        appRecord->SetPreloadState(PreloadState::PRELOADED);
    }
    SendAppLaunchEvent(appRecord);
}

void AppMgrServiceInner::ReportAbilityStartInfoForSpecified(std::shared_ptr<AppRunningRecord> appRecord,
    const AbilityInfo &abilityInfo)
{
    if (appRecord == nullptr || abilityInfo.launchMode != LaunchMode::SPECIFIED) {
        return;
    }
    auto pid = appRecord->GetPid();
    auto isSuggestCache = DelayedSingleton<CacheProcessManager>::GetInstance()->IsCachedProcess(appRecord);
    auto preloadMode = appRecord->GetPreloadMode();
    bool supportWarmSmartGC = (isSuggestCache ||
            preloadMode == AppExecFwk::PreloadMode::PRE_MAKE ||
            preloadMode == AppExecFwk::PreloadMode::PRELOAD_MODULE);
    AAFwk::ResSchedUtil::GetInstance().ReportAbilityStartInfoToRSS(abilityInfo, pid,
        pid > 0, supportWarmSmartGC, static_cast<int32_t>(preloadMode), isSuggestCache);
}

void AppMgrServiceInner::AddAbilityStageForSpecified(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord null");
    if (appRecord->IsStartSpecifiedAbility()) {
        TAG_LOGI(AAFwkTag::APPMGR, "start specified ability");
        auto moduleRecordList = appRecord->GetAllModuleRecord();
        for (const auto &iter : moduleRecordList) {
            iter->SetModuleRecordState(ModuleRecordState::INITIALIZED_STATE);
        }
        appRecord->AddAbilityStageBySpecifiedAbility(appRecord->GetBundleName());
    }

    if (appRecord->IsNewProcessRequest()) {
        appRecord->AddAbilityStageBySpecifiedProcess(appRecord->GetBundleName());
    }
}

void AppMgrServiceInner::AddAbilityStageDone(const int32_t recordId)
{
    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    appRecord->AddAbilityStageDone();
}

void AppMgrServiceInner::UpdateAllProviderConfig(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRunningManager_ == nullptr || appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null ptr");
        return;
    }

    auto obj = appRecord->GetPriorityObject();
    if (obj == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null ptr");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "hostPid: %{public}d", obj->GetPid());
    std::vector<pid_t> providerPids;
    appRunningManager_->GetAllUIExtensionProviderPid(obj->GetPid(), providerPids);

    for (pid_t providerPid : providerPids) {
        auto providerRecord = appRunningManager_->GetAppRunningRecordByPid(providerPid);
        appRunningManager_->UpdateConfigurationDelayed(providerRecord);
    }
}

void AppMgrServiceInner::ApplicationForegrounded(const int32_t recordId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    appRecord->AddAppLifecycleEvent("ServiceInner::AppForegrounded");
    // Prevent forged requests from changing the app's state.
    if (appRecord->GetApplicationScheduleState() != ApplicationScheduleState::SCHEDULE_FOREGROUNDING) {
        TAG_LOGE(AAFwkTag::APPMGR, "app is not scheduling to foreground");
        return;
    }
    appRecord->SetApplicationScheduleState(ApplicationScheduleState::SCHEDULE_READY);
    appRecord->SetStartedByCallStatus(0);
    ApplicationState appState = appRecord->GetState();
    if (appState == ApplicationState::APP_STATE_READY || appState == ApplicationState::APP_STATE_BACKGROUND) {
        if (appState == ApplicationState::APP_STATE_BACKGROUND) {
            appRunningManager_->UpdateConfigurationDelayed(appRecord);
            UpdateAllProviderConfig(appRecord);
        }
        appRecord->SetState(ApplicationState::APP_STATE_FOREGROUND);
        bool needNotifyApp = appRunningManager_->IsApplicationFirstForeground(*appRecord);
        OnAppStateChanged(appRecord, ApplicationState::APP_STATE_FOREGROUND, needNotifyApp, false, false);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessStateChanged(appRecord);
    } else {
        TAG_LOGW(AAFwkTag::APPMGR, "app name(%{public}s), app state(%{public}d)",
            appRecord->GetName().c_str(), static_cast<ApplicationState>(appState));
    }
    appRecord->PopForegroundingAbilityTokens();

    auto pendingState = appRecord->GetApplicationPendingState();
    TAG_LOGI(AAFwkTag::APPMGR, "%{public}s foregrounded pState: %{public}d",
        appRecord->GetBundleName().c_str(), pendingState);
    if (pendingState == ApplicationPendingState::BACKGROUNDING) {
        appRecord->ScheduleBackgroundRunning();
    } else if (pendingState == ApplicationPendingState::FOREGROUNDING) {
        appRecord->SetApplicationPendingState(ApplicationPendingState::READY);
    }
    auto eventInfo = BuildEventInfo(appRecord);
    int32_t callerPid = appRecord->GetCallerPid() == -1 ? IPCSkeleton::GetCallingPid() : appRecord->GetCallerPid();
    auto callerRecord = GetAppRunningRecordByPid(callerPid);
    if (callerRecord != nullptr) {
        eventInfo.callerBundleName = callerRecord->GetBundleName();
    } else {
        TAG_LOGD(AAFwkTag::APPMGR, "callerRecord null");
    }
    AAFwk::EventReport::SendAppForegroundEvent(AAFwk::EventName::APP_FOREGROUND, eventInfo);
    if (appRecord->GetPreloadMode() == PreloadMode::PRE_LAUNCH) {
        appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
    }
    UpdateUIExtensionPreloadState(appRecord, false);
}

void AppMgrServiceInner::ApplicationBackgrounded(const int32_t recordId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    // Prevent forged requests from changing the app's state.
    appRecord->AddAppLifecycleEvent("ServiceInner::AppBackgrounded");
    if (appRecord->GetApplicationScheduleState() != ApplicationScheduleState::SCHEDULE_BACKGROUNDING) {
        TAG_LOGE(AAFwkTag::APPMGR, "app is not scheduling to background");
        return;
    }
    appRecord->SetApplicationScheduleState(ApplicationScheduleState::SCHEDULE_READY);
    if (appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND ||
        appRecord->GetState() == ApplicationState::APP_STATE_READY) {
        auto isByCall = appRecord->GetState() == ApplicationState::APP_STATE_READY;
        appRecord->SetState(ApplicationState::APP_STATE_BACKGROUND);
        bool needNotifyApp = !AAFwk::UIExtensionWrapper::IsUIExtension(appRecord->GetExtensionType())
            && !AAFwk::UIExtensionWrapper::IsWindowExtension(appRecord->GetExtensionType())
            && appRunningManager_->IsApplicationBackground(*appRecord);
        OnAppStateChanged(appRecord, ApplicationState::APP_STATE_BACKGROUND, needNotifyApp, false, isByCall);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessStateChanged(appRecord, false, isByCall,
            appRecord->IsFromScreenOffBackground());
    } else {
        TAG_LOGW(AAFwkTag::APPMGR, "app name(%{public}s), app state(%{public}d)",
            appRecord->GetName().c_str(), static_cast<ApplicationState>(appRecord->GetState()));
    }
    auto pendingState = appRecord->GetApplicationPendingState();
    TAG_LOGI(AAFwkTag::APPMGR, "app backgrounded: %{public}s, pState: %{public}d", appRecord->GetBundleName().c_str(),
        pendingState);
    if (pendingState == ApplicationPendingState::FOREGROUNDING) {
        appRecord->ScheduleForegroundRunning();
    } else if (pendingState == ApplicationPendingState::BACKGROUNDING) {
        appRecord->SetApplicationPendingState(ApplicationPendingState::READY);
    }
    auto eventInfo = BuildEventInfo(appRecord);
    AAFwk::EventReport::SendAppBackgroundEvent(AAFwk::EventName::APP_BACKGROUND, eventInfo);
}

AAFwk::EventInfo AppMgrServiceInner::BuildEventInfo(std::shared_ptr<AppRunningRecord> appRecord) const
{
    AAFwk::EventInfo eventInfo;
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return eventInfo;
    }
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGW(AAFwkTag::APPMGR, "appInfo null");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
        eventInfo.bundleType = static_cast<int32_t>(applicationInfo->bundleType);
    }
    if (appRecord->GetPriorityObject() != nullptr) {
        eventInfo.pid = appRecord->GetPid();
    }
    eventInfo.processName = appRecord->GetProcessName();
    eventInfo.processType = static_cast<int32_t>(appRecord->GetProcessType());
    return eventInfo;
}

void AppMgrServiceInner::ApplicationTerminated(const int32_t recordId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    appRecord->ApplicationTerminated();
    if (appRecord->GetState() != ApplicationState::APP_STATE_READY &&
        appRecord->GetState() != ApplicationState::APP_STATE_BACKGROUND) {
        TAG_LOGD(AAFwkTag::APPMGR, "current state is not background or ready");
        return;
    }

    KillRenderProcess(appRecord);
#ifdef SUPPORT_CHILD_PROCESS
    KillChildProcess(appRecord);
    KillAttachedChildProcess(appRecord);
#endif // SUPPORT_CHILD_PROCESS
    appRecord->SetState(ApplicationState::APP_STATE_TERMINATED);
    AppfreezeManager::GetInstance()->ClearAppfreezeTasks(
        appRecord->GetPid(), appRecord->GetUid(), appRecord->GetRecordId());
    appRecord->RemoveAppDeathRecipient();
    appRecord->SetApplicationClient(nullptr);
    appRecord->SetProcessChangeReason(ProcessChangeReason::REASON_APP_TERMINATED);
    OnAppStateChanged(appRecord, ApplicationState::APP_STATE_TERMINATED, false, false, false);
    appRunningManager_->RemoveAppRunningRecordById(recordId);
    AAFwk::EventInfo eventInfo;
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
    }
    ClearAppRunningDataForKeepAlive(appRecord);
    eventInfo.pid = appRecord->GetPid();
    eventInfo.processName = appRecord->GetProcessName();
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_TERMINATE, HISYSEVENT_BEHAVIOR, eventInfo);

    ApplicationTerminatedSendProcessEvent(appRecord);
    taskHandler_->CancelTask("DELAY_KILL_PROCESS_" + std::to_string(recordId));
    auto uid = appRecord->GetUid();
    if (appRecord->GetExtensionType() == ExtensionAbilityType::UNSPECIFIED ||
        AAFwk::UIExtensionWrapper::IsUIExtension(appRecord->GetExtensionType())) {
        SendProcessKillEvent(appRecord, "Kill Reason:app exit");
    }
    NotifyAppRunningStatusEvent(appRecord->GetBundleName(), uid, AbilityRuntime::RunningStatus::APP_RUNNING_STOP);
}

int32_t AppMgrServiceInner::UpdateApplicationInfoInstalled(
    const std::string &bundleName, const int uid, const std::string &moduleName, bool isPlugin)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    int32_t result = VerifyRequestPermission();
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return result;
    }

    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ fail");
        return ERR_NO_INIT;
    }

    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_NO_INIT;
    }
    auto userId = GetUserIdByUid(uid);
    TAG_LOGD(AAFwkTag::APPMGR, "userId: %{public}d, bundleName: %{public}s", userId, bundleName.c_str());
    ApplicationInfo appInfo;
    HITRACE_METER_NAME(HITRACE_TAG_APP, "BMS->GetApplicationInfo");
    if (isPlugin) {
        appInfo.bundleName = bundleName;
        appInfo.uid = uid;
        appInfo.name = bundleName;
        appInfo.bundleType = BundleType::APP_PLUGIN;
    } else {
        int32_t appIndex = -1;
        std::string resolveBundleName;
        auto errCode = bundleMgrHelper->GetNameAndIndexForUid(uid, resolveBundleName, appIndex);
        if (errCode != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName and appIndex for uid fail");
            return ERR_INVALID_OPERATION;
        }
        bool bundleMgrResult = bundleMgrHelper->GetApplicationInfoWithAppIndex(
            resolveBundleName, appIndex, userId, appInfo);
        if (!bundleMgrResult) {
            TAG_LOGE(AAFwkTag::APPMGR, "get applicationInfo with appIndex fail");
            return ERR_INVALID_OPERATION;
        }
    }

    TAG_LOGD(AAFwkTag::APPMGR, "uid value is %{public}d", uid);
    result = appRunningManager_->ProcessUpdateApplicationInfoInstalled(appInfo, moduleName);
    if (result != ERR_OK) {
        TAG_LOGI(AAFwkTag::APPMGR, "process corresponding package name unstart");
    }

    return result;
}

int32_t AppMgrServiceInner::KillApplication(const std::string &bundleName, bool clearPageStack, int32_t appIndex,
    const std::string &reason, int32_t userId)
{
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplication");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    auto result = VerifyKillProcessPermission(bundleName);
    if (result != ERR_OK) {
        if (AAFwk::PermissionVerification::GetInstance()->IsLocalDebugOtherAppsCall() ||
            AAFwk::PermissionVerification::GetInstance()->IsCustomSandboxCall()) {
            userId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
        } else {
            TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
            return result;
        }
    }

    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        int32_t localUserId = GetValidUserId(userId);
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, localUserId, appIndex);
    }
    return KillApplicationByBundleName(bundleName, appIndex, clearPageStack, reason, userId);
}

int32_t AppMgrServiceInner::ForceKillApplication(const std::string &bundleName,
    const int userId, int appIndex)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (!IsSceneBoardCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not called by sceneBoard");
        return AAFwk::CHECK_PERMISSION_FAILED;
    }

    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    }
    return ForceKillApplicationInner(bundleName, userId, appIndex);
}

int32_t AppMgrServiceInner::KillApplicationWithUserId(const std::string &bundleName,
    const int userId, int appIndex)
{
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationWithUserId");
    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    auto result = VerifyKillProcessPermission(bundleName);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return result;
    }

    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    }
    return KillApplicationWithUserIdInner(bundleName, userId, appIndex);
}

int32_t AppMgrServiceInner::ForceKillApplicationInner(const std::string &bundleName,
    const int userId, const int appIndex)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Called.");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    std::list<pid_t> pids;
    int32_t newUserId = userId;
    if (userId == DEFAULT_INVAL_VALUE) {
        newUserId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
    }
    int32_t result = ERR_OK;
    if (!appRunningManager_->GetPidsByBundleNameUserIdAndAppIndex(bundleName, newUserId, appIndex, pids)) {
        TAG_LOGI(AAFwkTag::APPMGR, "unstart");
        return result;
    }
    for (auto iter = pids.begin(); iter != pids.end(); ++iter) {
        result = KillProcessByPid(*iter, "ForceKillApplicationByBundleName");
        if (result < 0) {
            TAG_LOGE(AAFwkTag::APPMGR,
                "forceKillApplicationByBundleName fail for bundleName:%{public}s pid:%{public}d",
                bundleName.c_str(), *iter);
            return result;
        }
    }
    return result;
}

int32_t AppMgrServiceInner::KillApplicationWithUserIdInner(const std::string &bundleName,
    const int userId, const int appIndex)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Called.");

    std::list<pid_t> pids;
    int32_t newUserId = userId;
    if (userId == DEFAULT_INVAL_VALUE) {
        newUserId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
    }
    int32_t result = ERR_OK;
    if (!appRunningManager_->GetPidsByBundleNameUserIdAndAppIndex(bundleName, newUserId, appIndex, pids)) {
        TAG_LOGI(AAFwkTag::APPMGR, "unstart");
        return result;
    }
    for (auto iter = pids.begin(); iter != pids.end(); ++iter) {
        result = KillProcessByPid(*iter, "KillApplicationWithUserId");
        if (result < 0) {
            TAG_LOGE(AAFwkTag::APPMGR,
                "KillApplicationWithUserId fail for bundleName:%{public}s pid:%{public}d",
                bundleName.c_str(), *iter);
            return result;
        }
    }
    return result;
}

int32_t AppMgrServiceInner::WaitProcessesExitAndKill(std::list<pid_t> &pids, const int64_t startTime,
    const std::string& reason)
{
    int32_t result = ERR_OK;
    for (auto iter = pids.begin(); iter != pids.end(); ++iter) {
        auto appRecord = GetAppRunningRecordByPid(*iter);
        if (appRecord) {
            appRecord->SetKillReason(reason);
        }
    }
    if (WaitForRemoteProcessExit(pids, startTime)) {
        TAG_LOGI(AAFwkTag::APPMGR, "remote process exited successs");
        return result;
    }
    for (auto iter = pids.begin(); iter != pids.end(); ++iter) {
        auto singleRet = KillProcessByPid(*iter, reason);
        if (singleRet != 0 && singleRet != AAFwk::ERR_KILL_PROCESS_NOT_EXIST) {
            TAG_LOGE(AAFwkTag::APPMGR, "killApplication fail for pid:%{public}d", *iter);
            result = singleRet;
        }
    }
    return result;
}

bool AppMgrServiceInner::DoAllProcessExitCallback(std::list<SimpleProcessInfo> &processInfos,
    int32_t userId, sptr<AAFwk::IUserCallback> callback, int64_t startTime)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "callback nullptr");
        return false;
    }
    auto checkProcessExistCallback = [processInfos, userId, callback, startTime,
        appMgrInner = shared_from_this()] () mutable {
        TAG_LOGI(AAFwkTag::APPMGR, "checkProcessExistCallback call");
        if (callback == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "callback nullptr");
            return;
        }
        if (appMgrInner == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appMgrInner nullptr");
            callback->OnUserCmdDone(userId, AAFwk::ERR_LOGOUT_USER_APP_MANAGER_NULL);
            return;
        }
        if (ProcessUtil::IsAllProcessKilled(processInfos)) {
            TAG_LOGI(AAFwkTag::APPMGR, "all process exit");
            callback->OnUserCmdDone(userId, ERR_OK);
            return;
        }
        int64_t currentTime = appMgrInner->SystemTimeMillisecond();
        if (currentTime - startTime > LOGOUT_USER_TIMEOUT_MILLISION_SECONDS) {
            TAG_LOGE(AAFwkTag::APPMGR, "kill process timeout");
            callback->OnUserCmdDone(userId, AAFwk::ERR_LOGOUT_USER_KILL_PROCESS_TIMEOUT);
            return;
        }
        appMgrInner->DoAllProcessExitCallback(processInfos, userId, callback, startTime);
    };
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ nullptr");
        callback->OnUserCmdDone(userId, AAFwk::ERR_LOGOUT_USER_TASK_HANDLE_NULL);
        return false;
    }
    taskHandler_->SubmitTaskJust(checkProcessExistCallback, "DelayCheckProcessExit",
        AMSEventHandler::DELAY_CHECK_ALL_PROCESSES_EXITED);
    return true;
}

int32_t AppMgrServiceInner::WaitProcessesExitAndKill(std::list<SimpleProcessInfo> &processInfos,
    const int64_t startTime, const std::string& reason, int32_t userId, sptr<AAFwk::IUserCallback> callback)
{
    int32_t result = ERR_OK;
    ProcessUtil::UpdateProcessNameByProcFile(processInfos);
    if (WaitForRemoteProcessExit(processInfos, startTime)) {
        TAG_LOGI(AAFwkTag::APPMGR, "remote process exited successs");
        if (callback) {
            callback->OnUserCmdDone(userId, ERR_OK);
        }
        return result;
    }
    for (auto iter = processInfos.begin(); iter != processInfos.end(); ++iter) {
        auto singleRet = KillProcessByPid((*iter).pid, reason);
        if (singleRet != 0 && singleRet != AAFwk::ERR_KILL_PROCESS_NOT_EXIST) {
            TAG_LOGE(AAFwkTag::APPMGR, "killApplication fail for pid:%{public}d", (*iter).pid);
            result = singleRet;
        }
    }
    DoAllProcessExitCallback(processInfos, userId, callback, startTime);
    return result;
}

int32_t AppMgrServiceInner::KillProcessesByAccessTokenId(const uint32_t accessTokenId)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    CHECK_CALLER_IS_SYSTEM_APP;
    auto isCallingPerm = AAFwk::PermissionVerification::GetInstance()->VerifyCallingPermission(
        AAFwk::PermissionConstants::PERMISSION_KILL_APP_PROCESSES);
    if (!isCallingPerm) {
        TAG_LOGE(AAFwkTag::APPMGR, "no permission to kill processes");
        return ERR_PERMISSION_DENIED;
    }

    int32_t result = ERR_OK;
    std::vector<pid_t> pids;
    result = GetPidsByAccessTokenId(accessTokenId, pids);
    if (result != ERR_OK) {
        return result;
    }
    if (pids.empty()) {
        TAG_LOGI(AAFwkTag::APPMGR, "no accessTokenId");
        return ERR_OK;
    }

    for (auto iter = pids.begin(); iter != pids.end(); ++iter) {
        result = KillProcessByPid(*iter, "KillProcessesByAccessTokenId");
        if (result < 0) {
            TAG_LOGE(AAFwkTag::APPMGR,
                "killProcessesByAccessTokenId fail for accessTokenId:%{public}d,pid:%{public}d",
                accessTokenId, *iter);
            return result;
        }
    }
    return result;
}

int32_t AppMgrServiceInner::KillApplicationByUid(const std::string &bundleName, const int uid,
    const std::string& reason)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    int32_t result = ERR_OK;
    result = VerifyKillProcessPermission(bundleName);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "Permission verification failed.");
        return result;
    }

    int64_t startTime = SystemTimeMillisecond();
    std::list<pid_t> pids;
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationByUid value: %{public}d", uid);
    KillProcessConfig config{false, false, reason};
    if (!appRunningManager_->ProcessExitByBundleNameAndUid(bundleName, uid, pids, config)) {
        TAG_LOGI(AAFwkTag::APPMGR, "unstart");
        return result;
    }
    return WaitProcessesExitAndKill(pids, startTime, reason);
}

void AppMgrServiceInner::InsertUninstallOrUpgradeUidSet(int32_t uid)
{
    std::lock_guard lock(uninstallOrUpgradeUidSetLock_);
    auto ret = uninstallOrUpgradeUidSet_.insert(uid);
    if (!ret.second) {
        TAG_LOGD(AAFwkTag::APPMGR, "already inserted");
    }
}

void AppMgrServiceInner::RemoveUninstallOrUpgradeUidSet(int32_t uid)
{
    std::lock_guard lock(uninstallOrUpgradeUidSetLock_);
    auto ret = uninstallOrUpgradeUidSet_.erase(uid);
    if (ret == 0) {
        TAG_LOGD(AAFwkTag::APPMGR, "not exist");
    }
}

bool AppMgrServiceInner::IsUninstallingOrUpgrading(int32_t uid)
{
    std::lock_guard lock(uninstallOrUpgradeUidSetLock_);
    if (uninstallOrUpgradeUidSet_.find(uid) != uninstallOrUpgradeUidSet_.end()) {
        return true;
    }
    return false;
}

int32_t AppMgrServiceInner::NotifyUninstallOrUpgradeApp(const std::string &bundleName, int32_t uid, bool isUpgrade)
{
    TAG_LOGD(AAFwkTag::APPMGR,
        "bundleName: %{public}s, uid: %{public}d", bundleName.c_str(), uid);
    std::unique_lock lock(startProcessLock_);
    InsertUninstallOrUpgradeUidSet(uid);
    GetLaunchServiceManager()->HandleLaunchServiceUninstallOrUpgrade(bundleName, uid, isUpgrade);
    std::string killReason = isUpgrade ? "UpgradeApp" : "UninstallApp";
    auto ret = KillApplicationByUid(bundleName, uid, killReason);
    DestroyImageForUninstallOrUpgrade(uid);
    ClearHyperSnapError(uid);
    return ret;
}

void AppMgrServiceInner::NotifyUninstallOrUpgradeAppEnd(int32_t uid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "uid: %{public}d", uid);
    RemoveUninstallOrUpgradeUidSet(uid);
    GetLaunchServiceManager()->HandleLaunchServiceUpgradeEnd(uid);
}

int32_t AppMgrServiceInner::UpdateProcessMemoryState(const std::vector<ProcessMemoryState> &procMemState)
{
    for (const auto &state : procMemState) {
        auto appRecord = GetAppRunningRecordByPid(state.pid);
        if (!appRecord) {
            TAG_LOGW(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", state.pid);
            continue;
        }
        appRecord->SetRssValue(state.rssValue);
        appRecord->SetPssValue(state.pssValue);
    }
    return ERR_OK;
}

void AppMgrServiceInner::SendProcessExitEventTask(pid_t pid, const std::string &processName, int32_t extensionType,
    int32_t exitReason, time_t exitTime, int32_t count)
{
    auto exitResult = !ProcessUtil::ProcessExist(pid);
    constexpr int32_t EXIT_SUCESS = 0;
    constexpr int32_t EXIT_FAILED = -1;
    AAFwk::EventInfo eventInfo;
    eventInfo.time = exitTime;
    eventInfo.pid = pid;
    eventInfo.processName = processName;
    eventInfo.extensionType = extensionType;
    eventInfo.exitReason = exitReason;

    if (exitResult) {
        eventInfo.exitResult = EXIT_SUCESS;
        AAFwk::EventReport::SendProcessExitEvent(AAFwk::EventName::PROCESS_EXIT, eventInfo);
        return;
    }

    if (--count <= 0) {
        eventInfo.exitResult = EXIT_FAILED;
        AAFwk::EventReport::SendProcessExitEvent(AAFwk::EventName::PROCESS_EXIT, eventInfo);
        return;
    }

    auto sendEventTask = [innerServiceWeak = weak_from_this(), pid, processName, extensionType, exitReason, exitTime,
        count] () {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->SendProcessExitEventTask(pid, processName, extensionType, exitReason, exitTime, count);
    };
    CHECK_POINTER_AND_RETURN_LOG(taskHandler_, "Task handler is nullptr.");
    ffrt::submit(std::move(sendEventTask), ffrt::task_attr().name(PROCESS_EXIT_EVENT_TASK)
        .delay(KILL_PROCESS_DELAYTIME_MICRO_SECONDS));
}

void AppMgrServiceInner::SendProcessExitEvent(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priority object null");
        return;
    }
    time_t currentTime;
    time(&currentTime);
    constexpr int32_t RETRY_COUNT = 5;

    auto pid = appRecord->GetPid();
    auto processName = appRecord->GetProcessName();
    auto extensionType = static_cast<int32_t>(appRecord->GetExtensionType());
    auto exitReason = appRecord->GetExitReason();
    SendProcessExitEventTask(pid, processName, extensionType, exitReason, currentTime, RETRY_COUNT);
    return;
}

int32_t AppMgrServiceInner::KillApplicationSelf(const bool clearPageStack, const std::string& reason)
{
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationSelf");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    auto callerPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(callerPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, callerPid:%{public}d", callerPid);
        return ERR_INVALID_VALUE;
    }
    int64_t startTime = SystemTimeMillisecond();
    auto bundleName = appRecord->GetBundleName();
    auto callingUid = IPCSkeleton::GetCallingUid();
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationSelf value: %{public}d", callingUid);
    std::list<pid_t> pids;
    KillProcessConfig config{clearPageStack, false, reason};
    if (!appRunningManager_->ProcessExitByBundleNameAndUid(bundleName, callingUid, pids, config)) {
        TAG_LOGI(AAFwkTag::APPMGR, "unstart");
        return ERR_OK;
    }
    return WaitProcessesExitAndKill(pids, startTime, reason);
}

int32_t AppMgrServiceInner::KillAppSelfWithInstanceKey(const std::string &instanceKey, bool clearPageStack,
    const std::string& reason)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    int64_t startTime = SystemTimeMillisecond();
    auto callingTokenId = IPCSkeleton::GetCallingTokenID();
    TAG_LOGI(AAFwkTag::APPMGR, "callingTokenId value: %{public}d", callingTokenId);
    std::list<pid_t> pids;
    if (!appRunningManager_->ProcessExitByTokenIdAndInstance(callingTokenId, instanceKey, pids, clearPageStack)) {
        TAG_LOGI(AAFwkTag::APPMGR, "not exist");
        return ERR_OK;
    }
    return WaitProcessesExitAndKill(pids, startTime, reason);
}

int32_t AppMgrServiceInner::KillProcessByPidForExit(int32_t pid, const std::string &reason)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    TAG_LOGI(AAFwkTag::APPMGR, "KillProcessByPidForExit %{public}d", pid);
    KillProcessConfig config{false, false, reason};
    if (!appRunningManager_->ProcessExitByPid(pid, config)) {
        TAG_LOGI(AAFwkTag::APPMGR, "not exist");
        return ERR_OK;
    }
    int64_t startTime = SystemTimeMillisecond();
    std::list<pid_t> pids { pid };
    return WaitProcessesExitAndKill(pids, startTime, reason);
}

int32_t AppMgrServiceInner::KillApplicationByBundleName(
    const std::string &bundleName, int32_t appIndex, bool clearPageStack, const std::string& reason, int32_t userId)
{
    int result = ERR_OK;
    int64_t startTime = SystemTimeMillisecond();
    std::list<pid_t> pids;

    if (!appRunningManager_->ProcessExitByBundleNameAndAppIndex(bundleName, appIndex, pids, clearPageStack, userId)) {
        TAG_LOGE(AAFwkTag::APPMGR, "process corresponding to the package name did not start");
        return result;
    }
    result = WaitProcessesExitAndKill(pids, startTime, reason);
    NotifyAppStatus(bundleName, appIndex, EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_RESTARTED);
    return result;
}

int32_t AppMgrServiceInner::KillApplicationByUserId(
    const std::string &bundleName, int32_t appCloneIndex, const int userId,
    const bool clearPageStack, const std::string& reason)
{
    return KillApplicationByUserIdImpl(bundleName, appCloneIndex, userId, clearPageStack, reason, false, true);
}

int32_t AppMgrServiceInner::KillApplicationByUserIdSafely(
    const std::string &bundleName, int32_t appCloneIndex, const int userId,
    const bool clearPageStack, const std::string& reason)
{
    return KillApplicationByUserIdImpl(bundleName, appCloneIndex, userId, clearPageStack, reason, true, true);
}

int32_t AppMgrServiceInner::KillApplicationByUserIdImpl(
    const std::string &bundleName, int32_t appCloneIndex, int32_t userId,
    const bool clearPageStack, const std::string& reason, bool checkMDM, bool checkCollaborator)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    if (VerifyAccountPermission(
        AAFwk::PermissionConstants::PERMISSION_KILL_APP_PROCESSES, userId) == ERR_PERMISSION_DENIED &&
        VerifyAccountPermission(
            AAFwk::PermissionConstants::PERMISSION_CLEAN_BACKGROUND_PROCESSES, userId) == ERR_PERMISSION_DENIED) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verify fail");
        return ERR_PERMISSION_DENIED;
    }
    CHECK_POINTER_AND_RETURN_VALUE(remoteClientManager_, ERR_NO_INIT);
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN_VALUE(bundleMgrHelper, ERR_NO_INIT);
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationByUserId bundle=%{public}s, userId=%{public}d, checkMDM=%{public}d",
        bundleName.c_str(), userId, checkMDM);
    if (checkCollaborator) {
        int32_t collaboratorType = 0;
        GetCollaboratorTypeForKill(bundleName, appCloneIndex, userId, collaboratorType);
        if (collaboratorType != 0) {
            TAG_LOGI(AAFwkTag::APPMGR, "collaborator type=%{public}d, kill via KillCollaboratorProcess",
                collaboratorType);
            if (VerifyAccountPermission(
                AAFwk::PermissionConstants::PERMISSION_KILL_APP_PROCESSES, userId) == ERR_PERMISSION_DENIED) {
                TAG_LOGE(AAFwkTag::APPMGR, "collaborator kill permission denied");
                return ERR_PERMISSION_DENIED;
            }
            return IN_PROCESS_CALL(
                AbilityManagerClient::GetInstance()->KillCollaboratorProcess(collaboratorType, bundleName, userId));
        }
    }
    if (appCloneIndex == 0) {
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appCloneIndex);
    }
    if (checkMDM) {
        bool isDisableForbidden = false;
        auto ret = IN_PROCESS_CALL(bundleMgrHelper->IsApplicationDisableForbidden(
            bundleName, userId, appCloneIndex, isDisableForbidden));
        if (ret != ERR_OK) {
            TAG_LOGW(AAFwkTag::APPMGR,
                "query disable forbidden failed, continue safe kill, ret=%{public}d", ret);
        }
        if (ret == ERR_OK && isDisableForbidden) {
            TAG_LOGW(AAFwkTag::APPMGR, "safe kill rejected for disable forbidden bundle=%{public}s",
                bundleName.c_str());
            return AAFwk::ERR_KILL_PROCESS_MDM_PROTECTED;
        }
    }
    KillProcessConfig config{clearPageStack, true, reason};
    return KillApplicationByUserIdLocked(bundleName, appCloneIndex, userId, config);
}

int32_t AppMgrServiceInner::GetCollaboratorTypeForKill(
    const std::string &bundleName, int32_t &appCloneIndex, int32_t userId, int32_t &collaboratorType)
{
    collaboratorType = 0;
    CHECK_POINTER_AND_RETURN_VALUE(remoteClientManager_, ERR_NO_INIT);
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN_VALUE(bundleMgrHelper, ERR_NO_INIT);
    AppExecFwk::BundleInfo bundleInfo;
#ifdef ENABLE_CLONE_FOR_ACCOUNT
    if (appCloneIndex == 0) {
        auto res = IN_PROCESS_CALL(bundleMgrHelper->GetBundleInfoV9(bundleName,
            static_cast<int32_t>(AppExecFwk::GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION),
            bundleInfo, userId));
        if (res == ERR_OK && bundleInfo.applicationInfo.enabled) {
            appCloneIndex = bundleInfo.applicationInfo.appIndex;
        }
    }
#endif
    if (appCloneIndex == 0) {
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appCloneIndex);
    }
    if (IN_PROCESS_CALL(bundleMgrHelper->GetCloneBundleInfoExt(bundleName,
        static_cast<uint32_t>(AppExecFwk::GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION),
        appCloneIndex, userId, bundleInfo)) != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "get bundle info for collaborator type failed");
        return AAFwk::GET_BUNDLE_INFO_FAILED;
    }
    const std::string &codePath = bundleInfo.applicationInfo.codePath;
    if (codePath == std::to_string(COLLABORATOR_TYPE_RESERVE)) {
        collaboratorType = COLLABORATOR_TYPE_RESERVE;
    } else if (codePath == std::to_string(COLLABORATOR_TYPE_OTHERS)) {
        collaboratorType = COLLABORATOR_TYPE_OTHERS;
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::KillApplicationByUserIdLocked(
    const std::string &bundleName, int32_t appCloneIndex, const int userId, const KillProcessConfig &config)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    int64_t startTime = SystemTimeMillisecond();
    std::list<pid_t> pids;
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return ERR_NO_INIT;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_NO_INIT;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "userId: %{public}d, bundleName: %{public}s, appCloneIndex: %{public}d",
        userId, bundleName.c_str(), appCloneIndex);
    if (appCloneIndex == 0) {
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appCloneIndex);
    }
    int uid = IN_PROCESS_CALL(bundleMgrHelper->GetUidByBundleName(bundleName, userId, appCloneIndex));
    TAG_LOGI(AAFwkTag::APPMGR, "KillApplicationByUserIdLocked value: %{public}d", uid);
    if (!appRunningManager_->ProcessExitByBundleNameAndUid(bundleName, uid, pids, config)) {
        TAG_LOGI(AAFwkTag::APPMGR, "process corresponding package name unstart");
        return ERR_OK;
    }
    return WaitProcessesExitAndKill(pids, startTime, "KillApplicationByUserId");
}

int32_t AppMgrServiceInner::CheckAppProvisionType(
    const std::string &bundleName, int32_t callerUid, int32_t appCloneIndex, int32_t userId)
{
    int32_t newUserId = userId;
    if (userId == DEFAULT_INVAL_VALUE) {
        newUserId = GetUserIdByUid(callerUid);
        if (newUserId == U0_USER_ID || newUserId == U1_USER_ID) {
            newUserId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_INVALID_OPERATION;
    }
    ApplicationInfo appInfo;
    if (!IN_PROCESS_CALL(
            bundleMgrHelper->GetApplicationInfoWithAppIndex(bundleName, appCloneIndex, newUserId, appInfo))) {
        TAG_LOGE(AAFwkTag::APPMGR, "delete user data fail");
        return AAFwk::ERR_APP_CLONE_INDEX_INVALID;
    }
    if (appInfo.appProvisionType != AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG) {
        return AAFwk::CHECK_PERMISSION_FAILED;
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::ClearUpApplicationData(const std::string &bundleName,
    int32_t callerUid, pid_t callerPid, int32_t appCloneIndex, int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t callerUserId = GetUserIdByUid(callerUid);
    if (callerUserId > U1_USER_ID && userId >= 0 && callerUserId != userId) {
        TAG_LOGE(AAFwkTag::APPMGR, "clear data across users is not allowed, callerUserId: %{public}d, userId: %{public}d",
            callerUserId, userId);
        return AAFwk::CHECK_PERMISSION_FAILED;
    }
    int32_t newUserId = userId;
    if (userId == DEFAULT_INVAL_VALUE) {
        newUserId = GetUserIdByUid(callerUid);
        if (newUserId == U0_USER_ID || newUserId == U1_USER_ID) {
            newUserId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    TAG_LOGI(AAFwkTag::APPMGR, "bundleName: %{public}s, uId: %{public}d, appIndex: %{public}d", bundleName.c_str(),
        newUserId, appCloneIndex);
    return ClearUpApplicationDataByUserId(bundleName, callerUid, callerPid, appCloneIndex, newUserId,
        false, "ClearUpApplicationData");
}

int32_t AppMgrServiceInner::ClearUpApplicationDataBySelf(int32_t callerUid, pid_t callerPid, int32_t userId)
{
    auto appRecord = GetAppRunningRecordByPid(callerPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, callerPid:%{public}d", callerPid);
        return ERR_INVALID_VALUE;
    }
    auto callerBundleName = appRecord->GetBundleName();
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t newUserId = userId;
    if (userId == DEFAULT_INVAL_VALUE) {
        newUserId = GetUserIdByUid(callerUid);
        if (newUserId == U0_USER_ID) {
            newUserId = UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID);
        }
    }
    auto appCloneIndex = appRecord->GetAppIndex();
    return ClearUpApplicationDataByUserId(callerBundleName, callerUid, callerPid, appCloneIndex, newUserId, true,
        "ClearUpApplicationDataBySelf");
}

int32_t AppMgrServiceInner::ClearUpApplicationDataByUserId(const std::string &bundleName, int32_t callerUid,
    pid_t callerPid, int32_t appCloneIndex, int32_t userId, bool isBySelf, const std::string& reason)
{
    if (callerPid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid callerPid:%{public}d", callerPid);
        return ERR_INVALID_OPERATION;
    }
    if (callerUid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid callerUid:%{public}d", callerUid);
        return ERR_INVALID_OPERATION;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_INVALID_OPERATION;
    }
    if (appCloneIndex == 0) {
        bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appCloneIndex);
    }
    // request to clear user information permission.
    TAG_LOGD(AAFwkTag::APPMGR, "userId: %{public}d, bundleName: %{public}s, appCloneIndex: %{public}d",
        userId, bundleName.c_str(), appCloneIndex);
    auto tokenId = AccessToken::AccessTokenKit::GetHapTokenID(userId, bundleName, appCloneIndex);
    int32_t result = AccessToken::AccessTokenKit::ClearUserGrantedPermissionState(tokenId);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "clearUserGrantedPermissionState fail, ret:%{public}d", result);
        return AAFwk::ERR_APP_CLONE_INDEX_INVALID;
    }
    // 2.delete bundle side user data
    if (!IN_PROCESS_CALL(bundleMgrHelper->CleanBundleDataFiles(bundleName, userId, appCloneIndex, callerUid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "delete user data fail");
        return AAFwk::ERR_APP_CLONE_INDEX_INVALID;
    }
    // 3.kill application
    // 4.revoke user rights
    result =
        isBySelf ? KillApplicationSelf(false, reason)
            : KillApplicationByUserIdImpl(bundleName, appCloneIndex, userId, false, reason, false, false);
    if (result < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill app fail");
        return ERR_INVALID_OPERATION;
    }
    // 5.revoke uri permission rights
#ifdef SUPPORT_UPMS
    auto ret = IN_PROCESS_CALL(AAFwk::UriPermissionManagerClient::GetInstance().RevokeAllUriPermissions(tokenId));
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "revoke all uri permissions fail");
    }
#endif // SUPPORT_UPMS
    auto dataMgr = OHOS::DistributedKv::DistributedDataMgr();
    auto dataRet = dataMgr.ClearAppStorage(bundleName, userId, appCloneIndex, tokenId);
    if (dataRet != 0) {
        TAG_LOGW(
            AAFwkTag::APPMGR, "fail, bundleName:%{public}s", bundleName.c_str());
    }
    // 6.notify abilityms the application data is cleared, so the recover info and exit reason
    // records are removed and the window stack recovery flag is cleared.
    NotifyAppDataCleared(userId, bundleName, tokenId);
    int targetUid = IN_PROCESS_CALL(bundleMgrHelper->GetUidByBundleName(bundleName, userId, appCloneIndex));
    NotifyAppStatusByCallerUid(bundleName, tokenId, userId, callerUid, targetUid,
        EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED);
    TAG_LOGI(AAFwkTag::APPMGR, "clear");
    return ERR_OK;
}

void AppMgrServiceInner::NotifyAppDataCleared(int32_t userId, const std::string &bundleName,
    uint32_t accessTokenId)
{
    TAG_LOGI(AAFwkTag::APPMGR, "bundleName:%{public}s userId:%{public}d", bundleName.c_str(), userId);
    std::lock_guard<ffrt::mutex> lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->NotifyAppDataCleared(userId, bundleName, accessTokenId);
        }
    }
}

int32_t AppMgrServiceInner::GetAllRunningProcesses(std::vector<RunningProcessInfo> &info)
{
    return appQueryHelper_.GetAllRunningProcesses(info);
}

int32_t AppMgrServiceInner::GetRunningProcessesByBundleType(BundleType bundleType,
    std::vector<RunningProcessInfo> &info)
{
    return appQueryHelper_.GetRunningProcessesByBundleType(bundleType, info);
}

int32_t AppMgrServiceInner::GetRunningMultiAppInfoByBundleName(const std::string &bundleName,
    RunningMultiAppInfo &info)
{
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundlename null");
        return AAFwk::INVALID_PARAMETERS_ERR;
    }
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return ERR_INVALID_VALUE;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_INVALID_VALUE;
    }
    ApplicationInfo appInfo;
    int32_t userId = UserController::GetInstance().GetCallerUserId();
    TAG_LOGD(AAFwkTag::APPMGR, "userId: %{public}d, bundleName: %{public}s", userId, bundleName.c_str());
    auto queryRet = IN_PROCESS_CALL(bundleMgrHelper->GetApplicationInfo(bundleName,
        ApplicationFlag::GET_BASIC_APPLICATION_INFO, userId, appInfo));
    if (!queryRet) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundle unexist");
        return AAFwk::ERR_BUNDLE_NOT_EXIST;
    }
    if (appInfo.multiAppMode.multiAppModeType == MultiAppModeType::UNSPECIFIED) {
        TAG_LOGD(AAFwkTag::APPMGR, "bundle unsupport multi-app");
        return AAFwk::ERR_MULTI_APP_NOT_SUPPORTED;
    }
    info.bundleName = bundleName;
    info.mode = static_cast<int32_t>(appInfo.multiAppMode.multiAppModeType);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    auto multiAppInfoMap = appRunningManager_->GetAppRunningRecordMap();
    for (const auto &item : multiAppInfoMap) {
        const std::shared_ptr<AppRunningRecord> &appRecord = item.second;
        if (appRecord == nullptr || appRecord->GetBundleName() != bundleName) {
            continue;
        }
        if (GetUserIdByUid(appRecord->GetUid()) != userId) {
            continue;
        }
#ifdef SUPPORT_CHILD_PROCESS
        GetRunningCloneAppInfo(appRecord, info);
#endif // SUPPORT_CHILD_PROCESS
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::GetAllRunningInstanceKeysBySelf(std::vector<std::string> &instanceKeys)
{
    return appQueryHelper_.GetAllRunningInstanceKeysBySelf(instanceKeys);
}

int32_t AppMgrServiceInner::GetAllRunningInstanceKeysByBundleName(const std::string &bundleName,
    std::vector<std::string> &instanceKeys, int32_t userId)
{
    return appQueryHelper_.GetAllRunningInstanceKeysByBundleName(bundleName, instanceKeys, userId);
}

#ifdef SUPPORT_CHILD_PROCESS
void AppMgrServiceInner::GetRunningCloneAppInfo(const std::shared_ptr<AppRunningRecord> &appRecord,
    RunningMultiAppInfo &info)
{
    if (info.mode == static_cast<int32_t>(MultiAppModeType::APP_CLONE)) {
        GetAppCloneInfo(appRecord, info);
        return;
    }
    if (info.mode == static_cast<int32_t>(MultiAppModeType::MULTI_INSTANCE)) {
        GetMultiInstanceInfo(appRecord, info);
    }
}
#endif // SUPPORT_CHILD_PROCESS

bool AppMgrServiceInner::CheckAppRecordAndPriorityObject(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return false;
    }
    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityObject null");
        return false;
    }
    return true;
}

#ifdef SUPPORT_CHILD_PROCESS
void AppMgrServiceInner::GetAppCloneInfo(const std::shared_ptr<AppRunningRecord> &appRecord,
    RunningMultiAppInfo &info)
{
    if (!CheckAppRecordAndPriorityObject(appRecord)) {
        return;
    }
    auto PriorityObject = appRecord->GetPriorityObject();
    size_t index = 0;
    for (; index < info.runningAppClones.size(); index++) {
        if (info.runningAppClones[index].appCloneIndex == appRecord->GetAppIndex()) {
            break;
        }
    }
    auto childProcessRecordMap = appRecord->GetChildProcessRecordMap();
    if (index < info.runningAppClones.size()) {
        info.runningAppClones[index].pids.emplace_back(PriorityObject->GetPid());
        for (auto it : childProcessRecordMap) {
            info.runningAppClones[index].pids.emplace_back(it.first);
        }
        return;
    }
    RunningAppClone cloneInfo;
    cloneInfo.appCloneIndex = appRecord->GetAppIndex();
    cloneInfo.uid = appRecord->GetUid();
    cloneInfo.pids.emplace_back(PriorityObject->GetPid());
    for (auto it : childProcessRecordMap) {
        cloneInfo.pids.emplace_back(it.first);
    }
    info.runningAppClones.emplace_back(cloneInfo);
}

void AppMgrServiceInner::GetMultiInstanceInfo(const std::shared_ptr<AppRunningRecord> &appRecord,
    RunningMultiAppInfo &info)
{
    if (!CheckAppRecordAndPriorityObject(appRecord)) {
        return;
    }
    auto PriorityObject = appRecord->GetPriorityObject();
    size_t index = 0;
    for (; index < info.runningMultiIntanceInfos.size(); index++) {
        if (info.runningMultiIntanceInfos[index].instanceKey == appRecord->GetInstanceKey()) {
            break;
        }
    }
    auto childProcessRecordMap = appRecord->GetChildProcessRecordMap();
    if (index < info.runningMultiIntanceInfos.size()) {
        info.runningMultiIntanceInfos[index].pids.emplace_back(PriorityObject->GetPid());
        for (auto it : childProcessRecordMap) {
            info.runningMultiIntanceInfos[index].pids.emplace_back(it.first);
        }
        return;
    }
    RunningMultiInstanceInfo instanceInfo;
    instanceInfo.instanceKey = appRecord->GetInstanceKey();
    instanceInfo.uid = appRecord->GetUid();
    instanceInfo.pids.emplace_back(PriorityObject->GetPid());
    for (auto it : childProcessRecordMap) {
        instanceInfo.pids.emplace_back(it.first);
    }
    info.runningMultiIntanceInfos.emplace_back(instanceInfo);
}
#endif // SUPPORT_CHILD_PROCESS

int32_t AppMgrServiceInner::GetProcessRunningInfosByUserId(std::vector<RunningProcessInfo> &info, int32_t userId)
{
    return appQueryHelper_.GetProcessRunningInfosByUserId(info, userId);
}

int32_t AppMgrServiceInner::GetProcessRunningInfosByAccessTokenId(uint32_t accessTokenId,
    std::vector<RunningProcessInfo> &info)
{
    return appQueryHelper_.GetProcessRunningInfosByAccessTokenId(accessTokenId, info);
}

int32_t AppMgrServiceInner::GetProcessRunningInformation(RunningProcessInfo &info)
{
    return appQueryHelper_.GetProcessRunningInformation(info);
}

int32_t AppMgrServiceInner::GetAllRenderProcesses(std::vector<RenderProcessInfo> &info)
{
    return appQueryHelper_.GetAllRenderProcesses(info);
}

#ifdef SUPPORT_CHILD_PROCESS
int AppMgrServiceInner::GetAllChildrenProcesses(std::vector<ChildProcessInfo> &info)
{
    return appQueryHelper_.GetAllChildrenProcesses(info);
}

int AppMgrServiceInner::GetSelfChildrenProcesses(std::vector<ChildProcessInfo> &info)
{
    return appQueryHelper_.GetSelfChildrenProcesses(info);
}

#endif // SUPPORT_CHILD_PROCESS

int32_t AppMgrServiceInner::NotifyMemoryLevel(int32_t level)
{
    TAG_LOGD(AAFwkTag::APPMGR, "start");

    bool isMemmgrCall = AAFwk::PermissionVerification::GetInstance()->CheckSpecificSystemAbilityAccessPermission(
        MEMMGR_PROC_NAME);
    if (!isMemmgrCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not %{public}s", MEMMGR_PROC_NAME);
        return ERR_INVALID_VALUE;
    }
    if (!(level >= OHOS::AppExecFwk::MemoryLevel::MEMORY_LEVEL_MODERATE &&
        level <= OHOS::AppExecFwk::MemoryLevel::MEMORY_LEVEL_BACKGROUND_CRITICAL)) {
        TAG_LOGE(AAFwkTag::APPMGR, "level value error");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }

    return appRunningManager_->NotifyMemoryLevel(level);
}

int32_t AppMgrServiceInner::NotifyProcMemoryLevel(const std::map<pid_t, MemoryLevel> &procLevelMap)
{
    TAG_LOGD(AAFwkTag::APPMGR, "start");

    bool isMemmgrCall = AAFwk::PermissionVerification::GetInstance()->CheckSpecificSystemAbilityAccessPermission(
        MEMMGR_PROC_NAME);
    auto isShellCall = AAFwk::PermissionVerification::GetInstance()->IsShellCall();
    auto isLocalDebugOtherAppsCall = AAFwk::PermissionVerification::GetInstance()->IsLocalDebugOtherAppsCall();
    bool isDevelopMode = system::GetBoolParameter(DEVELOPER_MODE_STATE, false);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    bool isShellOrLocalDebug = isShellCall || isLocalDebugOtherAppsCall;
    TAG_LOGD(AAFwkTag::APPMGR, "isShellCall %{public}d", isShellCall);
    if (!(isMemmgrCall || (isShellCall && isDevelopMode))) {
        if (isLocalDebugOtherAppsCall) {
            auto callingUserId = GetUserIdByUid(IPCSkeleton::GetCallingUid());
            std::map<pid_t, MemoryLevel> filteredMap;
            for (const auto &item : procLevelMap) {
                auto appRecord = appRunningManager_->GetAppRunningRecordByPid(item.first);
                if (appRecord == nullptr) {
                    TAG_LOGW(AAFwkTag::APPMGR, "isLocalDebugOtherAppsCall filter: pid:%{public}d appRecord null",
                        item.first);
                    continue;
                }
                if (GetUserIdByUid(appRecord->GetUid()) != callingUserId) {
                    TAG_LOGW(AAFwkTag::APPMGR, "isLocalDebugOtherAppsCall filter: pid:%{public}d not same user",
                        item.first);
                    continue;
                }
                filteredMap.emplace(item.first, item.second);
            }
            return appRunningManager_->NotifyProcMemoryLevel(filteredMap, isShellOrLocalDebug);
        }
        TAG_LOGE(AAFwkTag::APPMGR, "Permission check failed: callerToken is not %{public}s, isMemmgrCall=%{public}d, "
        "isShellCall=%{public}d, isDevelopMode=%{public}d", MEMMGR_PROC_NAME, isMemmgrCall, isShellCall, isDevelopMode);
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->NotifyProcMemoryLevel(procLevelMap, isShellOrLocalDebug);
}

int32_t AppMgrServiceInner::DumpHeapMemory(const int32_t pid, OHOS::AppExecFwk::MallocInfo &mallocInfo)
{
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");
        return ERR_INVALID_VALUE;
    }
    if (pid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid illegal");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->DumpHeapMemory(pid, mallocInfo);
}

int32_t AppMgrServiceInner::DumpJsHeapMemory(OHOS::AppExecFwk::JsHeapDumpInfo &info)
{
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");
        return ERR_INVALID_VALUE;
    }
    if (info.pid == 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid illegal");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->DumpJsHeapMemory(info);
}

int32_t AppMgrServiceInner::DumpJsHandleMap(OHOS::AppExecFwk::JsHandleMapInfo &info)
{
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");
        return ERR_INVALID_VALUE;
    }
    if (info.pid == 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid illegal");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->DumpJsHandleMap(info);
}

int32_t AppMgrServiceInner::DumpCjHeapMemory(OHOS::AppExecFwk::CjHeapDumpInfo &info)
{
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");
        return ERR_INVALID_VALUE;
    }
    if (info.pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid illegal");
        return ERR_INVALID_VALUE;
    }
    static std::mutex mutex_;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->DumpCjHeapMemory(info);
}

int32_t AppMgrServiceInner::DumpMem(OHOS::AppExecFwk::MemDumpInfo &info, sptr<IMemDumpCallback> callback)
{
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not SA");
        return ERR_INVALID_VALUE;
    }
    if (info.pid == 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid illegal");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return ERR_INVALID_VALUE;
    }
    return appRunningManager_->DumpMem(info, callback);
}

int32_t AppMgrServiceInner::ReportDumpMemResult(sptr<IMemDumpCallback> callback,
    const std::string &dumpResult)
{
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "callback is nullptr");
        return ERR_INVALID_VALUE;
    }
    callback->OnMemDumpDone(dumpResult);
    return ERR_OK;
}

#ifdef SUPPORT_CHILD_PROCESS
#endif // SUPPORT_CHILD_PROCESS
int32_t AppMgrServiceInner::GetSelfUIAbilityChildProcesses(std::vector<ChildProcessInfo> &infos)
{
    return appQueryHelper_.GetSelfUIAbilityChildProcesses(infos);
}

void AppMgrServiceInner::GetUIAbilityChildProcesses(const std::shared_ptr<AppRunningRecord> &appRecord,
    std::vector<ChildProcessInfo> &info)
{
    appQueryHelper_.GetUIAbilityChildProcesses(appRecord, info);
}

int32_t AppMgrServiceInner::KillProcessByPid(const pid_t pid, const std::string& reason, bool isKillPrecedeStart,
    int32_t recordId)
{
    if (AAFwk::AppUtils::GetInstance().IsForbidStart()) {
        TAG_LOGW(AAFwkTag::APPMGR, "forbid start: KillProcessByPid");
        return AAFwk::INNER_ERR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!ProcessUtil::ProcessExist(pid)) {
        TAG_LOGI(AAFwkTag::APPMGR, "null killProcessByPid, pid: %{public}d", pid);
        return AAFwk::ERR_KILL_PROCESS_NOT_EXIST;
    }
    std::string killReason = KILL_PROCESS_REASON_PREFIX + reason + ",callingPid=" +
        std::to_string(IPCSkeleton::GetCallingPid());
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord) {
        if (recordId != -1 && appRecord->GetRecordId() != recordId) {
            TAG_LOGE(AAFwkTag::APPMGR, "pid has been reused");
            return AAFwk::ERR_PID_HAS_BEEN_REUSED;
        }
        if (appRecord->GetExitReason() == EXIT_REASON_UNKNOWN) {
            appRecord->SetExitMsg(killReason);
        }
    }

    TAG_LOGI(AAFwkTag::APPMGR, "kill reason=%{public}s, %{public}d", reason.c_str(), pid);
    return KillProcessByPidInner(pid, reason, killReason, appRecord, isKillPrecedeStart);
}

void AppMgrServiceInner::SetKilledEventInfo(std::shared_ptr<AppRunningRecord> appRecord, AAFwk::EventInfo &eventInfo)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
    }
    eventInfo.pid = appRecord->GetPid();
    eventInfo.processName = appRecord->GetProcessName();
}

void AppMgrServiceInner::SendProcessKillEvent(std::shared_ptr<AppRunningRecord> appRecord,
    const std::string &defaultReason)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return;
    }
    std::string appRunningUniqueId = std::to_string(appRecord->GetAppRunningUniqueId());
    AAFwk::EventInfo eventInfo;
    SetKilledEventInfo(appRecord, eventInfo);
    int32_t killId = appRecord->GetKillId() == DEFAULT_KILL_ID ?
        HiviewDFX::ProcessKillReason::KillEventId::REASON_APP_EXIT : appRecord->GetKillId();
    std::string newReason = appRecord->GetKillReason().empty() ? defaultReason : appRecord->GetKillReason();
    int32_t callingPid = appRecord->GetKillCallerPid();
    std::string callingProcessName = appRecord->GetKillCallerProcessName();
    std::string bundleName = appRecord->GetBundleName();
    bool foreground = appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND ||
        appRecord->GetState() == ApplicationState::APP_STATE_FOCUS;
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_TERMINATE, HISYSEVENT_BEHAVIOR, eventInfo);
    auto hisyseventReport = std::make_shared<AAFwk::HisyseventReport>(PROCESS_KILL_EXIT_PARAM);
    hisyseventReport->InsertParam(EVENT_KEY_PID, std::to_string(eventInfo.pid));
    hisyseventReport->InsertParam(EVENT_KEY_PROCESS_NAME, eventInfo.processName);
    hisyseventReport->InsertParam(EVENT_KEY_MESSAGE, newReason);
    hisyseventReport->InsertParam(EVENT_KEY_REASON, newReason);
    hisyseventReport->InsertParam(EVENT_KEY_FOREGROUND, foreground);
    hisyseventReport->InsertParam("APP_RUNNING_UNIQUE_ID", appRunningUniqueId);
    hisyseventReport->InsertParam(EVENT_KEY_KILL_ID, killId);
    hisyseventReport->InsertParam(EVENT_KEY_CALLING_PID, callingPid);
    hisyseventReport->InsertParam(EVENT_KEY_CALLING_PROCESS_NAME, callingProcessName);
    hisyseventReport->InsertParam(EVENT_KEY_BUNDLE_NAME, bundleName);
    int result = hisyseventReport->Report("FRAMEWORK", "PROCESS_KILL", HISYSEVENT_FAULT);
    TAG_LOGW(AAFwkTag::APPMGR, "hisysevent write result=%{public}d, send event [FRAMEWORK,PROCESS_KILL], pid="
        "%{public}d, processName=%{public}s, msg=%{public}s, reason=%{public}s, FOREGROUND=%{public}d,"
        " appRunningUniqueId=%{public}s, killId=%{public}d, callingPid=%{public}d, callingProcessName=%{public}s,"
        " bundleName=%{public}s",
        result, eventInfo.pid, eventInfo.processName.c_str(),
        newReason.c_str(), newReason.c_str(), foreground, appRunningUniqueId.c_str(), killId,
        callingPid, callingProcessName.c_str(), bundleName.c_str());
}

int32_t AppMgrServiceInner::KillProcessByPidInner(const pid_t pid, const std::string& reason,
    const std::string& killReason, std::shared_ptr<AppRunningRecord> appRecord, bool isKillPrecedeStart)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    AAFwk::RecordCostTimeUtil timeRecord("KillProcessByPidInner");
    int32_t ret = -1;
    if (pid > 0) {
        if (CheckIsThreadInFoundation(pid)) {
            TAG_LOGI(AAFwkTag::APPMGR, "don't kill pid %{public}d", pid);
            return AAFwk::ERR_KILL_FOUNDATION_UID;
        }
        ret = kill(pid, SIGNAL_KILL);
        if (ret == -1 && errno == ESRCH) {
            TAG_LOGW(AAFwkTag::APPMGR, "kill process not exist, pid=%{public}d", pid);
            return AAFwk::ERR_KILL_PROCESS_NOT_EXIST;
        }
        if (reason == "OnRemoteDied") {
            TAG_LOGW(AAFwkTag::APPMGR, "application is dead, double check, pid=%{public}d", pid);
        } else {
            TAG_LOGW(AAFwkTag::APPMGR, "kill pid %{public}d, ret:%{public}d, %{public}s",
                pid, ret, killReason.c_str());
        }
    }
    if (!appRecord) {
        TAG_LOGW(AAFwkTag::APPMGR, "nullptr");
        return ret;
    }
    AppExecFwk::AppfreezeManager::GetInstance()->InsertKillThread(ret, pid, appRecord->GetUid(),
        appRecord->GetBundleName());
    appRecord->SetKillReason(reason);
    appRecord->SetIsKillPrecedeStart(isKillPrecedeStart);
    if (ret >= 0) {
        AddToKillProcessMap(appRecord->GetProcessName());
    }
    DelayedSingleton<CacheProcessManager>::GetInstance()->OnProcessKilled(appRecord);
    return ret;
}

void AppMgrServiceInner::AddToKillProcessMap(const std::string &processName)
{
    std::lock_guard lock(killedProcessMapLock_);
    int64_t killTime = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::
        system_clock::now().time_since_epoch()).count();
    killedProcessMap_.emplace(killTime, processName);
}

bool AppMgrServiceInner::CheckIsThreadInFoundation(pid_t pid)
{
    std::ostringstream pathBuilder;
    pathBuilder << PROC_SELF_TASK_PATH << pid;
    std::string path = pathBuilder.str();
    TAG_LOGD(AAFwkTag::APPMGR, "CheckIsThreadInFoundation path:%{public}s", path.c_str());
    return access(path.c_str(), F_OK) == 0;
}

bool AppMgrServiceInner::WaitForRemoteProcessExit(std::list<pid_t> &pids, const int64_t startTime)
{
    int64_t delayTime = SystemTimeMillisecond() - startTime;
    if (ProcessUtil::CheckAllProcessExit(pids)) {
        return true;
    }
    while (delayTime < KILL_PROCESS_TIMEOUT_MICRO_SECONDS) {
        usleep(KILL_PROCESS_DELAYTIME_MICRO_SECONDS);
        if (ProcessUtil::CheckAllProcessExit(pids)) {
            return true;
        }
        delayTime = SystemTimeMillisecond() - startTime;
    }
    return false;
}

bool AppMgrServiceInner::WaitForRemoteProcessExit(std::list<SimpleProcessInfo> &processInfos, const int64_t startTime)
{
    int64_t delayTime = SystemTimeMillisecond() - startTime;
    if (ProcessUtil::CheckAllProcessExit(processInfos)) {
        return true;
    }
    while (delayTime < KILL_PROCESS_TIMEOUT_MICRO_SECONDS) {
        usleep(KILL_PROCESS_DELAYTIME_MICRO_SECONDS);
        if (ProcessUtil::CheckAllProcessExit(processInfos)) {
            return true;
        }
        delayTime = SystemTimeMillisecond() - startTime;
    }
    return false;
}

int64_t AppMgrServiceInner::SystemTimeMillisecond()
{
    struct timespec t;
    t.tv_sec = 0;
    t.tv_nsec = 0;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)((t.tv_sec) * NANOSECONDS + t.tv_nsec) / MICROSECONDS;
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::GetAppRunningRecordByPid(const pid_t pid) const
{
    return appQueryHelper_.GetAppRunningRecordByPid(pid);
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::CreateAppRunningRecord(
    std::shared_ptr<AbilityRuntime::LoadParam> loadParam, std::shared_ptr<ApplicationInfo> appInfo,
    std::shared_ptr<AbilityInfo> abilityInfo, const std::string &processName, const BundleInfo &bundleInfo,
    const HapModuleInfo &hapModuleInfo, std::shared_ptr<AAFwk::Want> want, bool isKia)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (want != nullptr && (want->GetBoolParam(DEBUG_APP, false) || want->GetBoolParam(NATIVE_DEBUG, false) ||
        want->GetBoolParam(DEBUG_FROM, false))) {
        if (appInfo != nullptr && appInfo->appProvisionType != AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG) {
            TAG_LOGE(AAFwkTag::APPMGR, "release app not support debug");
            return nullptr;
        }
    }
    if (!appRunningManager_ || loadParam == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager or loadParam null");
        return nullptr;
    }
    std::shared_ptr<AppRunningRecord> appRecord = nullptr;
    if (abilityInfo && AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
        appRecord = appRunningManager_->CreateAppRunningRecord(
            appInfo, processName, bundleInfo, loadParam->instanceKey, loadParam->customProcessFlag);
    } else {
        appRecord = appRunningManager_->CreateAppRunningRecord(
            appInfo, processName, bundleInfo, loadParam->instanceKey, abilityInfo ? abilityInfo->process : "");
    }

    CHECK_POINTER_AND_RETURN_VALUE(appRecord, nullptr);
    appRecord->SetProcessAndExtensionType(abilityInfo, loadParam->extensionProcessMode);
    appRecord->SetKeepAliveEnableState(bundleInfo.isKeepAlive);
    appRecord->SetKeepAliveDkv(loadParam->isKeepAlive);
    appRecord->SetMainElementRunning(loadParam->isMainElementRunning);
    appRecord->SetKeepAliveAppService(loadParam->isKeepAliveAppService);
    appRecord->SetStartedByCallStatus(loadParam->byCallStatus);
    appRecord->SetEmptyKeepAliveAppState(false);
    appRecord->SetTaskHandler(taskHandler_);
    appRecord->SetEventHandler(eventHandler_);
    appRecord->AddModule(appInfo, abilityInfo, loadParam->token, hapModuleInfo, want, loadParam->abilityRecordId);
    appRecord->SetIsKia(isKia);
    SetAppRunningRecordStrictMode(appRecord, loadParam);
    if (want) {
        appRecord->SetStartupTaskData(*want);
        appRecord->SetDebugApp(want->GetBoolParam(DEBUG_APP, false));
        appRecord->SetNativeDebug(want->GetBoolParam("nativeDebug", false));
        appRecord->SetDebugFromLocal(want->GetBoolParam(DEBUG_FROM, false));
        if (want->GetBoolParam(COLD_START, false)) {
            appRecord->SetDebugApp(true);
        }
        appRecord->SetPerfCmd(want->GetStringParam(PERF_CMD));
        appRecord->SetErrorInfoEnhance(want->GetBoolParam(ERROR_INFO_ENHANCE, false));
        appRecord->SetMultiThread(want->GetBoolParam(MULTI_THREAD, false));
        int32_t appIndex = 0;
        if (want->HasParameter(DLP_INDEX)) {
            int32_t defaultAppIndex = 0;
            auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
            bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
            appIndex = want->GetIntParam(DLP_INDEX, defaultAppIndex);
        } else {
            appIndex = abilityInfo->appIndex;
        }
        appRecord->SetAppIndex(appIndex);
        if (loadParam->isGamePrelaunch) {
            appRecord->SetPreloadMode(AppExecFwk::PreloadMode::GAME_PRELAUNCH);
        }
#ifdef WITH_DLP
        appRecord->SetSecurityFlag(want->GetBoolParam(DLP_PARAMS_SECURITY_FLAG, false));
#endif // WITH_DLP
        appRecord->SetRequestProcCode(want->GetIntParam(Want::PARAM_RESV_REQUEST_PROC_CODE, 0));
        appRecord->SetCallerPid(want->GetIntParam(Want::PARAM_RESV_CALLER_PID, -1));
        appRecord->SetCallerUid(want->GetIntParam(Want::PARAM_RESV_CALLER_UID, -1));
        appRecord->SetCallerTokenId(want->GetIntParam(Want::PARAM_RESV_CALLER_TOKEN, -1));
        appRecord->SetAssignTokenId(want->GetIntParam("specifyTokenId", 0));
        appRecord->SetNativeStart(want->GetBoolParam("native", false));
        appRecord->SetDebugFromLocal(want->GetBoolParam(DEBUG_FROM, false));
    }
    return appRecord;
}

void AppMgrServiceInner::SetAppRunningRecordStrictMode(std::shared_ptr<AppRunningRecord> appRecord,
    std::shared_ptr<AbilityRuntime::LoadParam> loadParam)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    CHECK_POINTER_AND_RETURN_LOG(loadParam, "loadParam is null");
    appRecord->SetStrictMode(loadParam->extensionLoadParam.strictMode);
    appRecord->SetNetworkEnableFlags(loadParam->extensionLoadParam.networkEnableFlags);
    appRecord->SetSAEnableFlags(loadParam->extensionLoadParam.saEnableFlags);
}

void AppMgrServiceInner::TerminateAbility(const sptr<IRemoteObject> &token, bool clearMissionFlag)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "Terminate ability come.");
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "terminateAbility token null");
        return;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "terminateAbility app unexist");
        return;
    }

    RemoveUIExtensionBindItem(appRecord, token);
    RemoveUIExtensionLauncherItem(appRecord, token);

    if (appRunningManager_) {
        std::shared_ptr<AppMgrServiceInner> appMgrServiceInner = shared_from_this();
        appRunningManager_->TerminateAbility(token, clearMissionFlag, appMgrServiceInner);
        if (appRecord->IsTerminating() && appRunningManager_->CheckAppRunningRecordIsLast(appRecord)) {
            TAG_LOGD(AAFwkTag::APPMGR, "clear uri permission");
            appRecord->UnSetPolicy();
        }
    }
}

void AppMgrServiceInner::UpdateAbilityState(const sptr<IRemoteObject> &token, const AbilityState state,
    bool isFromScreenOffBackground, const UiAbilityLastCallerInfo &callerInfo)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "state %{public}d, isFromScreenOffBackground:%{public}d",
        static_cast<int32_t>(state), isFromScreenOffBackground);
    CHECK_POINTER_AND_RETURN_LOG(token, "token null");
    if (state == AbilityState::ABILITY_STATE_FOREGROUND) {
        AbilityRuntime::FreezeUtil::GetInstance().AppendLifecycleEvent(token, "ServiceInner::UpdateAbilityState");
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "app unexist");
    if (appRecord->IsPreForeground() && state == AbilityState::ABILITY_STATE_FOREGROUND) {
        appRecord->SetPreForeground(false);
        appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessPreForegroundChanged(appRecord);
    }
    auto abilityRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (!abilityRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "can't find record");
        return;
    }
    if (state == abilityRecord->GetState()) {
        TAG_LOGE(AAFwkTag::APPMGR, "current state is already");
        OnAbilityStateChanged(abilityRecord, state);
        return;
    }
    auto abilityInfo = abilityRecord->GetAbilityInfo();
    CHECK_POINTER_AND_RETURN_LOG(abilityInfo, "abilityInfo null");
    if (abilityInfo->type == AppExecFwk::AbilityType::SERVICE &&
        (state == AbilityState::ABILITY_STATE_CREATE ||
        state == AbilityState::ABILITY_STATE_TERMINATED ||
        state == AbilityState::ABILITY_STATE_CONNECTED ||
        state == AbilityState::ABILITY_STATE_DISCONNECTED)) {
        TAG_LOGI(AAFwkTag::APPMGR, "state:%{public}d", static_cast<int32_t>(state));
        appRecord->StateChangedNotifyObserver(abilityRecord, static_cast<int32_t>(state), true, false);
        return;
    }
    if (state > AbilityState::ABILITY_STATE_BACKGROUND || state < AbilityState::ABILITY_STATE_FOREGROUND) {
        TAG_LOGE(AAFwkTag::APPMGR, "state is not foreground or background");
        return;
    }
    if (state == AbilityState::ABILITY_STATE_FOREGROUND) {
        ReportAbilityStartInfoForSpecified(appRecord, *abilityInfo);
    }
    appRecord->UpdateAbilityState(token, state, isFromScreenOffBackground, callerInfo);
    CheckCleanAbilityByUserRequest(appRecord, abilityRecord, state);
    CheckCleanAbilityByLowMem(appRecord, abilityRecord, state);
}

void AppMgrServiceInner::NotifyGamePrelaunchForeground(const sptr<IRemoteObject> &token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "NotifyGamePrelaunchForeground called");
    CHECK_POINTER_AND_RETURN_LOG(token, "token null");
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "app unexist");
    if (appRecord->GetPreloadMode() != PreloadMode::GAME_PRELAUNCH) {
        TAG_LOGD(AAFwkTag::APPMGR, "not game prelaunch, bundle:%{public}s", appRecord->GetBundleName().c_str());
        return;
    }

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnGamePrelaunchForegroundChanged(appRecord);
    appRecord->SetPreloadMode(PreloadMode::PRELOAD_NONE);
}

void AppMgrServiceInner::UpdateExtensionState(const sptr<IRemoteObject> &token, const ExtensionState state)
{
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "app unexist");
        return;
    }
    auto abilityRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (!abilityRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "can't find record");
        return;
    }
    appRecord->StateChangedNotifyObserver(abilityRecord, static_cast<int32_t>(state), false, false);
}

void AppMgrServiceInner::OnStop()
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return;
    }

    appRunningManager_->ClearAllClearMissionTerminatingAppRecords();
    appRunningManager_->ClearAppRunningRecordMap();
    CloseAppSpawnConnection();
}

ErrCode AppMgrServiceInner::OpenAppSpawnConnection()
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return ERR_INVALID_VALUE;
    }

    if (remoteClientManager_->GetSpawnClient()) {
        return remoteClientManager_->GetSpawnClient()->OpenConnection();
    }
    return ERR_APPEXECFWK_BAD_APPSPAWN_CLIENT;
}

void AppMgrServiceInner::CloseAppSpawnConnection() const
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return;
    }

    if (remoteClientManager_->GetSpawnClient()) {
        remoteClientManager_->GetSpawnClient()->CloseConnection();
    }
}

SpawnConnectionState AppMgrServiceInner::QueryAppSpawnConnectionState() const
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return SpawnConnectionState::STATE_NOT_CONNECT;
    }

    if (remoteClientManager_->GetSpawnClient()) {
        return remoteClientManager_->GetSpawnClient()->QueryConnectionState();
    }
    return SpawnConnectionState::STATE_NOT_CONNECT;
}

void AppMgrServiceInner::SetAppSpawnClient(std::shared_ptr<AppSpawnClient> spawnClient)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return;
    }

    remoteClientManager_->SetSpawnClient(std::move(spawnClient));
}

void AppMgrServiceInner::SetBundleManagerHelper(const std::shared_ptr<BundleMgrHelper> &bundleMgrHelper)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return;
    }

    remoteClientManager_->SetBundleManagerHelper(bundleMgrHelper);
}

void AppMgrServiceInner::RegisterAppStateCallback(const sptr<IAppStateCallback>& callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (callback != nullptr) {
        std::lock_guard lock(appStateCallbacksLock_);
        TAG_LOGI(AAFwkTag::APPMGR, "RegisterAppStateCallback");
        appStateCallbacks_.push_back(
            AppStateCallbackWithUserId { callback, GetUserIdByUid(IPCSkeleton::GetCallingUid()) });
        auto remoteObjedct = callback->AsObject();
        if (remoteObjedct) {
            remoteObjedct->AddDeathRecipient(
                sptr<AppStateCallbackDeathRecipient>(new AppStateCallbackDeathRecipient(weak_from_this())));
        }
    }
}

void AppMgrServiceInner::RegisterTaskStateCallback(const sptr<ITaskStateCallback> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "callback null");
        return;
    }
    TaskManagerService::GetInstance().SetTaskStateCallback(callback);
}

void AppMgrServiceInner::RemoveDeadAppStateCallback(const wptr<IRemoteObject> &remote)
{
    auto remoteObject = remote.promote();
    if (remoteObject == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteObject null");
        return;
    }

    std::lock_guard lock(appStateCallbacksLock_);
    for (auto it = appStateCallbacks_.begin(); it != appStateCallbacks_.end(); ++it) {
        auto callback = (*it).callback;
        if (callback && callback->AsObject() == remoteObject) {
            TAG_LOGI(AAFwkTag::APPMGR, "RemoveDeadAppStateCallback");
            appStateCallbacks_.erase(it);
            break;
        }
    }
}

int32_t AppMgrServiceInner::SetGameSAPrelaunch(const sptr<IRemoteObject> &token, bool isGameSAPreLaunch)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return ERR_INVALID_VALUE;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord unexist");
        return ERR_INVALID_VALUE;
    }
    if (isGameSAPreLaunch) {
        appRecord->SetPreloadMode(AppExecFwk::PreloadMode::GAME_PRELAUNCH);
    } else {
        appRecord->SetPreloadMode(AppExecFwk::PreloadMode::PRELOAD_NONE);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "SetGameSAPrelaunch PreloadMode is %{public}d", appRecord->GetPreloadMode());
    return ERR_OK;
}

void AppMgrServiceInner::KillProcessByAbilityToken(const sptr<IRemoteObject> &token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord unexist");
        return;
    }

    // before exec ScheduleProcessSecurityExit return
    // The resident process won't let him die
    if (appRecord->IsKeepAliveApp() && IsMemorySizeSufficient()) {
        return;
    }

    pid_t pid = appRecord->GetPid();
    if (pid > 0) {
        std::list<pid_t> pids;
        pids.push_back(pid);
        appRecord->ScheduleProcessSecurityExit();
        if (!WaitForRemoteProcessExit(pids, SystemTimeMillisecond())) {
            int32_t result = KillProcessByPid(pid, "KillProcessByAbilityToken");
            if (result < 0) {
                TAG_LOGE(AAFwkTag::APPMGR, "killProcessByAbilityToken kill process fail");
                return;
            }
        }
    }
}

void AppMgrServiceInner::KillProcessesByUserId(int32_t userId, bool isNeedSendAppSpawnMsg,
    sptr<AAFwk::IUserCallback> callback)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    int32_t result = ERR_OK;
    int64_t startTime = SystemTimeMillisecond();
    if (callback == nullptr) {
        std::list<pid_t> pids;
        if (!appRunningManager_->GetPidsByUserId(userId, pids)) {
            TAG_LOGI(AAFwkTag::APPMGR, "process corresponding uId unstart");
            if (isNeedSendAppSpawnMsg) {
                TAG_LOGI(AAFwkTag::APPMGR, "developer mode, send uninstall debug hap messages");
                SendAppSpawnUninstallDebugHapMsg(userId);
            }
            return;
        }
        result = WaitProcessesExitAndKill(pids, startTime, "KillProcessesByUserId");
    } else {
        // for logout user to callback
        std::list<SimpleProcessInfo> processInfos;
        if (!appRunningManager_->GetProcessInfosByUserId(userId, processInfos)) {
            TAG_LOGI(AAFwkTag::APPMGR, "process corresponding uId unstart");
            callback->OnUserCmdDone(userId, ERR_OK);
            if (isNeedSendAppSpawnMsg) {
                TAG_LOGI(AAFwkTag::APPMGR, "developer mode, send uninstall debug hap messages");
                SendAppSpawnUninstallDebugHapMsg(userId);
            }
            return;
        }
        result = WaitProcessesExitAndKill(processInfos, startTime, "KillProcessesByUserId", userId, callback);
    }
    if (result == ERR_OK && isNeedSendAppSpawnMsg) {
        TAG_LOGI(AAFwkTag::APPMGR, "developer mode, send uninstall debug hap messages");
        SendAppSpawnUninstallDebugHapMsg(userId);
    }
}

int32_t AppMgrServiceInner::KillProcessesInBatch(const std::vector<int32_t> &pids)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    if (!AAFwk::PermissionVerification::GetInstance()->VerifyCallingPermission(
        AAFwk::PermissionConstants::PERMISSION_KILL_APP_PROCESSES)) {
        TAG_LOGE(AAFwkTag::APPMGR, "verify permission failed.");
        return ERR_PERMISSION_DENIED;
    }
    if (!AAFwk::AppUtils::GetInstance().IsStartOptionsWithAnimation()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not supported.");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    for (const auto& pid: pids) {
        auto appRecord = GetAppRunningRecordByPid(pid);
        if (appRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
            continue;
        }
        std::string callerKey = std::to_string(pid) + ":" + std::to_string(appRecord->GetUid());
        KillingProcessManager::GetInstance().AddKillingCallerKey(callerKey);
        (void)KillProcessByPid(pid, "KillProcessesInBatch");
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::KillSubProcessBypidInner(const pid_t pid, const std::string &reason,
    AAFwk::EventInfo &eventInfo)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t ret = -1;
    if (!ProcessUtil::ProcessExist(pid) || pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid: %{public}d", pid);
        return AAFwk::ERR_KILL_PROCESS_NOT_EXIST;
    }
    if (CheckIsThreadInFoundation(pid)) {
        TAG_LOGI(AAFwkTag::APPMGR, "don't kill pid %{public}d", pid);
        return AAFwk::ERR_KILL_FOUNDATION_UID;
    }
    ret = kill(pid, SIGNAL_KILL);
    if (ret < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "Kill pid %{public}d err: %{public}d", pid, ret);
    }

    std::string killReason = KILL_SUB_PROCESS_REASON_PREFIX + reason;
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_TERMINATE, HISYSEVENT_BEHAVIOR, eventInfo);
    auto hisyseventReport = std::make_shared<AAFwk::HisyseventReport>(4);
    hisyseventReport->InsertParam(EVENT_KEY_PID, std::to_string(eventInfo.pid));
    hisyseventReport->InsertParam(EVENT_KEY_PROCESS_NAME, eventInfo.processName);
    hisyseventReport->InsertParam(EVENT_KEY_MESSAGE, killReason);
    hisyseventReport->InsertParam(EVENT_KEY_REASON, reason);
    int result = hisyseventReport->Report("FRAMEWORK", "PROCESS_KILL", HISYSEVENT_FAULT);
    TAG_LOGW(AAFwkTag::APPMGR, "hisysevent write result=%{public}d, send event [FRAMEWORK,PROCESS_KILL], pid="
        "%{public}d, processName=%{public}s, msg=%{public}s, reason=%{public}s, ret=%{public}d",
        result, pid, eventInfo.processName.c_str(), killReason.c_str(), killReason.c_str(), ret);
    return ret;
}

int32_t AppMgrServiceInner::KillSubProcessBypid(const pid_t pid, const std::string &reason)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t ret = ERR_OK;
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }
    // get render record
    auto appRecord = appRunningManager_->GetAppRunningRecordByRenderPid(pid);
    if (appRecord) {
        auto renderRecord = appRecord->GetRenderRecordByPid(pid);
        if (renderRecord) {
            AAFwk::EventInfo renderEventInfo;
            renderEventInfo.pid = renderRecord->GetPid();
            renderEventInfo.processName = renderRecord->GetProcessName();
            return KillSubProcessBypidInner(pid, reason, renderEventInfo);
        }
    }
    // get child process
#ifdef SUPPORT_CHILD_PROCESS
    appRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(pid);
    if (appRecord) {
        auto childRecordMap = appRecord->GetChildProcessRecordMap();
        auto iter = childRecordMap.find(pid);
        if (iter != childRecordMap.end()) {
            auto childProcessRecord = iter->second;
            if (childProcessRecord) {
                AAFwk::EventInfo childEventInfo;
                childEventInfo.pid = childProcessRecord->GetPid();
                childEventInfo.processName = childProcessRecord->GetProcessName();
                return KillSubProcessBypidInner(pid, reason, childEventInfo);
            }
        }
    }
#endif
    // get child record process
    appRecord = appRunningManager_->GetAppRunningRecordByChildRecordPid(pid);
    if (appRecord) {
        auto childAppRecordMap = appRecord->GetChildAppRecordMap();
        auto it = childAppRecordMap.find(pid);
        if (it != childAppRecordMap.end()) {
            auto weakChildAppRecord = it->second;
            auto childAppRecord = weakChildAppRecord.lock();
            if (childAppRecord) {
                AAFwk::EventInfo childRecordEventInfo;
                childRecordEventInfo.pid = childAppRecord->GetPid();
                childRecordEventInfo.processName = childAppRecord->GetProcessName();
                return KillSubProcessBypidInner(pid, reason, childRecordEventInfo);
            }
        }
    }

    return ERR_OK;
}

int32_t AppMgrServiceInner::KillProcessesByPids(const std::vector<int32_t> &pids, const std::string &reason,
    bool subProcess, bool isKillPrecedeStart)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t ret = ERR_OK;
    for (const auto& pid: pids) {
        auto appRecord = GetAppRunningRecordByPid(pid);
        if (appRecord != nullptr) {
            ret = KillProcessByPid(pid, reason, isKillPrecedeStart);
            if (ret != ERR_OK) {
                TAG_LOGW(AAFwkTag::APPMGR, "fail, pid:%{public}d", pid);
                return ret;
            }
            continue;
        }
        if (!subProcess) {
            continue;
        }
        ret = KillSubProcessBypid(pid, reason);
        if (ret != ERR_OK) {
            TAG_LOGW(AAFwkTag::APPMGR, "KillSubProcessBypid fail, pid:%{public}d, ret:%{public}d", pid, ret);
            return ret;
        }
    }
    return ret;
}

void AppMgrServiceInner::AttachPidToParent(const sptr<IRemoteObject> &token, const sptr<IRemoteObject> &callerToken)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityRecord null");
        return;
    }
    auto pid = appRecord->GetPid();
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid");
        return;
    }
    auto callRecord = GetAppRunningRecordByAbilityToken(callerToken);
    if (callRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "callRecord null");
        auto result = KillProcessByPid(pid, "AttachPidToParent");
        if (result < 0) {
            TAG_LOGW(AAFwkTag::APPMGR, "fail, pid: %{public}d", pid);
        }
        return;
    }
    appRecord->SetParentAppRecord(callRecord);
    callRecord->AddChildAppRecord(pid, appRecord);
}

void AppMgrServiceInner::StartAbility(sptr<IRemoteObject> token, sptr<IRemoteObject> preToken,
    std::shared_ptr<AbilityInfo> abilityInfo, std::shared_ptr<AppRunningRecord> appRecord,
    const HapModuleInfo &hapModuleInfo, std::shared_ptr<AAFwk::Want> want, int32_t abilityRecordId)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    CHECK_POINTER_AND_RETURN_LOG(abilityInfo, "abilityInfo null");
    TAG_LOGI(AAFwkTag::PROCESSMGR, "start %{public}s/%{public}s",
        abilityInfo->bundleName.c_str(), abilityInfo->name.c_str());
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (want) {
#ifdef WITH_DLP
        want->SetParam(DLP_PARAMS_SECURITY_FLAG, appRecord->GetSecurityFlag());
#endif // WITH_DLP

        auto isDebugApp = want->GetBoolParam(DEBUG_APP, false);
        if (isDebugApp && !appRecord->IsDebugApp()) {
            ProcessAppDebug(appRecord, isDebugApp);
        }
    }

    auto ability = appRecord->GetAbilityRunningRecordByToken(token);
    if (abilityInfo->launchMode == LaunchMode::SINGLETON && ability != nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "can't add same ability");
        return;
    }

    if (ability && preToken) {
        TAG_LOGE(AAFwkTag::APPMGR, "ability already start");
        return;
    }

    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo->applicationInfo);
    appRecord->AddModule(appInfo, abilityInfo, token, hapModuleInfo, want, abilityRecordId);
    auto moduleRecord = appRecord->GetModuleRecordByModuleName(appInfo->bundleName, hapModuleInfo.moduleName);
    if (!moduleRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "add moduleRecord fail");
        return;
    }

    ability = moduleRecord->GetAbilityRunningRecordByToken(token);
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPMGR, "add ability fail");
        return;
    }

    ApplicationState appState = appRecord->GetState();
    if (appState == ApplicationState::APP_STATE_CREATE) {
        TAG_LOGE(AAFwkTag::APPMGR, "don't launch ability, bundleName:%{public}s, ability:%{public}s",
            appInfo->bundleName.c_str(), abilityInfo->name.c_str());
        return;
    }
    appRecord->LaunchAbility(ability);
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::GetAppRunningRecordByAbilityToken(
    const sptr<IRemoteObject> &abilityToken) const
{
    return appQueryHelper_.GetAppRunningRecordByAbilityToken(abilityToken);
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::GetTerminatingAppRunningRecord(
    const sptr<IRemoteObject> &token) const
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return nullptr;
    }
    return appRunningManager_->GetTerminatingAppRunningRecord(token);
}

void AppMgrServiceInner::AbilityTerminated(const sptr<IRemoteObject> &token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "Terminate ability come.");
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return;
    }

    auto appRecord = appRunningManager_->GetTerminatingAppRunningRecord(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord unexist");
        return;
    }

    appRecord->AbilityTerminated(token);
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::GetAppRunningRecordByAppRecordId(const int32_t recordId) const
{
    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager null");
        return nullptr;
    }
    const auto&& appRunningRecordMap = appRunningManager_->GetAppRunningRecordMap();
    const auto& iter = appRunningRecordMap.find(recordId);
    return iter != appRunningRecordMap.end() ? iter->second : nullptr;
}

void AppMgrServiceInner::OnAppStateChanged(
    const std::shared_ptr<AppRunningRecord> &appRecord,
    const ApplicationState state,
    bool needNotifyApp,
    bool isFromWindowFocusChanged, bool isByCall)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "OnAppStateChanged begin, bundleName is %{public}s, state:%{public}d",
        appRecord->GetBundleName().c_str(), static_cast<int32_t>(state));
    {
        std::lock_guard lock(appStateCallbacksLock_);
        for (const auto &item : appStateCallbacks_) {
            if (item.callback != nullptr) {
                item.callback->OnAppStateChanged(WrapAppProcessData(appRecord, state, isFromWindowFocusChanged));
            }
        }
    }

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnAppStateChanged(
        appRecord, state, needNotifyApp, isFromWindowFocusChanged, isByCall);
}

void AppMgrServiceInner::OnAppStarted(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityobject null");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "OnAppStarted begin, bundleName is %{public}s, pid:%{public}d",
        appRecord->GetBundleName().c_str(), appRecord->GetPid());

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnAppStarted(appRecord);
}

void AppMgrServiceInner::OnAppStopped(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityObject null");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "OnAppStopped begin, bundleName is %{public}s, pid:%{public}d",
        appRecord->GetBundleName().c_str(), appRecord->GetPid());

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnAppStopped(appRecord);
}

AppProcessData AppMgrServiceInner::WrapAppProcessData(const std::shared_ptr<AppRunningRecord> &appRecord,
    const ApplicationState state, bool isFromWindowFocusChanged)
{
    AppProcessData processData;
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, processData);
    auto appInfoList = appRecord->GetAppInfoList();
    for (const auto &list : appInfoList) {
        AppData data;
        if (!list) {
            continue;
        }
        data.appName = list->name;
        data.uid = list->uid;
        processData.appDatas.push_back(data);
    }
    processData.processName = appRecord->GetProcessName();
    processData.pid = appRecord->GetPid();
    processData.appState = state;
    processData.isFocused = appRecord->GetFocusFlag();
    processData.appIndex = appRecord->GetAppIndex();
    processData.instanceKey = appRecord->GetInstanceKey();
    processData.bundleName = appRecord->GetBundleName();
    processData.isFromWindowFocusChanged = isFromWindowFocusChanged;
    processData.uid = appRecord->GetUid();
    auto renderRecordMap = appRecord->GetRenderRecordMap();
    if (!renderRecordMap.empty()) {
        for (auto iter : renderRecordMap) {
            auto renderRecord = iter.second;
            if (renderRecord != nullptr) {
                processData.renderPids.emplace_back(renderRecord->GetPid());
            }
        }
    }
    return processData;
}

void AppMgrServiceInner::OnAbilityStateChanged(
    const std::shared_ptr<AbilityRunningRecord> &ability, const AbilityState state)
{
    if (!ability) {
        TAG_LOGE(AAFwkTag::APPMGR, "ability null");
        return;
    }
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->OnAbilityRequestDone(ability->GetToken(), state);
        }
    }
}

void AppMgrServiceInner::StateChangedNotifyObserver(const AbilityStateData abilityStateData, bool isAbility,
    bool isFromWindowFocusChanged, BundleType bundleType)
{
    DelayedSingleton<AppStateObserverManager>::GetInstance()->StateChangedNotifyObserver(
        abilityStateData, isAbility, isFromWindowFocusChanged, bundleType);
}

int32_t AppMgrServiceInner::StartPerfProcessByStartMsg(AppSpawnStartMsg &startMsg,
    const std::string& perfCmd, const std::string& debugCmd, bool isSandboxApp)
{
    if (!remoteClientManager_ || !remoteClientManager_->GetSpawnClient()) {
        TAG_LOGE(AAFwkTag::APPMGR, "appSpawnClient null");
        return ERR_NO_INIT;
    }
    if (perfCmd.empty() && debugCmd.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "perfCmd is empty");
        return ERR_INVALID_OPERATION;
    }

    startMsg.code = static_cast<int32_t>(MSG_SPAWN_NATIVE_PROCESS);
    if (!isSandboxApp) {
        TAG_LOGD(AAFwkTag::APPMGR, "debuggablePipe sandbox: false.");
        startMsg.flags |= (START_FLAG_BASE << StartFlags::NO_SANDBOX);
    } else {
        TAG_LOGI(AAFwkTag::APPMGR, "debuggablePipe sandbox: true");
        startMsg.flags |= (START_FLAG_BASE << StartFlags::APP_FLAGS_DEBUGSERVER);
    }
    if (!perfCmd.empty()) {
        startMsg.renderParam = perfCmd;
        TAG_LOGI(AAFwkTag::APPMGR, "debuggablePipe perfCmd:%{public}s", perfCmd.c_str());
    } else {
        startMsg.renderParam = debugCmd;
        TAG_LOGI(AAFwkTag::APPMGR, "debuggablePipe debugCmd:%{public}s", debugCmd.c_str());
    }
    pid_t pid = 0;
    auto errCode = remoteClientManager_->GetSpawnClient()->StartProcess(startMsg, pid);
    if (FAILED(errCode)) {
        TAG_LOGE(AAFwkTag::APPMGR, "new native process fail, errCode %{public}08x", errCode);
        return errCode;
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::StartPerfProcess(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::string& perfCmd, const std::string& debugCmd, bool isSandboxApp)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return ERR_INVALID_OPERATION;
    }

    auto&& startMsg = appRecord->GetStartMsg();
    return StartPerfProcessByStartMsg(startMsg, perfCmd, debugCmd, isSandboxApp);
}

void AppMgrServiceInner::SetOverlayInfo(const std::string &bundleName,
                                        const int32_t userId,
                                        AppSpawnStartMsg &startMsg)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return;
    }
    auto overlayMgrProxy = bundleMgrHelper->GetOverlayManagerProxy();
    if (overlayMgrProxy !=  nullptr) {
        std::vector<OverlayModuleInfo> overlayModuleInfo;
        TAG_LOGD(AAFwkTag::APPMGR, "Check overlay app begin.");
        HITRACE_METER_NAME(HITRACE_TAG_APP, "BMS->GetOverlayModuleInfoForTarget");
        auto targetRet = IN_PROCESS_CALL(overlayMgrProxy->GetOverlayModuleInfoForTarget(
            bundleName, "", overlayModuleInfo, userId));
        if (targetRet == ERR_OK && overlayModuleInfo.size() != 0) {
            TAG_LOGD(AAFwkTag::APPMGR, "Start an overlay app process.");
            startMsg.flags = startMsg.flags | APP_OVERLAY_FLAG;
            std::string overlayInfoPaths;
            for (auto it : overlayModuleInfo) {
                overlayInfoPaths += (it.hapPath + "|");
            }
            startMsg.overlayInfo = overlayInfoPaths;
        }
    }
}

void AppMgrServiceInner::SetAppEnvInfo(const BundleInfo &bundleInfo, AppSpawnStartMsg& startMsg)
{
    if (bundleInfo.applicationInfo.tsanEnabled) {
        startMsg.appEnv.emplace(TSAN_FLAG_NAME, std::to_string(1));
    } else {
        startMsg.appEnv.emplace(TSAN_FLAG_NAME, std::to_string(0));
    }

    if (bundleInfo.applicationInfo.hwasanEnabled) {
        startMsg.appEnv.emplace(HWASAN_FLAG_NAME, std::to_string(1));
    } else {
        startMsg.appEnv.emplace(HWASAN_FLAG_NAME, std::to_string(0));
    }

    if (bundleInfo.applicationInfo.ubsanEnabled) {
        startMsg.appEnv.emplace(UBSAN_FLAG_NAME, std::to_string(1));
    } else {
        startMsg.appEnv.emplace(UBSAN_FLAG_NAME, std::to_string(0));
    }

    if (!bundleInfo.applicationInfo.appEnvironments.empty()) {
        for (const auto& appEnvironment : bundleInfo.applicationInfo.appEnvironments) {
            startMsg.appEnv.emplace(appEnvironment.name, appEnvironment.value);
        }
    }
}

void AppMgrServiceInner::AddMountPermission(uint32_t accessTokenId, std::set<std::string> &permissions)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    CHECK_POINTER_AND_RETURN_LOG(remoteClientManager_, "remoteClientManager_ null");
    auto spawnClient = remoteClientManager_->GetSpawnClient();
    if (!spawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawnClient null");
        return;
    }
    auto handle = spawnClient->GetAppSpawnClientHandle();
    int32_t maxPermissionIndex = GetMaxPermissionIndex(handle);
    if (maxPermissionIndex <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "maxPermissionIndex error: %{public}d", maxPermissionIndex);
        return;
    }
    std::vector<std::string> tmpPermissionList;
    tmpPermissionList.reserve(maxPermissionIndex);
    for (int i = 0; i < maxPermissionIndex; i++) {
        tmpPermissionList.emplace_back(std::string(GetPermissionByIndex(handle, i)));
    }

    std::vector<int32_t> permStateList;
    auto result = Security::AccessToken::AccessTokenKit::VerifyAccessToken(accessTokenId, tmpPermissionList,
        permStateList, true);
    if (result != ERR_OK || permStateList.size() != tmpPermissionList.size()) {
        TAG_LOGE(AAFwkTag::APPMGR, "VerifyAccessToken error: %{public}d", result);
        return;
    }
    for (size_t i = 0; i < permStateList.size(); i++) {
        if (permStateList[i] == Security::AccessToken::PERMISSION_GRANTED) {
            permissions.insert(tmpPermissionList[i]);
        }
    }
}

void AppMgrServiceInner::StartProcessVerifyPermission(const BundleInfo &bundleInfo, bool &hasAccessBundleDirReq,
                                                      uint8_t &setAllowInternet, uint8_t &allowInternet,
                                                      std::vector<int32_t> &gids)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    hasAccessBundleDirReq = std::any_of(bundleInfo.reqPermissions.begin(), bundleInfo.reqPermissions.end(),
        [] (const auto &reqPermission) {
            if (PERMISSION_ACCESS_BUNDLE_DIR == reqPermission) {
                return true;
            }
            return false;
        });

    auto token = bundleInfo.applicationInfo.accessTokenId;
    {
        HITRACE_METER_NAME(HITRACE_TAG_APP, "AccessTokenKit::VerifyAccessToken");
#ifdef ABILITY_PLATFORM_CHECK_PERMISSION
        int result = CheckStablePermission(bundleInfo);
#else
        int result = Security::AccessToken::AccessTokenKit::VerifyAccessToken(token, PERMISSION_INTERNET, false);
#endif //ABILITY_PLATFORM_CHECK_PERMISSION
        if (result != Security::AccessToken::PERMISSION_GRANTED) {
            setAllowInternet = 1;
            allowInternet = 0;
    #ifdef APP_MGR_SERVICE_APPMS
            auto ret = OHOS::NetManagerStandard::NetConnClient::GetInstance().SetInternetPermission(bundleInfo.uid, 0);
            TAG_LOGD(AAFwkTag::APPMGR, "SetInternetPermission, ret = %{public}d", ret);
        } else {
            auto ret = OHOS::NetManagerStandard::NetConnClient::GetInstance().SetInternetPermission(bundleInfo.uid, 1);
            TAG_LOGD(AAFwkTag::APPMGR, "SetInternetPermission, ret = %{public}d", ret);
            gids.push_back(NETSYS_SOCKET_GROUPID);
    #endif
        }

        result = Security::AccessToken::AccessTokenKit::VerifyAccessToken(token, PERMISSION_MANAGE_VPN, false);
        if (result == Security::AccessToken::PERMISSION_GRANTED) {
            gids.push_back(BLUETOOTH_GROUPID);
        }

        if (hasAccessBundleDirReq) {
            int result = Security::AccessToken::AccessTokenKit::VerifyAccessToken(token,
                PERMISSION_ACCESS_BUNDLE_DIR, false);
            if (result != Security::AccessToken::PERMISSION_GRANTED) {
                TAG_LOGE(AAFwkTag::APPMGR, "startProcess not granted");
                hasAccessBundleDirReq = false;
            }
        }
    }
}

#ifdef ABILITY_PLATFORM_CHECK_PERMISSION
int AppMgrServiceInner::CheckStablePermission(const BundleInfo &bundleInfo)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, "AccessTokenKit::CheckStablePermission");
    auto token = bundleInfo.applicationInfo.accessTokenId;
    std::vectorSecurity::AccessToken::PermissionStateFull reqPermList;
    auto deviceid = bundleInfo.applicationInfo.deviceId;
    Security::AccessToken::AccessTokenKit::GetReqPermissions(token, reqPermList, true);
    bool granted = std::any_of(
        reqPermList.begin(), reqPermList.end(),
        [deviceid](const Security::AccessToken::PermissionStateFull &status) {
            if (status.permissionName == PERMISSION_INTERNET &&
                status.grantStatus.size() == status.resDeviceID.size()) {
                if (CheckDeviceStatus(status, deviceId)) {
                    return true;
                }
            }
        return false;
    });
    int result = granted ? Security::AccessToken::PERMISSION_GRANTED : Security::AccessToken::PERMISSION_DENIED;
    TAG_LOGI(AAFwkTag::APPMGR, "GetInternetPermission, ret %{public}d, uid %{public}d, token %{public}d", result,
        bundleInfo.uid, token);
    return result;
}

bool AppMgrServiceInner::CheckDeviceStatus(Security::AccessToken::PermissionStateFull &status,
    std::string deviceid)
{
    for (size_t i = 0; i < status.resDeviceID.size(); i++) {
        if (status.resDeviceID[i] == deviceid &&
            status.grantStatus[i] == Security::AccessToken::PERMISSION_GRANTED) {
            return true;
        }
    }
    return false;
}
#endif //ABILITY_PLATFORM_CHECK_PERMISSION

int32_t AppMgrServiceInner::CreatNewStartMsg(const Want &want, const AbilityInfo &abilityInfo,
    const std::shared_ptr<ApplicationInfo> &appInfo, const std::string &processName, AppSpawnStartMsg &startMsg)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!remoteClientManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager null");
        return ERR_NO_INIT;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (!bundleMgrHelper) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_NO_INIT;
    }

    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    int32_t appIndex = want.GetIntParam(AppspawnUtil::DLP_PARAMS_INDEX, 0);
    if (appIndex == 0) {
        appIndex = appInfo->appIndex;
    }
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBundleAndHapInfo fail");
        return ERR_NO_INIT;
    }

    uint64_t startFlags = AppspawnUtil::BuildStartFlags(want, abilityInfo);
    CHECK_POINTER_AND_RETURN_VALUE(appInfo, ERR_NO_INIT);
    auto uid = appInfo->uid;
    auto bundleType = appInfo->bundleType;
    bundleInfo.applicationInfo.accessTokenId = appInfo->accessTokenId;
    bundleInfo.applicationInfo.accessTokenIdEx = appInfo->accessTokenIdEx;
    startMsg.appSignType = appInfo->appSignType;
    CreateStartMsgParam startMsgParam;
    startMsgParam.processName = processName;
    startMsgParam.startFlags = startFlags;
    startMsgParam.uid = uid;
    startMsgParam.bundleInfo = bundleInfo;
    startMsgParam.bundleIndex = appIndex;
    startMsgParam.bundleType = bundleType;
    auto ret = CreateStartMsg(startMsgParam, startMsg);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "createStartMsg fail");
    }
    return ret;
}

void AppMgrServiceInner::SetAtomicServiceInfo(BundleType bundleType, AppSpawnStartMsg &startMsg)
{
#ifdef OHOS_ACCOUNT_ENABLED
    TAG_LOGD(AAFwkTag::APPMGR, "execute with OHOS_ACCOUNT_ENABLED on");
    if (bundleType == BundleType::ATOMIC_SERVICE) {
        TAG_LOGI(AAFwkTag::APPMGR, "app is atomic service type");
        AccountSA::OhosAccountInfo accountInfo;
        auto errCode = AccountSA::OhosAccountKits::GetInstance().GetOhosAccountInfo(accountInfo);
        if (errCode == ERR_OK) {
            TAG_LOGI(AAFwkTag::APPMGR, "getOhosAccountInfo succeed, uid %{public}s", accountInfo.uid_.c_str());
            startMsg.flags |= (1ULL << StartFlags::ATOMIC_SERVICE);
            startMsg.atomicAccount = accountInfo.uid_;
        } else {
            TAG_LOGE(AAFwkTag::APPMGR, "get ohos account info:%{public}d fail", errCode);
        }
    }
#else
    TAG_LOGD(AAFwkTag::APPMGR, "execute with OHOS_ACCOUNT_ENABLED off");
#endif // OHOS_ACCOUNT_ENABLED
}

void AppMgrServiceInner::SetAppInfo(const BundleInfo &bundleInfo, AppSpawnStartMsg &startMsg)
{
    startMsg.uid = bundleInfo.uid;
    startMsg.gid = bundleInfo.gid;
    startMsg.appUid = bundleInfo.appUid;
    if (bundleInfo.applicationInfo.sharedUID) {
        startMsg.flags |= (1ULL << AppFlagsIndex::APP_FLAGS_SHAREUID_ENABLED);
    }
    TAG_LOGD(AAFwkTag::APPMGR, "get uid: %{public}d, appUid: %{public}d, isShareUID: %{public}d",
        startMsg.uid, startMsg.appUid, bundleInfo.applicationInfo.sharedUID ? 1 : 0);
    startMsg.hapFlags = bundleInfo.isPreInstallApp ? 1 : 0;
    startMsg.accessTokenId = bundleInfo.applicationInfo.accessTokenId;
    startMsg.accessTokenIdEx = bundleInfo.applicationInfo.accessTokenIdEx;
    startMsg.apl = bundleInfo.applicationInfo.appPrivilegeLevel;
    startMsg.ownerId = bundleInfo.signatureInfo.appIdentifier;
    auto token = bundleInfo.applicationInfo.accessTokenId;
    if (Security::AccessToken::AccessTokenKit::VerifyAccessToken(
            token, PERMISSION_EXEC_CLI_TOOL, false) == Security::AccessToken::PERMISSION_GRANTED ||
        Security::AccessToken::AccessTokenKit::VerifyAccessToken(
            token, PERMISSION_EXEC_PUBLIC_CLI_TOOL, false) == Security::AccessToken::PERMISSION_GRANTED) {
        startMsg.agentId = bundleInfo.signatureInfo.appIdentifier;
        startMsg.flags |= (START_FLAG_BASE << AppFlagsIndex::APP_FLAGS_AGENT);
        TAG_LOGI(AAFwkTag::APPMGR, "agentId: %{private}s", startMsg.agentId.c_str());
    }
    startMsg.provisionType = bundleInfo.applicationInfo.appProvisionType;
    startMsg.appDistributionType = bundleInfo.applicationInfo.appDistributionType;
    startMsg.apiTargetVersion = bundleInfo.applicationInfo.apiTargetVersion % API_VERSION_MOD;
#ifdef SUPPORT_CHILD_PROCESS
    if (bundleInfo.applicationInfo.apiTargetVersion % API_VERSION_MOD < API15) {
        startMsg.maxChildProcess = 0;
    } else {
        if (startMsg.maxChildProcess == 0) {
            startMsg.maxChildProcess = bundleInfo.applicationInfo.maxChildProcess;
        }
    }
#endif // SUPPORT_CHILD_PROCESS
    SetAppPermissionInfo(bundleInfo, startMsg);
}

void AppMgrServiceInner::SetAppPermissionInfo(const BundleInfo &bundleInfo, AppSpawnStartMsg &startMsg)
{
    bool hasAccessBundleDirReq;
    bool tempJitAllow = false;
    uint8_t setAllowInternet = 0;
    uint8_t allowInternet = 1;
    std::vector<int32_t> gids;
    StartProcessVerifyPermission(bundleInfo, hasAccessBundleDirReq, setAllowInternet, allowInternet, gids);
    startMsg.setAllowInternet = setAllowInternet;
    startMsg.allowInternet = allowInternet;
    startMsg.gids = std::move(gids);
    if (startMsg.code == MSG_SPAWN_SERVICE_BIN) {
        if (startMsg.launchServiceType == static_cast<int32_t>(LaunchServiceType::AGENT)) {
            // Agent follows the normal process launch path; the agent flag is the only difference.
            startMsg.flags |= (1ULL << StartFlags::APP_FLAGS_LAUNCH_SERVICE_AGENT);
        } else {
            startMsg.appUid = bundleInfo.uid;
            startMsg.flags |= (1ULL << APP_FLAGS_DAEMON_BIN);
        }
        if (std::find(startMsg.gids.begin(), startMsg.gids.end(), bundleInfo.gid) == startMsg.gids.end()) {
            startMsg.gids.emplace_back(bundleInfo.gid);
        }
    }
    startMsg.flags |= hasAccessBundleDirReq ? APP_ACCESS_BUNDLE_DIR : 0;
    tempJitAllow = std::any_of(bundleInfo.reqPermissions.begin(), bundleInfo.reqPermissions.end(),
        [] (const auto &reqPermission) {
            if (PERMISSION_TEMP_JIT_ALLOW == reqPermission) {
                return true;
            }
            return false;
        });
    startMsg.flags |= tempJitAllow ? START_FLAG_BASE << StartFlags::TEMP_JIT_ALLOW : 0;
    SetAppEnvInfo(bundleInfo, startMsg);
}

int32_t AppMgrServiceInner::CreateStartMsg(const CreateStartMsgParam &param, AppSpawnStartMsg &startMsg)
{
    if (!remoteClientManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager null");
        return ERR_NO_INIT;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (!bundleMgrHelper) {
        TAG_LOGE(AAFwkTag::APPMGR, "get bundle manager helper fail");
        return ERR_NO_INIT;
    }

    auto &bundleInfo = param.bundleInfo;
    AAFwk::AutoSyncTaskHandle autoSync(AAFwk::TaskHandlerWrap::GetFfrtHandler()->SubmitTask([&]() {
        AddMountPermission(bundleInfo.applicationInfo.accessTokenId, startMsg.permissions);
        }, AAFwk::TaskAttribute{
            .taskName_ = "AddMountPermission",
            .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
        }));

    HspList hspList;
    auto ret = bundleMgrHelper->GetBaseSharedBundleInfos(bundleInfo.name, hspList,
        AppExecFwk::GetDependentBundleInfoFlag::GET_ALL_DEPENDENT_BUNDLE_INFO);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBaseSharedBundleInfos fail: %{public}d", ret);
        return ret;
    }
    startMsg.hspList = hspList;

    auto userId = GetUserIdByUid(param.uid);
    DataGroupInfoList dataGroupInfoList;
    bool result = IN_PROCESS_CALL(bundleMgrHelper->QueryDataGroupInfos(bundleInfo.name, userId, dataGroupInfoList));
    if (!result || dataGroupInfoList.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "the bundle has no groupInfos.");
    }
    QueryExtensionSandBox(param.moduleName, param.abilityName, bundleInfo, startMsg, dataGroupInfoList, param.want);
    IpcGroupInfoList ipcGroupInfoList;
    ret = IN_PROCESS_CALL(bundleMgrHelper->QueryIpcGroupInfos(bundleInfo.name, userId, ipcGroupInfoList));
    if (ret != ERR_OK || ipcGroupInfoList.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "the bundle has no ipcGroupInfos.");
    }
    startMsg.ipcGroupInfoList = ipcGroupInfoList;
    SetStartMsgStrictMode(startMsg, param);
    startMsg.bundleName = bundleInfo.name;
    startMsg.renderParam = RENDER_PARAM;
    startMsg.flags |= param.startFlags;
    startMsg.bundleIndex = param.bundleIndex;
    startMsg.procName = param.processName;
    SetAtomicServiceInfo(param.bundleType, startMsg);
    SetOverlayInfo(bundleInfo.name, userId, startMsg);
    SetAppInfo(bundleInfo, startMsg);
    SetStartMsgCustomSandboxFlag(startMsg, bundleInfo.applicationInfo.accessTokenId);
    GetKernelPermissions(bundleInfo.applicationInfo.accessTokenId, startMsg.jitPermissionsMap);
    TAG_LOGI(AAFwkTag::APPMGR, "apl:%{public}s,flag:%{public}llu,u:%{public}d",
        startMsg.apl.c_str(), static_cast<unsigned long long>(param.startFlags), userId);

    autoSync.Sync();
    return ERR_OK;
}

void AppMgrServiceInner::SetStartMsgCustomSandboxFlag(AppSpawnStartMsg &startMsg, uint32_t accessTokenId)
{
    if (!AAFwk::AppUtils::GetInstance().IsStartOptionsWithAnimation()) {
        TAG_LOGD(AAFwkTag::APPMGR, "not supported device");
        return;
    }

    if (AAFwk::PermissionVerification::GetInstance()->VerifyCustomSandbox(accessTokenId)) {
        startMsg.flags |= (1ULL << StartFlags::CUSTOM_SANDBOX);
    }
}

void AppMgrServiceInner::GetKernelPermissions(uint32_t accessTokenId, JITPermissionsMap &permissionsMap)
{
    std::vector<Security::AccessToken::PermissionWithValue> permissionWithValueList;
    AccessToken::AccessTokenKit::GetKernelPermissions(accessTokenId, permissionWithValueList);
    for (const auto &item : permissionWithValueList) {
        permissionsMap.emplace(item.permissionName, item.value);
    }
    std::vector<std::string> permissionsList;
    AppspawnUtil::SetJITPermissions(accessTokenId, permissionsList);
    for (const auto &item : permissionsList) {
        auto it = permissionsMap.find(item);
        if (it == permissionsMap.end()) {
            permissionsMap.emplace(item, "");
        }
    }
}

void AppMgrServiceInner::SetStartMsgStrictMode(AppSpawnStartMsg &startMsg, const CreateStartMsgParam &param)
{
    startMsg.strictMode = param.strictMode;
    if (param.extensionAbilityType == ExtensionAbilityType::INPUTMETHOD && param.strictMode) {
        startMsg.flags |= (1ULL << StartFlags::ISOLATED_SANDBOX);
    } else {
        startMsg.isolatedNetworkFlag = !param.networkEnableFlags;
        startMsg.isolatedSELinuxFlag = !param.saEnableFlags;
        startMsg.extensionTypeName = ConvertToExtensionTypeName(param.extensionAbilityType);
    }
}

#ifdef SUPPORT_CHILD_PROCESS
void AppMgrServiceInner::PresetMaxChildProcess(std::shared_ptr<AppRunningRecord> appRecord, int32_t &maxChildProcess)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord null");
    ProcessType processType = appRecord->GetProcessType();
    ExtensionAbilityType extensionType = appRecord->GetExtensionType();
    if (processType == ProcessType::EXTENSION && extensionType != ExtensionAbilityType::DATASHARE &&
        extensionType != ExtensionAbilityType::SERVICE) {
        if (system::GetBoolParameter(DEVELOPER_MODE_STATE, false)) {
            maxChildProcess = MAX_EXTENSION_CHILD_PROCESS_DEV_MODE;
        } else {
            maxChildProcess = MAX_EXTENSION_CHILD_PROCESS;
        }
    }
}
#endif // SUPPORT_CHILD_PROCESS

void AppMgrServiceInner::QueryExtensionSandBox(const std::string &moduleName, const std::string &abilityName,
    const BundleInfo &bundleInfo, AppSpawnStartMsg &startMsg, DataGroupInfoList &dataGroupInfoList,
    std::shared_ptr<AAFwk::Want> want)
{
    std::vector<ExtensionAbilityInfo> extensionInfos;
    for (auto hapModuleInfo: bundleInfo.hapModuleInfos) {
        extensionInfos.insert(extensionInfos.end(), hapModuleInfo.extensionInfos.begin(),
            hapModuleInfo.extensionInfos.end());
    }
    auto isExist = (want == nullptr) ? false : want->HasParameter(ISOLATED_SANDBOX);
    bool isolatedSandbox = false;
    if (isExist) {
        isolatedSandbox = (want == nullptr) ? false : want->GetBoolParam(ISOLATED_SANDBOX, false);
    }
    auto infoExisted = [&moduleName, &abilityName, &isExist, &isolatedSandbox](
                           const ExtensionAbilityInfo &info) {
        auto ret = info.moduleName == moduleName && info.name == abilityName && info.needCreateSandbox;
        if (isExist) {
            return ret && isolatedSandbox;
        }
        return ret;
    };
    auto infoIter = std::find_if(extensionInfos.begin(), extensionInfos.end(), infoExisted);
    DataGroupInfoList extensionDataGroupInfoList;
    if (infoIter != extensionInfos.end()) {
        startMsg.flags |= (1ULL << StartFlags::EXTENSION_SANDBOX);
        startMsg.extensionSandboxPath = infoIter->moduleName + "-" + infoIter->name;
        for (auto dataGroupInfo : dataGroupInfoList) {
            auto groupIdExisted = [&dataGroupInfo](const std::string &dataGroupId) {
                return dataGroupInfo.dataGroupId == dataGroupId;
            };
            if (std::find_if(infoIter->dataGroupIds.begin(), infoIter->dataGroupIds.end(), groupIdExisted) !=
                infoIter->dataGroupIds.end()) {
                extensionDataGroupInfoList.emplace_back(dataGroupInfo);
            }
        }
        startMsg.dataGroupInfoList = extensionDataGroupInfoList;
    } else {
        startMsg.dataGroupInfoList = dataGroupInfoList;
    }
    bool isScreenLockDataProtect = std::any_of(bundleInfo.reqPermissions.begin(), bundleInfo.reqPermissions.end(),
        [] (const auto &reqPermission) {
            if (PERMISSION_PROTECT_SCREEN_LOCK_DATA == reqPermission) {
                TAG_LOGD(AAFwkTag::APPMGR, "has el5 permission: %{public}s", PERMISSION_PROTECT_SCREEN_LOCK_DATA);
                return true;
            }
            return false;
        });
    startMsg.isScreenLockDataProtect = isScreenLockDataProtect;
}

int32_t AppMgrServiceInner::StartProcess(const std::string &appName, const std::string &processName,
    uint64_t startFlags, std::shared_ptr<AppRunningRecord> appRecord, const int uid, const BundleInfo &bundleInfo,
    const std::string &bundleName, const int32_t bundleIndex, bool appExistFlag, bool isPreload,
    AppExecFwk::PreloadMode preloadMode, const std::string &moduleName, const std::string &abilityName,
    sptr<IRemoteObject> token, std::shared_ptr<AAFwk::Want> want, ExtensionAbilityType extensionAbilityType)
{
    if (AAFwk::AppUtils::GetInstance().IsForbidStart()) {
        TAG_LOGW(AAFwkTag::APPMGR, "forbid start: %{public}s", processName.c_str());
        return AAFwk::INNER_ERR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::shared_lock lock(startProcessLock_);
    TAG_LOGD(AAFwkTag::APPMGR, "bundleName: %{public}s, isPreload: %{public}d", bundleName.c_str(), isPreload);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }
    auto ret = PreCheckStartProcess(bundleName, uid, bundleIndex);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "precheck failed");
        appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
        return ret;
    }
    bool isCJApp = IsCjApplication(bundleInfo);
    if (!remoteClientManager_ || !remoteClientManager_->GetSpawnClient()) {
        TAG_LOGE(AAFwkTag::APPMGR, "appSpawnClient null:%{public}d", ret);
        appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
        if (!isCJApp) {
            SendProcessStartFailedEvent(appRecord, ProcessStartFailedReason::GET_SPAWN_CLIENT_FAILED,
                AAFwk::ERR_GET_SPAWN_CLIENT_FAILED);
        }
        return AAFwk::ERR_GET_SPAWN_CLIENT_FAILED;
    }

    AppSpawnStartMsg startMsg;
    auto appInfo = appRecord->GetApplicationInfo();
    auto accessTokenIdEx = AccessToken::AccessTokenKit::GetHapTokenIDEx(GetUserIdByUid(uid),
        bundleInfo.name, bundleInfo.appIndex);
    auto bundleType = appInfo ? appInfo->bundleType : BundleType::APP;
    startMsg.appSignType = appInfo ? appInfo->appSignType : std::string();
#ifdef SUPPORT_CHILD_PROCESS
    PresetMaxChildProcess(appRecord, startMsg.maxChildProcess);
#endif // SUPPORT_CHILD_PROCESS
    CreateStartMsgParam startMsgParam;
    startMsgParam.processName = processName;
    startMsgParam.startFlags = startFlags;
    startMsgParam.uid = uid;
    startMsgParam.bundleInfo = bundleInfo;
    startMsgParam.bundleInfo.applicationInfo.accessTokenId = accessTokenIdEx.tokenIdExStruct.tokenID;
    startMsgParam.bundleInfo.applicationInfo.accessTokenIdEx = accessTokenIdEx.tokenIDEx;
    startMsgParam.bundleIndex = bundleIndex;
    startMsgParam.bundleType = bundleType;
    startMsgParam.want = want;
    startMsgParam.moduleName = moduleName;
    startMsgParam.abilityName = abilityName;
    startMsgParam.strictMode = appRecord->IsStrictMode();
    startMsgParam.networkEnableFlags = appRecord->GetNetworkEnableFlags();
    startMsgParam.saEnableFlags = appRecord->GetSAEnableFlags();
    startMsgParam.extensionAbilityType = extensionAbilityType;
    ret = CreateStartMsg(startMsgParam, startMsg);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "createStartMsg fail");
        appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
        if (!isCJApp) {
            SendProcessStartFailedEvent(appRecord, ProcessStartFailedReason::CREATE_START_MSG_FAILED, ret);
        }
        return AAFwk::ERR_CREATE_START_MSG_FAILED;
    };
    SetProcessJITState(appRecord);
    PerfProfile::GetInstance().SetAppForkStartTime(GetTickCount());
    pid_t pid = 0;
    ErrCode errCode = ERR_OK;
    if (isCJApp) {
        if (!remoteClientManager_->GetCJSpawnClient()) {
            TAG_LOGE(AAFwkTag::APPMGR, "appSpawnClient null");
            appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
            return AAFwk::ERR_GET_SPAWN_CLIENT_FAILED;
        }
        SendCreateAtomicServiceProcessEvent(appRecord, bundleType, moduleName, abilityName);
        errCode = remoteClientManager_->GetCJSpawnClient()->StartProcess(startMsg, pid);
    } else if ((appInfo != nullptr &&
        (appInfo->arkTSMode == CODE_LANGUAGE_ARKTS_1_2 || appInfo->arkTSMode == CODE_LANGUAGE_ARKTS_HYBRID)) &&
        !AAFwk::AppUtils::GetInstance().IsHybridSpawnUnified()) {
        SendCreateAtomicServiceProcessEvent(appRecord, bundleType, moduleName, abilityName);
        startMsg.gids.push_back(SHADER_CACHE_GROUPID);
        errCode = remoteClientManager_->GetHybridSpawnClient()->StartProcess(startMsg, pid);
    } else {
        SendCreateAtomicServiceProcessEvent(appRecord, bundleType, moduleName, abilityName);
        startMsg.gids.push_back(SHADER_CACHE_GROUPID);
        errCode = remoteClientManager_->GetSpawnClient()->StartProcess(startMsg, pid);
    }
    if (FAILED(errCode)) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawn new app fail, errCode %{public}08x", errCode);
        appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
        if (!isCJApp) {
            SendProcessStartFailedEvent(appRecord, ProcessStartFailedReason::APPSPAWN_FAILED,
                static_cast<int32_t>(errCode));
        }
        return AAFwk::ERR_SPAWN_PROCESS_FAILED;
    }

    TAG_LOGI(AAFwkTag::APPMGR, "spawned pname_%{public}s, pid_%{public}d, idx_%{public}d",
        processName.c_str(), pid, bundleIndex);
    SetRunningSharedBundleList(bundleName, startMsg.hspList);
    CHECK_POINTER_AND_RETURN_VALUE(appRecord->GetPriorityObject(), ERR_INVALID_VALUE);
    appRecord->GetPriorityObject()->SetPid(pid);
    appRecord->SetUid(startMsg.uid);
    if (isPreload) {
        PostPreloadAttachTimeoutTask(appRecord);
    }

    appRecord->SetStartMsg(startMsg);
    appRecord->SetAppMgrServiceInner(weak_from_this());
    appRecord->SetSpawned();
    if (AAFwk::UIExtensionWrapper::IsUIExtension(extensionAbilityType)) {
        TAG_LOGD(AAFwkTag::APPMGR, "Add UIExtension LauncherItem.");
        AddUIExtensionLauncherItem(want, appRecord, token);
    }
    OnAppStateChanged(appRecord, ApplicationState::APP_STATE_CREATE, false, false, false);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessCreated(appRecord, isPreload);
    if (AAFwk::UIExtensionWrapper::IsUIExtension(extensionAbilityType)) {
        AddUIExtensionBindItem(want, appRecord, token);
    }
    if (!appExistFlag) {
        OnAppStarted(appRecord);
    }
    PerfProfile::GetInstance().SetAppForkEndTime(GetTickCount());
    SendProcessStartEvent(appRecord, isPreload || appRecord->GetPreloadMode() == PreloadMode::PRE_LAUNCH,
        appRecord->GetPreloadMode());
    ProcessAppDebug(appRecord, appRecord->IsDebugApp());
    return ERR_OK;
}

void AppMgrServiceInner::SetProcessJITState(const std::shared_ptr<AppRunningRecord> appRecord)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    if (!securityModeManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "securityModeManager_ null");
        appRecord->SetJITEnabled(true);
        return;
    }
    appRecord->SetJITEnabled(securityModeManager_->IsJITEnabled());
}

AppDebugInfo AppMgrServiceInner::MakeAppDebugInfo(
    const std::shared_ptr<AppRunningRecord> &appRecord, const bool &isDebugStart)
{
    AppDebugInfo info;
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return info;
    }

    info.bundleName = appRecord->GetBundleName();
    auto priorityObject = appRecord->GetPriorityObject();
    if (priorityObject) {
        info.pid = priorityObject->GetPid();
    }
    info.uid = appRecord->GetUid();
    info.isDebugStart = isDebugStart;
    return info;
}

void AppMgrServiceInner::ProcessAppDebug(const std::shared_ptr<AppRunningRecord> &appRecord, const bool &isDebugStart)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (appRecord == nullptr || appDebugManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord or appDebugManager_ null");
        return;
    }

    auto startDebug = [this, appRecord](const bool &isDebugStart) {
        std::vector<AppDebugInfo> debugInfos;
        debugInfos.emplace_back(MakeAppDebugInfo(appRecord, isDebugStart));
        appDebugManager_->StartDebug(debugInfos);
    };

    if (isDebugStart && !appRecord->IsDebugApp()) {
        appRecord->SetDebugApp(true);
        startDebug(true);
        return;
    }

    if (appRecord->IsDebugApp()) {
        startDebug(true);
        return;
    }

    auto bundleName = appRecord->GetBundleName();
    auto isDebugFromLocal = appRecord->GetDebugFromLocal();
    if (appDebugManager_->IsAttachDebug(bundleName)) {
        appRecord->SetAttachDebug(true, isDebugFromLocal);
        startDebug(false);
    }
}

bool AppMgrServiceInner::SendCreateAtomicServiceProcessEvent(const std::shared_ptr<AppRunningRecord> &appRecord,
    const BundleType &bundleType, const std::string &moduleName, const std::string &abilityName)
{
    if (bundleType != BundleType::ATOMIC_SERVICE) {
        return false;
    }
    if (!appRecord) {
        TAG_LOGI(AAFwkTag::APPMGR, "null appRecord");
        return false;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "report createAtomicServiceProcessEvent");
    auto callerPid = appRecord->GetCallerPid() == -1 ? IPCSkeleton::GetCallingPid() : appRecord->GetCallerPid();
    auto callerAppRecord = GetAppRunningRecordByPid(callerPid);
    return AppMgrEventUtil::SendCreateAtomicServiceProcessEvent(callerAppRecord, appRecord, moduleName, abilityName);
}

bool AppMgrServiceInner::SendProcessStartEvent(const std::shared_ptr<AppRunningRecord> &appRecord, bool isPreload,
    AppExecFwk::PreloadMode preloadMode)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return false;
    }
    AAFwk::EventInfo eventInfo;
    auto callerPid = appRecord->GetCallerPid() == -1 ? IPCSkeleton::GetCallingPid() : appRecord->GetCallerPid();
    auto callerAppRecord = GetAppRunningRecordByPid(callerPid);
    eventInfo.isPreload = isPreload;
    eventInfo.preloadMode = static_cast<int32_t>(preloadMode);
    AppMgrEventUtil::SendProcessStartEvent(callerAppRecord, appRecord, eventInfo);
    SendReStartProcessEvent(eventInfo, appRecord->GetUid());
    return true;
}

void AppMgrServiceInner::SendReStartProcessEvent(AAFwk::EventInfo &eventInfo, int32_t appUid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    std::lock_guard lock(killedProcessMapLock_);
    int64_t restartTime = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::
        system_clock::now().time_since_epoch()).count();
    for (auto iter = killedProcessMap_.begin(); iter != killedProcessMap_.end();) {
        int64_t killTime = iter->first;
        if (restartTime - killTime > PROCESS_RESTART_MARGIN_MICRO_SECONDS) {
            iter = killedProcessMap_.erase(iter);
            continue;
        }
        if (eventInfo.bundleName == eventInfo.callerBundleName &&
            eventInfo.processName != eventInfo.callerProcessName) {
            AppMgrEventUtil::SendReStartProcessEvent(eventInfo, appUid, restartTime);
            iter = killedProcessMap_.erase(iter);
            continue;
        }
        ++iter;
    }
}

bool AppMgrServiceInner::SendProcessStartFailedEvent(std::shared_ptr<AppRunningRecord> appRecord,
    ProcessStartFailedReason reason, int32_t subReason)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return false;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "pname:%{public}s, reason:%{public}d, subReason:%{public}d",
        appRecord->GetProcessName().c_str(), reason, subReason);
    AAFwk::EventInfo eventInfo;
    eventInfo.reason = static_cast<int32_t>(reason);
    eventInfo.subReason = subReason;
    auto callerPid = appRecord->GetCallerPid() == -1 ? IPCSkeleton::GetCallingPid() : appRecord->GetCallerPid();
    auto callerAppRecord = GetAppRunningRecordByPid(callerPid);
    AppMgrEventUtil::SendProcessStartFailedEvent(callerAppRecord, appRecord, eventInfo);
    return true;
}

void AppMgrServiceInner::SendPreloadAppStartupTypeEvent(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::shared_ptr<AbilityInfo> &abilityInfo)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->GetImageProcessType() == ImageProcessType::WORK && !appRecord->IsAlreadyHaveAbility()) {
        SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::FORK_ALL);
        return;
    }

    PreloadMode preloadMode = appRecord->GetPreloadMode();
    PreloadPhase preloadPhase = appRecord->GetPreloadPhase();
    if (!appRecord->IsPreloading() && !appRecord->IsPreloaded()) {
        TAG_LOGD(AAFwkTag::APPMGR, "not preload app start");
        if (appRecord->IsAlreadyHaveAbility()) {
            SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::NONE);
        }
        return;
    }
    if (preloadMode == PreloadMode::PRE_MAKE) {
        SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::PRE_MAKE);
    } else if (preloadMode == PreloadMode::PRELOAD_MODULE) {
        SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::PRELOAD_MODULE);
    } else if (preloadMode == PreloadMode::PRESS_DOWN) {
        SendAppStartupTypeEvent(appRecord, abilityInfo, AppStartType::WARM, AppStartReason::PRESS_DOWN);
    } else if (preloadMode == PreloadMode::PRELOAD_BY_PHASE) {
        if (preloadPhase == PreloadPhase::PROCESS_CREATED) {
            SendAppStartupTypeEvent(appRecord,
                abilityInfo, AppStartType::WARM, AppStartReason::PRELOAD_BY_PHASE_PROCESS_CREATED);
        } else if (preloadPhase == PreloadPhase::ABILITY_STAGE_CREATED) {
            SendAppStartupTypeEvent(appRecord,
                abilityInfo, AppStartType::WARM, AppStartReason::PRELOAD_BY_PHASE_ABILITY_STAGE_CREATED);
        }
    } else {
        TAG_LOGD(AAFwkTag::APPMGR, "app preload mode: %{public}d", static_cast<int32_t>(preloadMode));
    }
}

void AppMgrServiceInner::SendAppStartupTypeEvent(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::shared_ptr<AbilityInfo> &abilityInfo, const AppStartType startType, const AppStartReason reason)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (abilityInfo && abilityInfo->type != AppExecFwk::AbilityType::PAGE &&
        !AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType) &&
        abilityInfo->extensionAbilityType != ExtensionAbilityType::INPUTMETHOD) {
        return;
    }

    AAFwk::EventInfo eventInfo;
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "applicationInfo null");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
    }
    if (!abilityInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityInfo null");
    } else {
        eventInfo.abilityName = abilityInfo->name;
    }
    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityObject null");
    } else {
        eventInfo.pid = appRecord->GetPid();
    }
    eventInfo.startType = static_cast<int32_t>(startType);
    eventInfo.startReason = static_cast<int32_t>(reason);
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_STARTUP_TYPE, HISYSEVENT_BEHAVIOR, eventInfo);
}

static bool GetAbilityNames(
    const std::map<const sptr<IRemoteObject>, std::shared_ptr<AbilityRunningRecord>> &abilityRecordList,
    std::vector<std::string> &abilityNames, std::vector<std::string> &uiExtensionNames,
    std::string &bundleName)
{
    std::string abilityName = "";
    std::string moduleName = "";
    for (auto it = abilityRecordList.begin(); it != abilityRecordList.end(); ++it) {
        if (it->second == nullptr) {
            continue;
        }
        auto abilityInfo = it->second->GetAbilityInfo();
        if (abilityInfo == nullptr) {
            continue;
        }
        abilityName = it->second->GetName();
        moduleName = it->second->GetModuleName();
        bundleName = it->second->GetBundleName();
        if (abilityInfo->type == AppExecFwk::AbilityType::PAGE) {
            abilityNames.push_back(abilityName);
        } else if (AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
            uiExtensionNames.push_back(moduleName + ":" + abilityName);
        }
    }
    if (abilityNames.empty() && uiExtensionNames.empty()) {
        TAG_LOGI(AAFwkTag::APPMGR, "no ability or uiextension");
        return false;
    }
    return true;
}

void AppMgrServiceInner::CacheExitInfo(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null rec");
        return;
    }
    if (appRecord->GetReasonExist()) {
        TAG_LOGI(AAFwkTag::APPMGR, "exit info exist");
        return;
    }
    RunningProcessInfo exitInfo;
    if (appRunningManager_) {
        appRunningManager_->AssignRunningProcessInfoByAppRecord(appRecord, exitInfo);
    }
    std::vector<std::string> abilityNames;
    std::vector<std::string> uiExtensionNames;
    std::string bundleName = "";
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (applicationInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "applicationInfo null");
        return;
    }
    uint32_t accessTokenId = applicationInfo->accessTokenId;
    auto abilityRecordList = appRecord->GetAbilities();
    if (!GetAbilityNames(abilityRecordList, abilityNames, uiExtensionNames, bundleName)) {
        return;
    }
    {
        std::lock_guard lock(appStateCallbacksLock_);
        for (const auto &item : appStateCallbacks_) {
            if (item.callback != nullptr) {
                item.callback->OnCacheExitInfo(accessTokenId, exitInfo, bundleName, abilityNames, uiExtensionNames);
            }
        }
    }
}

struct ProcessKillReportData {
    std::string appRunningUniqueId;
    std::string bundleName;
    std::string innerMsg;
    std::string killMsg;
    int32_t uid = 0;
    int32_t rssValue = 0;
    int32_t pssValue = 0;
    int32_t state = 0;
    int32_t killId = 0;
};

static void ReportProcessKillEvent(std::string versionCode, std::string versionName,
        const ProcessKillReportData& reportData, const AppfreezeManager::ProcessKillInfo& killInfo)
{
    std::string appRunningUniqueId = reportData.appRunningUniqueId;
    uint64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    auto hisyseventReport = std::make_shared<AAFwk::HisyseventReport>(PROCESS_KILL_PARAM);
    hisyseventReport->InsertParam(EVENT_KEY_PID, killInfo.pid);
    hisyseventReport->InsertParam(EVENT_KEY_UID, reportData.uid);
    hisyseventReport->InsertParam(EVENT_KEY_PROCESS_NAME, killInfo.processName);
    hisyseventReport->InsertParam(EVENT_KEY_BUNDLE_NAME, reportData.bundleName);
    hisyseventReport->InsertParam(EVENT_KEY_MESSAGE, killInfo.killMsg);
    hisyseventReport->InsertParam(EVENT_KEY_REASON, killInfo.killReason);
    hisyseventReport->InsertParam(EVENT_KEY_FOREGROUND, killInfo.foreground);
    hisyseventReport->InsertParam(EVENT_KEY_APP_RUNNING_UNIQUE_ID, appRunningUniqueId);
    hisyseventReport->InsertParam(EVENT_KEY_VERSIONCODE, versionCode);
    hisyseventReport->InsertParam(EVENT_KEY_VERSIONNAME, versionName);
    hisyseventReport->InsertParam(EVENT_KEY_CALLING_PID, killInfo.callingPid);
    hisyseventReport->InsertParam(EVENT_KEY_CALLING_PROCESS_NAME, killInfo.callingProcessName);
    hisyseventReport->InsertParam(EVENT_KEY_INNER_MSG, reportData.innerMsg);
    hisyseventReport->InsertParam(EVENT_KEY_KILL_ID, killInfo.killId);
    hisyseventReport->InsertParam(EVENT_KEY_ADJ, killInfo.adj);
    hisyseventReport->InsertParam(EVENT_KEY_TIMESTAMP, timestamp);
    hisyseventReport->InsertParam(EVENT_KEY_RSS, reportData.rssValue);
    hisyseventReport->InsertParam(EVENT_KEY_PSS, reportData.pssValue);
    hisyseventReport->InsertParam(EVENT_KEY_PROCESS_STATE, reportData.state);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_FIRST, killInfo.eventParamFirst);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_SECOND, killInfo.eventParamSecond);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_THIRD, killInfo.eventParamThird);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_FOURTH, killInfo.eventParamFourth);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_FIFTH, killInfo.eventParamFifth);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_SIXTH, killInfo.eventParamSixth);
    hisyseventReport->InsertParam(EVENT_KEY_QUICK_PARAM_SEVENTH, killInfo.eventParamSeventh);
    int result = hisyseventReport->Report("FRAMEWORK", "PROCESS_KILL", HISYSEVENT_FAULT);
    TAG_LOGW(AAFwkTag::APPMGR, "hisysevent write result=%{public}d, send event [FRAMEWORK,PROCESS_KILL], pid="
        "%{public}d, processName=%{public}s, msg=%{public}s, reason=%{public}s, FOREGROUND=%{public}d,"
        " appRunningUniqueId=%{public}s, killId=%{public}d, callingPid=%{public}d, callingProcessName=%{public}s",
        result, killInfo.pid, killInfo.processName.c_str(),
        killInfo.killMsg.c_str(), killInfo.killReason.c_str(), killInfo.foreground, appRunningUniqueId.c_str(),
        killInfo.killId, killInfo.callingPid, killInfo.callingProcessName.c_str());
}

void AppMgrServiceInner::SendProcessKillEvent(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "no appRecord");

    auto appInfo = appRecord->GetApplicationInfo();
    if (appInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appInfo");
        return;
    }
    bool foreground = appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND ||
        appRecord->GetState() == ApplicationState::APP_STATE_FOCUS;
    AppfreezeManager::ProcessKillInfo killInfo = {};
    killInfo.foreground = foreground;
    killInfo.pid = appRecord->GetPid();
    killInfo.callingPid = appRecord->GetKillCallerPid();
    killInfo.callingProcessName = appRecord->GetKillCallerProcessName();
    bool res = AppExecFwk::AppfreezeManager::GetInstance()->GetProcessKillReason(killInfo,
        appRecord->GetKillId(), appRecord->GetKillMsg());
    std::string versionCode = std::to_string(appInfo->versionCode);
    std::string versionName = appInfo->versionName;
    AAFwk::EventInfo eventInfo;
    SetKilledEventInfo(appRecord, eventInfo);
    killInfo.processName = eventInfo.processName;
    AAFwk::EventReport::SendAppEvent(AAFwk::EventName::APP_TERMINATE, HISYSEVENT_BEHAVIOR, eventInfo);
    ProcessKillReportData reportData = {
        .appRunningUniqueId = std::to_string(appRecord->GetAppRunningUniqueId()),
        .bundleName = appRecord->GetBundleName(),
        .innerMsg = appRecord->GetInnerMsg(),
        .killMsg = appRecord->GetKillMsg(),
        .uid = appRecord->GetUid(),
        .rssValue = appRecord->GetRssValue(),
        .pssValue = appRecord->GetPssValue(),
        .state = static_cast<int32_t>(appRecord->GetState()),
        .killId = appRecord->GetKillId(),
    };
    if (!res) {
        ffrt::submit([versionCode, versionName, reportData, killInfo]() mutable {
            AppExecFwk::AppfreezeManager::GetInstance()->GetProcessKillReason(killInfo,
                reportData.killId, reportData.killMsg);
            ReportProcessKillEvent(versionCode, versionName, reportData, killInfo);
        }, ffrt::task_attr().name("reportProcessKill").delay(PROCESS_KILL_DELAY_TIME).
        timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
    } else {
        ReportProcessKillEvent(versionCode, versionName, reportData, killInfo);
    }
}

void AppMgrServiceInner::OnRemoteDied(const wptr<IRemoteObject> &remote, bool isRenderProcess, bool isChildProcess,
    bool isImageProcess)
{
    TAG_LOGD(AAFwkTag::APPMGR, "On remote died.");

    if (isImageProcess) {
        OnImageProcessRemoteDied(remote);
    }

    std::shared_ptr<AppRunningRecord> appRecord = nullptr;
    {
        std::lock_guard lock(exceptionLock_);
        appRecord = appRunningManager_->OnRemoteDied(remote, shared_from_this());
    }
    if (appRecord == nullptr) {
        TAG_LOGI(AAFwkTag::APPMGR, "null appRecord");
        return;
    }
    AppfreezeManager::GetInstance()->ClearAppfreezeTasks(
        appRecord->GetPid(), appRecord->GetUid(), appRecord->GetRecordId());
    CheckMakeImageState(appRecord, ImageError::ERR_TEMPLATE_DIED);
    SendProcessKillEvent(appRecord);
    AppExecFwk::AppfreezeManager::GetInstance()->RemoveDeathProcess(appRecord->GetBundleName());
    std::vector<sptr<IRemoteObject>> abilityTokens;
    for (const auto &token : appRecord->GetAbilities()) {
        abilityTokens.emplace_back(token.first);
    }
    HandleForegroundAbilityDied(abilityTokens,appRecord->GetState());
    CacheExitInfo(appRecord);
    {
        std::lock_guard lock(appStateCallbacksLock_);
        for (const auto &item : appStateCallbacks_) {
            if (item.callback != nullptr) {
                item.callback->OnAppRemoteDied(abilityTokens);
            }
        }
    }
    ClearData(appRecord);

    auto userId = appRecord->GetUserId();
    if (appRecord->IsStartSpecifiedAbility() && startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnStartSpecifiedFailed(appRecord->GetSpecifiedRequestId(), userId);
    }
    appRecord->ResetSpecifiedRequest();
    if (appRecord->IsNewProcessRequest() && startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnStartSpecifiedFailed(appRecord->GetNewProcessRequestId(), userId);
    }
    appRecord->ResetNewProcessRequest();
}

void AppMgrServiceInner::ClearAppRunningData(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (!appRecord) {
        return;
    }

    appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
    AppfreezeManager::GetInstance()->ClearAppfreezeTasks(
        appRecord->GetPid(), appRecord->GetUid(), appRecord->GetRecordId());
    FinishUserTestLocked("App died", -1, appRecord);
    appRecord->SetProcessChangeReason(ProcessChangeReason::REASON_REMOTE_DIED);

    for (const auto &item : appRecord->GetAbilities()) {
        const auto &abilityRecord = item.second;
        //UIExtension notifies Extension & Ability state changes
        if (AAFwk::UIExtensionWrapper::IsUIExtension(appRecord->GetExtensionType())) {
            appRecord->StateChangedNotifyObserver(abilityRecord,
                static_cast<int32_t>(ExtensionState::EXTENSION_STATE_TERMINATED), false, false);
        }
        appRecord->StateChangedNotifyObserver(abilityRecord,
            static_cast<int32_t>(AbilityState::ABILITY_STATE_TERMINATED), true, false);
    }
    OnProcessDied(appRecord);
    DelayedSingleton<CacheProcessManager>::GetInstance()->OnProcessKilled(appRecord);

    // kill render if exist.
    KillRenderProcess(appRecord);
#ifdef SUPPORT_CHILD_PROCESS
    KillChildProcess(appRecord);
    KillAttachedChildProcess(appRecord);
#endif // SUPPORT_CHILD_PROCESS

    SendProcessExitEvent(appRecord);

    auto appInfo = appRecord->GetApplicationInfo();
    if (appInfo != nullptr && !appRunningManager_->IsAppExist(appInfo->accessTokenId)) {
        appRecord->UnSetPolicy();
        TAG_LOGD(AAFwkTag::APPMGR, "before OnAppStopped");
        OnAppStopped(appRecord);
    }

    if (appDebugManager_ != nullptr) {
        auto info = MakeAppDebugInfo(appRecord, appRecord->IsDebugApp());
        appDebugManager_->RemoveAppDebugInfo(info);
    }

    ClearAppRunningDataForKeepAlive(appRecord);

    auto uid = appRecord->GetUid();
    TAG_LOGD(AAFwkTag::APPMGR, "before NotifyAppRunningStatusEvent");
    NotifyAppRunningStatusEvent(appRecord->GetBundleName(), uid, AbilityRuntime::RunningStatus::APP_RUNNING_STOP);
}

void AppMgrServiceInner::HandleTimeOut(const AAFwk::EventWrap &event)
{
    auto task = [weakService = weak_from_this(), event]() {
        auto innerService = weakService.lock();
        if (innerService) {
            innerService->HandleTimeOutInner(event);
        }
    };
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ null");
        return;
    }
    taskHandler_->SubmitTask(task, AAFwk::TaskAttribute{
        .taskName_ = "HandleTimeOutTask",
        .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
    });
}

void AppMgrServiceInner::HandleTimeOutInner(const AAFwk::EventWrap &event)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    CHECK_POINTER_AND_RETURN_LOG(appRunningManager_, "appRunningManager null");

    // check libc.hook_mode
    const int bufferLen = 128;
    char paramOutBuf[bufferLen] = {0};
    const char *hook_mode = "startup:";
    int ret = GetParameter("libc.hook_mode", "", paramOutBuf, bufferLen);
    if (ret > 0 && strncmp(paramOutBuf, hook_mode, strlen(hook_mode)) == 0) {
        TAG_LOGI(AAFwkTag::APPMGR, "HandleTimeOut, Hook_mode: no handle time out");
        return;
    }
    auto appRecord = AppEventUtil::GetInstance().RemoveEvent(event.GetEventId(), event.GetParam());
    switch (event.GetEventId()) {
        case AMSEventHandler::TERMINATE_ABILITY_TIMEOUT_MSG:
            appRunningManager_->HandleTerminateTimeOut(event.GetParam());
            break;
        case AMSEventHandler::TERMINATE_APPLICATION_TIMEOUT_MSG:
            SendHiSysEvent(event.GetEventId(), appRecord);
            HandleTerminateApplicationTimeOut(appRecord);
            break;
        case AMSEventHandler::START_SPECIFIED_PROCESS_TIMEOUT_MSG:
            SendHiSysEvent(event.GetEventId(), appRecord);
            HandleStartSpecifiedProcessTimeout(appRecord);
            break;
        case AMSEventHandler::START_PROCESS_SPECIFIED_ABILITY_TIMEOUT_MSG:
        case AMSEventHandler::ADD_ABILITY_STAGE_INFO_TIMEOUT_MSG:
            SendHiSysEvent(event.GetEventId(), appRecord);
            HandleAddAbilityStageTimeOut(appRecord);
            break;
        case AMSEventHandler::START_SPECIFIED_ABILITY_TIMEOUT_MSG:
            SendHiSysEvent(event.GetEventId(), appRecord);
            HandleStartSpecifiedAbilityTimeOut(appRecord);
            break;
        case AMSEventHandler::TERMINATE_APPLICATION_HALF_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_PROCESS_HALF_TIMEOUT_MSG:
        case AMSEventHandler::START_PROCESS_SPECIFIED_ABILITY_HALF_TIMEOUT_MSG:
        case AMSEventHandler::ADD_ABILITY_STAGE_INFO_HALF_TIMEOUT_MSG:
        case AMSEventHandler::START_SPECIFIED_ABILITY_HALF_TIMEOUT_MSG:
            SendHiSysEvent(event.GetEventId(), appRecord);
            break;
        case AMSEventHandler::RENDER_ATTACH_TIMEOUT_MSG:
            HandleRenderAttachTimeout(event.GetParam());
            break;
#ifdef SUPPORT_CHILD_PROCESS
        case AMSEventHandler::CHILD_PROCESS_ATTACH_TIMEOUT_MSG:
            HandleChildProcessAttachTimeout(event.GetParam());
            break;
#endif // SUPPORT_CHILD_PROCESS
        case AMSEventHandler::PRELOAD_ATTACH_TIMEOUT_MSG:
            HandlePreloadAttachTimeout(event.GetParam());
            break;
        default:
            break;
    }
}

void AppMgrServiceInner::HandleAbilityAttachTimeOut(const sptr<IRemoteObject> &token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    appRunningManager_->HandleAbilityAttachTimeOut(token, shared_from_this());
}

void AppMgrServiceInner::PrepareTerminate(const sptr<IRemoteObject> &token, bool clearMissionFlag)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    appRunningManager_->PrepareTerminate(token, clearMissionFlag);
    if (!clearMissionFlag) {
        return;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        return;
    }
    auto abilityRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (!abilityRecord) {
        return;
    }
    CheckCleanAbilityByLowMem(appRecord, abilityRecord, abilityRecord->GetState());
}

void AppMgrServiceInner::HandleTerminateApplicationTimeOut(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    TerminateApplication(appRecord);
}

void AppMgrServiceInner::TerminateApplication(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    appRecord->SetState(ApplicationState::APP_STATE_TERMINATED);
    AppfreezeManager::GetInstance()->ClearAppfreezeTasks(
        appRecord->GetPid(), appRecord->GetUid(), appRecord->GetRecordId());
    appRecord->RemoveAppDeathRecipient();
    appRecord->SetApplicationClient(nullptr);
    appRecord->SetProcessChangeReason(ProcessChangeReason::REASON_APP_TERMINATED_TIMEOUT);
    OnAppStateChanged(appRecord, ApplicationState::APP_STATE_TERMINATED, false, false, false);
    pid_t pid = appRecord->GetPid();
    int32_t uid = appRecord->GetUid();
    if (pid > 0) {
        auto timeoutTask = [appRecord, pid, uid, innerServiceWeak = weak_from_this()]() {
            auto innerService = innerServiceWeak.lock();
            CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
            TAG_LOGI(AAFwkTag::APPMGR, "killProcessByPid %{public}d, uid: %{public}d", pid, uid);
            int32_t result = innerService->KillProcessByPid(pid, "TerminateApplication", false,
                appRecord->GetRecordId());
            innerService->SendProcessExitEvent(appRecord);
            if (result < 0) {
                TAG_LOGE(AAFwkTag::APPMGR, "killProcessByPid kill process fail");
                return;
            }
        };
        if (!taskHandler_) {
            TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ null");
            return;
        }
        taskHandler_->SubmitTaskJust(timeoutTask, "DelayKillProcess", AMSEventHandler::KILL_PROCESS_TIMEOUT);
    }
    appRunningManager_->RemoveAppRunningRecordById(appRecord->GetRecordId());
    if (!GetAppRunningStateByBundleName(appRecord->GetBundleName())) {
        RemoveRunningSharedBundleList(appRecord->GetBundleName());
    }
    OnProcessDied(appRecord);
    DelayedSingleton<CacheProcessManager>::GetInstance()->OnProcessKilled(appRecord);
    auto appInfo = appRecord->GetApplicationInfo();
    if (appInfo != nullptr && !appRunningManager_->IsAppExist(appInfo->accessTokenId)) {
        OnAppStopped(appRecord);
    }

    if (appDebugManager_) {
        auto info = MakeAppDebugInfo(appRecord, appRecord->IsDebugApp());
        appDebugManager_->RemoveAppDebugInfo(info);
    }
    ClearAppRunningDataForKeepAlive(appRecord);

    NotifyAppRunningStatusEvent(appRecord->GetBundleName(), uid, AbilityRuntime::RunningStatus::APP_RUNNING_STOP);
}

void AppMgrServiceInner::HandleAddAbilityStageTimeOut(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->IsStartSpecifiedAbility() && startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnTimeoutResponse(appRecord->GetSpecifiedRequestId(), appRecord->GetUserId());
    }
    appRecord->ResetSpecifiedRequest();

    if (appRecord->IsNewProcessRequest() && startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnNewProcessRequestTimeoutResponse(appRecord->GetNewProcessRequestId(),
            appRecord->GetUserId());
    }
    appRecord->ResetNewProcessRequest();

    KillApplicationByRecord(appRecord);
}

void AppMgrServiceInner::GetRunningProcessInfoByToken(
    const sptr<IRemoteObject> &token, AppExecFwk::RunningProcessInfo &info)
{
    appQueryHelper_.GetRunningProcessInfoByToken(token, info);
}

int32_t AppMgrServiceInner::GetRunningProcessInfoByPid(const pid_t pid,
    OHOS::AppExecFwk::RunningProcessInfo &info) const
{
    return appQueryHelper_.GetRunningProcessInfoByPid(pid, info);
}

int32_t AppMgrServiceInner::GetRunningProcessInfoByChildProcessPid(const pid_t childPid,
    OHOS::AppExecFwk::RunningProcessInfo &info) const
{
    return appQueryHelper_.GetRunningProcessInfoByChildProcessPid(childPid, info);
}

void AppMgrServiceInner::UpdateUIExtensionPreloadState(const std::shared_ptr<AppRunningRecord> &appRecord, bool state)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    if (!AAFwk::UIExtensionWrapper::IsUIExtension(appRecord->GetExtensionType())) {
        TAG_LOGE(AAFwkTag::APPMGR, "not uiExt,type:%{public}d", appRecord->GetExtensionType());
        return;
    }

    bool oldState = appRecord->GetUIExtensionPreloadState();
    TAG_LOGD(AAFwkTag::APPMGR, "UIExtension preload state update from: %{public}d to: %{public}d", oldState, state);
    if (oldState != state) {
        appRecord->SetUIExtensionPreloadState(state);
    }
    TAG_LOGD(AAFwkTag::APPMGR, "UIExtension preload state update to: %{public}d",
        appRecord->GetUIExtensionPreloadState());
}

void AppMgrServiceInner::UpdateWindowStageCreatedPreloadState(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    appRecord->SetPreloadMode(PreloadMode::PRELOAD_BY_PHASE);
    appRecord->SetPreloadPhase(PreloadPhase::WINDOW_STAGE_CREATED);
    appRecord->SetPreloadState(PreloadState::PRELOADING);
}

bool AppMgrServiceInner::SetPreloadFlagForProcessInfo(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    return appQueryHelper_.SetPreloadFlagForProcessInfo(appRecord);
}

void AppMgrServiceInner::SetAbilityForegroundingFlagToAppRecord(const pid_t pid) const
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall()) {
        return;
    }

    appRunningManager_->SetAbilityForegroundingFlagToAppRecord(pid);
}

void AppMgrServiceInner::LoadResidentProcess(const std::vector<AppExecFwk::BundleInfo> &infos)
{
    TAG_LOGI(AAFwkTag::APPMGR, "%{public}s call", __func__);

    TAG_LOGI(AAFwkTag::APPMGR, "info size: [%{public}zu]", infos.size());
    StartResidentProcess(infos, -1, true);
}

void AppMgrServiceInner::StartResidentProcess(const std::vector<BundleInfo> &infos, int restartCount,
    bool isEmptyKeepAliveApp)
{
    TAG_LOGI(AAFwkTag::APPMGR, "startResidentProcess");
    if (infos.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "infos null");
        return;
    }

    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }

    for (auto &bundle : infos) {
        TAG_LOGI(AAFwkTag::APPMGR, "processName: [%{public}s]", bundle.applicationInfo.process.c_str());
        if (bundle.applicationInfo.process.empty()) {
            continue;
        }
        auto processName = bundle.applicationInfo.process;
        // Inspection records
        auto appRecord = appRunningManager_->CheckAppRunningRecordIsExist(
            bundle.applicationInfo.name, processName, bundle.applicationInfo.uid, bundle);
        if (appRecord) {
            TAG_LOGI(AAFwkTag::APPMGR, "processName [%{public}s] already exists", processName.c_str());
            continue;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "processName: [%{public}s]", processName.c_str());
        StartEmptyResidentProcess(bundle, processName, restartCount, isEmptyKeepAliveApp);
    }
}

void AppMgrServiceInner::StartEmptyResidentProcess(
    const BundleInfo &info, const std::string &processName, int restartCount, bool isEmptyKeepAliveApp)
{
    TAG_LOGI(AAFwkTag::APPMGR, "start bundle [%{public}s | processName [%{public}s]]", info.name.c_str(),
        processName.c_str());
    if (!CheckRemoteClient() || !appRunningManager_) {
        TAG_LOGI(AAFwkTag::APPMGR, "startResidentProcess fail");
        return;
    }

    bool appExistFlag = appRunningManager_->IsAppExist(info.applicationInfo.accessTokenId);
    bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(info.uid);
    auto appInfo = std::make_shared<ApplicationInfo>(info.applicationInfo);

    if (!appMultiUserExistFlag) {
        NotifyAppRunningStatusEvent(info.name, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return;
    }

    auto appRecord = appRunningManager_->CreateAppRunningRecord(appInfo, processName, info, "");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "start process [%{public}s] fail", processName.c_str());
        return;
    }

    StartProcess(appInfo->name, processName, 0, appRecord, appInfo->uid, info, appInfo->bundleName, 0, appExistFlag);

    // If it is empty, the startup failed
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "start process [%{public}s] fail", processName.c_str());
        return;
    }

    if (restartCount > 0) {
        TAG_LOGI(AAFwkTag::APPMGR, "startEmptyResidentProcess restartCount: [%{public}d]", restartCount);
        appRecord->SetRestartResidentProcCount(restartCount);
    }
    appRecord->SetEmptyKeepAliveAppState(isEmptyKeepAliveApp);
    appRecord->SetKeepAliveEnableState(true);

    appRecord->SetTaskHandler(taskHandler_);
    appRecord->SetEventHandler(eventHandler_);
    std::vector<HapModuleInfo> hapModuleInfos;
    for (auto &iter : info.hapModuleInfos) {
        std::string keepAliveName = (appInfo->process.empty())?(appInfo->bundleName):(appInfo->process);
        std::string moduleProcessName = (iter.process.empty())?(appInfo->bundleName):(iter.process);
        if (keepAliveName == moduleProcessName) {
            hapModuleInfos.emplace_back(iter);
        }
    }
    appRecord->AddModules(appInfo, hapModuleInfos);
    TAG_LOGI(AAFwkTag::APPMGR, "StartEmptyResidentProcess of pid : [%{public}d], ",
        appRecord->GetPid());
}

bool AppMgrServiceInner::CheckRemoteClient()
{
    if (!remoteClientManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return false;
    }

    if (!remoteClientManager_->GetSpawnClient()) {
        TAG_LOGE(AAFwkTag::APPMGR, "appSpawnClient null");
        return false;
    }

    if (!remoteClientManager_->GetBundleManagerHelper()) {
        TAG_LOGE(AAFwkTag::APPMGR, "get bundle manager helper fail");
        return false;
    }
    return true;
}

void AppMgrServiceInner::RestartKeepAliveProcess(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGI(AAFwkTag::APPMGR, "restart keep-alive process begins.");
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (!CheckRemoteClient() || !appRecord || !appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "restart keep-alive fail");
        return;
    }

    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    BundleInfo bundleInfo;
    auto userId = GetUserIdByUid(appRecord->GetUid());
    if (IN_PROCESS_CALL(bundleMgrHelper->GetCloneBundleInfo(appRecord->GetBundleName(),
        BUNDLE_INFO_FLAG_CLONE_WITH_APP_HAP_ABILITY_EXT,
        appRecord->GetAppIndex(), bundleInfo, userId)) != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "getCloneBundleInfo fail");
        return;
    }
    std::vector<BundleInfo> infos;
    infos.emplace_back(bundleInfo);
    TAG_LOGI(AAFwkTag::APPMGR, "keepAliveProcess %{public}s", appRecord->GetProcessName().c_str());
    NotifyStartKeepAliveProcess(infos, appRecord->GetPid());
}

void AppMgrServiceInner::RestartResidentProcess(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    struct timespec t;
    t.tv_sec = 0;
    t.tv_nsec = 0;
    clock_gettime(CLOCK_MONOTONIC, &t);
    appRecord->SetRestartTimeMillis(static_cast<int64_t>(((t.tv_sec) * NANOSECONDS + t.tv_nsec) / MICROSECONDS));
    appRecord->DecRestartResidentProcCount();

    auto findRestartResidentTask = [appRecord](const std::shared_ptr<AppRunningRecord> &appRunningRecord) {
        return (appRecord != nullptr && appRecord->GetBundleName() == appRunningRecord->GetBundleName());
    };

    {
        std::lock_guard guard(restartResidentTaskListMutex_);
        auto findIter = find_if(restartResidentTaskList_.begin(), restartResidentTaskList_.end(),
            findRestartResidentTask);
        if (findIter != restartResidentTaskList_.end()) {
            restartResidentTaskList_.erase(findIter);
        }
    }

    if (!CheckRemoteClient() || !appRecord || !appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "restart resident fail");
        return;
    }

    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return;
    }
    BundleInfo bundleInfo;
    auto userId = GetUserIdByUid(appRecord->GetUid());
    if (!IN_PROCESS_CALL(bundleMgrHelper->GetBundleInfo(
        appRecord->GetBundleName(),
        BundleFlag::GET_BUNDLE_WITH_REQUESTED_PERMISSION,
        bundleInfo, userId))) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBundleInfo fail");
        return;
    }
    std::vector<BundleInfo> infos;
    infos.emplace_back(bundleInfo);
    TAG_LOGI(AAFwkTag::APPMGR, "residentProcess [%{public}s] remaining restarts num: [%{public}d]",
        appRecord->GetProcessName().c_str(), (int)appRecord->GetRestartResidentProcCount());
    StartResidentProcess(infos, appRecord->GetRestartResidentProcCount(), appRecord->IsEmptyKeepAliveApp());
}

bool AppMgrServiceInner::IsSubscriberControlledAndNotifyAppStatusByCommonEventName(const std::string &bundleName,
    const std::string &eventName, const Want &want)
{
    EventFwk::CommonEventData commonData {want};
    std::set<std::string> permissionControlEvents = {
        EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED,
        EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_RESTARTED
    };
    if (permissionControlEvents.find(eventName) == permissionControlEvents.end()) {
        TAG_LOGI(AAFwkTag::APPMGR, "bundle name: %{public}s, normal event: %{public}s",
            bundleName.c_str(), eventName.c_str());
        EventFwk::CommonEventManager::PublishCommonEvent(commonData);
        return false;
    }
    EventFwk::CommonEventPublishInfo eventPublishData;
    std::vector<std::string> permissions;
    permissions.emplace_back(AAFwk::PermissionConstants::PERMISSION_LISTEN_BUNDLE_CHANGE);
    eventPublishData.SetBundleName(bundleName);
    eventPublishData.SetSubscriberPermissions(permissions);
    eventPublishData.SetSubscriberType(EventFwk::SubscriberType::SYSTEM_SUBSCRIBER_TYPE);
    eventPublishData.SetValidationRule(EventFwk::ValidationRule::OR);
    EventFwk::CommonEventManager::PublishCommonEvent(commonData, eventPublishData);
    return true;
}

void AppMgrServiceInner::NotifyAppStatus(const std::string &bundleName, int32_t appIndex, const std::string &eventData)
{
    TAG_LOGD(AAFwkTag::APPMGR, "bundle name is %{public}s, event is %{public}s",
        bundleName.c_str(), eventData.c_str());
    Want want;
    want.SetAction(eventData);
    ElementName element;
    element.SetBundleName(bundleName);
    want.SetElement(element);
    want.SetParam(Constants::USER_ID, 0);
    want.SetParam(Constants::APP_INDEX, appIndex);
    IsSubscriberControlledAndNotifyAppStatusByCommonEventName(bundleName, eventData, want);
}

void AppMgrServiceInner::NotifyAppStatusByCallerUid(const std::string &bundleName, const int32_t tokenId,
    const int32_t userId, const int32_t callerUid, const int32_t targetUid, const std::string &eventData)
{
    TAG_LOGI(AAFwkTag::APPMGR,
        "%{public}s call, bundle name: %{public}s, userId: %{public}d, event: %{public}s", __func__,
        bundleName.c_str(), userId, eventData.c_str());
    Want want;
    want.SetAction(eventData);
    ElementName element;
    element.SetBundleName(bundleName);
    want.SetElement(element);
    want.SetParam(TOKEN_ID, tokenId);
    want.SetParam(Constants::USER_ID, userId);
    want.SetParam(Constants::UID, callerUid);
    want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    want.SetParam(TARGET_UID_KEY, targetUid);
    IsSubscriberControlledAndNotifyAppStatusByCommonEventName(bundleName, eventData, want);
}

int32_t AppMgrServiceInner::RegisterApplicationStateObserver(const sptr<IApplicationStateObserver> &observer,
    const std::vector<std::string> &bundleNameList, const AppStateFilter &appStateFilter)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterApplicationStateObserver(
        observer, bundleNameList, appStateFilter);
}

int32_t AppMgrServiceInner::UnregisterApplicationStateObserver(const sptr<IApplicationStateObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterApplicationStateObserver(observer);
}

int32_t AppMgrServiceInner::RegisterImageProcessStateObserver(const sptr<IImageProcessStateObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterImageProcessStateObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterImageProcessStateObserver(const sptr<IImageProcessStateObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterImageProcessStateObserver(observer);
}

int32_t AppMgrServiceInner::RegisterAppForegroundStateObserver(const sptr<IAppForegroundStateObserver> &observer)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterAppForegroundStateObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterAppForegroundStateObserver(const sptr<IAppForegroundStateObserver> &observer)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterAppForegroundStateObserver(observer);
}


int32_t AppMgrServiceInner::RegisterProcessLifecycleObserver(const sptr<IProcessLifecycleObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterProcessLifecycleObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterProcessLifecycleObserver(const sptr<IProcessLifecycleObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterProcessLifecycleObserver(observer);
}

int32_t AppMgrServiceInner::RegisterFocusedApplicationObserver(const sptr<IFocusedApplicationObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterFocusedApplicationObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterFocusedApplicationObserver(const sptr<IFocusedApplicationObserver> &observer)
{
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterFocusedApplicationObserver(observer);
}

int32_t AppMgrServiceInner::RegisterAbilityForegroundStateObserver(
    const sptr<IAbilityForegroundStateObserver> &observer)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    CHECK_CALLER_IS_SYSTEM_APP;
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->RegisterAbilityForegroundStateObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterAbilityForegroundStateObserver(
    const sptr<IAbilityForegroundStateObserver> &observer)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    return DelayedSingleton<AppStateObserverManager>::GetInstance()->UnregisterAbilityForegroundStateObserver(observer);
}

int32_t AppMgrServiceInner::GetForegroundApplications(std::vector<AppStateData> &list)
{
    return appQueryHelper_.GetForegroundApplications(list);
}

void AppMgrServiceInner::GetForegroundAbilityTokensByPid(pid_t pid, std::vector<uintptr_t> &tokens) const
{
    tokens.clear();
    if (appRunningManager_ == nullptr) {
        return;
    }
    auto appRecord = appRunningManager_->GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        return;
    }
    for (const auto &moduleRecord : appRecord->GetAllModuleRecord()) {
        if (moduleRecord == nullptr) {
            continue;
        }
        for (const auto &abilityItem : moduleRecord->GetAbilities()) {
            const auto &ability = abilityItem.second;
            if (ability != nullptr && ability->GetState() == AbilityState::ABILITY_STATE_FOREGROUND) {
                tokens.push_back(reinterpret_cast<uintptr_t>(ability->GetToken().GetRefPtr()));
            }
        }
    }
}

int AppMgrServiceInner::StartUserTestProcess(
    const AAFwk::Want &want, const sptr<IRemoteObject> &observer, const BundleInfo &bundleInfo, int32_t userId)
{
    TAG_LOGI(AAFwkTag::APPMGR, "enter");
    if (!observer) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }

    std::string bundleName = want.GetStringParam("-b");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid bundle name");
        return ERR_INVALID_VALUE;
    }

    KillProcessConfig config{false, false, "StartUserTestProcess"};
    int32_t appIndex = 0;
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    bundleMgrHelper->GetDualModeBundleInfo(bundleName, userId, appIndex);
    if (KillApplicationByUserIdLocked(bundleName, appIndex, userId, config)) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill app fail");
        return ERR_INVALID_VALUE;
    }

    HapModuleInfo hapModuleInfo;
    if (GetHapModuleInfoForTestRunner(want, observer, bundleInfo, hapModuleInfo)) {
        TAG_LOGE(AAFwkTag::APPMGR, "get HapModuleInfo fail");
        return ERR_INVALID_VALUE;
    }

    std::string processName;
    MakeProcessName(std::make_shared<ApplicationInfo>(bundleInfo.applicationInfo), hapModuleInfo, processName);
    if (appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) {
        processName += std::to_string(appIndex);
    }
    TAG_LOGI(AAFwkTag::APPMGR, "processName: [%{public}s]", processName.c_str());

    // Inspection records
    auto appRecord = appRunningManager_->CheckAppRunningRecordIsExist(
        bundleInfo.applicationInfo.name, processName, bundleInfo.applicationInfo.uid, bundleInfo);
    if (appRecord) {
        TAG_LOGI(AAFwkTag::APPMGR, "processName [%{public}s] already exists", processName.c_str());
        return ERR_INVALID_VALUE;
    }

    return StartEmptyProcess(want, observer, bundleInfo, processName, userId);
}

int AppMgrServiceInner::GetHapModuleInfoForTestRunner(const AAFwk::Want &want, const sptr<IRemoteObject> &observer,
    const BundleInfo &bundleInfo, HapModuleInfo &hapModuleInfo)
{
    TAG_LOGI(AAFwkTag::APPMGR, "enter");
    if (!observer) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }

    bool moduleJson = false;
    if (!bundleInfo.hapModuleInfos.empty()) {
        moduleJson = bundleInfo.hapModuleInfos.back().isModuleJson;
    }
    if (moduleJson) {
        std::string moduleName = want.GetStringParam("-m");
        if (moduleName.empty()) {
            UserTestAbnormalFinish(observer, "No module name is specified.");
            return ERR_INVALID_VALUE;
        }

        bool found = false;
        for (auto item : bundleInfo.hapModuleInfos) {
            if (item.moduleName == moduleName) {
                hapModuleInfo = item;
                found = true;
                break;
            }
        }
        if (!found) {
            UserTestAbnormalFinish(observer, "The specified module name is not found.");
            return ERR_INVALID_VALUE;
        }
    }
    return ERR_OK;
}

int AppMgrServiceInner::UserTestAbnormalFinish(const sptr<IRemoteObject> &observer, const std::string &msg)
{
    sptr<AAFwk::ITestObserver> observerProxy = iface_cast<AAFwk::ITestObserver>(observer);
    if (!observerProxy) {
        TAG_LOGE(AAFwkTag::APPMGR, "get ITestObserver proxy fail");
        return ERR_INVALID_VALUE;
    }
    observerProxy->TestFinished(msg, -1);
    return ERR_OK;
}

int AppMgrServiceInner::StartEmptyProcess(const AAFwk::Want &want, const sptr<IRemoteObject> &observer,
    const BundleInfo &info, const std::string &processName, const int userId)
{
    TAG_LOGI(AAFwkTag::APPMGR, "enter bundle [%{public}s | processName [%{public}s]]", info.name.c_str(),
        processName.c_str());
    if (!CheckRemoteClient() || !appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "start test fail");
        return ERR_INVALID_VALUE;
    }

    bool appExistFlag = appRunningManager_->IsAppExist(info.applicationInfo.accessTokenId);
    bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(info.uid);
    auto appInfo = std::make_shared<ApplicationInfo>(info.applicationInfo);
    if (!appMultiUserExistFlag) {
        NotifyAppRunningStatusEvent(info.name, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    auto appRecord = CreateAppRunningRecord(appInfo, processName, info);
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, ERR_INVALID_VALUE);

    auto isDebug = want.GetBoolParam(DEBUG_APP, false);
    TAG_LOGI(AAFwkTag::APPMGR, "setDebug: %{public}s", (isDebug ? "true" : "false"));
    appRecord->SetDebugApp(isDebug);
    bool isDebugFromLocal = want.GetBoolParam(DEBUG_FROM, false);
    TAG_LOGI(AAFwkTag::APPMGR, "SetDebugFromLocal: %{public}d", isDebugFromLocal);
    appRecord->SetDebugFromLocal(isDebugFromLocal);
    if (want.GetBoolParam(COLD_START, false)) {
        appRecord->SetDebugApp(true);
    }

    std::shared_ptr<UserTestRecord> testRecord = std::make_shared<UserTestRecord>();
    if (!testRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "make userTestRecord fail");
        return ERR_INVALID_VALUE;
    }
    testRecord->want = want;
    testRecord->observer = observer;
    testRecord->isFinished = false;
    testRecord->userId = userId;
    appRecord->SetUserTestInfo(testRecord);

    int32_t appIndex = 0;
    if (want.HasParameter(DLP_INDEX)) {
        int32_t defaultAppIndex = 0;
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
        appIndex = want.GetIntParam(DLP_INDEX, defaultAppIndex);
    } else {
        appIndex = appInfo->appIndex;
    }
    uint64_t startFlags = AppspawnUtil::BuildStartFlags(want, info.applicationInfo);
    StartProcess(appInfo->name, processName, startFlags, appRecord, appInfo->uid, info, appInfo->bundleName,
        appIndex, appExistFlag);

    // If it is empty, the startup failed
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, ERR_INVALID_VALUE);
    appRecord->SetTaskHandler(taskHandler_);
    appRecord->SetEventHandler(eventHandler_);
    appRecord->AddModules(appInfo, info.hapModuleInfos);
    TAG_LOGI(AAFwkTag::APPMGR, "startEmptyProcess pid: [%{public}d]", appRecord->GetPid());

    return ERR_OK;
}

std::shared_ptr<AppRunningRecord> AppMgrServiceInner::CreateAppRunningRecord(std::shared_ptr<ApplicationInfo> appInfo,
    const std::string &processName, const BundleInfo &bundleInfo)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid appRunningManager");
        return nullptr;
    }
    auto isSupportMultiInstance = AAFwk::AppUtils::GetInstance().IsSupportMultiInstance();
    auto isMultiInstance =
        appInfo == nullptr ? false : appInfo->multiAppMode.multiAppModeType == MultiAppModeType::MULTI_INSTANCE;
    if (isSupportMultiInstance && isMultiInstance) {
        return appRunningManager_->CreateAppRunningRecord(appInfo, processName, bundleInfo, APP_INSTANCE_KEY_0);
    }
    return appRunningManager_->CreateAppRunningRecord(appInfo, processName, bundleInfo, "");
}

int AppMgrServiceInner::FinishUserTest(
    const std::string &msg, const int64_t &resultCode, const std::string &bundleName, const pid_t &pid)
{
    TAG_LOGI(AAFwkTag::APPMGR, "enter");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid bundle name");
        return ERR_INVALID_VALUE;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return ERR_INVALID_VALUE;
    }

    auto userTestRecord = appRecord->GetUserTestInfo();
    if (!userTestRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "unstart user test");
        return ERR_INVALID_VALUE;
    }

    FinishUserTestLocked(msg, resultCode, appRecord);

    KillProcessConfig config{false, false, "FinishUserTest"};
    int ret = KillApplicationByUserIdLocked(bundleName, 0, userTestRecord->userId, config);
    if (ret) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill process fail");
        return ret;
    }

    return ERR_OK;
}

int AppMgrServiceInner::FinishUserTestLocked(
    const std::string &msg, const int64_t &resultCode, const std::shared_ptr<AppRunningRecord> &appRecord)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Enter");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid appRecord");
        return ERR_INVALID_VALUE;
    }

    std::lock_guard<ffrt::mutex> lock(userTestLock_);
    auto userTestRecord = appRecord->GetUserTestInfo();
    if (!userTestRecord) {
        TAG_LOGD(AAFwkTag::APPMGR, "not start user test");
        return ERR_INVALID_VALUE;
    }
    if (!userTestRecord->isFinished) {
        sptr<AAFwk::ITestObserver> observerProxy = iface_cast<AAFwk::ITestObserver>(userTestRecord->observer);
        if (!observerProxy) {
            TAG_LOGE(AAFwkTag::APPMGR, "get iTestObserver proxy fail");
            return ERR_INVALID_VALUE;
        }
        observerProxy->TestFinished(msg, resultCode);

        userTestRecord->isFinished = true;
    }

    return ERR_OK;
}

void AppMgrServiceInner::StartSpecifiedAbility(const AAFwk::Want &want, const AppExecFwk::AbilityInfo &abilityInfo,
    const AbilityRuntime::StartSpecifiedParam &param)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Start specified ability.");
    if (!CheckRemoteClient()) {
        return;
    }

    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo.applicationInfo);

    int32_t appIndex = 0;
    if (want.HasParameter(DLP_INDEX)) {
        int32_t defaultAppIndex = 0;
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
        appIndex = want.GetIntParam(DLP_INDEX, defaultAppIndex);
    } else {
        appIndex = abilityInfo.appIndex;
    }
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
        return;
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return;
    }

    std::string specifiedProcessFlag = GetSpecifiedProcessFlag(abilityInfo, want);
    auto abilityInfoPtr = std::make_shared<AbilityInfo>(abilityInfo);
    std::string processName;
    if (specifiedProcessFlag == "") {
        ResolveProcessName(abilityInfoPtr, appInfo, hapModuleInfo, appIndex,
            specifiedProcessFlag, param.processMode, param.requestId, processName);
    } else {
        processName = want.GetStringParam(SPECIFED_PROCESS_CALLER_PROCESS);
        const_cast<AAFwk::Want&>(want).RemoveParam(SPECIFED_PROCESS_CALLER_PROCESS);
    }
    bool isExtensionSandBox = IsIsolateExtensionSandBox(abilityInfoPtr, hapModuleInfo);

    std::vector<HapModuleInfo> hapModules;
    hapModules.emplace_back(hapModuleInfo);

    std::shared_ptr<AppRunningRecord> appRecord;
    auto instanceKey = want.GetStringParam(Want::APP_INSTANCE_KEY);
    auto customProcessFlag = param.customProcess;
    appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name, processName, appInfo->uid, bundleInfo,
        "", nullptr, instanceKey, customProcessFlag);
    if (!appRecord) {
        auto ret = TryToUseImageInfo(abilityInfoPtr, appInfo, nullptr, "", appIndex, processName,
            instanceKey, "", customProcessFlag, appRecord, PreloadMode::PRELOAD_NONE);
        if (ret != ERR_OK) {
            return;
        }
        ReportEventToRSS(abilityInfo, appRecord);
    }
    if (!appRecord) {
        bool appExistFlag = appRunningManager_->IsAppExist(appInfo->accessTokenId);
        bool appMultiUserExistFlag = appRunningManager_->CheckAppRunningRecordIsExistByUid(bundleInfo.uid);
        if (!appMultiUserExistFlag) {
            NotifyAppRunningStatusEvent(
                bundleInfo.name, appInfo->uid, AbilityRuntime::RunningStatus::APP_RUNNING_START);
        }
        // new app record
        appRecord = appRunningManager_->CreateAppRunningRecord(appInfo, processName, bundleInfo, instanceKey,
            customProcessFlag);
        if (!appRecord) {
            TAG_LOGE(AAFwkTag::APPMGR, "start process [%{public}s] fail", processName.c_str());
            return;
        }
        if (hapModuleInfo.isStageBasedModel && !IsMainProcess(appInfo, processName)) {
            appRecord->SetEmptyKeepAliveAppState(false);
            appRecord->SetMainProcess(false);
            TAG_LOGD(AAFwkTag::APPMGR, "The process %{public}s will not keepalive", hapModuleInfo.process.c_str());
        }
        auto wantPtr = std::make_shared<AAFwk::Want>(want);
        if (wantPtr != nullptr) {
            appRecord->SetCallerPid(wantPtr->GetIntParam(Want::PARAM_RESV_CALLER_PID, -1));
            appRecord->SetCallerUid(wantPtr->GetIntParam(Want::PARAM_RESV_CALLER_UID, -1));
            appRecord->SetCallerTokenId(wantPtr->GetIntParam(Want::PARAM_RESV_CALLER_TOKEN, -1));
            appRecord->SetDebugApp(wantPtr->GetBoolParam(DEBUG_APP, false));
            appRecord->SetDebugFromLocal(wantPtr->GetBoolParam(DEBUG_FROM, false));
            if (appRecord->IsDebugApp()) {
                ProcessAppDebug(appRecord, true);
            }
            appRecord->SetNativeDebug(wantPtr->GetBoolParam("nativeDebug", false));
            if (wantPtr->GetBoolParam(COLD_START, false)) {
                appRecord->SetDebugApp(true);
            }
            appRecord->SetPerfCmd(wantPtr->GetStringParam(PERF_CMD));
            appRecord->SetErrorInfoEnhance(wantPtr->GetBoolParam(ERROR_INFO_ENHANCE, false));
            appRecord->SetMultiThread(wantPtr->GetBoolParam(MULTI_THREAD, false));
        }
        if (param.isPreloadStart) {
            UpdateWindowStageCreatedPreloadState(appRecord);
        }
        appRecord->SetProcessAndExtensionType(abilityInfoPtr);
        appRecord->SetStartupTaskData(want);
        appRecord->SetTaskHandler(taskHandler_);
        appRecord->SetEventHandler(eventHandler_);
        appRecord->SendEventForSpecifiedAbility();
        appRecord->SetAppIndex(appIndex);
        appRecord->SetExtensionSandBoxFlag(isExtensionSandBox);
        uint64_t startFlags = AppspawnUtil::BuildStartFlags(want, abilityInfo);
        StartProcess(appInfo->name, processName, startFlags, appRecord, appInfo->uid, bundleInfo, appInfo->bundleName,
            appIndex, appExistFlag);

        appRecord->SetSpecifiedAbilityFlagAndWant(param.requestId, want, hapModuleInfo.moduleName);
        appRecord->AddModules(appInfo, hapModules);
    } else {
        TAG_LOGD(AAFwkTag::APPMGR, "process is exist");
        appRecord->TryToUpdateWorkProcessInfo();
        CheckMakeImageState(appRecord, ImageError::ERR_TEMPLATE_HAS_BEEN_USED);
        auto isDebugApp = want.GetBoolParam(DEBUG_APP, false);
        if (isDebugApp && !appRecord->IsDebugApp()) {
            ProcessAppDebug(appRecord, isDebugApp);
        }

        appRecord->SetSpecifiedAbilityFlagAndWant(param.requestId, want, hapModuleInfo.moduleName);
        auto moduleRecord = appRecord->GetModuleRecordByModuleName(appInfo->bundleName, hapModuleInfo.moduleName);
        if (!moduleRecord) {
            TAG_LOGD(AAFwkTag::APPMGR, "module record is nullptr, add modules");
            appRecord->AddModules(appInfo, hapModules);
            appRecord->AddAbilityStageBySpecifiedAbility(appInfo->bundleName);
        } else if (!appRecord->AddAbilityStageBySpecifiedAbility(appInfo->bundleName)) {
            TAG_LOGD(AAFwkTag::APPMGR, "schedule accept want");
            ReportAbilityStartInfoForSpecified(appRecord, abilityInfo);
            appRecord->ScheduleAcceptWant(hapModuleInfo.moduleName);
        }
    }
}

void AppMgrServiceInner::RegisterStartSpecifiedAbilityResponse(const sptr<IStartSpecifiedAbilityResponse> &response)
{
    if (!response) {
        TAG_LOGE(AAFwkTag::APPMGR, "response null");
        return;
    }
    startSpecifiedAbilityResponse_ = response;
}

void AppMgrServiceInner::ScheduleAcceptWantDone(
    const int32_t recordId, const AAFwk::Want &want, const std::string &flag)
{
    TAG_LOGD(AAFwkTag::APPMGR, "ScheduleAcceptWantDone, flag: %{private}s", flag.c_str());

    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    auto requestId = appRecord->GetSpecifiedRequestId();
    appRecord->ScheduleAcceptWantDone();
    appRecord->ResetSpecifiedRequest();
    if (appRecord->GetSpecifiedProcessRequestId() == requestId) {
        appRecord->SetSpecifiedProcessRequestId(-1);
    }

    if (startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnAcceptWantResponse(want, flag, requestId, appRecord->GetUserId());
    }
}

void AppMgrServiceInner::SchedulePrepareTerminate(const pid_t pid, const std::string &moduleName)
{
    TAG_LOGD(AAFwkTag::APPKIT, "called");
    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    appRecord->SchedulePrepareTerminate(moduleName);
}

void AppMgrServiceInner::HandleStartSpecifiedAbilityTimeOut(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGI(AAFwkTag::APPMGR, "startSpecifiedAbility timeOut");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->IsStartSpecifiedAbility() && startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnTimeoutResponse(appRecord->GetSpecifiedRequestId(), appRecord->GetUserId());
    }
    appRecord->ResetSpecifiedRequest();

    KillApplicationByRecord(appRecord);
}

void AppMgrServiceInner::ScheduleNewProcessRequestDone(
    const int32_t recordId, const AAFwk::Want &want, const std::string &flag)
{
    TAG_LOGD(AAFwkTag::APPMGR, "ScheduleNewProcessRequestDone, flag: %{public}s", flag.c_str());

    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get appRecord fail");
        return;
    }
    auto requestId = appRecord->GetNewProcessRequestId();
    appRecord->ScheduleNewProcessRequestDone();
    appRecord->ResetNewProcessRequest();

    const std::string callerProcessName = appRecord->GetProcessName();
    if (startSpecifiedAbilityResponse_) {
        auto userId = appRecord->GetUserId();
        startSpecifiedAbilityResponse_->OnNewProcessRequestResponse(flag, userId, requestId, callerProcessName,
            recordId);
    }
    appRecord->ResetNewProcessRequest();
}

void AppMgrServiceInner::HandleStartSpecifiedProcessTimeout(std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called start specified process time out!");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (startSpecifiedAbilityResponse_) {
        startSpecifiedAbilityResponse_->OnNewProcessRequestTimeoutResponse(appRecord->GetNewProcessRequestId(),
            appRecord->GetUserId());
    }
    appRecord->ResetNewProcessRequest();
}

int32_t AppMgrServiceInner::DealWithUserConfiguration(const Configuration& config, const int32_t userId,
    int32_t &notifyUserId)
{
    if (multiUserConfigurationMgr_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "multiUserConfigurationMgr_ null");
        return ERR_INVALID_VALUE;
    }
    std::vector<std::string> changeKeyV;
    bool isNotifyUser0 = false;
    multiUserConfigurationMgr_->HandleConfiguration(userId, config, changeKeyV, isNotifyUser0);
    TAG_LOGI(AAFwkTag::APPMGR,
        "changeKeyV size: %{public}zu Config: %{public}s userId: %{public}d, NotifyUser0: %{public}d",
        changeKeyV.size(), config.GetName().c_str(), userId, static_cast<int32_t>(isNotifyUser0));

    if (!config.GetItem(AAFwk::GlobalConfigurationKey::THEME).empty() || !changeKeyV.empty()) {
        notifyUserId = userId;
        return ERR_OK;
    } else if (isNotifyUser0) {
        notifyUserId = U0_USER_ID;
        return ERR_OK;
    } else {
        TAG_LOGE(AAFwkTag::APPMGR, "changeKeyV empty");
        return ERR_INVALID_VALUE;
    }
}

int32_t AppMgrServiceInner::UpdateConfiguration(const Configuration &config, const int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }
    CHECK_CALLER_IS_SYSTEM_APP;
    auto ret = AAFwk::PermissionVerification::GetInstance()->VerifyUpdateConfigurationPerm();
    if (ret != ERR_OK) {
        return ret;
    }
    int32_t notifyUserId;
    ret = DealWithUserConfiguration(config, userId, notifyUserId);
    if (ret != ERR_OK) {
        return ret;
    }
    // all app
    appRunningManager_->UpdateConfiguration(config, notifyUserId);
    HandleConfigurationChange(config, notifyUserId);
    // notify
    std::lock_guard<ffrt::mutex> notifyLock(configurationObserverLock_);
    for (auto &item : configurationObservers_) {
        if (item.observer != nullptr && (notifyUserId == -1 || item.userId == 0 || item.userId == notifyUserId)) {
            item.observer->OnConfigurationUpdated(config);
        }
    }

    return ERR_OK;
}

int32_t AppMgrServiceInner::UpdateConfigurationByUserIds(
    const Configuration &config, const std::vector<int32_t> userIds)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }
    CHECK_CALLER_IS_SYSTEM_APP;
    auto ret = AAFwk::PermissionVerification::GetInstance()->VerifyUpdateConfigurationPerm();
    if (ret != ERR_OK) {
        return ret;
    }

    std::vector<int32_t> effectiveUserIds = userIds;
    if (effectiveUserIds.empty()) {
        std::vector<AccountSA::ForegroundOsAccount> accounts;
        auto errCode = AccountSA::OsAccountManager::GetForegroundOsAccounts(accounts);
        if (errCode != ERR_OK) {
            return errCode;
        }
        for (const auto &account : accounts) {
            effectiveUserIds.push_back(account.localId);
        }
    }

    int32_t result = ERR_OK;
    std::set<int32_t> notifiedUserIds;
    for (const auto& userId : effectiveUserIds) {
        int32_t notifyUserId = -1;
        ret = DealWithUserConfiguration(config, userId, notifyUserId);
        if (ret != ERR_OK) {
            TAG_LOGW(AAFwkTag::APPMGR, "DealWithUserConfiguration failed for userId: %{public}d", userId);
            continue;
        }

        int32_t updateResult = appRunningManager_->UpdateConfiguration(config, notifyUserId);
        if (updateResult != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "UpdateConfiguration failed for notifyUserId: %{public}d", notifyUserId);
            result = updateResult;
        }
        notifiedUserIds.emplace(notifyUserId);
    }
    if (!notifiedUserIds.empty()) {
        HandleConfigurationChange(config, notifiedUserIds);
        std::lock_guard<ffrt::mutex> notifyLock(configurationObserverLock_);
        for (auto &item : configurationObservers_) {
            if (item.observer != nullptr &&
                (item.userId == 0 || notifiedUserIds.find(item.userId) != notifiedUserIds.end())) {
                item.observer->OnConfigurationUpdated(config);
            }
        }
    }
    return result;
}

std::vector<BackgroundAppInfo> AppMgrServiceInner::GetBackgroundAppInfo(
    const std::vector<BackgroundAppInfo>& allowAppList)
{
    auto sceneSessionManager = SessionManagerLite::GetInstance().GetSceneSessionManagerLiteProxy();
    if (sceneSessionManager == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetSceneSessionManagerLiteProxy null");
        return {};
    }
    std::vector<RecentSessionInfo> recentMainSessionInfoList;
    auto resultCode = sceneSessionManager->GetRecentMainSessionInfoList(recentMainSessionInfoList);
    if (resultCode != WSError::WS_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetRecentMainSessionInfoList result:%{public}d size:%{public}zu.", resultCode,
            recentMainSessionInfoList.size());
        return {};
    }

    auto checkInAllowlist = [&allowAppList](const std::string& bundleName) {
        auto it =
            std::find_if(allowAppList.begin(), allowAppList.end(), [&bundleName](const BackgroundAppInfo& appInfo) {
                if (appInfo.bandleName == bundleName) {
                    return true;
                }
                return false;
            });
        if (it != allowAppList.end()) {
            return true;
        }
        return false;
    };

    std::vector<AppExecFwk::BackgroundAppInfo> backgroundAppInfoResult;
    for (const auto& sessionInfo : recentMainSessionInfoList) {
        if (!checkInAllowlist(sessionInfo.bundleName)) {
            TAG_LOGD(AAFwkTag::APPMGR, "not in whilelist bundleName:%{public}s appIndex :%{public}d.",
                sessionInfo.bundleName.c_str(), sessionInfo.appIndex);
            continue;
        }
        if (sessionInfo.sessionState != RecentSessionState::BACKGROUND) {
            TAG_LOGD(AAFwkTag::APPMGR, "not background app, bundleName:%{public}s appIndex :%{public}d.",
                sessionInfo.bundleName.c_str(), sessionInfo.appIndex);
            continue;
        }
        TAG_LOGD(AAFwkTag::APPMGR, "get sessionInfo bundleName:%{public}s appIndex :%{public}d.",
            sessionInfo.bundleName.c_str(), sessionInfo.appIndex);
        AppExecFwk::BackgroundAppInfo appInfo;
        appInfo.bandleName = sessionInfo.bundleName;
        appInfo.appIndex = sessionInfo.appIndex;
        backgroundAppInfoResult.push_back(appInfo);
    }

    return backgroundAppInfoResult;
}

int32_t AppMgrServiceInner::UpdateConfigurationForBackgroundApp(const std::vector<BackgroundAppInfo>& allowAppList,
    const AppExecFwk::ConfigurationPolicy& policy, const int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    CHECK_CALLER_IS_SYSTEM_APP;
    auto ret = AAFwk::PermissionVerification::GetInstance()->VerifyUpdateConfigurationPerm();
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification failed");
        return ret;
    }

    std::vector<BackgroundAppInfo> appInfos = GetBackgroundAppInfo(allowAppList);
    if (appInfos.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "no need backGround app color Switch");
        return ERR_INVALID_VALUE;
    }

    return appRunningManager_->UpdateConfigurationForBackgroundApp(appInfos, policy, userId);
}

int32_t AppMgrServiceInner::UpdateConfigurationByBundleName(const Configuration &config, const std::string &name,
    int32_t appIndex)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_INVALID_VALUE;
    }
    CHECK_CALLER_IS_SYSTEM_APP;
    auto ret = AAFwk::PermissionVerification::GetInstance()->VerifyUpdateAPPConfigurationPerm();
    if (ret != ERR_OK) {
        return ret;
    }
    if (appIndex == 0) {
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        int userId = -1;
        userId = GetValidUserId(userId);
        bundleMgrHelper->GetDualModeBundleInfo(name, userId, appIndex);
    }
    int32_t result = appRunningManager_->UpdateConfigurationByBundleName(config, name, appIndex);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "update error");
        return result;
    }
    return result;
}

void AppMgrServiceInner::HandleConfigurationChange(const Configuration& config, const int32_t userId)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    std::lock_guard lock(appStateCallbacksLock_);

    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr && (userId == -1 || item.userId == 0 || item.userId == userId)) {
            item.callback->NotifyConfigurationChange(config,
                UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID));
        }
    }
}

void AppMgrServiceInner::HandleConfigurationChange(const Configuration& config, const std::set<int32_t>& userIds)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    std::lock_guard lock(appStateCallbacksLock_);

    for (const auto &item : appStateCallbacks_) {
        if (item.userId == 0) {
            item.callback->NotifyConfigurationChange(config,
                UserController::GetInstance().GetForegroundUserId(DEFAULT_DISPLAY_ID));
        }
        if (item.callback != nullptr && userIds.find(item.userId) != userIds.end()) {
            item.callback->NotifyConfigurationChange(config, item.userId);
        }
    }
}

int32_t AppMgrServiceInner::RegisterConfigurationObserver(const sptr<IConfigurationObserver>& observer,
    const int32_t userId)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "caller not SA");
        return ERR_INVALID_VALUE;
    }

    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }
    std::lock_guard<ffrt::mutex> registerLock(configurationObserverLock_);
    auto it = std::find_if(configurationObservers_.begin(), configurationObservers_.end(),
        [&observer](const ConfigurationObserverWithUserId& item) {
            return (item.observer && item.observer->AsObject() == observer->AsObject());
        });
    if (it != configurationObservers_.end()) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer exist");
        return ERR_INVALID_VALUE;
    }
    if (userId >= 0) {
        configurationObservers_.push_back(ConfigurationObserverWithUserId { observer, userId });
    } else {
        configurationObservers_.push_back(
            ConfigurationObserverWithUserId { observer, GetUserIdByUid(IPCSkeleton::GetCallingUid()) });
    }
    return NO_ERROR;
}

int32_t AppMgrServiceInner::UnregisterConfigurationObserver(const sptr<IConfigurationObserver>& observer)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "caller not SA");
        return ERR_INVALID_VALUE;
    }
    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }
    std::lock_guard<ffrt::mutex> unregisterLock(configurationObserverLock_);
    auto it = std::find_if(configurationObservers_.begin(), configurationObservers_.end(),
        [&observer](const ConfigurationObserverWithUserId &item) {
            return (item.observer && item.observer->AsObject() == observer->AsObject());
        });
    if (it != configurationObservers_.end()) {
        configurationObservers_.erase(it);
        return NO_ERROR;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "end");
    return ERR_INVALID_VALUE;
}

void AppMgrServiceInner::InitGlobalConfiguration()
{
    std::shared_ptr<AppExecFwk::Configuration> globalConfiguration = std::make_shared<Configuration>();
    if (!globalConfiguration) {
        TAG_LOGE(AAFwkTag::APPMGR, "globalConfiguration null");
        return;
    }

#ifdef SUPPORT_SCREEN
    // Currently only this interface is known
    auto language = OHOS::Global::I18n::LocaleConfig::GetEffectiveLanguage();
    TAG_LOGI(AAFwkTag::APPMGR, "current global language: %{public}s", language.c_str());
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_LANGUAGE, language);

    auto locale = OHOS::Global::I18n::LocaleConfig::GetEffectiveLocale();
    TAG_LOGI(AAFwkTag::APPMGR, "current global locale: %{public}s", locale.c_str());
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_LOCALE, locale);

    std::string sysHour = OHOS::Global::I18n::LocaleConfig::GetSystemHour();
    TAG_LOGI(AAFwkTag::APPMGR, "current 24 hour clock: %{public}s", sysHour.c_str());
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_HOUR, sysHour);
#endif

    // Assign to default colorMode "light"
    TAG_LOGI(AAFwkTag::APPMGR, "current global colorMode: %{public}s", ConfigurationInner::COLOR_MODE_LIGHT);
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_COLORMODE, ConfigurationInner::COLOR_MODE_LIGHT);

    // Get input pointer device
    std::string hasPointerDevice = system::GetParameter(AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE, "false");
    TAG_LOGI(AAFwkTag::APPMGR, "current hasPointerDevice: %{public}s", hasPointerDevice.c_str());
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE, hasPointerDevice);

    // Get DeviceType
    auto deviceType = GetDeviceType();
    TAG_LOGI(AAFwkTag::APPMGR, "current deviceType: %{public}s", deviceType);
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::DEVICE_TYPE, deviceType);
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_FONT_SIZE_SCALE, "1.0");
    globalConfiguration->AddItem(AAFwk::GlobalConfigurationKey::SYSTEM_FONT_WEIGHT_SCALE, "1.0");
    if (multiUserConfigurationMgr_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "multiUserConfigurationMgr_ null");
        return;
    }
    multiUserConfigurationMgr_->InitConfiguration(globalConfiguration);
    TAG_LOGI(AAFwkTag::APPMGR, "InitGlobalConfiguration Config: %{public}s", globalConfiguration->GetName().c_str());
}

std::shared_ptr<AppExecFwk::Configuration> AppMgrServiceInner::GetConfiguration()
{
    return appQueryHelper_.GetConfiguration();
}

std::shared_ptr<AppExecFwk::Configuration> AppMgrServiceInner::GetConfiguration(int32_t userId)
{
    return appQueryHelper_.GetConfiguration(userId);
}

void AppMgrServiceInner::KillApplicationByRecord(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    TAG_LOGI(AAFwkTag::APPMGR, "Kill application by appRecord.");
    if (!appRecord || !taskHandler_) {
        TAG_LOGW(AAFwkTag::APPMGR, "appRecord or taskHandler_ null");
        return;
    }

    auto pid = appRecord->GetPid();
    if (pid < 0) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid pid");
        return;
    }
    appRecord->SetTerminating();
    appRecord->ScheduleProcessSecurityExit();

    auto startTime = SystemTimeMillisecond();
    std::list<pid_t> pids = {pid};
    if (WaitForRemoteProcessExit(pids, startTime)) {
        TAG_LOGI(AAFwkTag::APPMGR, "remote process exited success");
        return;
    }

    auto timeoutTask = [pid, innerServiceWeak = weak_from_this(), recordId = appRecord->GetRecordId()]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        TAG_LOGI(AAFwkTag::APPMGR, "killProcessByPid: %{public}d", pid);
        int32_t result = innerService->KillProcessByPid(pid, "KillApplicationByRecord", false, recordId);
        if (result < 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "kill app fail, pid: %{public}d", pid);
            return;
        }
    };
    taskHandler_->SubmitTaskJust(timeoutTask, "DelayKillProcess", AMSEventHandler::KILL_PROCESS_TIMEOUT);
}

void AppMgrServiceInner::SendHiSysEvent(int32_t innerEventId, std::shared_ptr<AppRunningRecord> appRecord)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called AppMgrServiceInner SendHiSysEvent!");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    const int bufferLen = 128;
    char paramOutBuf[bufferLen] = {0};
    const char *hook_mode = "startup:";
    int ret = GetParameter("libc.hook_mode", "", paramOutBuf, bufferLen);
    if (ret > 0 && strncmp(paramOutBuf, hook_mode, strlen(hook_mode)) == 0) {
        TAG_LOGI(AAFwkTag::APPMGR, "SendHiSysEvent, Hook_mode: no handle time out");
        return;
    }

    std::string eventName = GetEventName(innerEventId);
    int32_t pid = appRecord->GetPid();
    int32_t uid = appRecord->GetUid();
    std::string packageName = appRecord->GetBundleName();
    std::string processName = appRecord->GetProcessName();
    std::string msg = eventName + ",";
    auto eventTypeAndMsg = GetEventTypeAndMsg(innerEventId);
    msg += eventTypeAndMsg.second;

    TAG_LOGW(AAFwkTag::APPMGR, "lifecycle_timeout, eventName: %{public}s, uid: %{public}d, pid: %{public}d, \
        packageName: %{public}s, processName: %{public}s, msg: %{public}s",
        eventName.c_str(), uid, pid, packageName.c_str(), processName.c_str(), msg.c_str());
    AppfreezeManager::ParamInfo info = {
        .typeId = eventTypeAndMsg.first,
        .pid = pid,
        .eventName = eventName,
        .bundleName = packageName,
        .msg = msg
    };
    AppfreezeManager::GetInstance()->LifecycleTimeoutHandle(info);
}

int AppMgrServiceInner::GetAbilityRecordsByProcessID(const int pid, std::vector<sptr<IRemoteObject>> &tokens)
{
    return appQueryHelper_.GetAbilityRecordsByProcessID(pid, tokens);
}

int AppMgrServiceInner::GetApplicationInfoByProcessID(const int pid, AppExecFwk::ApplicationInfo &application,
    bool &debug)
{
    return appQueryHelper_.GetApplicationInfoByProcessID(pid, application, debug);
}

std::string AppMgrServiceInner::GetImageReportAppVersionName(const std::string &bundleName, int32_t userId)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "remote client manager null");
        return "";
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "get bundle manager helper fail");
        return "";
    }

    BundleInfo bundleInfo;
    int32_t flags =
        static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION) |
        static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_EXTENSION_ABILITY) |
        static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_HAP_MODULE) |
        static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_REQUESTED_PERMISSION);
    int32_t bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetBundleInfoV9(bundleName, flags, bundleInfo, userId));
    return bundleMgrResult == ERR_OK ? bundleInfo.versionName : "";
}

void AppMgrServiceInner::SendDestroyImageEvent(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::string &bundleName, const std::string &appVersionName, int32_t reason, const std::string &exitMsg)
{
    if (appRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    auto imageInfo = GetImageInfo(appRecord);
    if (imageInfo == nullptr || imageInfo->imagePid <= 0 || reason == 0) {
        return;
    }
    std::string imageName = imageInfo->imageName.empty() ? bundleName : imageInfo->imageName;
    HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::HM_KERNEL, "SNAPSHOT_REPORT",
        HiviewDFX::HiSysEvent::EventType::STATISTIC, "BUNDLE_NAME", imageName, "UID", appRecord->GetUid(),
        "COND", "AppExit", "EVENT", "DestroyImage", "RESULT", reason, "REASON", exitMsg, "VERSION_NAME",
        appVersionName);
    TAG_LOGD(AAFwkTag::APPMGR, "HiSysEventWrite for image app exit: %{public}s, reason=%{public}d, "
        "exitMsg=%{public}s, appVersionName=%{public}s", imageName.c_str(), reason, exitMsg.c_str(),
        appVersionName.c_str());
}

void AppMgrServiceInner::SubmitDestroyImageTask(
    const std::shared_ptr<AppRunningRecord> appRecord,
    const int32_t reason, const std::string &exitMsg)
{
    if (taskHandler_ == nullptr || appRecord == nullptr) {
        TAG_LOGD(AAFwkTag::APPMGR, "submit DestroyImageTask invalid args.");
        return;
    }
    const std::string& bundleName = appRecord->GetBundleName();
    const int32_t userId = appRecord->GetUserId();
    const int32_t appIndex = appRecord->GetAppIndex();
    if (!IsImageInfoExist(appRecord)) {
        TAG_LOGD(AAFwkTag::APPMGR, "submit DestroyImageTask image not exist.");
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "submit DestroyImageTask, %{public}s_%{public}d_%{public}d, reason=%{public}d "
            "exitMsg=%{public}s", bundleName.c_str(), userId, appIndex, reason, exitMsg.c_str());
    SendDestroyImageEvent(appRecord, bundleName, GetImageReportAppVersionName(bundleName, userId), reason, exitMsg);

    auto task = [appRecord, innerService = shared_from_this()]() {
        innerService->DestroyImageForFault(appRecord);
    };
    taskHandler_->SubmitTask(task, AAFwk::TaskQoS::USER_INTERACTIVE);
}

void AppMgrServiceInner::DestroyImageForAppExit(const std::shared_ptr<AppRunningRecord> appRecord,
    const int32_t reason, const std::string &exitMsg)
{
    if (reason != static_cast<int>(OHOS::AAFwk::Reason::REASON_JS_ERROR) &&
        reason != static_cast<int>(OHOS::AAFwk::Reason::REASON_APP_FREEZE) &&
        reason != static_cast<int>(OHOS::AAFwk::Reason::REASON_CPP_CRASH)) {
        return;
    }
    SubmitDestroyImageTask(appRecord, reason, exitMsg);
}

void AppMgrServiceInner::DestroyImageForAppExitCompatibility(const std::shared_ptr<AppRunningRecord> appRecord,
    const int32_t killId, const std::string &exitMsg)
{
    if (killId < static_cast<int>(OHOS::HiviewDFX::ProcessKillReason::KillEventId::REASON_THREAD_BLOCK_6S) ||
        killId > static_cast<int>(OHOS::HiviewDFX::ProcessKillReason::KillEventId::REASON_CPP_CRASH)) {
        return;
    }
    SubmitDestroyImageTask(appRecord, killId, exitMsg);
}

int32_t AppMgrServiceInner::NotifyAppMgrRecordExitReason(int32_t pid, int32_t reason, const std::string &exitMsg)
{
    TAG_LOGD(AAFwkTag::APPMGR, "NotifyAppMgrRecordExitReason pid:%{public}d, reason:%{public}d, exitMsg:%{public}s.",
        pid, reason, exitMsg.c_str());
    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return ERR_PERMISSION_DENIED;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord for pid:%{public}d", pid);
        return ERR_NAME_NOT_FOUND;
    }
    DestroyImageForAppExit(appRecord, reason, exitMsg);
    appRecord->SetExitReason(reason);
    appRecord->SetExitMsg(exitMsg);
    appRecord->SetReasonExist(true);
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyAppMgrRecordExitReasonCompability(
    int32_t pid, int32_t killId, const std::string &killMsg, const std::string &innerMsg,
    int32_t reason, int32_t callerPid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "NotifyAppMgrRecordExitReasonCompability pid:%{public}d, killId:%{public}d,"
        "reason:%{public}s, exitMsg:%{public}s.", pid, killId, killMsg.c_str(), innerMsg.c_str());
    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return ERR_PERMISSION_DENIED;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord for pid:%{public}d", pid);
        return ERR_NAME_NOT_FOUND;
    }
    DestroyImageForAppExitCompatibility(appRecord, killId, innerMsg);
    appRecord->SetKillId(killId);
    appRecord->SetKillMsg(killMsg);
    appRecord->SetInnerMsg(innerMsg);
    appRecord->SetExitReason(reason);
    const int32_t killCallerPid = callerPid > 0 ? callerPid : DEFAULT_INVAL_VALUE;
    std::string callerProcessName;
    if (killCallerPid != DEFAULT_INVAL_VALUE) {
        auto callerRecord = GetAppRunningRecordByPid(killCallerPid);
        if (callerRecord) {
            callerProcessName = callerRecord->GetProcessName();
        } else if (!ProcessUtil::ReadProcessName(static_cast<pid_t>(killCallerPid), callerProcessName)) {
            TAG_LOGW(AAFwkTag::APPMGR, "read caller process name failed, callerPid:%{public}d", killCallerPid);
            callerProcessName = "";
        }
    }
    appRecord->SetKillCallerInfo(killCallerPid, callerProcessName);
    TAG_LOGI(AAFwkTag::APPMGR, "[EXIT_REASON_TAG] NotifyAppMgrRecordExitReasonCompability pid:%{public}d,"
        " killId:%{public}d, reason:%{public}d, killMsg:%{public}s, innerMsg:%{public}s,"
        " callerPid:%{public}d, callerProcessName:%{public}s.",
        pid, killId, reason, killMsg.c_str(), innerMsg.c_str(), killCallerPid, callerProcessName.c_str());
    return ERR_OK;
}

int AppMgrServiceInner::VerifyKillProcessPermission(const std::string &bundleName) const
{
    TAG_LOGI(AAFwkTag::APPMGR, "callerUid:%{public}d, callerPid:%{public}d",
        IPCSkeleton::GetCallingUid(), IPCSkeleton::GetCallingPid());
    int32_t ret = VerifyKillProcessPermissionCommon();
    if (ret != ERR_PERMISSION_DENIED) {
        return ret;
    }

    auto isCallingPerm = AAFwk::PermissionVerification::GetInstance()->VerifyCallingPermission(
        AAFwk::PermissionConstants::PERMISSION_CLEAN_BACKGROUND_PROCESSES);
    if (isCallingPerm) {
        auto callerPid = IPCSkeleton::GetCallingPid();
        auto appRecord = GetAppRunningRecordByPid(callerPid);
        if (!appRecord || appRecord->GetBundleName() != bundleName) {
            TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
            return ERR_PERMISSION_DENIED;
        }
    } else {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    return ERR_OK;
}

int AppMgrServiceInner::VerifyKillProcessPermission(const sptr<IRemoteObject> &token) const
{
    TAG_LOGI(AAFwkTag::APPMGR, "callerUid:%{public}d, callerPid:%{public}d",
        IPCSkeleton::GetCallingUid(), IPCSkeleton::GetCallingPid());
    int32_t ret = VerifyKillProcessPermissionCommon();
    if (ret != ERR_PERMISSION_DENIED) {
        return ret;
    }

    auto isCallingPerm = AAFwk::PermissionVerification::GetInstance()->VerifyCallingPermission(
        AAFwk::PermissionConstants::PERMISSION_CLEAN_BACKGROUND_PROCESSES);
    if (isCallingPerm) {
        auto callerUid = IPCSkeleton::GetCallingUid();
        auto appRecord = GetAppRunningRecordByAbilityToken(token);
        if (!appRecord || appRecord->GetUid() != callerUid) {
            TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
            return ERR_PERMISSION_DENIED;
        }
    } else {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    return ERR_OK;
}

int32_t AppMgrServiceInner::VerifyKillProcessPermissionCommon() const
{
    auto isCallingPerm = AAFwk::PermissionVerification::GetInstance()->VerifyCallingPermission(
        AAFwk::PermissionConstants::PERMISSION_KILL_APP_PROCESSES);
    if (isCallingPerm) {
        return ERR_OK;
    }
    auto tokenId = IPCSkeleton::GetCallingTokenID();
    auto isCliToolToken = Security::AccessToken::AccessTokenKit::IsCliToolToken(tokenId);
    if (isCliToolToken) {
        TAG_LOGE(AAFwkTag::APPMGR, "Cli tool permission verification fail");
        return ERR_PERMISSION_DENIED;
    }
    // VerifyAPL and ohos.permission.CLEAN_BACKGROUND_PROCESSES will be removed on API18
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    auto isShellCall = AAFwk::PermissionVerification::GetInstance()->IsShellCall();
    if (isSaCall || isShellCall) {
        return ERR_OK;
    }

    if (VerifyAPL()) {
        return ERR_OK;
    }

    return ERR_PERMISSION_DENIED;
}

bool AppMgrServiceInner::VerifyAPL() const
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return false;
    }

    auto callerPid = IPCSkeleton::GetCallingPid();
    auto appRecord = appRunningManager_->GetAppRunningRecordByPid(callerPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get app running record fail, callingPId: %{public}d", callerPid);
        return false;
    }

    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "get app info fail");
        return false;
    }

    auto apl = applicationInfo->appPrivilegeLevel;
    if (apl != SYSTEM_BASIC && apl != SYSTEM_CORE) {
        TAG_LOGE(AAFwkTag::APPMGR, "caller is not system_basic or system_core");
        return false;
    }
    TAG_LOGE(AAFwkTag::APPMGR, "%{public}s without ohos.permission.KILL_APP_PROCESSES",
        applicationInfo->name.c_str());
    return true;
}

int AppMgrServiceInner::VerifyAccountPermission(const std::string &permissionName, const int userId) const
{
    return appQueryHelper_.VerifyAccountPermission(permissionName, userId);
}

int AppMgrServiceInner::VerifyRequestPermission() const
{
    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid == ROOT_UID || callerUid == FOUNDATION_UID) {
        return ERR_OK;
    } else {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail, callerUid: %{public}d", callerUid);
        return ERR_PERMISSION_DENIED;
    }
}

bool AppMgrServiceInner::IsFoundationCall() const
{
    return IPCSkeleton::GetCallingUid() == FOUNDATION_UID;
}

int AppMgrServiceInner::PreStartNWebSpawnProcess(const pid_t hostPid)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (hostPid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid param, hostPid:%{public}d", hostPid);
        return ERR_INVALID_VALUE;
    }

    auto nwebSpawnClient = remoteClientManager_->GetNWebSpawnClient();
    if (!nwebSpawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "nwebSpawnClient null");
        return ERR_INVALID_VALUE;
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(IPCSkeleton::GetCallingUid()))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }

    auto appRecord = appRunningManager_->GetAppRunningRecordByPid(hostPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", hostPid);
        return ERR_INVALID_VALUE;
    }

    ErrCode errCode = nwebSpawnClient->PreStartNWebSpawnProcess();
    if (FAILED(errCode)) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawn new render process fail, errCode %{public}08x", errCode);
        return ERR_INVALID_VALUE;
    }

    return 0;
}

int AppMgrServiceInner::StartRenderProcess(const pid_t hostPid, const std::string &renderParam,
    FdGuard &&ipcFd, FdGuard &&sharedFd, FdGuard &&crashFd, pid_t &renderPid, bool isGPU)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "hostPid:%{public}d", hostPid);
    if (hostPid <= 0 || renderParam.empty() || ipcFd.Get() <= 0 || sharedFd.Get() <= 0 || crashFd.Get() <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid param: hostPid:%{public}d renderParam:%{private}s "
                    "ipcFd:%{public}d  crashFd:%{public}d sharedFd:%{public}d",
            hostPid, renderParam.c_str(), ipcFd.Get(), crashFd.Get(), sharedFd.Get());
        return ERR_INVALID_VALUE;
    }
    CHECK_POINTER_AND_RETURN_VALUE(appRunningManager_, ERR_INVALID_VALUE);
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(IPCSkeleton::GetCallingUid()))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    auto appRecord = GetAppRunningRecordByPid(hostPid);
    CHECK_POINTER_AND_RETURN_VALUE(appRecord, ERR_INVALID_VALUE);
    auto renderRecordMap = appRecord->GetRenderRecordMap();
    if (!isGPU && !renderRecordMap.empty() && !AAFwk::AppUtils::GetInstance().IsUseMultiRenderProcess()) {
        for (auto iter : renderRecordMap) {
            if (iter.second != nullptr) {
                renderPid = iter.second->GetPid();
                if (ProcessUtil::ProcessExist(renderPid)) {
                    TAG_LOGW(AAFwkTag::APPMGR,
                        "render process repeat, renderPid:%{public}d", renderPid);
                    return ERR_ALREADY_EXIST_RENDER;
                }
                auto scheduler = iter.second->GetScheduler();
                if (scheduler) {
                    TAG_LOGW(AAFwkTag::APPMGR, "null render, renderPid:%{public}d", renderPid);
                    OnRenderProcessExited(renderPid);
                }
            }
        }
    }
    appRecord->SetHasGPU(isGPU);
    int32_t childNumLimit = appRecord->HasGPU() ? PHONE_MAX_RENDER_PROCESS_NUM + 1 : PHONE_MAX_RENDER_PROCESS_NUM;
    // The phone device allows a maximum of 40 render processes to be created.
    if (AAFwk::AppUtils::GetInstance().IsLimitMaximumOfRenderProcess() &&
        !AllowChildProcessInMultiProcessFeatureApp(appRecord) &&
        renderRecordMap.size() >= static_cast<uint32_t>(childNumLimit)) {
        TAG_LOGE(AAFwkTag::APPMGR, "maximum render process limitation, hostPid:%{public}d", hostPid);
        return ERR_REACHING_MAXIMUM_RENDER_PROCESS_LIMITATION;
    }

    auto renderRecord = RenderRecord::CreateRenderRecord(hostPid, renderParam,
        std::move(ipcFd), std::move(sharedFd), std::move(crashFd), appRecord);
    if (!renderRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "create renderRecord fail, hostPid:%{public}d", hostPid);
        return ERR_INVALID_VALUE;
    }

    return StartRenderProcessImpl(renderRecord, appRecord, renderPid, isGPU);
}

void AppMgrServiceInner::AttachRenderProcess(const pid_t pid, const sptr<IRenderScheduler> &scheduler)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "attachRenderProcess start");
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid render process pid:%{public}d", pid);
        return;
    }
    if (!scheduler) {
        TAG_LOGE(AAFwkTag::APPMGR, "render scheduler null");
        return;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    if (eventHandler_) {
        eventHandler_->RemoveEvent(AMSEventHandler::RENDER_ATTACH_TIMEOUT_MSG, pid);
    }
    std::shared_ptr<RenderRecord> renderRecord;
    auto appRecord = appRunningManager_->GetAppRunningRecordByRenderPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", pid);
        HandleRenderProcessAttachFailed(pid);
        return;
    }
    {
        std::lock_guard<ffrt::mutex> lock(pendingRenderRecordMapLock_);
        pendingRenderRecordMap_.erase(pid);
    }
    renderRecord = appRecord->GetRenderRecordByPid(pid);
    if (!renderRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no renderRecord, pid:%{public}d", pid);
        return;
    }
    CheckRenderAttachTimeout(renderRecord);

    // Process death is now monitored by AppPidFdManager (pidfd), so the binder
    // AppDeathRecipient is no longer registered here. SetScheduler is still
    // needed to send NotifyBrowserFd to the render process.
    renderRecord->SetScheduler(scheduler);

    TAG_LOGI(AAFwkTag::APPMGR, "attachRenderProcess_%{public}d, notify fd", pid);
    NotifyBrowserFdToRenderProcess(appRecord, renderRecord, scheduler);
}

void AppMgrServiceInner::NotifyBrowserFdToRenderProcess(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::shared_ptr<RenderRecord> &renderRecord, const sptr<IRenderScheduler> &scheduler)
{
    auto browserHost = appRecord->GetBrowserHost();
    if (browserHost != nullptr && renderRecord->GetProcessType() == ProcessType::GPU) {
        TAG_LOGD(AAFwkTag::APPMGR, "GPU has host remote object");
        scheduler->NotifyBrowserFd(renderRecord->GetIpcFd(),
            renderRecord->GetSharedFd(), renderRecord->GetCrashFd(), browserHost);
    } else {
        scheduler->NotifyBrowserFd(renderRecord->GetIpcFd(),
            renderRecord->GetSharedFd(), renderRecord->GetCrashFd(), nullptr);
    }
}

void AppMgrServiceInner::HandleRenderProcessAttachFailed(pid_t pid)
{
    std::shared_ptr<RenderRecord> renderRecord;
    {
        std::lock_guard<ffrt::mutex> lock(pendingRenderRecordMapLock_);
        auto it = pendingRenderRecordMap_.find(pid);
        if (it != pendingRenderRecordMap_.end()) {
            renderRecord = it->second;
            pendingRenderRecordMap_.erase(it);
        }
    }
    if (renderRecord) {
        TAG_LOGI(AAFwkTag::APPMGR, "found renderRecord in pending map, kill process, pid:%{public}d", pid);
        KillProcessByPid(pid, "AttachRenderProcessFailed");
        OnRenderProcessDied(renderRecord);
    }
}

void AppMgrServiceInner::SaveBrowserChannel(const pid_t hostPid, sptr<IRemoteObject> browser)
{
    std::lock_guard<ffrt::mutex> lock(browserHostLock_);
    TAG_LOGD(AAFwkTag::APPMGR, "save browser channel.");
    auto appRecord = GetAppRunningRecordByPid(hostPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "save browser host no appRecord, pid:%{public}d",
            hostPid);
        return;
    }
    appRecord->SetBrowserHost(browser);
}

int32_t AppMgrServiceInner::GenerateUidByUserId(int32_t userId, int32_t id)
{
    return userId * BASE_USER_RANGE + id;
}

bool AppMgrServiceInner::GenerateUid(std::unordered_set<int32_t> &assignedUids, 
                                    int32_t beginId, int32_t endId,
                                    int32_t userId, int32_t &uid, 
                                    std::unordered_map<int32_t, int32_t> &lastIsolationIdMap)
{
    int32_t lastIsolationId = beginId;
    if (auto it = lastIsolationIdMap.find(userId); it != lastIsolationIdMap.end()) {
        lastIsolationId = it->second;
    }

    auto tryAssignUid = [&](int32_t isolationId) -> bool {
        int32_t candidateUid = GenerateUidByUserId(userId, isolationId);
        if (assignedUids.find(candidateUid) == assignedUids.end()) {
            uid = candidateUid;
            assignedUids.insert(uid);
            lastIsolationIdMap[userId] = isolationId;
            return true;
        }
        return false;
    };
    for (int32_t i = lastIsolationId + 1; i <= endId; ++i) {
        if (tryAssignUid(i)) {
            return true;
        }
    }
    for (int32_t i = beginId; i <= lastIsolationId; ++i) {
        if (tryAssignUid(i)) {
            return true;
        }
    }
    return false;
}

int AppMgrServiceInner::StartRenderProcessImpl(const std::shared_ptr<RenderRecord> &renderRecord,
    const std::shared_ptr<AppRunningRecord> appRecord, pid_t &renderPid, bool isGPU)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!renderRecord || !appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "renderRecord or appRecord null");
        return ERR_INVALID_VALUE;
    }

    auto nwebSpawnClient = remoteClientManager_->GetNWebSpawnClient();
    if (!nwebSpawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "nwebSpawnClient null");
        AppMgrEventUtil::SendRenderProcessStartFailedEvent(
            renderRecord, ProcessStartFailedReason::GET_SPAWN_CLIENT_FAILED, AAFwk::ERR_GET_SPAWN_CLIENT_FAILED);
        return ERR_INVALID_VALUE;
    }

    int32_t userId = -1;
    int32_t errCode = OsAccountManagerWrapper::GetOsAccountLocalIdFromUid(appRecord->GetUid(), userId);
    if (errCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetOsAccountLocalIdFromUid failed,errcode=%{public}d", errCode);
        return errCode;
    }

    int32_t renderUid = Constants::INVALID_UID;
    {
        std::lock_guard<ffrt::mutex> lock(renderProcessIsolationUidSetLock_);
        if (!GenerateUid(renderProcessIsolationUidSet_,
                START_ID_FOR_RENDER_PROCESS_ISOLATION,
                END_ID_FOR_RENDER_PROCESS_ISOLATION,
                userId,
                renderUid,
                lastRenderProcessIsolationIdMap_)) {
            TAG_LOGE(AAFwkTag::APPMGR, "generate renderUid fail");
            AppMgrEventUtil::SendRenderProcessStartFailedEvent(
                renderRecord, ProcessStartFailedReason::GENERATE_RENDER_UID_FAILED, ERR_INVALID_OPERATION);
            return ERR_INVALID_OPERATION;
        }
    }

    AppSpawnStartMsg startMsg = appRecord->GetStartMsg();
    SetRenderStartMsg(startMsg, renderRecord, renderUid, isGPU);
    startMsg.uid = renderUid;
    startMsg.gid = renderUid;
    pid_t pid = 0;
    ErrCode spawnErr = nwebSpawnClient->StartProcess(startMsg, pid);
    if (FAILED(spawnErr)) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawn new render process fail, errCode %{public}08x", spawnErr);
        RemoveRenderProcessIsolationUid(renderUid);
        AppMgrEventUtil::SendRenderProcessStartFailedEvent(
            renderRecord, ProcessStartFailedReason::APPSPAWN_FAILED, static_cast<int32_t>(spawnErr));
        return ERR_INVALID_VALUE;
    }
    renderPid = pid;
    renderRecord->SetPid(pid);
    renderRecord->SetUid(renderUid);
    renderRecord->SetProcessName(startMsg.procName);
    AppPidFdManager::GetInstance().AddWatcher(pid, PidFdType::RENDER);
    if (isGPU) {
        renderRecord->SetProcessType(ProcessType::GPU);
        appRecord->SetGPUPid(pid);
    }
    appRecord->AddRenderRecord(renderRecord);
    bool isPreload = appRecord->IsNWebPreload();
    TAG_LOGI(AAFwkTag::APPMGR,
        "startRenderProcess success, hostPid:%{public}d, hostUid:%{public}d, pid:%{public}d, uid:%{public}d, "
        "userId:%{public}d, isPreload:%{public}d",
        renderRecord->GetHostPid(),
        renderRecord->GetHostUid(),
        pid,
        renderUid,
        userId,
        isPreload);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnRenderProcessCreated(renderRecord, isPreload);
    PostRenderAttachTimeoutTask(renderRecord);
    {
        std::lock_guard<ffrt::mutex> lock(pendingRenderRecordMapLock_);
        pendingRenderRecordMap_.emplace(pid, renderRecord);
    }
    return 0;
}

void AppMgrServiceInner::SetRenderStartMsg(AppSpawnStartMsg &startMsg, std::shared_ptr<RenderRecord> renderRecord,
    const int32_t renderUid, const bool isGPU)
{
    startMsg.renderParam = renderRecord->GetRenderParam();
    startMsg.uid = renderUid;
    startMsg.gid = renderUid;
    startMsg.hostProcessUid = renderRecord->GetHostUid();
    if (isGPU) {
        startMsg.procName += GPU_PROCESS_NAME;
        startMsg.processType = GPU_PROCESS_TYPE;
        if (std::find(startMsg.gids.begin(), startMsg.gids.end(), SHADER_CACHE_GROUPID) == startMsg.gids.end()) {
            startMsg.gids.push_back(SHADER_CACHE_GROUPID);
        }
    } else {
        startMsg.procName += RENDER_PROCESS_NAME;
        startMsg.processType = RENDER_PROCESS_TYPE;
    }

    // Add fds to startMsg.fds so appspawn can properly inherit them to child process
    int32_t ipcFd = renderRecord->GetIpcFd();
    int32_t sharedFd = renderRecord->GetSharedFd();
    int32_t crashFd = renderRecord->GetCrashFd();

    startMsg.fds["ipc-fd"] = ipcFd;
    startMsg.fds["shared-fd"] = sharedFd;
    startMsg.fds["crash-fd"] = crashFd;

    TAG_LOGI(AAFwkTag::APPMGR, "SetRenderStartMsg: ipcFd=%{public}d, sharedFd=%{public}d, crashFd=%{public}d",
              ipcFd, sharedFd, crashFd);

    startMsg.code = 0; // 0: DEFAULT
}

int AppMgrServiceInner::GetRenderProcessTerminationStatus(pid_t renderPid, int &status)
{
    return appQueryHelper_.GetRenderProcessTerminationStatus(renderPid, status);
}

void AppMgrServiceInner::RemoveRenderRecordNoAttach(const std::shared_ptr<AppRunningRecord> &hostRecord,
    int32_t renderPid)
{
    if (!hostRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "hostRecord null");
        return;
    }
    auto renderRecord = hostRecord->GetRenderRecordByPid(renderPid);
    if (!renderRecord) {
        TAG_LOGD(AAFwkTag::APPMGR, "renderRecord null");
        return;
    }
    if (renderRecord->GetScheduler() == nullptr) {
        hostRecord->RemoveRenderRecord(renderRecord);
        {
            std::lock_guard<ffrt::mutex> lock(renderProcessIsolationUidSetLock_);
            renderProcessIsolationUidSet_.erase(renderRecord->GetUid());
        }
        OnRenderProcessDied(renderRecord);
    }
}

void AppMgrServiceInner::RemoveRenderProcessIsolationUid(int32_t uid)
{
    std::lock_guard<ffrt::mutex> lock(renderProcessIsolationUidSetLock_);
    TAG_LOGD(AAFwkTag::APPMGR, "erase %{public}d", uid);
    renderProcessIsolationUidSet_.erase(uid);
}

void AppMgrServiceInner::OnRenderProcessDied(std::shared_ptr<RenderRecord> renderProcessRecord)
{
    if (renderProcessRecord) {
        RemoveRenderProcessIsolationUid(renderProcessRecord->GetUid());
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnRenderProcessDied(renderProcessRecord);
    }
}

void AppMgrServiceInner::OnRenderProcessExited(pid_t pid)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is null");
        return;
    }
    auto renderRecord = appRunningManager_->OnRenderProcessExitedByPid(pid);
    if (renderRecord) {
        OnRenderProcessDied(renderRecord);
    }
}

void AppMgrServiceInner::OnImageProcessRemoteDied(const wptr<IRemoteObject> &remote)
{
    TAG_LOGI(AAFwkTag::APPMGR, "on image remote died");
    sptr<IRemoteObject> object = remote.promote();
    if (!object) {
        TAG_LOGE(AAFwkTag::APPMGR, "promote failed");
        return;
    }
    auto imageInfo = GetImageInfoByRemoteObject(object);
    if (imageInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "image info not exist");
        return;
    }
    auto baseAppRecord = imageInfo->baseAppRecord;
    if (imageInfo->imagePid < 0 || baseAppRecord == nullptr) {
        TAG_LOGD(AAFwkTag::APPMGR, "image not ready");
        return;
    }
    RemoveImageDeathRecipient(imageInfo);
    RemoveImageInfo(baseAppRecord);

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnImageProcessStateChanged(
        imageInfo, ImageProcessState::IMAGE_PROCESS_TERMINATED);
}

void AppMgrServiceInner::AddWatchParameter()
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    auto context = new (std::nothrow) std::weak_ptr<AppMgrServiceInner>(shared_from_this());
    int ret = WatchParameter(AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE, PointerDeviceEventCallback,
        context);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "watch parameter %{public}s fail with %{public}d",
            AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE, ret);
    }
    int32_t memValue = GetIntParameter(MEMMGR_POOL_MEMORY_PREPARE, 0);
    memoryPoolValue_.store(memValue);
    ret = WatchParameter(MEMMGR_POOL_MEMORY_PREPARE, HandleMemoryPoolPrepareCallback, context);
    if (ret != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "watch parameter %{public}s fail with %{public}d",
            MEMMGR_POOL_MEMORY_PREPARE, ret);
    }
}

void AppMgrServiceInner::InitFocusListener()
{
    TAG_LOGI(AAFwkTag::APPMGR, "begin initFocusListener");
#ifdef SUPPORT_SCREEN
    if (focusListener_) {
        return;
    }

    focusListener_ = new WindowFocusChangedListener(shared_from_this(), taskHandler_);
#endif // SUPPORT_SCREEN
    auto registerTask = [innerServiceWeak = weak_from_this()]() {
        auto innerService = innerServiceWeak.lock();
        if (innerService) {
            TAG_LOGI(AAFwkTag::APPMGR, "registerFocusListenerTask");
            innerService->RegisterFocusListener();
        }
    };
    if (taskHandler_) {
        taskHandler_->SubmitTaskJust(registerTask, "RegisterFocusListenerTask", REGISTER_FOCUS_DELAY);
        TAG_LOGI(AAFwkTag::APPMGR, "submit registerFocusListenerTask");
    }
}

void AppMgrServiceInner::RegisterFocusListener()
{
    TAG_LOGI(AAFwkTag::APPMGR, "registerFocusListener begin");
#ifdef SUPPORT_SCREEN
    if (!focusListener_) {
        TAG_LOGE(AAFwkTag::APPMGR, "no focusListener_");
        return;
    }
    AllUsersWindowManager::GetInstance().RegisterFocusChangedListener(focusListener_);
#endif // SUPPORT_SCREEN
    TAG_LOGI(AAFwkTag::APPMGR, "registerFocusListener end");
}

void AppMgrServiceInner::FreeFocusListener()
{
    TAG_LOGI(AAFwkTag::APPMGR, "freeFocusListener begin");
#ifdef SUPPORT_SCREEN
    if (!focusListener_) {
        TAG_LOGE(AAFwkTag::APPMGR, "no focusListener_");
        return;
    }
    AllUsersWindowManager::GetInstance().UnregisterFocusChangedListener(focusListener_);
    focusListener_ = nullptr;
#endif // SUPPORT_SCREEN
    TAG_LOGI(AAFwkTag::APPMGR, "freeFocusListener end");
}
#ifdef SUPPORT_SCREEN
void AppMgrServiceInner::HandleFocused(const sptr<OHOS::Rosen::FocusChangeInfo> &focusChangeInfo)
{
    if (!focusChangeInfo) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid focusChangeInfo");
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "uid:%{public}d, pid:%{public}d", focusChangeInfo->uid_, focusChangeInfo->pid_);

    if (focusChangeInfo->pid_ <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid:%{public}d", focusChangeInfo->pid_);
        return;
    }

    auto appRecord = GetAppRunningRecordByPid(focusChangeInfo->pid_);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", focusChangeInfo->pid_);
        return;
    }

    NotifyFocusedApplicationChanged(focusChangeInfo->uid_, focusChangeInfo->otherUid_,
        focusChangeInfo->displayGroupId_, appRecord);

    if (!appRecord->UpdateAbilityFocusState(focusChangeInfo->abilityToken_, true)) {
        TAG_LOGD(
            AAFwkTag::APPMGR, "only change ability focus state, do not change process or application focus state.");
        return;
    }

    bool needNotifyApp = appRunningManager_->IsApplicationFirstFocused(*appRecord);
    if (appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND) {
        OnAppStateChanged(appRecord, ApplicationState::APP_STATE_FOREGROUND, needNotifyApp, true, false);
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessStateChanged(appRecord, true);
}

void AppMgrServiceInner::NotifyFocusedApplicationChanged(int32_t focusedUid, int32_t unfocusedUid,
    OHOS::Rosen::DisplayGroupId displayGroupId, const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (displayGroupId == OHOS::Rosen::DISPLAY_GROUP_ID_INVALID) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid displayGroupId, skip notify");
        return;
    }
    if (displayGroupId != OHOS::Rosen::DISPLAY_GROUP_ID_DEFAULT) {
        TAG_LOGI(AAFwkTag::APPMGR, "non-main display group, displayGroupId:%{public}" PRIu64 ", "
            "focusedUid:%{public}d, unfocusedUid:%{public}d, focusedBundleName:%{public}s, skip notify",
            displayGroupId, focusedUid, unfocusedUid,
            appRecord ? appRecord->GetBundleName().c_str() : "");
        return;
    }
    if (focusedUid == unfocusedUid) {
        TAG_LOGI(AAFwkTag::APPMGR, "same uid focus change, skip notify");
        return;
    }
    FocusedApplicationInfo data;
    data.focusedUid = focusedUid;
    if (appRecord) {
        data.focusedBundleName = appRecord->GetBundleName();
    }
    TAG_LOGI(AAFwkTag::APPMGR, "NotifyFocusedApplicationChanged focusedUid:%{public}d, unfocusedUid:%{public}d, "
        "focusedBundleName:%{public}s",
        focusedUid, unfocusedUid, data.focusedBundleName.c_str());
    DelayedSingleton<AppStateObserverManager>::GetInstance()->NotifyFocusedApplicationChanged(data);
}

void AppMgrServiceInner::HandleUnfocused(const sptr<OHOS::Rosen::FocusChangeInfo> &focusChangeInfo)
{
    if (!focusChangeInfo) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid focusChangeInfo");
        return;
    }
    TAG_LOGD(
        AAFwkTag::APPMGR, "unfocused, uid:%{public}d, pid:%{public}d", focusChangeInfo->uid_, focusChangeInfo->pid_);

    if (focusChangeInfo->pid_ <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid pid:%{public}d", focusChangeInfo->pid_);
        return;
    }

    auto appRecord = GetAppRunningRecordByPid(focusChangeInfo->pid_);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", focusChangeInfo->pid_);
        return;
    }

    if (!appRecord->UpdateAbilityFocusState(focusChangeInfo->abilityToken_, false)) {
        TAG_LOGD(AAFwkTag::APPMGR,
            "only change ability from focus to unfocus, do not change process or application focus state.");
        return;
    }

    bool needNotifyApp = appRunningManager_->IsApplicationUnfocused(appRecord->GetUid());
    OnAppStateChanged(appRecord, appRecord->GetState(), needNotifyApp, true, false);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessStateChanged(appRecord, true);
}

void AppMgrServiceInner::InitWindowVisibilityChangedListener()
{
    TAG_LOGD(AAFwkTag::APPMGR, "Begin.");
    if (windowVisibilityChangedListener_ != nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "visibility listener already initiate");
        return;
    }
    windowVisibilityChangedListener_ =
        new (std::nothrow) WindowVisibilityChangedListener(weak_from_this(), taskHandler_);
    if (windowVisibilityChangedListener_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "window visibility changed listener null");
        return;
    }
    AllUsersWindowManager::GetInstance().RegisterVisibilityChangedListener(windowVisibilityChangedListener_);

    std::vector<sptr<WindowVisibilityInfo>> windowVisibilityInfos;
    windowVisibilityInfos.clear();
    AllUsersWindowManager::GetInstance().GetVisibilityWindowInfo(windowVisibilityInfos);

    if (windowVisibilityInfos.empty()) {
        TAG_LOGW(AAFwkTag::APPMGR, "window visibility info is empty");
        return;
    }

    for (const auto &info : windowVisibilityInfos) {
        if (info == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "info null");
            continue;
        }
        auto appRecord = GetAppRunningRecordByPid(info->pid_);
        if (appRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
            continue;
        }
        appRecord->ChangeWindowVisibility(info);
    }

    TAG_LOGD(AAFwkTag::APPMGR, "End.");
}

void AppMgrServiceInner::FreeWindowVisibilityChangedListener()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (windowVisibilityChangedListener_ == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "visibility listener already free");
        return;
    }
    AllUsersWindowManager::GetInstance().UnregisterVisibilityChangedListener(windowVisibilityChangedListener_);
    windowVisibilityChangedListener_  = nullptr;
}

void AppMgrServiceInner::HandleWindowVisibilityChanged(
    const std::vector<sptr<OHOS::Rosen::WindowVisibilityInfo>> &windowVisibilityInfos)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (windowVisibilityInfos.empty()) {
        TAG_LOGW(AAFwkTag::APPMGR, "window visibility info empty");
        return;
    }
    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return;
    }
    appRunningManager_->OnWindowVisibilityChanged(windowVisibilityInfos);
}

void AppMgrServiceInner::InitWindowPidVisibilityChangedListener()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (windowPidVisibilityChangedListener_ != nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "Pid visibility listener has been initiated.");
        return;
    }
    windowPidVisibilityChangedListener_ =
        sptr<WindowPidVisibilityChangedListener>::MakeSptr(weak_from_this(), taskHandler_);
    auto registerTask = [innerService = weak_from_this()] () {
        auto inner = innerService.lock();
        if (inner == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "Service inner is nullptr.");
            return;
        }
        if (inner->windowPidVisibilityChangedListener_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "Window pid visibility changed listener is nullptr.");
            return;
        }
        WMError ret = AllUsersWindowManager::GetInstance().RegisterWindowPidVisibilityChangedListener(
            inner->windowPidVisibilityChangedListener_);
        if (ret != WMError::WM_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "RegisterWindowPidVisibilityChangedListener failed.");
            return;
        }
    };

    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "Task handler is nullptr.");
        return;
    }
    taskHandler_->SubmitTaskJust(registerTask, "RegisterPidVisibilityListener.", REGISTER_PID_VISIBILITY_DELAY);
}

void AppMgrServiceInner::FreeWindowPidVisibilityChangedListener()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (windowPidVisibilityChangedListener_ == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "pid visibility changed listener has been freed.");
        return;
    }
    AllUsersWindowManager::GetInstance().UnregisterWindowPidVisibilityChangedListener(windowPidVisibilityChangedListener_);
    windowPidVisibilityChangedListener_ = nullptr;
}

void AppMgrServiceInner::HandleWindowPidVisibilityChanged(
    const sptr<WindowPidVisibilityInfo>& windowPidVisibilityInfo)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!windowPidVisibilityInfo) {
        TAG_LOGW(AAFwkTag::APPMGR, "Window pid visibility info is empty.");
        return;
    }
    auto appRecord = GetAppRunningRecordByPid(windowPidVisibilityInfo->pid_);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "App running record is nullptr.");
        return;
    }

    if (windowPidVisibilityInfo->visibilityState_ == OHOS::Rosen::WindowPidVisibilityState::VISIBILITY_STATE) {
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnWindowShow(appRecord);
    }
    if (windowPidVisibilityInfo->visibilityState_ == OHOS::Rosen::WindowPidVisibilityState::INVISIBILITY_STATE) {
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnWindowHidden(appRecord);
    }
}
#endif // SUPPORT_SCREEN
void AppMgrServiceInner::PointerDeviceEventCallback(const char *key, const char *value, void *context)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    auto weak = static_cast<std::weak_ptr<AppMgrServiceInner>*>(context);
    if (weak == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "context null");
        return;
    }

    auto appMgrServiceInner = weak->lock();
    if (appMgrServiceInner == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "manager service inner null");
        return;
    }

    if ((strcmp(key, AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE) != 0) ||
        ((strcmp(value, "true") != 0) && (strcmp(value, "false") != 0))) {
        TAG_LOGE(AAFwkTag::APPMGR, "key %{public}s or value %{public}s mismatch", key, value);
        return;
    }

    Configuration changeConfig;
    if (!changeConfig.AddItem(AAFwk::GlobalConfigurationKey::INPUT_POINTER_DEVICE, value)) {
        TAG_LOGE(AAFwkTag::APPMGR, "add %{public}s item fail", key);
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "update config %{public}s to %{public}s", key, value);
    auto result = IN_PROCESS_CALL(appMgrServiceInner->UpdateConfiguration(changeConfig));
    if (result != 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "update config fail with %{public}d, key: %{public}s, value: %{public}s", result,
            key, value);
        return;
    }
}

bool AppMgrServiceInner::GetAppRunningStateByBundleName(const std::string &bundleName)
{
    return appQueryHelper_.GetAppRunningStateByBundleName(bundleName);
}

int32_t AppMgrServiceInner::NotifyLoadRepairPatch(const std::string &bundleName,
    const sptr<IQuickFixCallback> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return ERR_INVALID_OPERATION;
    }

    if (IPCSkeleton::GetCallingUid() != QUICKFIX_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not quick_fix");
        return ERR_PERMISSION_DENIED;
    }

    return appRunningManager_->NotifyLoadRepairPatch(bundleName, callback);
}

int32_t AppMgrServiceInner::NotifyHotReloadPage(const std::string &bundleName, const sptr<IQuickFixCallback> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return ERR_INVALID_OPERATION;
    }

    if (IPCSkeleton::GetCallingUid() != QUICKFIX_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not quick_fix");
        return ERR_PERMISSION_DENIED;
    }

    return appRunningManager_->NotifyHotReloadPage(bundleName, callback);
}

#ifdef BGTASKMGR_CONTINUOUS_TASK_ENABLE
int32_t AppMgrServiceInner::SetContinuousTaskProcess(int32_t pid, bool isContinuousTask)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return ERR_INVALID_OPERATION;
    }

    auto appRecord = appRunningManager_->GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "get running record fail, pid: %{public}d", pid);
        return ERR_INVALID_VALUE;
    }
    appRecord->SetContinuousTaskAppState(isContinuousTask);
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessStateChanged(appRecord);

    return ERR_OK;
}
#endif

int32_t AppMgrServiceInner::NotifyUnLoadRepairPatch(const std::string &bundleName,
    const sptr<IQuickFixCallback> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return ERR_INVALID_OPERATION;
    }

    if (IPCSkeleton::GetCallingUid() != QUICKFIX_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not quick_fix");
        return ERR_PERMISSION_DENIED;
    }

    return appRunningManager_->NotifyUnLoadRepairPatch(bundleName, callback);
}

void AppMgrServiceInner::RecordAppRecoveryNotifyAppReason(int32_t pid)
{
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord for pid:%{public}d", pid);
        return;
    }
    appRecord->SetKillId(APPRECOVERY_NOTIFYAPP_OVER_LIMIT_ID);
    appRecord->SetKillMsg(REASON_APPRECOVERY_NOTIFYAPP_OVER_LIMIT);
    TAG_LOGI(AAFwkTag::ABILITYMGR, "AppRecoveryNotifyApp Reason pid=%{public}d, killId=%{public}d, innerMsg=%{public}s",
        pid, APPRECOVERY_NOTIFYAPP_OVER_LIMIT_ID, REASON_APPRECOVERY_NOTIFYAPP_OVER_LIMIT);
}

void AppMgrServiceInner::AppRecoveryNotifyApp(int32_t pid, const std::string& bundleName,
    FaultDataType faultType, const std::string& markers, int32_t recordId)
{
    if (faultType != FaultDataType::APP_FREEZE) {
        TAG_LOGI(AAFwkTag::APPMGR,
            "kill appRecovery NotifyApp bundleName: %{public}s, faultType: "
            "%{public}d, pid: %{public}d", bundleName.c_str(), faultType, pid);
        RecordAppRecoveryNotifyAppReason(pid);
        KillProcessByPid(pid, "AppRecoveryNotifyApp");
        return;
    }

    std::string timeOutName = "waitSaveTask" + std::to_string(pid) + bundleName;
    if (markers == "appRecovery") {
        TAG_LOGI(AAFwkTag::APPMGR, "waitSaveTask finish, but not kill process "
            "immediately, wait for dump stack util 2s timeout");
        return;
    }

    if (markers != "recoveryTimeout") {
        return;
    }
    auto waitSaveTask = [pid, bundleName, innerServiceWeak = weak_from_this(), recordId]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        auto appRecord = innerService->GetAppRunningRecordByPid(pid);
        if (appRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
            return;
        }
        std::string name = appRecord->GetBundleName();
        if (bundleName == name) {
            TAG_LOGI(AAFwkTag::APPMGR,
                "waitSaveTask timeout %{public}s,pid: %{public}d will exit",
                bundleName.c_str(), pid);
            innerService->RecordAppRecoveryNotifyAppReason(pid);
            innerService->KillProcessByPid(pid, "AppRecoveryNotifyApp", false, recordId);
        }
    };
    constexpr int32_t timeOut = 2000;
    CHECK_POINTER_AND_RETURN_LOG(taskHandler_, "no taskHandler_");
    taskHandler_->SubmitTaskJust(waitSaveTask, timeOutName, timeOut);
}

void AppMgrServiceInner::ParseInfoToAppfreeze(const FaultData &faultData, int32_t pid, int32_t uid,
    const std::string &bundleName, const std::string &processName, const bool isOccurException)
{
    if (faultData.faultType == FaultDataType::APP_FREEZE) {
        if (!ValidateFreezeTargetSnapshot(pid, uid, bundleName)) {
            TAG_LOGE(AAFwkTag::APPDFR, "invalid freeze target snapshot, skip appfreeze report, pid:%{public}d", pid);
            return;
        }
        bool isFrozen = AbilityRuntime::FreezeUtil::GetInstance().IsFrozen(pid);
        AppfreezeManager::AppInfo info = {
            .isOccurException = isOccurException,
            .isFrozen = isFrozen,
            .pid = pid,
            .uid = uid,
            .bundleName = bundleName,
            .processName = processName,
        };
        AppExecFwk::AppfreezeManager::GetInstance()->AppfreezeHandleWithStack(faultData, info);
    }

    TAG_LOGW(AAFwkTag::APPMGR,
        "name: %{public}s, faultType: %{public}d, uid: %{public}d, pid: %{public}d, bundleName: %{public}s,"
        " processName: %{public}s, faultData.forceExit:%{public}d, faultData.waitSaveState:%{public}d,"
        " isOccurException:%{public}d, stuckTimeout:%{public}u",
        faultData.errorObject.name.c_str(), faultData.faultType, uid, pid, bundleName.c_str(),
        processName.c_str(), faultData.forceExit, faultData.waitSaveState, isOccurException, faultData.stuckTimeout);
}

int AppMgrServiceInner::GetExceptionTimerId(const FaultData &faultData, const std::string &bundleName,
    const std::shared_ptr<AppRunningRecord> &appRecord, const int32_t pid, const int32_t callerUid)
{
    auto fallback = [faultData, bundleName, appRecord, pid, callerUid, innerService = shared_from_this()] {
        if (innerService->CheckAppFault(appRecord, faultData)) {
            TAG_LOGI(AAFwkTag::APPMGR, "Ffrt Exception current dfx task is working.");
            return;
        }
        bool isOccurException = true;
        innerService->ParseInfoToAppfreeze(faultData, pid, callerUid, bundleName, appRecord->GetProcessName(),
            isOccurException);
        if (faultData.errorObject.name != AppFreezeType::THREAD_BLOCK_3S &&
            faultData.errorObject.name != AppFreezeType::LIFECYCLE_HALF_TIMEOUT &&
            faultData.errorObject.name != AppFreezeType::LIFECYCLE_HALF_TIMEOUT_WARNING) {
            TAG_LOGI(AAFwkTag::APPMGR, "Ffrt Exception faultData: %{public}s,pid: %{public}d "
                "will exit because"" %{public}s", bundleName.c_str(), pid,
                innerService->FaultTypeToString(faultData.faultType).c_str());
#ifdef APP_MGR_KILL_REASON_TAG
            innerService->RecordAppfreezeKillReason(pid, faultData);
#endif
            return;
        }
    };
    return AppfreezeManager::GetInstance()->GetExceptionTimerId(fallback);
}

bool AppMgrServiceInner::UpdateForeground(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::string &eventName, bool abilityPendingBackground, bool isInForeground)
{
    auto pendingState = appRecord->GetApplicationPendingState();
    AppfreezeManager::ForegroundState foregroundState = {
        .isStateForeground = appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND ||
            appRecord->GetState() == ApplicationState::APP_STATE_FOCUS,
        .isTransitioningToForeground = pendingState == ApplicationPendingState::FOREGROUNDING,
        .isTransitioningToBackground = pendingState == ApplicationPendingState::BACKGROUNDING,
        .abilityPendingBackground = abilityPendingBackground,
        .isInForeground = isInForeground,
    };
    return AppfreezeManager::GetInstance()->CalculateFaultForeground(eventName, foregroundState);
}

int32_t AppMgrServiceInner::SubmitDfxFaultTask(const FaultData &faultData, const std::string &bundleName,
    const std::shared_ptr<AppRunningRecord> &appRecord, const int32_t pid)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return ERR_INVALID_VALUE;
    }
    if (AppExecFwk::AppfreezeManager::GetInstance()->CheckPreloadUIExtension(faultData.errorObject.message,
        bundleName, pid, faultData.errorObject.name)) {
        return ERR_OK;
    }
    int32_t callerUid = IPCSkeleton::GetCallingUid();
    std::string processName = appRecord->GetProcessName();
    int exceptionId = GetExceptionTimerId(faultData, bundleName, appRecord, pid, callerUid);
    auto notifyAppTask = [appRecord, pid, callerUid, bundleName, processName, faultData, exceptionId,
        innerServiceWeak = weak_from_this()]() {
#ifdef APP_MGR_SERVICE_HICOLLIE_ENABLE
        HiviewDFX::XCollie::GetInstance().CancelTimer(exceptionId);
#endif
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        innerService->ParseInfoToAppfreeze(faultData, pid, callerUid, bundleName, processName);
    };

    if (!dfxTaskHandler_) {
        TAG_LOGW(AAFwkTag::APPMGR, "get dfx handler fail");
        return ERR_INVALID_VALUE;
    }
    int64_t startTime = AbilityRuntime::TimeUtil::CurrentTimeMillis();
    TAG_LOGI(AAFwkTag::APPDFR, "init cpuInfo, eventName:%{public}s, bundleName:%{public}s, "
        "pid:%{public}d", faultData.errorObject.name.c_str(), bundleName.c_str(), pid);
    bool isFrozen = AbilityRuntime::FreezeUtil::GetInstance().IsFrozen(pid);
    AppfreezeManager::AppInfo info = {
        .isFrozen = isFrozen,
        .pid = pid,
        .uid = callerUid,
        .bundleName = bundleName,
        .processName = processName,
    };
    AppExecFwk::AppfreezeManager::GetInstance()->InitWarningCpuInfo(faultData, info);
    dfxTaskHandler_->SubmitTask(notifyAppTask, "NotifyAppFaultTask");
    TAG_LOGW(AAFwkTag::APPDFR, "submit NotifyAppFaultTask, eventName:%{public}s, bundleName:%{public}s, "
        "endTime:%{public}s, interval:%{public}" PRId64 " ms", faultData.errorObject.name.c_str(),
        bundleName.c_str(), AbilityRuntime::TimeUtil::DefaultCurrentTimeStr().c_str(),
        AbilityRuntime::TimeUtil::CurrentTimeMillis() - startTime);

    constexpr int delayTime = 15 * 1000; // 15s
    auto task = [pid]() {
        AppExecFwk::AppfreezeManager::GetInstance()->DeleteStack(pid);
    };
    dfxTaskHandler_->SubmitTaskJust(task, "DeleteStack", delayTime);

    return ERR_OK;
}

void AppMgrServiceInner::HandleFaultDisposition(const FaultData& faultData,
    const std::shared_ptr<AppRunningRecord>& record, bool saTimeout, bool focusFlag)
{
    const int32_t pid = record->GetPid();
    const int32_t recordId = record->GetRecordId();
    const std::string bundleName = record->GetBundleName();
    if (!ValidateFreezeTargetSnapshot(pid, record->GetUid(), bundleName)) {
        TAG_LOGE(AAFwkTag::APPDFR, "invalid freeze target snapshot, stop notify and kill, pid:%{public}d", pid);
        return;
    }
    const bool isInputMethodFreeze = (faultData.errorObject.name == AppFreezeType::THREAD_BLOCK_6S) &&
        (record->GetExtensionType() == ExtensionAbilityType::INPUTMETHOD);
    const bool isExit = isInputMethodFreeze || AppfreezeManager::GetInstance()->CheckProcessExit(
        record->GetProcessName(), faultData.errorObject.name, faultData.isInForeground);
    if (faultData.faultType == FaultDataType::APP_FREEZE && isExit && faultData.waitSaveState) {
        AppRecoveryNotifyApp(pid, bundleName, FaultDataType::APP_FREEZE, "recoveryTimeout", recordId);
    }
    const bool needExit = saTimeout && (faultData.errorObject.name == AppFreezeType::APP_INPUT_BLOCK ||
        faultData.errorObject.name == AppFreezeType::LIFECYCLE_TIMEOUT);
#ifdef APP_NO_RESPONSE_DIALOG
    if (isInputMethodFreeze) {
        KillFaultApp(pid, bundleName, faultData, needExit, recordId);
    } else {
        auto kill = [weak = weak_from_this(), pid, bundleName, faultData, needExit, recordId] {
            if (auto inner = weak.lock()) {
                inner->KillFaultApp(pid, bundleName, faultData, needExit, recordId);
            }
        };
        ModalSystemAppFreezeUIExtension::GetInstance().ProcessAppFreeze(saTimeout || focusFlag,
            faultData, std::to_string(pid), bundleName, kill);
    }
#else
    if (saTimeout || isExit) {
        KillFaultApp(pid, bundleName, faultData, needExit, recordId);
    } else {
        TAG_LOGW(AAFwkTag::APPMGR, "Process does not exit, pid:%{public}d, isExit:%{public}d, "
            "eventName:%{public}s, processName:%{public}s", pid, isExit, faultData.errorObject.name.c_str(),
            record->GetProcessName().c_str());
    }
#endif
}

bool AppMgrServiceInner::IsAsanEnabled(const std::shared_ptr<AppRunningRecord> &record)
{
    if (record == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no such AppRunningRecord");
        return false;
    }
    const auto &applicationInfo = record->GetApplicationInfo();
    if (applicationInfo == nullptr) {
        return false;
    }
    return applicationInfo->asanEnabled || applicationInfo->hwasanEnabled || applicationInfo->tsanEnabled;
}

AppfreezeAppInfo AppMgrServiceInner::GetAppfreezeAppInfo(const std::shared_ptr<AppRunningRecord>& record)
{
    AppfreezeManager::AppInfo info {};
    std::weak_ptr<AppRunningRecord> weakRecord = record;
    info.refresh = [weak = weak_from_this(), weakRecord](auto& current, bool checkDebug) {
        auto inner = weak.lock();
        auto record = weakRecord.lock();
        if (!inner || !record || inner->GetAppRunningRecordByPid(record->GetPid()) != record ||
            record->GetState() == ApplicationState::APP_STATE_TERMINATED ||
            record->GetState() == ApplicationState::APP_STATE_END || (checkDebug && record->IsDebugging())) {
            return false;
        }
        current.pid = record->GetPid();
        current.uid = record->GetUid();
        current.instanceId = record->GetRecordId();
        current.bundleName = record->GetBundleName();
        current.processName = record->GetProcessName();
        current.focusFlag = record->GetFocusFlag();
        return true;
    };
    info.handleFault = [weak = weak_from_this(), weakRecord](const auto& fault, const auto& current, bool saTimeout) {
        auto inner = weak.lock();
        auto record = weakRecord.lock();
        if (!inner || !record) {
            return;
        }
        if (!current.isOccurException) {
            inner->HandleFaultDisposition(fault, record, saTimeout, current.focusFlag);
        }
#ifdef APP_MGR_KILL_REASON_TAG
        else {
            inner->RecordAppfreezeKillReason(current.pid, fault);
        }
#endif
    };
    return info;
}

int32_t AppMgrServiceInner::SubmitAppFault(FaultData& nonConstFaultData,
    const std::shared_ptr<AppRunningRecord>& appRecord, int32_t pid, int64_t receiveTime)
{
    const auto& faultData = nonConstFaultData;
    const auto& eventName = faultData.errorObject.name;
    const auto bundleName = appRecord->GetBundleName();
    nonConstFaultData.isInForeground = UpdateForeground(appRecord, eventName,
        faultData.abilityPendingBackground, faultData.isInForeground);
    bool isThreadBlock = faultData.errorObject.name == AppFreezeType::THREAD_BLOCK_3S ||
        faultData.errorObject.name == AppFreezeType::THREAD_BLOCK_6S;
    nonConstFaultData.ipcLatency = isThreadBlock ? 0 : -1;
    std::shared_ptr<AppFreezeInfo> reserved;
    if (faultData.faultType == FaultDataType::APP_FREEZE) {
        if (HandleFaultTimeout(nonConstFaultData, pid, appRecord->GetRecordId(), receiveTime, isThreadBlock) ||
            !AppfreezeManager::GetInstance()->PrepareAppfreezeFeedback(faultData, pid, appRecord->GetRecordId(),
                dfxTaskHandler_, reserved)) {
            return ERR_OK;
        }
        if (appRecord->IsDebugging() || (!reserved && CheckAppFault(appRecord, faultData))) {
            AppfreezeManager::GetInstance()->CancelAppfreezeEvent(reserved);
            return ERR_OK;
        }
    } else if (AppfreezeManager::GetInstance()->CheckAppfreezeHappend(std::to_string(pid) + "_" +
        std::to_string(IPCSkeleton::GetCallingUid()) + "_" + bundleName, eventName)) {
        return ERR_OK;
    }
    if (appRunningManager_ && AppExecFwk::AppfreezeManager::GetInstance()->CheckNeedRecordAppRunningUnquieId(eventName)) {
        std::string appRunningUniqueId;
        int32_t ret = appRunningManager_->GetAppRunningUniqueIdByPid(pid, appRunningUniqueId);
        TAG_LOGI(AAFwkTag::APPDFR, "ret=%{public}d, appRunningUniqueId=%{public}s", ret, appRunningUniqueId.c_str());
        nonConstFaultData.appRunningUniqueId = appRunningUniqueId;
    }
    int32_t result = faultData.faultType == FaultDataType::APP_FREEZE ?
        AppfreezeManager::GetInstance()->SubmitAppfreezeFault(nonConstFaultData, GetAppfreezeAppInfo(appRecord),
            dfxTaskHandler_, reserved) : SubmitDfxFaultTask(nonConstFaultData, bundleName, appRecord, pid);
    if (result != ERR_OK) {
        return ERR_INVALID_VALUE;
    }
    if (faultData.faultType != FaultDataType::APP_FREEZE) {
        HandleFaultDisposition(faultData, appRecord, false, appRecord->GetFocusFlag());
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyAppFault(const FaultData &faultData)
{
    int64_t receiveTime = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    int32_t pid = IPCSkeleton::GetCallingPid();
    int32_t uid = IPCSkeleton::GetCallingUid();
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid calling pid:%{public}d", pid);
        return ERR_INVALID_VALUE;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", pid);
        return ERR_INVALID_VALUE;
    }
    if (appRecord->GetUid() != uid) {
        TAG_LOGE(AAFwkTag::APPMGR, "calling uid:%{public}d does not own record pid:%{public}d, recordUid:%{public}d",
            uid, pid, appRecord->GetUid());
        return ERR_INVALID_VALUE;
    }
    std::string eventName = faultData.errorObject.name;
    if (!AppExecFwk::AppfreezeManager::GetInstance()->IsValidFreezeTypeName(eventName)) {
        TAG_LOGE(AAFwkTag::APPDFR, "called failed, invalid freeze name: %{public}s", eventName.c_str());
        return ERR_INVALID_VALUE;
    }
    if (faultData.faultType == FaultDataType::APP_FREEZE && eventName == AppFreezeType::APP_INPUT_BLOCK &&
        faultData.timeoutMarkers.empty()) {
        TAG_LOGE(AAFwkTag::APPDFR, "APP_INPUT_BLOCK feedback without server-issued marker, pid:%{public}d", pid);
        return ERR_INVALID_VALUE;
    }
    if (appRecord->GetState() == ApplicationState::APP_STATE_TERMINATED ||
        appRecord->GetState() == ApplicationState::APP_STATE_END) {
        TAG_LOGE(AAFwkTag::APPMGR, "appfreeze detect end");
        return ERR_OK;
    }
    std::string bundleName = appRecord->GetBundleName();
    TAG_LOGW(AAFwkTag::APPDFR, "called, eventName:%{public}s, pid:%{public}d, bundleName:%{public}s, "
        "currentTime:%{public}s", eventName.c_str(), pid, bundleName.c_str(),
        AbilityRuntime::TimeUtil::DefaultCurrentTimeStr().c_str());
    if (IsAsanEnabled(appRecord)) {
        TAG_LOGI(AAFwkTag::APPMGR, "no freeze detect cause asan enable, bundleName:%{public}s, pid:%{public}d",
            bundleName.c_str(), pid);
        return ERR_OK;
    }
    if (AppExecFwk::AppfreezeManager::GetInstance()->IsSkipDetect(pid, uid, bundleName,
        eventName) || AppExecFwk::AppfreezeManager::GetInstance()->IsFreezeExcludedPid(pid)) {
        return ERR_OK;
    }

    return SubmitAppFault(const_cast<FaultData&>(faultData), appRecord, pid, receiveTime);
}

bool AppMgrServiceInner::HandleFaultTimeout(FaultData &faultData, int32_t pid, int32_t recordId,
    int64_t receiveTime, bool isThreadBlock)
{
    if (faultData.timeoutMarkers.empty()) {
        return false;
    }
    const int64_t latency = GetAppFaultNotifyLatency (faultData.timeoutMarkers, pid, recordId, receiveTime);
    if (latency < 0) {
        return true;
    }
    faultData.ipcLatency = isThreadBlock ? IPC_LATENCY_THREAD_BLOCK : latency;
    return false;
}

int64_t AppMgrServiceInner::GetAppFaultNotifyLatency(const std::string& marker, int32_t pid, int32_t recordId,
    int64_t receiveTime) const
{
    const std::string prefix = "notifyFault:" + std::to_string(pid) + ":" + std::to_string(recordId) + ":";
    if (marker.compare(0, prefix.size(), prefix) != 0) {
        return -1;
    }
    const auto end = marker.find(':', prefix.size());
    if (end == std::string::npos) {
        return -1;
    }
    int64_t startTime = -1;
    uint64_t sequence = 0;
    const auto timeResult = std::from_chars(marker.data() + prefix.size(), marker.data() + end, startTime);
    const auto sequenceResult = std::from_chars(marker.data() + end + 1, marker.data() + marker.size(), sequence);
    if (timeResult.ec != std::errc() || timeResult.ptr != marker.data() + end || startTime < 0 ||
        startTime > receiveTime || sequenceResult.ec != std::errc() ||
        sequenceResult.ptr != marker.data() + marker.size()) {
        return -1;
    }
    return receiveTime - startTime;
}

bool AppMgrServiceInner::ValidateFreezeTargetSnapshot(int32_t pid, int32_t uid, const std::string &bundleName)
{
    if (pid <= 0 || uid <= 0 || bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPDFR, "invalid freeze target, pid:%{public}d, uid:%{public}d, bundle:%{public}s",
            pid, uid, bundleName.c_str());
        return false;
    }
    if (remoteClientManager_ == nullptr) {
        return true;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        return true;
    }
    std::string uidBundleName;
    // Only a positive BMS mismatch blocks the report; a failed lookup must not.
    if (IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(uid, uidBundleName)) != ERR_OK || uidBundleName.empty()) {
        TAG_LOGW(AAFwkTag::APPDFR, "BMS lookup unavailable, fail-open for uid:%{public}d", uid);
        return true;
    }
    if (uidBundleName != bundleName) {
        TAG_LOGE(AAFwkTag::APPDFR, "freeze target uid/bundle mismatch, uid:%{public}d, bundle:%{public}s, "
            "resolved:%{public}s", uid, bundleName.c_str(), uidBundleName.c_str());
        return false;
    }
    return true;
}

bool AppMgrServiceInner::CheckAppFault(const std::shared_ptr<AppRunningRecord> &appRecord, const FaultData &faultData)
{
    if (!faultData.timeoutMarkers.empty() &&
        (dfxTaskHandler_ == nullptr || !dfxTaskHandler_->CancelTask(faultData.timeoutMarkers))) {
        return true;
    }

    if (appRecord->IsDebugging()) {
        return true;
    }
    return false;
}

#ifdef APP_MGR_KILL_REASON_TAG
void AppMgrServiceInner::RecordAppfreezeKillReason(int32_t pid, const FaultData &faultData)
{
    bool isInBackGround = AppExecFwk::AppfreezeManager::GetInstance()->CheckInBackGround(faultData);
    std::string reason = isInBackGround ? AppFreezeType::BG_FREEZE_WARNING : faultData.errorObject.name;
    AAFwk::ExitReasonCompability exitReason = { REASON_APP_FREEZE, "Reason:" + reason };
    exitReason.killId =
        AppExecFwk::AppfreezeManager::GetInstance()->GetFreezeExitReason(faultData.errorObject.name);
    exitReason.killMsg = reason;
    exitReason.innerMsg = reason;
    AbilityManagerClient::GetInstance()->KillAppWithReason(pid, exitReason);
}

void AppMgrServiceInner::RecordAppWithReasonByUserId(int32_t userId, int32_t killId)
{
    AAFwk::ExitReasonCompability exitReasonCompability(killId);
    IN_PROCESS_CALL(AbilityManagerClient::GetInstance()->RecordAppWithReasonByUserId(userId, exitReasonCompability));
}
#endif

int32_t AppMgrServiceInner::KillFaultApp(int32_t pid, const std::string &bundleName, const FaultData &faultData,
    bool isNeedExit, int32_t recordId)
{
    if (isNeedExit || (faultData.forceExit && !faultData.waitSaveState)) {
        auto killAppTask = [pid, bundleName, faultData, isNeedExit, innerServiceWeak = weak_from_this(), recordId]() {
            auto innerService = innerServiceWeak.lock();
            CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
            TAG_LOGW(AAFwkTag::APPMGR, "faultData: %{public}s,pid: %{public}d will exit because %{public}s",
                bundleName.c_str(), pid, innerService->FaultTypeToString(faultData.faultType).c_str());
#ifdef APP_MGR_KILL_REASON_TAG
            innerService->RecordAppfreezeKillReason(pid, faultData);
#endif
            return;
        };
        int32_t waitTime = AppExecFwk::AppfreezeManager::GetInstance()->IsBetaVersion() ?
            BETA_APPFREEZE_KILL_WAIT_TIME : DEFAULT_APPFREEZE_KILL_WAIT_TIME;
        // wait 3.5s or 6s before kill application
        CHECK_POINTER_AND_RETURN_VALUE(taskHandler_, ERR_NO_INIT);
        taskHandler_->SubmitTaskJust(killAppTask, "killAppTask", waitTime);
    }

    return ERR_OK;
}

struct AppFaultCtx {
    int32_t pid;
    int32_t uid;
    int32_t recordId;
    std::string bundleName;
    std::string processName;
    std::string eventName;
};

int32_t AppMgrServiceInner::TransformedNotifyAppFault(const AppFaultDataBySA &faultData)
{
    if (faultData.pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid target pid:%{public}d", faultData.pid);
        return ERR_INVALID_VALUE;
    }
    auto record = GetAppRunningRecordByPid(faultData.pid);
    if (record == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no such AppRunningRecord");
        return ERR_INVALID_VALUE;
    }
    if (record->GetUid() <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "record uid not ready, pid:%{public}d, uid:%{public}d", faultData.pid,
            record->GetUid());
        return ERR_INVALID_VALUE;
    }
    FaultData transformedFaultData = ConvertDataTypes(faultData);
    AppFaultCtx ctx = {faultData.pid, record->GetUid(), record->GetRecordId(), record->GetBundleName(),
        record->GetProcessName(), transformedFaultData.errorObject.name};
    transformedFaultData.isInForeground = UpdateForeground(record, ctx.eventName,
        faultData.abilityPendingBackground, faultData.isInForeground);
    if (IsAsanEnabled(record)) {
        TAG_LOGI(AAFwkTag::APPMGR, "no freeze detect cause asan enable, bundleName:%{public}s, pid:%{public}d",
            ctx.bundleName.c_str(), ctx.pid);
        return ERR_OK;
    }
    if (AppExecFwk::AppfreezeManager::GetInstance()->IsSkipDetect(ctx.pid, ctx.uid, ctx.bundleName, ctx.eventName) ||
        AppExecFwk::AppfreezeManager::GetInstance()->IsFreezeExcludedPid(ctx.pid)) {
        return ERR_OK;
    }
    if (ctx.eventName == "appRecovery") {
        AppRecoveryNotifyApp(ctx.pid, ctx.bundleName, faultData.faultType, "appRecovery", ctx.recordId);
        return ERR_OK;
    }
    if (transformedFaultData.timeoutMarkers.empty()) {
        transformedFaultData.timeoutMarkers = "notifyFault:" + ctx.eventName +
            std::to_string(ctx.pid) + "-" + std::to_string(SystemTimeMillisecond());
    }
    std::shared_ptr<AppFreezeInfo> reserved;
    if (faultData.faultType == FaultDataType::APP_FREEZE) {
        auto result = AppfreezeManager::GetInstance()->PrepareAppfreezeNotification(
            transformedFaultData, GetAppfreezeAppInfo(record), dfxTaskHandler_, reserved);
        if (result != ERR_OK || !reserved) {
            return result;
        }
    }
    if (reserved && (reserved->IsCancelled() || GetAppRunningRecordByPid(ctx.pid) != record)) {
        return ERR_OK;
    }
    record->NotifyAppFault(transformedFaultData);
    TAG_LOGW(AAFwkTag::APPMGR, "FaultDataBySA is: name: %{public}s, faultType: %{public}s, uid: %{public}d,"
        "pid: %{public}d, bundleName: %{public}s, eventId: %{public}d, foreground: %{public}d",
        ctx.eventName.c_str(), FaultTypeToString(faultData.faultType).c_str(), ctx.uid, ctx.pid,
        ctx.bundleName.c_str(), faultData.eventId, transformedFaultData.isInForeground);
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyAppFaultBySA(const AppFaultDataBySA &faultData)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return ERR_NO_INIT;
    }
    std::string callerBundleName;
    if (auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper(); bundleMgrHelper != nullptr) {
        int32_t callingUid = IPCSkeleton::GetCallingUid();
        IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(callingUid, callerBundleName));
    }
#ifdef ABILITY_FAULT_AND_EXIT_TEST
    if ((AAFwk::PermissionVerification::GetInstance()->IsSACall()) ||
        AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
#else
    if ((AAFwk::PermissionVerification::GetInstance()->IsSACall()) || callerBundleName == SCENE_BOARD_BUNDLE_NAME) {
#endif
        return TransformedNotifyAppFault(faultData);
    }
    TAG_LOGD(AAFwkTag::APPMGR, "this is not called by SA.");
    return AAFwk::CHECK_PERMISSION_FAILED;
}

bool AppMgrServiceInner::SetAppFreezeFilter(int32_t pid)
{
    int32_t callingPid = IPCSkeleton::GetCallingPid();
    auto callerRecord = GetAppRunningRecordByPid(pid);
    if (callerRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "callerRecord null");
        return false;
    }
    std::string bundleName = callerRecord->GetBundleName();
    if (callingPid == pid && AppExecFwk::AppfreezeManager::GetInstance()->IsValidFreezeFilter(pid, bundleName)) {
        bool result = AppExecFwk::AppfreezeManager::GetInstance()->CancelAppFreezeDetect(pid, bundleName);
        if (result) {
            auto resetAppfreezeTask = [pid, bundleName]() {
                AppExecFwk::AppfreezeManager::GetInstance()->ResetAppfreezeState(pid, bundleName);
            };
            constexpr int32_t waitTime = 120000; // wait 2min
            CHECK_POINTER_AND_RETURN_VALUE(dfxTaskHandler_, false);
            dfxTaskHandler_->SubmitTaskJust(resetAppfreezeTask, "resetAppfreezeTask", waitTime);
        }
        TAG_LOGW(AAFwkTag::APPDFR, "SetAppFreezeFilter: %{public}d, bundleName=%{public}s, pid:%{public}d, ",
            result, bundleName.c_str(), pid);
        return result;
    }
    TAG_LOGE(AAFwkTag::APPDFR, "SetAppFreezeFilter: failed, pid %{public}d calling pid %{public}d "
        "bundleName %{public}s", pid, callingPid, bundleName.c_str());
    return false;
}

FaultData AppMgrServiceInner::ConvertDataTypes(const AppFaultDataBySA &faultData)
{
    FaultData newfaultData;
    newfaultData.faultType = faultData.faultType;
    newfaultData.errorObject.message += faultData.errorObject.message;
    newfaultData.errorObject.name = faultData.errorObject.name;
    newfaultData.errorObject.stack = faultData.errorObject.stack;
    newfaultData.timeoutMarkers = faultData.timeoutMarkers;
    newfaultData.waitSaveState = faultData.waitSaveState;
    newfaultData.notifyApp = faultData.notifyApp;
    newfaultData.forceExit = faultData.forceExit;
    newfaultData.token = faultData.token;
    newfaultData.state = faultData.state;
    newfaultData.eventId = faultData.eventId;
    newfaultData.pid = faultData.pid;
    newfaultData.schedTime = faultData.schedTime;
    newfaultData.detectTime = faultData.detectTime;
    newfaultData.needKillProcess = faultData.needKillProcess;
    newfaultData.appfreezeInfo = faultData.appfreezeInfo;
    newfaultData.procStatm = faultData.procStatm;
    newfaultData.isInForeground = faultData.isInForeground;
    newfaultData.isEnableMainThreadSample = faultData.isEnableMainThreadSample;
    newfaultData.reportLifecycleToFreeze = faultData.reportLifecycleToFreeze;
    newfaultData.abilityPendingBackground = faultData.abilityPendingBackground;
    newfaultData.applicationHeapInfo = faultData.applicationHeapInfo;
    newfaultData.applicationGCInfo = faultData.applicationGCInfo;
    newfaultData.applicationIOInfo = faultData.applicationIOInfo;
    newfaultData.isBlockInGc = faultData.isBlockInGc;
    newfaultData.processLifeTime = faultData.processLifeTime;
    newfaultData.leakObject.leakType = faultData.leakObject.leakType;
    newfaultData.leakObject.leakSize = faultData.leakObject.leakSize;
    newfaultData.leakObject.detailInfo.arktsSize = faultData.leakObject.detailInfo.arktsSize;
    newfaultData.leakObject.detailInfo.nativeSize = faultData.leakObject.detailInfo.nativeSize;
    newfaultData.leakObject.detailInfo.ionSize = faultData.leakObject.detailInfo.ionSize;
    newfaultData.leakObject.detailInfo.gpuSize = faultData.leakObject.detailInfo.gpuSize;
    newfaultData.leakObject.detailInfo.ashmemSize = faultData.leakObject.detailInfo.ashmemSize;
    newfaultData.leakObject.detailInfo.otherSize = faultData.leakObject.detailInfo.otherSize;
    newfaultData.atLeakType = faultData.atLeakType;
    newfaultData.gpuHookSize = faultData.gpuHookSize;
    if (appRunningManager_) {
        std::string appRunningUniqueId;
        int32_t ret = appRunningManager_->GetAppRunningUniqueIdByPid(faultData.pid, appRunningUniqueId);
        TAG_LOGI(AAFwkTag::APPDFR, "ret=%{public}d, appRunningUniqueId=%{public}s", ret, appRunningUniqueId.c_str());
        newfaultData.appRunningUniqueId = appRunningUniqueId;
    }
    return newfaultData;
}

std::string AppMgrServiceInner::FaultTypeToString(AppExecFwk::FaultDataType type)
{
    std::string typeStr = "UNKNOWN";
    switch (type) {
        case AppExecFwk::FaultDataType::CPP_CRASH:
            typeStr = "CPP_CRASH";
            break;
        case AppExecFwk::FaultDataType::JS_ERROR:
            typeStr = "JS_ERROR";
            break;
        case AppExecFwk::FaultDataType::APP_FREEZE:
            typeStr = "APP_FREEZE";
            break;
        case AppExecFwk::FaultDataType::PERFORMANCE_CONTROL:
            typeStr = "PERFORMANCE_CONTROL";
            break;
        case AppExecFwk::FaultDataType::RESOURCE_CONTROL:
            typeStr = "RESOURCE_CONTROL";
            break;
        default:
            break;
    }
    return typeStr;
}

bool AppMgrServiceInner::IsSharedBundleRunning(const std::string &bundleName, uint32_t versionCode)
{
    if (!appQueryHelper_.CheckGetRunningInfoPermission()) {
        return false;
    }

    std::lock_guard lock(runningSharedBundleListMutex_);
    for (const auto &it : runningSharedBundleList_) {
        for (const auto &item : it.second) {
            if (item.bundleName == bundleName && item.versionCode == versionCode) {
                return true;
            }
        }
    }
    return false;
}

int32_t AppMgrServiceInner::IsApplicationRunning(const std::string &bundleName, bool &isRunning)
{
    return appQueryHelper_.IsApplicationRunning(bundleName, isRunning);
}

int32_t AppMgrServiceInner::IsAppRunning(const std::string &bundleName, int32_t appCloneIndex,
    bool &isRunning)
{
    return appQueryHelper_.IsAppRunning(bundleName, appCloneIndex, isRunning);
}

int32_t AppMgrServiceInner::IsAppRunning(const std::string &bundleName, int32_t appCloneIndex, int32_t userId, bool &isRunning)
{
    return appQueryHelper_.IsAppRunning(bundleName, appCloneIndex, userId, isRunning);
}

int32_t AppMgrServiceInner::IsAppRunningByBundleNameAndUserId(const std::string &bundleName, int32_t userId,
    bool &isRunning)
{
    return appQueryHelper_.IsAppRunningByBundleNameAndUserId(bundleName, userId, isRunning);
}

bool AppMgrServiceInner::CreateAbilityInfo(const AAFwk::Want &want, AbilityInfo &abilityInfo)
{
    auto&& bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (!bundleMgrHelper) {
        TAG_LOGE(AAFwkTag::APPMGR, "get bundle manager helper error");
        return false;
    }
    auto userId = UserController::GetInstance().GetCallerUserId();
    auto abilityInfoFlag = AbilityRuntime::StartupUtil::BuildAbilityInfoFlag();
    if (IN_PROCESS_CALL(bundleMgrHelper->QueryAbilityInfo(want, abilityInfoFlag, userId, abilityInfo))) {
        TAG_LOGI(AAFwkTag::APPMGR, "queryAbilityInfo ok");
        return true;
    }
    std::vector<AppExecFwk::ExtensionAbilityInfo> extensionInfos;
    int32_t appIndex = want.GetIntParam(AppspawnUtil::DLP_PARAMS_INDEX, 0);
    if (appIndex == 0) {
        if (!IN_PROCESS_CALL(bundleMgrHelper->QueryExtensionAbilityInfos(want, abilityInfoFlag,
            userId, extensionInfos))) {
            TAG_LOGE(AAFwkTag::APPMGR, "queryExtensionAbilityInfos fail");
            return false;
        }
    } else {
        if (IN_PROCESS_CALL(bundleMgrHelper->GetSandboxExtAbilityInfos(want, appIndex,
            abilityInfoFlag, userId, extensionInfos) != ERR_OK)) {
            TAG_LOGE(AAFwkTag::APPMGR, "getSandboxExtAbilityInfos fail");
            return false;
        }
    }
    if (extensionInfos.size() <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "get extension info fail");
        return false;
    }
    AppExecFwk::ExtensionAbilityInfo extensionInfo = extensionInfos.front();
    AbilityRuntime::StartupUtil::InitAbilityInfoFromExtension(extensionInfo, abilityInfo);
    return true;
}

bool AppMgrServiceInner::AllowDebugCheck(const ApplicationInfo &appInfo)
{
    if (appInfo.appProvisionType == Constants::APP_PROVISION_TYPE_DEBUG) {
        TAG_LOGI(AAFwkTag::APPMGR, "debug type ok");
        return true;
    }
    return HasPermissionAllDebug(appInfo);
}

bool AppMgrServiceInner::HasPermissionAllDebug(const ApplicationInfo &appInfo)
{
    if (!AAFwk::AppUtils::GetInstance().IsSupportAllowDebugPermission()) {
        return false;
    }
    return AccessToken::AccessTokenKit::VerifyAccessToken(appInfo.accessTokenId,
        AAFwk::PermissionConstants::PERMISSION_ALL_DEBUG, false) == AccessToken::PermissionState::PERMISSION_GRANTED;
}

int32_t AppMgrServiceInner::StartNativeProcessForDebugger(const AAFwk::Want &want)
{
    CHECK_POINTER_AND_RETURN_VALUE(appRunningManager_, ERR_INVALID_OPERATION);
    TAG_LOGI(AAFwkTag::APPMGR, "bundleName:%{public}s, moduleName:%{public}s, abilityName:%{public}s",
        want.GetElement().GetBundleName().c_str(), want.GetElement().GetModuleName().c_str(),
        want.GetElement().GetAbilityName().c_str());
    AbilityInfo abilityInfo;
    if (!CreateAbilityInfo(want, abilityInfo)) {
        TAG_LOGE(AAFwkTag::APPMGR, "createAbilityInfo fail");
        return ERR_INVALID_OPERATION;
    }
    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo.applicationInfo);
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, abilityInfo.applicationInfo.appIndex)) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBundleAndHapInfo fail");
        return ERR_INVALID_OPERATION;
    }
    auto accessTokenIdEx = AccessToken::AccessTokenKit::GetHapTokenIDEx(GetUserIdByUid(appInfo->uid),
        bundleInfo.name, appInfo->appIndex);
    appInfo->accessTokenIdEx = accessTokenIdEx.tokenIDEx;
    appInfo->accessTokenId = accessTokenIdEx.tokenIdExStruct.tokenID;

    std::string processName;
    auto abilityInfoPtr = std::make_shared<AbilityInfo>(abilityInfo);
    MakeProcessName(abilityInfoPtr, appInfo, hapModuleInfo, 0, "", processName);
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(appInfo->uid))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    auto&& appRecord =
        appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name, processName, appInfo->uid, bundleInfo);
    AppSpawnStartMsg startMsg;
    bool isDevelopeMode = system::GetBoolParameter(DEVELOPER_MODE_STATE, false);
    if (appRecord) {
        startMsg = appRecord->GetStartMsg();
    } else if (!isDevelopeMode || CreatNewStartMsg(want, abilityInfo, appInfo, processName, startMsg) != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid Operation");
        return ERR_INVALID_OPERATION;
    }

    bool isSandboxApp = want.GetBoolParam(ENTER_SANDBOX, false);
    auto&& pefCmd = want.GetStringParam(PERF_CMD);
    std::string debugCmd = "";
    if (pefCmd.empty()) {
        if (!appInfo->debug && !HasPermissionAllDebug(*appInfo)) {
            TAG_LOGE(AAFwkTag::APPMGR, "app don't debug mode");
            return ERR_INVALID_OPERATION;
        }
        debugCmd = want.GetStringParam(DEBUG_CMD);
    }
    return StartPerfProcessByStartMsg(startMsg, pefCmd, debugCmd, isSandboxApp);
}

void AppMgrServiceInner::SetRunningSharedBundleList(const std::string &bundleName,
    const std::vector<BaseSharedBundleInfo> baseSharedBundleInfoList)
{
    std::lock_guard lock(runningSharedBundleListMutex_);
    runningSharedBundleList_.try_emplace(bundleName, baseSharedBundleInfoList);
}

void AppMgrServiceInner::RemoveRunningSharedBundleList(const std::string &bundleName)
{
    std::lock_guard lock(runningSharedBundleListMutex_);
    auto iterator = runningSharedBundleList_.find(bundleName);
    if (iterator == runningSharedBundleList_.end()) {
        return;
    }
    runningSharedBundleList_.erase(iterator);
}

void AppMgrServiceInner::SetEnableStartProcessFlagByUserId(int32_t userId, bool enableStartProcess)
{
    UserRecordManager::GetInstance().SetEnableStartProcessFlagByUserId(userId, enableStartProcess);
}

int32_t AppMgrServiceInner::GetBundleNameByPid(const int32_t pid, std::string &bundleName, int32_t &uid)
{
    return appQueryHelper_.GetBundleNameByPid(pid, bundleName, uid);
}

bool AppMgrServiceInner::IsMainProcessDebug(int32_t uid)
{
    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGW(AAFwkTag::APPMGR, "not foundation call");
        return false;
    }
    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return false;
    }
    auto mainAppRecord = appRunningManager_->FindMainProcessAppRunningRecord(uid);
    if (mainAppRecord && mainAppRecord->IsDebug()) {
        return true;
    }
    return false;
}

bool AppMgrServiceInner::IsCorrespondingProcessAttachDebug(const AbilityInfo &abilityInfo)
{
    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGW(AAFwkTag::APPMGR, "not foundation call");
        return false;
    }
    bool isAgentUI = AAFwk::UIExtensionWrapper::IsAgentUIExtension(abilityInfo.extensionAbilityType);
    if (!isAgentUI && abilityInfo.extensionAbilityType != AppExecFwk::ExtensionAbilityType::AGENT) {
        TAG_LOGD(AAFwkTag::APPMGR, "Not agentUI or agent extension");
        return false;
    }
    if (!CheckRemoteClient() || !appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "nullptr");
        return false;
    }
    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo.applicationInfo);
    int32_t appIndex = abilityInfo.appIndex;
    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetBundleAndHapInfo failed");
        return false;
    }
    auto abilityInfoPtr = std::make_shared<AbilityInfo>(abilityInfo);
    std::string processName = appInfo->bundleName + ":" + AGENT_EXTENSION_TYPE;;
    std::string customProcessFlag = "";
    TAG_LOGD(AAFwkTag::APPMGR, "processName: %{public}s, customProcessFlag: %{public}s",
        processName.c_str(), customProcessFlag.c_str());
    auto appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name,
        processName, appInfo->uid, bundleInfo, "", nullptr, "", customProcessFlag);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord nullptr");
        return false;
    }
    return appRecord->IsAttachDebug();
}

void AppMgrServiceInner::KillRenderProcess(const std::shared_ptr<AppRunningRecord> &appRecord) {
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    auto renderRecordMap = appRecord->GetRenderRecordMap();
    if (!renderRecordMap.empty()) {
        for (auto iter : renderRecordMap) {
            auto renderRecord = iter.second;
            if (renderRecord && renderRecord->GetPid() > 0) {
                auto pid = renderRecord->GetPid();
                auto uid = renderRecord->GetUid();
                TAG_LOGI(AAFwkTag::APPMGR, "pid:%{public}d, uid:%{public}d",
                    pid, uid);
                KillProcessByPid(pid, "KillRenderProcess");
                OnRenderProcessDied(renderRecord);
            }
        }
    }
}

int32_t AppMgrServiceInner::GetProcessMemoryByPid(const int32_t pid, int32_t &memorySize)
{
    CHECK_CALLER_IS_SYSTEM_APP;
    uint64_t memSize = OHOS::MemInfo::GetPssByPid(pid);
    if (memSize > static_cast<uint64_t>(INT32_MAX)) {
        TAG_LOGE(AAFwkTag::APPMGR, "pss overflow: %{public}" PRIu64 " KB, pid:%{public}d", memSize, pid);
        memorySize = -1;
    } else {
        memorySize = static_cast<int32_t>(memSize);
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::GetRunningProcessInformation(
    const std::string &bundleName, int32_t userId, std::vector<RunningProcessInfo> &info)
{
    return appQueryHelper_.GetRunningProcessInformation(bundleName, userId, info);
}

int32_t AppMgrServiceInner::ChangeAppGcState(pid_t pid, int32_t state, uint64_t tid, bool ipcPrioTrans)
{
    auto callerUid = IPCSkeleton::GetCallingUid();
    TAG_LOGD(AAFwkTag::APPMGR, "called, pid:%{public}d, state:%{public}d, uid:%{public}d.", pid, state, callerUid);
    bool isMemmgrCall = AAFwk::PermissionVerification::GetInstance()->CheckSpecificSystemAbilityAccessPermission(
        MEMMGR_PROC_NAME);
    if (callerUid != RESOURCE_MANAGER_UID && !isMemmgrCall) { // The current UID for resource management is 1096
        TAG_LOGE(AAFwkTag::APPMGR, "caller is not resource manager or memmgr");
        return ERR_INVALID_VALUE;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGD(AAFwkTag::APPMGR, "no appRecord");
        return ERR_INVALID_VALUE;
    }
    return appRecord->ChangeAppGcState(state, tid, ipcPrioTrans);
}

int32_t AppMgrServiceInner::RegisterAppDebugListener(const sptr<IAppDebugListener> &listener)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    if (appDebugManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appDebugManager_ null");
        return ERR_NO_INIT;
    }
    return appDebugManager_->RegisterAppDebugListener(listener);
}

int32_t AppMgrServiceInner::UnregisterAppDebugListener(const sptr<IAppDebugListener> &listener)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    if (appDebugManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appDebugManager_ null");
        return ERR_NO_INIT;
    }
    return appDebugManager_->UnregisterAppDebugListener(listener);
}

int32_t AppMgrServiceInner::AttachAppDebug(const std::string &bundleName, bool isDebugFromLocal)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!system::GetBoolParameter(DEVELOPER_MODE_STATE, false) && !isDebugFromLocal) {
        TAG_LOGE(AAFwkTag::APPMGR, "developer mode false or not debug from local");
        return ERR_INVALID_OPERATION;
    }

    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall() &&
        !AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    appRunningManager_->SetAttachAppDebug(bundleName, true, isDebugFromLocal);

    auto debugInfos = appRunningManager_->GetAppDebugInfosByBundleName(bundleName, false);
    if (!debugInfos.empty() && appDebugManager_ != nullptr) {
        appDebugManager_->StartDebug(debugInfos);
    }

    NotifyAbilitiesDebugChange(bundleName, true);
    return ERR_OK;
}

int32_t AppMgrServiceInner::DetachAppDebug(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsSACall() &&
        !AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "permission verification fail");
        return ERR_PERMISSION_DENIED;
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    auto debugInfos = appRunningManager_->GetAppDebugInfosByBundleName(bundleName, true);
    if (!debugInfos.empty()) {
        appRunningManager_->SetAttachAppDebug(bundleName, false, false);
        if (appDebugManager_ != nullptr) {
            appDebugManager_->StopDebug(debugInfos);
        }
    }

    NotifyAbilitiesDebugChange(bundleName, false);
    return ERR_OK;
}

int32_t AppMgrServiceInner::SetAppWaitingDebug(const std::string &bundleName, bool isPersist)
{
    TAG_LOGI(AAFwkTag::APPMGR, "SetWaitDebug bundlename %{public}s, persist %{public}d", bundleName.c_str(), isPersist);
    if (!AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not shell call");
        return ERR_PERMISSION_DENIED;
    }

    if (!system::GetBoolParameter(DEVELOPER_MODE_STATE, false)) {
        TAG_LOGE(AAFwkTag::APPMGR, "developer mode false");
        return AAFwk::ERR_NOT_DEVELOPER_MODE;
    }

    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundle name empty");
        return ERR_INVALID_VALUE;
    }

    if (!CheckIsDebugApp(bundleName)) {
        TAG_LOGE(AAFwkTag::APPMGR, "is not debug app");
        return AAFwk::ERR_NOT_DEBUG_APP;
    }

    InitAppWaitingDebugList();

    bool isClear = false;
    {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        if (!waitingDebugBundleList_.empty()) {
            waitingDebugBundleList_.clear();
            isClear = true;
        }
    }
    if (isClear) {
        DelayedSingleton<AbilityRuntime::AppConfigDataManager>::GetInstance()->ClearAppWaitingDebugInfo();
    }

    {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        waitingDebugBundleList_.try_emplace(bundleName, isPersist);
    }
    if (isPersist) {
        return DelayedSingleton<AbilityRuntime::AppConfigDataManager>::GetInstance()->SetAppWaitingDebugInfo(
            bundleName);
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::CancelAppWaitingDebug()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not shell call");
        return ERR_PERMISSION_DENIED;
    }

    if (!system::GetBoolParameter(DEVELOPER_MODE_STATE, false)) {
        TAG_LOGE(AAFwkTag::APPMGR, "developer mode false");
        return AAFwk::ERR_NOT_DEVELOPER_MODE;
    }

    {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        waitingDebugBundleList_.clear();
    }
    return DelayedSingleton<AbilityRuntime::AppConfigDataManager>::GetInstance()->ClearAppWaitingDebugInfo();
}

int32_t AppMgrServiceInner::GetWaitingDebugApp(std::vector<std::string> &debugInfoList)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!AAFwk::PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not shell call");
        return ERR_PERMISSION_DENIED;
    }

    if (!system::GetBoolParameter(DEVELOPER_MODE_STATE, false)) {
        TAG_LOGE(AAFwkTag::APPMGR, "developer mode false");
        return AAFwk::ERR_NOT_DEVELOPER_MODE;
    }

    InitAppWaitingDebugList();

    std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
    if (waitingDebugBundleList_.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "The waiting debug bundle list is empty.");
        return ERR_OK;
    }

    for (const auto &item : waitingDebugBundleList_) {
        std::string debugBundleInfo;
        debugBundleInfo.append("bundle name : ").append(item.first).append(", persist : ")
            .append(item.second ? "true" : "false");
        debugInfoList.emplace_back(debugBundleInfo);
    }
    return ERR_OK;
}

void AppMgrServiceInner::InitAppWaitingDebugList()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        if (isInitAppWaitingDebugListExecuted_) {
            TAG_LOGD(AAFwkTag::APPMGR, "No need to initialize again.");
            return;
        }
        isInitAppWaitingDebugListExecuted_ = true;
    }

    std::vector<std::string> bundleNameList;
    DelayedSingleton<AbilityRuntime::AppConfigDataManager>::GetInstance()->GetAppWaitingDebugList(bundleNameList);
    if (!bundleNameList.empty()) {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        for (const auto &item : bundleNameList) {
            waitingDebugBundleList_.try_emplace(item, true);
        }
    }
}

bool AppMgrServiceInner::CheckIsDebugApp(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    CHECK_POINTER_AND_RETURN_VALUE(remoteClientManager_, false);
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    CHECK_POINTER_AND_RETURN_VALUE(bundleMgrHelper, false);

    BundleInfo bundleInfo;
    auto userId = UserController::GetInstance().GetCallerUserId();
    auto ret = IN_PROCESS_CALL(bundleMgrHelper->GetBundleInfoV9(bundleName,
        static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION), bundleInfo, userId));
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "getBundleInfo fail");
        return false;
    }

    return bundleInfo.applicationInfo.debug &&
           (bundleInfo.applicationInfo.appProvisionType == AppExecFwk::Constants::APP_PROVISION_TYPE_DEBUG);
}

bool AppMgrServiceInner::IsWaitingDebugApp(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");

    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return false;
    }
    return IsWaitingDebugAppInner(bundleName);
}

bool AppMgrServiceInner::IsWaitingDebugAppInner(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    InitAppWaitingDebugList();

    std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
    if (waitingDebugBundleList_.empty()) {
        TAG_LOGD(AAFwkTag::APPMGR, "The waiting debug bundles list is empty.");
        return false;
    }

    for (const auto &item : waitingDebugBundleList_) {
        if (item.first == bundleName) {
            TAG_LOGI(AAFwkTag::APPMGR, "bundlename %{public}s isWaitingDebug", bundleName.c_str());
            return true;
        }
    }
    return false;
}

void AppMgrServiceInner::ClearNonPersistWaitingDebugFlag()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");

    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return;
    }

    bool isClear = false;
    {
        std::lock_guard<ffrt::mutex> lock(waitingDebugLock_);
        for (const auto &item : waitingDebugBundleList_) {
            if (!item.second) {
                isClear = true;
                break;
            }
        }
        if (isClear) {
            waitingDebugBundleList_.clear();
        }
    }

    if (isClear) {
        DelayedSingleton<AbilityRuntime::AppConfigDataManager>::GetInstance()->ClearAppWaitingDebugInfo();
    }
}

int32_t AppMgrServiceInner::RegisterAbilityDebugResponse(const sptr<IAbilityDebugResponse> &response)
{
    if (IPCSkeleton::GetCallingUid() != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return ERR_PERMISSION_DENIED;
    }
    if (response == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "response null");
        return ERR_INVALID_VALUE;
    }

    abilityDebugResponse_ = response;
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyAbilitiesDebugChange(const std::string &bundleName, const bool &isAppDebug)
{
    if (appRunningManager_ == nullptr || abilityDebugResponse_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ or abilityDebugResponse null");
        return ERR_NO_INIT;
    }

    std::vector<sptr<IRemoteObject>> tokens;
    appRunningManager_->GetAbilityTokensByBundleName(bundleName, tokens);
    if (!tokens.empty()) {
        isAppDebug ? abilityDebugResponse_->OnAbilitysDebugStarted(tokens) :
            abilityDebugResponse_->OnAbilitysDebugStoped(tokens);
    }
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyAbilitiesAssertDebugChange(
    const std::shared_ptr<AppRunningRecord> &appRecord, bool isAssertDebug)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (appRecord == nullptr || abilityDebugResponse_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "record or abilityDebugResponse null");
        return ERR_NO_INIT;
    }

    std::vector<sptr<IRemoteObject>> abilityTokens;
    auto abilities = appRecord->GetAbilities();
    for (const auto &token : abilities) {
        abilityTokens.emplace_back(token.first);
    }

    if (!abilityTokens.empty()) {
        abilityDebugResponse_->OnAbilitysAssertDebugChange(abilityTokens, isAssertDebug);
    }
    return ERR_OK;
}

bool AppMgrServiceInner::IsAttachDebug(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (!isSaCall) {
        TAG_LOGW(AAFwkTag::APPMGR, "caller token not SA");
        return false;
    }
    if (appRunningManager_ == nullptr || bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ or bundleName null");
        return false;
    }
    return appDebugManager_->IsAttachDebug(bundleName);
}

void AppMgrServiceInner::ApplicationTerminatedSendProcessEvent(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    OnProcessDied(appRecord);
    DelayedSingleton<CacheProcessManager>::GetInstance()->OnProcessKilled(appRecord);
    if (!GetAppRunningStateByBundleName(appRecord->GetBundleName())) {
        RemoveRunningSharedBundleList(appRecord->GetBundleName());
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return;
    }
    auto appInfo = appRecord->GetApplicationInfo();
    if (appInfo != nullptr && !appRunningManager_->IsAppExist(appInfo->accessTokenId)) {
        OnAppStopped(appRecord);
    }

    if (appDebugManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "debug manager null");
        return;
    }
    auto info = MakeAppDebugInfo(appRecord, appRecord->IsDebugApp());
    appDebugManager_->RemoveAppDebugInfo(info);

    TAG_LOGD(AAFwkTag::APPMGR, "Application is terminated.");
    SendProcessExitEvent(appRecord);
}

void AppMgrServiceInner::SubscribeUserEvent()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    std::lock_guard<std::mutex> lock(userEventSubscriberMutex_);
    if (userEventSubscriber_ != nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "don't repeat subscribe user event.");
        return;
    }
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_UNLOCKED);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    subscribeInfo.SetThreadMode(EventFwk::CommonEventSubscribeInfo::COMMON);
    auto callback = [innerServiceWeak = weak_from_this()](
                        int32_t userId, AppExecFwk::AppMgrUserEventSubscriber::UserEvent event) {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "on user event");
        // The common event thread only posts work to the launch service task queue.
        auto task = [innerService, userId, event]() {
            switch (event) {
                case AppExecFwk::AppMgrUserEventSubscriber::UserEvent::USER_UNLOCKED:
                    innerService->StartLaunchServicesOnUserUnlock(userId);
                    break;
                default:
                    break;
            }
        };
        auto launchServiceTaskHandler = innerService->GetLaunchServiceTaskHandler();
        CHECK_POINTER_AND_RETURN_LOG(launchServiceTaskHandler, "on user event, launch service handler");
        launchServiceTaskHandler->SubmitTask(task, "LaunchServiceUserEvent");
    };
    userEventSubscriber_ = std::make_shared<AppExecFwk::AppMgrUserEventSubscriber>(subscribeInfo, callback);
    bool subResult = EventFwk::CommonEventManager::SubscribeCommonEvent(userEventSubscriber_);
    if (!subResult) {
        TAG_LOGE(AAFwkTag::APPMGR, "subscribe user event failed");
        userEventSubscriber_ = nullptr;
    }
}

void AppMgrServiceInner::SubscribeScreenOffEvent()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_SCREEN_OFF);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    subscribeInfo.SetThreadMode(EventFwk::CommonEventSubscribeInfo::COMMON);
    auto callback = [innerServiceWeak = weak_from_this()]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "on screen off");
        std::vector<ExitResidentProcessInfo> exitProcessInfos;
        if (ExitResidentProcessManager::GetInstance().HandleNoRequireBigMemoryOptimization(exitProcessInfos) ==
            ERR_OK && !exitProcessInfos.empty()) {
            std::vector<AppExecFwk::BundleInfo> exitBundleInfos;
            ExitResidentProcessManager::GetInstance().QueryExitBundleInfos(exitProcessInfos, exitBundleInfos);
            innerService->NotifyStartResidentProcess(exitBundleInfos);
            innerService->NotifyStartKeepAliveProcess(exitBundleInfos);
        } else {
            TAG_LOGE(AAFwkTag::APPMGR, "HandleNoRequireBigMemoryOptimization fail");
        }
        auto unSubscribeScreenOffEvent = [innerService]() {
            innerService->UnSubscribeScreenOffEvent();
        };
        ffrt::submit(std::move(unSubscribeScreenOffEvent),
            ffrt::task_attr().timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
    };
    std::lock_guard<std::mutex> lock(screenOffSubscriberMutex_);
    if (screenOffSubscriber_ != nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "don't repeat subscribe screen off event.");
        return;
    }
    screenOffSubscriber_ = std::make_shared<AppExecFwk::AppMgrEventSubscriber>(subscribeInfo, callback);
    bool subResult = EventFwk::CommonEventManager::SubscribeCommonEvent(screenOffSubscriber_);
    if (!subResult) {
        TAG_LOGE(AAFwkTag::APPMGR, "subscribe screen off failed");
    }
}

void AppMgrServiceInner::UnSubscribeScreenOffEvent()
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    std::lock_guard<std::mutex> lock(screenOffSubscriberMutex_);
    bool subResult = EventFwk::CommonEventManager::UnSubscribeCommonEvent(screenOffSubscriber_);
    screenOffSubscriber_ = nullptr;
    TAG_LOGD(AAFwkTag::APPMGR, "Screen off event subscriber unsubscribe result is %{public}d.", subResult);
}

bool AppMgrServiceInner::IsNeedRestartKeepAliveProcess(const std::string &bundleName, int32_t uid)
{
    if (ExitResidentProcessManager::GetInstance().IsKilledForUpgradeWeb(bundleName)) {
        TAG_LOGI(AAFwkTag::APPMGR, "is killed for upgrade web");
        return false;
    }

    if (!AAFwk::AppUtils::GetInstance().IsAllowResidentInExtremeMemory(bundleName) &&
        ExitResidentProcessManager::GetInstance().RecordExitResidentBundleName(bundleName, uid)) {
        TAG_LOGI(AAFwkTag::APPMGR, "memory size insufficient");
        return false;
    }

    if (AAFwk::AppUtils::GetInstance().IsBigMemoryUnrelatedKeepAliveProc(bundleName) &&
        ExitResidentProcessManager::GetInstance().RecordExitResidentBundleNameOnRequireBigMemory(bundleName, uid)) {
        TAG_LOGI(AAFwkTag::APPMGR, "required big memory %{public}s.", bundleName.c_str());
        return false;
    }
    return true;
}

void AppMgrServiceInner::ClearAppRunningDataForKeepAlive(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    ClearResidentProcessAppRunningData(appRecord);
    ClearNonResidentKeepAliveAppRunningData(appRecord);
}

void AppMgrServiceInner::ClearResidentProcessAppRunningData(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    auto userId = GetUserIdByUid(appRecord->GetUid());
    bool isCurentUserId = UserController::GetInstance().IsForegroundUser(userId);
    if (appRecord->IsKeepAliveApp() && (userId == 0 || isCurentUserId) &&
        appRecord->GetBundleName() != SCENE_BOARD_BUNDLE_NAME) {
        if (!IsNeedRestartKeepAliveProcess(appRecord->GetBundleName(), appRecord->GetUid())) {
            return;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "memory size sufficient");
        auto restartProcess = [appRecord, innerService = shared_from_this()]() {
            innerService->RestartResidentProcess(appRecord);
        };
        if (taskHandler_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ null");
            return;
        }
        if (appRecord->CanRestartResidentProc()) {
            taskHandler_->SubmitTask(restartProcess, "RestartResidentProcess");
        } else {
            auto findRestartResidentTask = [appRecord](const std::shared_ptr<AppRunningRecord> &appRunningRecord) {
                return (appRecord != nullptr && appRunningRecord != nullptr &&
                        appRecord->GetBundleName() == appRunningRecord->GetBundleName());
            };
            {
                std::lock_guard guard(restartResidentTaskListMutex_);
                auto findIter = find_if(restartResidentTaskList_.begin(),
                    restartResidentTaskList_.end(),
                    findRestartResidentTask);
                if (findIter != restartResidentTaskList_.end()) {
                    TAG_LOGW(AAFwkTag::APPMGR, "reboot task already registered");
                    return;
                }
                restartResidentTaskList_.emplace_back(appRecord);
            }
            TAG_LOGD(AAFwkTag::APPMGR, "Post restart resident process delay task.");
            taskHandler_->SubmitTaskJust(restartProcess, "RestartResidentProcessDelayTask", RESTART_INTERVAL_TIME);
        }
    }
}

void AppMgrServiceInner::ClearNonResidentKeepAliveAppRunningData(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    auto userId = GetUserIdByUid(appRecord->GetUid());
    // The user is currently active (attached to a display). Multi-foreground-user mode
    // allows several active users at the same time, so there is no single foreground user.
    bool isActiveUser = UserController::GetInstance().IsForegroundUser(userId);
    bool isDefaultInstance = appRecord->GetInstanceKey().empty() || appRecord->GetInstanceKey() == APP_INSTANCE_KEY_0;
    if (appRecord->GetRestartAppFlag() ||
        !(appRecord->IsKeepAliveDkv() || appRecord->IsKeepAliveAppService()) ||
        !isDefaultInstance || appRecord->GetBundleName() == SCENE_BOARD_BUNDLE_NAME) {
        TAG_LOGD(AAFwkTag::APPMGR, "not keep_alive restart, restartAppFlag: %{public}d, isKeepAliveDkv: %{public}d, "
            "isKeepAliveAppService: %{public}d, isDefaultInstance: %{public}d, bundleName: %{public}s",
            appRecord->GetRestartAppFlag(), appRecord->IsKeepAliveDkv(), appRecord->IsKeepAliveAppService(),
            isDefaultInstance, appRecord->GetBundleName().c_str());
        return;
    }
    if (ExitResidentProcessManager::GetInstance().IsKilledForUpgradeWeb(appRecord->GetBundleName())) {
        TAG_LOGI(AAFwkTag::APPMGR, "is killed for upgrade web");
        return;
    }
    auto restartProcess = [appRecord, innerService = shared_from_this()]() {
        TAG_LOGI(AAFwkTag::APPMGR, "restarting keep-alive process.");
        innerService->RestartKeepAliveProcess(appRecord);
    };
    if (taskHandler_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "taskHandler_ null");
        return;
    }
    if (userId == U0_USER_ID || userId == U1_USER_ID || isActiveUser) {
        if (!IsMemorySizeSufficient()) {
            TAG_LOGI(AAFwkTag::APPMGR, "memory size insufficient");
            return;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "submit restart keep-alive process task.");
        taskHandler_->SubmitTask(restartProcess, "RestartKeepAliveProcess");
        return;
    }
    // Keep-alive apps of non-U0/U1 inactive users are not restarted here.
    // Notify through the existing channel to register the uid, so that the process is restarted
    // when the user becomes active again.
    TAG_LOGI(AAFwkTag::APPMGR, "register delayed restart for inactive user keep-alive, userId: %{public}d", userId);
    taskHandler_->SubmitTask(restartProcess, "RegisterBackgroundKeepAliveRestart");
}

int32_t AppMgrServiceInner::NotifyPageShow(const sptr<IRemoteObject> &token, const PageStateData &pageStateData)
{
    if (!JudgeSelfCalledByToken(token, pageStateData)) {
        return ERR_PERMISSION_DENIED;
    }

    const_cast<PageStateData &>(pageStateData).uid = IPCSkeleton::GetCallingUid();
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnPageShow(pageStateData);
    return ERR_OK;
}

int32_t AppMgrServiceInner::NotifyPageHide(const sptr<IRemoteObject> &token, const PageStateData &pageStateData)
{
    if (!JudgeSelfCalledByToken(token, pageStateData)) {
        return ERR_PERMISSION_DENIED;
    }

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnPageHide(pageStateData);
    return ERR_OK;
}

bool AppMgrServiceInner::JudgeSelfCalledByToken(const sptr<IRemoteObject> &token, const PageStateData &pageStateData)
{
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return false;
    }
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "app unexist");
        return false;
    }
    auto callingTokenId = IPCSkeleton::GetCallingTokenID();
    if (appRecord->GetApplicationInfo() == nullptr ||
        ((appRecord->GetApplicationInfo())->accessTokenId) != callingTokenId) {
        TAG_LOGE(AAFwkTag::APPMGR, "is not self");
        return false;
    }
    auto abilityRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (!abilityRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "can't find record");
        return false;
    }
    if (abilityRecord->GetBundleName() != pageStateData.bundleName ||
        abilityRecord->GetModuleName() != pageStateData.moduleName ||
        abilityRecord->GetName() != pageStateData.abilityName) {
        TAG_LOGE(AAFwkTag::APPMGR, "can't map ability");
        return false;
    }
    return true;
}

int32_t AppMgrServiceInner::RegisterAppRunningStatusListener(const sptr<IRemoteObject> &listener)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Call.");
    CHECK_IS_SA_CALL(listener);
    auto appRunningStatusListener = iface_cast<AbilityRuntime::AppRunningStatusListenerInterface>(listener);
    return appRunningStatusModule_->RegisterListener(appRunningStatusListener);
}

int32_t AppMgrServiceInner::UnregisterAppRunningStatusListener(const sptr<IRemoteObject> &listener)
{
    TAG_LOGD(AAFwkTag::APPMGR, "Call.");
    CHECK_IS_SA_CALL(listener);
    auto appRunningStatusListener = iface_cast<AbilityRuntime::AppRunningStatusListenerInterface>(listener);
    return appRunningStatusModule_->UnregisterListener(appRunningStatusListener);
}

#ifdef SUPPORT_CHILD_PROCESS
int32_t AppMgrServiceInner::StartChildProcess(const pid_t callingPid, pid_t &childPid,
    const ChildProcessRequest &request)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR, "callingPid:%{public}d", callingPid);
    auto errCode = StartChildProcessPreCheck(callingPid, request.childProcessType);
    if (errCode != ERR_OK) {
        return errCode;
    }
    if (!CheckCustomProcessName(request.options.customProcessName)) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid custom process name");
        return ERR_INVALID_VALUE;
    }
    auto &srcEntry = request.srcEntry;
    if (callingPid <= 0 || srcEntry.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid callingPid:%{public}d srcEntry:%{private}s", callingPid, srcEntry.c_str());
        return ERR_INVALID_VALUE;
    }
    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(IPCSkeleton::GetCallingUid()))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }
    CHECK_POINTER_AND_RETURN_VALUE(appRunningManager_, ERR_NO_INIT);
    auto appRecord = GetAppRunningRecordByPid(callingPid);
    auto childProcessRecord = ChildProcessRecord::CreateChildProcessRecord(callingPid, request, appRecord);
    if (!childProcessRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "childProcessRecord null");
        return ERR_NULL_OBJECT;
    }
    auto &args = request.args;
    auto &options = request.options;
    childProcessRecord->SetEntryParams(args.entryParams);
    TAG_LOGI(AAFwkTag::APPMGR, "srcEntry:%{private}s, args.entryParams size:%{public}zu,"
        " processName:%{public}s, args.fds size:%{public}zu, options.isolationMode:%{public}d,",
        request.srcEntry.c_str(), args.entryParams.length(), childProcessRecord->GetProcessName().c_str(),
        args.fds.size(), options.isolationMode);
    return StartChildProcessImpl(childProcessRecord, appRecord, childPid, args, options);
}

int32_t AppMgrServiceInner::StartChildProcessPreCheck(pid_t callingPid, int32_t childProcessType)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called.");
    CHECK_POINTER_AND_RETURN_VALUE(appRunningManager_, ERR_NO_INIT);
    auto childHostRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(callingPid);
    if (childHostRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "already in child process.");
        return AAFwk::ERR_ALREADY_IN_CHILD_PROCESS;
    }
    auto hostRecord = GetAppRunningRecordByPid(callingPid);
    CHECK_POINTER_AND_RETURN_VALUE(hostRecord, ERR_NULL_OBJECT);
    if (!AAFwk::AppUtils::GetInstance().IsMultiProcessModel() &&
        !AllowNativeChildProcess(childProcessType, hostRecord->GetAppIdentifier()) &&
        !AllowChildProcessInMultiProcessFeatureApp(hostRecord)) {
        TAG_LOGE(AAFwkTag::APPMGR, "not support child process.");
        return AAFwk::ERR_NOT_SUPPORT_CHILD_PROCESS;
    }
    auto applicationInfo = hostRecord->GetApplicationInfo();
    CHECK_POINTER_AND_RETURN_VALUE(applicationInfo, ERR_NULL_OBJECT);
    bool useMultiFeatureMaxCount = false;
    if (!AAFwk::AppUtils::GetInstance().IsMultiProcessModel() &&
        AllowChildProcessInMultiProcessFeatureApp(hostRecord)) {
        useMultiFeatureMaxCount = true;
    }
    if (appRunningManager_->IsChildProcessReachLimit(applicationInfo->accessTokenId, useMultiFeatureMaxCount)) {
        TAG_LOGE(AAFwkTag::APPMGR, "child process count reach limit.");
        return AAFwk::ERR_CHILD_PROCESS_REACH_LIMIT;
    }
    return ERR_OK;
}

bool AppMgrServiceInner::AllowNativeChildProcess(int32_t childProcessType, const std::string appIdentifier)
{
    bool checkAllowList = childProcessType == CHILD_PROCESS_TYPE_NATIVE_ARGS ||
        childProcessType == CHILD_PROCESS_TYPE_NATIVE;
    return checkAllowList && AAFwk::AppUtils::GetInstance().IsAllowNativeChildProcess(appIdentifier);
}

bool AppMgrServiceInner::AllowChildProcessInMultiProcessFeatureApp(std::shared_ptr<AppRunningRecord> appRecord)
{
    return appQueryHelper_.AllowChildProcessInMultiProcessFeatureApp(appRecord);
}

int32_t AppMgrServiceInner::StartChildProcessImpl(const std::shared_ptr<ChildProcessRecord> childProcessRecord,
    const std::shared_ptr<AppRunningRecord> appRecord, pid_t &childPid, const ChildProcessArgs &args,
    const ChildProcessOptions &options)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, childPid:%{public}d", childPid);
        return ERR_NAME_NOT_FOUND;
    }
    if (!childProcessRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no child process record, childPid:%{public}d", childPid);
        return ERR_NAME_NOT_FOUND;
    }
    bool isNativeFromJs = childProcessRecord->GetChildProcessType() == CHILD_PROCESS_TYPE_NATIVE_ARGS;
    auto spawnClient =  isNativeFromJs ? remoteClientManager_->GetNativeSpawnClient() :
        remoteClientManager_->GetSpawnClient();
    if (!spawnClient) {
        TAG_LOGE(AAFwkTag::APPMGR, "spawnClient null");
        AppMgrEventUtil::SendChildProcessStartFailedEvent(childProcessRecord,
            ProcessStartFailedReason::GET_SPAWN_CLIENT_FAILED, AAFwk::ERR_GET_SPAWN_CLIENT_FAILED);
        return ERR_APPEXECFWK_BAD_APPSPAWN_CLIENT;
    }
    if (!args.CheckFdsSize() || !args.CheckFdsKeyLength()) {
        TAG_LOGE(AAFwkTag::APPMGR, "args fd invalid");
        AppMgrEventUtil::SendChildProcessStartFailedEvent(childProcessRecord,
            ProcessStartFailedReason::CHECK_CHILD_FDS_FAILED, AAFwk::ERR_INVALID_FD);
        return ERR_INVALID_VALUE;
    }

    AppSpawnStartMsg startMsg = appRecord->GetStartMsg();
    startMsg.procName = childProcessRecord->GetProcessName();
    startMsg.childProcessType = childProcessRecord->GetChildProcessType();
    startMsg.fds = args.fds;
    if (options.isolationMode) {
        startMsg.flags |= (1ULL << StartFlags::ISOLATED_SANDBOX_TYPE);
        startMsg.flags |= (1ULL << StartFlags::ISOLATED_NETWORK);
    }
    startMsg.hostProcessUid = appRecord->GetUid();
    pid_t pid = 0;
    int32_t uid = Constants::INVALID_UID;
    if (options.isolationMode && options.isolationUid) {
        int32_t userId = -1;
        int32_t errCode = OsAccountManagerWrapper::GetOsAccountLocalIdFromUid(appRecord->GetUid(), userId);
        if (errCode != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "GetOsAccountLocalIdFromUid failed,errcode=%{public}d", errCode);
            return errCode;
        }
        {
            std::lock_guard<ffrt::mutex> lock(childProcessIsolationUidSetLock_);
            if (!GenerateUid(childProcessIsolationUidSet_, START_ID_FOR_CHILD_PROCESS_ISOLATION, 
                END_ID_FOR_CHILD_PROCESS_ISOLATION, userId, uid, lastChildProcessIsolationIdMap_)) {
                TAG_LOGE(AAFwkTag::APPMGR, "generate uid fail");
                AppMgrEventUtil::SendChildProcessStartFailedEvent(childProcessRecord,
                    ProcessStartFailedReason::GENERATE_RENDER_UID_FAILED, AAFwk::ERR_GENERATE_UID_FAILED);
                return ERR_INVALID_OPERATION;
            }
        }
        startMsg.uid = uid;
        startMsg.gid = uid;
        TAG_LOGI(AAFwkTag::APPMGR, "generate uid and gid: %{public}d", uid);
    }
    {
        std::lock_guard<ffrt::mutex> lock(startChildProcessLock_);
        auto appInfo = appRecord->GetApplicationInfo();
        const auto &preloadSoList = appInfo ? appInfo->nativeChildProcessPreloadSoList :
            std::vector<std::string>();
        std::string nativeLibraryPath;
        if (appInfo) {
            nativeLibraryPath = appInfo->nativeLibraryPath;
        }
        bool subspawnEligible = false;
        if (SubSpawnManager::GetInstance().ShouldUseSubSpawn(
                childProcessRecord->GetChildProcessType(), preloadSoList, nativeLibraryPath,
                options.isolationMode)) {
            subspawnEligible = true;
            startMsg.preloadSoList = preloadSoList;
            if (appInfo) {
                startMsg.appLibPath = GetDefaultAppLibPath(appInfo->nativeLibraryPath);
            }
            startMsg.bundleName = appRecord->GetBundleName();
            if (SubSpawnManager::GetInstance().IsSubSpawnReady(appRecord->GetUid())) {
                pid_t subSpawnChildPid = SubSpawnManager::GetInstance().StartChildViaSubSpawn(
                    appRecord->GetUid(), startMsg, remoteClientManager_->GetSpawnClient());
                if (subSpawnChildPid > 0) {
                    childPid = subSpawnChildPid;
                    childProcessRecord->SetPid(subSpawnChildPid);
                    childProcessRecord->SetUid(startMsg.uid);
                    appRecord->AddChildProcessRecord(subSpawnChildPid, childProcessRecord);
                    SubSpawnManager::GetInstance().OnChildProcessCreated(appRecord->GetUid(), subSpawnChildPid);
                    AppPidFdManager::GetInstance().AddWatcher(subSpawnChildPid, PidFdType::CHILD);
                    DelayedSingleton<AppStateObserverManager>::GetInstance()
                        ->OnChildProcessCreated(childProcessRecord);
                    PostChildProcessAttachTimeoutTask(childProcessRecord);
                    TAG_LOGI(AAFwkTag::APPMGR, "child started via subspawn, pid:%{public}d", subSpawnChildPid);
                    return ERR_OK;
                }
                // The ready subspawn is kept as-is: a fork failure neither tears it
                // down nor re-creates it. Only this child falls back to nativespawn.
                TAG_LOGW(AAFwkTag::APPMGR, "subspawn fork fail, fallback to nativespawn");
            } else {
                // First eligible child without a ready subspawn: start its async
                // creation so later children get the preloaded fast path, and fall
                // back to nativespawn for this child.
                SubSpawnManager::GetInstance().AsyncCreateSubSpawn(
                    appRecord->GetUid(), appRecord->GetBundleName(), startMsg,
                    remoteClientManager_->GetSpawnClient());
                TAG_LOGD(AAFwkTag::APPMGR, "subspawn not ready, fallback to nativespawn");
            }
        }
        ErrCode errCode = spawnClient->StartProcess(startMsg, pid);
        if (FAILED(errCode)) {
            if (options.isolationMode && options.isolationUid) {
                RemoveChildProcessIsolationUid(uid);
            }
            TAG_LOGE(AAFwkTag::APPMGR, "spawn new child process fail, errCode %{public}08x", errCode);
            AppMgrEventUtil::SendChildProcessStartFailedEvent(childProcessRecord,
                ProcessStartFailedReason::APPSPAWN_FAILED, static_cast<int32_t>(errCode));
            return ERR_APPEXECFWK_BAD_APPSPAWN_CLIENT;
        }
        childPid = pid;
        childProcessRecord->SetPid(pid);
        childProcessRecord->SetUid(startMsg.uid);
        appRecord->AddChildProcessRecord(pid, childProcessRecord);
        if (subspawnEligible) {
            // This child passed the subspawn eligibility gates but started via
            // nativespawn: track it so the template is not recycled while it runs.
            SubSpawnManager::GetInstance().OnChildFallbackToNativeSpawn(appRecord->GetUid(), pid);
        }
    }
    AppPidFdManager::GetInstance().AddWatcher(pid, PidFdType::CHILD);
    TAG_LOGI(AAFwkTag::APPMGR, "start childProcess success,pid:%{public}d,hostPid:%{public}d,uid:%{public}d,"
        "processName:%{public}s", pid, childProcessRecord->GetHostPid(), startMsg.uid,
        childProcessRecord->GetProcessName().c_str());
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnChildProcessCreated(childProcessRecord);
    PostChildProcessAttachTimeoutTask(childProcessRecord);
    return ERR_OK;
}

void AppMgrServiceInner::PostChildProcessAttachTimeoutTask(std::shared_ptr<ChildProcessRecord> childRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(childRecord, "childRecord is null");
    auto appRecord = childRecord->GetHostRecord();
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    if (appRecord->ShouldSkipTimeout()) {
        TAG_LOGD(AAFwkTag::APPMGR, "Debug mode, skip child process attach timeout check");
        return;
    }
    auto pid = childRecord->GetPid();
    if (pid <= 0) {
        return;
    }

    CHECK_POINTER_AND_RETURN_LOG(eventHandler_, "eventHandler_ is null");
    auto timeout = GetLoadTimeout(0);
    TAG_LOGD(AAFwkTag::APPMGR, "PostChildProcessAttachTimeoutTask, timeout:%{public}d, pid:%{public}d", timeout, pid);
    childRecord->SetAttachTimeoutStartTime(std::chrono::system_clock::now());
    eventHandler_->SendEvent(AAFwk::EventWrap(AMSEventHandler::CHILD_PROCESS_ATTACH_TIMEOUT_MSG, pid), timeout, false);
}

void AppMgrServiceInner::HandleChildProcessAttachTimeout(int64_t pid)
{
    TAG_LOGW(AAFwkTag::APPMGR, "Child process attach timeout, pid: %{public}" PRId64 "", pid);
    CHECK_POINTER_AND_RETURN_LOG(appRunningManager_, "appRunningManager_ is null");
    auto appRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    auto childRecord = appRecord->GetChildProcessRecordByPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(childRecord, "childRecord is null");
    AppMgrEventUtil::SendChildProcessStartFailedEvent(childRecord,
        ProcessStartFailedReason::ATTACH_TIMEOUT, ATTACH_TIMEOUT_SUB_REASON_TIMEOUT);
}

int32_t AppMgrServiceInner::GetChildProcessInfoForSelf(ChildProcessInfo &info)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    auto callingPid = IPCSkeleton::GetCallingPid();
    if (appRunningManager_->GetAppRunningRecordByPid(callingPid)) {
        TAG_LOGD(AAFwkTag::APPMGR, "record of callingPid is not child record.");
        return ERR_NAME_NOT_FOUND;
    }
    std::lock_guard<ffrt::mutex> lock(startChildProcessLock_);
    auto appRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(callingPid);
    if (!appRecord) {
        TAG_LOGW(AAFwkTag::APPMGR, "no appRecord, childPid:%{public}d", callingPid);
        return ERR_NAME_NOT_FOUND;
    }
    auto childRecordMap = appRecord->GetChildProcessRecordMap();
    auto iter = childRecordMap.find(callingPid);
    if (iter != childRecordMap.end()) {
        auto childProcessRecord = iter->second;
        return GetChildProcessInfoEx(childProcessRecord, appRecord, info);
    }
    return ERR_NAME_NOT_FOUND;
}

int32_t AppMgrServiceInner::GetChildProcessInfoEx(const std::shared_ptr<ChildProcessRecord> childProcessRecord,
    const std::shared_ptr<AppRunningRecord> appRecord, ChildProcessInfo &info)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    int32_t errCode = GetChildProcessInfo(childProcessRecord, appRecord, info);
    if (errCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetChildProcessInfo failed, error: %{public}d", errCode);
        return errCode;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleMgrHelper null");
        return ERR_NO_INIT;
    }
    int32_t userId = -1;
    errCode = OsAccountManagerWrapper::GetOsAccountLocalIdFromUid(appRecord->GetUid(), userId);
    if (errCode != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetOsAccountLocalIdFromUid failed,errcode=%{public}d", errCode);
        return errCode;
    }
    int32_t appIndex = appRecord->GetAppIndex();
    BundleInfo bundleInfo;
    int32_t bundleMgrResult = ERR_OK;
    if (AbilityRuntime::GlobalConstant::IsDlpIndex(appIndex)) {
        bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetSandboxBundleInfo(appRecord->GetBundleName(),
            appIndex, userId, bundleInfo));
    } else {
        bundleMgrResult = IN_PROCESS_CALL(bundleMgrHelper->GetCloneBundleInfo(appRecord->GetBundleName(),
            BUNDLE_INFO_FLAG_WITH_HAP_APP_METADATA, appIndex, bundleInfo, userId));
    }
    if (bundleMgrResult != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "Get bundle info fail");
        return ERR_INVALID_VALUE;
    }
    info.bundleInfo = std::make_shared<BundleInfo>(bundleInfo);
    if (childProcessRecord->GetChildProcessType() != CHILD_PROCESS_TYPE_NATIVE &&
        childProcessRecord->GetChildProcessType() != CHILD_PROCESS_TYPE_NATIVE_ARGS) {
        if (IN_PROCESS_CALL(bundleMgrHelper->GetBaseSharedBundleInfos(appRecord->GetBundleName(), info.hspList,
            AppExecFwk::GetDependentBundleInfoFlag::GET_ALL_DEPENDENT_BUNDLE_INFO) != ERR_OK)) {
                TAG_LOGE(AAFwkTag::APPMGR, "GetBaseSharedBundleInfos fail");
            return ERR_INVALID_VALUE;
        }
    }
    info.childProcessType = childProcessRecord->GetChildProcessType();
    info.srcEntry = childProcessRecord->GetSrcEntry();
    info.entryFunc = childProcessRecord->GetEntryFunc();
    info.entryParams = childProcessRecord->GetEntryParams();
    info.isStaticChildProcess = childProcessRecord->IsStatic();
    info.jitEnabled = appRecord->IsJITEnabled();
    info.isStartWithDebug = childProcessRecord->isStartWithDebug();
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (applicationInfo) {
        TAG_LOGD(AAFwkTag::APPMGR, "applicationInfo is exist, debug:%{public}d", applicationInfo->debug);
        info.isDebugApp = applicationInfo->debug;
    }
    info.isStartWithNative = appRecord->isNativeStart();
    return ERR_OK;
}

int32_t AppMgrServiceInner::GetChildProcessInfo(const std::shared_ptr<ChildProcessRecord> childProcessRecord,
    const std::shared_ptr<AppRunningRecord> appRecord, ChildProcessInfo &info)
{
    return appQueryHelper_.GetChildProcessInfo(childProcessRecord, appRecord, info);
}

void AppMgrServiceInner::AttachChildProcess(const pid_t pid, const sptr<IChildScheduler> &childScheduler)
{
    TAG_LOGI(AAFwkTag::APPMGR, "attachChildProcess pid:%{public}d", pid);
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid child process pid:%{public}d", pid);
        return;
    }
    if (eventHandler_) {
        eventHandler_->RemoveEvent(AMSEventHandler::CHILD_PROCESS_ATTACH_TIMEOUT_MSG, pid);
    }
    if (!childScheduler) {
        TAG_LOGE(AAFwkTag::APPMGR, "childScheduler null");
        return;
    }
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return;
    }
    auto appRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, pid:%{public}d", pid);
        return;
    }
    auto childRecord = appRecord->GetChildProcessRecordByPid(pid);
    if (!childRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no child process record, pid:%{public}d", pid);
        return;
    }
    CheckChildProcessAttachTimeout(childRecord);

    // Process death is now monitored by AppPidFdManager (pidfd), so the binder
    // AppDeathRecipient is no longer registered here. SetScheduler is still
    // needed to send commands (ScheduleLoadChild / ScheduleRunNativeProc).
    childRecord->SetScheduler(childScheduler);

    if (childRecord->GetChildProcessType() != CHILD_PROCESS_TYPE_NATIVE) {
        childScheduler->ScheduleLoadChild();
    } else {
        childScheduler->ScheduleRunNativeProc(childRecord->GetMainProcessCallback());
        childRecord->ClearMainProcessCallback();
    }
}

void AppMgrServiceInner::CheckChildProcessAttachTimeout(std::shared_ptr<ChildProcessRecord> childRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(childRecord, "childRecord is null");
    auto pid = childRecord->GetPid();
    TAG_LOGD(AAFwkTag::APPMGR, "CheckChildProcessAttachTimeout, pid: %{public}d", pid);

    auto startTime = childRecord->GetAttachTimeoutStartTime();
    if (startTime.time_since_epoch().count() == 0) {
        return;
    }
    auto now = std::chrono::system_clock::now();
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
    auto timeoutMs = GetLoadTimeout(0);
    if (elapsedMs <= timeoutMs) {
        return;
    }

    TAG_LOGI(AAFwkTag::APPMGR,"Child process attached after timeout, pid: %{public}d, elapsed: %{public}lld ms",
        pid, elapsedMs);
    AppMgrEventUtil::SendChildProcessStartFailedEvent(childRecord,
        ProcessStartFailedReason::ATTACH_TIMEOUT, elapsedMs);
}

void AppMgrServiceInner::RemoveChildProcessIsolationUid(int32_t uid)
{
    std::lock_guard<ffrt::mutex> lock(childProcessIsolationUidSetLock_);
    TAG_LOGD(AAFwkTag::APPMGR, "erase %{public}d", uid);
    childProcessIsolationUidSet_.erase(uid);
}

void AppMgrServiceInner::OnChildProcessDied(std::shared_ptr<ChildProcessRecord> childProcessRecord)
{
    if (childProcessRecord) {
        RemoveChildProcessIsolationUid(childProcessRecord->GetUid());
        childProcessRecord->SetState(AppProcessState::APP_STATE_TERMINATED);
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnChildProcessDied(childProcessRecord);
        auto hostRecord = childProcessRecord->GetHostRecord();
        if (hostRecord) {
            SubSpawnManager::GetInstance().OnChildProcessExited(hostRecord->GetUid(),
                childProcessRecord->GetPid());
        } else {
            TAG_LOGD(AAFwkTag::APPMGR,
                "host record gone, skip subspawn child count update, childPid:%{public}d",
                childProcessRecord->GetPid());
        }
    }
}

void AppMgrServiceInner::OnChildProcessExited(pid_t pid)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is null");
        return;
    }
    auto childRecord = appRunningManager_->OnChildProcessExitedByPid(pid);
    OnChildProcessDied(childRecord);
}

void AppMgrServiceInner::KillChildProcess(const std::shared_ptr<AppRunningRecord> &appRecord) {
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    auto childRecordMap = appRecord->GetChildProcessRecordMap();
    if (childRecordMap.empty()) {
        return;
    }
    for (auto iter : childRecordMap) {
        auto childRecord = iter.second;
        if (!childRecord) {
            continue;
        }
        auto childPid = childRecord->GetPid();
        if (childPid > 0) {
            TAG_LOGI(AAFwkTag::APPMGR, "kill child process, childPid:%{public}d, childUid:%{public}d",
                childPid, childRecord->GetUid());
            KillProcessByPid(childPid, "KillChildProcess");
            OnChildProcessDied(childRecord);
        }
    }
}

void AppMgrServiceInner::ExitChildProcessSafelyByChildPid(const pid_t pid)
{
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid <= 0");
        return;
    }
    auto appRecord = appRunningManager_->GetAppRunningRecordByChildProcessPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no apprecord, pid:%{public}d", pid);
        return;
    }
    auto childRecord = appRecord->GetChildProcessRecordByPid(pid);
    if (!childRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no child process record, pid:%{public}d", pid);
        return;
    }
    childRecord->ScheduleExitProcessSafely();
    int64_t startTime = SystemTimeMillisecond();
    std::list<pid_t> pids;
    pids.push_back(pid);
    if (WaitForRemoteProcessExit(pids, startTime)) {
        appRunningManager_->HandleChildRelation(childRecord, appRecord);
        TAG_LOGI(AAFwkTag::APPMGR, "remote child process exited, pid:%{public}d", pid);
        appRecord->RemoveChildProcessRecord(childRecord);
        OnChildProcessDied(childRecord);
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "kill child process, childPid:%{public}d, childUid:%{public}d",
        pid, childRecord->GetUid());
    int32_t result = KillProcessByPid(pid, "ExitChildProcessSafelyByChildPid");
    if (result < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "kill killChildProcessByPid fail");
        return;
    }
}

void AppMgrServiceInner::KillAttachedChildProcess(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    auto parentAppRecord = appRecord->GetParentAppRecord();
    if (parentAppRecord) {
        parentAppRecord->RemoveChildAppRecord(appRecord->GetPid());
    }
    std::vector<pid_t> pids;
    std::queue<std::shared_ptr<AppRunningRecord>> queue;
    queue.push(appRecord);
    while (!queue.empty()) {
        auto front = queue.front();
        queue.pop();
        if (front == nullptr) {
            continue;
        }
        auto childAppRecordMap = front->GetChildAppRecordMap();
        for (const auto& [pid, weakChildAppRecord] : childAppRecordMap) {
            auto childRecord = weakChildAppRecord.lock();
            if (childRecord) {
                queue.push(childRecord);
                pids.push_back(pid);
            }
        }
        front->ClearChildAppRecordMap();
    }
    for (const auto& pid : pids) {
        KillProcessByPid(pid, "KillAttachedChildProcess");
    }
}
#endif // SUPPORT_CHILD_PROCESS

int AppMgrServiceInner::DumpIpcAllStart(std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_START_STAT, strlen(MSG_DUMP_IPC_START_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcAllStart(result);
}

int AppMgrServiceInner::DumpIpcAllStop(std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_STOP_STAT, strlen(MSG_DUMP_IPC_STOP_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcAllStop(result);
}

int AppMgrServiceInner::DumpIpcAllStat(std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_STAT, strlen(MSG_DUMP_IPC_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcAllStat(result);
}

int AppMgrServiceInner::DumpIpcStart(const int32_t pid, std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_START_STAT, strlen(MSG_DUMP_IPC_START_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcStart(pid, result);
}

int AppMgrServiceInner::DumpIpcStop(const int32_t pid, std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_STOP_STAT, strlen(MSG_DUMP_IPC_STOP_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcStop(pid, result);
}

int AppMgrServiceInner::DumpIpcStat(const int32_t pid, std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_IPC_STAT, strlen(MSG_DUMP_IPC_STAT))
            .append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpIpcStat(pid, result);
}

int AppMgrServiceInner::DumpFfrt(const std::vector<int32_t>& pids, std::string& result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpFfrt(pids, result);
}

int32_t AppMgrServiceInner::DumpArkWeb(const std::vector<int32_t> &pids, const std::string &customArgs,
    std::string &result)
{
    TAG_LOGD(AAFwkTag::APPMGR, "DumpArkWeb called");
    if (!appRunningManager_) {
        result.append(MSG_DUMP_FAIL, strlen(MSG_DUMP_FAIL))
            .append(MSG_DUMP_FAIL_REASON_INTERNAL, strlen(MSG_DUMP_FAIL_REASON_INTERNAL));
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return DumpErrorCode::ERR_INTERNAL_ERROR;
    }
    return appRunningManager_->DumpArkWeb(pids, customArgs, result);
}

void AppMgrServiceInner::NotifyAppRunningStatusEvent(
    const std::string &bundle, int32_t uid, AbilityRuntime::RunningStatus runningStatus)
{
    if (appRunningStatusModule_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "get running status module object null");
        return;
    }
    appRunningStatusModule_->NotifyAppRunningStatusEvent(bundle, uid, runningStatus);
}

void AppMgrServiceInner::SendAppLaunchEvent(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }
    AAFwk::EventInfo eventInfo;
    auto applicationInfo = appRecord->GetApplicationInfo();
    if (!applicationInfo) {
        TAG_LOGE(AAFwkTag::APPMGR, "appInfo null");
    } else {
        eventInfo.bundleName = applicationInfo->name;
        eventInfo.versionName = applicationInfo->versionName;
        eventInfo.versionCode = applicationInfo->versionCode;
    }
    if (appRecord->GetPriorityObject() != nullptr) {
        eventInfo.pid = appRecord->GetPid();
    }
    eventInfo.processName = appRecord->GetProcessName();
    int32_t callerPid = appRecord->GetCallerPid() == -1 ?
        IPCSkeleton::GetCallingPid() : appRecord->GetCallerPid();
    auto callerRecord = GetAppRunningRecordByPid(callerPid);
    if (callerRecord != nullptr) {
        eventInfo.callerBundleName = callerRecord->GetBundleName();
        eventInfo.callerUid = callerRecord->GetUid();
        eventInfo.callerState = static_cast<int32_t>(callerRecord->GetState());
        auto callerApplicationInfo = callerRecord->GetApplicationInfo();
        if (callerApplicationInfo != nullptr) {
            eventInfo.callerVersionName = callerApplicationInfo->versionName;
            eventInfo.callerVersionCode = callerApplicationInfo->versionCode;
        }
    }
    AAFwk::EventReport::SendAppLaunchEvent(AAFwk::EventName::APP_LAUNCH, eventInfo);
}

bool AppMgrServiceInner::IsFinalAppProcessByBundleName(const std::string &bundleName)
{
    return appQueryHelper_.IsFinalAppProcessByBundleName(bundleName);
}

bool AppMgrServiceInner::IsHyperSnapInitializing()
{
    return appQueryHelper_.IsHyperSnapInitializing();
}

void AppMgrServiceInner::ParseServiceExtMultiProcessWhiteList()
{
    auto serviceExtMultiProcessWhiteList =
        OHOS::system::GetParameter(SERVICE_EXT_MULTI_PROCESS_WHITE_LIST, "");
    if (serviceExtMultiProcessWhiteList.empty()) {
        TAG_LOGW(AAFwkTag::APPMGR, "no multi process white list");
        return;
    }
    SplitStr(serviceExtMultiProcessWhiteList, ";", serviceExtensionWhiteList_);
}

void AppMgrServiceInner::ClearProcessByToken(sptr<IRemoteObject> token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (token == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "token null");
        return;
    }

    std::shared_ptr<AppRunningRecord> appRecord = nullptr;
    {
        std::lock_guard lock(exceptionLock_);
        appRecord = GetAppRunningRecordByAbilityToken(token);
        if (appRecord == nullptr) {
            TAG_LOGI(AAFwkTag::APPMGR, "null appRecord");
            return;
        }
        appRecord->SetApplicationClient(nullptr);
        auto recordId = appRecord->GetRecordId();
        if (appRunningManager_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
            return;
        }
        appRunningManager_->RemoveAppRunningRecordById(recordId);
    }
    ClearData(appRecord);
}

void AppMgrServiceInner::ClearData(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "null appRecord");
        return;
    }
    ClearAppRunningData(appRecord);
    if (!GetAppRunningStateByBundleName(appRecord->GetBundleName())) {
        RemoveRunningSharedBundleList(appRecord->GetBundleName());
    }
}

int32_t AppMgrServiceInner::RegisterRenderStateObserver(const sptr<IRenderStateObserver> &observer)
{
    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }
    return DelayedSingleton<RenderStateObserverManager>::GetInstance()->RegisterRenderStateObserver(observer);
}

int32_t AppMgrServiceInner::UnregisterRenderStateObserver(const sptr<IRenderStateObserver> &observer)
{
    if (observer == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "observer null");
        return ERR_INVALID_VALUE;
    }
    return DelayedSingleton<RenderStateObserverManager>::GetInstance()->UnregisterRenderStateObserver(observer);
}

void AppMgrServiceInner::SetAppAssertionPauseState(bool flag)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (!system::GetBoolParameter(PRODUCT_ASSERT_FAULT_DIALOG_ENABLED, false)) {
        TAG_LOGE(AAFwkTag::APPMGR, "product of assert fault dialog not enabled");
        return;
    }
    if (!system::GetBoolParameter(DEVELOPER_MODE_STATE, false)) {
        TAG_LOGE(AAFwkTag::APPMGR, "developer mode false");
        return;
    }

    auto callerPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(callerPid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord pid: %{public}d", callerPid);
        return;
    }
    appRecord->SetAssertionPauseFlag(flag);
    auto isDebugStart = appRecord->IsDebugApp() || appRecord->IsAttachDebug();
    if (!isDebugStart) {
        std::vector<AppDebugInfo> debugInfos;
        debugInfos.emplace_back(MakeAppDebugInfo(appRecord, flag));
        flag ? appDebugManager_->StartDebug(debugInfos) : appDebugManager_->StopDebug(debugInfos);
    }

    NotifyAbilitiesAssertDebugChange(appRecord, flag);
}

int32_t AppMgrServiceInner::UpdateRenderState(pid_t renderPid, int32_t state)
{
    int32_t hostPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(hostPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, hostPid:%{public}d", hostPid);
        return ERR_INVALID_VALUE;
    }

    auto renderRecord = appRecord->GetRenderRecordByPid(renderPid);
    if (renderRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "renderPid:%{pubclic}d unexist", renderPid);
        return ERR_INVALID_VALUE;
    }
    renderRecord->SetState(state);
    return DelayedSingleton<RenderStateObserverManager>::GetInstance()->OnRenderStateChanged(
        renderRecord, state);
}

int32_t AppMgrServiceInner::SignRestartAppFlag(int32_t uid, const std::string &instanceKey)
{
    TAG_LOGD(AAFwkTag::APPMGR, "call.");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    return appRunningManager_->SignRestartAppFlag(uid, instanceKey);
}

int32_t AppMgrServiceInner::SignRestartProcess(int32_t pid)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    return appRunningManager_->SignRestartProcess(pid);
}

int32_t AppMgrServiceInner::GetAppRunningUniqueIdByPid(pid_t pid, std::string &appRunningUniqueId)
{
    return appQueryHelper_.GetAppRunningUniqueIdByPid(pid, appRunningUniqueId);
}

bool AppMgrServiceInner::NotifyMemMgrPriorityChanged(const std::shared_ptr<AppRunningRecord> appRecord)
{
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return false;
    }
    auto priorityObject = appRecord->GetPriorityObject();
    if (!priorityObject) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityObject null");
        return false;
    }
    int32_t pid = priorityObject->GetPid();
    int32_t uid = appRecord->GetUid();
    TAG_LOGI(AAFwkTag::APPMGR, "pid:%{public}d, uid:%{public}d", pid, uid);

    Memory::MemMgrProcessStateInfo info;
    info.pid_ = pid;
    info.uid_ = uid;
    info.reason_ = Memory::ProcPriorityUpdateReason::START_ABILITY;
    int32_t result = ERR_OK;
    {
        HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
        result = Memory::MemMgrClient::GetInstance().NotifyProcessStateChangedAsync(info);
    }
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "notifyPriorityChangedSync error, result:%{public}d", result);
        return false;
    }
    return true;
}

bool AppMgrServiceInner::CheckProcessAvailable(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (!appRecord) {
        return true;
    }
    auto priorityObject = appRecord->GetPriorityObject();
    if (!priorityObject) {
        return true;
    }
    int32_t pid = priorityObject->GetPid();
    if (pid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid not ready, skip check, pid:%{public}d", pid);
        return true;
    }

    sptr<AppExecFwk::ProcessStateCallback> callback = sptr<AppExecFwk::ProcessStateCallback>::MakeSptr();
    if (callback == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "callback is null, skip check, pid:%{public}d", pid);
        return true;
    }
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR, "QueryProcessStateWithCallback begin, pid:%{public}d, timeout:%{public}d",
        pid, PROCESS_AVAILABLE_QUERY_TIMEOUT_MS);
    int32_t result = Memory::MemMgrClient::GetInstance().QueryProcessStateWithCallback(
        pid, callback, PROCESS_AVAILABLE_QUERY_TIMEOUT_MS);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "QueryProcessStateWithCallback failed, result:%{public}d, pid:%{public}d",
            result, pid);
        return true;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "QueryProcessStateWithCallback sent, pid:%{public}d", pid);
    return true;
}

int32_t AppMgrServiceInner::GetAllUIExtensionRootHostPid(pid_t pid, std::vector<pid_t> &hostPids)
{
    return appQueryHelper_.GetAllUIExtensionRootHostPid(pid, hostPids);
}

int32_t AppMgrServiceInner::GetAllUIExtensionProviderPid(pid_t hostPid, std::vector<pid_t> &providerPids)
{
    return appQueryHelper_.GetAllUIExtensionProviderPid(hostPid, providerPids);
}

int32_t AppMgrServiceInner::NotifyMemorySizeStateChanged(int32_t memorySizeState)
{
    TAG_LOGI(AAFwkTag::APPMGR, "memorySizeState: %{public}d", memorySizeState);
    bool isMemmgrCall = AAFwk::PermissionVerification::GetInstance()->CheckSpecificSystemAbilityAccessPermission(
        MEMMGR_PROC_NAME);
    if (!isMemmgrCall) {
        TAG_LOGE(AAFwkTag::APPMGR, "callerToken not %{public}s", MEMMGR_PROC_NAME);
        return ERR_PERMISSION_DENIED;
    }
    int32_t ret = ERR_OK;
    std::vector<ExitResidentProcessInfo> exitProcessInfos;
    switch (memorySizeState) {
        case MemoryState::LOW_MEMORY:
            ret = ExitResidentProcessManager::GetInstance().HandleMemorySizeInSufficent();
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "handleMemorySizeInSufficent fail, ret: %{public}d", ret);
            }
            break;
        case MemoryState::REQUIRE_BIG_MEMORY:
            SubscribeScreenOffEvent();
            ret = ExitResidentProcessManager::GetInstance().HandleRequireBigMemoryOptimization();
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "HandleRequireBigMemoryOptimization fail, ret: %{public}d", ret);
            }
            break;
        case MemoryState::MEMORY_RECOVERY:
            ret = ExitResidentProcessManager::GetInstance().HandleMemorySizeSufficient(exitProcessInfos);
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "HandleMemorySizeSufficient fail, ret: %{public}d", ret);
            }
            ret = RestartExitKeepAliveProcess(exitProcessInfos);
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "RestartExitKeepAliveProcess fail");
            }
            break;
        case MemoryState::NO_REQUIRE_BIG_MEMORY:
            ret = ExitResidentProcessManager::GetInstance().HandleNoRequireBigMemoryOptimization(exitProcessInfos);
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "HandleNoRequireBigMemoryOptimization fail, ret: %{public}d", ret);
            }
            ret = RestartExitKeepAliveProcess(exitProcessInfos);
            if (ret != ERR_OK) {
                TAG_LOGE(AAFwkTag::APPMGR, "RestartExitKeepAliveProcess fail");
            }
            break;
        default:
            TAG_LOGE(AAFwkTag::APPMGR, "NotifyMemory failed, memorySizeState is %{public}d.", memorySizeState);
    }
    return ret;
}

int32_t AppMgrServiceInner::RestartExitKeepAliveProcess(const std::vector<ExitResidentProcessInfo> &exitProcessInfos)
{
    auto StartExitKeepAliveProcessTask = [exitProcessInfos, innerServiceWeak = weak_from_this()]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
        std::vector<AppExecFwk::BundleInfo> exitBundleInfos;
        ExitResidentProcessManager::GetInstance().QueryExitBundleInfos(exitProcessInfos, exitBundleInfos);

        innerService->NotifyStartResidentProcess(exitBundleInfos);
        innerService->NotifyStartKeepAliveProcess(exitBundleInfos);
    };
    CHECK_POINTER_AND_RETURN_VALUE(taskHandler_, ERR_NO_INIT);
    AAFwk::TaskHandlerWrap::GetFfrtHandler()->SubmitTask(StartExitKeepAliveProcessTask, "startexitkeepaliveprocess");
    return ERR_OK;
}

bool AppMgrServiceInner::IsMemorySizeSufficient()
{
    return appQueryHelper_.IsMemorySizeSufficient();
}

bool AppMgrServiceInner::IsNoRequireBigMemory()
{
    return appQueryHelper_.IsNoRequireBigMemory();
}

void AppMgrServiceInner::NotifyAppPreCache(int32_t pid, int32_t userId)
{
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->NotifyAppPreCache(pid, userId);
        }
    }
}

void AppMgrServiceInner::NotifyStartResidentProcess(std::vector<AppExecFwk::BundleInfo> &bundleInfos)
{
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->NotifyStartResidentProcess(bundleInfos);
        }
    }
}

void AppMgrServiceInner::NotifyStartKeepAliveProcess(std::vector<AppExecFwk::BundleInfo> &bundleInfos, pid_t diedPid)
{
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->NotifyStartKeepAliveProcess(bundleInfos, diedPid);
        }
    }
}

void AppMgrServiceInner::SetKeepAliveEnableState(const std::string &bundleName, bool enable, int32_t uid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundle name empty");
        return;
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager error");
        return;
    }

    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return;
    }

    for (const auto &item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto &appRecord = item.second;
        if (appRecord != nullptr && appRecord->GetBundleName() == bundleName &&
            (uid == 0 || appRecord->GetUid() == uid)) {
            TAG_LOGD(AAFwkTag::APPMGR, "%{public}s update state: %{public}d",
                bundleName.c_str(), static_cast<int32_t>(enable));
            SetKeepAliveEnableStateAndNotify(appRecord, enable);
        }
    }
}

void AppMgrServiceInner::SetKeepAliveEnableStateAndNotify(
    const std::shared_ptr<AppRunningRecord>& appRecord, bool enable)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "SetKeepAliveEnableStateAndNotify appRecord is nullptr");
        return;
    }
    auto beforState = GetKeepAliveState(appRecord);
    appRecord->SetKeepAliveEnableState(enable);
    auto afterState = GetKeepAliveState(appRecord);
    if (beforState != afterState) {
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnKeepAliveStateChanged(appRecord);
    }
}

void AppMgrServiceInner::SetKeepAliveDkv(const std::string &bundleName, bool enable, int32_t uid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundle name empty");
        return;
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager error");
        return;
    }

    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "not foundation call");
        return;
    }

    for (const auto &item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto &appRecord = item.second;
        if (appRecord != nullptr && appRecord->GetBundleName() == bundleName &&
            (uid == 0 || appRecord->GetUid() == uid) && appRecord->IsMainElementRunning()) {
            TAG_LOGD(AAFwkTag::APPMGR, "%{public}s update state: %{public}d",
                bundleName.c_str(), static_cast<int32_t>(enable));
                appRecord->SetKeepAliveDkv(enable);
        }
    }
}

void AppMgrServiceInner::SetKeepAliveAppService(const std::string& bundleName, bool enable, int32_t uid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "SetKeepAliveAppService called");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "SetKeepAliveAppService bundle name empty");
        return;
    }

    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "SetKeepAliveAppService running manager error");
        return;
    }

    auto callerUid = IPCSkeleton::GetCallingUid();
    if (callerUid != FOUNDATION_UID) {
        TAG_LOGE(AAFwkTag::APPMGR, "SetKeepAliveAppService not foundation call");
        return;
    }

    for (const auto& item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto& appRecord = item.second;
        if (appRecord != nullptr && appRecord->GetBundleName() == bundleName &&
            appRecord->GetUid() == uid) {
            TAG_LOGD(AAFwkTag::APPMGR, "%{public}s update app service keep alive state: %{public}d", bundleName.c_str(),
                static_cast<int32_t>(enable));
            SetKeepAliveAppServiceAndNotify(appRecord, enable);
        }
    }
}

void AppMgrServiceInner::SetKeepAliveAppServiceAndNotify(
    const std::shared_ptr<AppRunningRecord>& appRecord, bool enable)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "SetKeepAliveAppServiceAndNotify appRecord is nullptr");
        return;
    }
    auto beforState = GetKeepAliveState(appRecord);
    appRecord->SetKeepAliveAppService(enable);
    auto afterState = GetKeepAliveState(appRecord);
    if (beforState != afterState) {
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnKeepAliveStateChanged(appRecord);
    }
}

bool AppMgrServiceInner::GetKeepAliveState(const std::shared_ptr<AppRunningRecord> &appRecord)
{
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord is nullptr");
        return false;
    }
    return appRecord->IsKeepAliveApp() || appRecord->IsKeepAliveAppService();
}

int32_t AppMgrServiceInner::SetSupportedProcessCacheSelf(bool isSupport)
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }

    auto callerPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(callerPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, callerPid:%{public}d", callerPid);
        return ERR_INVALID_VALUE;
    }

    if (!DelayedSingleton<CacheProcessManager>::GetInstance()->QueryEnableProcessCache()) {
        TAG_LOGE(AAFwkTag::APPMGR, "process cache feature is disabled.");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    appRecord->SetSupportedProcessCache(isSupport);
    return ERR_OK;
}

int32_t AppMgrServiceInner::IsProcessCacheSupported(int32_t pid, bool &isSupported)
{
    return appQueryHelper_.IsProcessCacheSupported(pid, isSupported);
}

int32_t AppMgrServiceInner::IsChildProcessSupported(bool isNative, bool &isSupported)
{
    return appQueryHelper_.IsChildProcessSupported(isNative, isSupported);
}

int32_t AppMgrServiceInner::SetProcessCacheEnable(int32_t pid, bool enable)
{
    TAG_LOGI(AAFwkTag::APPMGR, "set enable process cache, pid:%{public}d, enable:%{public}d", pid, enable);
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is nullptr");
        return AAFwk::ERR_NULL_APP_RUNNING_MANAGER;
    }

    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no such appRecord, pid:%{public}d", pid);
        return AAFwk::ERR_NO_APP_RECORD;
    }

    if (!DelayedSingleton<CacheProcessManager>::GetInstance()->QueryEnableProcessCache()) {
        TAG_LOGE(AAFwkTag::APPMGR, "process cache feature disabled");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }

    appRecord->SetEnableProcessCache(enable);
    return ERR_OK;
}

int32_t AppMgrServiceInner::SetSupportedProcessCache(int32_t pid, bool isSupport)
{
    TAG_LOGI(AAFwkTag::APPMGR, "called");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is nullptr");
        return ERR_NO_INIT;
    }

    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no such appRecord, pid:%{public}d", pid);
        return ERR_INVALID_VALUE;
    }

    if (!DelayedSingleton<CacheProcessManager>::GetInstance()->QueryEnableProcessCache()) {
        TAG_LOGE(AAFwkTag::APPMGR, "process cache feature disabled");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    appRecord->SetEnableProcessCache(isSupport);
    return ERR_OK;
}

int32_t AppMgrServiceInner::LockProcessCache(int32_t pid, bool isLock)
{
    TAG_LOGI(AAFwkTag::APPMGR, "lock process cache, pid:%{public}d, isLock:%{public}d", pid, isLock);
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is nullptr");
        return ERR_NO_INIT;
    }

    auto appRecord = GetAppRunningRecordByPid(pid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no such appRecord, pid:%{public}d", pid);
        return ERR_INVALID_VALUE;
    }

    if (!DelayedSingleton<CacheProcessManager>::GetInstance()->QueryEnableProcessCache()) {
        TAG_LOGE(AAFwkTag::APPMGR, "process cache feature disabled");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    appRecord->SetProcessCacheLocked(isLock);
    return ERR_OK;
}

bool AppMgrServiceInner::IsAppProcessesAllCached(const std::string &bundleName, int32_t uid,
                                                 const std::set<std::shared_ptr<AppRunningRecord>> &cachedSet)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return false;
    }
    return appRunningManager_->IsAppProcessesAllCached(bundleName, uid, cachedSet);
}

int32_t AppMgrServiceInner::CheckCallingIsUserTestModeInner(const pid_t pid, bool &isUserTest)
{
    return appQueryHelper_.CheckCallingIsUserTestModeInner(pid, isUserTest);
}

bool AppMgrServiceInner::IsSceneBoardCall() {
    if (!AAFwk::PermissionVerification::GetInstance()->IsSystemAppCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not system app call");
        return false;
    }
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "remoteClientManager_ null");
        return false;
    }
    auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
    if (bundleMgrHelper != nullptr) {
        int32_t callingUid = IPCSkeleton::GetCallingUid();
        std::string callerBundleName;
        IN_PROCESS_CALL(bundleMgrHelper->GetNameForUid(callingUid, callerBundleName));
        return callerBundleName == SCENE_BOARD_BUNDLE_NAME;
    }
    return false;
}

void AppMgrServiceInner::OnAppCacheStateChanged(const std::shared_ptr<AppRunningRecord> &appRecord,
    ApplicationState state)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return;
    }

    if (appRecord->GetPriorityObject() == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "priorityobject null");
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "OnAppCacheStateChanged begin, bundleName is %{public}s, pid:%{public}d",
        appRecord->GetBundleName().c_str(), appRecord->GetPid());

    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnAppCacheStateChanged(appRecord, state);
}

#ifdef SUPPORT_CHILD_PROCESS
int32_t AppMgrServiceInner::CreateNativeChildProcess(const pid_t hostPid, const std::string &libName,
    const sptr<IRemoteObject> &callback, const ChildProcessRequest &request)
{
    TAG_LOGI(AAFwkTag::APPMGR, "CreateNativeChildProcess hostPid:%{public}d", hostPid);
    if (hostPid <= 0 || libName.empty() || !callback) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid param: hostPid:%{public}d libName:%{private}s",
            hostPid, libName.c_str());
        return ERR_INVALID_VALUE;
    }

    if (!CheckCustomProcessName(request.options.customProcessName)) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid custom process name");
        return ERR_INVALID_VALUE;
    }

    int32_t errCode = StartChildProcessPreCheck(hostPid, CHILD_PROCESS_TYPE_NATIVE);
    if (errCode != ERR_OK) {
        return errCode;
    }

    if (UserRecordManager::GetInstance().IsLogoutUser(GetUserIdByUid(IPCSkeleton::GetCallingUid()))) {
        TAG_LOGE(AAFwkTag::APPMGR, "disable start process in logout user");
        return ERR_INVALID_OPERATION;
    }

    auto appRecord = GetAppRunningRecordByPid(hostPid);
    if (!appRecord) {
        TAG_LOGI(AAFwkTag::APPMGR, "get record(hostPid:%{public}d) fail", hostPid);
        return ERR_INVALID_OPERATION;
    }

    std::lock_guard<std::mutex> lock(childProcessRecordMapMutex_);
    auto childRecordMap = appRecord->GetChildProcessRecordMap();
    auto count = count_if(childRecordMap.begin(), childRecordMap.end(), [] (const auto &pair) -> bool {
        return pair.second->GetChildProcessType() == CHILD_PROCESS_TYPE_NATIVE;
    });

    if (count >= PC_MAX_CHILD_PROCESS_NUM) {
        TAG_LOGI(AAFwkTag::APPMGR, "The number of native child process reached the limit (hostPid:%{public}d)",
            hostPid);
        return ERR_OVERFLOW;
    }

    pid_t dummyChildPid = 0;
    auto nativeChildRecord = ChildProcessRecord::CreateNativeChildProcessRecord(
        hostPid, libName, appRecord, callback, request.childProcessCount, false, request.options.customProcessName);
    return StartChildProcessImpl(nativeChildRecord, appRecord, dummyChildPid, request.args, request.options);
}

bool AppMgrServiceInner::CheckCustomProcessName(const std::string &customProcessName)
{
    if (customProcessName.empty()) {
        return true;
    }
    if (customProcessName.size() > MAX_PROCESS_NAME_LENGTH) {
        return false;
    }
    try {
        std::regex regex("^[a-zA-Z0-9_]+$");
        if (regex_match(customProcessName, regex)) {
            return true;
        }
    } catch(...) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "regex error");
        return false;
    }
    return false;
}
#endif // SUPPORT_CHILD_PROCESS

int32_t AppMgrServiceInner::RegisterNativeChildExitNotify(const sptr<INativeChildNotify> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    return AppNativeSpawnManager::GetInstance().RegisterNativeChildExitNotify(callback);
}

int32_t AppMgrServiceInner::UnregisterNativeChildExitNotify(const sptr<INativeChildNotify> &callback)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    return AppNativeSpawnManager::GetInstance().UnregisterNativeChildExitNotify(callback);
}

void AppMgrServiceInner::CacheLoadAbilityTask(const LoadAbilityTaskFunc&& func)
{
    std::lock_guard lock(loadTaskListMutex_);
    loadAbilityTaskFuncList_.emplace_back(std::move(func));
}

void AppMgrServiceInner::SubmitCacheLoadAbilityTask()
{
    std::lock_guard lock(loadTaskListMutex_);
    std::weak_ptr<AAFwk::TaskHandlerWrap> taskHandler = taskHandler_;
    for_each(loadAbilityTaskFuncList_.begin(), loadAbilityTaskFuncList_.end(),
        [taskHandler](LoadAbilityTaskFunc loadAbilityFunc) {
            auto LoadAbilityhandler = taskHandler.lock();
            if (LoadAbilityhandler != nullptr && loadAbilityFunc) {
                LoadAbilityhandler->SubmitTask(loadAbilityFunc, "loadAbilityFunc");
            }
        });
    loadAbilityTaskFuncList_.clear();
}

bool AppMgrServiceInner::GetSceneBoardAttachFlag() const
{
    return sceneBoardAttachFlag_;
}

void AppMgrServiceInner::SetSceneBoardAttachFlag(bool flag)
{
    sceneBoardAttachFlag_ = flag;
}

void AppMgrServiceInner::AttachedToStatusBar(const sptr<IRemoteObject> &token)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityRecord null");
        return;
    }
    appRecord->SetAttachedToStatusBar(true);
}

int32_t AppMgrServiceInner::NotifyProcessDependedOnWeb()
{
    int32_t pid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    appRecord->SetIsDependedOnArkWeb(true);
    return ERR_OK;
}

void AppMgrServiceInner::KillProcessDependedOnWeb()
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    CHECK_POINTER_AND_RETURN_LOG(appRunningManager_, "appRunningManager_ is nullptr");
    for (const auto &item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto &appRecord = item.second;
        if (!appRecord || !appRecord->GetSpawned() ||
            !appRecord->GetPriorityObject() || !appRecord->IsDependedOnArkWeb()) {
            continue;
        }

        std::string bundleName = appRecord->GetBundleName();
        pid_t pid = appRecord->GetPid();
        if (appRecord->IsKeepAliveApp()) {
            ExitResidentProcessManager::GetInstance().RecordExitResidentBundleDependedOnWeb(bundleName,
                appRecord->GetUid());
        }
        KillProcessByPid(pid, "KillProcessDependedOnWeb");
    }
}

void AppMgrServiceInner::RestartResidentProcessDependedOnWeb()
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    std::vector<ExitResidentProcessInfo> bundleNames;
    ExitResidentProcessManager::GetInstance().HandleExitResidentBundleDependedOnWeb(bundleNames);
    if (bundleNames.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "exit resident bundle names empty");
        return;
    }

    auto RestartResidentProcessDependedOnWebTask = [bundleNames, innerServiceWeak = weak_from_this()]() {
        auto innerService = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(innerService, "get AppMgrServiceInner failed");
        std::vector<AppExecFwk::BundleInfo> exitBundleInfos;
        ExitResidentProcessManager::GetInstance().QueryExitBundleInfos(bundleNames, exitBundleInfos);

        innerService->NotifyStartResidentProcess(exitBundleInfos);
        innerService->NotifyStartKeepAliveProcess(exitBundleInfos);
    };
    CHECK_POINTER_AND_RETURN_LOG(taskHandler_, "taskHandler_ null");
    taskHandler_->SubmitTask(RestartResidentProcessDependedOnWebTask, "RestartResidentProcessDependedOnWeb");
}

void AppMgrServiceInner::BlockProcessCacheByPids(const std::vector<int32_t>& pids)
{
    for (const auto& pid : pids) {
        auto appRecord = GetAppRunningRecordByPid(pid);
        if (appRecord == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
            continue;
        }
        appRecord->SetProcessCacheBlocked(true);
        DelayedSingleton<CacheProcessManager>::GetInstance()->OnAppProcessCacheBlocked(appRecord);
    }
}

bool AppMgrServiceInner::CleanAbilityByUserRequest(const sptr<IRemoteObject> &token)
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    if (!token) {
        TAG_LOGE(AAFwkTag::APPMGR, "token invalid");
        return false;
    }

    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ invalid");
        return false;
    }

    pid_t targetPid = 0;
    int32_t targetUid = 0;
    int32_t targetRecordId = -1;
    if (!appRunningManager_->HandleUserRequestClean(token, targetPid, targetUid, targetRecordId)) {
        TAG_LOGW(AAFwkTag::APPMGR, "can not clean process");
        return false;
    }

    if (targetPid <= 0 || targetUid <= 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "get pid or uid invalid, pid:%{public}d, uid:%{public}d", targetPid, targetUid);
        return false;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "clean ability set up bg, force kill pid:%{public}d", targetPid);
    willKillPidsNum_ += 1;
    int32_t delayTime = (willKillPidsNum_ * KILL_PROCESS_BY_USER_INTERVAL + KILL_PROCESS_BY_USER_DELAY_BASE) *
        AbilityRuntime::GlobalConstant::TIMEOUT_UNIT_TIME;
    TAG_LOGD(AAFwkTag::APPMGR, "delayTime:%{public}d", delayTime);
    auto delayKillTask = [targetPid, innerServiceWeak = weak_from_this(), targetRecordId]() {
        auto self = innerServiceWeak.lock();
        CHECK_POINTER_AND_RETURN_LOG(self, "get AppMgrServiceInner failed");
        self->KillProcessByPid(targetPid, KILL_REASON_USER_REQUEST, false, targetRecordId);
        self->DecreaseWillKillPidsNum();
        TAG_LOGD(AAFwkTag::APPMGR, "pid:%{public}d killed", targetPid);
    };
    ffrt::submit(std::move(delayKillTask), ffrt::task_attr().name("delayKillUIAbility").delay(delayTime)
        .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));

    return true;
}

void AppMgrServiceInner::CheckCleanAbilityByUserRequest(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::shared_ptr<AbilityRunningRecord> &abilityRecord, const AbilityState state)
{
    if (!appRecord || !abilityRecord) {
        return;
    }

    if (state != AbilityState::ABILITY_STATE_BACKGROUND) {
        return;
    }

    if (abilityRecord->GetAbilityInfo() && abilityRecord->GetAbilityInfo()->type != AppExecFwk::AbilityType::PAGE) {
        return;
    }

    if (appRecord->IsKeepAliveApp()) {
        return;
    }

    if (!appRecord->IsAllAbilityReadyToCleanedByUserRequest()) {
        TAG_LOGD(AAFwkTag::APPMGR,
            "not ready to clean when user request. bundleName:%{public}s", appRecord->GetBundleName().c_str());
        return;
    }
    appRecord->SetUserRequestCleaning();

    pid_t pid = 0;
    if (appRecord->GetPriorityObject()) {
        pid = appRecord->GetPid();
    }
    TAG_LOGI(AAFwkTag::APPMGR, "clean ability set up bg, force kill, pid:%{public}d", pid);
    KillProcessByPid(pid, KILL_REASON_USER_REQUEST);
}

void AppMgrServiceInner::HandleMemoryPoolPrepareCallback(const char *key, const char *value, void *context)
{
    if (key == nullptr || value == nullptr) {
        return;
    }
    if (strcmp(key, MEMMGR_POOL_MEMORY_PREPARE) != 0) {
        return;
    }
    int32_t memValue = GetIntParameter(MEMMGR_POOL_MEMORY_PREPARE, 0);
    int32_t oldValue = memoryPoolValue_.exchange(memValue);
    if (oldValue >= LOW_MEM_THRESHOLD || memValue < LOW_MEM_THRESHOLD) {
        return;
    }
    TAG_LOGI(AAFwkTag::APPMGR, "memory pool transition to low mem: %{public}d", memValue);
    auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (nowMs - lastLowMemKillTimeMs_.load() < LOW_MEM_KILL_COOLDOWN_MS) {
        TAG_LOGI(AAFwkTag::APPMGR, "low mem kill cooldown, skip");
        return;
    }
    lastLowMemKillTimeMs_.store(nowMs);
    auto weak = static_cast<std::weak_ptr<AppMgrServiceInner>*>(context);
    if (weak == nullptr) {
        return;
    }
    auto appMgrInner = weak->lock();
    if (appMgrInner == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "manager service inner null");
        return;
    }
    ffrt::submit([appMgrInner]() {
        appMgrInner->KillProcessesByLowMem();
    }, ffrt::task_attr().name("KillProcessesByLowMem"));
}

bool AppMgrServiceInner::IsLowMem() const
{
    return memoryPoolValue_.load() >= LOW_MEM_THRESHOLD;
}

void AppMgrServiceInner::CheckCleanAbilityByLowMem(const std::shared_ptr<AppRunningRecord> &appRecord,
    const std::shared_ptr<AbilityRunningRecord> &abilityRecord, const AbilityState state)
{
    if (!appRecord || !abilityRecord) {
        return;
    }
    if (!IsLowMem()) {
        return;
    }
    if (state != AbilityState::ABILITY_STATE_BACKGROUND) {
        return;
    }
    if (abilityRecord->GetAbilityInfo() && abilityRecord->GetAbilityInfo()->type != AppExecFwk::AbilityType::PAGE) {
        return;
    }
    if (appRecord->IsKeepAliveApp()) {
        return;
    }
    if (!appRecord->IsAllAbilityReadyToCleanedByClearSession()) {
        return;
    }
    pid_t pid = 0;
    if (appRecord->GetPriorityObject()) {
        pid = appRecord->GetPid();
    }
    TAG_LOGI(AAFwkTag::APPMGR, "low mem clean ability, force kill, pid:%{public}d", pid);
    KillProcessByPid(pid, KILL_REASON_LOW_MEMORY);
}

void AppMgrServiceInner::KillClearMissionTerminatingAppRecord(const int32_t uid)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is nullptr");
        return;
    }
    auto terminatingRecords = appRunningManager_->FetchClearMissionTerminatingAppRecordByUid(uid);
    for (const auto &appRecord : terminatingRecords) {
        if (appRecord == nullptr) {
            continue;
        }
        pid_t pid = appRecord->GetPid();
        if (pid <= 0) {
            TAG_LOGW(AAFwkTag::APPMGR, "invalid pid, uid:%{public}d, recordId:%{public}d",
                uid, appRecord->GetRecordId());
            continue;
        }
        int32_t recordId = appRecord->GetRecordId();
        TAG_LOGI(AAFwkTag::APPMGR, "kill clear mission terminating process before start, pid:%{public}d, "
            "uid:%{public}d, recordId:%{public}d", pid, uid, recordId);
        auto killTask = [pid, uid, recordId, innerServiceWeak = weak_from_this()]() {
            auto innerService = innerServiceWeak.lock();
            CHECK_POINTER_AND_RETURN_LOG(innerService, "get appMgrServiceInner fail");
            int32_t result = innerService->KillProcessByPid(pid, "ClearMissionTerminating", false, recordId);
            if (result != 0) {
                TAG_LOGW(AAFwkTag::APPMGR, "kill clear mission terminating process failed, result:%{public}d, "
                    "pid:%{public}d, uid:%{public}d", result, pid, uid);
            }
        };
        ffrt::submit(std::move(killTask), ffrt::task_attr().name("KillClearMissionTerminating")
            .timeout(AbilityRuntime::GlobalConstant::DEFAULT_FFRT_TASK_TIMEOUT));
    }
}

void AppMgrServiceInner::KillProcessesByLowMem()
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ is nullptr");
        return;
    }
    for (const auto &item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto &appRecord = item.second;
        if (!appRecord || !appRecord->GetSpawned() || appRecord->IsKeepAliveApp()) {
            continue;
        }
        if (appRecord->IsAllAbilityReadyToCleanedByClearSession()) {
            pid_t pid = appRecord->GetPid();
            TAG_LOGI(AAFwkTag::APPMGR, "low mem kill process, pid:%{public}d, bundle:%{public}s",
                pid, appRecord->GetBundleName().c_str());
            KillProcessByPid(pid, KILL_REASON_LOW_MEMORY);
        } else if (appRecord->IsTerminating() && appRecord->GetAbilities().empty()) {
            pid_t pid = appRecord->GetPid();
            TAG_LOGI(AAFwkTag::APPMGR, "low mem kill terminating empty process, pid:%{public}d, bundle:%{public}s",
                pid, appRecord->GetBundleName().c_str());
            KillProcessByPid(pid, KILL_REASON_LOW_MEMORY);
        }
    }
}

bool AppMgrServiceInner::IsKilledForUpgradeWeb(const std::string &bundleName) const
{
    return appQueryHelper_.IsKilledForUpgradeWeb(bundleName);
}

int32_t AppMgrServiceInner::GetPidsByAccessTokenId(const uint32_t accessTokenId, std::vector<pid_t> &pids)
{
    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return ERR_NO_INIT;
    }
    std::vector<pid_t> foregroundPids;
    for (const auto &item : appRunningManager_->GetAppRunningRecordMap()) {
        const auto &appRecord = item.second;
        if (!appRecord || !appRecord->GetSpawned()) {
            continue;
        }
        auto applicationInfo = appRecord->GetApplicationInfo();
        if (!applicationInfo) {
            continue;
        }
        if (accessTokenId == applicationInfo->accessTokenId) {
            pid_t curPid = appRecord->GetPid();
            if (appRecord->GetState() == ApplicationState::APP_STATE_FOREGROUND) {
                foregroundPids.push_back(curPid);
                continue;
            }
            pids.push_back(curPid);
        }
    }
    for (pid_t foregroundPid : foregroundPids) {
        pids.push_back(foregroundPid);
    }
    return ERR_OK;
}

bool AppMgrServiceInner::IsProcessContainsOnlyUIAbility(const pid_t pid)
{
    return appQueryHelper_.IsProcessContainsOnlyUIAbility(pid);
}

bool AppMgrServiceInner::IsIsolateExtensionSandBox(const std::shared_ptr<AbilityInfo> &abilityInfo,
    const HapModuleInfo &hapModuleInfo) const
{
    if (abilityInfo == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityInfo nullptr");
        return false;
    }
    auto type = abilityInfo->type;
    auto extensionType = abilityInfo->extensionAbilityType;
    if (type != AppExecFwk::AbilityType::EXTENSION ||
        extensionType == AppExecFwk::ExtensionAbilityType::DATASHARE ||
        extensionType == AppExecFwk::ExtensionAbilityType::SERVICE) {
        return false;
    }
    for (const auto& extensionInfo: hapModuleInfo.extensionInfos) {
        if (extensionInfo.name == abilityInfo->name) {
            return extensionInfo.needCreateSandbox;
        }
    }
    return false;
}

bool AppMgrServiceInner::IsProcessAttached(sptr<IRemoteObject> token) const
{
    return appQueryHelper_.IsProcessAttached(token);
}

bool AppMgrServiceInner::IsCallerKilling(const std::string& callerKey) const
{
    return appQueryHelper_.IsCallerKilling(callerKey);
}

int32_t AppMgrServiceInner::GetSupportedProcessCachePids(const std::string &bundleName,
    std::vector<int32_t> &pidList)
{
    return appQueryHelper_.GetSupportedProcessCachePids(bundleName, pidList);
}

int AppMgrServiceInner::RegisterKiaInterceptor(const sptr<IKiaInterceptor> &interceptor)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    if (!AAFwk::AppUtils::GetInstance().IsStartOptionsWithAnimation() ||
        !AAFwk::PermissionVerification::GetInstance()->VerifySuperviseKiaServicePermission()) {
        TAG_LOGE(AAFwkTag::APPMGR, "no kia permission.");
        return ERR_PERMISSION_DENIED;
    }
    if (interceptor == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "interceptor is nullptr.");
        return ERR_INVALID_VALUE;
    }
    std::lock_guard<std::mutex> lock(kiaInterceptorMutex_);
    kiaInterceptor_ = interceptor;
    return ERR_OK;
}

int32_t AppMgrServiceInner::CheckIsKiaProcess(pid_t pid, bool &isKia)
{
    return appQueryHelper_.CheckIsKiaProcess(pid, isKia);
}

void AppMgrServiceInner::SendAppSpawnUninstallDebugHapMsg(int32_t userId)
{
    if (remoteClientManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null remoteClientManager_");
        return;
    }
    auto spawnClient = remoteClientManager_->GetSpawnClient();
    if (spawnClient == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null spawnClient");
        return;
    }
    auto errCode = spawnClient->SendAppSpawnUninstallDebugHapMsg(userId);
    if (FAILED(errCode)) {
        TAG_LOGE(AAFwkTag::APPMGR, "SendAppSpawnUninstallDebugHapMsg failed, errCode %{public}08x", errCode);
    }
}

bool AppMgrServiceInner::IsSpecifiedModuleLoaded(const AAFwk::Want &want, const AbilityInfo &abilityInfo,
    bool &isDebug)
{
    if (!CheckRemoteClient() || !appRunningManager_) {
        return false;
    }
    auto appInfo = std::make_shared<ApplicationInfo>(abilityInfo.applicationInfo);
    int32_t appIndex = 0;
    if (want.HasParameter(DLP_INDEX)) {
        int32_t defaultAppIndex = 0;
        auto bundleMgrHelper = remoteClientManager_->GetBundleManagerHelper();
        bundleMgrHelper->GetDualModeBundleInfo(appInfo->bundleName, GetUserIdByUid(appInfo->uid), defaultAppIndex);
        appIndex = want.GetIntParam(DLP_INDEX, defaultAppIndex);
    } else {
        appIndex = abilityInfo.appIndex;
    }
    BundleInfo bundleInfo;
    HapModuleInfo hapModuleInfo;
    if (!GetBundleAndHapInfo(abilityInfo, appInfo, bundleInfo, hapModuleInfo, appIndex)) {
        return false;
    }

    auto abilityInfoPtr = std::make_shared<AbilityInfo>(abilityInfo);
    std::string processName;
    MakeProcessName(abilityInfoPtr, appInfo, hapModuleInfo, appIndex, "", processName);
    auto instanceKey = want.GetStringParam(Want::APP_INSTANCE_KEY);
    auto customProcessFlag = abilityInfo.process;
    auto appRecord = appRunningManager_->CheckAppRunningRecordIsExist(appInfo->name,
        processName, appInfo->uid, bundleInfo, "", nullptr, instanceKey, customProcessFlag);
    if (appRecord == nullptr) {
        return false;
    }
    isDebug = appRecord->IsDebug();

    auto moduleRecord = appRecord->GetModuleRecordByModuleName(appInfo->bundleName, hapModuleInfo.moduleName);
    if (moduleRecord == nullptr) {
        return false;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "IsSpecifiedModuleLoaded state %{public}d", moduleRecord->GetModuleRecordState());
    return moduleRecord->IsLoaded();
}

int32_t AppMgrServiceInner::LaunchAbility(sptr<IRemoteObject> token)
{
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRecord null");
        return AAFwk::ERR_NULL_APP_RUNNING_MANAGER;
    }
    auto ability = appRecord->GetAbilityRunningRecordByToken(token);
    if (ability == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "abilityRecord null");
        return ERR_INVALID_VALUE;
    }
    auto want = ability->GetWant();
    if (want == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "want null");
        return ERR_INVALID_VALUE;
    }
    want->SetParam(REUSING_WINDOW, true);
    appRecord->LaunchAbility(ability);
    return ERR_OK;
}

void AppMgrServiceInner::AddUIExtensionBindItem(
    std::shared_ptr<AAFwk::Want> want, std::shared_ptr<AppRunningRecord> appRecord, sptr<IRemoteObject> token)
{
    if (want == nullptr || appRecord == nullptr || token == nullptr || appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid input params");
        return;
    }

    auto notifyProcessBind = want->GetIntParam(UIEXTENSION_NOTIFY_BIND, -1);
    if (notifyProcessBind != 1) {
        TAG_LOGW(AAFwkTag::APPMGR, "no bind permission");
        return;
    }

    UIExtensionProcessBindInfo bindInfo;
    if (!WrapBindInfo(want, appRecord, bindInfo)) {
        TAG_LOGE(AAFwkTag::APPMGR, "wrap bindInfo fail");
        return;
    }
    auto uiExtensionBindAbilityId = want->GetIntParam(UIEXTENSION_BIND_ABILITY_ID, -1);
    appRunningManager_->AddUIExtensionBindItem(uiExtensionBindAbilityId, bindInfo);
    BindUIExtensionProcess(appRecord, bindInfo);
    want->RemoveParam(UIEXTENSION_HOST_PID);
    want->RemoveParam(UIEXTENSION_HOST_UID);
    want->RemoveParam(UIEXTENSION_HOST_BUNDLENAME);
    want->RemoveParam(UIEXTENSION_NOTIFY_BIND);
}

void AppMgrServiceInner::RemoveUIExtensionBindItem(
    std::shared_ptr<AppRunningRecord> appRecord, sptr<IRemoteObject> token)
{
    if (appRecord == nullptr || token == nullptr || appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid input params");
        return;
    }

    auto abilityRunningRecord = appRecord->GetAbilityRunningRecordByToken(token);
    if (abilityRunningRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid ability");
        return;
    }

    auto abilityInfo = abilityRunningRecord->GetAbilityInfo();
    if (abilityInfo == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "invalid ability");
        return;
    }

    if (!AAFwk::UIExtensionWrapper::IsUIExtension(abilityInfo->extensionAbilityType)) {
        TAG_LOGD(AAFwkTag::APPMGR, "not uiextension");
        return;
    }

    auto uiExtensionBindAbilityId = abilityRunningRecord->GetUIExtensionBindAbilityId();
    UIExtensionProcessBindInfo bindInfo;
    auto result = appRunningManager_->QueryUIExtensionBindItemById(uiExtensionBindAbilityId, bindInfo);
    if (result != ERR_OK) {
        TAG_LOGW(AAFwkTag::APPMGR, "bindInfo not exist");
        return;
    }
    if (bindInfo.notifyProcessBind != 1) {
        TAG_LOGE(AAFwkTag::APPMGR, "no unbind permission");
        return;
    }
    UnBindUIExtensionProcess(appRecord, bindInfo);
    appRunningManager_->RemoveUIExtensionBindItemById(uiExtensionBindAbilityId);
}

void AppMgrServiceInner::BindUIExtensionProcess(
    const std::shared_ptr<AppRunningRecord> &appRecord, const UIExtensionProcessBindInfo &bindInfo)
{
    std::lock_guard guard(uiExtensionBindReleationsLock_);
    auto pid = bindInfo.pid;
    auto callerPid = bindInfo.callerPid;
    auto it = uiExtensionBindReleations_.find(pid);

    if (it == uiExtensionBindReleations_.end() || it->second.find(callerPid) == it->second.end()) {
        uiExtensionBindReleations_[pid][callerPid] = 1;
        DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessBindingRelationChanged(
            appRecord, bindInfo, 1);
    } else {
        it->second[callerPid]++;
    }
}

void AppMgrServiceInner::UnBindUIExtensionProcess(
    const std::shared_ptr<AppRunningRecord> &appRecord, const UIExtensionProcessBindInfo &bindInfo)
{
    std::lock_guard guard(uiExtensionBindReleationsLock_);
    auto pid = bindInfo.pid;
    auto callerPid = bindInfo.callerPid;
    auto it = uiExtensionBindReleations_.find(pid);

    if (it != uiExtensionBindReleations_.end()) {
        auto &innerMap = it->second;
        auto innerIt = innerMap.find(callerPid);
        if (innerIt != innerMap.end()) {
            innerIt->second--;
            if (innerIt->second == 0) {
                DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessBindingRelationChanged(
                    appRecord, bindInfo, 0);
                innerMap.erase(innerIt);
            }
        }
        if (innerMap.empty()) {
            uiExtensionBindReleations_.erase(it);
        }
    }
}

bool AppMgrServiceInner::WrapBindInfo(std::shared_ptr<AAFwk::Want> &want, std::shared_ptr<AppRunningRecord> &appRecord,
    UIExtensionProcessBindInfo &bindInfo)
{
    auto notifyProcessBind = want->GetIntParam(UIEXTENSION_NOTIFY_BIND, -1);
    auto uiExtensionBindAbilityId = want->GetIntParam(UIEXTENSION_BIND_ABILITY_ID, -1);
    auto callerPid = want->GetIntParam(UIEXTENSION_HOST_PID, -1);
    auto callerUid = want->GetIntParam(UIEXTENSION_HOST_UID, -1);
    auto callerBundleName = want->GetStringParam(UIEXTENSION_HOST_BUNDLENAME);
    pid_t providerPid = -1;
    pid_t providerUid = -1;
    if (appRecord->GetPriorityObject() != nullptr) {
        providerPid = appRecord->GetPid();
        providerUid = appRecord->GetUid();
    }
    TAG_LOGI(AAFwkTag::APPMGR,
        "uiExtensionBindAbilityId: %{public}d, providerUid: "
        "%{public}d,providerPid: %{public}d,callerUid: %{public}d, "
        "callerPid: %{public}d,callerBundleName: %{public}s",
        uiExtensionBindAbilityId,
        providerUid,
        providerPid,
        callerUid,
        callerPid,
        callerBundleName.c_str());
    if (uiExtensionBindAbilityId == -1 || providerPid == -1 || providerUid == -1 || callerPid == -1 ||
        callerUid == -1 || callerBundleName.empty()) {
        TAG_LOGE(AAFwkTag::APPMGR, "invalid want params");
        return false;
    }
    bindInfo.pid = providerPid;
    bindInfo.uid = providerUid;
    bindInfo.callerPid = callerPid;
    bindInfo.callerUid = callerUid;
    bindInfo.callerBundleName = callerBundleName;
    bindInfo.notifyProcessBind = notifyProcessBind;
    bindInfo.isKeepAlive = appRecord->IsKeepAliveApp();
    bindInfo.extensionType = appRecord->GetExtensionType();
    bindInfo.processType = appRecord->GetProcessType();
    return true;
}

int32_t AppMgrServiceInner::PromoteCurrentToCandidateMasterProcess(bool isInsertToHead)
{
    TAG_LOGI(AAFwkTag::APPMGR, "call");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);

    if (!appRunningManager_) {
        TAG_LOGE(AAFwkTag::APPMGR, "appRunningManager_ null");
        return AAFwk::ERR_NOT_ISOLATION_PROCESS;
    }

    auto callerPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(callerPid);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord, callerPid:%{public}d", callerPid);
        return AAFwk::ERR_NOT_ISOLATION_PROCESS;
    }

    if (!AAFwk::AppUtils::GetInstance().IsStartSpecifiedProcess()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Capability not support");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }

    if (appRecord->IsMasterProcess()) {
        TAG_LOGD(AAFwkTag::APPMGR, "Current process is a master process.");
        return ERR_OK;
    }

    if (appRecord->GetSpecifiedProcessFlag() == "" &&
        !appRecord->HasBeenExistedMasterProcessRole()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Current process is not running a component "
                                    "configured with \"isolationProcess\".");
        return AAFwk::ERR_NOT_ISOLATION_PROCESS;
    }

    auto now = std::chrono::steady_clock::now().time_since_epoch();
    int64_t timeStamp = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    if(!isInsertToHead){
        timeStamp = -timeStamp;
    }
    appRecord->SetTimeStamp(timeStamp);
    return ERR_OK;
}

int32_t AppMgrServiceInner::DemoteCurrentFromCandidateMasterProcess()
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t pid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return AAFwk::ERR_NOT_CANDIDATE_MASTER_PROCESS;
    }

    if (!AAFwk::AppUtils::GetInstance().IsStartSpecifiedProcess()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Capability not support");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }

    if (appRecord->IsMasterProcess()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Current process is already a master process");
        return AAFwk::ERR_ALREADY_MASTER_PROCESS;
    }

    if (appRecord->GetTimeStamp() == 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "Current process is not a candidate master process");
        return AAFwk::ERR_NOT_CANDIDATE_MASTER_PROCESS;
    }

    appRecord->SetTimeStamp(0);

    return ERR_OK;
}

int32_t AppMgrServiceInner::ExitMasterProcessRole()
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    std::lock_guard guard(exitMasterProcessRoleLock_);
    if (!AAFwk::AppUtils::GetInstance().IsStartSpecifiedProcess()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Capability not support");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }

    int32_t pid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return AAFwk::ERR_NOT_MASTER_PROCESS;
    }

    if (!appRecord->IsMasterProcess()) {
        TAG_LOGE(AAFwkTag::APPMGR, "Not a master process");
        return AAFwk::ERR_NOT_MASTER_PROCESS;
    }

    if (appRecord->GetSpecifiedProcessRequestId() != -1) {
        TAG_LOGE(AAFwkTag::APPMGR, "There is an unfinished onNewProcessRequest");
        return AAFwk::ERR_NOT_ON_NEW_PROCESS_REQUEST_DONE;
    }

    appRecord->SetMasterProcess(false);
    appRecord->SetTimeStamp(0);
    appRecord->SetHasBeenExistedMasterProcessRole(true);

    return ERR_OK;
}

void AppMgrServiceInner::DispatchLaunchServiceProcessExitCleanup(pid_t pid)
{
    auto handler = GetLaunchServiceTaskHandler();
    if (handler == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null launch service handler, pid:%{public}d", pid);
        return;
    }
    auto task = [inner = shared_from_this(), pid]() {
        inner->OnLaunchServiceProcessExited(pid);
    };
    handler->SubmitTask(task, AAFwk::TaskAttribute{
        .taskName_ = "OnLaunchServiceProcessExitedTask",
        .taskQos_ = AAFwk::TaskQoS::USER_INTERACTIVE
    });
}

void AppMgrServiceInner::OnLaunchServiceProcessExited(pid_t pid)
{
    GetLaunchServiceManager()->HandleLaunchServiceProcessDied(pid);
}

void AppMgrServiceInner::OnProcessDied(std::shared_ptr<AppRunningRecord> appRecord)
{
    if (appRunningManager_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "running manager null");
        return;
    }
    if (appRunningManager_->NeedNotifyAppStateChangeWhenProcessDied(appRecord)) {
        OnAppStateChanged(appRecord, ApplicationState::APP_STATE_BACKGROUND, true, false, false);
    }
    DelayedSingleton<AppStateObserverManager>::GetInstance()->OnProcessDied(appRecord);
}

bool AppMgrServiceInner::IsBlockedByDisposeRules(const std::string &bundleName, int32_t userId,
    int32_t appIndex)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGI(AAFwkTag::APPMGR,
        "bundleName: %{public}s, userId: %{public}d", bundleName.c_str(), userId);
    // get bms
    auto bundleMgrHelper = DelayedSingleton<AppExecFwk::BundleMgrHelper>::GetInstance();
    if (bundleMgrHelper == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null bundleMgrHelper");
        return false;
    }

    // get disposed status
    auto appControlMgr = bundleMgrHelper->GetAppControlProxy();
    if (appControlMgr == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null appControlMgr");
        return false;
    }
    std::vector<AppExecFwk::DisposedRule> disposedRuleList;
    {
        HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "GetAbilityRunningControlRule");
        int32_t ret = ERR_OK;
        if (appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
+            AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex)) {
            ret = IN_PROCESS_CALL(appControlMgr->GetAbilityRunningControlRule(bundleName,
                userId, disposedRuleList, appIndex));
        } else {
            ret = IN_PROCESS_CALL(appControlMgr->GetAbilityRunningControlRule(bundleName,
                userId, disposedRuleList, 0));
        }
        if (ret != ERR_OK || disposedRuleList.empty()) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "Get No DisposedRule");
            return false;
        }
    }

    for (auto &rule: disposedRuleList) {
        if (rule.controlType == AppExecFwk::ControlType::DISALLOWED_LIST &&
            rule.disposedType == AppExecFwk::DisposedType::BLOCK_APPLICATION) {
            return true;
        }
    }

    return false;
}

int32_t AppMgrServiceInner::PreCheckStartProcess(const std::string &bundleName, int32_t uid, int32_t appIndex)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::APPMGR,
        "bundleName: %{public}s, uid: %{public}d", bundleName.c_str(), uid);
    if (!IsUninstallingOrUpgrading(uid)) {
        return ERR_OK;
    }
    int32_t userId = uid / BASE_USER_RANGE;
    if (IsBlockedByDisposeRules(bundleName, userId, appIndex)) {
        return AAFwk::ERR_UNINSTALLING_OR_UPGRADING_APP;
    }
    RemoveUninstallOrUpgradeUidSet(uid);
    return ERR_OK;
}

int32_t AppMgrServiceInner::QueryRunningSharedBundles(pid_t pid, std::map<std::string, uint32_t> &sharedBundles)
{
    return appQueryHelper_.QueryRunningSharedBundles(pid, sharedBundles);
}

void AppMgrServiceInner::SetSpecifiedProcessRequestId(int32_t recordId, int32_t requestId)
{
    auto appRecord = GetAppRunningRecordByAppRecordId(recordId);
    if (!appRecord) {
        TAG_LOGE(AAFwkTag::APPMGR, "No app record for recordId: %{public}d", recordId);
        return;
    }
    appRecord->SetSpecifiedProcessRequestId(requestId);
    return;
}

void AppMgrServiceInner::AllowScbProcessMoveToBackground()
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    if (!IsSceneBoardCall()) {
        TAG_LOGE(AAFwkTag::APPMGR, "not called by sceneBoard");
        return;
    }
    int32_t pid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return;
    }
    appRecord->AllowScbProcessMoveToBackground();
    return;
}

int32_t AppMgrServiceInner::KillChildProcessByPid(int32_t pid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "call");
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    int32_t callingPid = IPCSkeleton::GetCallingPid();
    auto appRecord = GetAppRunningRecordByPid(callingPid);
    if (appRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no appRecord");
        return AAFwk::ERR_INVALID_PID;
    }
    auto childRecord = appRecord->GetChildProcessRecordByPid(pid);
    if (childRecord == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "no childRecord");
        return AAFwk::ERR_INVALID_PID;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "kill child process, childPid:%{public}d", pid);
    auto ret = KillProcessByPid(pid, "KillChildProcessByPid");
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPMGR, "fail, pid:%{public}d, ret:%{public}d", pid, ret);
        return ret;
    }
    if (appRunningManager_) {
        appRunningManager_->HandleChildRelation(childRecord, appRecord);
    }
    appRecord->RemoveChildProcessRecord(childRecord);
    OnChildProcessDied(childRecord);
    return ERR_OK;
}

void AppMgrServiceInner::RecordAppExitSignalReason(int32_t pid, int32_t uid, int32_t signal, std::string &bundleName)
{
    std::lock_guard lock(appStateCallbacksLock_);
    for (const auto &item : appStateCallbacks_) {
        if (item.callback != nullptr) {
            item.callback->RecordAppExitSignalReason(pid, uid, signal, bundleName);
        }
    }
}

void AppMgrServiceInner::SetProcessPrepareExit(int32_t pid)
{
    TAG_LOGD(AAFwkTag::APPMGR, "SetProcessPrepareExit %{public}d", pid);
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "SetProcessPrepareExit appRecord null: %{public}d", pid);
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "SetProcessPrepareExit executing, pid:%{public}d, bundle:%{public}s",
        pid, appRecord->GetBundleName().c_str());
    appRecord->SetProcessCacheBlocked(true);
    appRecord->SetTerminating();
    appRecord->SetPrepareExit();
    TAG_LOGD(AAFwkTag::APPMGR, "SetProcessPrepareExit done, pid:%{public}d", pid);
}

void AppMgrServiceInner::SetTerminateTimeOutFlag(const sptr<IRemoteObject> token)
{
    TAG_LOGI(AAFwkTag::APPMGR, "SetTerminateTimeOutFlag");
    auto appRecord = GetAppRunningRecordByAbilityToken(token);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    appRecord->SetProcessCacheBlocked(true);
}

void AppMgrServiceInner::PostRenderAttachTimeoutTask(std::shared_ptr<RenderRecord> renderRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(renderRecord, "renderRecord is null");
    auto appRecord = renderRecord->GetHostRecord();
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    if (appRecord->ShouldSkipTimeout()) {
        TAG_LOGD(AAFwkTag::APPMGR, "Debug mode, skip render attach timeout check");
        return;
    }
    auto pid = renderRecord->GetPid();
    if (pid <= 0) {
        return;
    }

    CHECK_POINTER_AND_RETURN_LOG(eventHandler_, "eventHandler_ is null");
    auto timeout = GetLoadTimeout(0);
    TAG_LOGD(AAFwkTag::APPMGR, "PostRenderAttachTimeoutTask, timeout:%{public}d, pid:%{public}d", timeout, pid);
    renderRecord->SetAttachTimeoutStartTime(std::chrono::system_clock::now());
    eventHandler_->SendEvent(AAFwk::EventWrap(AMSEventHandler::RENDER_ATTACH_TIMEOUT_MSG, pid), timeout, false);
}

void AppMgrServiceInner::PostPreloadAttachTimeoutTask(std::shared_ptr<AppRunningRecord> appRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    if (appRecord->ShouldSkipTimeout()) {
        TAG_LOGD(AAFwkTag::APPMGR, "Debug mode, skip preload attach timeout check");
        return;
    }
    auto pid = appRecord->GetPid();
    if (pid <= 0) {
        return;
    }

    CHECK_POINTER_AND_RETURN_LOG(eventHandler_, "eventHandler_ is null");
    auto timeout = GetLoadTimeout(0);
    TAG_LOGD(AAFwkTag::APPMGR, "PostPreloadAttachTimeoutTask, timeout:%{public}d, pid:%{public}d", timeout, pid);
    appRecord->SetPreloadAttachTimeoutStartTime(std::chrono::system_clock::now());
    eventHandler_->SendEvent(AAFwk::EventWrap(AMSEventHandler::PRELOAD_ATTACH_TIMEOUT_MSG, pid), timeout, false);
}

void AppMgrServiceInner::HandleRenderAttachTimeout(int64_t pid)
{
    TAG_LOGW(AAFwkTag::APPMGR,"Render process attach timeout, pid: %{public}" PRId64 "", pid);
    {
        std::lock_guard<ffrt::mutex> lock(pendingRenderRecordMapLock_);
        pendingRenderRecordMap_.erase(pid);
    }
    CHECK_POINTER_AND_RETURN_LOG(appRunningManager_, "appRunningManager_ is null");
    auto appRecord = appRunningManager_->GetAppRunningRecordByRenderPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    auto renderRecord = appRecord->GetRenderRecordByPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(renderRecord, "renderRecord is null");
    AppMgrEventUtil::SendRenderProcessStartFailedEvent(renderRecord,
        ProcessStartFailedReason::ATTACH_TIMEOUT, ATTACH_TIMEOUT_SUB_REASON_TIMEOUT);
}

void AppMgrServiceInner::HandlePreloadAttachTimeout(int64_t pid)
{
    TAG_LOGW(AAFwkTag::APPMGR, "Preload attach timeout, pid: %{public}" PRId64 "", pid);
    auto appRecord = GetAppRunningRecordByPid(pid);
    CHECK_POINTER_AND_RETURN_LOG(appRecord, "appRecord is null");
    KillProcessByPid(pid, "PreloadAttachTimeout");
    ClearData(appRecord);
    SendProcessStartFailedEvent(appRecord,
        ProcessStartFailedReason::ATTACH_TIMEOUT, ATTACH_TIMEOUT_SUB_REASON_TIMEOUT);
}

void AppMgrServiceInner::CheckRenderAttachTimeout(std::shared_ptr<RenderRecord> renderRecord)
{
    CHECK_POINTER_AND_RETURN_LOG(renderRecord, "renderRecord is null");
    auto pid = renderRecord->GetPid();
    TAG_LOGD(AAFwkTag::APPMGR, "CheckRenderAttachTimeout, pid: %{public}d", pid);
    auto startTime = renderRecord->GetAttachTimeoutStartTime();
    if (startTime.time_since_epoch().count() == 0) {
        return;
    }
    auto now = std::chrono::system_clock::now();
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
    auto timeoutMs = GetLoadTimeout(0);
    if (elapsedMs <= timeoutMs) {
        return;
    }

    TAG_LOGI(AAFwkTag::APPMGR, "Render process attached after timeout, pid: %{public}d, elapsed: %{public}lld ms",
        pid, elapsedMs);
    AppMgrEventUtil::SendRenderProcessStartFailedEvent(renderRecord,
        ProcessStartFailedReason::ATTACH_TIMEOUT, elapsedMs);
}

std::string AppMgrServiceInner::GetStoragePath(const std::string& hapPath) {
    if (hapPath.empty()) {
        return hapPath;
    }
    std::string absPrefix = std::string(ABS_CODE_PATH) + std::string(FILE_SEPARATOR);
    size_t prefixPos = hapPath.find(absPrefix);
    if (prefixPos != 0) {
        return hapPath;
    }
    std::string loadPath = hapPath.substr(prefixPos + absPrefix.length());
    size_t slashPos = loadPath.find(std::string(FILE_SEPARATOR));
    if (slashPos == std::string::npos) {
        return std::string(LOCAL_CODE_PATH);
    }
    return std::string(LOCAL_CODE_PATH) + loadPath.substr(slashPos);
}

void AppMgrServiceInner::HandleForegroundAbilityDied(
    const std::vector<sptr<IRemoteObject>>& abilityTokens,ApplicationState state)
{
    if (state != ApplicationState::APP_STATE_FOREGROUND) {
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "Handling died abilities in foreground.");
    for (const auto& token : abilityTokens) {
        if (token == nullptr) {
            continue;
        }
        AppRecoveryMgr::AppRecoveryMgr::GetInstance().HandleAppDied(token);
    }
}

int32_t AppMgrServiceInner::GetAllAbilityInfos(const int32_t pid, std::vector<AppExecFwk::AbilityStateData> &infos)
{
    return appQueryHelper_.GetAllAbilityInfos(pid, infos);
}

int32_t AppMgrServiceInner::NotifyChildProcessState(int32_t pid, int32_t state)
{
    TAG_LOGD(AAFwkTag::APPMGR, "NotifyChildProcessState called, pid: %{public}d, state: %{public}d", pid, state);
#ifdef SUPPORT_CHILD_PROCESS
    int32_t uid = 0;
    if (!appQueryHelper_.QueryIsSelfChildrenProcesses(pid, uid)) {
        TAG_LOGE(AAFwkTag::APPMGR,
            "child process does not exist, or is not created by the caller main process, pid: %{public}d", pid);
        return AAFwk::ERR_CHECK_CHILD_PROCESS_FAILED;
    }
    auto callingPid = IPCSkeleton::GetCallingPid();
    auto callingUid = IPCSkeleton::GetCallingUid();
    if (state != CHILD_PROCESS_STATE_ACTIVE && state != CHILD_PROCESS_STATE_INACTIVE) {
        return ERR_INVALID_VALUE;
    } 
    return DelayedSingleton<ChildProcessStateObserverManager>::GetInstance()->OnChildProcessStateChanged(
        pid, uid, callingPid, callingUid, state);
#else
    return AAFwk::ERR_CHECK_CHILD_PROCESS_FAILED;
#endif
}

int32_t AppMgrServiceInner::EnableDelayedProcessExit(int32_t pid, bool enabled)
{
    if (!AAFwk::AppUtils::GetInstance().IsSupportDelayedProcessExit()) {
        TAG_LOGE(AAFwkTag::APPMGR, "device not supported");
        return AAFwk::ERR_CAPABILITY_NOT_SUPPORT;
    }
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        return ERR_INVALID_VALUE;
    }
    auto hasUIAbility = false;
    const auto abilityRecordList = appRecord->GetAbilities();
    for (const auto &item : abilityRecordList) {
        if (item.second == nullptr) {
            continue;
        }
        const auto abilityInfo = item.second->GetAbilityInfo();
        if (abilityInfo != nullptr && abilityInfo->type == AppExecFwk::AbilityType::PAGE) {
            TAG_LOGD(AAFwkTag::APPMGR, "current process has UIAbility, pid:%{public}d", pid);
            hasUIAbility = true;
            break;
        }
    }
    if (!hasUIAbility) {
        TAG_LOGE(AAFwkTag::APPMGR, "current process has no UIAbility, pid:%{public}d", pid);
        return AAFwk::ERR_DELAYED_PROCESS_EXIT_NO_UIABILITY;
    }

    appRecord->EnableDelayedProcessExit(enabled);
    if (!enabled && taskHandler_ != nullptr) {
        taskHandler_->CancelTask("DELAY_EXIT_UI_PROCESS_" + std::to_string(appRecord->GetRecordId()));
    }
    return ERR_OK;
}

void AppMgrServiceInner::CancelDelayedExitTask(int32_t pid)
{
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "CancelDelayedExitTask appRecord null: %{public}d", pid);
        return;
    }
    TAG_LOGD(AAFwkTag::APPMGR, "CancelDelayedExitTask, pid:%{public}d", pid);
    if (appRecord->IsDelayedProcessExitEnabled()) {
        if (taskHandler_ != nullptr) {
            taskHandler_->CancelTask("DELAY_EXIT_UI_PROCESS_" + std::to_string(appRecord->GetRecordId()));
        }
    }
}

bool AppMgrServiceInner::IsDelayedProcessEnabled(int32_t pid)
{
    auto appRecord = GetAppRunningRecordByPid(pid);
    if (appRecord == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "IsDelayedProcessEnabled appRecord null: %{public}d", pid);
        return false;
    }
    return appRecord->IsDelayedProcessExitEnabled();
}

HyperSnapErrorCode AppMgrServiceInner::ConvertImageErrorToHyperSnapCode(ImageError imageError)
{
    switch (imageError) {
        case ImageError::ERR_OK:
            return HyperSnapErrorCode::ERR_OK;
        case ImageError::ERR_TEMPLATE_HAS_BEEN_USED:
            return HyperSnapErrorCode::ERR_SNAPSHOT_IS_INTERRUPTED;
        case ImageError::ERR_IMAGE_INFO_EXIST:
            return HyperSnapErrorCode::ERR_SNAPSHOT_EXIST;
        case ImageError::ERR_TEMPLATE_DIED:
            return HyperSnapErrorCode::ERR_SNAPSHOT_PROCESS_IS_DIED;
        case ImageError::ERR_APP_RECORD_EXIST:
            return HyperSnapErrorCode::ERR_PROCESS_IS_RUNNING;
        case ImageError::ERR_EXISTS_ILLEGAL_BINDER:
            return HyperSnapErrorCode::ERR_EXISTS_ILLEGAL_BINDER;
        case ImageError::ERR_LAST_PROCESS_NOT_FULLY_EXITED:
            return HyperSnapErrorCode::ERR_LAST_PROCESS_NOT_FULLY_EXITED;
        default:
            return HyperSnapErrorCode::ERR_SYSTEM_INNER;
    }
}

std::string AppMgrServiceInner::GetHyperSnapErrorMessage(HyperSnapErrorCode code)
{
    switch (code) {
        case HyperSnapErrorCode::ERR_OK:
            return "No error";
        case HyperSnapErrorCode::ERR_SYSTEM_INNER:
            return "System internal error";
        case HyperSnapErrorCode::ERR_SNAPSHOT_EXIST:
            return "Snapshot already exists";
        case HyperSnapErrorCode::ERR_PROCESS_IS_RUNNING:
            return "Process is running";
        case HyperSnapErrorCode::ERR_SNAPSHOT_PROCESS_IS_DIED:
            return "Snapshot process died";
        case HyperSnapErrorCode::ERR_SNAPSHOT_IS_INTERRUPTED:
            return "Snapshot interrupted";
        case HyperSnapErrorCode::ERR_EXISTS_ILLEGAL_BINDER:
            return "Illegal binder exists";
        case HyperSnapErrorCode::ERR_LAST_PROCESS_NOT_FULLY_EXITED:
            return "Last process not fully exited";
        default:
            return "Unknown error";
    }
}

ImageError AppMgrServiceInner::GetCheckpointRestoreError(pid_t pid, const std::string &checkpointName)
{
    if (pid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetCheckpointRestoreError invalid pid: %{public}d", pid);
        return ImageError::ERR_INNER;
    }

    int fd = open(TEMPLATE_MONITOR_PATH, O_RDWR, 0);
    if (fd < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetCheckpointRestoreError open file fail: %{public}s", strerror(errno));
        return ImageError::ERR_INNER;
    }
    FdGuard fdGuard(fd);

    struct HmCheckpointErrMsgS errMsg {
        .pid = pid,
        .type = CHECKPOINT_MONITOR_APP_TYPE
    };
    int32_t beginIndex = static_cast<int32_t>(checkpointName.size() - (CHECKPOINT_NAME_LEN - 1));
    beginIndex = beginIndex > 0 ? beginIndex : 0;
    std::size_t length = checkpointName.copy(errMsg.checkpointName, CHECKPOINT_NAME_LEN - 1, beginIndex);
    errMsg.checkpointName[length] = '\0';

    int ret = ioctl(fd, CHECKPOINT_IOCTL_GET_LAST_ERROR, &errMsg);
    if (ret < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetCheckpointRestoreError ioctl error: %{public}s", strerror(errno));
        return ImageError::ERR_INNER;
    }

    ImageError imageError = ImageError::ERR_INNER;
    switch (errMsg.errNo) {
        case CheckpointErrorType::CHECKPOINT_ERR_BINDER:
            imageError = ImageError::ERR_EXISTS_ILLEGAL_BINDER;
            break;
        case CheckpointErrorType::CHECKPOINT_ERR_PROCESS:
            imageError = ImageError::ERR_LAST_PROCESS_NOT_FULLY_EXITED;
            break;
        default:
            imageError = ImageError::ERR_INNER;
            break;
    }
    TAG_LOGE(AAFwkTag::APPMGR, "Kernel checkpoint error, pid:%{public}d, error:%{public}d, msg:%{public}s",
        pid, static_cast<int32_t>(imageError), errMsg.msg);

    return imageError;
}

void AppMgrServiceInner::SaveHyperSnapError(int32_t uid, HyperSnapErrorType errType, HyperSnapErrorCode code)
{
    if (errType != HyperSnapErrorType::CREATE_SNAPSHOT && errType != HyperSnapErrorType::FORK_FROM_SNAPSHOT) {
        TAG_LOGE(AAFwkTag::APPMGR, "SaveHyperSnapError invalid error type: %{public}d",
            static_cast<int32_t>(errType));
        return;
    }

    if (uid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "SaveHyperSnapError invalid uid: %{public}d", uid);
        return;
    }

    int64_t timeStamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::
        system_clock::now().time_since_epoch()).count();

    std::lock_guard<std::mutex> lock(hyperSnapErrorMutex_);
    switch (errType) {
        case HyperSnapErrorType::CREATE_SNAPSHOT:
            createSnapshotErrorMap_[uid] = { code, timeStamp };
            TAG_LOGD(AAFwkTag::APPMGR, "Saved CREATE_SNAPSHOT error, uid: %{public}d, code: %{public}d",
                uid, static_cast<int32_t>(code));
            break;
        case HyperSnapErrorType::FORK_FROM_SNAPSHOT:
            forkFromSnapshotErrorMap_[uid] = { code, timeStamp };
            TAG_LOGD(AAFwkTag::APPMGR, "Saved FORK_FROM_SNAPSHOT error, uid: %{public}d, code: %{public}d",
                uid, static_cast<int32_t>(code));
            break;
        default:
            break;
    }
}

int32_t AppMgrServiceInner::GetHyperSnapLastError(HyperSnapErrorType errType, HyperSnapErrorRecord& record)
{
    HITRACE_METER_NAME(HITRACE_TAG_APP, __PRETTY_FUNCTION__);
    if (errType != HyperSnapErrorType::CREATE_SNAPSHOT && errType != HyperSnapErrorType::FORK_FROM_SNAPSHOT) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetHyperSnapLastError invalid error type: %{public}d",
            static_cast<int32_t>(errType));
        return AAFwk::INVALID_PARAMETERS_ERR;
    }

    auto uid = IPCSkeleton::GetCallingUid();
    if (uid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "GetHyperSnapLastError invalid uid: %{public}d", uid);
        return ERR_INVALID_VALUE;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "GetHyperSnapLastError uid: %{public}d, type: %{public}d",
        uid, static_cast<int32_t>(errType));

    std::lock_guard<std::mutex> lock(hyperSnapErrorMutex_);
    auto& map = (errType == HyperSnapErrorType::CREATE_SNAPSHOT)
        ? createSnapshotErrorMap_
        : forkFromSnapshotErrorMap_;
    auto it = map.find(uid);

    if (it != map.end()) {
        record.code = it->second.code;
        record.msg = GetHyperSnapErrorMessage(it->second.code);
        record.occurTimeStamp = it->second.occurTimeStamp;
        TAG_LOGD(AAFwkTag::APPMGR, "Found error record, uid: %{public}d, code: %{public}d",
            uid, static_cast<int32_t>(record.code));
    } else {
        record.code = HyperSnapErrorCode::ERR_OK;
        record.msg = GetHyperSnapErrorMessage(HyperSnapErrorCode::ERR_OK);
        record.occurTimeStamp = 0;
        TAG_LOGD(AAFwkTag::APPMGR, "No error record found, uid: %{public}d", uid);
    }

    return ERR_OK;
}

void AppMgrServiceInner::ClearHyperSnapError(int32_t uid, HyperSnapErrorType errType)
{
    if (errType != HyperSnapErrorType::CREATE_SNAPSHOT && errType != HyperSnapErrorType::FORK_FROM_SNAPSHOT) {
        TAG_LOGE(AAFwkTag::APPMGR, "ClearHyperSnapError invalid error type: %{public}d",
            static_cast<int32_t>(errType));
        return;
    }

    if (uid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "ClearHyperSnapError invalid uid: %{public}d", uid);
        return;
    }

    std::lock_guard<std::mutex> lock(hyperSnapErrorMutex_);
    switch (errType) {
        case HyperSnapErrorType::CREATE_SNAPSHOT:
            createSnapshotErrorMap_.erase(uid);
            TAG_LOGD(AAFwkTag::APPMGR, "Cleared CREATE_SNAPSHOT error, uid: %{public}d", uid);
            break;
        case HyperSnapErrorType::FORK_FROM_SNAPSHOT:
            forkFromSnapshotErrorMap_.erase(uid);
            TAG_LOGD(AAFwkTag::APPMGR, "Cleared FORK_FROM_SNAPSHOT error, uid: %{public}d", uid);
            break;
        default:
            break;
    }
}

void AppMgrServiceInner::ClearHyperSnapError(int32_t uid)
{
    if (uid < 0) {
        TAG_LOGE(AAFwkTag::APPMGR, "ClearHyperSnapError invalid uid: %{public}d", uid);
        return;
    }

    TAG_LOGD(AAFwkTag::APPMGR, "ClearHyperSnapError uid: %{public}d", uid);

    std::lock_guard<std::mutex> lock(hyperSnapErrorMutex_);
    createSnapshotErrorMap_.erase(uid);
    forkFromSnapshotErrorMap_.erase(uid);
}

std::shared_ptr<LaunchServiceManager> AppMgrServiceInner::GetLaunchServiceManager()
{
    std::lock_guard<std::mutex> lock(launchServiceManagerMutex_);
    if (launchServiceManager_ == nullptr) {
        launchServiceManager_ = std::make_shared<LaunchServiceManager>(weak_from_this());
    }
    return launchServiceManager_;
}

int32_t AppMgrServiceInner::RegisterDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid)
{
    return GetLaunchServiceManager()->RegisterDaemon(descriptor, callerUid);
}

int32_t AppMgrServiceInner::UnregisterDaemon(
    const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid)
{
    return GetLaunchServiceManager()->UnregisterDaemon(descriptor, callerUid);
}

int32_t AppMgrServiceInner::StartDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid)
{
    return GetLaunchServiceManager()->StartDaemon(descriptor, callerUid);
}

int32_t AppMgrServiceInner::StopDaemon(const AbilityRuntime::LaunchServiceDescriptor &descriptor, int32_t callerUid)
{
    return GetLaunchServiceManager()->StopDaemon(descriptor, callerUid);
}

int32_t AppMgrServiceInner::GetLaunchServiceInformation(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
    AbilityRuntime::LaunchServiceInformation &information, int32_t callerUid)
{
    return GetLaunchServiceManager()->GetLaunchServiceInformation(descriptor, information, callerUid);
}

int32_t AppMgrServiceInner::GetAllRegisteredInformation(
    std::vector<AbilityRuntime::LaunchServiceInformation> &informations, int32_t userId, int32_t callerUserId)
{
    return GetLaunchServiceManager()->GetAllRegisteredInformation(informations, userId, callerUserId);
}

void AppMgrServiceInner::SetLaunchServicesEnabled(const std::string &bundleName, int32_t userId, int32_t appIndex,
    const std::vector<uint8_t> &token, bool enable, int32_t callerUid, std::function<void(int32_t)> completion)
{
    GetLaunchServiceManager()->SetLaunchServicesEnabled(
        bundleName, userId, appIndex, token, enable, callerUid, std::move(completion));
}

void AppMgrServiceInner::StartLaunchServicesAfterBoot()
{
    std::call_once(launchServicesBootFlag_, [this]() {
        // Boot start covers daemon services only; agents start on user first unlock.
        GetLaunchServiceManager()->StartLaunchServices("", Constants::ALL_USERID, Constants::INITIAL_APP_INDEX,
            true, LaunchServiceType::DAEMON);
    });
}

int32_t AppMgrServiceInner::RegisterLaunchServiceObserver(
    const sptr<AbilityRuntime::ILaunchServiceObserver> &observer, int32_t callerUid)
{
    return GetLaunchServiceManager()->RegisterLaunchServiceObserver(observer, callerUid);
}

int32_t AppMgrServiceInner::UnregisterLaunchServiceObserver(
    const sptr<AbilityRuntime::ILaunchServiceObserver> &observer)
{
    return GetLaunchServiceManager()->UnregisterLaunchServiceObserver(observer);
}

int32_t AppMgrServiceInner::RegisterLaunchServiceConnectionObserver(
    sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer, int32_t callerUid)
{
    return GetLaunchServiceManager()->RegisterLaunchServiceConnectionObserver(observer, callerUid);
}

int32_t AppMgrServiceInner::UnregisterLaunchServiceConnectionObserver(
    sptr<AbilityRuntime::ILaunchServiceConnectionObserver> observer)
{
    return GetLaunchServiceManager()->UnregisterLaunchServiceConnectionObserver(observer);
}

void AppMgrServiceInner::GetLaunchServiceConnectionDatas(
    std::vector<AbilityRuntime::LaunchServiceConnectionData> &datas)
{
    GetLaunchServiceManager()->GetLaunchServiceConnectionDatas(datas);
}

int32_t AppMgrServiceInner::GetAllRunningLaunchServiceProcesses(
    std::vector<AbilityRuntime::LaunchServiceProcessStateData> &processes)
{
    return GetLaunchServiceManager()->GetAllRunningLaunchServiceProcesses(processes);
}

void AppMgrServiceInner::StartLaunchServicesOnUserUnlock(int32_t userId)
{
    GetLaunchServiceManager()->StartLaunchServicesOnUserUnlock(userId);
}

void AppMgrServiceInner::StopUserLaunchServices(int32_t userId)
{
    GetLaunchServiceManager()->StopLaunchServicesByUser(userId, LaunchServiceType::AGENT);
}

int32_t AppMgrServiceInner::ConnectLaunchService(const AbilityRuntime::LaunchServiceDescriptor &descriptor,
    sptr<IRemoteObject> callback, int32_t callerUid, int32_t callerPid)
{
    return GetLaunchServiceManager()->ConnectLaunchService(descriptor, callback, callerUid, callerPid);
}

int32_t AppMgrServiceInner::DisconnectLaunchService(
    sptr<IRemoteObject> callback, int32_t callerUid, uint32_t callerTokenId)
{
    return GetLaunchServiceManager()->DisconnectLaunchService(callback, callerUid, callerTokenId);
}

int32_t AppMgrServiceInner::PublishLaunchService(sptr<IRemoteObject> scheduler, int32_t callerPid)
{
    return GetLaunchServiceManager()->PublishLaunchService(scheduler, callerPid);
}

int32_t AppMgrServiceInner::OnLaunchServiceStubReady(sptr<IRemoteObject> stub, int32_t callerPid)
{
    return GetLaunchServiceManager()->OnLaunchServiceStubReady(stub, callerPid);
}
} // namespace AppExecFwk
}  // namespace OHOS
