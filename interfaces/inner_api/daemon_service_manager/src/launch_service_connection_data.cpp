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

#include "launch_service_connection_data.h"

#include <memory>

namespace OHOS {
namespace AbilityRuntime {
bool LaunchServiceConnectionData::ReadFromParcel(Parcel &parcel)
{
    if (!parcel.ReadInt32(pid) || !parcel.ReadInt32(uid) || !parcel.ReadInt32(callerPid) ||
        !parcel.ReadInt32(callerUid) || !parcel.ReadString(bundleName) || !parcel.ReadString(moduleName) ||
        !parcel.ReadString(serviceName)) {
        return false;
    }
    int32_t typeValue = static_cast<int32_t>(LaunchServiceType::DAEMON);
    if (!parcel.ReadInt32(typeValue) || typeValue < static_cast<int32_t>(LaunchServiceType::DAEMON) ||
        typeValue > static_cast<int32_t>(LaunchServiceType::AGENT)) {
        return false;
    }
    type = static_cast<LaunchServiceType>(typeValue);
    return true;
}

bool LaunchServiceConnectionData::Marshalling(Parcel &parcel) const
{
    return parcel.WriteInt32(pid) && parcel.WriteInt32(uid) && parcel.WriteInt32(callerPid) &&
        parcel.WriteInt32(callerUid) && parcel.WriteString(bundleName) && parcel.WriteString(moduleName) &&
        parcel.WriteString(serviceName) && parcel.WriteInt32(static_cast<int32_t>(type));
}

LaunchServiceConnectionData *LaunchServiceConnectionData::Unmarshalling(Parcel &parcel)
{
    auto data = std::make_unique<LaunchServiceConnectionData>();
    return data->ReadFromParcel(parcel) ? data.release() : nullptr;
}
} // namespace AbilityRuntime
} // namespace OHOS
