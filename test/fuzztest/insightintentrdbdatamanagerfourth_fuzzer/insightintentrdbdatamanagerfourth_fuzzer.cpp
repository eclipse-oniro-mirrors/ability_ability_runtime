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

#include "insightintentrdbdatamanagerfourth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <string>
#include <utility>
#include <vector>

#define private public
#include "insight_intent_rdb_data_mgr.h"
#include "values_bucket.h"
#undef private

using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    auto rdbDataMgr = DelayedSingleton<InsightIntentRdbDataMgr>::GetInstance();
    if (rdbDataMgr == nullptr) {
        return false;
    }

    // Private load/store accessors.
    rdbDataMgr->IsIntentRdbLoaded();
    auto rdbStore = rdbDataMgr->GetRdbStore();

    // BatchInsertData: empty and non-empty key value pairs.
    rdbDataMgr->BatchInsertData(std::vector<std::pair<std::string, std::string>>());
    std::vector<std::pair<std::string, std::string>> keyValues;
    keyValues.emplace_back(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    keyValues.emplace_back(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH),
        fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    rdbDataMgr->BatchInsertData(keyValues);

    // InsertWithRetry only dereferences a valid store.
    if (rdbStore != nullptr) {
        int64_t rowId = -1;
        NativeRdb::ValuesBucket valuesBucket;
        valuesBucket.PutString("INTENT_KEY", fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
        valuesBucket.PutString("INTENT_VALUE", fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
        rdbDataMgr->InsertWithRetry(rdbStore, rowId, valuesBucket);
    }

    // IntentRdbOpenCallback: config and lifecycle callbacks.
    IntentRdbConfig config;
    config.version = 1;
    config.dbPath = "/data/service/el1/public/database/insight_intent";
    config.dbName = "/insight_intent.db";
    config.tableName = "insight_intent_table";
    IntentRdbOpenCallback callback(config);
    callback.onCorruption(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    if (rdbStore != nullptr) {
        callback.OnCreate(*rdbStore);
        callback.OnUpgrade(*rdbStore, 0, 1);
        callback.OnDowngrade(*rdbStore, 1, 0);
        callback.OnOpen(*rdbStore);
    }

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}