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
import AsyncCallbackWrapper from './utils/AbilityUtils';
import { BusinessError } from '@ohos.base';
import Context from 'application.Context';

export default namespace taskManager {
loadLibraryWithPermissionCheck("taskmanager_ani.z", "@ohos.app.agent.taskManager")

export interface TaskOptions {
    timeout?: int;
}

export interface AgentTask {
    readonly title: string;
    readonly description?: string;
    readonly context: AgentTaskContext;
}

export interface AgentTaskCreateOptions {
    description?: string;
}

export interface AgentTaskContext {
    startAgentTask(): Promise<void>;
    finishAgentTask(): Promise<void>;
}

export native function nativeStartAgentTask(localId: string, callback: AsyncCallbackWrapper<void>): void;
export native function nativeFinishAgentTask(localId: string, callback: AsyncCallbackWrapper<void>): void;

// Implementation of AgentTaskContext. localId is the identity the start/finish
// channels are keyed by; it stays private so it never leaks to the caller.
class AgentTaskContextImpl implements AgentTaskContext {
    private localId: string = '';

    constructor(localId: string) {
        this.localId = localId;
    }

    startAgentTask(): Promise<void> {
        return new Promise<void>((resolve, reject) => {
            let localId = this.localId;
            let call = new AsyncCallbackWrapper<void>((err: BusinessError | null) => {
                if (err == null || err.code == 0) {
                    resolve(undefined);
                } else {
                    reject(err);
                }
            });
            taskpool.execute((): void => {
                try {
                    taskManager.nativeStartAgentTask(localId, call);
                } catch (err) {
                    reject(err as BusinessError);
                }
            });
        });
    }

    finishAgentTask(): Promise<void> {
        return new Promise<void>((resolve, reject) => {
            let localId = this.localId;
            let call = new AsyncCallbackWrapper<void>((err: BusinessError | null) => {
                if (err == null || err.code == 0) {
                    resolve(undefined);
                } else {
                    reject(err);
                }
            });
            taskpool.execute((): void => {
                try {
                    taskManager.nativeFinishAgentTask(localId, call);
                } catch (err) {
                    reject(err as BusinessError);
                }
            });
        });
    }
}

// Implementation of AgentTask; an empty description stays unset, as in the dynamic
// implementation.
class AgentTaskImpl implements AgentTask {
    readonly title: string;
    readonly description?: string;
    readonly context: AgentTaskContext;

    constructor(title: string, description: string, context: AgentTaskContext) {
        this.title = title;
        this.context = context;
        if (description != '') {
            this.description = description;
        }
    }
}

export native function nativeCreateAgentTask(context: Context, title: string, callback: AsyncCallbackWrapper<string>,
    options?: AgentTaskCreateOptions): void;
export function createAgentTask(context: Context, title: string, options?: AgentTaskCreateOptions): Promise<AgentTask> {
    return new Promise<AgentTask>((resolve, reject) => {
        let call = new AsyncCallbackWrapper<string>((err: BusinessError | null, localId: string | undefined) => {
            if (err != null && err.code != 0) {
                reject(err);
                return;
            }
            resolve(new AgentTaskImpl(title, options?.description ?? '', new AgentTaskContextImpl(localId ?? '')));
        });
        taskpool.execute((): void => {
            try {
                taskManager.nativeCreateAgentTask(context, title, call, options);
            } catch (err) {
                reject(err as BusinessError);
            }
        });
    });
}

export native function nativeStartTask(taskId: string, callback: AsyncCallbackWrapper<void>,
    taskOptions?: TaskOptions): void;
export function startTask(taskId: string, taskOptions?: TaskOptions): Promise<void> {
    return new Promise<void>((resolve, reject) => {
        let call = new AsyncCallbackWrapper<void>((err: BusinessError | null) => {
            if (err == null || err.code == 0) {
                resolve(undefined);
            } else {
                reject(err);
            }
        });
        taskpool.execute((): void => {
            try {
                taskManager.nativeStartTask(taskId, call, taskOptions);
            } catch (err) {
                reject(err as BusinessError);
            }
        });
    });
}

export native function nativeFinishTask(taskId: string, callback: AsyncCallbackWrapper<void>): void;
export function finishTask(taskId: string): Promise<void> {
    return new Promise<void>((resolve, reject) => {
        let call = new AsyncCallbackWrapper<void>((err: BusinessError | null) => {
            if (err == null || err.code == 0) {
                resolve(undefined);
            } else {
                reject(err);
            }
        });
        taskpool.execute((): void => {
            try {
                taskManager.nativeFinishTask(taskId, call);
            } catch (err) {
                reject(err as BusinessError);
            }
        });
    });
}
} // namespace taskManager
