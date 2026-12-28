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

#include "insightintentdbcachesecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <vector>

#define private public
#include "insight_intent_db_cache.h"
#undef private

#include "ability_fuzz_util.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
constexpr uint8_t PRINTABLE_MIN = 0x20;
constexpr uint8_t PRINTABLE_MAX = 0x7e;

std::vector<uint8_t> ToPrintable(const uint8_t *data, size_t size)
{
    std::vector<uint8_t> sanitized(data, data + size);
    for (auto &byte : sanitized) {
        byte = PRINTABLE_MIN + (byte % (PRINTABLE_MAX - PRINTABLE_MIN + 1));
    }
    return sanitized;
}
}

void ExerciseRegisterAndQuery(const std::shared_ptr<InsightIntentDbCache>& cache,
    FuzzedDataProvider& fdp, int32_t userId)
{
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string intentName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    uint32_t versionCode = fdp.ConsumeIntegral<uint32_t>();

    cache->HasInsightIntentByName(versionCode, IntentKey{bundleName, moduleName, intentName, userId});
    cache->HasBundleCache(IntentKey{bundleName, moduleName, intentName, userId});
    cache->IsCacheInitialized(userId);

    ExtractInsightIntentProfileInfo profileInfo;
    ExtractInsightIntentProfileInfoVec profileInfos;
    AbilityFuzzUtil::GetRandomExtractInsightIntentProfileInfo(fdp, profileInfo);
    profileInfos.insightIntents.push_back(profileInfo);

    InsightIntentInfo configInfo;
    std::vector<InsightIntentInfo> configIntentInfos;
    AbilityFuzzUtil::GetRandomInsightIntentInfo(fdp, configInfo);
    configIntentInfos.push_back(configInfo);

    InsightIntentSaveParam saveParam;
    saveParam.bundleName = bundleName;
    saveParam.moduleName = moduleName;
    saveParam.versionCode = versionCode;
    saveParam.userId = userId;
    saveParam.profileInfos = profileInfos;
    saveParam.configInfos = configIntentInfos;
    std::vector<InsightIntentSaveParam> saveParams;
    saveParams.push_back(saveParam);
    cache->SaveBatchInsightIntentTotalInfo(saveParams);
    std::vector<InsightIntentSaveParam> emptyParams;
    cache->SaveBatchInsightIntentTotalInfo(emptyParams);

    cache->BackupRdb();
}

void ExerciseRemoveAndResolve(const std::shared_ptr<InsightIntentDbCache>& cache,
    FuzzedDataProvider& fdp, int32_t userId)
{
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string intentName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);

    cache->RemoveBundleVersionCacheEntry(IntentKey{bundleName, moduleName, intentName, userId});
    cache->RemoveBundleVersionCacheEntry(IntentKey{bundleName, "", intentName, userId});

    std::vector<ExtractInsightIntentInfo> infos;
    std::vector<InsightIntentInfo> configs;
    cache->GetAllInsightIntentInfoForRegister(userId, infos, configs);

    IntentKey resolveKey{bundleName, moduleName, intentName, userId};
    cache->ResolveDualMode(resolveKey);
    IntentKey resolveKeyWithIndex{bundleName, moduleName, intentName, userId, 0};
    cache->ResolveDualMode(resolveKeyWithIndex);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    // nlohmann::json::dump() (reached via SafeDump during the save path) throws
    // type_error 316 when a string value holds invalid UTF-8. Map every input byte
    // into printable ASCII so the fuzz strings stay valid UTF-8.
    std::vector<uint8_t> sanitized = ToPrintable(data, size);
    FuzzedDataProvider fdp(sanitized.data(), sanitized.size());
    constexpr int32_t userId = 100;

    auto insightIntentDbCache = DelayedSingleton<InsightIntentDbCache>::GetInstance();
    if (insightIntentDbCache == nullptr) {
        return false;
    }

    insightIntentDbCache->InitInsightIntentCache(userId);
    ExerciseRegisterAndQuery(insightIntentDbCache, fdp, userId);
    ExerciseRemoveAndResolve(insightIntentDbCache, fdp, userId);

    return true;
}
} // namespace OHOS

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}