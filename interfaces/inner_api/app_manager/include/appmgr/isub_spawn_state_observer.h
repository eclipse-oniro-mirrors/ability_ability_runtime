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

#ifndef OHOS_ABILITY_RUNTIME_ISUB_SPAWN_STATE_OBSERVER_H
#define OHOS_ABILITY_RUNTIME_ISUB_SPAWN_STATE_OBSERVER_H

#include "iremote_broker.h"
#include "sub_spawn_state_data.h"

namespace OHOS {
namespace AppExecFwk {
class ISubSpawnStateObserver : public IRemoteBroker {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.appexecfwk.ISubSpawnStateObserver");
    virtual void OnSubSpawnProcessCreated(const SubSpawnStateData &subSpawnStateData) = 0;

    /**
     * May arrive without a preceding OnSubSpawnProcessCreated for the same pid when
     * the subspawn dies while its creation is still in flight; observers must treat
     * an unknown pid as a no-op.
     */
    virtual void OnSubSpawnProcessDied(const SubSpawnStateData &subSpawnStateData) = 0;

    enum {
        ON_SUB_SPAWN_PROCESS_CREATED = 0,
        ON_SUB_SPAWN_PROCESS_DIED = 1,
    };
};
}  // namespace AppExecFwk
}  // namespace OHOS

#endif  // OHOS_ABILITY_RUNTIME_ISUB_SPAWN_STATE_OBSERVER_H
