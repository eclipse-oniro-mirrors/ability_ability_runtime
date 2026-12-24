/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_APP_EXIT_REASON_DATA_MANAGER_H
#define OHOS_ABILITY_RUNTIME_APP_EXIT_REASON_DATA_MANAGER_H

#include <mutex>
#include <string>
#include <vector>

#include "ability_util.h"
#include "database_write_counter.h"
#include "distributed_kv_data_manager.h"
#include "ffrt.h"
#include "exit_reason.h"
#include "singleton.h"

namespace OHOS {
namespace AbilityRuntime {
/**
 * @brief Snapshot of a recorded app exit reason, filled by QueryAppExitReason.
 */
struct AppExitReasonInfo {
    bool isSetReason = false;
    AAFwk::ExitReason exitReason;
    AppExecFwk::RunningProcessInfo processInfo;
    int64_t timeStamp = 0;
    bool withKillMsg = false;
};

class AppExitReasonDataManager : public DelayedSingleton<AppExitReasonDataManager> {
public:
    AppExitReasonDataManager();

    virtual ~AppExitReasonDataManager();

    int32_t SetAppExitReason(const std::string &bundleName, uint32_t accessTokenId,
        const std::vector<std::string> &abilityList, const AAFwk::ExitReason &exitReason,
        const AppExecFwk::RunningProcessInfo &processInfo, bool withKillMsg);

    int32_t UpdateAppKillId(const std::string &bundleName, uint32_t accessTokenId,
        const std::vector<std::string> &abilityList, int32_t killId);

    int32_t GetAppExitReason(const std::string &bundleName, uint32_t accessTokenId, const std::string &abilityName,
        bool &isSetReason, AAFwk::ExitReason &exitReason, AppExecFwk::RunningProcessInfo &processInfo,
        int64_t &time_stamp, bool &withKillMsg, bool cleanFlag = true);

    /**
     * @brief Read-only variant of GetAppExitReason: returns the recorded exit reason of the
     *        given ability without any kv store write. Unlike GetAppExitReason (which rewrites
     *        the record and refreshes its time stamp even when cleanFlag is false), this method
     *        neither consumes the ability list entry, nor rewrites the record, nor increments
     *        the database write count. Use it on paths that only need to inspect the reason
     *        (e.g. death handling), where the record must stay intact for SetLastExitReason
     *        to consume it on the next launch.
     * @param info Output snapshot of the recorded exit reason; isSetReason is true only when
     *             the ability is listed in the record.
     * @return Returns ERR_OK if the query is done; returns error code otherwise.
     */
    int32_t QueryAppExitReason(const std::string &bundleName, uint32_t accessTokenId, const std::string &abilityName,
        AppExitReasonInfo &info);

    int32_t DeleteAppExitReason(const std::string &bundleName, int32_t uid, int32_t appIndex);

    int32_t DeleteAppExitReason(const std::string &bundleName, uint32_t accessTokenId, int32_t uid = -1);

    int32_t AddAbilityRecoverInfo(uint32_t accessTokenId,
        const std::string &moduleName, const std::string &abilityName, const int &sessionId);

    int32_t DeleteAbilityRecoverInfo(
        uint32_t accessTokenId, const std::string &moduleName, const std::string &abilityName);

    int32_t DeleteAllRecoverInfoByTokenId(uint32_t tokenId);

    int32_t DeleteAbilityRecoverInfoBySessionId(const int32_t sessionId);

    /**
     * @brief Clear all ability recover info after an OTA upgrade. Compares the current system
     *        fingerprint (multiple const.product.* params) with the marker in the kv store.
     *        Mirrors BMSEventHandler::IsSystemFingerprintChanged. persist.bms.test-upgrade
     *        forces the cleanup path for testing.
     * @return Returns ERR_OK if the check is done; returns error code otherwise.
     */
    int32_t ResetRecoverInfoOnOtaUpgrade();

    std::string GetCurSystemFingerprint() const;

    bool IsTestUpgrade() const;

    int32_t GetAbilityRecoverInfo(uint32_t accessTokenId,
        const std::string &moduleName, const std::string &abilityName, bool &hasRecoverInfo);

    int32_t GetRecoverSessionIdsByTokenId(uint32_t tokenId, std::vector<int32_t> &sessionIds);

    uint32_t GetTokenIdBySessionID(const int32_t sessionId);

    int32_t SetUIExtensionAbilityExitReason(const std::string &bundleName,
        const std::vector<std::string> &extensionList, const AAFwk::ExitReason &exitReason,
        const AppExecFwk::RunningProcessInfo &processInfo, bool withKillMsg);

    bool GetUIExtensionAbilityExitReason(const std::string &keyEx, AAFwk::ExitReason &exitReason,
        AppExecFwk::RunningProcessInfo &processInfo, int64_t &time_stamp, bool &withKillMsg);

    int32_t RecordSignalReason(int32_t pid, int32_t uid, int32_t signal, std::string &bundleName);

    int32_t GetRecordAppAbilityNames(const uint32_t accessTokenId, std::vector<std::string> &abilityLists);

    void UpdateAppExitReason(uint32_t accessTokenId, const std::vector<std::string> &abilityList,
        const AAFwk::ExitReason &exitReason, const AppExecFwk::RunningProcessInfo &processInfo, bool withKillMsg);
    void HandleAbilityMatchAndCleanup(const std::string& abilityName, std::vector<std::string>& abilityList,
        bool& isSetReason, bool cleanFlag);

private:
    DistributedKv::Status GetKvStore();
    bool CheckKvStore();
    int32_t DeleteAllRecoverInfo();
    DistributedKv::Value ConvertAppExitReasonInfoToValue(
        const std::vector<std::string> &abilityList, const AAFwk::ExitReason &exitReason,
        const AppExecFwk::RunningProcessInfo &processInfo, bool withKillMsg);
    void ConvertAppExitReasonInfoFromValue(const DistributedKv::Value &value, AAFwk::ExitReason &exitReason,
        int64_t &time_stamp, std::vector<std::string> &abilityList, AppExecFwk::RunningProcessInfo &processInfo,
        bool &withKillMsg);
    void ConvertReasonFromValue(const nlohmann::json &jsonObject, AAFwk::ExitReason &exitReason, bool &withKillMsg);
    void ConvertAccessTokenIdFromValue(const DistributedKv::Value &value, uint32_t &accessTokenId);
    void InnerDeleteAppExitReason(const std::string &keyName);
    void InnerDeleteSessionId(const int32_t sessionId);
    void InnerAddSessionId(const int32_t sessionId, uint32_t accessTokenId);

    // One ability whose state can be recovered, paired with the session it belongs to.
    struct AbilityRecoverInfo {
        std::string abilityName;
        int32_t sessionId = 0;
    };

    void UpdateAbilityRecoverInfo(uint32_t accessTokenId, const std::vector<AbilityRecoverInfo> &recoverInfoList);
    DistributedKv::Value ConvertAbilityRecoverInfoToValue(const std::vector<AbilityRecoverInfo> &recoverInfoList);
    void ConvertAbilityRecoverInfoFromValue(const DistributedKv::Value &value,
        std::vector<AbilityRecoverInfo> &recoverInfoList);
    bool ParseCurrentRecoverInfo(const nlohmann::json &infoListJson, std::vector<AbilityRecoverInfo> &infoList);
    bool GetRecoverInfoRecord(uint32_t accessTokenId, std::vector<AbilityRecoverInfo> &recoverInfoList,
        bool &recordExists);
    int32_t UpdateRecordedSessionId(uint32_t accessTokenId, int32_t sessionId,
        std::vector<AbilityRecoverInfo> &recoverInfoList, std::vector<AbilityRecoverInfo>::iterator pos);
    void InnerDeleteAbilityRecoverInfo(uint32_t accessTokenId);
    DistributedKv::Key GetAbilityRecoverInfoKey(uint32_t accessTokenId);
    DistributedKv::Value ConvertAppExitReasonInfoToValueOfExtensionName(
        const std::string &extensionListName, const AAFwk::ExitReason &exitReason,
        const AppExecFwk::RunningProcessInfo &processInfo, bool withKillMsg);

    DistributedKv::Key GetSessionIdKey(const int32_t sessionId);
    DistributedKv::Value ConvertAccessTokenIdToValue(uint32_t accessTokenId);
    DistributedKv::Status RestoreKvStore(DistributedKv::Status status);
    static void PutAsync(const DistributedKv::Key &key, const DistributedKv::Value &value);

    const DistributedKv::AppId appId_ { "app_exit_reason_storage" };
    const DistributedKv::StoreId storeId_ { "app_exit_reason_infos" };
    DistributedKv::DistributedKvDataManager dataManager_;
    std::shared_ptr<DistributedKv::SingleKvStore> kvStorePtr_;
    mutable ffrt::mutex kvStorePtrMutex_;
    DatabaseWriteCounter dbWriteCounter_;
};
} // namespace AbilityRuntime
} // namespace OHOS
#endif // OHOS_ABILITY_RUNTIME_APP_EXIT_REASON_DATA_MANAGER_H