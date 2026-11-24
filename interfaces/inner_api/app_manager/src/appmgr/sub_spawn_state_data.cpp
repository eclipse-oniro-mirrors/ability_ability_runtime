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

#include "sub_spawn_state_data.h"

#include "hilog_tag_wrapper.h"
#include "parcel_macro_base.h"

namespace OHOS {
namespace AppExecFwk {
bool SubSpawnStateData::Marshalling(Parcel &parcel) const
{
    return (parcel.WriteInt32(pid) && parcel.WriteInt32(uid) && parcel.WriteString(bundleName) &&
        parcel.WriteString(processName));
}

bool SubSpawnStateData::ReadFromParcel(Parcel &parcel)
{
    if (!parcel.ReadInt32(pid)) {
        TAG_LOGE(AAFwkTag::APPMGR, "pid read failed.");
        return false;
    }
    if (!parcel.ReadInt32(uid)) {
        TAG_LOGE(AAFwkTag::APPMGR, "uid read failed.");
        return false;
    }
    if (!parcel.ReadString(bundleName)) {
        TAG_LOGE(AAFwkTag::APPMGR, "bundleName read failed.");
        return false;
    }
    if (!parcel.ReadString(processName)) {
        TAG_LOGE(AAFwkTag::APPMGR, "processName read failed.");
        return false;
    }
    return true;
};

SubSpawnStateData *SubSpawnStateData::Unmarshalling(Parcel &parcel)
{
    SubSpawnStateData *subSpawnStateData = new (std::nothrow) SubSpawnStateData();
    if (subSpawnStateData && !subSpawnStateData->ReadFromParcel(parcel)) {
        TAG_LOGW(AAFwkTag::APPMGR, "subSpawnStateData failed, because ReadFromParcel failed");
        delete subSpawnStateData;
        subSpawnStateData = nullptr;
    }
    return subSpawnStateData;
}
}
}
