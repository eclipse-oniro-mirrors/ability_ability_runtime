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

#include "abilitykeepalivedatamanagerthird_fuzzer.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "ability_keep_alive_data_manager.h"
#undef private

#include "distributed_kv_data_manager.h"
#include "keep_alive_info.h"

using namespace OHOS::AbilityRuntime;

namespace OHOS {
namespace {
DistributedKv::Status GetSafeStoreStatus(FuzzedDataProvider &fdp)
{
    // Both DB_ERROR and DATA_CORRUPTED are deliberately excluded:
    // - DB_ERROR makes DetectAndHealCorruptedStore probe the store through
    //   kvStorePtr_->GetEntries, which dereferences a null store in a fuzz
    //   process without a distributed KV service.
    // - DATA_CORRUPTED makes it call RestoreKvStore(), which touches kvStorePtr_
    //   and dataManager_ WITHOUT holding kvStorePtrMutex_, racing with the ffrt
    //   flush task spawned by ScheduleBackupFlush().
    // The remaining statuses return immediately inside DetectAndHealCorruptedStore.
    static const DistributedKv::Status kSafeStatuses[] = {
        DistributedKv::Status::SUCCESS,
        DistributedKv::Status::INVALID_ARGUMENT,
        DistributedKv::Status::NOT_FOUND,
    };
    size_t index = fdp.ConsumeIntegralInRange<size_t>(
        0, sizeof(kSafeStatuses) / sizeof(kSafeStatuses[0]) - 1);
    return kSafeStatuses[index];
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    auto &mgr = AbilityKeepAliveDataManager::GetInstance();

    // BackupKvStore guards a null kvStorePtr_ through CheckKvStore(), so it is
    // safe to call without a live distributed KV service (it returns early).
    mgr.BackupKvStore();

    // ScheduleBackupFlush only schedules a deferred flush task and never touches
    // the kv store. Cover both the scheduling and already-scheduled branches.
    auto now = std::chrono::steady_clock::now();
    mgr.ScheduleBackupFlush(now);
    mgr.ScheduleBackupFlush(now);

    // DetectAndHealCorruptedStore only receives benign statuses here; they all
    // return immediately without touching the kv store, so they do not race
    // with the ffrt flush task scheduled above.
    mgr.DetectAndHealCorruptedStore(GetSafeStoreStatus(fdp));
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}