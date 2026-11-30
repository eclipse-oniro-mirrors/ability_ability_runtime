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

#include "mock_agent_manager_service.h"

#include "agent_extension_connection_constants.h"
#include "long_wrapper.h"
#include "mock_my_flag.h"

namespace OHOS {
namespace AgentRuntime {
int MyFlag::retGetAllAgentCards = 0;
int MyFlag::retGetAgentCardsByBundleName = 0;
int MyFlag::retGetAgentCardByAgentId = 0;
int MyFlag::retGetCallerAgentCardByAgentId = 0;
int MyFlag::retRegisterAgentCard = 0;
int MyFlag::retUpdateAgentCard = 0;
int MyFlag::retDeleteAgentCard = 0;
int MyFlag::retConnectAgentExtensionAbility = 0;
int MyFlag::retDisconnectAgentExtensionAbility = 0;
int MyFlag::retGetAgentCardTypeForConnect = 0;
int MyFlag::retConnectServiceExtensionAbility = 0;
int MyFlag::retDisconnectServiceExtensionAbility = 0;
int MyFlag::retNotifyLowCodeAgentComplete = 0;
int MyFlag::retVerifyAgentConnectRequest = 0;
int MyFlag::retVerifyAgentDisconnectRequests = 0;
int MyFlag::retConnectAgentExtensionAbilityForCli = 0;
int MyFlag::retDisconnectAgentExtensionAbilityForCli = 0;
int MyFlag::retAttributeTaskForA2AReusedConnectionRecord = 0;
AgentCard MyFlag::lastRegisterCard;
AgentCard MyFlag::lastUpdateCard;
AAFwk::Want MyFlag::lastVerifyAgentConnectWant;
std::vector<AAFwk::Want> MyFlag::lastVerifyAgentDisconnectWants;
AAFwk::Want MyFlag::lastGetAgentCardTypeWant;
sptr<AAFwk::IAbilityConnection> MyFlag::lastVerifyAgentConnectConnection = nullptr;
sptr<AAFwk::IAbilityConnection> MyFlag::lastVerifyAgentDisconnectConnection = nullptr;
std::string MyFlag::verifyCallerIdentity;
AAFwk::Want MyFlag::lastForCliConnectWant;
sptr<AAFwk::IAbilityConnection> MyFlag::lastForCliConnection = nullptr;
std::string MyFlag::lastForCliCallerIdentity;
AAFwk::Want MyFlag::lastAttributeTaskWant;
sptr<AAFwk::IAbilityConnection> MyFlag::lastAttributeTaskConnection = nullptr;
int MyFlag::resolvedAgentCardType = 0;
int64_t MyFlag::resolvedPreflightNonce = 0;

MockAgentManagerService::MockAgentManagerService()
{}

MockAgentManagerService::~MockAgentManagerService()
{}

int32_t MockAgentManagerService::GetAllAgentCards(AgentCardsRawData &rawData)
{
    return MyFlag::retGetAllAgentCards;
}

int32_t MockAgentManagerService::GetAgentCardsByBundleName(const std::string &bundleName, AgentCardsRawData &rawData)
{
    return MyFlag::retGetAgentCardsByBundleName;
}

int32_t MockAgentManagerService::GetAgentCardByAgentId(const std::string &bundleName, const std::string &agentId,
    AgentCard &card)
{
    return MyFlag::retGetAgentCardByAgentId;
}

int32_t MockAgentManagerService::GetCallerAgentCardByAgentId(const std::string &agentId, AgentCard &card)
{
    return MyFlag::retGetCallerAgentCardByAgentId;
}

int32_t MockAgentManagerService::RegisterAgentCard(const AgentCard &card)
{
    MyFlag::lastRegisterCard = card;
    return MyFlag::retRegisterAgentCard;
}

int32_t MockAgentManagerService::UpdateAgentCard(const AgentCard &card)
{
    MyFlag::lastUpdateCard = card;
    return MyFlag::retUpdateAgentCard;
}

int32_t MockAgentManagerService::DeleteAgentCard(const std::string &bundleName, const std::string &agentId)
{
    return MyFlag::retDeleteAgentCard;
}

int32_t MockAgentManagerService::ConnectAgentExtensionAbility(const AAFwk::Want &want,
    const sptr<AAFwk::IAbilityConnection> &connection)
{
    return MyFlag::retConnectAgentExtensionAbility;
}

int32_t MockAgentManagerService::DisconnectAgentExtensionAbility(const sptr<AAFwk::IAbilityConnection> &connection)
{
    return MyFlag::retDisconnectAgentExtensionAbility;
}

int32_t MockAgentManagerService::GetAgentCardTypeForConnect(AAFwk::Want &want, int32_t &cardType)
{
    MyFlag::lastGetAgentCardTypeWant = want;
    cardType = MyFlag::resolvedAgentCardType;
    if (MyFlag::retGetAgentCardTypeForConnect == ERR_OK && MyFlag::resolvedPreflightNonce > 0) {
        AAFwk::WantParams params = want.GetParams();
        params.SetParam(AGENT_VERIFICATION_NONCE_KEY, AAFwk::Long::Box64(MyFlag::resolvedPreflightNonce));
        want.SetParams(params);
    }
    return MyFlag::retGetAgentCardTypeForConnect;
}

int32_t MockAgentManagerService::ConnectServiceExtensionAbility(const sptr<IRemoteObject> &callerToken,
    const AAFwk::Want &want, const sptr<AAFwk::IAbilityConnection> &connection)
{
    return MyFlag::retConnectServiceExtensionAbility;
}

int32_t MockAgentManagerService::DisconnectServiceExtensionAbility(const sptr<IRemoteObject> &,
    const sptr<AAFwk::IAbilityConnection> &)
{
    return MyFlag::retDisconnectServiceExtensionAbility;
}

int32_t MockAgentManagerService::NotifyLowCodeAgentComplete(const std::string &agentId)
{
    return MyFlag::retNotifyLowCodeAgentComplete;
}

int32_t MockAgentManagerService::VerifyAgentConnectRequest(const AAFwk::Want &want,
    const sptr<AAFwk::IAbilityConnection> &connection, std::string &callerIdentity)
{
    MyFlag::lastVerifyAgentConnectWant = want;
    MyFlag::lastVerifyAgentConnectConnection = connection;
    callerIdentity = MyFlag::verifyCallerIdentity;
    return MyFlag::retVerifyAgentConnectRequest;
}

int32_t MockAgentManagerService::VerifyAgentDisconnectRequests(const std::vector<AAFwk::Want> &wants,
    const sptr<AAFwk::IAbilityConnection> &connection, std::string &callerIdentity)
{
    MyFlag::lastVerifyAgentDisconnectWants = wants;
    MyFlag::lastVerifyAgentDisconnectConnection = connection;
    callerIdentity = MyFlag::verifyCallerIdentity;
    return MyFlag::retVerifyAgentDisconnectRequests;
}

int32_t MockAgentManagerService::ConnectAgentExtensionAbilityForCli(const AAFwk::Want &want,
    const sptr<AAFwk::IAbilityConnection> &connection, const std::string &callerIdentity)
{
    MyFlag::lastForCliConnectWant = want;
    MyFlag::lastForCliConnection = connection;
    MyFlag::lastForCliCallerIdentity = callerIdentity;
    return MyFlag::retConnectAgentExtensionAbilityForCli;
}

int32_t MockAgentManagerService::DisconnectAgentExtensionAbilityForCli(
    const sptr<AAFwk::IAbilityConnection> &connection, const std::string &callerIdentity)
{
    MyFlag::lastForCliConnection = connection;
    MyFlag::lastForCliCallerIdentity = callerIdentity;
    return MyFlag::retDisconnectAgentExtensionAbilityForCli;
}

int32_t MockAgentManagerService::AttributeTaskForA2AReusedConnectionRecord(const AAFwk::Want &want,
    const sptr<AAFwk::IAbilityConnection> &connection)
{
    MyFlag::lastAttributeTaskWant = want;
    MyFlag::lastAttributeTaskConnection = connection;
    return MyFlag::retAttributeTaskForA2AReusedConnectionRecord;
}
}  // namespace AgentRuntime
}  // namespace OHOS
