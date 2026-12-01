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

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <vector>

#include "ability_connect_callback_interface.h"
#include "agent_card.h"

#define private public
#include "ability_manager_errors.h"
#include "agent_extension_connection_constants.h"
#include "agent_manager_client.h"
#include "agent_load_callback.h"
#undef private
#include "hilog_tag_wrapper.h"
#include "ipc_object_stub.h"
#include "iremote_broker.h"
#include "iremote_object.h"
#include "long_wrapper.h"
#include "mock_agent_manager_service.h"
#include "mock_my_flag.h"
#include "want.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS;
using namespace OHOS::AgentRuntime;
using namespace OHOS::AAFwk;

namespace OHOS {
namespace AgentRuntime {
class AgentManagerClientTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp() override;
    void TearDown() override;
};

void AgentManagerClientTest::SetUpTestCase(void)
{
    // Resolve iface_cast to the mock itself: libagent_manager.so may be link-dropped.
    BrokerRegistration::Get().Unregister(IAgentManager::GetDescriptor());
    BrokerRegistration::Get().Register(IAgentManager::GetDescriptor(),
        [](const sptr<IRemoteObject> &object) -> sptr<IRemoteBroker> {
            return sptr<IRemoteBroker>(static_cast<MockAgentManagerService *>(object.GetRefPtr()));
        }, nullptr);
}

void AgentManagerClientTest::TearDownTestCase(void)
{}

void AgentManagerClientTest::SetUp(void)
{
    MyFlag::retGetAllAgentCards = ERR_OK;
    MyFlag::retGetAgentCardsByBundleName = ERR_OK;
    MyFlag::retGetAgentCardByAgentId = ERR_OK;
    MyFlag::retGetCallerAgentCardByAgentId = ERR_OK;
    MyFlag::retConnectAgentExtensionAbility = ERR_OK;
    MyFlag::retDisconnectAgentExtensionAbility = ERR_OK;
    MyFlag::retGetAgentCardTypeForConnect = ERR_OK;
    MyFlag::retConnectServiceExtensionAbility = ERR_OK;
    MyFlag::retDisconnectServiceExtensionAbility = ERR_OK;
    MyFlag::retNotifyLowCodeAgentComplete = ERR_OK;
    MyFlag::retVerifyAgentConnectRequest = ERR_OK;
    MyFlag::retVerifyAgentDisconnectRequests = ERR_OK;
    MyFlag::retConnectAgentExtensionAbilityForCli = ERR_OK;
    MyFlag::retDisconnectAgentExtensionAbilityForCli = ERR_OK;
    MyFlag::retAttributeTaskForA2AReusedConnectionRecord = ERR_OK;
    MyFlag::nullSystemAbility = false;
    MyFlag::retRegisterAgentCard = ERR_OK;
    MyFlag::retUpdateAgentCard = ERR_OK;
    MyFlag::retDeleteAgentCard = ERR_OK;
    MyFlag::retToAgentCardVec = ERR_OK;
    MyFlag::convertedCards.clear();
    MyFlag::lastVerifyAgentConnectWant = AAFwk::Want();
    MyFlag::lastVerifyAgentDisconnectWants.clear();
    MyFlag::lastGetAgentCardTypeWant = AAFwk::Want();
    MyFlag::lastVerifyAgentConnectConnection = nullptr;
    MyFlag::lastVerifyAgentDisconnectConnection = nullptr;
    MyFlag::verifyCallerIdentity.clear();
    MyFlag::lastForCliConnectWant = AAFwk::Want();
    MyFlag::lastForCliConnection = nullptr;
    MyFlag::lastForCliCallerIdentity.clear();
    MyFlag::lastAttributeTaskWant = AAFwk::Want();
    MyFlag::lastAttributeTaskConnection = nullptr;
    MyFlag::resolvedAgentCardType = static_cast<int32_t>(AgentCardType::APP);
    MyFlag::resolvedPreflightNonce = 1000000001L;
}

void AgentManagerClientTest::TearDown(void)
{}

namespace {
// Restores the singleton cache and the mock flag no matter how a test exits: ASSERT_*
// returns from the test body early, so plain trailing cleanup lines would be skipped.
struct AgentClientTestGuard {
    ~AgentClientTestGuard()
    {
        AgentManagerClient::GetInstance().SetAgentMgr(nullptr);
        MyFlag::agentMgr = nullptr;
    }
};
} // namespace

/**
* @tc.name  : GetAllAgentCards_ShouldReturnError_WhenProxyIsNull
* @tc.number: GetAllAgentCards_001
* @tc.desc  : Test that GetAllAgentCards returns ERR_NULL_AGENT_MGR_PROXY when the agent manager proxy is null.
*/
HWTEST_F(AgentManagerClientTest, GetAllAgentCards_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;
    
    std::vector<AgentCard> cards;
    int32_t result = client.GetAllAgentCards(cards);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : GetAllAgentCards_ShouldReturnError_WhenRawDataRetrievalFails
* @tc.number: GetAllAgentCards_002
* @tc.desc  : Test that GetAllAgentCards returns the error code when retrieving raw data fails.
*/
HWTEST_F(AgentManagerClientTest, GetAllAgentCards_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAllAgentCards = -1;

    std::vector<AgentCard> cards;
    int32_t result = client.GetAllAgentCards(cards);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : GetAllAgentCards_ShouldReturnError_WhenToAgentCardVecFails
* @tc.number: GetAllAgentCards_003
* @tc.desc  : Test that GetAllAgentCards returns the error code when retrieving raw data fails.
*/
HWTEST_F(AgentManagerClientTest, GetAllAgentCards_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAllAgentCards = ERR_OK;
    MyFlag::retToAgentCardVec = -1;

    std::vector<AgentCard> cards;
    int32_t result = client.GetAllAgentCards(cards);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : GetAllAgentCards_ShouldReturnSuccess_WhenAllOperationsSucceed
* @tc.number: GetAllAgentCards_004
* @tc.desc  : Test that GetAllAgentCards returns ERR_OK when all operations succeed.
*/
HWTEST_F(AgentManagerClientTest, GetAllAgentCards_004, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAllAgentCards = ERR_OK;
    MyFlag::retToAgentCardVec = ERR_OK;

    std::vector<AgentCard> cards;
    int32_t result = client.GetAllAgentCards(cards);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : GetAgentCardsByBundleName_ShouldReturnError_WhenProxyIsNull
* @tc.number: GetAgentCardsByBundleName_001
* @tc.desc  : Test that GetAgentCardsByBundleName returns ERR_NULL_AGENT_MGR_PROXY when the agent manager proxy is null.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardsByBundleName_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;
    
    std::vector<AgentCard> cards;
    std::string bundleName = "bundle";
    int32_t result = client.GetAgentCardsByBundleName(bundleName, cards);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : GetAgentCardsByBundleName_ShouldReturnError_WhenRawDataRetrievalFails
* @tc.number: GetAgentCardsByBundleName_002
* @tc.desc  : Test that GetAgentCardsByBundleName returns the error code when retrieving raw data fails.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardsByBundleName_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardsByBundleName = -1;

    std::vector<AgentCard> cards;
    std::string bundleName = "bundle";
    int32_t result = client.GetAgentCardsByBundleName(bundleName, cards);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : GetAgentCardsByBundleName_ShouldReturnSuccess_WhenAllOperationsSucceed
* @tc.number: GetAgentCardsByBundleName_003
* @tc.desc  : Test that GetAgentCardsByBundleName returns ERR_OK when all operations succeed.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardsByBundleName_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardsByBundleName = ERR_OK;
    AgentCard card;
    card.agentId = "agent";
    MyFlag::convertedCards = { card };

    std::vector<AgentCard> cards;
    std::string bundleName = "bundle";
    int32_t result = client.GetAgentCardsByBundleName(bundleName, cards);
    EXPECT_EQ(result, ERR_OK);
    ASSERT_EQ(cards.size(), 1);
    EXPECT_EQ(cards[0].agentId, "agent");
}

/**
* @tc.name  : GetAgentCardsByBundleName_ShouldReturnError_WhenRawDataConversionFails
* @tc.number: GetAgentCardsByBundleName_004
* @tc.desc  : Test that GetAgentCardsByBundleName returns the error code when raw data conversion fails.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardsByBundleName_004, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardsByBundleName = ERR_OK;
    MyFlag::retToAgentCardVec = ERR_INVALID_VALUE;

    std::vector<AgentCard> cards;
    std::string bundleName = "bundle";
    int32_t result = client.GetAgentCardsByBundleName(bundleName, cards);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
}

/**
* @tc.name  : GetAgentCardByAgentId_ShouldReturnError_WhenProxyIsNull
* @tc.number: GetAgentCardByAgentId_001
* @tc.desc  : Test that GetAgentCardByAgentId returns ERR_NULL_AGENT_MGR_PROXY when the agent manager proxy is null.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardByAgentId_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AgentCard card;
    std::string bundleName = "bundle";
    std::string agentId = "agentId";
    int32_t result = client.GetAgentCardByAgentId(bundleName, agentId, card);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : GetAgentCardByAgentId_ShouldReturnError_WhenRawDataRetrievalFails
* @tc.number: GetAgentCardByAgentId_002
* @tc.desc  : Test that GetAgentCardByAgentId returns the error code when retrieving raw data fails.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardByAgentId_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardByAgentId = -1;

    AgentCard card;
    std::string bundleName = "bundle";
    std::string agentId = "agentId";
    int32_t result = client.GetAgentCardByAgentId(bundleName, agentId, card);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : GetAgentCardByAgentId_ShouldReturnSuccess_WhenAllOperationsSucceed
* @tc.number: GetAgentCardByAgentId_003
* @tc.desc  : Test that GetAgentCardByAgentId returns ERR_OK when all operations succeed.
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardByAgentId_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardByAgentId = ERR_OK;

    AgentCard card;
    std::string bundleName = "bundle";
    std::string agentId = "agentId";
    int32_t result = client.GetAgentCardByAgentId(bundleName, agentId, card);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : GetCallerAgentCardByAgentId_ShouldReturnError_WhenProxyIsNull
* @tc.number: GetCallerAgentCardByAgentId_001
 * @tc.desc : Test that GetCallerAgentCardByAgentId returns ERR_NULL_AGENT_MGR_PROXY when the agent manager proxy is
 * null.
*/
HWTEST_F(AgentManagerClientTest, GetCallerAgentCardByAgentId_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AgentCard card;
    std::string agentId = "agentId";
    int32_t result = client.GetCallerAgentCardByAgentId(agentId, card);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : GetCallerAgentCardByAgentId_ShouldReturnError_WhenRetrievalFails
* @tc.number: GetCallerAgentCardByAgentId_002
* @tc.desc  : Test that GetCallerAgentCardByAgentId returns the error code when AgentCard retrieval fails.
*/
HWTEST_F(AgentManagerClientTest, GetCallerAgentCardByAgentId_002, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetCallerAgentCardByAgentId = -1;

    AgentCard card;
    std::string agentId = "agentId";
    int32_t result = client.GetCallerAgentCardByAgentId(agentId, card);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : GetCallerAgentCardByAgentId_ShouldReturnSuccess_WhenAllOperationsSucceed
* @tc.number: GetCallerAgentCardByAgentId_003
* @tc.desc  : Test that GetCallerAgentCardByAgentId returns ERR_OK when all operations succeed.
*/
HWTEST_F(AgentManagerClientTest, GetCallerAgentCardByAgentId_003, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetCallerAgentCardByAgentId = ERR_OK;

    AgentCard card;
    std::string agentId = "agentId";
    int32_t result = client.GetCallerAgentCardByAgentId(agentId, card);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : UpdateAgentCard_001
* @tc.number: UpdateAgentCard_001
* @tc.desc  : Test UpdateAgentCard returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, UpdateAgentCard_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AgentCard card;
    int32_t result = client.UpdateAgentCard(card);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : UpdateAgentCard_002
* @tc.number: UpdateAgentCard_002
* @tc.desc  : Test UpdateAgentCard returns service error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, UpdateAgentCard_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retUpdateAgentCard = AAFwk::ERR_AGENT_CARD_VERSION_TOO_OLD;

    AgentCard card;
    int32_t result = client.UpdateAgentCard(card);
    EXPECT_EQ(result, AAFwk::ERR_AGENT_CARD_VERSION_TOO_OLD);
}

/**
* @tc.name  : UpdateAgentCard_003
* @tc.number: UpdateAgentCard_003
* @tc.desc  : Test UpdateAgentCard returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, UpdateAgentCard_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retUpdateAgentCard = ERR_OK;

    AgentCard card;
    int32_t result = client.UpdateAgentCard(card);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : UpdateAgentCard_004
* @tc.number: UpdateAgentCard_004
* @tc.desc  : Test UpdateAgentCard forwards card type unchanged
*/
HWTEST_F(AgentManagerClientTest, UpdateAgentCard_004, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retUpdateAgentCard = ERR_OK;

    AgentCard card;
    card.type = AgentCardType::LOW_CODE;
    int32_t result = client.UpdateAgentCard(card);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(MyFlag::lastUpdateCard.type, AgentCardType::LOW_CODE);
}

/**
* @tc.name  : RegisterAgentCard_001
* @tc.number: RegisterAgentCard_001
* @tc.desc  : Test RegisterAgentCard returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, RegisterAgentCard_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AgentCard card;
    int32_t result = client.RegisterAgentCard(card);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : RegisterAgentCard_002
* @tc.number: RegisterAgentCard_002
* @tc.desc  : Test RegisterAgentCard returns service error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, RegisterAgentCard_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retRegisterAgentCard = AAFwk::ERR_AGENT_CARD_DUPLICATE_REGISTER;

    AgentCard card;
    int32_t result = client.RegisterAgentCard(card);
    EXPECT_EQ(result, AAFwk::ERR_AGENT_CARD_DUPLICATE_REGISTER);
}

/**
* @tc.name  : RegisterAgentCard_003
* @tc.number: RegisterAgentCard_003
* @tc.desc  : Test RegisterAgentCard returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, RegisterAgentCard_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retRegisterAgentCard = ERR_OK;

    AgentCard card;
    int32_t result = client.RegisterAgentCard(card);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : DeleteAgentCard_001
* @tc.number: DeleteAgentCard_001
* @tc.desc  : Test DeleteAgentCard returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, DeleteAgentCard_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    int32_t result = client.DeleteAgentCard("bundle", "agentId");
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : DeleteAgentCard_002
* @tc.number: DeleteAgentCard_002
* @tc.desc  : Test DeleteAgentCard returns service error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, DeleteAgentCard_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDeleteAgentCard = AAFwk::ERR_INVALID_AGENT_CARD_ID;

    int32_t result = client.DeleteAgentCard("bundle", "agentId");
    EXPECT_EQ(result, AAFwk::ERR_INVALID_AGENT_CARD_ID);
}

/**
* @tc.name  : DeleteAgentCard_003
* @tc.number: DeleteAgentCard_003
* @tc.desc  : Test DeleteAgentCard returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, DeleteAgentCard_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDeleteAgentCard = ERR_OK;

    int32_t result = client.DeleteAgentCard("bundle", "agentId");
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldReturnAgentMgr_WhenAgentMgrIsAlreadyStarted
* @tc.number: GetAgentMgrProxy_001
* @tc.desc  : Test that GetAgentMgrProxy returns the existing agent manager when it is already started.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_001, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;

    auto result = client.GetAgentMgrProxy();
    EXPECT_EQ(result->AsObject(), mockAgentMgr->AsObject());
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldReturnNull_WhenLoadAgentMgrServiceFails
* @tc.number: GetAgentMgrProxy_002
* @tc.desc  : Test that GetAgentMgrProxy returns nullptr when loading the agent manager service fails.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    auto result = client.GetAgentMgrProxy();
    EXPECT_EQ(result, nullptr);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldReturnNull_WhenGetAgentMgrFailsAfterLoad
* @tc.number: GetAgentMgrProxy_003
* @tc.desc  : Test that GetAgentMgrProxy returns nullptr when getting the agent manager fails after loading the service.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_003, TestSize.Level1)
{
    MyFlag::nullSystemAbility = false;
    MyFlag::agentMgr = nullptr;

    auto result = AgentManagerClient::GetInstance().GetAgentMgrProxy();
    EXPECT_EQ(result, nullptr);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldReturnAgentMgr_WhenAgentMgrIsSuccessfullyLoaded
* @tc.number: GetAgentMgrProxy_004
* @tc.desc  : Test that GetAgentMgrProxy returns the agent manager when it is successfully loaded.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_004, TestSize.Level1)
{
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    MyFlag::agentMgr = mockAgentMgr;

    auto result = AgentManagerClient::GetInstance().GetAgentMgrProxy();
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->AsObject(), mockAgentMgr->AsObject());
}

/**
* @tc.name  : ClearProxyIfMatch_ShouldIgnore_WhenProxyIsNull
* @tc.number: ClearProxyIfMatch_001
* @tc.desc  : Verify that a death notification is ignored and nothing crashes when no proxy is cached.
*/
HWTEST_F(AgentManagerClientTest, ClearProxyIfMatch_001, TestSize.Level1)
{
    AgentManagerClient client;
    client.agentMgr_ = nullptr;
    auto deadRemote = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(deadRemote, nullptr);

    client.ClearProxyIfMatch(deadRemote);

    EXPECT_EQ(client.agentMgr_, nullptr);
}

/**
* @tc.name  : ClearProxyIfMatch_ShouldIgnore_WhenRemoteIsStale
* @tc.number: ClearProxyIfMatch_002
* @tc.desc  : Verify that a stale death notification (remote does not match the cached proxy) keeps the cached proxy.
*/
HWTEST_F(AgentManagerClientTest, ClearProxyIfMatch_002, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(mockAgentMgr, nullptr);
    client.agentMgr_ = mockAgentMgr;
    auto staleRemote = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(staleRemote, nullptr);

    client.ClearProxyIfMatch(staleRemote);

    EXPECT_NE(client.agentMgr_, nullptr);
    EXPECT_EQ(client.agentMgr_->AsObject(), mockAgentMgr->AsObject());
}

/**
* @tc.name  : ClearProxyIfMatch_ShouldClearCache_WhenRemoteMatchesCachedProxy
* @tc.number: ClearProxyIfMatch_003
* @tc.desc  : Verify that a genuine death notification clears the cached proxy.
*/
HWTEST_F(AgentManagerClientTest, ClearProxyIfMatch_003, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(mockAgentMgr, nullptr);
    client.agentMgr_ = mockAgentMgr;

    client.ClearProxyIfMatch(mockAgentMgr);

    EXPECT_EQ(client.agentMgr_, nullptr);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldInstallSelfHealingDeathNotification
* @tc.number: GetAgentMgrProxy_005
* @tc.desc  : Verify GetAgentMgrProxy registers a death recipient whose real callback chain clears
*            the cached proxy on service death (end-to-end: registration -> OnRemoteDied -> ClearProxyIfMatch),
*            and that a stale notification afterwards does not resurrect or clear anything.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_005, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    MyFlag::agentMgr = mockAgentMgr;

    auto proxy = instance.GetAgentMgrProxy();
    ASSERT_NE(proxy, nullptr);
    ASSERT_NE(mockAgentMgr->GetDeathRecipient(), nullptr);

    // Simulate the service death through the recipient installed by GetAgentMgrProxy: the real
    // no-capture lambda must route to ClearProxyIfMatch and clear the singleton cache.
    mockAgentMgr->GetDeathRecipient()->OnRemoteDied(mockAgentMgr);
    EXPECT_EQ(instance.GetAgentMgr(), nullptr);

    // A duplicated notification after the cache was already cleared must be a harmless no-op
    // (ClearProxyIfMatch takes the "already cleared" branch here).
    mockAgentMgr->GetDeathRecipient()->OnRemoteDied(mockAgentMgr);
    EXPECT_EQ(instance.GetAgentMgr(), nullptr);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldNotCacheProxy_WhenDeathRecipientRegistrationFails
* @tc.number: GetAgentMgrProxy_006
* @tc.desc  : A proxy whose AddDeathRecipient fails is already dead: it must not stay cached,
*            or the cache would have no recovery path (R10-01).
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_006, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    MyFlag::agentMgr = mockAgentMgr;
    mockAgentMgr->SetAddDeathRecipientResult(false);

    EXPECT_EQ(instance.GetAgentMgrProxy(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr(), nullptr);
}

/**
* @tc.name  : GetAgentMgrProxy_ShouldWork_WhenServiceIsInSameProcess
* @tc.number: GetAgentMgrProxy_007
* @tc.desc  : Same-process service returns a local stub: no death registration is attempted and
*            the proxy stays usable (regression: rollback once bricked the foundation process
*            with "AddDeathRecipient failed" -> null agentmgr -> 2099210).
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgrProxy_007, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    MyFlag::agentMgr = mockAgentMgr;
    mockAgentMgr->SetIsProxyObject(false);

    EXPECT_NE(instance.GetAgentMgrProxy(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr()->AsObject(), mockAgentMgr->AsObject());
    EXPECT_EQ(mockAgentMgr->GetDeathRecipientCount(), 0);
}

/**
* @tc.name  : OnLoadSystemAbilitySuccess_ShouldInstallProxyAndRegisterRecipient
* @tc.number: OnLoadSystemAbilitySuccess_004
* @tc.desc  : A load callback on an empty cache installs the proxy AND registers its death
*            recipient, so the proxy installed via this path can self-heal on service death.
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilitySuccess_004, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(mockAgentMgr, nullptr);

    instance.OnLoadSystemAbilitySuccess(mockAgentMgr);

    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr()->AsObject(), mockAgentMgr->AsObject());
    EXPECT_EQ(mockAgentMgr->GetDeathRecipientCount(), 1);
}

/**
* @tc.name  : OnLoadSystemAbilitySuccess_ShouldNotClobberLiveProxy_WhenCallbackIsStale
* @tc.number: OnLoadSystemAbilitySuccess_002
* @tc.desc  : A late or replayed callback for an older service instance must not overwrite a live
*            proxy that carries a registered death recipient (R2-01).
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilitySuccess_002, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    auto liveRemote = sptr<MockAgentManagerService>::MakeSptr();
    auto lateRemote = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(liveRemote, nullptr);
    ASSERT_NE(lateRemote, nullptr);
    instance.OnLoadSystemAbilitySuccess(liveRemote);
    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    ASSERT_EQ(instance.GetAgentMgr()->AsObject(), liveRemote->AsObject());

    instance.OnLoadSystemAbilitySuccess(lateRemote);

    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr()->AsObject(), liveRemote->AsObject());
    EXPECT_EQ(lateRemote->GetDeathRecipientCount(), 0);
}

/**
* @tc.name  : OnLoadSystemAbilitySuccess_ShouldReplaceCache_WhenCachedProxyHasNoRecipient
* @tc.number: OnLoadSystemAbilitySuccess_005
* @tc.desc  : A cached proxy without a registered recipient cannot be proven live: a freshly
*            reported remote replaces it (only registered proxies are stale-guard protected).
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilitySuccess_005, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    auto staleRemote = sptr<MockAgentManagerService>::MakeSptr();
    auto freshRemote = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(staleRemote, nullptr);
    ASSERT_NE(freshRemote, nullptr);
    staleRemote->SetIsProxyObject(false); // stub: cached without registration (legitimately)

    instance.OnLoadSystemAbilitySuccess(staleRemote);
    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    ASSERT_EQ(instance.GetAgentMgr()->AsObject(), staleRemote->AsObject());

    instance.OnLoadSystemAbilitySuccess(freshRemote);

    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr()->AsObject(), freshRemote->AsObject());
    EXPECT_EQ(freshRemote->GetDeathRecipientCount(), 1);
}

/**
* @tc.name  : OnLoadSystemAbilitySuccess_ShouldRegisterRecipientOnlyOnce_WhenCallbackIsRedelivered
* @tc.number: OnLoadSystemAbilitySuccess_003
* @tc.desc  : An idempotent re-delivery of the load callback for the same remote must not attach a
*            second death recipient (R2-03).
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilitySuccess_003, TestSize.Level1)
{
    AgentClientTestGuard guard;
    auto &instance = AgentManagerClient::GetInstance();
    instance.SetAgentMgr(nullptr);
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(mockAgentMgr, nullptr);

    instance.OnLoadSystemAbilitySuccess(mockAgentMgr);
    instance.OnLoadSystemAbilitySuccess(mockAgentMgr);

    EXPECT_EQ(mockAgentMgr->GetDeathRecipientCount(), 1);
    ASSERT_NE(instance.GetAgentMgr(), nullptr);
    EXPECT_EQ(instance.GetAgentMgr()->AsObject(), mockAgentMgr->AsObject());
}

/**
* @tc.name  : LoadAgentMgrService_ShouldReturnFalse_WhenSystemAbilityManagerIsNull
* @tc.number: LoadAgentMgrService_001
* @tc.desc  : Test that LoadAgentMgrService returns false when SystemAbilityManager is null
*/
HWTEST_F(AgentManagerClientTest, LoadAgentMgrService_001, TestSize.Level1)
{
    MyFlag::nullSystemAbility = true;

    EXPECT_FALSE(AgentManagerClient::GetInstance().LoadAgentMgrService());
}

/**
* @tc.name  : LoadAgentMgrService_ShouldReturnFalse_WhenGetSystemAbilityReturnsNull
* @tc.number: LoadAgentMgrService_002
* @tc.desc  : Test that LoadAgentMgrService returns false when GetSystemAbility returns nullptr
*/
HWTEST_F(AgentManagerClientTest, LoadAgentMgrService_002, TestSize.Level1)
{
    MyFlag::nullSystemAbility = false;
    MyFlag::agentMgr = nullptr;

    EXPECT_FALSE(AgentManagerClient::GetInstance().LoadAgentMgrService());
}

/**
* @tc.name  : LoadAgentMgrService_ShouldReturnTrue_WhenAllStepsSucceed
* @tc.number: LoadAgentMgrService_003
* @tc.desc  : Test that LoadAgentMgrService returns true when all steps succeed
*/
HWTEST_F(AgentManagerClientTest, LoadAgentMgrService_003, TestSize.Level1)
{
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    MyFlag::agentMgr = mockAgentMgr;

    EXPECT_TRUE(AgentManagerClient::GetInstance().LoadAgentMgrService());
}

/**
* @tc.name  : SetAgentMgr_ShouldSetAgentMgr_WhenValidRemoteObjectIsPassed
* @tc.number: SetAgentMgr_001
* @tc.desc  : Test that the agentMgr_ is set correctly when a valid remoteObject is passed.
*/
HWTEST_F(AgentManagerClientTest, SetAgentMgr_001, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    ASSERT_NE(mockAgentMgr, nullptr);

    client.SetAgentMgr(mockAgentMgr);

    EXPECT_NE(client.agentMgr_, nullptr);
}

/**
* @tc.name  : SetAgentMgr_ShouldSetAgentMgrToNull_WhenNullRemoteObjectIsPassed
* @tc.number: SetAgentMgr_002
* @tc.desc  : Test that the agentMgr_ is set to nullptr when a nullptr is passed.
*/
HWTEST_F(AgentManagerClientTest, SetAgentMgr_002, TestSize.Level1)
{
    AgentManagerClient client;

    client.SetAgentMgr(nullptr);

    EXPECT_EQ(client.agentMgr_, nullptr);
}

/**
* @tc.name  : GetAgentMgr_ShouldReturnAgentMgr_WhenCalled
* @tc.number: GetAgentMgr_001
* @tc.desc  : Test that GetAgentMgr returns the agentMgr_ object when called.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgr_001, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;

    // Act
    sptr<IAgentManager> actualAgentMgr = client.GetAgentMgr();

    // Assert
    EXPECT_EQ(mockAgentMgr->AsObject(), actualAgentMgr->AsObject());
}

/**
* @tc.name  : GetAgentMgr_ShouldReturnAgentMgr_WhenCalled
* @tc.number: GetAgentMgr_002
* @tc.desc  : Test that GetAgentMgr returns the agentMgr_ object when called.
*/
HWTEST_F(AgentManagerClientTest, GetAgentMgr_002, TestSize.Level1)
{
    AgentManagerClient client;

    // Act
    sptr<IAgentManager> actualAgentMgr = client.GetAgentMgr();

    // Assert
    EXPECT_EQ(actualAgentMgr, nullptr);
}

/**
* @tc.name  : SetAgentMgr_ShouldBeCalledWithRemoteObject_WhenOnLoadSystemAbilitySuccessIsCalled
* @tc.number: OnLoadSystemAbilitySuccess_001
* @tc.desc  : Verify that SetAgentMgr is called with the correct remoteObject
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilitySuccess_001, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();

    // Act
    client.OnLoadSystemAbilitySuccess(mockAgentMgr);

    ASSERT_NE(client.agentMgr_, nullptr);
    EXPECT_EQ(client.agentMgr_->AsObject(), mockAgentMgr->AsObject());
}

/**
* @tc.name  : SetAgentMgr_ShouldBeCalledWithRemoteObject_WhenOnLoadSystemAbilityFailIsCalled
* @tc.number: OnLoadSystemAbilityFail_001
* @tc.desc  : Verify that SetAgentMgr is called with the correct remoteObject
*/
HWTEST_F(AgentManagerClientTest, OnLoadSystemAbilityFail_001, TestSize.Level1)
{
    AgentManagerClient client;

    // Act
    client.OnLoadSystemAbilityFail();

    EXPECT_EQ(client.agentMgr_, nullptr);
}

/**
* @tc.name  : OnRemoteDied_001
* @tc.number: OnRemoteDied_001
* @tc.desc  : Test that the OnRemoteDied function calls the proxy callback when proxy_ is not nullptr.
*/
HWTEST_F(AgentManagerClientTest, OnRemoteDied_001, TestSize.Level1)
{
    // Mock the proxy callback
    bool proxyCalled = false;
    auto proxy = [&proxyCalled](const wptr<IRemoteObject> &) {
        proxyCalled = true;
    };
    
    // Arrange
    auto deathRecipient = sptr<AgentManagerClient::AgentManagerServiceDeathRecipient>::MakeSptr(proxy);
    wptr<IRemoteObject> remoteObject = nullptr;

    // Act
    deathRecipient->OnRemoteDied(remoteObject);

    // Assert
    EXPECT_TRUE(proxyCalled);
}

/**
* @tc.name  : OnRemoteDied_002
* @tc.number: OnRemoteDied_002
* @tc.desc  : Test that the OnRemoteDied function does not call the proxy callback when proxy_ is nullptr.
*/
HWTEST_F(AgentManagerClientTest, OnRemoteDied_002, TestSize.Level1)
{
    // Mock the proxy callback
    bool proxyCalled = false;
    auto proxy = [&proxyCalled](const wptr<IRemoteObject> &) {
        proxyCalled = true;
    };

    // Arrange
    auto deathRecipient = sptr<AgentManagerClient::AgentManagerServiceDeathRecipient>::MakeSptr(proxy);
    wptr<IRemoteObject> remoteObject = nullptr;

    // Act
    deathRecipient->proxy_ = nullptr;
    deathRecipient->OnRemoteDied(remoteObject);

    // Assert
    EXPECT_FALSE(proxyCalled);
}

namespace {
class MockAbilityConnection : public IRemoteStub<AAFwk::IAbilityConnection> {
public:
    MockAbilityConnection() = default;
    ~MockAbilityConnection() override = default;

    int OnRemoteRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        return 0;
    }

    void OnAbilityConnectDone(
        const AppExecFwk::ElementName &element,
        const sptr<IRemoteObject> &remoteObject,
        int32_t resultCode) override
    {}

    void OnAbilityDisconnectDone(const AppExecFwk::ElementName &element, int32_t resultCode) override
    {}
};
}

/**
* @tc.name  : ConnectAgentExtensionAbility_001
* @tc.number: ConnectAgentExtensionAbility_001
* @tc.desc  : Test ConnectAgentExtensionAbility returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbility_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectAgentExtensionAbility(want, connection);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : ConnectAgentExtensionAbility_002
* @tc.number: ConnectAgentExtensionAbility_002
* @tc.desc  : Test ConnectAgentExtensionAbility returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbility_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectAgentExtensionAbility = -1;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectAgentExtensionAbility(want, connection);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : ConnectAgentExtensionAbility_003
* @tc.number: ConnectAgentExtensionAbility_003
* @tc.desc  : Test ConnectAgentExtensionAbility returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbility_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectAgentExtensionAbility = ERR_OK;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectAgentExtensionAbility(want, connection);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : DisconnectAgentExtensionAbility_001
* @tc.number: DisconnectAgentExtensionAbility_001
* @tc.desc  : Test DisconnectAgentExtensionAbility returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbility_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectAgentExtensionAbility(connection);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : DisconnectAgentExtensionAbility_002
* @tc.number: DisconnectAgentExtensionAbility_002
* @tc.desc  : Test DisconnectAgentExtensionAbility returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbility_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectAgentExtensionAbility = -1;

    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectAgentExtensionAbility(connection);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : DisconnectAgentExtensionAbility_003
* @tc.number: DisconnectAgentExtensionAbility_003
* @tc.desc  : Test DisconnectAgentExtensionAbility returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbility_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectAgentExtensionAbility = ERR_OK;

    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectAgentExtensionAbility(connection);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : GetAgentCardTypeForConnect_001
* @tc.number: GetAgentCardTypeForConnect_001
* @tc.desc  : Test GetAgentCardTypeForConnect returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardTypeForConnect_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AAFwk::Want want;
    int32_t cardType = static_cast<int32_t>(AgentCardType::APP);
    int32_t result = client.GetAgentCardTypeForConnect(want, cardType);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
    EXPECT_EQ(cardType, static_cast<int32_t>(AgentCardType::APP));
}

/**
* @tc.name  : GetAgentCardTypeForConnect_002
* @tc.number: GetAgentCardTypeForConnect_002
* @tc.desc  : Test GetAgentCardTypeForConnect returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardTypeForConnect_002, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardTypeForConnect = ERR_INVALID_VALUE;

    AAFwk::Want want;
    int32_t cardType = static_cast<int32_t>(AgentCardType::APP);
    int32_t result = client.GetAgentCardTypeForConnect(want, cardType);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
    EXPECT_FALSE(MyFlag::lastGetAgentCardTypeWant.HasParameter(AGENT_VERIFICATION_NONCE_KEY));
    EXPECT_FALSE(want.HasParameter(AGENT_VERIFICATION_NONCE_KEY));
}

/**
* @tc.name  : GetAgentCardTypeForConnect_003
* @tc.number: GetAgentCardTypeForConnect_003
* @tc.desc  : Test GetAgentCardTypeForConnect forwards want and returns resolved card type
*/
HWTEST_F(AgentManagerClientTest, GetAgentCardTypeForConnect_003, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retGetAgentCardTypeForConnect = ERR_OK;
    MyFlag::resolvedAgentCardType = static_cast<int32_t>(AgentCardType::LOW_CODE);

    AAFwk::Want want;
    want.SetParam("card.type.test", std::string("lowCode"));
    int32_t cardType = static_cast<int32_t>(AgentCardType::APP);
    int32_t result = client.GetAgentCardTypeForConnect(want, cardType);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(cardType, static_cast<int32_t>(AgentCardType::LOW_CODE));
    EXPECT_EQ(MyFlag::lastGetAgentCardTypeWant.GetStringParam("card.type.test"), "lowCode");
    EXPECT_FALSE(MyFlag::lastGetAgentCardTypeWant.HasParameter(AGENT_VERIFICATION_NONCE_KEY));
    auto nonceParam = want.GetParams().GetParam(AGENT_VERIFICATION_NONCE_KEY);
    auto nonceValue = AAFwk::ILong::Query(nonceParam);
    ASSERT_NE(nonceValue, nullptr);
    EXPECT_EQ(AAFwk::Long::Unbox64(nonceValue), MyFlag::resolvedPreflightNonce);
}

/**
* @tc.name  : VerifyAgentConnectRequest_001
* @tc.number: VerifyAgentConnectRequest_001
* @tc.desc  : Test VerifyAgentConnectRequest returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, VerifyAgentConnectRequest_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    std::string callerIdentity = "origin";
    int32_t result = client.VerifyAgentConnectRequest(want, connection, callerIdentity);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
    EXPECT_EQ(callerIdentity, "origin");
}

/**
* @tc.name  : VerifyAgentConnectRequest_002
* @tc.number: VerifyAgentConnectRequest_002
* @tc.desc  : Test VerifyAgentConnectRequest forwards want and connection and returns caller identity
*/
HWTEST_F(AgentManagerClientTest, VerifyAgentConnectRequest_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retVerifyAgentConnectRequest = ERR_OK;
    MyFlag::verifyCallerIdentity = "caller.identity";

    AAFwk::Want want;
    want.SetParam("verify.test.key", std::string("connect"));
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    std::string callerIdentity;
    int32_t result = client.VerifyAgentConnectRequest(want, connection, callerIdentity);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(callerIdentity, "caller.identity");
    EXPECT_EQ(MyFlag::lastVerifyAgentConnectWant.GetStringParam("verify.test.key"), "connect");
    EXPECT_EQ(MyFlag::lastVerifyAgentConnectConnection.GetRefPtr(), connection.GetRefPtr());
}

/**
* @tc.name  : VerifyAgentConnectRequest_003
* @tc.number: VerifyAgentConnectRequest_003
* @tc.desc  : Test VerifyAgentConnectRequest returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, VerifyAgentConnectRequest_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retVerifyAgentConnectRequest = ERR_INVALID_VALUE;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    std::string callerIdentity;
    int32_t result = client.VerifyAgentConnectRequest(want, connection, callerIdentity);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
}

/**
* @tc.name  : VerifyAgentDisconnectRequests_001
* @tc.number: VerifyAgentDisconnectRequests_001
* @tc.desc  : Test VerifyAgentDisconnectRequests returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, VerifyAgentDisconnectRequests_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    std::vector<AAFwk::Want> wants;
    wants.emplace_back();
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    std::string callerIdentity = "origin";
    int32_t result = client.VerifyAgentDisconnectRequests(wants, connection, callerIdentity);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
    EXPECT_EQ(callerIdentity, "origin");
}

/**
* @tc.name  : VerifyAgentDisconnectRequests_002
* @tc.number: VerifyAgentDisconnectRequests_002
* @tc.desc  : Test VerifyAgentDisconnectRequests forwards all wants and returns caller identity
*/
HWTEST_F(AgentManagerClientTest, VerifyAgentDisconnectRequests_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retVerifyAgentDisconnectRequests = ERR_OK;
    MyFlag::verifyCallerIdentity = "caller.identity";

    AAFwk::Want firstWant;
    firstWant.SetParam("verify.test.key", std::string("first"));
    AAFwk::Want secondWant;
    secondWant.SetParam("verify.test.key", std::string("second"));
    std::vector<AAFwk::Want> wants = { firstWant, secondWant };
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    std::string callerIdentity;
    int32_t result = client.VerifyAgentDisconnectRequests(wants, connection, callerIdentity);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(callerIdentity, "caller.identity");
    ASSERT_EQ(MyFlag::lastVerifyAgentDisconnectWants.size(), 2);
    EXPECT_EQ(MyFlag::lastVerifyAgentDisconnectWants[0].GetStringParam("verify.test.key"), "first");
    EXPECT_EQ(MyFlag::lastVerifyAgentDisconnectWants[1].GetStringParam("verify.test.key"), "second");
    EXPECT_EQ(MyFlag::lastVerifyAgentDisconnectConnection.GetRefPtr(), connection.GetRefPtr());
}

/**
* @tc.name  : ConnectServiceExtensionAbility_001
* @tc.number: ConnectServiceExtensionAbility_001
* @tc.desc  : Test ConnectServiceExtensionAbility returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, ConnectServiceExtensionAbility_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AAFwk::Want want;
    sptr<IRemoteObject> callerToken = new IPCObjectStub(u"caller.token");
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectServiceExtensionAbility(callerToken, want, connection);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : ConnectServiceExtensionAbility_002
* @tc.number: ConnectServiceExtensionAbility_002
* @tc.desc  : Test ConnectServiceExtensionAbility returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, ConnectServiceExtensionAbility_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectServiceExtensionAbility = -1;

    AAFwk::Want want;
    sptr<IRemoteObject> callerToken = new IPCObjectStub(u"caller.token");
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectServiceExtensionAbility(callerToken, want, connection);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : ConnectServiceExtensionAbility_003
* @tc.number: ConnectServiceExtensionAbility_003
* @tc.desc  : Test ConnectServiceExtensionAbility returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, ConnectServiceExtensionAbility_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectServiceExtensionAbility = ERR_OK;

    AAFwk::Want want;
    sptr<IRemoteObject> callerToken = new IPCObjectStub(u"caller.token");
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.ConnectServiceExtensionAbility(callerToken, want, connection);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : DisconnectServiceExtensionAbility_001
* @tc.number: DisconnectServiceExtensionAbility_001
* @tc.desc  : Test DisconnectServiceExtensionAbility returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, DisconnectServiceExtensionAbility_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    auto callerToken = sptr<IRemoteObject>(new IPCObjectStub(u"caller.token"));
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectServiceExtensionAbility(callerToken, connection);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : DisconnectServiceExtensionAbility_002
* @tc.number: DisconnectServiceExtensionAbility_002
* @tc.desc  : Test DisconnectServiceExtensionAbility returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, DisconnectServiceExtensionAbility_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectServiceExtensionAbility = -1;

    auto callerToken = sptr<IRemoteObject>(new IPCObjectStub(u"caller.token"));
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectServiceExtensionAbility(callerToken, connection);
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : DisconnectServiceExtensionAbility_003
* @tc.number: DisconnectServiceExtensionAbility_003
* @tc.desc  : Test DisconnectServiceExtensionAbility returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, DisconnectServiceExtensionAbility_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectServiceExtensionAbility = ERR_OK;

    auto callerToken = sptr<IRemoteObject>(new IPCObjectStub(u"caller.token"));
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.DisconnectServiceExtensionAbility(callerToken, connection);
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : NotifyLowCodeAgentComplete_001
* @tc.number: NotifyLowCodeAgentComplete_001
* @tc.desc  : Test NotifyLowCodeAgentComplete returns ERR_NULL_AGENT_MGR_PROXY when proxy is null
*/
HWTEST_F(AgentManagerClientTest, NotifyLowCodeAgentComplete_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    int32_t result = client.NotifyLowCodeAgentComplete("agentA");
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : NotifyLowCodeAgentComplete_002
* @tc.number: NotifyLowCodeAgentComplete_002
* @tc.desc  : Test NotifyLowCodeAgentComplete returns error when agent mgr call fails
*/
HWTEST_F(AgentManagerClientTest, NotifyLowCodeAgentComplete_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retNotifyLowCodeAgentComplete = -1;

    int32_t result = client.NotifyLowCodeAgentComplete("agentA");
    EXPECT_EQ(result, -1);
}

/**
* @tc.name  : NotifyLowCodeAgentComplete_003
* @tc.number: NotifyLowCodeAgentComplete_003
* @tc.desc  : Test NotifyLowCodeAgentComplete returns ERR_OK when all operations succeed
*/
HWTEST_F(AgentManagerClientTest, NotifyLowCodeAgentComplete_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retNotifyLowCodeAgentComplete = ERR_OK;

    int32_t result = client.NotifyLowCodeAgentComplete("agentA");
    EXPECT_EQ(result, ERR_OK);
}

/**
* @tc.name  : ConnectAgentExtensionAbilityForCli_ShouldReturnError_WhenProxyIsNull
* @tc.number: ConnectAgentExtensionAbilityForCli_001
* @tc.desc  : ForCli connect returns ERR_NULL_AGENT_MGR_PROXY when the service proxy is null.
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbilityForCli_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;
    AAFwk::Want want;
    auto result = client.ConnectAgentExtensionAbilityForCli(want, nullptr, "callerA");
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : ConnectAgentExtensionAbilityForCli_ShouldReturnOk_AndForwardArgs_WhenProxyValid
* @tc.number: ConnectAgentExtensionAbilityForCli_002
* @tc.desc  : ForCli connect returns ERR_OK and forwards callerIdentity/connection to the service proxy.
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbilityForCli_002, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectAgentExtensionAbilityForCli = ERR_OK;
    AAFwk::Want want;
    auto result = client.ConnectAgentExtensionAbilityForCli(want, nullptr, "callerA");
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(MyFlag::lastForCliCallerIdentity, "callerA");
    EXPECT_EQ(MyFlag::lastForCliConnection, nullptr);
}

/**
* @tc.name  : ConnectAgentExtensionAbilityForCli_ShouldReturnServiceError_OnDelegateFailure
* @tc.number: ConnectAgentExtensionAbilityForCli_003
* @tc.desc  : ForCli connect returns the service error code (pass-through) when the service rejects.
*/
HWTEST_F(AgentManagerClientTest, ConnectAgentExtensionAbilityForCli_003, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retConnectAgentExtensionAbilityForCli = 201;  // ERR_PERMISSION_DENIED
    AAFwk::Want want;
    auto result = client.ConnectAgentExtensionAbilityForCli(want, nullptr, "callerA");
    EXPECT_EQ(result, 201);
}

/**
* @tc.name  : DisconnectAgentExtensionAbilityForCli_ShouldReturnError_WhenProxyIsNull
* @tc.number: DisconnectAgentExtensionAbilityForCli_001
* @tc.desc  : ForCli disconnect returns ERR_NULL_AGENT_MGR_PROXY when the service proxy is null.
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbilityForCli_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;
    auto result = client.DisconnectAgentExtensionAbilityForCli(nullptr, "callerA");
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : DisconnectAgentExtensionAbilityForCli_ShouldReturnOk_AndForwardArgs_WhenProxyValid
* @tc.number: DisconnectAgentExtensionAbilityForCli_002
* @tc.desc  : ForCli disconnect returns ERR_OK and forwards callerIdentity/connection to the service proxy.
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbilityForCli_002, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectAgentExtensionAbilityForCli = ERR_OK;
    auto result = client.DisconnectAgentExtensionAbilityForCli(nullptr, "callerA");
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(MyFlag::lastForCliCallerIdentity, "callerA");
    EXPECT_EQ(MyFlag::lastForCliConnection, nullptr);
}

/**
* @tc.name  : DisconnectAgentExtensionAbilityForCli_ShouldReturnServiceError_OnDelegateFailure
* @tc.number: DisconnectAgentExtensionAbilityForCli_003
* @tc.desc  : ForCli disconnect returns the service error code (pass-through) when the service rejects.
*/
HWTEST_F(AgentManagerClientTest, DisconnectAgentExtensionAbilityForCli_003, TestSize.Level1)
{
    AgentManagerClient client;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retDisconnectAgentExtensionAbilityForCli = 201;
    auto result = client.DisconnectAgentExtensionAbilityForCli(nullptr, "callerA");
    EXPECT_EQ(result, 201);
}

/**
* @tc.name  : AttributeTaskForA2AReusedConnectionRecord_ShouldReturnError_WhenProxyIsNull
* @tc.number: AttributeTaskForA2AReusedConnectionRecord_001
* @tc.desc  : AttributeTaskForA2AReusedConnectionRecord returns ERR_NULL_AGENT_MGR_PROXY when the
*             agent manager proxy is null.
*/
HWTEST_F(AgentManagerClientTest, AttributeTaskForA2AReusedConnectionRecord_001, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = true;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.AttributeTaskForA2AReusedConnectionRecord(want, connection);
    EXPECT_EQ(result, ERR_NULL_AGENT_MGR_PROXY);
}

/**
* @tc.name  : AttributeTaskForA2AReusedConnectionRecord_ShouldReturnServiceError_OnDelegateFailure
* @tc.number: AttributeTaskForA2AReusedConnectionRecord_002
* @tc.desc  : AttributeTaskForA2AReusedConnectionRecord returns the service error code (pass-through)
*             when the oneway send fails.
*/
HWTEST_F(AgentManagerClientTest, AttributeTaskForA2AReusedConnectionRecord_002, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retAttributeTaskForA2AReusedConnectionRecord = ERR_INVALID_VALUE;

    AAFwk::Want want;
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.AttributeTaskForA2AReusedConnectionRecord(want, connection);
    EXPECT_EQ(result, ERR_INVALID_VALUE);
}

/**
* @tc.name  : AttributeTaskForA2AReusedConnectionRecord_ShouldReturnOk_AndForwardArgs_WhenProxyValid
* @tc.number: AttributeTaskForA2AReusedConnectionRecord_003
* @tc.desc  : AttributeTaskForA2AReusedConnectionRecord returns ERR_OK and forwards the want and
*             connection to the service proxy.
*/
HWTEST_F(AgentManagerClientTest, AttributeTaskForA2AReusedConnectionRecord_003, TestSize.Level1)
{
    AgentManagerClient client;
    MyFlag::nullSystemAbility = false;
    auto mockAgentMgr = sptr<MockAgentManagerService>::MakeSptr();
    client.agentMgr_ = mockAgentMgr;
    MyFlag::retAttributeTaskForA2AReusedConnectionRecord = ERR_OK;

    AAFwk::Want want;
    want.SetParam("attribute.task.key", std::string("taskId-100"));
    sptr<MockAbilityConnection> connection = new MockAbilityConnection();
    int32_t result = client.AttributeTaskForA2AReusedConnectionRecord(want, connection);
    EXPECT_EQ(result, ERR_OK);
    EXPECT_EQ(MyFlag::lastAttributeTaskWant.GetStringParam("attribute.task.key"), "taskId-100");
    EXPECT_EQ(MyFlag::lastAttributeTaskConnection.GetRefPtr(), connection.GetRefPtr());
}
} // namespace AgentRuntime
} // namespace OHOS
