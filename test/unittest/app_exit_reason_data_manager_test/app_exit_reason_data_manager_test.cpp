/*
 * Copyright (c) 2023-2023 Huawei Device Co., Ltd.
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

#include <gtest/gtest.h>
#include "gmock/gmock.h"

#define private public
#define protected public
#include "app_exit_reason_data_manager.h"
#include "mock_single_kv_store.h"
#include <algorithm>
#include <map>
#include <vector>
#include "parameters.h"
#undef private
#undef protected

using namespace testing;
using namespace testing::ext;
using testing::_;
using testing::Return;
using testing::SetArgReferee;
using ::testing::DoAll;

namespace OHOS {
namespace AbilityRuntime {
namespace {
const std::string MODULE_NAME = "module_name";
const std::string ABILITY_NAME = "ability_name";
const std::string BUNDLE_NAME = "bundle_name";
constexpr uint32_t ACCESS_TOKEN_ID = 123;
const int SESSION_ID = 111;
constexpr int32_t ZERO_SESSION_ID = 0;
const std::string OTHER_ABILITY_NAME = "other_ability_name";
const std::string KEY_RECOVER_INFO_PREFIX = "recover_info";
const std::string RECOVER_INFO_KEY = KEY_RECOVER_INFO_PREFIX + std::to_string(ACCESS_TOKEN_ID);
const std::string SESSION_ID_KEY = KEY_RECOVER_INFO_PREFIX + std::to_string(SESSION_ID);
const std::string KEY_OTA_FINGERPRINT = "ota_system_fingerprint";
constexpr const char *TEST_UPGRADE_PARAM = "persist.bms.test-upgrade";
constexpr const char *VALUE_TRUE = "true";

// One entry of a recover info record: the ability name and its session id.
using RecoverEntry = std::pair<std::string, int32_t>;

std::string BuildRecoverInfoValue(const std::vector<RecoverEntry> &entries)
{
    std::string value = "{\"recover_info_list\":[";
    for (size_t i = 0; i < entries.size(); i++) {
        value += (i == 0 ? "" : ",") + std::string("{\"ability_name\":\"") + entries[i].first +
            "\",\"session_id\":" + std::to_string(entries[i].second) + "}";
    }
    return value + "]}";
}

}  // namespace

class AppExitReasonDataManagerTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void AppExitReasonDataManagerTest::SetUpTestCase(void)
{}

void AppExitReasonDataManagerTest::TearDownTestCase(void)
{}

void AppExitReasonDataManagerTest::SetUp()
{
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME);
}

void AppExitReasonDataManagerTest::TearDown()
{}

class MockKvStoreForOta : public MockSingleKvStore {
public:
    DistributedKv::Status Get(const DistributedKv::Key &key, DistributedKv::Value &value) override
    {
        if (getError_) {
            return DistributedKv::Status::ERROR;
        }
        auto it = kvData.find(key.ToString());
        if (it == kvData.end()) {
            return DistributedKv::Status::KEY_NOT_FOUND;
        }
        value = DistributedKv::Value(it->second);
        return DistributedKv::Status::SUCCESS;
    }

    DistributedKv::Status Put(const DistributedKv::Key &key, const DistributedKv::Value &value) override
    {
        kvData[key.ToString()] = value.ToString();
        return DistributedKv::Status::SUCCESS;
    }

    DistributedKv::Status Delete(const DistributedKv::Key &key) override
    {
        deletedKeys.push_back(key.ToString());
        kvData.erase(key.ToString());
        return DistributedKv::Status::SUCCESS;
    }

    DistributedKv::Status DeleteBatch(const std::vector<DistributedKv::Key> &keys) override
    {
        for (const auto &key : keys) {
            deletedKeys.push_back(key.ToString());
            kvData.erase(key.ToString());
        }
        return DistributedKv::Status::SUCCESS;
    }

    std::map<std::string, std::string> kvData;
    std::vector<std::string> deletedKeys;
    bool getError_ = false;
};

struct KvStorePtrGuard {
    std::shared_ptr<DistributedKv::SingleKvStore> saved;
    explicit KvStorePtrGuard(std::shared_ptr<DistributedKv::SingleKvStore> kv) : saved(kv) {}
    ~KvStorePtrGuard()
    {
        DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = saved;
    }
};

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_001
 * @tc.desc: AddAbilityRecoverInfo
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_001, TestSize.Level1)
{
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->AddAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID);
    EXPECT_EQ(result, ERR_OK);

    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->AddAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfo_001
 * @tc.desc: DeleteAbilityRecoverInfo
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfo_001, TestSize.Level1)
{
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME);
    EXPECT_EQ(result, ERR_INVALID_VALUE);

    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->AddAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID);
    EXPECT_EQ(result, ERR_OK);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_SetUIExtensionAbilityExitReason_001
 * @tc.desc: SetUIExtensionAbilityExitReason
 * @tc.type: FUNC
 */
HWTEST_F(
    AppExitReasonDataManagerTest, AppExitReasonDataManager_SetUIExtensionAbilityExitReason_001, TestSize.Level1)
{
    std::string bundleName = "com.test.demo";
    std::vector<std::string> extensionList;
    extensionList.push_back("testEntryUIExtAbility");
    AAFwk::ExitReason exitReason = { AAFwk::REASON_JS_ERROR, "Js Error." };
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->SetUIExtensionAbilityExitReason(
        bundleName, extensionList, exitReason, {}, false);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_GetAbilityRecoverInfo_001
 * @tc.desc: GetAbilityRecoverInfo
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_GetAbilityRecoverInfo_001, TestSize.Level1)
{
    bool hasRecoverInfo = false;
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, hasRecoverInfo);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_EQ(hasRecoverInfo, false);

    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->AddAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID);
    EXPECT_EQ(result, ERR_OK);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAbilityRecoverInfo(
        ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, hasRecoverInfo);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(hasRecoverInfo, true);
}

/**
 * @tc.name: AppExitReasonDataManager_SetAppExitReason_001
 * @tc.desc: SetAppExitReason
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_SetAppExitReason_001, TestSize.Level1)
{
    std::vector<std::string> abilityList;
    abilityList.push_back(ABILITY_NAME);
    AAFwk::ExitReason exitReason = { AAFwk::REASON_JS_ERROR, "Js Error." };
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->SetAppExitReason(
        "", ACCESS_TOKEN_ID, abilityList, exitReason);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->SetAppExitReason(
        BUNDLE_NAME, 0, abilityList, exitReason);
    EXPECT_EQ(result, ERR_INVALID_VALUE);

    auto tempKv = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_;
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = nullptr;
    auto& tempStoreId =
        const_cast<DistributedKv::StoreId&>(DelayedSingleton<AppExitReasonDataManager>::GetInstance()->storeId_);
    tempStoreId.storeId = "app_**exit_reason_infos";
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->SetAppExitReason(
        BUNDLE_NAME, ACCESS_TOKEN_ID, abilityList, exitReason);
    EXPECT_EQ(result, ERR_NO_INIT);

    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = tempKv;
    tempStoreId.storeId = "app_exit_reason_infos";
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->SetAppExitReason(
        BUNDLE_NAME, ACCESS_TOKEN_ID, abilityList, exitReason);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAppExitReason_001
 * @tc.desc: DeleteAppExitReason
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAppExitReason_001, TestSize.Level1)
{
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAppExitReason(BUNDLE_NAME, -1, 0);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAppExitReason(BUNDLE_NAME, 1, 0);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAppExitReason("", 0);
    EXPECT_EQ(result, ERR_INVALID_VALUE);

    auto tempKv = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_;
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = nullptr;
    auto& tempStoreId =
        const_cast<DistributedKv::StoreId&>(DelayedSingleton<AppExitReasonDataManager>::GetInstance()->storeId_);
    tempStoreId.storeId = "app_**exit_reason_infos";
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAppExitReason(BUNDLE_NAME,
        ACCESS_TOKEN_ID);
    EXPECT_EQ(result, ERR_NO_INIT);

    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = tempKv;
    tempStoreId =
        const_cast<DistributedKv::StoreId&>(DelayedSingleton<AppExitReasonDataManager>::GetInstance()->storeId_);
    tempStoreId.storeId = "app_exit_reason_infos";
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->DeleteAppExitReason(BUNDLE_NAME,
        ACCESS_TOKEN_ID);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_GetAppExitReason_001
 * @tc.desc: GetAppExitReason
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_GetAppExitReason_001, TestSize.Level1)
{
    bool isSetReason = false;
    AAFwk::ExitReason exitReason = { AAFwk::REASON_JS_ERROR, "Js Error." };
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAppExitReason(
        "", ACCESS_TOKEN_ID, ABILITY_NAME, isSetReason, exitReason);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAppExitReason(
        BUNDLE_NAME, 0, ABILITY_NAME, isSetReason, exitReason);
    EXPECT_EQ(result, ERR_INVALID_VALUE);

    auto tempKv = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_;
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = nullptr;
    auto& tempStoreId =
        const_cast<DistributedKv::StoreId&>(DelayedSingleton<AppExitReasonDataManager>::GetInstance()->storeId_);
    tempStoreId.storeId = "app_**exit_reason_infos";
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAppExitReason(
        BUNDLE_NAME, ACCESS_TOKEN_ID, ABILITY_NAME, isSetReason, exitReason);
    EXPECT_EQ(result, ERR_NO_INIT);

    tempStoreId.storeId = "app_exit_reason_infos";
    std::shared_ptr<MockSingleKvStore> kvStorePtr = std::make_shared<MockSingleKvStore>();
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = kvStorePtr;
    EXPECT_CALL(*kvStorePtr, GetEntries(_, _)).Times(1)
        .WillOnce(DoAll(Return(DistributedKv::Status::ERROR)));
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAppExitReason(
        BUNDLE_NAME, ACCESS_TOKEN_ID, ABILITY_NAME, isSetReason, exitReason);
    EXPECT_EQ(result, ERR_INVALID_VALUE);

    DistributedKv::Entry entry;
    entry.key = std::to_string(ACCESS_TOKEN_ID);;
    entry.value = "test_value";
    std::vector<DistributedKv::Entry> allEntries;
    allEntries.push_back(entry);
    EXPECT_CALL(*kvStorePtr, GetEntries(_, _)).Times(1)
        .WillOnce(DoAll(SetArgReferee<1>(allEntries), Return(DistributedKv::Status::SUCCESS)));
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->GetAppExitReason(
        BUNDLE_NAME, ACCESS_TOKEN_ID, ABILITY_NAME, isSetReason, exitReason);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAllRecoverInfoByTokenId_001
 * @tc.desc: DeleteAllRecoverInfoByTokenId
 * @tc.type: FUNC
 * @tc.require: issuesI7N79U
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAllRecoverInfoByTokenId_001, TestSize.Level1)
{
    auto tempKv = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_;
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = nullptr;
    auto& tempStoreId =
        const_cast<DistributedKv::StoreId&>(DelayedSingleton<AppExitReasonDataManager>::GetInstance()->storeId_);
    tempStoreId.storeId = "app_**exit_reason_infos";
    auto result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->
        DeleteAllRecoverInfoByTokenId(ACCESS_TOKEN_ID);
    EXPECT_EQ(result, ERR_NO_INIT);

    tempStoreId.storeId = "app_exit_reason_infos";
    std::shared_ptr<MockSingleKvStore> kvStorePtr = std::make_shared<MockSingleKvStore>();
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->kvStorePtr_ = tempKv;
    result = DelayedSingleton<AppExitReasonDataManager>::GetInstance()->
        DeleteAllRecoverInfoByTokenId(ACCESS_TOKEN_ID);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_001
 * @tc.desc: no fingerprint marker, wipe all recover info and write new marker
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_001, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + "123"] = "{}";
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + "111"] = "{}";
    mockKv->kvData["123"] = "{}";
    instance->kvStorePtr_ = mockKv;

    std::vector<DistributedKv::Entry> entries;
    DistributedKv::Entry entry;
    entry.key = DistributedKv::Key(KEY_RECOVER_INFO_PREFIX + "123");
    entry.value = DistributedKv::Value("{}");
    entries.push_back(entry);
    entry.key = DistributedKv::Key(KEY_RECOVER_INFO_PREFIX + "111");
    entries.push_back(entry);
    entry.key = DistributedKv::Key("123");
    entries.push_back(entry);
    EXPECT_CALL(*mockKv, GetEntries(_, _)).WillOnce(DoAll(SetArgReferee<1>(entries),
        Return(DistributedKv::Status::SUCCESS)));

    auto result = instance->ResetRecoverInfoOnOtaUpgrade();
    EXPECT_EQ(result, ERR_OK);

    EXPECT_TRUE(std::find(mockKv->deletedKeys.begin(), mockKv->deletedKeys.end(),
        KEY_RECOVER_INFO_PREFIX + "123") != mockKv->deletedKeys.end());
    EXPECT_TRUE(std::find(mockKv->deletedKeys.begin(), mockKv->deletedKeys.end(),
        KEY_RECOVER_INFO_PREFIX + "111") != mockKv->deletedKeys.end());
    EXPECT_TRUE(std::find(mockKv->deletedKeys.begin(), mockKv->deletedKeys.end(),
        "123") == mockKv->deletedKeys.end());
    EXPECT_EQ(mockKv->kvData[KEY_OTA_FINGERPRINT], instance->GetCurSystemFingerprint());
}

/**
 * @tc.name: AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_002
 * @tc.desc: fingerprint matches, recover info kept untouched
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_002, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->kvData[KEY_OTA_FINGERPRINT] = instance->GetCurSystemFingerprint();
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + "123"] = "{}";
    instance->kvStorePtr_ = mockKv;
    EXPECT_CALL(*mockKv, GetEntries(_, _)).Times(0);

    auto result = instance->ResetRecoverInfoOnOtaUpgrade();
    EXPECT_EQ(result, ERR_OK);
    EXPECT_TRUE(mockKv->deletedKeys.empty());
    EXPECT_NE(mockKv->kvData.find(KEY_RECOVER_INFO_PREFIX + "123"), mockKv->kvData.end());
}

/**
 * @tc.name: AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_003
 * @tc.desc: fingerprint differs, wipe and rewrite marker
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_003, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->kvData[KEY_OTA_FINGERPRINT] = "old_fingerprint";
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + "123"] = "{}";
    instance->kvStorePtr_ = mockKv;

    std::vector<DistributedKv::Entry> entries;
    DistributedKv::Entry entry;
    entry.key = DistributedKv::Key(KEY_RECOVER_INFO_PREFIX + "123");
    entry.value = DistributedKv::Value("{}");
    entries.push_back(entry);
    EXPECT_CALL(*mockKv, GetEntries(_, _)).WillOnce(DoAll(SetArgReferee<1>(entries),
        Return(DistributedKv::Status::SUCCESS)));

    auto result = instance->ResetRecoverInfoOnOtaUpgrade();
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(mockKv->deletedKeys.size(), static_cast<size_t>(1));
    EXPECT_EQ(mockKv->deletedKeys[0], KEY_RECOVER_INFO_PREFIX + "123");
    EXPECT_EQ(mockKv->kvData[KEY_OTA_FINGERPRINT], instance->GetCurSystemFingerprint());
}

/**
 * @tc.name: AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_004
 * @tc.desc: persist.bms.test-upgrade forces cleanup even when fingerprint matches
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ResetRecoverInfoOnOtaUpgrade_004, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    // Marker matches current fingerprint: without the test hook this would be a no-op.
    mockKv->kvData[KEY_OTA_FINGERPRINT] = instance->GetCurSystemFingerprint();
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + "123"] = "{}";
    instance->kvStorePtr_ = mockKv;

    std::vector<DistributedKv::Entry> entries;
    DistributedKv::Entry entry;
    entry.key = DistributedKv::Key(KEY_RECOVER_INFO_PREFIX + "123");
    entry.value = DistributedKv::Value("{}");
    entries.push_back(entry);
    EXPECT_CALL(*mockKv, GetEntries(_, _))
        .WillRepeatedly(DoAll(SetArgReferee<1>(entries), Return(DistributedKv::Status::SUCCESS)));

    OHOS::system::SetParameter(TEST_UPGRADE_PARAM, VALUE_TRUE);
    bool hookActive = (OHOS::system::GetParameter(TEST_UPGRADE_PARAM, "") == VALUE_TRUE);
    auto result = instance->ResetRecoverInfoOnOtaUpgrade();
    EXPECT_EQ(result, ERR_OK);
    OHOS::system::SetParameter(TEST_UPGRADE_PARAM, "");

    if (hookActive) {
        EXPECT_FALSE(mockKv->deletedKeys.empty());
    } else {
        EXPECT_TRUE(mockKv->deletedKeys.empty());
    }
    EXPECT_EQ(mockKv->kvData[KEY_OTA_FINGERPRINT], instance->GetCurSystemFingerprint());
}

namespace {
using RecoverInfoList = std::vector<AppExitReasonDataManager::AbilityRecoverInfo>;

RecoverInfoList ConvertRecoverInfo(const std::string &value)
{
    RecoverInfoList recoverInfoList;
    DelayedSingleton<AppExitReasonDataManager>::GetInstance()->ConvertAbilityRecoverInfoFromValue(
        DistributedKv::Value(value), recoverInfoList);
    return recoverInfoList;
}

void CheckRecoverInfo(const RecoverInfoList &recoverInfoList, const std::vector<RecoverEntry> &expected)
{
    ASSERT_EQ(recoverInfoList.size(), expected.size());
    for (size_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(recoverInfoList[i].abilityName, expected[i].first);
        EXPECT_EQ(recoverInfoList[i].sessionId, expected[i].second);
    }
}
}  // namespace

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_002
 * @tc.desc: two abilities registered with the same session id are stored as two entries
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_002, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, ZERO_SESSION_ID), ERR_OK);
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME, ZERO_SESSION_ID),
        ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY],
        BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, ZERO_SESSION_ID },
            { MODULE_NAME + OTHER_ABILITY_NAME, ZERO_SESSION_ID } }));
    // No index is written for a session id that is not positive.
    EXPECT_EQ(mockKv->kvData.size(), static_cast<size_t>(1));
    std::vector<int32_t> sessionIds;
    EXPECT_EQ(instance->GetRecoverSessionIdsByTokenId(ACCESS_TOKEN_ID, sessionIds), ERR_OK);
    EXPECT_EQ(sessionIds.size(), static_cast<size_t>(2));
}

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_003
 * @tc.desc: the ability is already recorded with the same session id, the record is not written again
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_003, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);
    const std::string record = mockKv->kvData[RECOVER_INFO_KEY];

    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], record);
    EXPECT_TRUE(mockKv->deletedKeys.empty());
}

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_004
 * @tc.desc: the ability is already recorded with another session id, the record and the index are updated
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_004, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);
    const int32_t newSessionId = SESSION_ID + 1;

    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, newSessionId), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY],
        BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, newSessionId } }));
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 0);
    EXPECT_EQ(mockKv->kvData.count(KEY_RECOVER_INFO_PREFIX + std::to_string(newSessionId)), 1);
}

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_008
 * @tc.desc: an ability is recorded again without a session (id 0), the record is updated and no index is written
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_008, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);

    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, ZERO_SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY],
        BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, ZERO_SESSION_ID } }));
    EXPECT_EQ(mockKv->kvData.size(), static_cast<size_t>(1));
}

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_005
 * @tc.desc: add when reading the store fails with an error other than key not found
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_005, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->getError_ = true;
    instance->kvStorePtr_ = mockKv;

    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID),
        ERR_INVALID_VALUE);
    EXPECT_TRUE(mockKv->kvData.empty());
}

/**
 * @tc.name: AppExitReasonDataManager_AddAbilityRecoverInfo_006
 * @tc.desc: add on a record in the format of earlier versions rebuilds the record
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_AddAbilityRecoverInfo_006, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    // Two arrays paired by position: the format of earlier versions. It is not read, so the record starts over.
    mockKv->kvData[RECOVER_INFO_KEY] = "{\"recover_info_list\":[\"" + MODULE_NAME + ABILITY_NAME +
        "\"],\"session_id_list\":[0]}";
    instance->kvStorePtr_ = mockKv;

    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, SESSION_ID } }));
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfo_002
 * @tc.desc: two entries share one session id, delete one entry by name keeps the other entry
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfo_002, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, ZERO_SESSION_ID), ERR_OK);
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME, ZERO_SESSION_ID),
        ERR_OK);

    EXPECT_EQ(instance->DeleteAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY],
        BuildRecoverInfoValue({ { MODULE_NAME + OTHER_ABILITY_NAME, ZERO_SESSION_ID } }));
    bool hasRecoverInfo = false;
    EXPECT_EQ(instance->GetAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME, hasRecoverInfo),
        ERR_OK);
    EXPECT_TRUE(hasRecoverInfo);
    EXPECT_EQ(instance->GetAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, hasRecoverInfo), ERR_OK);
    EXPECT_FALSE(hasRecoverInfo);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfo_003
 * @tc.desc: delete by a name that is not in the record, the record is kept
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfo_003, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);
    const std::string record = mockKv->kvData[RECOVER_INFO_KEY];

    EXPECT_EQ(instance->DeleteAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], record);
    EXPECT_TRUE(mockKv->deletedKeys.empty());
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfo_004
 * @tc.desc: delete the only entry by name, the record and the index entry are removed
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfo_004, TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);

    EXPECT_EQ(instance->DeleteAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME), ERR_OK);

    EXPECT_EQ(mockKv->kvData.count(RECOVER_INFO_KEY), 0);
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 0);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_001
 * @tc.desc: a non-positive session id removes nothing; two entries share one session id, delete by session id
 *           removes exactly one entry
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_001,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME, SESSION_ID), ERR_OK);
    const std::string record = mockKv->kvData[RECOVER_INFO_KEY];

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(ZERO_SESSION_ID), ERR_OK);

    EXPECT_TRUE(mockKv->deletedKeys.empty());
    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], record);
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 1);

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY],
        BuildRecoverInfoValue({ { MODULE_NAME + OTHER_ABILITY_NAME, SESSION_ID } }));
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_002
 * @tc.desc: delete by a session id that is indexed but not in the record, the record is kept
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_002,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, OTHER_ABILITY_NAME, SESSION_ID + 1),
        ERR_OK);
    const std::string record = mockKv->kvData[RECOVER_INFO_KEY];
    // The index entry of a session id that is not in the record any more.
    constexpr int32_t staleSessionId = 999;
    mockKv->kvData[KEY_RECOVER_INFO_PREFIX + std::to_string(staleSessionId)] =
        "{\"access_token_id\":" + std::to_string(ACCESS_TOKEN_ID) + "}";

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(staleSessionId), ERR_OK);

    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], record);
    EXPECT_TRUE(mockKv->deletedKeys.empty());
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_003
 * @tc.desc: delete by a session id that has no index entry, nothing is changed
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_003,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->kvData[RECOVER_INFO_KEY] = BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, SESSION_ID } });
    instance->kvStorePtr_ = mockKv;

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(SESSION_ID + 1), ERR_INVALID_VALUE);
    EXPECT_EQ(mockKv->kvData[RECOVER_INFO_KEY], BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, SESSION_ID } }));
    EXPECT_TRUE(mockKv->deletedKeys.empty());
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_004
 * @tc.desc: delete the only entry by session id, the record and the index entry are removed
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_004,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    instance->kvStorePtr_ = mockKv;
    EXPECT_EQ(instance->AddAbilityRecoverInfo(ACCESS_TOKEN_ID, MODULE_NAME, ABILITY_NAME, SESSION_ID), ERR_OK);

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData.count(RECOVER_INFO_KEY), 0);
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 0);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_005
 * @tc.desc: delete by session id on a record in the format of earlier versions drops the record and the index
 *           entry of the session id
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_005,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    mockKv->kvData[RECOVER_INFO_KEY] = "{\"recover_info_list\":[\"" + MODULE_NAME + ABILITY_NAME +
        "\"],\"session_id_list\":[" + std::to_string(SESSION_ID) + "]}";
    mockKv->kvData[SESSION_ID_KEY] = "{\"access_token_id\":" + std::to_string(ACCESS_TOKEN_ID) + "}";
    instance->kvStorePtr_ = mockKv;

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData.count(RECOVER_INFO_KEY), 0);
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 0);
}

/**
 * @tc.name: AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_006
 * @tc.desc: delete by session id on a record in the current format that has an invalid entry drops the record and
 *           the index entry of the session id
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_DeleteAbilityRecoverInfoBySessionId_006,
    TestSize.Level1)
{
    auto instance = DelayedSingleton<AppExitReasonDataManager>::GetInstance();
    KvStorePtrGuard kvGuard(instance->kvStorePtr_);
    auto mockKv = std::make_shared<MockKvStoreForOta>();
    // The second entry has no session id, so the pairing of the record can no longer be trusted.
    mockKv->kvData[RECOVER_INFO_KEY] = "{\"recover_info_list\":[{\"ability_name\":\"" + MODULE_NAME + ABILITY_NAME +
        "\",\"session_id\":" + std::to_string(SESSION_ID) + "},{\"ability_name\":\"" + MODULE_NAME +
        OTHER_ABILITY_NAME + "\"}]}";
    mockKv->kvData[SESSION_ID_KEY] = "{\"access_token_id\":" + std::to_string(ACCESS_TOKEN_ID) + "}";
    instance->kvStorePtr_ = mockKv;

    EXPECT_EQ(instance->DeleteAbilityRecoverInfoBySessionId(SESSION_ID), ERR_OK);

    EXPECT_EQ(mockKv->kvData.count(RECOVER_INFO_KEY), 0);
    EXPECT_EQ(mockKv->kvData.count(SESSION_ID_KEY), 0);
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_001
 * @tc.desc: a record in the current format is returned in stored order
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_001,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo(BuildRecoverInfoValue({ { MODULE_NAME + ABILITY_NAME, SESSION_ID },
        { MODULE_NAME + OTHER_ABILITY_NAME, SESSION_ID + 1 } })),
        { { MODULE_NAME + ABILITY_NAME, SESSION_ID }, { MODULE_NAME + OTHER_ABILITY_NAME, SESSION_ID + 1 } });
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_002
 * @tc.desc: an entry that misses a field makes the whole record empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_002,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo(
        "{\"recover_info_list\":[{\"ability_name\":\"name\"},{\"ability_name\":\"other\",\"session_id\":1}]}"), {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_003
 * @tc.desc: an entry whose field has a wrong type makes the whole record empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_003,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[{\"ability_name\":1,\"session_id\":1},"
        "{\"ability_name\":\"other\",\"session_id\":1}]}"),
        {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_004
 * @tc.desc: entries of different types in one record make the whole record empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_004,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[\"name\",{\"ability_name\":\"other\","
        "\"session_id\":1}],\"session_id_list\":[1]}"),
        {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_005
 * @tc.desc: a record in the format of earlier versions whose two arrays have the same size is empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_005,
    TestSize.Level1)
{
    // The two arrays are no longer paired: the record is treated as unusable and is dropped.
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[\"name\",\"other\"],"
        "\"session_id_list\":[1,2]}"), {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_006
 * @tc.desc: a record in the format of earlier versions whose two arrays have different sizes is empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_006,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[\"name\"],\"session_id_list\":[1,2]}"), {});
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[\"name\",\"other\"],"
        "\"session_id_list\":[1]}"), {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_007
 * @tc.desc: a record in the format of earlier versions without the session id list is empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_007,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[\"name\"]}"), {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_008
 * @tc.desc: a value that is not valid json, a value without the record list and an empty list give an empty record
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_008,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo("test_value"), {});
    CheckRecoverInfo(ConvertRecoverInfo("{\"session_id_list\":[1]}"), {});
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":\"name\"}"), {});
    CheckRecoverInfo(ConvertRecoverInfo("{\"recover_info_list\":[]}"), {});
}

/**
 * @tc.name: AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_009
 * @tc.desc: a session id that does not fit int32_t makes the record empty
 * @tc.type: FUNC
 */
HWTEST_F(AppExitReasonDataManagerTest, AppExitReasonDataManager_ConvertAbilityRecoverInfoFromValue_009,
    TestSize.Level1)
{
    CheckRecoverInfo(ConvertRecoverInfo(
        "{\"recover_info_list\":[{\"ability_name\":\"name\",\"session_id\":2147483648}]}"), {});
    CheckRecoverInfo(ConvertRecoverInfo(
        "{\"recover_info_list\":[{\"ability_name\":\"name\",\"session_id\":4294967407}]}"), {});
    CheckRecoverInfo(ConvertRecoverInfo(
        "{\"recover_info_list\":[{\"ability_name\":\"name\",\"session_id\":-2147483649}]}"), {});
}
}  // namespace AbilityRuntime
}  // namespace OHOS
