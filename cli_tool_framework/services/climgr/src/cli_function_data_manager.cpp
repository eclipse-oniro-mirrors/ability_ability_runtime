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

#include "cli_function_data_manager.h"

#include <map>
#include <nlohmann/json.hpp>
#include <unistd.h>

#include "cli_error_code.h"
#include "ffrt.h"
#include "hilog_tag_wrapper.h"
#include "kvstore_transaction.h"

namespace OHOS {
namespace CliTool {

namespace {
constexpr int32_t CHECK_INTERVAL = 20000; // 20ms
constexpr int32_t MAX_TIMES = 2;           // 2 * 20ms = 40ms

constexpr const char* KV_STORE_APP_ID = "cli_functions_db";
constexpr const char* KV_STORE_STORE_ID = "cli_functions_store";
constexpr const char* STORAGE_DIR = "/data/service/el1/public/database/aimgr/cli_function";
constexpr const char* CLI_FUNCTIONS_BACKUP_NAME = "cli_function_backup";
constexpr std::chrono::milliseconds BACKUP_MIN_INTERVAL(2000); // 2s
constexpr int32_t RESTORE_RETRY_TIMES = 3;                     // restore attempts before treating backup as corrupted
constexpr useconds_t RESTORE_RETRY_INTERVAL = 100000;          // 100ms

const DistributedKv::AppId APP_ID { KV_STORE_APP_ID };
const DistributedKv::StoreId STORE_ID { KV_STORE_STORE_ID };
}

CliFunctionDataManager &CliFunctionDataManager::GetInstance()
{
    static CliFunctionDataManager manager;
    return manager;
}

CliFunctionDataManager::CliFunctionDataManager()
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "CliFunctionDataManager constructor called");
}

CliFunctionDataManager::~CliFunctionDataManager()
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "CliFunctionDataManager destructor called");
    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    if (kvStorePtr_ != nullptr) {
        dataManager_.CloseKvStore(APP_ID, kvStorePtr_);
    }
}

DistributedKv::Status CliFunctionDataManager::GetKvStore()
{
    DistributedKv::Options options = { .createIfMissing = true,
        .encrypt = false,
        .autoSync = false,
        .syncable = false,
        .securityLevel = DistributedKv::SecurityLevel::S2,
        .area = DistributedKv::EL1,
        .kvStoreType = DistributedKv::KvStoreType::SINGLE_VERSION,
        .baseDir = STORAGE_DIR };
    DistributedKv::Status status = dataManager_.GetSingleKvStore(options, APP_ID, STORE_ID, kvStorePtr_);
    if (status != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to get KVStore: %{public}d", static_cast<int>(status));
        RestoreKvStore(status);
        return status;
    }
    if (kvStorePtr_ == nullptr) {
        // Defensive: a SUCCESS result must come with a store instance across the IPC boundary.
        TAG_LOGE(AAFwkTag::CLI_TOOL, "kvStore is null despite SUCCESS");
        return DistributedKv::Status::ERROR;
    }
    RestoreIfStoreEmpty();
    TAG_LOGI(AAFwkTag::CLI_TOOL, "KVStore initialized successfully");
    return status;
}

bool CliFunctionDataManager::CheckKvStore()
{
    if (kvStorePtr_ != nullptr) {
        return true;
    }

    int32_t tryTimes = MAX_TIMES;
    while (tryTimes > 0) {
        DistributedKv::Status status = GetKvStore();
        if (status == DistributedKv::Status::SUCCESS && kvStorePtr_ != nullptr) {
            return true;
        }
        TAG_LOGW(AAFwkTag::CLI_TOOL, "CheckKvStore failed, try times: %{public}d", tryTimes);
        usleep(CHECK_INTERVAL);
        tryTimes--;
    }

    return kvStorePtr_ != nullptr;
}

int32_t CliFunctionDataManager::EnsureFunctionsInitialized()
{
    if (functionsInitialized_) {
        return ERR_OK;
    }

    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    if (!CheckKvStore()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready for functions initialization");
        return ERR_NO_INIT;
    }

    functionsInitialized_ = true;
    TAG_LOGI(AAFwkTag::CLI_TOOL, "Functions database initialized successfully");
    return ERR_OK;
}

int32_t CliFunctionDataManager::RegisterFunction(const FunctionInfo &function)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "RegisterFunction called: %{public}s/%{public}s",
        function.functionNamespace.c_str(), function.functionName.c_str());

    {
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
        if (!CheckKvStore()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
            return ERR_NO_INIT;
        }

        // function.userId is caller-supplied (validated >= 0) and used as-is for both key and record
        std::string keyStr = GenerateFunctionKey(function.userId, function.functionNamespace, function.functionName);
        DistributedKv::Key key(keyStr);
        DistributedKv::Value value;
        DistributedKv::Status status = kvStorePtr_->Get(key, value);
        if (status == DistributedKv::Status::SUCCESS) {
            TAG_LOGI(AAFwkTag::CLI_TOOL, "Function already exists, will overwrite: %{public}s/%{public}s",
                function.functionNamespace.c_str(), function.functionName.c_str());
        }

        int32_t ret = StoreFunctionNoLock(function);
        if (ret != ERR_OK) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to store function: %{public}d", ret);
            return ret;
        }
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Successfully registered function: %{public}s/%{public}s, userId: %{public}d",
        function.functionNamespace.c_str(), function.functionName.c_str(), function.userId);
    BackupKvStore();
    return ERR_OK;
}

int32_t CliFunctionDataManager::BatchRegisterFunctions(const std::vector<FunctionInfo> &functions,
    int32_t &successCount)
{
    TAG_LOGI(AAFwkTag::CLI_TOOL, "BatchRegisterFunctions called: %{public}zu functions",
        functions.size());

    if (functions.empty()) {
        successCount = 0;
        return ERR_INVALID_PARAM;
    }

    successCount = 0;

    // Phase 1 (outside lock): Process and prepare entries; userId is caller-supplied (validated >= 0)
    std::vector<DistributedKv::Entry> entries;
    entries.reserve(functions.size());

    for (const auto &function : functions) {
        std::string keyStr = GenerateFunctionKey(function.userId, function.functionNamespace, function.functionName);
        DistributedKv::Entry entry;
        entry.key = DistributedKv::Key(keyStr);
        entry.value = DistributedKv::Value(function.ParseToJson().dump());
        entries.push_back(entry);
    }
    {
        // Phase 2 (with lock): Batch insert with transaction
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);

        if (!CheckKvStore()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
            return ERR_NO_INIT;
        }

        // Start transaction for batch put operation
        KvStoreTransaction transaction(kvStorePtr_);
        if (!transaction.IsStarted()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to start transaction for batch register");
            return ERR_KVSTORE_ERROR;
        }

        DistributedKv::Status status = kvStorePtr_->PutBatch(entries);
        if (status != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "PutBatch failed: %{public}d", static_cast<int>(status));
            RollbackAndRestore(transaction, status);
            return ERR_KVSTORE_ERROR;
        }

        if (transaction.Commit() != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to commit transaction for batch register");
            return ERR_KVSTORE_ERROR;
        }
    }

    successCount = static_cast<int32_t>(entries.size());
    BackupKvStore();
    TAG_LOGI(AAFwkTag::CLI_TOOL, "BatchRegisterFunctions completed successfully: %{public}d functions", successCount);
    return ERR_OK;
}

int32_t CliFunctionDataManager::GetFunctionByName(int32_t userId, const std::string &functionNamespace,
    const std::string &functionName, FunctionInfo &function)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "GetFunctionByName called: %{public}s/%{public}s",
        functionNamespace.c_str(), functionName.c_str());

    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    if (!CheckKvStore()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
        return ERR_NO_INIT;
    }
    // Point get: {userId}/{namespace}/{functionName} is the full record identity,
    // so the caller's query parameters address exactly one key
    std::string keyStr = GenerateFunctionKey(userId, functionNamespace, functionName);
    DistributedKv::Key key(keyStr);
    DistributedKv::Value value;
    DistributedKv::Status status = kvStorePtr_->Get(key, value);
    if (status != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "GetFunctionByName error: %{public}d", status);
        if (status == DistributedKv::Status::KEY_NOT_FOUND) {
            TAG_LOGW(AAFwkTag::CLI_TOOL, "function not found under userId: %{public}d", userId);
            return ERR_FUNCTION_NOT_EXIST;
        }
        RestoreKvStore(status);
        return ERR_KVSTORE_ERROR;
    }

    nlohmann::json j = nlohmann::json::parse(value.ToString(), nullptr, false);
    if (j.is_discarded()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to parse JSON for function: %{public}s", functionName.c_str());
        return ERR_JSON_PARSE_FAILED;
    }

    if (!FunctionInfo::ParseFromJson(j, function)) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Invalid function data for: %{public}s", functionName.c_str());
        return ERR_JSON_PARSE_FAILED;
    }

    return ERR_OK;
}

int32_t CliFunctionDataManager::StoreFunctionNoLock(const FunctionInfo &function)
{
    // Start transaction for single put operation
    KvStoreTransaction transaction(kvStorePtr_);
    if (!transaction.IsStarted()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to start transaction for storing function");
        return ERR_KVSTORE_ERROR;
    }

    std::string keyStr = GenerateFunctionKey(function.userId, function.functionNamespace, function.functionName);
    DistributedKv::Key key(keyStr);
    DistributedKv::Value value(function.ParseToJson().dump());
    DistributedKv::Status status = kvStorePtr_->Put(key, value);
    if (status != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to store function: %{public}s/%{public}s, status: %{public}d",
            function.functionNamespace.c_str(), function.functionName.c_str(), static_cast<int>(status));
        RollbackAndRestore(transaction, status);
        return ERR_KVSTORE_ERROR;
    }

    if (transaction.Commit() != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to commit transaction for storing function");
        return ERR_KVSTORE_ERROR;
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Stored function: %{public}s/%{public}s",
        function.functionNamespace.c_str(), function.functionName.c_str());
    return ERR_OK;
}

std::string CliFunctionDataManager::GenerateFunctionKey(int32_t userId, const std::string &functionNamespace,
    const std::string &functionName)
{
    return std::to_string(userId) + "/" + functionNamespace + "/" + functionName;
}

std::string CliFunctionDataManager::GenerateUserPrefix(int32_t userId)
{
    return std::to_string(userId) + "/";
}

std::string CliFunctionDataManager::GenerateNamespacePrefix(int32_t userId, const std::string &functionNamespace)
{
    return GenerateUserPrefix(userId) + functionNamespace + "/";
}

bool CliFunctionDataManager::IsIntentFunction(const DistributedKv::Value &entryValue)
{
    nlohmann::json j = nlohmann::json::parse(entryValue.ToString(), nullptr, false);
    if (j.is_discarded()) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "Failed to parse entry value as JSON");
        return false;
    }
    FunctionInfo functionInfo;
    if (!FunctionInfo::ParseFromJson(j, functionInfo)) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "Failed to parse FunctionInfo from JSON");
        return false;
    }
    return functionInfo.functionType == FunctionType::INTENT_FUNCTION;
}

int32_t CliFunctionDataManager::GetExistingIntentFunctionsNoLock(int32_t userId,
    const std::string &functionNamespace, std::unordered_set<std::string> &existingKeys,
    DistributedKv::Status &kvStatus)
{
    kvStatus = DistributedKv::Status::SUCCESS;
    if (!CheckKvStore()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
        return ERR_NO_INIT;
    }
    existingKeys.clear();
    DistributedKv::Key prefixKey(GenerateNamespacePrefix(userId, functionNamespace));
    std::vector<DistributedKv::Entry> existingEntries;
    DistributedKv::Status status = kvStorePtr_->GetEntries(prefixKey, existingEntries);
    if (status == DistributedKv::Status::KEY_NOT_FOUND) {
        // Nothing registered under this namespace yet, which is not an error
        TAG_LOGI(AAFwkTag::CLI_TOOL, "No existing entries in namespace: %{public}s, userId: %{public}d",
            functionNamespace.c_str(), userId);
        return ERR_OK;
    }
    if (status != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to get existing entries: %{public}d",
            static_cast<int>(status));
        // Restore is the caller's job: it owns the transaction and must roll it
        // back before any store restore
        kvStatus = status;
        return ERR_KVSTORE_ERROR;
    }

    for (const auto &entry : existingEntries) {
        if (IsIntentFunction(entry.value)) {
            existingKeys.insert(entry.key.ToString());
        }
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Found %{public}zu existing intent functions", existingKeys.size());
    return ERR_OK;
}

void CliFunctionDataManager::ProcessNewFunctions(const std::vector<FunctionInfo> &functions,
    std::unordered_set<std::string> &newKeys, std::vector<DistributedKv::Entry> &entries)
{
    newKeys.clear();
    entries.clear();
    entries.reserve(functions.size());

    for (const auto &function : functions) {
        if (function.functionType != FunctionType::INTENT_FUNCTION) {
            TAG_LOGD(AAFwkTag::CLI_TOOL,
                "Function is not an intent function: %{public}s/%{public}s, skipping",
                function.functionNamespace.c_str(), function.functionName.c_str());
            continue;
        }

        // userId is caller-supplied and used as-is for the key
        std::string keyStr = GenerateFunctionKey(function.userId, function.functionNamespace, function.functionName);
        newKeys.insert(keyStr);

        DistributedKv::Entry entry;
        entry.key = DistributedKv::Key(keyStr);
        entry.value = DistributedKv::Value(function.ParseToJson().dump());
        entries.push_back(entry);
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Processed %{public}zu new intent functions", entries.size());
}

void CliFunctionDataManager::CalculateObsoleteKeys(const std::unordered_set<std::string> &existingKeys,
    const std::unordered_set<std::string> &newKeys, std::vector<DistributedKv::Key> &keysToDelete)
{
    keysToDelete.clear();
    keysToDelete.reserve(existingKeys.size());

    for (const auto &oldKey : existingKeys) {
        if (newKeys.find(oldKey) == newKeys.end()) {
            keysToDelete.push_back(DistributedKv::Key(oldKey));
        }
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Calculated %{public}zu obsolete keys to delete", keysToDelete.size());
}

int32_t CliFunctionDataManager::UnregisterFunction(int32_t userId, const std::string &functionNamespace,
    const std::string &functionName)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "UnregisterFunction called: userId=%{public}d, %{public}s/%{public}s",
        userId, functionNamespace.c_str(), functionName.c_str());

    {
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
        if (!CheckKvStore()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
            return ERR_NO_INIT;
        }

        // Start transaction for delete operation
        KvStoreTransaction transaction(kvStorePtr_);
        if (!transaction.IsStarted()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to start transaction for unregister");
            return ERR_KVSTORE_ERROR;
        }

        // Point delete: {userId}/{namespace}/{functionName} is the full record identity
        std::string keyStr = GenerateFunctionKey(userId, functionNamespace, functionName);
        DistributedKv::Key key(keyStr);
        DistributedKv::Status status = kvStorePtr_->Delete(key);
        if (status == DistributedKv::Status::KEY_NOT_FOUND) {
            // Idempotent delete: nothing stored under this user. The transaction has
            // zero writes, so the RAII destructor's rollback cleanly ends it here;
            // no explicit Commit is needed on this early-return path.
            TAG_LOGW(AAFwkTag::CLI_TOOL, "function not found under userId: %{public}d", userId);
            return ERR_OK;
        }
        if (status != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to delete function: %{public}s/%{public}s, status: %{public}d",
                functionNamespace.c_str(), functionName.c_str(), static_cast<int>(status));
            RollbackAndRestore(transaction, status);
            return ERR_KVSTORE_ERROR;
        }

        if (transaction.Commit() != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to commit transaction for unregister");
            return ERR_KVSTORE_ERROR;
        }
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "Successfully unregistered function: %{public}s/%{public}s, userId: %{public}d",
        functionNamespace.c_str(), functionName.c_str(), userId);
    BackupKvStore();
    return ERR_OK;
}

bool CliFunctionDataManager::IsRecoverableStatus(DistributedKv::Status status)
{
    return status == DistributedKv::Status::DATA_CORRUPTED ||
           status == DistributedKv::Status::DB_CANT_OPEN ||
           status == DistributedKv::Status::STORE_NOT_OPEN;
}

void CliFunctionDataManager::RestoreKvStore(DistributedKv::Status status)
{
    if (!IsRecoverableStatus(status)) {
        return;
    }
    TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore unrecoverable, deleting and recreating");
    DistributedKv::Options options = {
        .createIfMissing = true,
        .encrypt = false,
        .autoSync = false,
        .syncable = false,
        .securityLevel = DistributedKv::SecurityLevel::S2,
        .area = DistributedKv::EL1,
        .kvStoreType = DistributedKv::KvStoreType::SINGLE_VERSION,
        .baseDir = STORAGE_DIR
    };
    dataManager_.CloseKvStore(APP_ID, kvStorePtr_);
    kvStorePtr_ = nullptr;  // Clear before GetSingleKvStore
    dataManager_.DeleteKvStore(APP_ID, STORE_ID, options.baseDir);
    status = dataManager_.GetSingleKvStore(options, APP_ID, STORE_ID, kvStorePtr_);
    if (status != DistributedKv::Status::SUCCESS || kvStorePtr_ == nullptr) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to recreate KVStore, status: %{public}d", static_cast<int>(status));
        kvStorePtr_ = nullptr;  // Ensure null on failure
        return;
    }
    TAG_LOGI(AAFwkTag::CLI_TOOL, "KVStore recreated successfully");
    // Import the backup into the fresh store; on failure keep the empty store.
    DistributedKv::Status restoreStatus = RestoreFromBackupWithRetry();
    TAG_LOGI(AAFwkTag::CLI_TOOL, "restore from backup result:%{public}d", static_cast<int>(restoreStatus));
}

DistributedKv::Status CliFunctionDataManager::RestoreFromBackupWithRetry()
{
    DistributedKv::Status restoreStatus = DistributedKv::Status::ERROR;
    for (int32_t retry = 0; retry < RESTORE_RETRY_TIMES; ++retry) {
        restoreStatus = kvStorePtr_->Restore(CLI_FUNCTIONS_BACKUP_NAME, STORAGE_DIR);
        if (restoreStatus == DistributedKv::Status::SUCCESS) {
            break;
        }
        if (restoreStatus == DistributedKv::Status::INVALID_ARGUMENT ||
            restoreStatus == DistributedKv::Status::NOT_FOUND) {
            // No backup file exists (e.g. first boot); retrying cannot help.
            break;
        }
        TAG_LOGW(AAFwkTag::CLI_TOOL,
            "restore from backup failed, retry: %{public}d, result: %{public}d",
            retry, static_cast<int>(restoreStatus));
        usleep(RESTORE_RETRY_INTERVAL);
    }
    return restoreStatus;
}

void CliFunctionDataManager::RestoreIfStoreEmpty()
{
    std::vector<DistributedKv::Entry> entries;
    DistributedKv::Status entriesStatus = kvStorePtr_->GetEntries(nullptr, entries);
    if (entriesStatus == DistributedKv::Status::SUCCESS && !entries.empty()) {
        return;   // Store has data; normal service.
    }
    // Empty store (file lost and recreated) or unreadable store (corrupted):
    // recover from the backup; keep the empty store if no backup exists.
    if (entriesStatus != DistributedKv::Status::SUCCESS) {
        TAG_LOGW(AAFwkTag::CLI_TOOL, "GetEntries failed: %{public}d, try restore from backup", entriesStatus);
    }
    DistributedKv::Status restoreStatus = RestoreFromBackupWithRetry();
    TAG_LOGI(AAFwkTag::CLI_TOOL, "restore from backup result:%{public}d", static_cast<int>(restoreStatus));
}

void CliFunctionDataManager::BackupKvStore()
{
    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    if (backupFlushScheduled_) {
        // A task is already pending; it will cover this mutation. A running task
        // serializes via the lock and later mutations re-arm scheduling.
        return;
    }
    int64_t delayUs = 0;
    auto elapsed = std::chrono::steady_clock::now() - lastBackupTime_;
    if (elapsed < BACKUP_MIN_INTERVAL) {
        delayUs = std::chrono::duration_cast<std::chrono::microseconds>(
            BACKUP_MIN_INTERVAL - elapsed).count();
    }
    auto ffrtTaskHandle = ffrt::submit_h([]() {
        CliFunctionDataManager::GetInstance().ExecuteBackupTask();
    }, {}, {}, ffrt::task_attr().name("CliFunctionBackup")
        .delay(static_cast<uint64_t>(delayUs > 0 ? delayUs : 0)));
    if (ffrtTaskHandle == nullptr) {
        // Submit failed: leave the flag unset so the next mutation reschedules.
        TAG_LOGE(AAFwkTag::CLI_TOOL, "submit backup task failed");
        return;
    }
    // Set only after a successful submit: the lock is held across the whole function,
    // so the task's claim (same lock) cannot run before the flag is set. No rollback.
    backupFlushScheduled_ = true;
}

void CliFunctionDataManager::FlushBackupKvStoreForShutdown()
{
    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    // backupFlushScheduled_ tracks known backup debt: set when a mutation schedules
    // the async task, cleared only by the task body. False means no known debt: the
    // mutations are already covered, or their debt was never registered (the
    // Put-to-schedule gap and a failed submit lose this debt; accepted, the data is
    // re-derived on next start).
    if (!backupFlushScheduled_) {
        return;
    }
    if (kvStorePtr_ == nullptr) {
        // Store never opened or already closed: nothing to flush, and shutdown must
        // not create a store.
        backupFlushScheduled_ = false;
        return;
    }
    // Side-effect free flush: no heal on the shutdown path, corruption recovery is
    // left to the next start. A failed submit already lost this debt (accepted).
    backupFlushScheduled_ = false;
    DoBackupLocked(false);
}

void CliFunctionDataManager::ExecuteBackupTask()
{
    std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
    // The task is no longer pending once it starts: clear the flag first so every
    // exit path below re-arms scheduling for later mutations.
    backupFlushScheduled_ = false;
    if (kvStorePtr_ == nullptr) {
        // Store not open (restore in progress or never initialized): the next successful
        // mutation re-schedules a backup. Keep the throttle anchor so this skip does
        // not postpone a real backup.
        TAG_LOGD(AAFwkTag::CLI_TOOL, "backup task skipped, store not open");
        return;
    }
    // Anchor the throttle window: mutations arriving later compute the next delay
    // from this fresh anchor, so no task runs with a stale delay.
    lastBackupTime_ = std::chrono::steady_clock::now();
    DoBackupLocked();
}

void CliFunctionDataManager::DoBackupLocked(bool heal)
{
    DistributedKv::Status status = kvStorePtr_->Backup(CLI_FUNCTIONS_BACKUP_NAME, STORAGE_DIR);
    if (status != DistributedKv::Status::SUCCESS) {
        // Never delete the previous backup on failure: it is the last recoverable snapshot.
        TAG_LOGE(AAFwkTag::CLI_TOOL, "kvStore backup error: %{public}d, retry", static_cast<int>(status));
        status = RetryBackup();
        if (heal) {
            DetectAndHealCorruptedStore(status);
        } else {
            // Shutdown flush keeps the store untouched: the previous backup file is
            // kept, recovery runs on the next start.
            TAG_LOGE(AAFwkTag::CLI_TOOL, "shutdown flush backup failed: %{public}d, skip heal",
                static_cast<int>(status));
        }
    }
    TAG_LOGI(AAFwkTag::CLI_TOOL, "kvStore backup result:%{public}d, backup name: %{public}s, baseDir: %{public}s",
        static_cast<int>(status), CLI_FUNCTIONS_BACKUP_NAME, STORAGE_DIR);
}

DistributedKv::Status CliFunctionDataManager::RetryBackup()
{
    auto status = kvStorePtr_->Backup(CLI_FUNCTIONS_BACKUP_NAME, STORAGE_DIR);
    TAG_LOGI(AAFwkTag::CLI_TOOL, "kvStore backup retry result:%{public}d", static_cast<int>(status));
    return status;
}

void CliFunctionDataManager::DetectAndHealCorruptedStore(DistributedKv::Status status)
{
    if (status == DistributedKv::Status::DATA_CORRUPTED) {
        // Backup is a full-database scan: DATA_CORRUPTED here means the store itself is
        // corrupted even though regular operations may still succeed. Rebuild and restore.
        TAG_LOGE(AAFwkTag::CLI_TOOL, "backup detected corrupted store, rebuild and restore");
        RestoreKvStore(DistributedKv::Status::DATA_CORRUPTED);
        return;
    }
    if (status != DistributedKv::Status::DB_ERROR) {
        return;
    }
    // Page corruption may surface as DB_ERROR or other non-corruption codes on the export
    // pipeline. Probe with a full read: a healthy store must return SUCCESS. Any failure
    // means the store cannot be scanned completely; treat it as corrupted.
    std::vector<DistributedKv::Entry> probeEntries;
    auto probeStatus = kvStorePtr_->GetEntries(nullptr, probeEntries);
    if (probeStatus != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL,
            "probe failed: %{public}d, treat store as corrupted, rebuild and restore",
            static_cast<int>(probeStatus));
        RestoreKvStore(DistributedKv::Status::DATA_CORRUPTED);
        return;
    }
    TAG_LOGW(AAFwkTag::CLI_TOOL, "backup failed but probe passed, skip rebuild");
}

void CliFunctionDataManager::RollbackAndRestore(KvStoreTransaction &transaction, DistributedKv::Status status)
{
    // Roll back before restoring: RestoreKvStore may close and replace kvStorePtr_,
    // after which the transaction destructor's rollback would target a defunct store
    transaction.Rollback();
    RestoreKvStore(status);
}

int32_t CliFunctionDataManager::DeleteIntentFunctionsByNamespaceNoLock(int32_t userId,
    const std::string &functionNamespace, int32_t &deletedCount)
{
    deletedCount = 0;
    std::vector<DistributedKv::Key> keysToDelete;

    if (!CheckKvStore()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
        return ERR_NO_INIT;
    }

    // Start transaction before the query: reads use the transaction snapshot,
    // so the query and the batch delete commit as one atomic read-modify-write
    KvStoreTransaction transaction(kvStorePtr_);
    if (!transaction.IsStarted()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to start transaction for batch delete");
        return ERR_KVSTORE_ERROR;
    }

    // Get entries with the user's namespace prefix from the transaction snapshot
    std::vector<DistributedKv::Entry> allEntries;
    DistributedKv::Key prefixKey(GenerateNamespacePrefix(userId, functionNamespace));
    DistributedKv::Status status = kvStorePtr_->GetEntries(prefixKey, allEntries);
    if (status == DistributedKv::Status::KEY_NOT_FOUND) {
        // Nothing to delete: the transaction stays zero-write, so the RAII
        // destructor's rollback cleanly ends it on this early-return path;
        // no explicit Commit is needed.
        TAG_LOGI(AAFwkTag::CLI_TOOL, "No entries in namespace: %{public}s, userId: %{public}d",
            functionNamespace.c_str(), userId);
        return ERR_OK;
    }
    if (status != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to get entries: %{public}d", static_cast<int>(status));
        RollbackAndRestore(transaction, status);
        return ERR_KVSTORE_ERROR;
    }

    // Filter intent function keys
    for (const auto &entry : allEntries) {
        if (IsIntentFunction(entry.value)) {
            keysToDelete.push_back(entry.key);
        }
    }

    // Batch delete; KEY_NOT_FOUND means some keys were already gone, the desired
    // end state is still reached, so it is treated as success
    if (!keysToDelete.empty()) {
        DistributedKv::Status deleteStatus = kvStorePtr_->DeleteBatch(keysToDelete);
        if (deleteStatus != DistributedKv::Status::SUCCESS &&
            deleteStatus != DistributedKv::Status::KEY_NOT_FOUND) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "DeleteBatch failed: %{public}d", static_cast<int>(deleteStatus));
            RollbackAndRestore(transaction, deleteStatus);
            return ERR_KVSTORE_ERROR;
        }
    }

    if (transaction.Commit() != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to commit transaction for batch delete");
        return ERR_KVSTORE_ERROR;
    }

    deletedCount = static_cast<int32_t>(keysToDelete.size());
    TAG_LOGI(AAFwkTag::CLI_TOOL, "Deleted %{public}zu intent functions in namespace: %{public}s",
        keysToDelete.size(), functionNamespace.c_str());
    return ERR_OK;
}

int32_t CliFunctionDataManager::UnregisterIntentFunctionsByNamespace(int32_t userId,
    const std::string &functionNamespace)
{
    TAG_LOGD(AAFwkTag::CLI_TOOL, "UnregisterIntentFunctionsByNamespace called: userId=%{public}d, %{public}s",
        userId, functionNamespace.c_str());

    int32_t deletedCount = 0;
    {
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);

        int32_t ret = DeleteIntentFunctionsByNamespaceNoLock(userId, functionNamespace, deletedCount);
        if (ret != ERR_OK) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "DeleteIntentFunctionsByNamespaceNoLock failed: %{public}d", ret);
            return ret;
        }
    }

    // Skip the backup when nothing was actually deleted: the store content is unchanged
    if (deletedCount > 0) {
        BackupKvStore();
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "UnregisterIntentFunctionsByNamespace completed: %{public}s, userId: %{public}d",
        functionNamespace.c_str(), userId);
    return ERR_OK;
}

int32_t CliFunctionDataManager::GetAllFunctions(int32_t userId, std::vector<FunctionInfo> &functions)
{
    TAG_LOGI(AAFwkTag::CLI_TOOL, "GetAllFunctions called, userId: %{public}d", userId);
    // Scope the query to the user's {userId}/ prefix so other users' records
    // never leave the store
    std::vector<DistributedKv::Entry> allEntries;
    {
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
        if (!CheckKvStore()) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
            return ERR_NO_INIT;
        }
        DistributedKv::Key prefixKey(GenerateUserPrefix(userId));
        DistributedKv::Status status = kvStorePtr_->GetEntries(prefixKey, allEntries);
        if (status == DistributedKv::Status::KEY_NOT_FOUND) {
            // No functions registered for this user yet, which is not an error
            functions.clear();
            return ERR_OK;
        }
        if (status != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to get entries: %{public}d", static_cast<int>(status));
            RestoreKvStore(status);
            return ERR_KVSTORE_ERROR;
        }
    }

    // Parse all entries to FunctionInfo
    functions.clear();
    for (const auto &entry : allEntries) {
        nlohmann::json j = nlohmann::json::parse(entry.value.ToString(), nullptr, false);
        if (j.is_discarded()) {
            TAG_LOGW(AAFwkTag::CLI_TOOL, "Failed to parse entry value as JSON: %{public}s",
                entry.key.ToString().c_str());
            continue;
        }

        FunctionInfo function;
        if (FunctionInfo::ParseFromJson(j, function)) {
            functions.push_back(function);
        } else {
            TAG_LOGW(AAFwkTag::CLI_TOOL, "Invalid function data: %{public}s",
                entry.key.ToString().c_str());
        }
    }

    TAG_LOGI(AAFwkTag::CLI_TOOL, "GetAllFunctions completed: %{public}zu functions, userId: %{public}d",
        functions.size(), userId);
    return ERR_OK;
}

int32_t CliFunctionDataManager::ResetNamespaceFunctionsNoLock(int32_t userId,
    const std::string &functionNamespace, const std::unordered_set<std::string> &newKeys,
    const std::vector<DistributedKv::Entry> &entriesToAdd, int32_t &successCount)
{
    if (!CheckKvStore()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "KVStore not ready");
        return ERR_NO_INIT;
    }

    KvStoreTransaction transaction(kvStorePtr_);
    if (!transaction.IsStarted()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to start transaction for reset namespace");
        return ERR_KVSTORE_ERROR;
    }

    // Step 1: Get existing data from the transaction snapshot; the raw KVStore
    // status is propagated so the rollback below happens before any store restore
    std::unordered_set<std::string> existingKeys;
    DistributedKv::Status kvStatus = DistributedKv::Status::SUCCESS;
    int32_t ret = GetExistingIntentFunctionsNoLock(userId, functionNamespace, existingKeys, kvStatus);
    if (ret != ERR_OK) {
        RollbackAndRestore(transaction, kvStatus);
        return ret;
    }

    // Step 2: Calculate obsolete keys
    std::vector<DistributedKv::Key> keysToDelete;
    CalculateObsoleteKeys(existingKeys, newKeys, keysToDelete);

    // Batch insert new functions
    if (!entriesToAdd.empty()) {
        DistributedKv::Status status = kvStorePtr_->PutBatch(entriesToAdd);
        if (status != DistributedKv::Status::SUCCESS) {
            TAG_LOGE(AAFwkTag::CLI_TOOL, "PutBatch failed: %{public}d", static_cast<int>(status));
            RollbackAndRestore(transaction, status);
            return ERR_KVSTORE_ERROR;
        }
    }

    // Batch delete obsolete functions; KEY_NOT_FOUND means some keys were already
    // gone, the desired end state is still reached, so it is treated as success
    if (!keysToDelete.empty()) {
        DistributedKv::Status status = kvStorePtr_->DeleteBatch(keysToDelete);
        if (status != DistributedKv::Status::SUCCESS &&
            status != DistributedKv::Status::KEY_NOT_FOUND) {
            TAG_LOGW(AAFwkTag::CLI_TOOL, "DeleteBatch failed: %{public}d", static_cast<int>(status));
            RollbackAndRestore(transaction, status);
            return ERR_KVSTORE_ERROR;
        }
    }

    // Commit transaction atomically
    if (transaction.Commit() != DistributedKv::Status::SUCCESS) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Failed to commit transaction for reset namespace");
        return ERR_KVSTORE_ERROR;
    }

    successCount = static_cast<int32_t>(entriesToAdd.size());

    TAG_LOGI(AAFwkTag::CLI_TOOL,
        "ResetNamespaceFunctions completed: %{public}s, added=%{public}d, deleted=%{public}zu, userId: %{public}d",
        functionNamespace.c_str(), successCount, keysToDelete.size(), userId);

    return ERR_OK;
}

int32_t CliFunctionDataManager::ResetNamespaceFunctions(int32_t userId, const std::string &functionNamespace,
    const std::vector<FunctionInfo> &functions, int32_t &successCount)
{
    TAG_LOGI(AAFwkTag::CLI_TOOL, "ResetNamespaceFunctions called: %{public}s, %{public}zu functions",
        functionNamespace.c_str(), functions.size());

    if (functionNamespace.empty()) {
        TAG_LOGE(AAFwkTag::CLI_TOOL, "Invalid namespace");
        return ERR_INVALID_PARAM;
    }

    // The existing-key query is scoped by the userId argument, and every new entry's
    // key is built from its caller-supplied function.userId (the service layer validates
    // they match), keeping the read-modify-write within one user's records.
    // Entry preparation is pure data processing and runs outside the lock
    std::unordered_set<std::string> newKeys;
    std::vector<DistributedKv::Entry> entriesToAdd;
    ProcessNewFunctions(functions, newKeys, entriesToAdd);

    {
        std::lock_guard<std::mutex> lock(kvStorePtrMutex_);
        int32_t ret = ResetNamespaceFunctionsNoLock(userId, functionNamespace, newKeys, entriesToAdd, successCount);
        if (ret != ERR_OK) {
            return ret;
        }
    }

    BackupKvStore();
    return ERR_OK;
}

} // namespace CliTool
} // namespace OHOS
