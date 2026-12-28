/*
 * Copyright (c) 2022-2025 Huawei Device Co., Ltd.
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

#include "uri_permission_manager_client.h"

#include <thread>

#include "ability_manager_errors.h"
#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "iservice_registry.h"
#include "system_ability_definition.h"
#include "uri_permission_load_callback.h"

namespace OHOS {
namespace AAFwk {
namespace {
const int MAX_URI_COUNT = 200000;
constexpr size_t MAX_IPC_RAW_DATA_SIZE = 128 * 1024 * 1024; // 128M
constexpr int32_t BROKER_UID = 5557;
constexpr uint32_t TOTAL_TIMEOUT_MS = 4000;
constexpr uint32_t LOG_CHECK_INTERVAL = 5;
constexpr uint32_t BASE_SLEEP_TIME = 20;

bool CheckUseRawData()
{
    // broker can't use raw data
    auto selfUID = getuid();
    return selfUID != BROKER_UID;
}
} // namespace

UriPermissionManagerClient& UriPermissionManagerClient::GetInstance()
{
    static UriPermissionManagerClient instance;
    return instance;
}

int UriPermissionManagerClient::GrantUriPermission(const Uri &uri, uint32_t flag,
    const std::string targetBundleName, int32_t appIndex, uint32_t initiatorTokenId, int32_t userId)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "targetBundleName:%{public}s", targetBundleName.c_str());
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->GrantUriPermission(uri, flag, targetBundleName, appIndex,
        initiatorTokenId, userId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int UriPermissionManagerClient::GrantUriPermission(const std::vector<Uri> &uriVec, uint32_t flag,
    const std::string targetBundleName, int32_t appIndex, uint32_t initiatorTokenId, int32_t userId)
{
    TAG_LOGI(AAFwkTag::URIPERMMGR, "targetBundleName:%{public}s, uriVecSize:%{public}zu", targetBundleName.c_str(),
        uriVec.size());
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, uriVec size: %{public}zu",
            MAX_URI_COUNT, uriVec.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    std::vector<std::string> uriStrVec;
    for (auto &uri : uriVec) {
        uriStrVec.emplace_back(uri.ToString());
    }
    bool isWriteUriByRawData = CheckUseRawData();
    ErrCode res = INNER_ERR;
    int32_t funcResult = INNER_ERR;
    if (isWriteUriByRawData) {
        UriPermissionRawData rawData;
        StringVecToRawData(uriStrVec, rawData);
        if (rawData.size > MAX_IPC_RAW_DATA_SIZE) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
            return INNER_ERR;
        }
        res = uriPermMgr->GrantUriPermission(rawData, flag, targetBundleName, appIndex, initiatorTokenId, userId,
            funcResult);
        if (res != ERR_OK) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
            return INNER_ERR;
        }
        return funcResult;
    }
    res = uriPermMgr->GrantUriPermission(uriStrVec, flag, targetBundleName, appIndex, initiatorTokenId, userId,
        funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermissionPrivileged(const std::vector<Uri> &uriVec, uint32_t flag,
    const std::string &targetBundleName, int32_t appIndex, uint32_t initiatorTokenId, int32_t hideSensitiveType,
    int32_t userId)
{
    TAG_LOGI(AAFwkTag::URIPERMMGR, "targetBundleName:%{public}s, uriVecSize:%{public}zu",
        targetBundleName.c_str(), uriVec.size());
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, uriVec size: %{public}zu",
            MAX_URI_COUNT, uriVec.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    std::vector<std::string> uriStrVec;
    for (auto &uri : uriVec) {
        uriStrVec.emplace_back(uri.ToString());
    }
    bool isWriteUriByRawData = CheckUseRawData();
    ErrCode res = INNER_ERR;
    int32_t funcResult = INNER_ERR;
    if (isWriteUriByRawData) {
        UriPermissionRawData rawData;
        StringVecToRawData(uriStrVec, rawData);
        if (rawData.size > MAX_IPC_RAW_DATA_SIZE) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
            return INNER_ERR;
        }
        res = uriPermMgr->GrantUriPermissionPrivileged(rawData, flag, targetBundleName, appIndex,
            initiatorTokenId, hideSensitiveType, userId, funcResult);
        if (res != ERR_OK) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
            return INNER_ERR;
        }
        return funcResult;
    }
    res = uriPermMgr->GrantUriPermissionPrivileged(uriStrVec, flag, targetBundleName, appIndex,
        initiatorTokenId, hideSensitiveType, userId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermissionPrivileged(const std::vector<Uri> &uriVec, uint32_t flag,
    uint32_t targetTokenId)
{
    TAG_LOGI(AAFwkTag::URIPERMMGR, "targetTokenId:%{public}u, uriVecSize:%{public}zu",
        targetTokenId, uriVec.size());
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, uriVec size: %{public}zu",
            MAX_URI_COUNT, uriVec.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    std::vector<std::string> uriStrVec;
    for (auto &uri : uriVec) {
        uriStrVec.emplace_back(uri.ToString());
    }
    bool isWriteUriByRawData = CheckUseRawData();
    ErrCode res = INNER_ERR;
    int32_t funcResult = INNER_ERR;
    if (isWriteUriByRawData) {
        UriPermissionRawData rawData;
        StringVecToRawData(uriStrVec, rawData);
        if (rawData.size > MAX_IPC_RAW_DATA_SIZE) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
            return INNER_ERR;
        }
        res = uriPermMgr->GrantUriPermissionPrivileged(rawData, flag, targetTokenId, funcResult);
        if (res != ERR_OK) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
            return INNER_ERR;
        }
        return funcResult;
    }
    res = uriPermMgr->GrantUriPermissionPrivileged(uriStrVec, flag, targetTokenId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermissionWithType(const std::vector<Uri> &uriVec, uint32_t flag,
    const std::string &targetBundleName, int32_t appIndex, uint32_t initiatorTokenId, int32_t hideSensitiveType,
    const std::vector<int32_t> &permissionTypes, int32_t userId)
{
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT || permissionTypes.size() != uriVec.size()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "invalid param: %{public}d, %{public}zu, %{public}zu",
            MAX_URI_COUNT, uriVec.size(), permissionTypes.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->GrantUriPermissionWithType(uriVec, flag, targetBundleName, appIndex,
        initiatorTokenId, hideSensitiveType, permissionTypes, userId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermission(const std::vector<std::string>& uriVec,
    uint32_t flag, uint32_t targetTokenId, uint32_t oriCallerTokenId)
{
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, uriVec size: %{public}zu",
            MAX_URI_COUNT, uriVec.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    TAG_LOGD(AAFwkTag::URIPERMMGR, "GrantUriPermission with tokenId call");
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    bool isWriteUriByRawData = CheckUseRawData();
    ErrCode res = INNER_ERR;
    int32_t funcResult = INNER_ERR;
    if (isWriteUriByRawData) {
        UriPermissionRawData rawData;
        StringVecToRawData(uriVec, rawData);
        if (rawData.size > MAX_IPC_RAW_DATA_SIZE) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
            return INNER_ERR;
        }
        res = uriPermMgr->GrantUriPermission(rawData, flag, targetTokenId, oriCallerTokenId, funcResult);
        if (res != ERR_OK) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
            return INNER_ERR;
        }
        return funcResult;
    }
    res = uriPermMgr->GrantUriPermission(uriVec, flag, targetTokenId, oriCallerTokenId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermissionByKey(const std::string &key, uint32_t flag,
    uint32_t targetTokenId)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "GrantUriPermissionByKey call");
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto ret = uriPermMgr->GrantUriPermissionByKey(key, flag, targetTokenId, funcResult);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", ret);
        return INNER_ERR;
    }
    return funcResult;
}

int32_t UriPermissionManagerClient::GrantUriPermissionByKeyAsCaller(const std::string &key, uint32_t flag,
    uint32_t callerTokenId, uint32_t targetTokenId)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "GrantUriPermissionByKeyAsCaller call");
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto ret = uriPermMgr->GrantUriPermissionByKeyAsCaller(key, flag, callerTokenId, targetTokenId, funcResult);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", ret);
        return INNER_ERR;
    }
    return funcResult;
}

int UriPermissionManagerClient::RevokeAllUriPermissions(const uint32_t tokenId)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->RevokeAllUriPermissions(tokenId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

int UriPermissionManagerClient::RevokeUriPermissionManually(const Uri &uri, const std::string bundleName,
    int32_t appIndex, int32_t userId)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->RevokeUriPermissionManually(uri, bundleName, appIndex, userId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

bool UriPermissionManagerClient::VerifyUriPermission(const Uri& uri, uint32_t flag, uint32_t tokenId)
{
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return false;
    }
    bool funcResult = false;
    auto res = uriPermMgr->VerifyUriPermission(uri, flag, tokenId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC fail, error:%{public}d", res);
        return false;
    }
    return funcResult;
}

std::vector<bool> UriPermissionManagerClient::CheckUriAuthorization(const std::vector<std::string> &uriVec,
    uint32_t flag, uint32_t tokenId)
{
    uint32_t size = uriVec.size();
    TAG_LOGI(AAFwkTag::URIPERMMGR, "flag:%{public}u, tokenId:%{public}u", flag, tokenId);
    std::vector<bool> errorRes(size, false);
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, uriVec size: %{public}zu",
            MAX_URI_COUNT, uriVec.size());
        return errorRes;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return errorRes;
    }
    bool isWriteUriByRawData = CheckUseRawData();
    if (isWriteUriByRawData) {
        UriPermissionRawData resRawData;
        UriPermissionRawData rawData;
        StringVecToRawData(uriVec, rawData);
        if (rawData.size > MAX_IPC_RAW_DATA_SIZE) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
            return errorRes;
        }
        uriPermMgr->CheckUriAuthorization(rawData, flag, tokenId, resRawData);
        auto result = RawDataToBoolVec(resRawData, errorRes);
        if (!result) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "RawDataToBoolVec failed");
            return errorRes;
        }
    } else {
        std::vector<bool> funcResult;
        uriPermMgr->CheckUriAuthorization(uriVec, flag, tokenId, funcResult);
        errorRes = funcResult;
    }
    if (errorRes.size() != uriVec.size()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "invalid result");
        errorRes = std::vector<bool>(uriVec.size(), false);
    }
    return errorRes;
}

std::vector<CheckResult> UriPermissionManagerClient::CheckUriAuthorizationWithType(
    const std::vector<std::string> &uriVec, uint32_t flag, uint32_t tokenId)
{
    TAG_LOGI(AAFwkTag::URIPERMMGR, "flag:%{public}u, tokenId:%{public}u", flag, tokenId);
    if (uriVec.empty() || uriVec.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "Invalid uriVec %{public}zu-%{public}d", uriVec.size(), MAX_URI_COUNT);
        return std::vector<CheckResult>(uriVec.size(), CheckResult());
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return std::vector<CheckResult>(uriVec.size(), CheckResult());
    }
    std::vector<CheckResult> funcResult;
    uriPermMgr->CheckUriAuthorizationWithType(uriVec, flag, tokenId, funcResult);
    if (funcResult.size() != uriVec.size()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "invalid result: %{public}zu-%{public}zu", uriVec.size(), funcResult.size());
        return std::vector<CheckResult>(uriVec.size(), CheckResult());
    }
    return funcResult;
}

sptr<IUriPermissionManager> UriPermissionManagerClient::ConnectUriPermService()
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    auto uriPermMgr = GetUriPermMgr();
    if (uriPermMgr == nullptr) {
        if (!LoadUriPermService()) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "LoadUriPermService failed");
            return nullptr;
        }
        uriPermMgr = GetUriPermMgr();
        if (uriPermMgr == nullptr || uriPermMgr->AsObject() == nullptr) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "GetUriPermMgr failed");
            return nullptr;
        }
        const auto& onClearProxyCallback = [](const wptr<IRemoteObject> &remote) {
            UriPermissionManagerClient::GetInstance().ClearProxy(remote);
        };
        sptr<UpmsDeathRecipient> recipient(new UpmsDeathRecipient(onClearProxyCallback));
        uriPermMgr->AsObject()->AddDeathRecipient(recipient);
        TAG_LOGI(AAFwkTag::URIPERMMGR, "register death recipient for uriperm service");
    }
    TAG_LOGD(AAFwkTag::URIPERMMGR, "End");
    return uriPermMgr;
}

bool UriPermissionManagerClient::LoadUriPermService()
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    auto systemAbilityMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "GetSystemAbilityManager failed");
        return false;
    }
    bool exist = false;
    sptr<IRemoteObject> remoteObject = nullptr;
    auto startTime = std::chrono::steady_clock::now();
    for (uint32_t i = 0; ; i++) {
        remoteObject = systemAbilityMgr->CheckSystemAbility(URI_PERMISSION_MGR_SERVICE_ID, exist);
        if (remoteObject != nullptr) {
            break;
        }
        if (i % LOG_CHECK_INTERVAL == 0) {
            TAG_LOGW(AAFwkTag::URIPERMMGR, "check uriperm status %{public}d times", i);
        }
        auto currentTime = std::chrono::steady_clock::now();
        uint32_t elapsed = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - startTime).count());
        uint32_t sleepTime = BASE_SLEEP_TIME * (1 << (i / LOG_CHECK_INTERVAL));
        if (elapsed + sleepTime >= TOTAL_TIMEOUT_MS) {
            remoteObject = systemAbilityMgr->CheckSystemAbility(URI_PERMISSION_MGR_SERVICE_ID, exist);
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(sleepTime));
    }
    if (exist == false || remoteObject == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "CheckSystemAbility %{public}d failed",
            URI_PERMISSION_MGR_SERVICE_ID);
        return false;
    }

    SetUriPermMgr(remoteObject);
    TAG_LOGD(AAFwkTag::URIPERMMGR, "GetSystemAbility success");
    return true;
}

sptr<IUriPermissionManager> UriPermissionManagerClient::GetUriPermMgr()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return uriPermMgr_;
}

void UriPermissionManagerClient::SetUriPermMgr(const sptr<IRemoteObject> &remoteObject)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    std::lock_guard<std::mutex> lock(mutex_);
    uriPermMgr_ = iface_cast<IUriPermissionManager>(remoteObject);
}

void UriPermissionManagerClient::OnLoadSystemAbilitySuccess(const sptr<IRemoteObject> &remoteObject)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    SetUriPermMgr(remoteObject);
}

void UriPermissionManagerClient::OnLoadSystemAbilityFail()
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    SetUriPermMgr(nullptr);
}

void UriPermissionManagerClient::ClearProxy(const wptr<IRemoteObject> &remote)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    std::lock_guard<std::mutex> lock(mutex_);
    if (uriPermMgr_ == nullptr) {
        TAG_LOGI(AAFwkTag::URIPERMMGR, "ClearProxy: proxy is already null");
        return;
    }
    // Compare the remote binder object wrapped by the current proxy: several death recipients
    // may be registered on an old remote, and a late notification must not clear a proxy
    // that has been reconnected to a new remote.
    auto serviceRemote = uriPermMgr_->AsObject();
    if (serviceRemote != nullptr && serviceRemote == remote.promote()) {
        uriPermMgr_ = nullptr;
        TAG_LOGI(AAFwkTag::URIPERMMGR, "ClearProxy: remote is the current proxy, proxy cleared");
        return;
    }
    TAG_LOGI(AAFwkTag::URIPERMMGR, "ClearProxy: remote is not the current proxy, proxy kept, "
        "serviceRemoteNull:%{public}d", serviceRemote == nullptr);
}

void UriPermissionManagerClient::UpmsDeathRecipient::OnRemoteDied(const wptr<IRemoteObject>& remote)
{
    TAG_LOGE(AAFwkTag::URIPERMMGR, "call");
    proxy_(remote);
}

void UriPermissionManagerClient::SetUriPermServiceStarted()
{
    isUriPermServiceStarted_.store(true);
}

bool UriPermissionManagerClient::IsUriPermServiceStarted()
{
    return isUriPermServiceStarted_.load();
}

int32_t UriPermissionManagerClient::ClearPermissionTokenByMap(uint32_t tokenId)
{
    if (!IsUriPermServiceStarted()) {
        TAG_LOGD(AAFwkTag::URIPERMMGR, "upms is not started");
        return ERR_UPMS_SERVICE_NOT_START;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->ClearPermissionTokenByMap(tokenId, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

bool UriPermissionManagerClient::RawDataToBoolVec(const UriPermissionRawData& rawData, std::vector<bool>& boolVec)
{
    if (rawData.data == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null data");
        return false;
    }
    if (rawData.size == 0 || rawData.size > MAX_IPC_RAW_DATA_SIZE) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "size invalid: %{public}u", rawData.size);
        return false;
    }
    std::stringstream ss;
    ss.write(reinterpret_cast<const char *>(rawData.data), rawData.size);
    if (!ss.good()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "write rawData to stream failed, size:%{public}u", rawData.size);
        return false;
    }
    ss.seekg(0, std::ios::beg);
    uint32_t boolCount = 0;
    ss.read(reinterpret_cast<char*>(&boolCount), sizeof(boolCount));
    if (!ss.good()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "read boolCount failed");
        return false;
    }
    if (boolCount != boolVec.size()) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "vector size not match");
        return false;
    }
    if (boolCount == 0 || boolCount > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "boolVec empty or exceed maxSize %{public}d, boolCount: %{public}d",
            MAX_URI_COUNT, boolCount);
        return false;
    }
    for (uint32_t i = 0; i < boolCount; ++i) {
        char resChar;
        ss.read(reinterpret_cast<char *>(&resChar), sizeof(resChar));
        if (!ss.good()) {
            TAG_LOGE(AAFwkTag::URIPERMMGR, "read bool char failed, index:%{public}u", i);
            return false;
        }
        boolVec.at(i) = (resChar != 0);
    }
    return true;
}

void UriPermissionManagerClient::StringVecToRawData(const std::vector<std::string>& stringVec,
    UriPermissionRawData& rawData)
{
    std::stringstream ss;
    uint32_t stringCount = stringVec.size();
    ss.write(reinterpret_cast<const char*>(&stringCount), sizeof(stringCount));

    for (uint32_t i = 0; i < stringCount; ++i) {
        uint32_t strLen = stringVec[i].length();
        ss.write(reinterpret_cast<const char*>(&strLen), sizeof(strLen));
        ss.write(stringVec[i].c_str(), strLen);
    }
    std::string result = ss.str();
    rawData.ownedData = std::move(result);
    rawData.data = rawData.ownedData.data();
    rawData.size = rawData.ownedData.size();
}

#ifdef ABILITY_RUNTIME_FEATURE_SANDBOXMANAGER
int32_t UriPermissionManagerClient::Active(const std::vector<PolicyInfo> &policy, std::vector<uint32_t> &result)
{
    TAG_LOGD(AAFwkTag::URIPERMMGR, "call");
    if (policy.empty() || policy.size() > MAX_URI_COUNT) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "uriVec empty or exceed maxSize %{public}d, policy size: %{public}zu",
            MAX_URI_COUNT, policy.size());
        return ERR_URI_LIST_OUT_OF_RANGE;
    }
    auto uriPermMgr = ConnectUriPermService();
    if (uriPermMgr == nullptr) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "null uriPermMgr");
        return INNER_ERR;
    }
    UriPermissionRawData policyRawData;
    PolicyInfoToRawData(policy, policyRawData);
    if (policyRawData.size > MAX_IPC_RAW_DATA_SIZE) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "rawData is too large");
        return INNER_ERR;
    }
    int32_t funcResult = INNER_ERR;
    auto res = uriPermMgr->Active(policyRawData, result, funcResult);
    if (res != ERR_OK) {
        TAG_LOGE(AAFwkTag::URIPERMMGR, "IPC failed, error:%{public}d", res);
        return INNER_ERR;
    }
    return funcResult;
}

void UriPermissionManagerClient::PolicyInfoToRawData(const std::vector<PolicyInfo>& policy,
    UriPermissionRawData& policyRawData)
{
    std::stringstream ss;
    uint32_t policyNum = policy.size();
    ss.write(reinterpret_cast<const char *>(&policyNum), sizeof(policyNum));
    for (uint32_t i = 0; i < policyNum; i++) {
        uint32_t pathLen = policy[i].path.length();
        ss.write(reinterpret_cast<const char *>(&pathLen), sizeof(pathLen));
        ss.write(policy[i].path.c_str(), pathLen);
        ss.write(reinterpret_cast<const char *>(&policy[i].mode), sizeof(policy[i].mode));
    }
    std::string result = ss.str();
    policyRawData.ownedData = std::move(result);
    policyRawData.data = policyRawData.ownedData.data();
    policyRawData.size = policyRawData.ownedData.size();
}
#endif // ABILITY_RUNTIME_FEATURE_SANDBOXMANAGER
}  // namespace AAFwk
}  // namespace OHOS
