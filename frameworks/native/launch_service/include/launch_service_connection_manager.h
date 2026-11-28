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

#ifndef OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_MANAGER_H
#define OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_MANAGER_H

#include <map>
#include <mutex>

#include "errors.h"
#include "iremote_object.h"
#include "launch_service_connection.h"
#include "launch_service_info.h"
#include "refbase.h"

namespace OHOS {
namespace AbilityRuntime {

struct LaunchServiceConnectionKey {
    std::string bundleName;
    std::string moduleName;
    std::string serviceName;
    int32_t userId = -1;
    int32_t appIndex = 0;

    bool operator<(const LaunchServiceConnectionKey &other) const
    {
        if (bundleName != other.bundleName) {
            return bundleName < other.bundleName;
        }
        if (moduleName != other.moduleName) {
            return moduleName < other.moduleName;
        }
        if (serviceName != other.serviceName) {
            return serviceName < other.serviceName;
        }
        if (userId != other.userId) {
            return userId < other.userId;
        }
        return appIndex < other.appIndex;
    }
};

class LaunchServiceConnectionManager {
public:
    static LaunchServiceConnectionManager &GetInstance();

    int32_t Connect(const LaunchServiceDescriptor &descriptor,
        sptr<ILaunchServiceConnectCallback> callback);

    int32_t Disconnect(const LaunchServiceDescriptor &descriptor,
        sptr<ILaunchServiceConnectCallback> callback);

    void RemoveConnection(sptr<IRemoteObject> remoteObject);

private:
    LaunchServiceConnectionManager() = default;
    std::mutex mutex_;
    std::map<LaunchServiceConnectionKey, sptr<LaunchServiceConnection>> serviceConnections_;
};
} // namespace AbilityRuntime
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_LAUNCH_SERVICE_CONNECTION_MANAGER_H
