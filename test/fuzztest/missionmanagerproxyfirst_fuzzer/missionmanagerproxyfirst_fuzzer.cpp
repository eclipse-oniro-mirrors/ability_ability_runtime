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

#include "missionmanagerproxyfirst_fuzzer.h"
#include "fuzz_util.h"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "mission_info.h"
#include "mission_manager_proxy.h"
#include "mission_snapshot.h"
#include "start_options.h"
#include "want.h"

using namespace OHOS::AAFwk;
using namespace OHOS;

namespace OHOS {
namespace {
// Concrete IRemoteObject mock so that MissionManagerProxy::SendRequest does not bail
// out early on a null remote (the reference fuzzer uses nullptr and only covers the
// early-return branch).
class MissionManagerProxyRemoteFuzz : public IRemoteObject {
public:
    explicit MissionManagerProxyRemoteFuzz(int32_t sendRequestRet)
        : IRemoteObject {u"MissionManagerProxyRemoteFuzz"}, sendRequestRet_(sendRequestRet)
    {
    }

    ~MissionManagerProxyRemoteFuzz()
    {
    }

    int32_t GetObjectRefCount()
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel& data, MessageParcel& reply, MessageOption& option)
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

    bool AddDeathRecipient(const sptr<DeathRecipient>& recipient)
    {
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient>& recipient)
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

    int Dump(int fd, const std::vector<std::u16string>& args)
    {
        return 0;
    }

private:
    int32_t sendRequestRet_ = 0;
};

struct MissionProxyFuzzParams {
    std::string deviceId;
    std::string bundleName;
    std::string moduleName;
    std::string abilityName;
    std::string startTime;
    int32_t missionId = 0;
    int32_t numMax = 0;
    int32_t topMissionId = 0;
    bool fixConflict = false;
    bool isLowResolution = false;
    int64_t tag = 0;
    ContinueState continueState = ContinueState::CONTINUESTATE_UNKNOWN;
};

MissionProxyFuzzParams ConsumeMissionProxyParams(FuzzedDataProvider &fdp)
{
    MissionProxyFuzzParams p;
    p.deviceId = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    p.bundleName = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    p.moduleName = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    p.abilityName = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    p.startTime = fdp.ConsumeRandomLengthString(OHOS::FuzzUtil::STRING_MAX_LENGTH);
    p.missionId = fdp.ConsumeIntegral<int32_t>();
    p.numMax = fdp.ConsumeIntegral<int32_t>();
    p.topMissionId = fdp.ConsumeIntegral<int32_t>();
    p.fixConflict = fdp.ConsumeBool();
    p.isLowResolution = fdp.ConsumeBool();
    p.tag = fdp.ConsumeIntegral<int64_t>();
    uint8_t continueStateRaw = fdp.ConsumeIntegral<uint8_t>() % static_cast<uint8_t>(CONTINUESTATE_MAX);
    p.continueState = static_cast<ContinueState>(continueStateRaw);
    return p;
}

void RunMissionProxyLifecycleCalls(const sptr<MissionManagerProxy> &proxy, const MissionProxyFuzzParams &p,
    WantParams &wantParams)
{
    // ContinueMission(string, string, int32_t, sptr<IRemoteObject>, WantParams&)
    proxy->ContinueMission(p.deviceId, p.deviceId, p.missionId, nullptr, wantParams);

    ContinueMissionInfo continueMissionInfo;
    continueMissionInfo.srcDeviceId = p.deviceId;
    continueMissionInfo.dstDeviceId = p.deviceId;
    continueMissionInfo.bundleName = p.bundleName;
    continueMissionInfo.wantParams = wantParams;
    // ContinueMission(ContinueMissionInfo, sptr<IRemoteObject>)
    proxy->ContinueMission(continueMissionInfo, nullptr);

    proxy->LockMissionForCleanup(p.missionId);
    proxy->UnlockMissionForCleanup(p.missionId);
    proxy->RegisterMissionListener(nullptr);
    proxy->UnRegisterMissionListener(nullptr);
    proxy->RegisterMissionListener(p.deviceId, nullptr);
    proxy->UnRegisterMissionListener(p.deviceId, nullptr);

    std::vector<MissionInfo> missionInfos;
    proxy->GetMissionInfos(p.deviceId, p.numMax, missionInfos);

    MissionInfo missionInfo;
    proxy->GetMissionInfo(p.deviceId, p.missionId, missionInfo);

    MissionSnapshot snapshot;
    proxy->GetMissionSnapshot(p.deviceId, p.missionId, snapshot, p.isLowResolution);

    proxy->CleanMission(p.missionId);
    proxy->CleanAllMissions();
}

void RunMissionProxyCommandCalls(const sptr<MissionManagerProxy> &proxy, const MissionProxyFuzzParams &p,
    const std::vector<int32_t> &missionIds)
{
    StartOptions startOptions;
    proxy->MoveMissionToFront(p.missionId);
    proxy->MoveMissionToFront(p.missionId, startOptions);
    proxy->MoveMissionsToForeground(missionIds, p.topMissionId);

    std::vector<int32_t> moveResult;
    proxy->MoveMissionsToBackground(missionIds, moveResult);

    proxy->GetMissionIdByToken(nullptr);
    proxy->StartSyncRemoteMissions(p.deviceId, p.fixConflict, p.tag);
    proxy->StopSyncRemoteMissions(p.deviceId);
    proxy->SetMissionContinueState(nullptr, p.continueState);

    std::vector<MissionValidResult> results;
    proxy->IsValidMissionIds(missionIds, results);
    proxy->PreStartMission(p.bundleName, p.moduleName, p.abilityName, p.startTime);
    proxy->TerminateMission(p.missionId);
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    if (data == nullptr) {
        return false;
    }

    FuzzedDataProvider fdp(data, size);

    int32_t sendRequestRet = fdp.ConsumeIntegral<int32_t>();
    MissionProxyFuzzParams p = ConsumeMissionProxyParams(fdp);
    WantParams wantParams;
    std::vector<int32_t> missionIds = OHOS::FuzzUtil::BuildInt32Vector(fdp);

    sptr<IRemoteObject> remoteObj = new MissionManagerProxyRemoteFuzz(sendRequestRet);
    sptr<MissionManagerProxy> proxy = new MissionManagerProxy(remoteObj);

    RunMissionProxyLifecycleCalls(proxy, p, wantParams);
    RunMissionProxyCommandCalls(proxy, p, missionIds);
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    /* Run your code on data */
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}