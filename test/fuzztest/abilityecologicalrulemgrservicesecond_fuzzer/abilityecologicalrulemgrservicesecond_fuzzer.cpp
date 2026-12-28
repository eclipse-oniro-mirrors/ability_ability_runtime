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

#include "abilityecologicalrulemgrservicesecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "ability_ecological_rule_mgr_service.h"
#undef private

#include "ability_fuzz_util.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;
using namespace OHOS::EcologicalRuleMgrService;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

class FuzzRemoteObject : public IRemoteObject {
public:
    explicit FuzzRemoteObject(int32_t sendRequestRet)
        : IRemoteObject {u"FuzzRemoteObject"}, sendRequestRet_(sendRequestRet)
    {
    }

    ~FuzzRemoteObject() = default;

    int32_t GetObjectRefCount()
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option)
    {
        return sendRequestRet_;
    }

    bool IsProxyObject() const
    {
        return true;
    }

    bool CheckObjectLegality() const
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient)
    {
        return true;
    }

    bool AddRefreshRecipient(const sptr<RefreshRecipient> &recipient)
    {
        return true;
    }

    bool RemoveRefreshRecipient(const sptr<RefreshRecipient> &recipient)
    {
        return true;
    }

    sptr<IRemoteBroker> AsInterface()
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args)
    {
        return 0;
    }

private:
    int32_t sendRequestRet_ = 0;
};
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);

    // Static singleton client (uncovered by the first fuzzer, which constructs its own instance).
    sptr<AbilityEcologicalRuleMgrServiceClient> client =
        AbilityEcologicalRuleMgrServiceClient::GetInstance();
    if (client == nullptr) {
        return false;
    }

    // Death recipient OnRemoteDied path (indirectly clears the static proxy).
    auto deathRecipient = sptr<IRemoteObject::DeathRecipient>(
        new AbilityEcologicalRuleMgrServiceDeathRecipient());
    sptr<IRemoteObject> remoteObj = new FuzzRemoteObject(fdp.ConsumeIntegral<int32_t>());
    deathRecipient->OnRemoteDied(remoteObj);

    // Proxy construction + RPC methods against a concrete remote object.
    sptr<IRemoteObject> proxyRemote = new FuzzRemoteObject(fdp.ConsumeIntegral<int32_t>());
    sptr<AbilityEcologicalRuleMgrServiceProxy> proxy =
        new AbilityEcologicalRuleMgrServiceProxy(proxyRemote);

    Want want;
    AbilityCallerInfo callerInfo;
    std::vector<AbilityInfo> abilityInfos;
    AbilityInfo info;
    AbilityFuzzUtil::GetRandomAbilityInfo(fdp, info);
    abilityInfos.emplace_back(info);

    proxy->EvaluateResolveInfos(want, callerInfo, fdp.ConsumeIntegral<int32_t>(), abilityInfos);

    AbilityExperienceRule rule;
    AbilityFuzzUtil::GetRandomAbilityExperienceRule(fdp, rule);
    proxy->QueryStartExperience(want, callerInfo, rule);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}