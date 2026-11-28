/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "launch_service.h"

#include <new>

#include "app_mgr_proxy.h"
#include "app_service_manager.h"
#include "ability_manager_errors.h"
#include "hilog_tag_wrapper.h"
#include "ipc_inner_object.h"
#include "ipc_types.h"
#include "iremote_object.h"
#include "launch_service_internal.h"
#include "message_parcel.h"

using namespace OHOS;

namespace {

sptr<AppExecFwk::IAppMgr> GetAppMgrProxy()
{
    auto remote = AppExecFwk::AppServiceManager().GetAppMgrService();
    if (remote == nullptr) {
        return nullptr;
    }
    return sptr<AppExecFwk::AppMgrProxy>::MakeSptr(remote);
}

AbilityRuntime_ErrorCode ConvertInternalError(int32_t internalCode)
{
    switch (internalCode) {
        case ERR_OK:
            return ABILITY_RUNTIME_ERROR_CODE_NO_ERROR;
        case OHOS::AAFwk::ERR_LAUNCH_SERVICE_ALREADY_REGISTERED:
            return ABILITY_RUNTIME_ERROR_CODE_ALREADY_PUBLISHED;
        case OHOS::AAFwk::ERR_LAUNCH_SERVICE_NOT_RUNNING:
        case OHOS::AAFwk::ERR_LAUNCH_SERVICE_IPC_NOT_PROVIDED:
            return ABILITY_RUNTIME_ERROR_CODE_INVALID_SERVICE;
        default:
            return ABILITY_RUNTIME_ERROR_CODE_INTERNAL;
    }
}
} // namespace

namespace OHOS {
namespace AbilityRuntime {

int LaunchServiceSchedulerStub::OnRemoteRequest(
    uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
{
    if (data.ReadInterfaceToken() != ILaunchServiceScheduler::GetDescriptor()) {
        return ERR_INVALID_STATE;
    }
    if (code == ILaunchServiceScheduler::ON_CLIENT_CONNECT) {
        OnClientConnect();
        return ERR_OK;
    }
    if (code == ILaunchServiceScheduler::ON_CLIENT_DISCONNECT) {
        OnClientDisconnect();
        return ERR_OK;
    }
    return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
}

void LaunchServiceSchedulerStub::OnClientConnect()
{
    if (handle_ == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "OnClientConnect invalid handle");
        return;
    }
    OH_AbilityRuntime_LaunchService_OnConnectFunc onConnectFunc = nullptr;
    {
        std::lock_guard<std::mutex> lock(handle_->dataMutex);
        onConnectFunc = handle_->onConnectFunc;
    }
    if (onConnectFunc == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "OnClientConnect callback not registered");
        return;
    }
    std::lock_guard<std::mutex> lock(callbackMutex_);
    auto stub = onConnectFunc(handle_);
    auto proxy = GetAppMgrProxy();
    if (proxy == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "OnClientConnect get appmgr proxy failed");
        return;
    }
    if (stub == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "OnClientConnect onConnectFunc returned null stub");
        proxy->OnLaunchServiceStubReady(nullptr);
        return;
    }
    proxy->OnLaunchServiceStubReady(stub->remote);
}

void LaunchServiceSchedulerStub::OnClientDisconnect()
{
    if (handle_ == nullptr) {
        return;
    }
    OH_AbilityRuntime_LaunchService_OnDisconnectFunc onDisconnectFunc = nullptr;
    {
        std::lock_guard<std::mutex> lock(handle_->dataMutex);
        onDisconnectFunc = handle_->onDisconnectFunc;
    }
    if (onDisconnectFunc == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(callbackMutex_);
    onDisconnectFunc(handle_);
}

} // namespace AbilityRuntime
} // namespace OHOS

#ifdef __cplusplus
extern "C" {
#endif

OH_AbilityRuntime_LaunchServiceHandle OH_AbilityRuntime_LaunchService_Create(void)
{
    auto service = new (std::nothrow) OH_AbilityRuntime_LaunchService();
    if (service == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "null launch service");
        return nullptr;
    }
    return service;
}

AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(
    OH_AbilityRuntime_LaunchServiceHandle service,
    OH_AbilityRuntime_LaunchService_OnConnectFunc onConnectFunc)
{
    if (service == nullptr || onConnectFunc == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "invalid params");
        return ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID;
    }
    std::lock_guard<std::mutex> lock(service->dataMutex);
    service->onConnectFunc = onConnectFunc;
    return ABILITY_RUNTIME_ERROR_CODE_NO_ERROR;
}

AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(
    OH_AbilityRuntime_LaunchServiceHandle service,
    OH_AbilityRuntime_LaunchService_OnDisconnectFunc onDisconnectFunc)
{
    if (service == nullptr || onDisconnectFunc == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "invalid params");
        return ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID;
    }
    std::lock_guard<std::mutex> lock(service->dataMutex);
    service->onDisconnectFunc = onDisconnectFunc;
    return ABILITY_RUNTIME_ERROR_CODE_NO_ERROR;
}

AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_Publish(OH_AbilityRuntime_LaunchServiceHandle service)
{
    if (service == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "invalid params");
        return ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID;
    }
    std::lock_guard<std::mutex> lock(service->dataMutex);
    if (service->onConnectFunc == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "onConnectFunc not registered");
        return ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID;
    }
    if (service->published) {
        TAG_LOGE(AAFwkTag::APPKIT, "launch service already published");
        return ABILITY_RUNTIME_ERROR_CODE_ALREADY_PUBLISHED;
    }
    auto schedulerStub = new (std::nothrow) AbilityRuntime::LaunchServiceSchedulerStub(service);
    if (schedulerStub == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "create scheduler stub failed");
        return ABILITY_RUNTIME_ERROR_CODE_INTERNAL;
    }
    service->scheduler = schedulerStub->AsObject();
    auto proxy = GetAppMgrProxy();
    if (proxy == nullptr) {
        TAG_LOGE(AAFwkTag::APPKIT, "get appmgr proxy failed");
        service->scheduler = nullptr;
        return ABILITY_RUNTIME_ERROR_CODE_INTERNAL;
    }
    auto ret = proxy->PublishLaunchService(service->scheduler);
    if (ret != ERR_OK) {
        TAG_LOGE(AAFwkTag::APPKIT, "publish launch service failed: %{public}d", ret);
        service->scheduler = nullptr;
        return ConvertInternalError(ret);
    }
    service->published = true;
    return ABILITY_RUNTIME_ERROR_CODE_NO_ERROR;
}

#ifdef __cplusplus
} // extern "C"
#endif
