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

#ifndef OHOS_AGENT_RUNTIME_AGENT_CARD_DB_MGR_H
#define OHOS_AGENT_RUNTIME_AGENT_CARD_DB_MGR_H

#include <chrono>
#include <mutex>
#include <vector>

#include "agent_card.h"
#include "distributed_kv_data_manager.h"
#include "nlohmann/json.hpp"
#include "singleton.h"

namespace OHOS {
namespace AgentRuntime {
enum class AgentCardUpdateSource : int32_t {
    BUNDLE = 0,
    API = 1,
};

struct StoredAgentCardEntry {
    AgentCard card;
    // Mutable: source of the last update/write to this card (BUNDLE via bundle install, API via API).
    AgentCardUpdateSource updateSource = AgentCardUpdateSource::BUNDLE;
};

class AgentCardDbMgr {
public:
    static AgentCardDbMgr &GetInstance();

    int32_t InsertData(const std::string &bundleName, int32_t userId, const std::vector<StoredAgentCardEntry> &cards);

    int32_t DeleteData(const std::string &bundleName, int32_t userId);

    int32_t QueryData(const std::string &bundleName, int32_t userId, std::vector<StoredAgentCardEntry> &cards);

    int32_t QueryAllData(std::vector<StoredAgentCardEntry> &cards);

    bool IsMigrationCompleted();

    void MarkMigrationCompleted();

    /**
     * @brief Submits an async backup task (ffrt) instead of backing up inline, so
     * mutation paths never wait for the backup. Throttled to BACKUP_MIN_INTERVAL and
     * deduped to one pending task. The backup file enables restoring agent cards
     * when the store gets corrupted.
     */
    void BackupKvStore();

    /**
     * @brief Best-effort synchronous backup for graceful shutdown: runs only when a
     * backup debt is pending (backupFlushScheduled_) and the kv store is already
     * open; never opens, deletes or recreates the store, and leaves corruption
     * recovery to the next start.
     */
    void FlushBackupKvStoreForShutdown();

private:
    AgentCardDbMgr();
    ~AgentCardDbMgr();
    DistributedKv::Options CreateKvStoreOptions();
    DistributedKv::Status RestoreCorruptedKvStore(const DistributedKv::Options& options);
    DistributedKv::Status RestoreKvStore(DistributedKv::Status status);
    bool IsRecoverableStatus(DistributedKv::Status status);
    DistributedKv::Status RestoreFromBackupWithRetry();
    void RestoreIfStoreEmpty();
    // ffrt backup task body: clears the pending flag first, skips when the store is
    // not open (keeping the throttle anchor), then anchors the window and runs the
    // backup.
    void ExecuteBackupTask();
    // Requires kvStorePtrMutex_ held and kvStorePtr_ valid: backup + retry, and by
    // default heals a corrupted store. heal=false keeps the backup side-effect free
    // (shutdown flush): failure is logged and the previous backup file is kept.
    void DoBackupLocked(bool heal = true);
    DistributedKv::Status RetryBackup();
    void DetectAndHealCorruptedStore(DistributedKv::Status status);
    DistributedKv::Status GetKvStore();
    bool CheckKvStore();
    DistributedKv::Value ConvertValue(const std::vector<StoredAgentCardEntry> &cards);
    DistributedKv::Key ConvertKey(const std::string &bundleName, int32_t userId);

    static const DistributedKv::AppId APP_ID;
    static const DistributedKv::StoreId STORE_ID;
    DistributedKv::DistributedKvDataManager dataManager_;
    std::shared_ptr<DistributedKv::SingleKvStore> kvStorePtr_;
    // Guards kvStorePtr_, lastBackupTime_ and backupFlushScheduled_, and serializes all
    // store IO (Put/Get/Backup/heal). Heal runs under the lock by design: while the
    // store is being rebuilt it is unusable, so blocking concurrent calls is intended.
    mutable std::mutex kvStorePtrMutex_;
    std::chrono::steady_clock::time_point lastBackupTime_{};
    bool backupFlushScheduled_ = false;
};
} // namespace AgentRuntime
} // namespace OHOS
#endif // OHOS_AGENT_RUNTIME_AGENT_CARD_DB_MGR_H
