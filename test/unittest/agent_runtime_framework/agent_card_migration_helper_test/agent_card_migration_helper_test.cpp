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

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

#include "distributed_kv_data_manager.h"
#include "errors.h"

#include "agent_extension/agent_card_migration_helper.h"

using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr const char *OLD_STORE_DIR = "/data/service/el1/public/database/ability_manager_service";
constexpr const char *OLD_APP_ID_STR = "agent_db";
constexpr const char *OLD_STORE_ID_STR = "agent_card_infos";

using DistributedKv::Entry;
using DistributedKv::Key;
using DistributedKv::Status;
using DistributedKv::Value;

DistributedKv::MockKvController &Controller()
{
    return DistributedKv::MockKvController::GetInstance();
}

Entry MakeEntry(const std::string &keyStr, const std::string &valueStr)
{
    Entry entry;
    entry.key = Key(keyStr);
    entry.value = Value(valueStr);
    return entry;
}

std::string MakeKeyJson(const std::string &bundleName, int32_t userId)
{
    nlohmann::json key;
    key["bundleName"] = bundleName;
    key["userId"] = userId;
    return key.dump();
}

std::string MakeValueJson(const std::vector<std::pair<std::string, nlohmann::json>> &cards)
{
    nlohmann::json value;
    nlohmann::json cardsArray = nlohmann::json::array();
    for (const auto &card : cards) {
        nlohmann::json cardEntry;
        cardEntry["lastUpdateSource"] = card.first;
        cardEntry["card"] = card.second;
        cardsArray.push_back(cardEntry);
    }
    value["cards"] = cardsArray;
    return value.dump();
}

nlohmann::json MakeCardJson(const std::string &agentId, const std::string &name)
{
    nlohmann::json card;
    card["agentId"] = agentId;
    card["name"] = name;
    card["version"] = "1.0.0";
    return card;
}

nlohmann::json ParseResult(const std::string &jsonStr)
{
    return nlohmann::json::parse(jsonStr, nullptr, false);
}

void CheckOldStoreRequest()
{
    EXPECT_EQ(Controller().getSingleKvStoreCount, 1);
    EXPECT_EQ(Controller().lastAppId.appId, OLD_APP_ID_STR);
    EXPECT_EQ(Controller().lastStoreId.storeId, OLD_STORE_ID_STR);
    EXPECT_FALSE(Controller().lastOptions.createIfMissing);
    EXPECT_EQ(Controller().lastOptions.baseDir, OLD_STORE_DIR);
}
}  // namespace

class AgentCardMigrationHelperTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override
    {
        Controller().Reset();
    }
    void TearDown() override {}
};

/**
 * @tc.name: GetInstance_001
 * @tc.desc: GetInstance returns the same singleton instance.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetInstance_001, TestSize.Level1)
{
    EXPECT_EQ(&AgentCardMigrationHelper::GetInstance(), &AgentCardMigrationHelper::GetInstance());
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_002
 * @tc.desc: Old store is not available (open failed), returns empty array with ERR_OK.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_002, TestSize.Level1)
{
    Controller().openStatus = Status::ERROR;

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
    CheckOldStoreRequest();
    EXPECT_EQ(Controller().getEntriesCount, 0);
    EXPECT_EQ(Controller().closeKvStoreCount, 0);
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_003
 * @tc.desc: Open returns SUCCESS but null store, returns empty array with ERR_OK.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_003, TestSize.Level1)
{
    Controller().openReturnNull = true;

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
    CheckOldStoreRequest();
    EXPECT_EQ(Controller().getEntriesCount, 0);
    EXPECT_EQ(Controller().closeKvStoreCount, 0);
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_004
 * @tc.desc: GetEntries from old store failed, returns empty array with ERR_OK and closes the store.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_004, TestSize.Level1)
{
    Controller().getEntriesStatus = Status::ERROR;
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.app1", 100),
        MakeValueJson({{"api", MakeCardJson("card1", "Card One")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
    CheckOldStoreRequest();
    EXPECT_EQ(Controller().getEntriesCount, 1);
    EXPECT_EQ(Controller().closeKvStoreCount, 1);
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_005
 * @tc.desc: Old store is available but empty, returns empty array with ERR_OK.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_005, TestSize.Level1)
{
    Controller().entries = {};

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
    CheckOldStoreRequest();
    EXPECT_EQ(Controller().getEntriesCount, 1);
    EXPECT_EQ(Controller().closeKvStoreCount, 1);
    EXPECT_TRUE(Controller().lastGetEntriesPrefixEmpty);
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_006
 * @tc.desc: Entry with a single api-source card is migrated as one bundle entry.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_006, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.app1", 100),
        MakeValueJson({{"api", MakeCardJson("card1", "Card One")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);

    auto result = ParseResult(jsonStr);
    ASSERT_FALSE(result.is_discarded());
    ASSERT_TRUE(result.is_array());
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0]["bundleName"], "com.test.app1");
    EXPECT_EQ(result[0]["userId"], 100);
    ASSERT_TRUE(result[0]["cards"].is_array());
    ASSERT_EQ(result[0]["cards"].size(), 1);
    EXPECT_EQ(result[0]["cards"][0]["agentId"], "card1");
    EXPECT_EQ(result[0]["cards"][0]["name"], "Card One");
    EXPECT_EQ(result[0]["cards"][0]["version"], "1.0.0");
    EXPECT_EQ(Controller().getEntriesCount, 1);
    EXPECT_EQ(Controller().closeKvStoreCount, 1);
    EXPECT_TRUE(Controller().lastGetEntriesPrefixEmpty);
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_007
 * @tc.desc: Only api-source cards are kept, non-api source cards are filtered out.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_007, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.app2", 100),
        MakeValueJson({
            {"api", MakeCardJson("card2", "Card Two")},
            {"bundle", MakeCardJson("card3", "Card Three")},
            {"api", MakeCardJson("card4", "Card Four")}
        })) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);

    auto result = ParseResult(jsonStr);
    ASSERT_TRUE(result.is_array());
    ASSERT_EQ(result.size(), 1);
    ASSERT_TRUE(result[0]["cards"].is_array());
    ASSERT_EQ(result[0]["cards"].size(), 2);
    EXPECT_EQ(result[0]["cards"][0]["agentId"], "card2");
    EXPECT_EQ(result[0]["cards"][1]["agentId"], "card4");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_008
 * @tc.desc: Multiple bundle entries are all migrated, negative userId is kept as int.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_008, TestSize.Level1)
{
    Controller().entries = {
        MakeEntry(MakeKeyJson("com.test.app5", 101),
            MakeValueJson({{"api", MakeCardJson("card5", "Card Five")}})),
        MakeEntry(MakeKeyJson("com.test.app6", -5),
            MakeValueJson({{"api", MakeCardJson("card6", "Card Six")}}))
    };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);

    auto result = ParseResult(jsonStr);
    ASSERT_TRUE(result.is_array());
    ASSERT_EQ(result.size(), 2);
    EXPECT_EQ(result[0]["bundleName"], "com.test.app5");
    EXPECT_EQ(result[0]["userId"], 101);
    EXPECT_EQ(result[1]["bundleName"], "com.test.app6");
    EXPECT_EQ(result[1]["userId"], -5);
    ASSERT_EQ(result[1]["cards"].size(), 1);
    EXPECT_EQ(result[1]["cards"][0]["agentId"], "card6");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_009
 * @tc.desc: Entry whose key is not valid json is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_009, TestSize.Level1)
{
    Controller().entries = { MakeEntry("not_valid_json",
        MakeValueJson({{"api", MakeCardJson("card7", "Card Seven")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_010
 * @tc.desc: Entry whose value is not valid json is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_010, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.app8", 100), "not_valid_json") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_011
 * @tc.desc: Entry whose key is valid json but not an object (no bundleName) is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_011, TestSize.Level1)
{
    Controller().entries = { MakeEntry("123",
        MakeValueJson({{"api", MakeCardJson("card8", "Card Eight")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_012
 * @tc.desc: Entry whose key json has no bundleName is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_012, TestSize.Level1)
{
    Controller().entries = { MakeEntry("{\"userId\":100}",
        MakeValueJson({{"api", MakeCardJson("card9", "Card Nine")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_013
 * @tc.desc: Entry whose key json has no userId is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_013, TestSize.Level1)
{
    Controller().entries = { MakeEntry("{\"bundleName\":\"com.test.no.user\"}",
        MakeValueJson({{"api", MakeCardJson("card10", "Card Ten")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_014
 * @tc.desc: Entry whose value json has no cards field is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_014, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.no.cards", 100), "{\"other\":1}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_015
 * @tc.desc: Entry whose cards field is not an array is skipped.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_015, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.cards.str", 100),
        "{\"cards\":\"not_array\"}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_016
 * @tc.desc: Entry whose cards array is empty is skipped (no api card extracted).
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_016, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.cards.empty", 100),
        MakeValueJson({})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_017
 * @tc.desc: Card entry which is not an object is ignored, no api card extracted.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_017, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.card.str", 100),
        "{\"cards\":[\"plain_string\"]}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_018
 * @tc.desc: Card object without lastUpdateSource is ignored, no api card extracted.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_018, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.no.source", 100),
        "{\"cards\":[{\"card\":{\"agentId\":\"card11\"}}]}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_019
 * @tc.desc: Card whose lastUpdateSource is not a string is ignored, no api card extracted.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_019, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.source.num", 100),
        "{\"cards\":[{\"lastUpdateSource\":123}]}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_020
 * @tc.desc: Card with api source but without card field is ignored, no api card extracted.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_020, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.no.card", 100),
        "{\"cards\":[{\"lastUpdateSource\":\"api\"}]}") };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_021
 * @tc.desc: All cards are non-api source, no bundle entry is migrated.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_021, TestSize.Level1)
{
    Controller().entries = { MakeEntry(MakeKeyJson("com.test.only.bundle", 100),
        MakeValueJson({{"bundle", MakeCardJson("card12", "Card Twelve")}})) };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(jsonStr, "[]");
}

/**
 * @tc.name: GetDynamicAgentCardsAsJson_022
 * @tc.desc: Mixed valid and invalid entries, only the valid bundle entry is migrated.
 */
HWTEST_F(AgentCardMigrationHelperTest, GetDynamicAgentCardsAsJson_022, TestSize.Level1)
{
    Controller().entries = {
        MakeEntry("not_valid_json", "{\"cards\":[]}"),
        MakeEntry(MakeKeyJson("com.test.valid", 102),
            MakeValueJson({{"api", MakeCardJson("card13", "Card Thirteen")}})),
        MakeEntry(MakeKeyJson("com.test.no.cards", 100), "{\"other\":1}"),
        MakeEntry(MakeKeyJson("com.test.no.card", 100),
            "{\"cards\":[{\"lastUpdateSource\":\"api\"}]}")
    };

    std::string jsonStr;
    auto ret = AgentCardMigrationHelper::GetInstance().GetDynamicAgentCardsAsJson(jsonStr);
    EXPECT_EQ(ret, ERR_OK);

    auto result = ParseResult(jsonStr);
    ASSERT_TRUE(result.is_array());
    ASSERT_EQ(result.size(), 1);
    EXPECT_EQ(result[0]["bundleName"], "com.test.valid");
    EXPECT_EQ(result[0]["userId"], 102);
    ASSERT_EQ(result[0]["cards"].size(), 1);
    EXPECT_EQ(result[0]["cards"][0]["agentId"], "card13");
}
}  // namespace AAFwk
}  // namespace OHOS
