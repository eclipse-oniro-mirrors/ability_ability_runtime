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

#include "sub_spawn_state_observer_stub.h"

#include "appexecfwk_errors.h"
#include "hilog_tag_wrapper.h"
#include "ipc_types.h"
#include "iremote_object.h"

namespace OHOS {
namespace AppExecFwk {
SubSpawnStateObserverStub::SubSpawnStateObserverStub() {}

SubSpawnStateObserverStub::~SubSpawnStateObserverStub() {}

int32_t SubSpawnStateObserverStub::OnSubSpawnProcessCreatedInner(MessageParcel &data, MessageParcel &reply)
{
    std::unique_ptr<SubSpawnStateData> subSpawnStateData(data.ReadParcelable<SubSpawnStateData>());
    if (subSpawnStateData == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "subSpawnStateData is null");
        return ERR_APPEXECFWK_PARCEL_ERROR;
    }

    OnSubSpawnProcessCreated(*subSpawnStateData);
    return NO_ERROR;
}

int32_t SubSpawnStateObserverStub::OnSubSpawnProcessDiedInner(MessageParcel &data, MessageParcel &reply)
{
    std::unique_ptr<SubSpawnStateData> subSpawnStateData(data.ReadParcelable<SubSpawnStateData>());
    if (subSpawnStateData == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "subSpawnStateData is null");
        return ERR_APPEXECFWK_PARCEL_ERROR;
    }

    OnSubSpawnProcessDied(*subSpawnStateData);
    return NO_ERROR;
}

int32_t SubSpawnStateObserverStub::OnRemoteRequest(
    uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
{
    std::u16string descriptor = SubSpawnStateObserverStub::GetDescriptor();
    std::u16string remoteDescriptor = data.ReadInterfaceToken();
    if (descriptor != remoteDescriptor) {
        TAG_LOGE(AAFwkTag::APPMGR, "Local descriptor is not equal to remote");
        return ERR_INVALID_STATE;
    }

    if (code == ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_CREATED) {
        return OnSubSpawnProcessCreatedInner(data, reply);
    }
    if (code == ISubSpawnStateObserver::ON_SUB_SPAWN_PROCESS_DIED) {
        return OnSubSpawnProcessDiedInner(data, reply);
    }

    return IPCObjectStub::OnRemoteRequest(code, data, reply, option);
}
}  // namespace AppExecFwk
}  // namespace OHOS
