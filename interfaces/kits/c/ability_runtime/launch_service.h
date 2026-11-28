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

/**
 * @addtogroup AbilityRuntime
 * @{
 *
 * @brief Provides a group of C interfaces for a binary process to release LaunchService to the system so that the
 * system can route connection requests to the binary process.
 *
 * @since 26.1.0
 */

/**
 * @file launch_service.h
 *
 * @brief Declares the LaunchService API used by an independent binary process. The API is used to release services and
 * receive callbacks from the connection and disconnection lifecycle delivered by the system.
 *
 * @syscap SystemCapability.Ability.AbilityRuntime.Core
 * @include <AbilityKit/ability_runtime/launch_service.h>
 * @library libability_runtime.so
 * @kit AbilityKit
 * @since 26.1.0
 */

#ifndef ABILITY_RUNTIME_LAUNCH_SERVICE_H
#define ABILITY_RUNTIME_LAUNCH_SERVICE_H

#include "ability_runtime_common.h"
// OHIPCRemoteStub is only used as an opaque pointer below, so a forward declaration is
// sufficient and keeps this header self-contained. bundle_framework ships an internal
// header with the same file name; when its "launch_service.h" include falls through to
// this directory, an IPCKit include here would break consumers without ipc_capi.
struct OHIPCRemoteStub;
typedef struct OHIPCRemoteStub OHIPCRemoteStub;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Defines the LaunchService structure. This structure is returned by
 * {@link OH_AbilityRuntime_LaunchService_Create}, indicating a server instance that can be published to the system.
 *
 * @since 26.1.0
 */
typedef struct OH_AbilityRuntime_LaunchService OH_AbilityRuntime_LaunchService;

/**
 * @brief Defines the pointer to {@link OH_AbilityRuntime_LaunchService}.
 *
 * @since 26.1.0
 */
typedef OH_AbilityRuntime_LaunchService *OH_AbilityRuntime_LaunchServiceHandle;

/**
 * @brief Callback triggered when a client connects to a published LaunchService. The system holds the
 * {@link OHIPCRemoteProxy} object corresponding to the {@link OHIPCRemoteStub} returned by the callback until all
 * clients are disconnected.
 *
 * @param service [in] Point to the published {@link OH_AbilityRuntime_LaunchService} instance.
 * @return Returns a pointer to {@link OHIPCRemoteStub} for communication with the client. If NULL is returned, the
 *     connection fails.
 *
 * @since 26.1.0
 */
typedef OHIPCRemoteStub *(*OH_AbilityRuntime_LaunchService_OnConnectFunc)(
    OH_AbilityRuntime_LaunchServiceHandle service);

/**
 * @brief Callback triggered when all clients are disconnected from LaunchService.
 *
 * @param service [in] Point to the published {@link OH_AbilityRuntime_LaunchService} instance.
 *
 * @since 26.1.0
 */
typedef void (*OH_AbilityRuntime_LaunchService_OnDisconnectFunc)(
    OH_AbilityRuntime_LaunchServiceHandle service);

/**
 * @brief Create a LaunchService handle. The initial state of the returned handle is unpublished, and no callbacks are
 * registered. Register lifecycle callback through {@link OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc} and
 * {@link OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc}, and then invoke
 * {@link OH_AbilityRuntime_LaunchService_Publish} to release the service. The LaunchService should be created and
 * released once during the process initialization phase and remain valid throughout the process life cycle. Therefore,
 * no explicit release interface is provided.
 *
 * @return If the operation is successful, a pointer to the newly created {@link OH_AbilityRuntime_LaunchService}
 *     instance is returned. Otherwise, NULL is returned(for example, if the memory is low).
 * @since 26.1.0
 */
OH_AbilityRuntime_LaunchServiceHandle OH_AbilityRuntime_LaunchService_Create(void);

/**
 * @brief Register the {@link OH_AbilityRuntime_LaunchService_OnConnectFunc} callback with LaunchService. The callback
 * must be registered before {@link OH_AbilityRuntime_LaunchService_Publish} is called. Otherwise, the service cannot
 * return the remote object to the connected client. Repeated registration will overwrite the previously registered
 * callback.
 *
 * @param service [in] Point to a {@link OH_AbilityRuntime_LaunchService} instance.
 * @param onConnectFunc [in] onConnect callback function, which cannot be null.
 * @return <ul>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_NO_ERROR} success.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID} if service or onConnectFunc is NULL.</li>
 *     </ul>
 * @since 26.1.0
 */
AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc(
    OH_AbilityRuntime_LaunchServiceHandle service,
    OH_AbilityRuntime_LaunchService_OnConnectFunc onConnectFunc);

/**
 * @brief Register the {@link OH_AbilityRuntime_LaunchService_OnDisconnectFunc} callback with LaunchService. The
 * callback must be registered before {@link OH_AbilityRuntime_LaunchService_Publish} is called. Repeated registration
 * will overwrite the previously registered callback.
 *
 * @param service [in] Point to a {@link OH_AbilityRuntime_LaunchService} instance.
 * @param onDisconnectFunc [in] onDisconnect callback function, which cannot be null.
 * @return <ul>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_NO_ERROR} success.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID} if service or onDisconnectFunc is NULL.</li>
 *     </ul>
 * @since 26.1.0
 */
AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc(
    OH_AbilityRuntime_LaunchServiceHandle service,
    OH_AbilityRuntime_LaunchService_OnDisconnectFunc onDisconnectFunc);

/**
 * @brief Publish the LaunchService to the system so that clients can route connection requests to the service. The
 * process that invokes this API must be a LaunchService process, and provideIpcService must be set to true for services
 * declared in module.json5. Before calling, you must register the connection and disconnection callback through
 * {@link OH_AbilityRuntime_LaunchService_RegisterOnConnectFunc} and
 * {@link OH_AbilityRuntime_LaunchService_RegisterOnDisconnectFunc}. If the onConnect callback is not registered, the
 * client connection will fail. After the release is successful, when the client connects to the service for the first
 * time, the system triggers the registered {@link OH_AbilityRuntime_LaunchService_OnConnectFunc} callback and returns
 * the {@link OHIPCRemoteProxy} object corresponding to {@link OHIPCRemoteStub} returned by the callback to the client.
 * The system caches the {@link OHIPCRemoteProxy} object. When the client connects to the system, the cached object is
 * directly returned and the OnConnect callback is not triggered. The
 * {@link OH_AbilityRuntime_LaunchService_OnDisconnectFunc} callback is triggered when all clients are disconnected.
 * LaunchService is usually published only once during the process initialization phase.
 *
 * @param service [in] Point to a {@link OH_AbilityRuntime_LaunchService} instance.
 * @return <ul>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_NO_ERROR} if the call is successful.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_PARAM_INVALID} if service is NULL.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_INTERNAL} if connecting to the system service fails.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_ALREADY_PUBLISHED} if the service is already published.</li>
 *     <li>{@link ABILITY_RUNTIME_ERROR_CODE_INVALID_SERVICE} if the service is invalid.</li>
 *     </ul>
 * @since 26.1.0
 */
AbilityRuntime_ErrorCode OH_AbilityRuntime_LaunchService_Publish(
    OH_AbilityRuntime_LaunchServiceHandle service);

#ifdef __cplusplus
}
#endif

/** @} */
#endif // ABILITY_RUNTIME_LAUNCH_SERVICE_H
