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

#include "ratelimiter_fuzzer.h"

#include <mutex>
#include <unordered_map>
#include <vector>

#include "fuzz_util.h"
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "rate_limiter.h"
#undef private

using namespace OHOS::AAFwk;

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    RateLimiter& limiter = RateLimiter::GetInstance();

    int32_t uid = fdp.ConsumeIntegral<int32_t>();
    int32_t triggeredTier = fdp.ConsumeIntegral<int32_t>();

    // Public entry points.
    limiter.CheckExtensionLimit(uid);
    limiter.CheckReportLimit(uid, triggeredTier);
    limiter.CheckModularObjectLimit(uid);

    // Repeated calls with the same uid to grow the timestamp queue and hit the
    // tier limit branch inside CheckExtensionLimit.
    int32_t iterations = fdp.ConsumeIntegralInRange<int32_t>(0, 64);
    for (int32_t i = 0; i < iterations; ++i) {
        limiter.CheckExtensionLimit(uid);
    }

    // Private helpers exposed via '#define private public'.
    limiter.CleanCallMap();
    limiter.CurrentTimeMillis();

    std::unordered_map<int32_t, std::vector<int64_t>> callMap;
    std::mutex mapLock;
    int64_t limitInterval = fdp.ConsumeIntegral<int64_t>();
    int32_t maxLimit = fdp.ConsumeIntegral<int32_t>();
    limiter.CheckSingleLimit(uid, callMap, mapLock, limitInterval, maxLimit);
    limiter.CleanSingleCallMap(callMap, mapLock, limitInterval);

    std::unordered_map<int32_t, std::unordered_map<int32_t, std::vector<int64_t>>> nestedMap;
    std::mutex nestedLock;
    limiter.CleanNestedCallMap(nestedMap, nestedLock, limitInterval);
    return true;
}
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
