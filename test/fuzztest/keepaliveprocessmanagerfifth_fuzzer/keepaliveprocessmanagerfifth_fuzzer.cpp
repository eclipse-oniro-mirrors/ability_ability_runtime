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

#include "keepaliveprocessmanagerfifth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "ability_keep_alive_service.h"
#include "keep_alive_process_manager.h"
#undef private
#include "ability_fuzz_util.h"
#include "ability_util.h"
#include "app_mgr_client.h"
#include "parameters.h"
#include "permission_verification.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr int32_t BASE_USER_RANGE = 200000;
constexpr int MAX_RETRY_TIMES = 3;

BundleInfo BuildBundleInfoForUid(FuzzedDataProvider &fdp, int32_t uid)
{
    BundleInfo bundleInfo;
    AbilityFuzzUtil::GetRandomBundleInfo(fdp, bundleInfo);
    bundleInfo.uid = uid;
    return bundleInfo;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto &mgr = KeepAliveProcessManager::GetInstance();

    // ClassifyNeedRestartBundleInfos routes each bundle by the user id derived
    // from its uid. Mix uids to exercise the U0-drop, U1-collect and
    // delayed-restart branches without triggering an actual start.
    std::vector<BundleInfo> bundleInfos;
    bundleInfos.push_back(BuildBundleInfoForUid(fdp, 0));                    // user 0 -> dropped
    bundleInfos.push_back(BuildBundleInfoForUid(fdp, BASE_USER_RANGE));      // user 1 -> u1 list
    bundleInfos.push_back(BuildBundleInfoForUid(fdp, BASE_USER_RANGE * 2));  // user 2 -> delayed restart

    std::map<int32_t, std::vector<BundleInfo>> bundleInfosMap;
    std::vector<BundleInfo> bundleInfosForU1;
    mgr.ClassifyNeedRestartBundleInfos(bundleInfos, bundleInfosMap, bundleInfosForU1);

    // ScheduleRetryTask with a context already at the retry limit hits the guard
    // branch and returns without submitting an asynchronous retry task.
    auto context = std::make_shared<KeepAliveRetryContext>();
    context->triedCount = MAX_RETRY_TIMES;
    mgr.ScheduleRetryTask(context);

    return true;
}
} // namespace
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}