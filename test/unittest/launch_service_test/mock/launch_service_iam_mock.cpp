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

#include "launch_service_iam_mock.h"

#include "user_launch_service_client_impl.h"

namespace OHOS::UserIam::UserAuth {
LaunchServiceIAMMock &LaunchServiceIAMMock::Instance()
{
    static LaunchServiceIAMMock instance;
    return instance;
}

UserLaunchServiceImpl::UserLaunchServiceImpl() = default;
UserLaunchServiceImpl::~UserLaunchServiceImpl() = default;

template <>
UserLaunchServiceImpl &IamSingleton<UserLaunchServiceImpl>::GetInstance()
{
    static UserLaunchServiceImpl instance;
    return instance;
}

UserLaunchServiceClient &UserLaunchServiceClient::GetInstance()
{
    return UserLaunchServiceImpl::GetInstance();
}

void UserLaunchServiceImpl::RegisterLaunchService(const std::vector<LaunchServiceRegisterInfo> &,
    const std::shared_ptr<LaunchServiceListCallback> &callback)
{
    auto &mock = LaunchServiceIAMMock::Instance();
    if (callback != nullptr) {
        callback->OnResult(mock.result, mock.records);
    }
}

void UserLaunchServiceImpl::UnRegisterLaunchService(int32_t, const std::optional<LaunchServiceKey> &,
    const std::shared_ptr<LaunchServiceCallback> &callback)
{
    auto &mock = LaunchServiceIAMMock::Instance();
    ++mock.unregisterCalls;
    if (callback != nullptr) {
        callback->OnResult(mock.result);
    }
}

void UserLaunchServiceImpl::GetLaunchServiceInfo(int32_t, const std::optional<LaunchServiceKey> &,
    const std::shared_ptr<LaunchServiceListCallback> &callback)
{
    auto &mock = LaunchServiceIAMMock::Instance();
    ++mock.infoCalls;
    if (callback != nullptr) {
        callback->OnResult(mock.result, mock.records);
    }
}

void UserLaunchServiceImpl::GetLaunchServiceList(const std::optional<int32_t> &,
    const std::shared_ptr<LaunchServiceListCallback> &callback)
{
    auto &mock = LaunchServiceIAMMock::Instance();
    ++mock.listCalls;
    if (callback != nullptr) {
        callback->OnResult(mock.result, mock.records);
    }
}

void UserLaunchServiceImpl::SetLaunchServiceState(int32_t uid, const std::vector<uint8_t> &token,
    LaunchServiceState activeState, const std::shared_ptr<LaunchServiceCallback> &callback)
{
    auto &mock = LaunchServiceIAMMock::Instance();
    mock.lastUid = uid;
    mock.lastToken = token;
    mock.lastState = activeState;
    mock.pending = callback;
}
} // namespace OHOS::UserIam::UserAuth