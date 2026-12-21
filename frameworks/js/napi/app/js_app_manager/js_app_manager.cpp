/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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

#include "js_app_manager.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "ability_business_error.h"
#include "ability_manager_client.h"
#include "ability_manager_interface.h"
#include "ability_runtime_error_util.h"
#include "app_mgr_interface.h"
#include "application_info.h"
#include "event_runner.h"
#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "ipc_skeleton.h"
#include "iservice_registry.h"
#include "js_app_foreground_state_observer.h"
#include "js_app_manager_utils.h"
#include "js_app_state_observer.h"
#ifdef SUPPORT_GRAPHICS
#include "js_ability_first_frame_state_observer.h"
#ifdef SUPPORT_SCREEN
#include "tokenid_kit.h"
#endif
#endif
#ifdef SUPPORT_SCREEN
#include "js_focused_application_observer.h"
#endif
#include "js_error_utils.h"
#include "js_runtime.h"
#include "js_runtime_utils.h"
#include "napi/native_api.h"
#include "napi_common_app_state_filter.h"
#include "napi_common_util.h"
#include "system_ability_definition.h"


namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr int32_t INDEX_ZERO = 0;
constexpr int32_t INDEX_ONE = 1;
constexpr int32_t INDEX_TWO = 2;
constexpr int32_t INDEX_THREE = 3;
constexpr size_t ARGC_ZERO = 0;
constexpr size_t ARGC_ONE = 1;
constexpr size_t ARGC_TWO = 2;
constexpr size_t ARGC_THREE = 3;
constexpr size_t ARGC_FOUR = 4;
constexpr const char* ON_OFF_TYPE = "applicationState";
constexpr const char* ON_OFF_TYPE_APP_FOREGROUND_STATE = "appForegroundState";
constexpr const char* ON_OFF_TYPE_ABILITY_FIRST_FRAME_STATE = "abilityFirstFrameState";

struct ObserverFilterKey {
    std::vector<std::string> bundleNameList;
    uint32_t callbacks = 0;
    uint32_t bundleTypes = 0;
    uint32_t appStateTypes = 0;
    uint32_t processStateTypes = 0;
    uint32_t abilityStateTypes = 0;
    bool isUsingFilter = false;

    bool operator<(const ObserverFilterKey& other) const
    {
        if (isUsingFilter != other.isUsingFilter) {
            return isUsingFilter < other.isUsingFilter;
        }
        if (callbacks != other.callbacks) {
            return callbacks < other.callbacks;
        }
        if (bundleTypes != other.bundleTypes) {
            return bundleTypes < other.bundleTypes;
        }
        if (appStateTypes != other.appStateTypes) {
            return appStateTypes < other.appStateTypes;
        }
        if (processStateTypes != other.processStateTypes) {
            return processStateTypes < other.processStateTypes;
        }
        if (abilityStateTypes != other.abilityStateTypes) {
            return abilityStateTypes < other.abilityStateTypes;
        }
        return bundleNameList < other.bundleNameList;
    }
};

class JsAppManager final {
public:
    JsAppManager(sptr<OHOS::AppExecFwk::IAppMgr> appManager,
        sptr<OHOS::AAFwk::IAbilityManager> abilityManager) : appManager_(appManager),
        abilityManager_(abilityManager) {}
    ~JsAppManager()
    {
        TAG_LOGI(AAFwkTag::APPMGR, "set valid false");
        for (auto &item : observersByKey_) {
            if (item.second != nullptr) {
                item.second->SetValid(false);
            }
        }
        if (observerForeground_ != nullptr) {
            observerForeground_->SetValid(false);
        }
#ifdef SUPPORT_SCREEN
        if (observerFocusedApp_ != nullptr) {
            observerFocusedApp_->SetValid(false);
        }
#endif
    }

    static void Finalizer(napi_env env, void* data, void* hint)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "finalizer called");
        std::unique_ptr<JsAppManager>(static_cast<JsAppManager*>(data));
    }

    static napi_value On(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnOn);
    }

    static napi_value Off(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnOff);
    }

    static napi_value GetForegroundApplications(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetForegroundApplications);
    }

    static napi_value GetRunningProcessInformation(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetRunningProcessInformation);
    }

    static napi_value GetRunningProcessInformationByBundleType(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetRunningProcessInformationByBundleType);
    }

    static napi_value IsRunningInStabilityTest(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnIsRunningInStabilityTest);
    }

    static napi_value GetRunningMultiAppInfo(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetRunningMultiAppInfo);
    }

    static napi_value KillProcessWithAccount(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnKillProcessWithAccount);
    }

    static napi_value KillProcessWithAccountSafely(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnKillProcessWithAccountSafely);
    }

    static napi_value KillProcessesInBatch(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnKillProcessesInBatch);
    }

    static napi_value KillProcessesByBundleName(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnKillProcessesByBundleName);
    }

    static napi_value ClearUpApplicationData(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnClearUpApplicationData);
    }

    static napi_value ClearUpAppData(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnClearUpAppData);
    }

    static napi_value TerminateMission(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnTerminateMission);
    }

    static napi_value IsSharedBundleRunning(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnIsSharedBundleRunning);
    }

    static napi_value GetAppMemorySize(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetAppMemorySize);
    }

    static napi_value IsRamConstrainedDevice(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnIsRamConstrainedDevice);
    }

    static napi_value GetProcessMemoryByPid(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetProcessMemoryByPid);
    }

    static napi_value GetRunningProcessInfoByBundleName(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetRunningProcessInfoByBundleName);
    }

    static napi_value IsApplicationRunning(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnIsApplicationRunning);
    }

    static napi_value IsAppRunning(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnIsAppRunning);
    }

    static napi_value GetSupportedProcessCachePids(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetSupportedProcessCachePids);
    }

    static napi_value SetKeepAliveForBundle(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnSetKeepAliveForBundle);
    }

    static napi_value GetKeepAliveBundles(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetKeepAliveBundles);
    }

    static napi_value SetKeepAliveForAppServiceExtension(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnSetKeepAliveForAppServiceExtension);
    }

    static napi_value GetKeepAliveAppServiceExtensions(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnGetKeepAliveAppServiceExtensions);
    }

#ifdef SUPPORT_SCREEN
    static bool CheckCallerIsSystemApp()
    {
        auto selfToken = IPCSkeleton::GetSelfTokenID();
        if (!Security::AccessToken::TokenIdKit::IsSystemAppByFullTokenID(selfToken)) {
            return false;
        }
        return true;
    }
#endif

    static bool IsParasNullOrUndefined(napi_env env, const napi_value& para)
    {
        return AppExecFwk::IsTypeForNapiValue(env, para, napi_null) ||
            AppExecFwk::IsTypeForNapiValue(env, para, napi_undefined);
    }

    static bool IsJSFunctionExist(napi_env env, const napi_value para, const std::string& methodName)
    {
        if (para == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null param");
            return false;
        }
        napi_ref ref = nullptr;
        napi_create_reference(env, para, 1, &ref);
        NativeReference* nativeReference = reinterpret_cast<NativeReference *>(ref);
        auto object = nativeReference->GetNapiValue();
        napi_value method = nullptr;
        napi_get_named_property(env, object, methodName.c_str(), &method);
        if (method == nullptr) {
            napi_delete_reference(env, ref);
            TAG_LOGE(AAFwkTag::APPMGR, "null method");
            return false;
        }
        if (!AppExecFwk::IsTypeForNapiValue(env, method, napi_function)) {
            napi_delete_reference(env, ref);
            TAG_LOGE(AAFwkTag::APPMGR, "invalid type");
            return false;
        }
        napi_delete_reference(env, ref);
        return true;
    }

    static napi_value PreloadApplication(napi_env env, napi_callback_info info)
    {
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, OnPreloadApplication);
    }

    static napi_value OnFocusedApplicationChanged(napi_env env, napi_callback_info info)
    {
#ifdef SUPPORT_SCREEN
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, HandleOnFocusedApplicationChanged);
#else
        TAG_LOGE(AAFwkTag::APPMGR, "not support");
        ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
            "Connect to system server failed. The current device does not support screen capability.");
        return CreateJsUndefined(env);
#endif
    }

    static napi_value OffFocusedApplicationChanged(napi_env env, napi_callback_info info)
    {
#ifdef SUPPORT_SCREEN
        GET_CB_INFO_AND_CALL(env, info, JsAppManager, HandleOffFocusedApplicationChanged);
#else
        TAG_LOGE(AAFwkTag::APPMGR, "not support");
        ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
            "Connect to system server failed. The current device does not support screen capability.");
        return CreateJsUndefined(env);
#endif
    }

private:
    sptr<OHOS::AppExecFwk::IAppMgr> appManager_ = nullptr;
    sptr<OHOS::AAFwk::IAbilityManager> abilityManager_ = nullptr;
    std::map<ObserverFilterKey, sptr<JSAppStateObserver>> observersByKey_;
    std::map<int32_t, ObserverFilterKey> observerIdToKey_;
    sptr<JSAppStateObserver> observerSync_ = nullptr;
    sptr<JSAppForegroundStateObserver> observerForeground_ = nullptr;
#ifdef SUPPORT_SCREEN
    sptr<JSFocusedApplicationObserver> observerFocusedApp_ = nullptr;
#endif
    std::atomic<uint32_t> serialNumber_ = 0;
    std::mutex observerMtx_;

    napi_value OnOn(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        std::string type = ParseParamType(env, argc, argv);
        if (type == ON_OFF_TYPE_APP_FOREGROUND_STATE) {
            return OnOnForeground(env, argc, argv);
        } else if (type == ON_OFF_TYPE_ABILITY_FIRST_FRAME_STATE) {
#ifdef SUPPORT_SCREEN
            return OnOnAbilityFirstFrameState(env, argc, argv);
#else
            TAG_LOGE(AAFwkTag::APPMGR, "not support");
            return CreateJsUndefined(env);
#endif
        }

        return OnOnOld(env, argc, argv);
    }

    napi_value OnOnOld(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) { // support 2 or 3 params, if > 3 params, ignore other params
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        if (!CheckOnOffType(env, argc, argv)) {
            ThrowInvalidParamError(env, "Parse param type failed, must be a string,"
                "value must be applicationState, appForegroundState or abilityFirstFrameState.");
            return CreateJsUndefined(env);
        }

        if (appManager_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null appMgr_");
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE));
            return CreateJsUndefined(env);
        }
        std::vector<std::string> bundleNameList;
        OHOS::AppExecFwk::AppStateFilter appStateFilter = OHOS::AppExecFwk::AppStateFilter();
        bool isUsingFilter = false;
        if (argc > ARGC_TWO) {
            bool isArray = true;
            if (napi_is_array(env, argv[INDEX_TWO], &isArray) != napi_ok) {
                TAG_LOGE(AAFwkTag::APPMGR, "judge array failed");
                ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::OPERATION_FAILED));
                return CreateJsUndefined(env);
            }
            if (isArray) {
                if (!AppExecFwk::UnwrapArrayStringFromJS(env, argv[INDEX_TWO], bundleNameList)) {
                    ThrowInvalidParamError(env, "Parse bundleNameList failed, must be a string array.");
                    return CreateJsUndefined(env);
                }
            } else {
                if (!AppExecFwk::UnwrapAppStateFilterFromJS(env, argv[INDEX_TWO], appStateFilter)) {
                    ThrowInvalidParamError(env, "Parse appStateFilter failed, value must be a combination of "
                    "values selected from enum FilterBundleType, FilterAppStateType, FilterProcessStateType "
                    "FilterAbilityStateType and FilterCallback.");
                    return CreateJsUndefined(env);
                }
                isUsingFilter = true;
            }
        }
        std::sort(bundleNameList.begin(), bundleNameList.end());
        bundleNameList.erase(std::unique(bundleNameList.begin(), bundleNameList.end()), bundleNameList.end());

        ObserverFilterKey key;
        key.bundleNameList = bundleNameList;
        key.callbacks = static_cast<uint32_t>(appStateFilter.callbacks);
        key.bundleTypes = static_cast<uint32_t>(appStateFilter.bundleTypes);
        key.appStateTypes = static_cast<uint32_t>(appStateFilter.appStateTypes);
        key.processStateTypes = static_cast<uint32_t>(appStateFilter.processStateTypes);
        key.abilityStateTypes = static_cast<uint32_t>(appStateFilter.abilityStateTypes);
        key.isUsingFilter = isUsingFilter;

        int64_t observerId = serialNumber_.fetch_add(1, std::memory_order_relaxed);
        int32_t ret = 0;
        bool memoryAllocFailed = false;
        {
            std::lock_guard<std::mutex> lock(observerMtx_);
            auto it = observersByKey_.find(key);
            if (it == observersByKey_.end()) {
                sptr<JSAppStateObserver> observer = new (std::nothrow) JSAppStateObserver(env);
                if (observer == nullptr) {
                    memoryAllocFailed = true;
                } else {
                    ret = appManager_->RegisterApplicationStateObserverWithFilter(observer,
                        bundleNameList, appStateFilter, isUsingFilter);
                    if (ret == 0) {
                        observer->AddJsObserverObject(observerId, argv[INDEX_ONE]);
                        observersByKey_[key] = observer;
                    }
                }
            } else {
                it->second->AddJsObserverObject(observerId, argv[INDEX_ONE]);
            }
            if (ret == 0 && !memoryAllocFailed) {
                observerIdToKey_[observerId] = key;
            }
        }
        if (memoryAllocFailed) {
            TAG_LOGE(AAFwkTag::APPMGR, "null observer");
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED));
            return CreateJsUndefined(env);
        }
        if (ret != 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "err:%{public}d", ret);
            napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
            GetInnerErrorMsg(AbilityInnerErrorMsg::REGISTER_OBSERVER_FAILED)));
            return CreateJsUndefined(env);
        }
        return CreateJsValue(env, observerId);
    }

    napi_value OnOnForeground(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ONE], napi_object)) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid param");
            ThrowInvalidParamError(env, "Parse param observer failed, must be a AppForegroundStateObserver.");
            return CreateJsUndefined(env);
        }
        if (observerForeground_ == nullptr) {
            observerForeground_ = new (std::nothrow) JSAppForegroundStateObserver(env);
        }

        if (appManager_ == nullptr || observerForeground_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null appMgr or observer");
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED));
            return CreateJsUndefined(env);
        }

        if (observerForeground_->IsEmpty()) {
            int32_t ret = appManager_->RegisterAppForegroundStateObserver(observerForeground_);
            if (ret != NO_ERROR) {
                TAG_LOGE(AAFwkTag::APPMGR, "err: %{public}d", ret);
                napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::REGISTER_OBSERVER_FAILED)));
                return CreateJsUndefined(env);
            }
        }
        observerForeground_->AddJsObserverObject(argv[INDEX_ONE]);
        return CreateJsUndefined(env);
    }

#ifdef SUPPORT_SCREEN
    napi_value HandleOnFocusedApplicationChanged(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ZERO], napi_object)) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid param");
            ThrowInvalidParamError(env, "Parse param observer failed, must be a AppFocusedApplicationObserver.");
            return CreateJsUndefined(env);
        }
        if (observerFocusedApp_ == nullptr) {
            observerFocusedApp_ = new (std::nothrow) JSFocusedApplicationObserver(env);
        }
        if (appManager_ == nullptr || observerFocusedApp_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null appMgr or observer, error code: %{public}d",
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER));
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                "Connect to system server failed. The app manager service is unavailable. Try again later.");
            return CreateJsUndefined(env);
        }
        if (observerFocusedApp_->IsEmpty()) {
            int32_t ret = appManager_->RegisterFocusedApplicationObserver(observerFocusedApp_);
            if (ret != NO_ERROR) {
                TAG_LOGE(AAFwkTag::APPMGR, "err: %{public}d", ret);
                napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::REGISTER_OBSERVER_FAILED)));
                return CreateJsUndefined(env);
            }
        }
        int32_t observerId = static_cast<int32_t>(serialNumber_++);
        observerFocusedApp_->AddJsObserverObjectWithId(observerId, argv[INDEX_ZERO]);
        TAG_LOGI(AAFwkTag::APPMGR, "observerId: %{public}d", observerId);
        return CreateJsValue(env, observerId);
    }

    napi_value HandleOffFocusedApplicationChanged(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ZERO], napi_number)) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid param");
            ThrowInvalidParamError(env, "Parse param observerId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        if (appManager_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null appMgr, error code: %{public}d",
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER));
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                "Connect to system server failed. The app manager service is unavailable. Try again later.");
            return CreateJsUndefined(env);
        }
        if (observerFocusedApp_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "observer does not exist, no observer registered, error code: %{public}d",
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_OBSERVER_NOT_FOUND));
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_OBSERVER_NOT_FOUND),
                "The observer does not exist. No observer has been registered for the current application.");
            return CreateJsUndefined(env);
        }
        int32_t observerId = 0;
        if (napi_get_value_int32(env, argv[INDEX_ZERO], &observerId) != napi_ok) {
            TAG_LOGE(AAFwkTag::APPMGR, "parse observerId failed");
            ThrowInvalidParamError(env, "Parse param observerId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        bool isExist = observerFocusedApp_->RemoveJsObserverObjectById(observerId);
        if (!isExist) {
            TAG_LOGE(AAFwkTag::APPMGR, "observer does not exist: %{public}d", observerId);
            napi_throw(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_OBSERVER_NOT_FOUND), "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::UNREGISTER_OBSERVER_FAILED)));
            return CreateJsUndefined(env);
        }
        if (observerFocusedApp_->IsEmpty()) {
            int32_t ret = appManager_->UnregisterFocusedApplicationObserver(observerFocusedApp_);
            if (ret != NO_ERROR) {
                TAG_LOGE(AAFwkTag::APPMGR, "err: %{public}d, error code: %{public}d.", ret,
                    static_cast<int32_t>(GetJsErrorCodeByNativeError(ret)));
                napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::UNREGISTER_OBSERVER_FAILED)));
                return CreateJsUndefined(env);
            }
        }
        return CreateJsUndefined(env);
    }
#endif

    napi_value OnOff(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        std::string type = ParseParamType(env, argc, argv);
        if (type == ON_OFF_TYPE_APP_FOREGROUND_STATE) {
            return OnOffForeground(env, argc, argv);
        } else if (type == ON_OFF_TYPE_ABILITY_FIRST_FRAME_STATE) {
#ifdef SUPPORT_SCREEN
            return OnOffAbilityFirstFrameState(env, argc, argv);
#else
            TAG_LOGE(AAFwkTag::APPMGR, "not support");
            return CreateJsUndefined(env);
#endif
        }

        return OnOffOld(env, argc, argv);
    }

#ifdef SUPPORT_SCREEN
    napi_value OnOnAbilityFirstFrameState(napi_env env, size_t argc, napi_value *argv)
    {
        if (!CheckCallerIsSystemApp()) {
            TAG_LOGE(AAFwkTag::APPMGR, "Non-system app");
            ThrowError(env, AbilityErrorCode::ERROR_CODE_NOT_SYSTEM_APP);
            return CreateJsUndefined(env);
        }
        JSAbilityFirstFrameStateObserverManager::GetInstance()->Init(env);
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ONE], napi_object) ||
            !IsJSFunctionExist(env, argv[INDEX_ONE], "onAbilityFirstFrameDrawn")) {
            TAG_LOGE(AAFwkTag::APPMGR, "Invalid param");
            ThrowInvalidParamError(env, "Parse param observer failed, must be a AbilityFirstFrameStateObserver.");
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (argc == ARGC_THREE) {
            if (!IsParasNullOrUndefined(env, argv[INDEX_TWO]) &&
                (!ConvertFromJsValue(env, argv[INDEX_TWO], bundleName) || bundleName.empty())) {
                TAG_LOGE(AAFwkTag::APPMGR, "get bundleName error or empty");
                ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
                return CreateJsUndefined(env);
            }
        }

        sptr<JSAbilityFirstFrameStateObserver> observer = new (std::nothrow) JSAbilityFirstFrameStateObserver(env);
        if (abilityManager_ == nullptr || observer == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null abilityMgr_ or observer");
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED));
            return CreateJsUndefined(env);
        }

        if (JSAbilityFirstFrameStateObserverManager::GetInstance()->IsObserverObjectExist(argv[INDEX_ONE])) {
            TAG_LOGE(AAFwkTag::APPMGR, "observer exist");
            return CreateJsUndefined(env);
        }
        int32_t ret = abilityManager_->RegisterAbilityFirstFrameStateObserver(observer, bundleName);
        if (ret != NO_ERROR) {
            TAG_LOGE(AAFwkTag::APPMGR, "err: %{public}d", ret);
            napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::REGISTER_OBSERVER_FAILED)));
            return CreateJsUndefined(env);
        }
        observer->SetJsObserverObject(argv[INDEX_ONE]);
        JSAbilityFirstFrameStateObserverManager::GetInstance()->AddJSAbilityFirstFrameStateObserver(observer);
        return CreateJsUndefined(env);
    }

    napi_value OnOffAbilityFirstFrameState(napi_env env, size_t argc, napi_value *argv)
    {
        if (!CheckCallerIsSystemApp()) {
            TAG_LOGE(AAFwkTag::APPMGR, "Non-system app");
            ThrowError(env, AbilityErrorCode::ERROR_CODE_NOT_SYSTEM_APP);
            return CreateJsUndefined(env);
        }
        JSAbilityFirstFrameStateObserverManager::GetInstance()->Init(env);
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (argc == ARGC_TWO) {
            if (!IsParasNullOrUndefined(env, argv[INDEX_ONE]) &&
                (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ONE], napi_object) ||
                !IsJSFunctionExist(env, argv[INDEX_ONE], "onAbilityFirstFrameDrawn"))) {
                TAG_LOGE(AAFwkTag::APPMGR, "Invalid param");
                ThrowInvalidParamError(env, "Parse param observer failed, must be a AbilityFirstFrameStateObserver.");
                return CreateJsUndefined(env);
            }
        }

        if (argc == ARGC_ONE || (argc == ARGC_TWO && IsParasNullOrUndefined(env, argv[INDEX_ONE]))) {
            TAG_LOGI(AAFwkTag::APPMGR, "SubEvent op=off_all kit=AbilityKit event=abilityFirstFrameState");
            JSAbilityFirstFrameStateObserverManager::GetInstance()->RemoveAllJsObserverObjects(abilityManager_);
        } else if (argc == ARGC_TWO) {
            JSAbilityFirstFrameStateObserverManager::GetInstance()->RemoveJsObserverObject(abilityManager_,
                argv[INDEX_ONE]);
        }
        return CreateJsUndefined(env);
    }
#endif

    // Detach a registered observerId from the observer maps under observerMtx_.
    // Returns true when the observerId was found and detached; false otherwise.
    // On success 'observer' receives the owning observer and 'needUnregister' tells
    // whether that observer has no remaining JS callbacks and must be unregistered
    // from AppMgr. The critical section performs no error-reporting NAPI calls;
    // callers must do NAPI error reporting outside the lock.
    bool DetachObserver(int32_t observerId, sptr<JSAppStateObserver>& observer, bool& needUnregister)
    {
        needUnregister = false;
        std::lock_guard<std::mutex> lock(observerMtx_);
        auto keyIt = observerIdToKey_.find(observerId);
        if (keyIt == observerIdToKey_.end()) {
            return false;
        }
        ObserverFilterKey key = keyIt->second;
        auto obsIt = observersByKey_.find(key);
        if (obsIt == observersByKey_.end() || obsIt->second == nullptr) {
            return false;
        }
        observer = obsIt->second;
        if (!observer->FindObserverByObserverId(observerId)) {
            return false;
        }
        observer->RemoveJsObserverObject(observerId);
        observerIdToKey_.erase(observerId);
        if (observer->GetJsObserverMapSize() == 0) {
            observersByKey_.erase(key);
            needUnregister = true;
        }
        return true;
    }

    napi_value OnOffOld(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (!CheckOnOffType(env, argc, argv)) {
            ThrowInvalidParamError(env, "Parse param type failed, must be a string,"
                "value must be applicationState, appForegroundState or abilityFirstFrameState.");
            return CreateJsUndefined(env);
        }

        int32_t observerId = -1;
        napi_get_value_int32(env, argv[INDEX_ONE], &observerId);
        sptr<JSAppStateObserver> observer = nullptr;
        bool needUnregister = false;
        if (!DetachObserver(observerId, observer, needUnregister)) {
            TAG_LOGE(AAFwkTag::APPMGR, "not find observer:%{public}d", observerId);
            ThrowInvalidParamError(env, "not find observerId.");
            return CreateJsUndefined(env);
        }
        TAG_LOGD(AAFwkTag::APPMGR, "find observer exist:%{public}d", observerId);
        napi_value lastParam = (argc > ARGC_TWO) ? argv[INDEX_TWO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [appManager = appManager_, observer, needUnregister,
            env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (task == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null task");
                return;
            }
            if (appManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::OPERATION_FAILED)));
                delete task;
                return;
            }
            int32_t ret = 0;
            if (needUnregister) {
                ret = appManager->UnregisterApplicationStateObserver(observer);
            }
            if (ret != 0) {
                TAG_LOGE(AAFwkTag::APPMGR, "err:%{public}d", ret);
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::UNREGISTER_OBSERVER_FAILED)));
                delete task;
                return;
            }
            TAG_LOGI(AAFwkTag::APPMGR, "unregister success");
            task->ResolveWithNoError(env, CreateJsUndefined(env));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::OPERATION_FAILED)));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnOffForeground(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (observerForeground_ == nullptr || appManager_ == nullptr) {
            TAG_LOGE(AAFwkTag::APPMGR, "null observer or appMgr");
            ThrowError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::OPERATION_FAILED));
            return CreateJsUndefined(env);
        }
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Not enough params when off.");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        if (argc == ARGC_ONE) {
            TAG_LOGI(AAFwkTag::APPMGR, "SubEvent op=off_all kit=AbilityKit event=appForegroundState");
            observerForeground_->RemoveAllJsObserverObjects();
        } else if (argc == ARGC_TWO) {
            if (!AppExecFwk::IsTypeForNapiValue(env, argv[INDEX_ONE], napi_object)) {
                TAG_LOGE(AAFwkTag::APPMGR, "Invalid param.");
                ThrowInvalidParamError(env, "Parse param observer failed, must be a AppForegroundStateObserver.");
                return CreateJsUndefined(env);
            }
            observerForeground_->RemoveJsObserverObject(argv[INDEX_ONE]);
        }
        if (observerForeground_->IsEmpty()) {
            int32_t ret = appManager_->UnregisterAppForegroundStateObserver(observerForeground_);
            if (ret != NO_ERROR) {
                TAG_LOGE(AAFwkTag::APPMGR, "err: %{public}d.", ret);
                napi_throw(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::UNREGISTER_OBSERVER_FAILED)));
                return CreateJsUndefined(env);
            }
        }
        return CreateJsUndefined(env);
    }

    napi_value OnGetForegroundApplications(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");

        napi_value lastParam = (argc > ARGC_ZERO) ? argv[INDEX_ZERO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            std::vector<AppExecFwk::AppStateData> list;
            int32_t ret = appManager->GetForegroundApplications(list);
            if (ret == 0) {
                TAG_LOGD(AAFwkTag::APPMGR, "success");
                task->ResolveWithNoError(env, CreateJsAppStateDataArray(env, list));
            } else {
                TAG_LOGE(AAFwkTag::APPMGR, "err:%{public}d", ret);
                task->Reject(env, CreateJsError(env, GetJsErrorCodeByNativeError(ret)));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnGetRunningProcessInformation(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");

        napi_value lastParam = (argc > ARGC_ZERO) ? argv[INDEX_ZERO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            std::vector<AppExecFwk::RunningProcessInfo> infos;
            auto ret = appManager->GetAllRunningProcesses(infos);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsRunningProcessInfoArray(env, infos));
            } else {
                task->Reject(env, CreateJsError(env, GetJsErrorCodeByNativeError(ret)));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnGetRunningMultiAppInfo(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
#ifdef SUPPORT_SCREEN
        if (!CheckCallerIsSystemApp()) {
            TAG_LOGE(AAFwkTag::APPMGR, "Non-system app");
            ThrowError(env, AbilityErrorCode::ERROR_CODE_NOT_SYSTEM_APP);
            return CreateJsUndefined(env);
        }
#endif
        // only support 1 params
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName) || bundleName.empty()) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName failed");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        auto info = std::make_shared<RunningMultiAppInfo>();
        auto innerErrorCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute =
            [appManager = appManager_, bundleName, innerErrorCode, info]() {
                if (appManager == nullptr) {
                    TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                    *innerErrorCode = static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER);
                    return;
                }
                *innerErrorCode = appManager->GetRunningMultiAppInfoByBundleName(bundleName, *info);
            };
        NapiAsyncTask::CompleteCallback complete =
            [innerErrorCode, info](napi_env env, NapiAsyncTask &task, int32_t status) {
                if (*innerErrorCode == ERR_OK) {
                    task.ResolveWithNoError(env, CreateJsRunningMultiAppInfo(env, *info));
                } else {
                    task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrorCode));
                }
            };
        napi_value lastParam = nullptr;
        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("JSAppManager::OnGetRunningMultiAppInfo",
            env, CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnGetRunningProcessInformationByBundleType(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        int32_t bundleType = -1;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleType)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleType error");
            ThrowInvalidParamError(env, "Parse param bundleType failed, must be a BundleType.");
            return CreateJsUndefined(env);
        }
        if (bundleType < 0) {
            TAG_LOGE(AAFwkTag::APPMGR, "bundle type:%{public}d", bundleType);
            ThrowInvalidParamError(env, "Parse param bundleType failed, must not be less then zero.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = (argc > ARGC_ONE) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [appManager = appManager_, bundleType, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            std::vector<AppExecFwk::RunningProcessInfo> infos;
            auto ret = appManager->GetRunningProcessesByBundleType(
                static_cast<AppExecFwk::BundleType>(bundleType), infos);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsRunningProcessInfoArray(env, infos));
            } else {
                task->Reject(env, CreateJsError(env, GetJsErrorCodeByNativeError(ret)));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnIsRunningInStabilityTest(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        napi_value lastParam = (argc > ARGC_ZERO) ? argv[INDEX_ZERO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [abilityManager = abilityManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (abilityManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null abilityMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            bool ret = abilityManager->IsRunningInStabilityTest();
            TAG_LOGD(AAFwkTag::APPMGR, "result:%{public}d", ret);
            task->ResolveWithNoError(env, CreateJsValue(env, ret));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    static void OnKillProcessesByBundleNameInner(std::string bundleName, bool clearPageStack, int32_t appIndex,
        sptr<OHOS::AAFwk::IAbilityManager> abilityManager, napi_env env, NapiAsyncTask *task)
    {
        HandleScope handleScope(env);
        if (abilityManager == nullptr) {
            TAG_LOGW(AAFwkTag::APPMGR, "null abilityMgr");
            task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
            return;
        }
        auto ret = abilityManager->KillProcess(bundleName, clearPageStack, appIndex);
        if (ret == 0) {
            task->ResolveWithNoError(env, CreateJsUndefined(env));
        } else {
            task->Reject(env, CreateJsErrorByNativeErr(env, ret, "kill process failed."));
        }
    }

    napi_value OnKillProcessesByBundleName(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName error");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        bool clearPageStack = true;
        bool hasClearPageStack = false;
        if (argc > ARGC_ONE && ConvertFromJsValue(env, argv[INDEX_ONE], clearPageStack)) {
            hasClearPageStack = true;
        }
        int32_t appIndex = 0;
        if (hasClearPageStack && argc == ARGC_THREE && !ConvertFromJsValue(env, argv[INDEX_TWO], appIndex)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get appIndex failed");
            ThrowInvalidParamError(env, "Parse param appIndex failed, must be a number.");
            return CreateJsUndefined(env);
        }
        TAG_LOGI(AAFwkTag::APPMGR,
            "kill [%{public}s], hasClearPageStack [%{public}d], clearPageStack [%{public}d],appIndex [%{public}d]",
            bundleName.c_str(), hasClearPageStack, clearPageStack, appIndex);
        napi_value lastParam = (argc == ARGC_TWO && !hasClearPageStack) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [bundleName, clearPageStack, appIndex, abilityManager = abilityManager_,
            env, task = napiAsyncTask.get()]() {
            OnKillProcessesByBundleNameInner(bundleName, clearPageStack, appIndex, abilityManager, env, task);
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnClearUpApplicationData(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "arguments mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName) || bundleName.empty()) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName failed");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = (argc == ARGC_TWO) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [bundleName, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            auto ret = appManager->ClearUpApplicationData(bundleName, 0);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsUndefined(env));
            } else if (ret == AAFwk::CHECK_PERMISSION_FAILED || ret == AAFwk::ERR_NOT_SYSTEM_APP) {
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "clear up application failed."));
            } else {
                task->Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "clear up application failed."));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnClearUpAppData(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "arguments mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName) || bundleName.empty()) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName failed");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string");
            return CreateJsUndefined(env);
        }
        int32_t appCloneIndex = 0;
        if (argc > ARGC_ONE && !ConvertFromJsValue(env, argv[1], appCloneIndex)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Get appCloneIndex wrong");
            ThrowInvalidParamError(env, "Parse param appCloneIndex failed, must be a string");
            return CreateJsUndefined(env);
        }

        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, nullptr, &result);
        auto asyncTask = [bundleName, appCloneIndex, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            auto ret = appManager->ClearUpApplicationData(bundleName, appCloneIndex);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsUndefined(env));
            } else {
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "clear up application failed."));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnTerminateMission(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "call");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        int32_t missionId = 0;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], missionId)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get missionId wrong");
            ThrowInvalidParamError(env, "Parse param missionId failed, must be a number.");
            return CreateJsUndefined(env);
        }

        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, nullptr, &result);
        auto asyncTask = [missionId, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            auto amsClient = AAFwk::AbilityManagerClient::GetInstance();
            if (amsClient == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null amsClient");
                task->Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            auto ret = amsClient->TerminateMission(missionId);
            (ret == ERR_OK) ? task->ResolveWithNoError(env, CreateJsUndefined(env)) :
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::TERMINATE_MISSION_FAILED)));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::OPERATION_FAILED)));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnIsSharedBundleRunning(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName wrong");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }

        uint32_t versionCode = 0;
        if (!ConvertFromJsValue(env, argv[1], versionCode)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get versionCode failed");
            ThrowInvalidParamError(env, "Parse param versionCode failed, must be a number.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = (argc == ARGC_THREE) ? argv[INDEX_TWO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [bundleName, versionCode, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            bool ret = appManager->IsSharedBundleRunning(bundleName, versionCode);
            TAG_LOGD(AAFwkTag::APPMGR, "result:%{public}d", ret);
            task->ResolveWithNoError(env, CreateJsValue(env, ret));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnKillProcessWithAccount(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse bundleName failed");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        int32_t accountId = -1;
        if (!ConvertFromJsValue(env, argv[INDEX_ONE], accountId)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse userId failed");
            ThrowInvalidParamError(env, "Parse param accountId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        bool clearPageStack = true;
        bool hasClearPageStack = false;
        if (argc > ARGC_TWO && ConvertFromJsValue(env, argv[INDEX_TWO], clearPageStack)) {
            hasClearPageStack = true;
        }
        int32_t appIndex = 0;
        if (hasClearPageStack && argc == ARGC_FOUR && !ConvertFromJsValue(env, argv[INDEX_THREE], appIndex)) {
            ThrowInvalidParamError(env, "Parse param appIndex failed, must be a number.");
            return CreateJsUndefined(env);
        }
        TAG_LOGI(AAFwkTag::APPMGR,
            "kill [%{public}s], hasClearPageStack [%{public}d], clearPageStack [%{public}d],appIndex [%{public}d]",
            bundleName.c_str(), hasClearPageStack, clearPageStack, appIndex);
        napi_value lastParam = (argc == ARGC_THREE && !hasClearPageStack) ? argv[INDEX_TWO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [appManager = appManager_, bundleName, appIndex, accountId, clearPageStack,
            env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr || appManager->GetAmsMgr() == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr or amsMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            auto ret = appManager->GetAmsMgr()->KillProcessWithAccount(bundleName, accountId, clearPageStack, appIndex);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsUndefined(env));
            } else {
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "Kill processes failed."));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value CreateKillProcessWithAccountSafelyTask(napi_env env, const std::string &bundleName,
        int32_t accountId, bool clearPageStack, int32_t appIndex)
    {
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, nullptr, &result);
        auto asyncTask = [appManager = appManager_, bundleName, accountId, clearPageStack, appIndex,
            env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr || appManager->GetAmsMgr() == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr or amsMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            auto ret = appManager->GetAmsMgr()->KillProcessWithAccountSafely(
                bundleName, accountId, clearPageStack, appIndex);
            if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsUndefined(env));
            } else {
                task->Reject(env, CreateJsErrorByNativeErr(env, ret, "Kill processes safely failed."));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnKillProcessWithAccountSafely(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_THREE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse bundleName failed");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        int32_t accountId = -1;
        if (!ConvertFromJsValue(env, argv[INDEX_ONE], accountId)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse userId failed");
            ThrowInvalidParamError(env, "Parse param accountId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        bool clearPageStack = false;
        if (!ConvertFromJsValue(env, argv[INDEX_TWO], clearPageStack)) {
            ThrowInvalidParamError(env, "Parse param clearPageStack failed, must be a boolean.");
            return CreateJsUndefined(env);
        }
        int32_t appIndex = 0;
        if (argc > ARGC_THREE && !ConvertFromJsValue(env, argv[INDEX_THREE], appIndex)) {
            ThrowInvalidParamError(env, "Parse param appIndex failed, must be a number.");
            return CreateJsUndefined(env);
        }
        return CreateKillProcessWithAccountSafelyTask(
            env, bundleName, accountId, clearPageStack, appIndex);
    }

    napi_value OnKillProcessesInBatch(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::vector<int32_t> pids;
        if (!AppExecFwk::UnwrapArrayInt32FromJS(env, argv[INDEX_ZERO], pids)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse pids failed");
            ThrowInvalidParamError(env, "Parse param pids failed, must be array of numbers.");
            return CreateJsUndefined(env);
        }
        auto innerErrorCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [pids, appManager = appManager_, innerErrorCode]() {
            if (appManager == nullptr || appManager->GetAmsMgr() == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appManager or amsMgr");
                *innerErrorCode = static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER);
                return;
            }
            *innerErrorCode = appManager->GetAmsMgr()->KillProcessesInBatch(pids);
        };
        NapiAsyncTask::CompleteCallback complete =
            [innerErrorCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            if (*innerErrorCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::APPMGR, "KillProcessesInBatch failed:%{public}d", *innerErrorCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrorCode));
        };

        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("JSAppManager::OnKillProcessesInBatch",
            env, CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnGetAppMemorySize(napi_env env, size_t argc, napi_value* argv)
    {
        napi_value lastParam = (argc > ARGC_ZERO) ? argv[INDEX_ZERO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [abilityManager = abilityManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (abilityManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null abilityMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            int32_t memorySize = abilityManager->GetAppMemorySize();
            TAG_LOGD(AAFwkTag::APPMGR, "memorySize:%{public}d", memorySize);
            task->ResolveWithNoError(env, CreateJsValue(env, memorySize));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnIsRamConstrainedDevice(napi_env env, size_t argc, napi_value* argv)
    {
        napi_value lastParam = (argc > ARGC_ZERO) ? argv[INDEX_ZERO] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [abilityManager = abilityManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (abilityManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null abilityMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            bool ret = abilityManager->IsRamConstrainedDevice();
            TAG_LOGI(AAFwkTag::APPMGR, "result:%{public}d", ret);
            task->ResolveWithNoError(env, CreateJsValue(env, ret));
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnGetProcessMemoryByPid(napi_env env, size_t argc, napi_value* argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        int32_t pid;
        if (!ConvertFromJsValue(env, argv[0], pid)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get pid failed");
            ThrowInvalidParamError(env, "Parse param pid failed, must be a number.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = (argc == ARGC_TWO) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [pid, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGW(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            int32_t memSize = 0;
            int32_t ret = appManager->GetProcessMemoryByPid(pid, memSize);
            if (ret == 0 && memSize == -1) {
                TAG_LOGE(AAFwkTag::APPMGR, "memory size overflow, pid:%{public}d", pid);
                task->Reject(env, CreateJsError(env,
                    static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    "Memory size overflow."));
            } else if (ret == 0) {
                task->ResolveWithNoError(env, CreateJsValue(env, memSize));
            } else {
                task->Reject(env, CreateJsErrorByNativeErr(env, ret));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    static void OnGetRunningProcessInfoByBundleNameInner(std::string bundleName, int userId,
        sptr<OHOS::AppExecFwk::IAppMgr> appManager, napi_env env, NapiAsyncTask *task)
    {
        HandleScope handleScope(env);
        if (appManager == nullptr) {
            task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
            return;
        }
        std::vector<AppExecFwk::RunningProcessInfo> infos;
        int32_t ret = appManager->GetRunningProcessInformation(bundleName, userId, infos);
        if (ret == 0) {
            task->ResolveWithNoError(env, CreateJsRunningProcessInfoArray(env, infos));
        } else {
            task->Reject(env, CreateJsErrorByNativeErr(env, ret));
        }
    }

    napi_value OnGetRunningProcessInfoByBundleName(napi_env env, size_t argc, napi_value* argv)
    {
        if (argc < ARGC_ONE) {
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        int userId = IPCSkeleton::GetCallingUid() / AppExecFwk::Constants::BASE_USER_RANGE;
        bool isPromiseType = false;
        if (!ConvertFromJsValue(env, argv[0], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "First param need string");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        if (argc == ARGC_ONE) {
            isPromiseType = true;
        } else if (argc == ARGC_TWO) {
            if (ConvertFromJsValue(env, argv[1], userId)) {
                isPromiseType = true;
            }
        } else if (argc == ARGC_THREE) {
            if (!ConvertFromJsValue(env, argv[1], userId)) {
                TAG_LOGW(AAFwkTag::APPMGR, "need userid and callback when argc=3");
                ThrowInvalidParamError(env, "Parse param userId failed, must be a number.");
                return CreateJsUndefined(env);
            }
        } else {
            ThrowInvalidParamError(env, "The number of param exceeded.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = isPromiseType ? nullptr : argv[argc - 1];
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [bundleName, userId, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            OnGetRunningProcessInfoByBundleNameInner(bundleName, userId, appManager, env, task);
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_immediate)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnIsApplicationRunning(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Get bundle name wrong");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }

        auto innerErrorCode = std::make_shared<int32_t>(ERR_OK);
        auto isRunning = std::make_shared<bool>(false);
        wptr<OHOS::AppExecFwk::IAppMgr> appManager = appManager_;
        NapiAsyncTask::ExecuteCallback execute =
            [bundleName, appManager, innerErrorCode, isRunning]() {
            sptr<OHOS::AppExecFwk::IAppMgr> appMgr = appManager.promote();
            if (appMgr == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                *innerErrorCode = static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER);
                return;
            }
            *innerErrorCode = appMgr->IsApplicationRunning(bundleName, *isRunning);
        };
        NapiAsyncTask::CompleteCallback complete =
            [innerErrorCode, isRunning](napi_env env, NapiAsyncTask &task, int32_t status) {
            if (*innerErrorCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsValue(env, *isRunning));
            } else {
                task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrorCode));
            }
        };

        napi_value lastParam = (argc == ARGC_TWO) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("JSAppManager::OnIsApplicationRunning",
            env, CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnIsAppRunning(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params mismatch");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }

        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundle name wrong");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        int32_t appCloneIndex = 0;
        if (argc > ARGC_ONE && !ConvertFromJsValue(env, argv[1], appCloneIndex)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get appCloneIndex wrong");
            ThrowInvalidParamError(env, "Parse param appCloneIndex failed, must be a string.");
            return CreateJsUndefined(env);
        }

        auto innerErrorCode = std::make_shared<int32_t>(ERR_OK);
        auto isRunning = std::make_shared<bool>(false);
        wptr<OHOS::AppExecFwk::IAppMgr> appManager = appManager_;
        NapiAsyncTask::ExecuteCallback execute =
            [bundleName, appCloneIndex, appManager, innerErrorCode, isRunning]() {
            sptr<OHOS::AppExecFwk::IAppMgr> appMgr = appManager.promote();
            if (appMgr == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                *innerErrorCode = static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER);
                return;
            }
            *innerErrorCode = appMgr->IsAppRunning(bundleName, appCloneIndex, *isRunning);
        };
        NapiAsyncTask::CompleteCallback complete =
            [innerErrorCode, isRunning](napi_env env, NapiAsyncTask &task, int32_t status) {
            if (*innerErrorCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsValue(env, *isRunning));
            } else {
                task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrorCode));
            }
        };

        napi_value lastParam = (argc == ARGC_TWO) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("JSAppManager::IsAppRunning",
            env, CreateAsyncTaskWithLastParam(env, lastParam, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnPreloadApplication(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_THREE) {
            TAG_LOGE(AAFwkTag::APPMGR, "invalid argc");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        PreloadApplicationParam param;
        std::string errorMsg;
        if (!ConvertPreloadApplicationParam(env, argc, argv, param, errorMsg)) {
            ThrowInvalidParamError(env, errorMsg);
            return CreateJsUndefined(env);
        }

        wptr<OHOS::AppExecFwk::IAppMgr> weak = appManager_;
        auto innerErrorCode = std::make_shared<int32_t>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute =
            [param, innerErrorCode, weak]() {
            sptr<OHOS::AppExecFwk::IAppMgr> appMgr = weak.promote();
            if (appMgr == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                *innerErrorCode = static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER);
                return;
            }
            *innerErrorCode = appMgr->PreloadApplication(param.bundleName, param.userId, param.preloadMode,
                param.appIndex);
        };
        NapiAsyncTask::CompleteCallback complete =
            [innerErrorCode](napi_env env, NapiAsyncTask &task, int32_t status) {
            if (*innerErrorCode == ERR_OK) {
                task.ResolveWithNoError(env, CreateJsUndefined(env));
            } else {
                task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrorCode));
            }
        };
        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("JSAppManager::OnPreloadApplication",
            env, CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnGetSupportedProcessCachePids(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "params not enough");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[0], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName wrong.");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }

        napi_value lastParam = (argc > ARGC_ONE) ? argv[INDEX_ONE] : nullptr;
        napi_value result = nullptr;
        std::unique_ptr<NapiAsyncTask> napiAsyncTask = CreateEmptyAsyncTask(env, lastParam, &result);
        auto asyncTask = [bundleName, appManager = appManager_, env, task = napiAsyncTask.get()]() {
            HandleScope handleScope(env);
            if (appManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "null appMgr");
                task->Reject(env, CreateJsError(env, static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER),
                    GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE)));
                delete task;
                return;
            }
            std::vector<int32_t> list;
            int32_t ret = appManager->GetSupportedProcessCachePids(bundleName, list);
            if (ret == 0) {
                TAG_LOGD(AAFwkTag::APPMGR, "success.");
                task->ResolveWithNoError(env, CreateNativeArray(env, list));
            } else {
                TAG_LOGE(AAFwkTag::APPMGR, "error:%{public}d", ret);
                task->Reject(env, CreateJsError(env, GetJsErrorCodeByNativeError(ret)));
            }
            delete task;
        };
        if (napi_status::napi_ok != napi_send_event(env, asyncTask, napi_eprio_high)) {
            napiAsyncTask->Reject(env, CreateJsErrorByNativeErr(env,
                static_cast<int32_t>(AbilityErrorCode::ERROR_CODE_INNER), "send event failed!"));
        } else {
            napiAsyncTask.release();
        }
        return result;
    }

    napi_value OnSetKeepAliveForBundleInner(napi_env env, const std::string &bundleName,
        int32_t userId, bool flag)
    {
        auto innerErrCode = std::make_shared<ErrCode>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [bundleName, userId, flag,
            abilityManager = abilityManager_, innerErrCode, innerErrorMsg = std::make_shared<std::string>()]() {
            if (innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "inner code null");
                return;
            }
            if (abilityManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "abilityManager nullptr");
                *innerErrCode = static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER);
                *innerErrorMsg = GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE);
                return;
            }
            *innerErrCode = abilityManager->SetApplicationKeepAlive(bundleName, userId, flag);
        };

        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask& task, int32_t status) {
            if (innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "inner code null");
                task.Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER), "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED)));
                return;
            }
            if (*innerErrCode == ERR_OK) {
                TAG_LOGI(AAFwkTag::APPMGR, "SetApplicationKeepAlive succeeded.");
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::APPMGR, "SetApplicationKeepAlive failed:%{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode, "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::SET_KEEP_ALIVE_FAILED)));
        };

        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("OnSetKeepAliveForBundle", env,
            CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnSetKeepAliveForBundle(napi_env env, size_t argc, napi_value *argv)
    {
        if (argc < ARGC_THREE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params not enough.");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName wrong.");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        int32_t userId = -1;
        if (!ConvertFromJsValue(env, argv[INDEX_ONE], userId)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get userId wrong.");
            ThrowInvalidParamError(env, "Parse param userId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        bool flag = false;
        if (!ConvertFromJsValue(env, argv[INDEX_TWO], flag)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get flag wrong.");
            ThrowInvalidParamError(env, "Parse param flag failed, must be a boolean.");
            return CreateJsUndefined(env);
        }
        return OnSetKeepAliveForBundleInner(env, bundleName, userId, flag);
    }

    napi_value OnGetKeepAliveBundlesInner(napi_env env, int32_t appType, int32_t userId)
    {
        auto innerErrCode = std::make_shared<ErrCode>(ERR_OK);
        auto infoList = std::make_shared<std::vector<KeepAliveInfo>>();
        NapiAsyncTask::ExecuteCallback execute = [appType, userId, abilityManager = abilityManager_,
            infoList, innerErrCode, innerErrorMsg = std::make_shared<std::string>()]() {
            if (infoList == nullptr || innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "infoList or inner code null");
                return;
            }
            if (abilityManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "abilityManager nullptr");
                *innerErrCode = static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER);
                *innerErrorMsg = GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE);
                return;
            }
            *innerErrCode = abilityManager->QueryKeepAliveApplications(appType, userId, *infoList);
        };

        NapiAsyncTask::CompleteCallback complete = [infoList, innerErrCode](
            napi_env env, NapiAsyncTask& task, int32_t status) {
            if (infoList == nullptr || innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "infoList or inner code null");
                task.Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER), "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED)));
                return;
            }
            if (*innerErrCode == ERR_OK) {
                TAG_LOGI(AAFwkTag::APPMGR, "QueryKeepAliveApplications succeeded.");
                task.ResolveWithNoError(env, CreateJsKeepAliveBundleInfoArray(env, *infoList));
                return;
            }
            TAG_LOGE(AAFwkTag::APPMGR, "QueryKeepAliveApplications failed:%{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode, "",
                GetInnerErrorMsg(AbilityInnerErrorMsg::QUERY_KEEP_ALIVE_BUNDLES_FAILED)));
        };

        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("OnSetKeepAliveForBundle", env,
            CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnGetKeepAliveBundles(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        if (argc < ARGC_ONE) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params not enough.");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        int32_t appType = 0;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], appType)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get appType wrong.");
            ThrowInvalidParamError(env, "Parse param appType failed, must be a number.");
            return CreateJsUndefined(env);
        }
        int32_t userId = -1;
        if (argc > ARGC_ONE && !ConvertFromJsValue(env, argv[INDEX_ONE], userId)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get userId wrong.");
            ThrowInvalidParamError(env, "Parse param userId failed, must be a number.");
            return CreateJsUndefined(env);
        }
        return OnGetKeepAliveBundlesInner(env, appType, userId);
    }

    napi_value OnSetKeepAliveForAppServiceExtensionInner(napi_env env, const std::string &bundleName, bool flag)
    {
        auto innerErrCode = std::make_shared<ErrCode>(ERR_OK);
        NapiAsyncTask::ExecuteCallback execute = [bundleName, flag, abilityManager = abilityManager_,
            innerErrCode, innerErrorMsg = std::make_shared<std::string>()]() {
            if (innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "inner code null");
                return;
            }
            if (abilityManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "abilityManager nullptr");
                *innerErrCode = static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER);
                *innerErrorMsg = GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE);
                return;
            }
            *innerErrCode = abilityManager->SetAppServiceExtensionKeepAlive(bundleName, flag);
        };

        NapiAsyncTask::CompleteCallback complete = [innerErrCode](napi_env env, NapiAsyncTask& task, int32_t status) {
            if (innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "inner code null");
                task.Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER)));
                return;
            }
            if (*innerErrCode == ERR_OK) {
                TAG_LOGI(AAFwkTag::APPMGR, "SetAppServiceExtensionKeepAlive succeeded.");
                task.ResolveWithNoError(env, CreateJsUndefined(env));
                return;
            }
            TAG_LOGE(AAFwkTag::APPMGR, "SetAppServiceExtensionKeepAlive failed:%{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };

        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("OnSetKeepAliveForAppServiceExtension", env,
            CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnSetKeepAliveForAppServiceExtension(napi_env env, size_t argc, napi_value *argv)
    {
        if (argc < ARGC_TWO) {
            TAG_LOGE(AAFwkTag::APPMGR, "Params not enough.");
            ThrowTooFewParametersError(env);
            return CreateJsUndefined(env);
        }
        std::string bundleName;
        if (!ConvertFromJsValue(env, argv[INDEX_ZERO], bundleName)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get bundleName wrong.");
            ThrowInvalidParamError(env, "Parse param bundleName failed, must be a string.");
            return CreateJsUndefined(env);
        }
        bool flag = false;
        if (!ConvertFromJsValue(env, argv[INDEX_ONE], flag)) {
            TAG_LOGE(AAFwkTag::APPMGR, "get flag wrong.");
            ThrowInvalidParamError(env, "Parse param flag failed, must be a boolean.");
            return CreateJsUndefined(env);
        }
        return OnSetKeepAliveForAppServiceExtensionInner(env, bundleName, flag);
    }

    napi_value OnGetKeepAliveAppServiceExtensionsInner(napi_env env)
    {
        auto innerErrCode = std::make_shared<ErrCode>(ERR_OK);
        auto infoList = std::make_shared<std::vector<KeepAliveInfo>>();
        NapiAsyncTask::ExecuteCallback execute = [abilityManager = abilityManager_, infoList, innerErrCode,
            innerErrorMsg = std::make_shared<std::string>()]() {
            if (infoList == nullptr || innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "infoList or inner code null");
                return;
            }
            if (abilityManager == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "abilityManager nullptr");
                *innerErrCode = static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER);
                *innerErrorMsg = GetInnerErrorMsg(AbilityInnerErrorMsg::SERVICE_UNAVAILABLE);
                return;
            }
            *innerErrCode = abilityManager->QueryKeepAliveAppServiceExtensions(*infoList);
        };

        NapiAsyncTask::CompleteCallback complete = [infoList, innerErrCode](
            napi_env env, NapiAsyncTask& task, int32_t status) {
            if (infoList == nullptr || innerErrCode == nullptr) {
                TAG_LOGE(AAFwkTag::APPMGR, "infoList or inner code null");
                task.Reject(env, CreateJsErrorByNativeErr(env,
                    static_cast<int>(AbilityErrorCode::ERROR_CODE_INNER), "",
                    GetInnerErrorMsg(AbilityInnerErrorMsg::MEMORY_ALLOC_FAILED)));
                return;
            }
            if (*innerErrCode == ERR_OK) {
                TAG_LOGI(AAFwkTag::APPMGR, "QueryKeepAliveAppServiceExtensions succeeded.");
                task.ResolveWithNoError(env, CreateJsKeepAliveBundleInfoArray(env, *infoList));
                return;
            }
            TAG_LOGE(AAFwkTag::APPMGR, "QueryKeepAliveAppServiceExtensions failed:%{public}d", *innerErrCode);
            task.Reject(env, CreateJsErrorByNativeErr(env, *innerErrCode));
        };

        napi_value result = nullptr;
        NapiAsyncTask::ScheduleHighQos("OnGetKeepAliveAppServiceExtensions", env,
            CreateAsyncTaskWithLastParam(env, nullptr, std::move(execute), std::move(complete), &result));
        return result;
    }

    napi_value OnGetKeepAliveAppServiceExtensions(napi_env env, size_t argc, napi_value *argv)
    {
        TAG_LOGD(AAFwkTag::APPMGR, "called");
        return OnGetKeepAliveAppServiceExtensionsInner(env);
    }

    bool CheckOnOffType(napi_env env, size_t argc, napi_value* argv)
    {
        if (argc < ARGC_ONE) {
            return false;
        }

        if (!AppExecFwk::IsTypeForNapiValue(env, argv[0], napi_string)) {
            TAG_LOGE(AAFwkTag::APPMGR, "argv[0] not string");
            return false;
        }

        std::string type;
        if (!ConvertFromJsValue(env, argv[0], type)) {
            TAG_LOGE(AAFwkTag::APPMGR, "Parse on off type failed");
            return false;
        }

        if (type != ON_OFF_TYPE) {
            TAG_LOGE(AAFwkTag::APPMGR, "args[0] should be %{public}s.", ON_OFF_TYPE);
            return false;
        }
        return true;
    }

    std::string ParseParamType(napi_env env, size_t argc, napi_value* argv)
    {
        std::string type;
        if (argc > INDEX_ZERO && ConvertFromJsValue(env, argv[INDEX_ZERO], type)) {
            return type;
        }
        return "";
    }
};
} // namespace

OHOS::sptr<OHOS::AppExecFwk::IAppMgr> GetAppManagerInstance()
{
    OHOS::sptr<OHOS::ISystemAbilityManager> systemAbilityManager =
        OHOS::SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    OHOS::sptr<OHOS::IRemoteObject> appObject = systemAbilityManager->GetSystemAbility(OHOS::APP_MGR_SERVICE_ID);
    return OHOS::iface_cast<OHOS::AppExecFwk::IAppMgr>(appObject);
}

OHOS::sptr<OHOS::AAFwk::IAbilityManager> GetAbilityManagerInstance()
{
    OHOS::sptr<OHOS::ISystemAbilityManager> systemAbilityManager =
        OHOS::SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    OHOS::sptr<OHOS::IRemoteObject> abilityObject =
        systemAbilityManager->GetSystemAbility(OHOS::ABILITY_MGR_SERVICE_ID);
    return OHOS::iface_cast<OHOS::AAFwk::IAbilityManager>(abilityObject);
}

napi_value JsAppManagerInit(napi_env env, napi_value exportObj)
{
    TAG_LOGD(AAFwkTag::APPMGR, "called");
    if (env == nullptr || exportObj == nullptr) {
        TAG_LOGW(AAFwkTag::APPMGR, "null env or exportObj");
        return nullptr;
    }

    std::unique_ptr<JsAppManager> jsAppManager = std::make_unique<JsAppManager>(
        GetAppManagerInstance(), GetAbilityManagerInstance());
    napi_wrap(env, exportObj, jsAppManager.release(), JsAppManager::Finalizer, nullptr, nullptr);
    JsAppManagerInitProperty(env, exportObj);
    JsAppManagerInitFunctions(env, exportObj);
    TAG_LOGD(AAFwkTag::APPMGR, "end");
    return CreateJsUndefined(env);
}

void JsAppManagerInitFunctions(napi_env env, napi_value exportObj)
{
    const char *moduleName = "AppManager";
    BindNativeFunction(env, exportObj, "on", moduleName, JsAppManager::On);
    BindNativeFunction(env, exportObj, "off", moduleName, JsAppManager::Off);
    BindNativeFunction(env, exportObj, "onFocusedApplicationChanged", moduleName,
        JsAppManager::OnFocusedApplicationChanged);
    BindNativeFunction(env, exportObj, "offFocusedApplicationChanged", moduleName,
        JsAppManager::OffFocusedApplicationChanged);
    BindNativeFunction(env, exportObj, "getForegroundApplications", moduleName,
        JsAppManager::GetForegroundApplications);
    BindNativeFunction(env, exportObj, "getProcessRunningInfos", moduleName,
        JsAppManager::GetRunningProcessInformation);
    BindNativeFunction(env, exportObj, "getRunningProcessInformation", moduleName,
        JsAppManager::GetRunningProcessInformation);
    BindNativeFunction(env, exportObj, "isRunningInStabilityTest", moduleName, JsAppManager::IsRunningInStabilityTest);
    BindNativeFunction(env, exportObj, "killProcessWithAccount", moduleName, JsAppManager::KillProcessWithAccount);
    BindNativeFunction(env, exportObj, "killProcessWithAccountSafely", moduleName,
        JsAppManager::KillProcessWithAccountSafely);
    BindNativeFunction(env, exportObj, "killProcessesInBatch", moduleName, JsAppManager::KillProcessesInBatch);
    BindNativeFunction(env, exportObj, "killProcessesByBundleName", moduleName,
        JsAppManager::KillProcessesByBundleName);
    BindNativeFunction(env, exportObj, "clearUpApplicationData", moduleName, JsAppManager::ClearUpApplicationData);
    BindNativeFunction(env, exportObj, "clearUpAppData", moduleName, JsAppManager::ClearUpAppData);
    BindNativeFunction(env, exportObj, "terminateMission", moduleName, JsAppManager::TerminateMission);
    BindNativeFunction(env, exportObj, "getAppMemorySize", moduleName, JsAppManager::GetAppMemorySize);
    BindNativeFunction(env, exportObj, "isRamConstrainedDevice", moduleName, JsAppManager::IsRamConstrainedDevice);
    BindNativeFunction(env, exportObj, "isSharedBundleRunning", moduleName, JsAppManager::IsSharedBundleRunning);
    BindNativeFunction(env, exportObj, "getProcessMemoryByPid", moduleName, JsAppManager::GetProcessMemoryByPid);
    BindNativeFunction(env, exportObj, "getRunningProcessInfoByBundleName", moduleName,
        JsAppManager::GetRunningProcessInfoByBundleName);
    BindNativeFunction(env, exportObj, "getRunningMultiAppInfo", moduleName, JsAppManager::GetRunningMultiAppInfo);
    BindNativeFunction(env, exportObj, "isApplicationRunning", moduleName, JsAppManager::IsApplicationRunning);
    BindNativeFunction(env, exportObj, "isAppRunning", moduleName, JsAppManager::IsAppRunning);
    BindNativeFunction(env, exportObj, "preloadApplication", moduleName, JsAppManager::PreloadApplication);
    BindNativeFunction(env, exportObj, "getRunningProcessInformationByBundleType", moduleName,
        JsAppManager::GetRunningProcessInformationByBundleType);
    BindNativeFunction(env, exportObj, "getSupportedProcessCachePids", moduleName,
        JsAppManager::GetSupportedProcessCachePids);
    BindNativeFunction(env, exportObj, "setKeepAliveForBundle", moduleName, JsAppManager::SetKeepAliveForBundle);
    BindNativeFunction(env, exportObj, "getKeepAliveBundles", moduleName, JsAppManager::GetKeepAliveBundles);
    BindNativeFunction(env, exportObj, "setKeepAliveForAppServiceExtension", moduleName,
        JsAppManager::SetKeepAliveForAppServiceExtension);
    BindNativeFunction(env, exportObj, "getKeepAliveAppServiceExtensions", moduleName,
        JsAppManager::GetKeepAliveAppServiceExtensions);
}

void JsAppManagerInitProperty(napi_env env, napi_value exportObj)
{
    napi_set_named_property(env, exportObj, "ApplicationState", ApplicationStateInit(env));
    napi_set_named_property(env, exportObj, "ProcessState", ProcessStateInit(env));
    napi_set_named_property(env, exportObj, "PreloadMode", PreloadModeInit(env));
    napi_set_named_property(env, exportObj, "KeepAliveAppType", KeepAliveAppTypeInit(env));
    napi_set_named_property(env, exportObj, "KeepAliveSetter", KeepAliveSetterInit(env));
    napi_set_named_property(env, exportObj, "FilterBundleType", FilterBundleTypeInit(env));
    napi_set_named_property(env, exportObj, "FilterAppStateType", FilterAppStateTypeInit(env));
    napi_set_named_property(env, exportObj, "FilterProcessStateType", FilterProcessStateTypeInit(env));
    napi_set_named_property(env, exportObj, "FilterAbilityStateType", FilterAbilityStateTypeInit(env));
    napi_set_named_property(env, exportObj, "FilterCallback", FilterCallbackInit(env));
}
}  // namespace AbilityRuntime
}  // namespace OHOS
