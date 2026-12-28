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

#include "usercontrollersecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#include "fuzz_util.h"

#define private public
#include "user_controller.h"
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
constexpr int32_t VALID_USER_ID = 100;
}
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto& controller = UserController::GetInstance();

    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    uint64_t displayId = fdp.ConsumeIntegral<uint64_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);

    controller.SetForegroundUserId(userId, displayId);
    (void)controller.GetForegroundUserId(displayId);
    uint64_t foundDisplayId = 0;
    (void)controller.GetDisplayIdByForegroundUserId(userId, foundDisplayId);
    (void)controller.IsExistDisplayId(displayId);
    (void)controller.IsForegroundUser(userId);
    (void)controller.IsForegroundUser(userId, displayId);

    std::vector<int32_t> userIds;
    controller.GetAllForegroundUserId(userIds);

    (void)controller.GetCallerUserId();

    controller.SetFreezingNewUserId(userId);
    (void)controller.GetFreezingNewUserId();

    (void)controller.IsExistOsAccount(userId);
    (void)controller.CheckStopUserParam(userId);
    (void)controller.CheckUserParam(userId);

    // Lock-status related paths (not covered by the reference fuzzer).
    controller.SetUserLockStatus(VALID_USER_ID, UserController::UserLockStatus::USER_LOCKED);
    controller.SetUserLockStatus(VALID_USER_ID, UserController::UserLockStatus::USER_LOCKED); // already-exist branch
    (void)controller.GetUserLockStatus(VALID_USER_ID);
    controller.AddToUserLockedBundleList("com.example.fuzz", VALID_USER_ID); // full path
    controller.AddToUserLockedBundleList("", VALID_USER_ID);                 // empty bundleName
    controller.AddToUserLockedBundleList("com.example.fuzz", -1);            // invalid userId
    controller.AddToUserLockedBundleList("com.example.fuzz", 0);             // U0 invalid userId
    std::unordered_set<std::string> userLockedBundleList;
    (void)controller.GetUserLockedBundleList(VALID_USER_ID, userLockedBundleList);
    (void)controller.GetUserLockedBundleList(VALID_USER_ID + 1, userLockedBundleList); // no entry branch
    controller.DeleteUserLockedBundleListByUserId(VALID_USER_ID);
    controller.DeleteUserLockStatus(VALID_USER_ID);

    controller.ClearUserId(userId);
    controller.ClearDisplayId(displayId);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
