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

#ifndef MOCK_AGENT_RUNTIME_MY_FLAG_H
#define MOCK_AGENT_RUNTIME_MY_FLAG_H

#include <cstdint>
#include <string>
#include <vector>

#include "agent_card.h"
#include "iability_connection.h"
#include "iremote_object.h"
#include "want.h"

namespace OHOS {
namespace AgentRuntime {
class MyFlag {
public:
    static int retGetAllAgentCards;
    static int retGetAgentCardsByBundleName;
    static int retGetAgentCardByAgentId;
    static int retGetCallerAgentCardByAgentId;
    static int retRegisterAgentCard;
    static int retUpdateAgentCard;
    static int retDeleteAgentCard;
    static int retToAgentCardVec;
    static int retConnectAgentExtensionAbility;
    static int retDisconnectAgentExtensionAbility;
    static int retGetAgentCardTypeForConnect;
    static int retConnectServiceExtensionAbility;
    static int retDisconnectServiceExtensionAbility;
    static int retNotifyLowCodeAgentComplete;
    static int retVerifyAgentConnectRequest;
    static int retVerifyAgentDisconnectRequests;
    static int retConnectAgentExtensionAbilityForCli;
    static int retDisconnectAgentExtensionAbilityForCli;
    static int retAttributeTaskForA2AReusedConnectionRecord;
    static AAFwk::Want lastForCliConnectWant;
    static sptr<AAFwk::IAbilityConnection> lastForCliConnection;
    static std::string lastForCliCallerIdentity;
    static AAFwk::Want lastAttributeTaskWant;
    static sptr<AAFwk::IAbilityConnection> lastAttributeTaskConnection;
    static std::vector<AgentCard> convertedCards;
    static AgentCard lastRegisterCard;
    static AgentCard lastUpdateCard;
    static AAFwk::Want lastVerifyAgentConnectWant;
    static std::vector<AAFwk::Want> lastVerifyAgentDisconnectWants;
    static AAFwk::Want lastGetAgentCardTypeWant;
    static sptr<AAFwk::IAbilityConnection> lastVerifyAgentConnectConnection;
    static sptr<AAFwk::IAbilityConnection> lastVerifyAgentDisconnectConnection;
    static std::string verifyCallerIdentity;
    static int resolvedAgentCardType;
    static int64_t resolvedPreflightNonce;
    static bool nullSystemAbility;
    static sptr<IRemoteObject> agentMgr;
};
}  // namespace AgentRuntime
}  // namespace OHOS
#endif // MOCK_AGENT_RUNTIME_MY_FLAG_H
