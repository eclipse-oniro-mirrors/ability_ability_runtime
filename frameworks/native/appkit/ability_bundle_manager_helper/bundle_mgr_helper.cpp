/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

#include "bundle_mgr_helper.h"

#include "bundle_mgr_service_death_recipient.h"
#include "global_constant.h"
#include "hilog_tag_wrapper.h"
#include "hitrace_meter.h"
#include "iservice_registry.h"
#include "system_ability_definition.h"
#include "app_utils.h"
#include "record_cost_time_util.h"
#include "in_process_call_wrapper.h"
#include <map>

namespace OHOS {
using AAFwk::RecordCostTimeUtil;
namespace AppExecFwk {
namespace {
void SetAbilityProcessEmpty(AbilityInfo &abilityInfo)
{
    if (!AAFwk::AppUtils::GetInstance().IsMultiProcessModel() && abilityInfo.isStageBasedModel) {
        abilityInfo.process = "";
    }
}

// Mapping from GetHapModuleInfo error codes to readable messages.
// Format: "<error description>, <developer troubleshooting guidance>"
const std::map<ErrCode, std::string> HAP_MODULE_INFO_ERR_MSG_MAP = {
    { ERR_BUNDLE_MANAGER_PERMISSION_DENIED,   "permission denied, please ensure GET_BUNDLE_INFO_PRIVILEGED "
                                               "permission granted or bundle self-calling" },
    { ERR_BUNDLE_MANAGER_PARAM_ERROR,         "invalid parameter, please check abilityInfo.bundleName and "
                                               "abilityInfo.package are non-empty" },
    { ERR_BUNDLE_MANAGER_INTERNAL_ERROR,      "bundle manager service internal error, Please try again later." },
    { ERR_BUNDLE_MANAGER_INVALID_USER_ID,     "invalid user id, please check userId is valid and current "
                                               "user exists" },
    { ERR_BUNDLE_MANAGER_BUNDLE_NOT_EXIST,    "bundle not exist, please check bundle is installed" },
    { ERR_BUNDLE_MANAGER_BUNDLE_DISABLED,     "bundle disabled, please enable app in settings and do not retry" },
    { ERR_BUNDLE_MANAGER_MODULE_NOT_EXIST,    "module not exist, please check abilityInfo.package matches an "
                                               "installed module name" },
    { ERR_APPEXECFWK_PARCEL_ERROR,            "ipc parcel error, please retry or check IPC stability" },
    { ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR,  "bundle manager service internal error, Please try again later." },
    { ERR_APPEXECFWK_NULL_PTR,                "bundle manager proxy null pointer, please retry later or check "
                                               "service registry" },
};
}
BundleMgrHelper::BundleMgrHelper() {}

BundleMgrHelper::~BundleMgrHelper()
{
    if (bundleMgr_ != nullptr && bundleMgr_->AsObject() != nullptr && deathRecipient_ != nullptr) {
        bundleMgr_->AsObject()->RemoveDeathRecipient(deathRecipient_);
    }
}

void BundleMgrHelper::PreConnect()
{
    Connect(false);
}

ErrCode BundleMgrHelper::GetNameForUid(const int32_t uid, std::string &name)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetNameForUid(uid, name);
}

ErrCode BundleMgrHelper::GetNameAndIndexForUid(const int32_t uid, std::string &bundleName, int32_t &appIndex)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetNameAndIndexForUid(uid, bundleName, appIndex);
}

bool BundleMgrHelper::GetBundleInfo(const std::string &bundleName, const BundleFlag flag, BundleInfo &bundleInfo,
    int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfo(bundleName, flag, bundleInfo, userId);
}

ErrCode BundleMgrHelper::InstallSandboxApp(const std::string &bundleName, int32_t dlpType, int32_t userId,
    int32_t &appIndex)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (bundleName.empty()) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "empty bundleName");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleInstaller = ConnectBundleInstaller();
    if (bundleInstaller == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleInstaller");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleInstaller->InstallSandboxApp(bundleName, dlpType, userId, appIndex);
}

ErrCode BundleMgrHelper::UninstallSandboxApp(const std::string &bundleName, int32_t appIndex, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (bundleName.empty() || appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid params");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleInstaller = ConnectBundleInstaller();
    if (bundleInstaller == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleInstaller");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleInstaller->UninstallSandboxApp(bundleName, appIndex, userId);
}

ErrCode BundleMgrHelper::GetUninstalledBundleInfo(const std::string bundleName, BundleInfo &bundleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetUninstalledBundleInfo(bundleName, bundleInfo);
}

ErrCode BundleMgrHelper::GetSandboxBundleInfo(
    const std::string &bundleName, int32_t appIndex, int32_t userId, BundleInfo &info)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (bundleName.empty() || appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetSandboxBundleInfo(bundleName, appIndex, userId, info);
}

ErrCode BundleMgrHelper::GetSandboxAbilityInfo(const Want &want, int32_t appIndex, int32_t flags, int32_t userId,
    AbilityInfo &abilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid params");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->GetSandboxAbilityInfo(newWant, appIndex, flags, userId, abilityInfo);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

ErrCode BundleMgrHelper::GetSandboxExtAbilityInfos(const Want &want, int32_t appIndex, int32_t flags,
    int32_t userId, std::vector<ExtensionAbilityInfo> &extensionInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid params");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("GetSandboxExtAbilityInfos");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetSandboxExtAbilityInfos(want, appIndex, flags, userId, extensionInfos);
}

ErrCode BundleMgrHelper::GetSandboxExtAbilityInfoOptimal(const Want &want, int32_t appIndex, int32_t flags,
    int32_t userId, ExtensionAbilityInfo &extensionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid params");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("GetSandboxExtAbilityInfoOptimal");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetSandboxExtAbilityInfoOptimal(want, appIndex, flags, userId, extensionInfo);
}

ErrCode BundleMgrHelper::GetSandboxHapModuleInfo(const AbilityInfo &abilityInfo, int32_t appIndex, int32_t userId,
    HapModuleInfo &hapModuleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (appIndex <= AbilityRuntime::GlobalConstant::MAX_APP_CLONE_INDEX) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "invalid params");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_PARAM_ERROR;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SANDBOX_INSTALL_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetSandboxHapModuleInfo(abilityInfo, appIndex, userId, hapModuleInfo);
}

std::string BundleMgrHelper::GetAppIdByBundleName(const std::string &bundleName, const int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "GetAppIdByBundleName called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return "";
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAppIdByBundleName(bundleName, userId);
}

void BundleMgrHelper::ConnectTillSuccess()
{
    while (Connect(false) == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null connect");
        usleep(REPOLL_TIME_MICRO_SECONDS);
    }
}

sptr<IBundleMgr> BundleMgrHelper::Connect()
{
    return Connect(true);
}

sptr<IBundleMgr> BundleMgrHelper::Connect(bool checkBmsReady)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    std::lock_guard<std::mutex> lock(mutex_);
    if (bundleMgr_ == nullptr) {
        if (checkBmsReady && !bmsReady_) {
            TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Bms not ready");
            return nullptr;
        }
        sptr<ISystemAbilityManager> systemAbilityManager =
            SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
        if (systemAbilityManager == nullptr) {
            TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null systemAbilityManager");
            return nullptr;
        }

        sptr<IRemoteObject> remoteObject_ = systemAbilityManager->GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID);
        if (remoteObject_ == nullptr || (bundleMgr_ = iface_cast<IBundleMgr>(remoteObject_)) == nullptr) {
            TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null remoteObject_ or bundleMgr_");
            return nullptr;
        }
        bmsReady_ = true;
        std::weak_ptr<BundleMgrHelper> weakPtr = shared_from_this();
        auto deathCallback = [weakPtr](const wptr<IRemoteObject>& object) {
            auto sharedPtr = weakPtr.lock();
            if (sharedPtr == nullptr) {
                TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null sharedPtr");
                return;
            }
            sharedPtr->OnDeath();
        };
        deathRecipient_ = new (std::nothrow) BundleMgrServiceDeathRecipient(deathCallback);
        if (deathRecipient_ == nullptr) {
            TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null deathRecipient_");
            return nullptr;
        }
        if (bundleMgr_->AsObject() != nullptr) {
            bundleMgr_->AsObject()->AddDeathRecipient(deathRecipient_);
        }
    }

    return bundleMgr_;
}

void BundleMgrHelper::SetBmsReady(bool bmsReady)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "SetBmsReady:%{public}d", bmsReady);
    std::lock_guard<std::mutex> lock(mutex_);
    bmsReady_ = bmsReady;
}

sptr<IBundleInstaller> BundleMgrHelper::ConnectBundleInstaller()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (bundleInstaller_ != nullptr) {
            return bundleInstaller_;
        }
    }

    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return nullptr;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    std::lock_guard<std::mutex> lock(mutex_);
    bundleInstaller_ = bundleMgr->GetBundleInstaller();
    if ((bundleInstaller_ == nullptr) || (bundleInstaller_->AsObject() == nullptr)) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleInstaller");
        return nullptr;
    }

    return bundleInstaller_;
}

void BundleMgrHelper::OnDeath()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    std::lock_guard<std::mutex> lock(mutex_);
    if (bundleMgr_ == nullptr || bundleMgr_->AsObject() == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr_");
        return;
    }
    bundleMgr_->AsObject()->RemoveDeathRecipient(deathRecipient_);
    bundleMgr_ = nullptr;
    bundleInstaller_ = nullptr;
}

bool BundleMgrHelper::GetBundleInfo(const std::string &bundleName, int32_t flags,
    BundleInfo &bundleInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfo(bundleName, flags, bundleInfo, userId);
}

ErrCode BundleMgrHelper::GetHapModuleInfo(const AbilityInfo &abilityInfo, HapModuleInfo &hapModuleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetHapModuleInfo(abilityInfo, hapModuleInfo);
}

std::string BundleMgrHelper::GetHapModuleInfoErrMsg(ErrCode errCode)
{
    auto iter = HAP_MODULE_INFO_ERR_MSG_MAP.find(errCode);
    if (iter != HAP_MODULE_INFO_ERR_MSG_MAP.end()) {
        return iter->second;
    }
    return "unknown error, please check error code and bundle manager service logs";
}

ErrCode BundleMgrHelper::GetPluginHapModuleInfo(const std::string &hostBundleName, const std::string &pluginBundleName,
    const std::string &pluginModuleName, const int32_t userId, HapModuleInfo &hapModuleInfo)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "GetPluginHapModuleInfo");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetPluginHapModuleInfo(hostBundleName, pluginBundleName, pluginModuleName, userId, hapModuleInfo);
}

std::string BundleMgrHelper::GetAbilityLabel(const std::string &bundleName, const std::string &abilityName)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return "";
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAbilityLabel(bundleName, abilityName);
}

std::string BundleMgrHelper::GetAppType(const std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return "";
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAppType(bundleName);
}

ErrCode BundleMgrHelper::GetBaseSharedBundleInfos(
    const std::string &bundleName, std::vector<BaseSharedBundleInfo> &baseSharedBundleInfos,
    GetDependentBundleInfoFlag flag)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBaseSharedBundleInfos(bundleName, baseSharedBundleInfos, flag);
}

ErrCode BundleMgrHelper::GetBundleInfoForSelf(int32_t flags, BundleInfo &bundleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfoForSelf(flags, bundleInfo);
}

ErrCode BundleMgrHelper::GetBundleInfoForSelfWithOutCache(int32_t flags, BundleInfo &bundleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfoForSelfWithOutCache(flags, bundleInfo);
}

ErrCode BundleMgrHelper::GetDependentBundleInfo(const std::string &sharedBundleName, BundleInfo &sharedBundleInfo,
    GetDependentBundleInfoFlag flag)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetDependentBundleInfo(sharedBundleName, sharedBundleInfo, flag);
}

bool BundleMgrHelper::GetGroupDir(const std::string &dataGroupId, std::string &dir)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetGroupDir(dataGroupId, dir);
}

sptr<IOverlayManager> BundleMgrHelper::GetOverlayManagerProxy()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return nullptr;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetOverlayManagerProxy();
}

bool BundleMgrHelper::QueryAbilityInfo(const Want &want, AbilityInfo &abilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("QueryAbilityInfoWithWant");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryAbilityInfo(newWant, abilityInfo);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

bool BundleMgrHelper::QueryAbilityInfo(const Want &want, int32_t flags, int32_t userId, AbilityInfo &abilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("QueryAbilityInfoWithFlags");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryAbilityInfo(newWant, flags, userId, abilityInfo);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

bool BundleMgrHelper::GetBundleInfos(int32_t flags, std::vector<BundleInfo> &bundleInfos, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfos(flags, bundleInfos, userId);
}

bool BundleMgrHelper::GetBundleInfos(const BundleFlag flag, std::vector<BundleInfo> &bundleInfos, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfos(flag, bundleInfos, userId);
}

sptr<IQuickFixManager> BundleMgrHelper::GetQuickFixManagerProxy()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return nullptr;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetQuickFixManagerProxy();
}

bool BundleMgrHelper::ProcessPreload(const Want &want)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->ProcessPreload(newWant);
}

sptr<IAppControlMgr> BundleMgrHelper::GetAppControlProxy()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return nullptr;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAppControlProxy();
}

bool BundleMgrHelper::QueryExtensionAbilityInfos(const Want &want, const int32_t &flag, const int32_t &userId,
    std::vector<ExtensionAbilityInfo> &extensionInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("QueryExtensionAbilityInfos");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryExtensionAbilityInfos(newWant, flag, userId, extensionInfos);
}

ErrCode BundleMgrHelper::QueryExtensionAbilityInfoOptimal(const Want &want, const int32_t &flag,
    const int32_t &userId, ExtensionAbilityInfo &extensionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("QueryExtensionAbilityInfoOptimal");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryExtensionAbilityInfoOptimal(newWant, flag, userId, extensionInfo);
}

ErrCode BundleMgrHelper::GetBundleInfoV9(
    const std::string &bundleName, int32_t flags, BundleInfo &bundleInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfoV9(bundleName, flags, bundleInfo, userId);
}

ErrCode BundleMgrHelper::GetBundleInfosV9(int32_t flags,
    std::vector<BundleInfo> &bundleInfos, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetBundleInfosV9(flags, bundleInfos, userId);
}

bool BundleMgrHelper::GetApplicationInfo(
    const std::string &appName, const ApplicationFlag flag, const int32_t userId, ApplicationInfo &appInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    RecordCostTimeUtil timeRecord("GetApplicationInfoWithFlag");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetApplicationInfo(appName, flag, userId, appInfo);
}

bool BundleMgrHelper::GetApplicationInfo(
    const std::string &appName, int32_t flags, int32_t userId, ApplicationInfo &appInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    RecordCostTimeUtil timeRecord("GetApplicationInfoWithFlags");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetApplicationInfo(appName, flags, userId, appInfo);
}

bool BundleMgrHelper::GetApplicationInfoWithAppIndex(
    const std::string &appName, int32_t appIndex, int32_t userId, ApplicationInfo &appInfo)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "app:%{public}s,i:%{public}d", appName.c_str(), appIndex);
    if (appIndex < 0) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Invalid appIndex");
        return false;
    }
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    RecordCostTimeUtil timeRecord("GetApplicationInfoWithAppIndex");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    BundleInfo bundleInfo;
    if (appIndex == 0) {
        if (bundleMgr->GetApplicationInfo(appName, AppExecFwk::BundleFlag::GET_BUNDLE_DEFAULT, userId, appInfo)) {
            return true;
        }
    } else if (AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
               appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
               AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(appIndex)) {
        if (bundleMgr->GetCloneBundleInfo(appName,
            static_cast<int32_t>(GetBundleInfoFlag::GET_BUNDLE_INFO_WITH_APPLICATION),
            appIndex, bundleInfo, userId) == ERR_OK) {
            appInfo = bundleInfo.applicationInfo;
            return true;
        }
    } else {
        if (bundleMgr->GetSandboxBundleInfo(appName, appIndex, userId, bundleInfo) == ERR_OK) {
            appInfo = bundleInfo.applicationInfo;
            return true;
        }
    }
    TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "GetApplicationInfo failed");
    return false;
}

bool BundleMgrHelper::UnregisterBundleEventCallback(const sptr<IBundleEventCallback> &bundleEventCallback)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (bundleEventCallback == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleEventCallback");
        return false;
    }

    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->UnregisterBundleEventCallback(bundleEventCallback);
}

bool BundleMgrHelper::QueryExtensionAbilityInfoByUri(
    const std::string &uri, int32_t userId, ExtensionAbilityInfo &extensionAbilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryExtensionAbilityInfoByUri(uri, userId, extensionAbilityInfo);
}

bool BundleMgrHelper::QueryExtensionAbilityInfoByUriOptimal(
    const std::string &uri, int32_t userId, ExtensionAbilityInfo &extensionAbilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryExtensionAbilityInfoByUriOptimal(uri, userId, extensionAbilityInfo);
}

bool BundleMgrHelper::ImplicitQueryInfoByPriority(
    const Want &want, int32_t flags, int32_t userId, AbilityInfo &abilityInfo, ExtensionAbilityInfo &extensionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }
    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->ImplicitQueryInfoByPriority(newWant, flags, userId, abilityInfo, extensionInfo);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

bool BundleMgrHelper::QueryAbilityInfoByUri(const std::string &abilityUri, int32_t userId, AbilityInfo &abilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryAbilityInfoByUri(abilityUri, userId, abilityInfo);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

bool BundleMgrHelper::QueryAbilityInfo(
    const Want &want, int32_t flags, int32_t userId, AbilityInfo &abilityInfo, const sptr<IRemoteObject> &callBack)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("QueryAbilityInfoWithCallback");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryAbilityInfo(newWant, flags, userId, abilityInfo, callBack);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

void BundleMgrHelper::UpgradeAtomicService(const Want &want, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    bundleMgr->UpgradeAtomicService(newWant, userId);
}

bool BundleMgrHelper::ImplicitQueryInfos(const Want &want, int32_t flags, int32_t userId, bool withDefault,
    std::vector<AbilityInfo> &abilityInfos, std::vector<ExtensionAbilityInfo> &extensionInfos, bool &findDefaultApp)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    RecordCostTimeUtil timeRecord("ImplicitQueryInfos");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    bool ret = bundleMgr->ImplicitQueryInfos(newWant, flags, userId, withDefault, abilityInfos,
        extensionInfos, findDefaultApp);
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "findDefaultApp is %{public}d.", findDefaultApp);
    for (auto abilityInfo: abilityInfos) {
        SetAbilityProcessEmpty(abilityInfo);
    }
    return ret;
}

bool BundleMgrHelper::CleanBundleDataFiles(
    const std::string &bundleName, int32_t userId, int32_t appCloneIndex, int32_t callerUid)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->CleanBundleDataFiles(bundleName, userId, appCloneIndex, callerUid);
}

bool BundleMgrHelper::QueryDataGroupInfos(
    const std::string &bundleName, int32_t userId, std::vector<DataGroupInfo> &infos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryDataGroupInfos(bundleName, userId, infos);
}

ErrCode BundleMgrHelper::QueryIpcGroupInfos(
    const std::string &bundleName, int32_t userId, std::vector<IpcGroupInfo> &infos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryIpcGroupInfos(bundleName, userId, infos);
}

bool BundleMgrHelper::RegisterBundleEventCallback(const sptr<IBundleEventCallback> &bundleEventCallback)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    if (bundleEventCallback == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleEventCallback");
        return false;
    }

    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->RegisterBundleEventCallback(bundleEventCallback);
}

ErrCode BundleMgrHelper::GetHapModuleInfo(const AbilityInfo &abilityInfo, int32_t userId, HapModuleInfo &hapModuleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetHapModuleInfo(abilityInfo, userId, hapModuleInfo);
}

bool BundleMgrHelper::QueryAppGalleryBundleName(std::string &bundleName)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return false;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryAppGalleryBundleName(bundleName);
}

ErrCode BundleMgrHelper::GetUidByBundleName(const std::string &bundleName, int32_t userId, int32_t appCloneIndex)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetUidByBundleName(bundleName, userId, appCloneIndex);
}

ErrCode BundleMgrHelper::GetAppProvisionInfo(
    const std::string &bundleName, int32_t userId, AppProvisionInfo &appProvisionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAppProvisionInfo(bundleName, userId, appProvisionInfo);
}

ErrCode BundleMgrHelper::GetLaunchServices(
    const std::string &bundleName, const std::string &moduleName, int32_t userId, LaunchServicesResult &result)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetLaunchServices(bundleName, moduleName, userId, result);
}

ErrCode BundleMgrHelper::IsApplicationDisableForbidden(const std::string &bundleName, int32_t userId,
    int32_t appIndex, bool &forbidden)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->IsApplicationDisableForbidden(bundleName, userId, appIndex, forbidden);
}

ErrCode BundleMgrHelper::QueryExtensionAbilityInfosOnlyWithTypeName(const std::string &extensionTypeName,
    const uint32_t flag, const int32_t userId, std::vector<ExtensionAbilityInfo> &extensionInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryExtensionAbilityInfosOnlyWithTypeName(extensionTypeName, flag, userId, extensionInfos);
}

sptr<IDefaultApp> BundleMgrHelper::GetDefaultAppProxy()
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return nullptr;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetDefaultAppProxy();
}

ErrCode BundleMgrHelper::GetJsonProfile(ProfileType profileType, const std::string &bundleName,
    const std::string &moduleName, std::string &profile, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetJsonProfile(profileType, bundleName, moduleName, profile, userId);
}

ErrCode BundleMgrHelper::GetLaunchWantForBundle(const std::string &bundleName, Want &want, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    want.RemoveAllFd();
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetLaunchWantForBundle(bundleName, want, userId);
}

ErrCode BundleMgrHelper::QueryCloneAbilityInfo(const ElementName &element, int32_t flags, int32_t appCloneIndex,
    AbilityInfo &abilityInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("QueryCloneAbilityInfo");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryCloneAbilityInfo(element, flags, appCloneIndex, abilityInfo, userId);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

ErrCode BundleMgrHelper::QuerySandboxCloneAbilityInfo(const std::string &creatorBundleName,
    const ElementName &element, int32_t flags, int32_t sandBoxCloneIndex,
    AbilityInfo &abilityInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("QuerySandboxCloneAbilityInfo");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QuerySandboxCloneAbilityInfo(creatorBundleName, element, flags,
        sandBoxCloneIndex, abilityInfo, userId);
    SetAbilityProcessEmpty(abilityInfo);
    return ret;
}

ErrCode BundleMgrHelper::GetCloneBundleInfo(const std::string &bundleName, int32_t flags, int32_t appCloneIndex,
    BundleInfo &bundleInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetCloneBundleInfo(bundleName, flags, appCloneIndex, bundleInfo, userId);
}

ErrCode BundleMgrHelper::QueryCloneExtensionAbilityInfoWithAppIndex(const ElementName &element, int32_t flags,
    int32_t appCloneIndex, ExtensionAbilityInfo &extensionInfo, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->QueryCloneExtensionAbilityInfoWithAppIndex(element, flags, appCloneIndex, extensionInfo, userId);
}

ErrCode BundleMgrHelper::GetCloneAppIndexes(const std::string &bundleName, std::vector<int32_t> &appIndexes,
    int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "Called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetCloneAppIndexes(bundleName, appIndexes, userId);
}

ErrCode BundleMgrHelper::GetAppClonePreference(const std::string &bundleName, int32_t userId,
    AppClonePreference &preference)
{
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetAppClonePreference(bundleName, userId, preference);
}

ErrCode BundleMgrHelper::GetDualModeBundleInfo(const std::string &bundleName, int32_t userId,
    int32_t &appIndex)
{
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        appIndex = 0;
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    DualModeBundleInfo preference;
    auto ret = IN_PROCESS_CALL(bundleMgr->GetDualModeBundleInfo(bundleName, userId, preference));
    if (ret == ERR_OK) {
        appIndex = preference.appIndex;
    } else {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "GDMBI ERROR");
        appIndex = 0;
    }
    return ret;
}

ErrCode BundleMgrHelper::GetSignatureInfoByBundleName(const std::string &bundleName, SignatureInfo &signatureInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "Called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetSignatureInfoByBundleName(bundleName, signatureInfo);
}

std::string BundleMgrHelper::GetStringById(
    const std::string &bundleName, const std::string &moduleName, uint32_t resId, int32_t userId)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Failed to connect");
        return "";
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetStringById(bundleName, moduleName, resId, userId);
}

std::string BundleMgrHelper::GetDataDir(const std::string &bundleName, const int32_t appIndex)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Failed to connect");
        return "";
    }

    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    std::string dataDir;
    bundleMgr->GetDirByBundleNameAndAppIndex(bundleName, appIndex, dataDir);
    return dataDir;
}

ErrCode BundleMgrHelper::GetPluginInfosForSelf(std::vector<PluginBundleInfo> &pluginBundleInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetPluginInfosForSelf(pluginBundleInfos);
}

ErrCode BundleMgrHelper::GetPluginAbilityInfo(const std::string &hostBundleName, const std::string &pluginBundleName,
    const std::string &pluginModuleName, const std::string &pluginAbilityName, int32_t userId,
    AbilityInfo &pluginAbilityInfo)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "GetPluginAbilityInfo");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetPluginAbilityInfo(hostBundleName, pluginBundleName, pluginModuleName, pluginAbilityName,
        userId, pluginAbilityInfo);
}

ErrCode BundleMgrHelper::RegisterPluginEventCallback(sptr<IBundleEventCallback> pluginEventCallback)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "RegisterPluginEventCallback");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->RegisterPluginEventCallback(pluginEventCallback);
}

ErrCode BundleMgrHelper::UnregisterPluginEventCallback(sptr<IBundleEventCallback> pluginEventCallback)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "UnregisterPluginEventCallback");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->UnregisterPluginEventCallback(pluginEventCallback);
}

ErrCode BundleMgrHelper::GetCloneBundleInfoExt(const std::string &bundleName, uint32_t flags, int32_t appIndex,
    int32_t userId, BundleInfo &bundleInfo)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "GetCloneBundleInfoExt");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetCloneBundleInfoExt(bundleName, flags, appIndex, userId, bundleInfo);
}

ErrCode BundleMgrHelper::GetLauncherAbilityInfoSync(const std::string &bundleName, int32_t userId,
    std::vector<AbilityInfo> &abilityInfo)
{
    TAG_LOGI(AAFwkTag::BUNDLEMGRHELPER, "GetLauncherAbilityInfoSync");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetLauncherAbilityInfoSync(bundleName, userId, abilityInfo);
}

ErrCode BundleMgrHelper::GetPluginInfoForTarget(const std::string &hostBundleName,
    const std::string &pluginBundleName, int32_t userId, PluginBundleInfo &pluginBundleInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetPluginInfo(hostBundleName, pluginBundleName, userId, pluginBundleInfo);
}

ErrCode BundleMgrHelper::GetTestRunnerTypeAndPath(const std::string &bundleName, const std::string &moduleName,
    ModuleTestRunner &testRunner)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetTestRunner(bundleName, moduleName, testRunner);
}

ErrCode BundleMgrHelper::GetPluginExtensionInfo(const std::string &hostBundleName, const Want &want,
    int32_t userId, ExtensionAbilityInfo &pluginExtensionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "GetPluginExtensionInfo called");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "bundleMgr is nullptr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    AAFwk::Want newWant = want;
    newWant.RemoveAllFd();
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->GetPluginExtensionInfo(hostBundleName, newWant, userId, pluginExtensionInfo);
}

ErrCode BundleMgrHelper::SetBundleFirstLaunch(const std::string &bundleName, int32_t userId,
    int32_t appIndex, bool isBundleFirstLaunched)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "SetBundleFirstLaunch called, bundleName=%{public}s", bundleName.c_str());
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "bundleMgr is nullptr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    return bundleMgr->SetBundleFirstLaunch(bundleName, userId, appIndex, isBundleFirstLaunched);
}

ErrCode BundleMgrHelper::QueryAbilityInfos(const Want &want, int32_t userId, std::vector<AbilityInfo> &abilityInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "QueryAbilityInfos");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("QueryAbilityInfos");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryAbilityInfosV9(want,
        static_cast<int32_t>(AppExecFwk::GetAbilityInfoFlag::GET_ABILITY_INFO_WITH_APPLICATION),
        userId, abilityInfos);
    return ret;
}

bool BundleMgrHelper::QueryEnabledAbilityInfo(const Want &want, int32_t userId, AbilityInfo &abilityInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "QueryEnabledAbilityInfo");
    std::vector<AbilityInfo> abilityInfos;
    if (auto ret = QueryAbilityInfos(want, userId, abilityInfos); ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "QueryAbilityInfos failed:  %{public}d", ret);
        return false;
    }

    if (abilityInfos.size() != 1u) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Invalid info size: %{public}zu", abilityInfos.size());
        return false;
    }

    const auto &tmpInfo = abilityInfos[0];
    if (!tmpInfo.applicationInfo.enabled) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Disabled info bundleName=%{public}s", tmpInfo.bundleName.c_str());
        return false;
    }

    abilityInfo = tmpInfo;
    return true;
}

ErrCode BundleMgrHelper::QueryExtensionAbilityInfosV9(const Want &want, int32_t userId,
    std::vector<ExtensionAbilityInfo> &extensionInfos)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "QueryExtensionAbilityInfosV9");
    auto bundleMgr = Connect();
    if (bundleMgr == nullptr) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "null bundleMgr");
        return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
    }

    RecordCostTimeUtil timeRecord("QueryExtensionAbilityInfosV9");
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    auto ret = bundleMgr->QueryExtensionAbilityInfosV9(want,
        static_cast<int32_t>(AppExecFwk::GetAbilityInfoFlag::GET_ABILITY_INFO_WITH_APPLICATION),
        userId, extensionInfos);
    return ret;
}

bool BundleMgrHelper::QueryEnabledExtensionAbilityInfo(
    const Want &want, int32_t userId, ExtensionAbilityInfo &extensionInfo)
{
    TAG_LOGD(AAFwkTag::BUNDLEMGRHELPER, "QueryEnabledExtensionAbilityInfo");
    std::vector<ExtensionAbilityInfo> extensionInfos;
    if (auto ret = QueryExtensionAbilityInfosV9(want, userId, extensionInfos); ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "QueryExtensionAbilityInfosV9 failed:  %{public}d", ret);
        return false;
    }

    if (extensionInfos.size() != 1u) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Invalid info size: %{public}zu", extensionInfos.size());
        return false;
    }

    const auto &tmpInfo = extensionInfos[0];
    if (!tmpInfo.applicationInfo.enabled) {
        TAG_LOGE(AAFwkTag::BUNDLEMGRHELPER, "Disabled info bundleName=%{public}s", tmpInfo.bundleName.c_str());
        return false;
    }

    extensionInfo = tmpInfo;
    return true;
}
}  // namespace AppExecFwk
}  // namespace OHOS
