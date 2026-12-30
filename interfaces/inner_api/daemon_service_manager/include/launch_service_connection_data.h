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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_DATA_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_DATA_H

#include <cstdint>
#include <string>

#include "launch_service_info.h"
#include "parcel.h"

namespace OHOS {
namespace AbilityRuntime {
// Connection relationship between a client process and a launch service process, notified to
// inner observers (RSS / memory management) when the connection is established or disconnected.
struct LaunchServiceConnectionData : public Parcelable {
    int32_t pid = -1;
    int32_t uid = -1;
    int32_t callerPid = -1;
    int32_t callerUid = -1;
    LaunchServiceType type = LaunchServiceType::DAEMON;
    std::string bundleName;
    std::string moduleName;
    std::string serviceName;

    bool ReadFromParcel(Parcel &parcel);
    bool Marshalling(Parcel &parcel) const override;
    static LaunchServiceConnectionData *Unmarshalling(Parcel &parcel);
};
} // namespace AbilityRuntime
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_DATA_H
