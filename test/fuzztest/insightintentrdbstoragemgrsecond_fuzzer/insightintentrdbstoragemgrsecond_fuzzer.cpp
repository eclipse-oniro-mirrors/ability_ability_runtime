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

#include "insightintentrdbstoragemgrsecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#include "fuzz_util.h"

#define private public
#include "insight_intent_rdb_data_mgr.h"
#include "insight_intent_rdb_storage_mgr.h"
#include "insight_intent_db_cache.h"
#undef private

using namespace OHOS::AAFwk;
using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    int32_t userId = fdp.ConsumeIntegral<int32_t>();
    int32_t appIndex = fdp.ConsumeIntegral<int32_t>();
    uint32_t versionCode = fdp.ConsumeIntegral<uint32_t>();
    std::string bundleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    std::string moduleName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    std::string intentName = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);

    IntentKey key{bundleName, moduleName, intentName, userId, appIndex};

    // Private static helpers (not called directly by the reference fuzzer).
    (void)InsightRdbStorageMgr::BuildIntentKey(key, versionCode);
    (void)InsightRdbStorageMgr::BuildBundlePrefix(key);

    // LoadInsightIntentBundleInfos (not covered by the reference fuzzer).
    std::map<std::string, std::string> bundleVersionMap;
    DelayedSingleton<InsightRdbStorageMgr>::GetInstance()->LoadInsightIntentBundleInfos(userId, bundleVersionMap);

    // SaveStorageInsightIntentDataBatch (not covered by the reference fuzzer).
    std::vector<InsightIntentSaveParam> saveParams;
    InsightIntentSaveParam saveParam;
    saveParam.bundleName = bundleName;
    saveParam.moduleName = moduleName;
    saveParam.userId = userId;
    saveParam.versionCode = versionCode;
    saveParam.appIndex = appIndex;
    ExtractInsightIntentProfileInfo profileInfo;
    profileInfo.intentName = intentName;
    profileInfo.bundleName = bundleName;
    profileInfo.moduleName = moduleName;
    saveParam.profileInfos.insightIntents.push_back(profileInfo);
    InsightIntentInfo configInfo;
    configInfo.intentName = intentName;
    configInfo.bundleName = bundleName;
    configInfo.moduleName = moduleName;
    saveParam.configInfos.push_back(configInfo);
    saveParams.push_back(saveParam);
    DelayedSingleton<InsightRdbStorageMgr>::GetInstance()->SaveStorageInsightIntentDataBatch(saveParams);

    // BackupRdb (not covered by the reference fuzzer).
    DelayedSingleton<InsightRdbStorageMgr>::GetInstance()->BackupRdb();

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}
