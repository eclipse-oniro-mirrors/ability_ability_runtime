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

import { BusinessError } from '@ohos.base';
import { LaunchServiceDescriptor as _LaunchServiceDescriptor } from './application/LaunchServiceDescriptor';
import { LaunchServiceInformation as _LaunchServiceInformation } from './application/LaunchServiceInformation';
import { LaunchServiceObserver as _LaunchServiceObserver } from './application/LaunchServiceObserver';
import { LaunchServiceConnectCallback as _LaunchServiceConnectCallback }
    from './application/LaunchServiceConnectCallback';
import { LaunchServiceProcessStateData as _LaunchServiceProcessStateData }
    from './application/LaunchServiceProcessStateData';
import { LaunchServiceStateData as _LaunchServiceStateData } from './application/LaunchServiceStateData';
import AsyncCallbackWrapper from './utils/AbilityUtils';
import { AbilityUtils } from './utils/AbilityUtils';

const ERROR_CODE_INVALID_PARAM: int = 401;

function checkNonEmptyString(value: string, name: string): void
{
    if (value.length == 0) {
        throw AbilityUtils.createBusinessError(
            ERROR_CODE_INVALID_PARAM, `Parameter error. ${name} must not be empty.`);
    }
}

function checkNonNegative(value: int, name: string): void
{
    if (value < 0) {
        throw AbilityUtils.createBusinessError(
            ERROR_CODE_INVALID_PARAM, `Parameter error. ${name} must not be negative.`);
    }
}

function checkAppIndex(value: int, name: string): void
{
    checkNonNegative(value, name);
    if (value > 1000) {
        throw AbilityUtils.createBusinessError(
            ERROR_CODE_INVALID_PARAM, `Parameter error. ${name} must not exceed 1000.`);
    }
}

function checkDescriptor(descriptor: _LaunchServiceDescriptor): void
{
    checkNonEmptyString(descriptor.bundleName, 'descriptor.bundleName');
    checkNonEmptyString(descriptor.moduleName, 'descriptor.moduleName');
    checkNonEmptyString(descriptor.serviceName, 'descriptor.serviceName');
    checkNonNegative(descriptor.userId ?? 0, 'descriptor.userId');
    checkAppIndex(descriptor.appIndex ?? 0, 'descriptor.appIndex');
}

function invokeLaunchServiceOperation(descriptor: _LaunchServiceDescriptor,
    operation: (descriptor: _LaunchServiceDescriptor, callback: AsyncCallbackWrapper<void>) => void): Promise<void>
{
    checkDescriptor(descriptor);
    return new Promise<void>((resolve: (data: undefined) => void,
        reject: (reason: BusinessError) => void): void => {
        const callback = new AsyncCallbackWrapper<void>((error: BusinessError | null): void => {
            if (error == null || error.code == 0) {
                resolve(undefined);
            } else {
                reject(error);
            }
        });
        taskpool.execute((): void => operation(descriptor, callback));
    });
}

export default namespace launchServiceManager {
    loadLibrary('launch_service_manager_ani.z')
    export native function nativeRegister(descriptor: LaunchServiceDescriptor,
        callback: AsyncCallbackWrapper<void>): void;
    export native function nativeUnregister(descriptor: LaunchServiceDescriptor,
        callback: AsyncCallbackWrapper<void>): void;
    export native function nativeStart(descriptor: LaunchServiceDescriptor,
        callback: AsyncCallbackWrapper<void>): void;
    export native function nativeStop(descriptor: LaunchServiceDescriptor,
        callback: AsyncCallbackWrapper<void>): void;
    export native function nativeGetInformation(descriptor: LaunchServiceDescriptor,
        callback: AsyncCallbackWrapper<LaunchServiceInformation>): void;
    export native function nativeGetAllRegisteredInformation(userId: int,
        callback: AsyncCallbackWrapper<Array<LaunchServiceInformation>>): void;
    export native function nativeCheckToken(token: Uint8Array): boolean;
    export native function nativeSetLaunchServicesEnabled(bundleName: string, userId: int, appIndex: int,
        enable: boolean, token: Uint8Array | undefined, callback: AsyncCallbackWrapper<void>): void;
    export native function nativeOnLaunchServiceObserver(observer: LaunchServiceObserver): int;
    export native function nativeOffLaunchServiceObserver(observerId: int,
        callback: AsyncCallbackWrapper<void>): void;
    export native function nativeConnectService(descriptor: LaunchServiceDescriptor,
        callback: LaunchServiceConnectCallback): int;
    export native function nativeDisconnectService(connectionId: int,
        callback: AsyncCallbackWrapper<void>): void;

    export enum LaunchServiceState {
        NOT_REGISTERED = 0,
        ENABLED = 1,
        DISABLED = 2
    }

    export enum LaunchServiceProcessState {
        CREATED = 0,
        TERMINATED = 1
    }

    export enum LaunchServiceType {
        DAEMON = 0,
        AGENT = 1
    }

    export type LaunchServiceDescriptor = _LaunchServiceDescriptor;
    export type LaunchServiceInformation = _LaunchServiceInformation;
    export type LaunchServiceObserver = _LaunchServiceObserver;
    export type LaunchServiceConnectCallback = _LaunchServiceConnectCallback;
    export type LaunchServiceStateData = _LaunchServiceStateData;
    export type LaunchServiceProcessStateData = _LaunchServiceProcessStateData;

    export function register(descriptor: LaunchServiceDescriptor): Promise<void>
    {
        return invokeLaunchServiceOperation(descriptor, launchServiceManager.nativeRegister);
    }

    export function unregister(descriptor: LaunchServiceDescriptor): Promise<void>
    {
        return invokeLaunchServiceOperation(descriptor, launchServiceManager.nativeUnregister);
    }

    export function start(descriptor: LaunchServiceDescriptor): Promise<void>
    {
        return invokeLaunchServiceOperation(descriptor, launchServiceManager.nativeStart);
    }

    export function stop(descriptor: LaunchServiceDescriptor): Promise<void>
    {
        return invokeLaunchServiceOperation(descriptor, launchServiceManager.nativeStop);
    }

    export function getInformation(descriptor: LaunchServiceDescriptor): Promise<LaunchServiceInformation>
    {
        checkDescriptor(descriptor);
        return new Promise<LaunchServiceInformation>((resolve: (value: LaunchServiceInformation) => void,
            reject: (reason: BusinessError) => void): void => {
            const callback = new AsyncCallbackWrapper<LaunchServiceInformation>(
                (error: BusinessError | null, value: LaunchServiceInformation | undefined): void => {
                    if (error == null || error.code == 0) {
                        resolve(value as LaunchServiceInformation);
                    } else {
                        reject(error);
                    }
                });
            taskpool.execute((): void => launchServiceManager.nativeGetInformation(descriptor, callback));
        });
    }

    export function getAllRegisteredInformation(userId?: int): Promise<Array<LaunchServiceInformation>>
    {
        const resolvedUserId: int = userId ?? -3;
        if (userId !== undefined) {
            checkNonNegative(resolvedUserId, 'userId');
        }
        return new Promise<Array<LaunchServiceInformation>>((resolve: (value: Array<LaunchServiceInformation>) => void,
            reject: (reason: BusinessError) => void): void => {
            const callback = new AsyncCallbackWrapper<Array<LaunchServiceInformation>>(
                (error: BusinessError | null, value: Array<LaunchServiceInformation> | undefined): void => {
                    if (error == null || error.code == 0) {
                        resolve(value as Array<LaunchServiceInformation>);
                    } else {
                        reject(error);
                    }
                });
            taskpool.execute((): void => launchServiceManager.nativeGetAllRegisteredInformation(resolvedUserId, callback));
        });
    }

    export function setLaunchServicesEnabled(bundleName: string, userId: int, appIndex: int,
        enabled: boolean, token?: Uint8Array): Promise<void>
    {
        checkNonEmptyString(bundleName, 'bundleName');
        checkNonNegative(userId, 'userId');
        checkAppIndex(appIndex, 'appIndex');
        if (token !== undefined && !launchServiceManager.nativeCheckToken(token)) {
            throw AbilityUtils.createBusinessError(
                ERROR_CODE_INVALID_PARAM, 'Parameter error. token must be a valid Uint8Array.');
        }
        return new Promise<void>((resolve: (data: undefined) => void,
            reject: (reason: BusinessError) => void): void => {
            const callback = new AsyncCallbackWrapper<void>((error: BusinessError | null): void => {
                if (error == null || error.code == 0) {
                    resolve(undefined);
                } else {
                    reject(error);
                }
            });
            taskpool.execute((): void =>
                launchServiceManager.nativeSetLaunchServicesEnabled(
                    bundleName, userId, appIndex, enabled, token, callback));
        });
    }

    export function onLaunchServiceObserver(observer: LaunchServiceObserver): int
    {
        return launchServiceManager.nativeOnLaunchServiceObserver(observer);
    }

    export function offLaunchServiceObserver(observerId: int): Promise<void>
    {
        return new Promise<void>((resolve: (data: undefined) => void,
            reject: (reason: BusinessError) => void): void => {
            const callback = new AsyncCallbackWrapper<void>((error: BusinessError | null): void => {
                if (error == null || error.code == 0) {
                    resolve(undefined);
                } else {
                    reject(error);
                }
            });
            taskpool.execute((): void => launchServiceManager.nativeOffLaunchServiceObserver(observerId, callback));
        });
    }

    export function connectService(descriptor: LaunchServiceDescriptor,
        callback: LaunchServiceConnectCallback): int
    {
        checkDescriptor(descriptor);
        return launchServiceManager.nativeConnectService(descriptor, callback);
    }

    export function disconnectService(connectionId: int): Promise<void>
    {
        if (connectionId <= 0) {
            throw AbilityUtils.createBusinessError(
                ERROR_CODE_INVALID_PARAM, 'Parameter error. connectionId must be a positive integer.');
        }
        return new Promise<void>((resolve: (data: undefined) => void,
            reject: (reason: BusinessError) => void): void => {
            const callback = new AsyncCallbackWrapper<void>((error: BusinessError | null): void => {
                if (error == null || error.code == 0) {
                    resolve(undefined);
                } else {
                    reject(error);
                }
            });
            taskpool.execute((): void => launchServiceManager.nativeDisconnectService(connectionId, callback));
        });
    }
}
