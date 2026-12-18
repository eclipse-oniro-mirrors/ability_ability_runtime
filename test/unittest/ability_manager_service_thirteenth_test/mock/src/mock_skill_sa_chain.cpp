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

#include "mock_skill_sa_chain.h"

#include <atomic>
#include <vector>

#include "iservice_registry.h"
#include "system_ability_definition.h"

namespace OHOS {
namespace AAFwk {
namespace {
std::atomic<bool> g_skillSaChainInstalled {false};
sptr<MockSystemAbilityManagerForSkill> g_skillSamgr;
sptr<MockBundleMgrForSkill> g_skillBms;
sptr<MockBundleSkillManagerForSkill> g_skillSkillMgr;
} // namespace

SkillSaChainStatus &SkillSaChain()
{
    static SkillSaChainStatus status;
    return status;
}

void ResetSkillSaChain(const std::string &bundleName, const std::string &moduleName,
    const std::string &skillName)
{
    auto &status = SkillSaChain();
    status.getSkillInfoRet_ = 0;
    status.bundleName_ = bundleName;
    status.moduleName_ = moduleName;
    status.skillName_ = skillName;
    // Non-empty abilityName lets GenerateSkillWant build the full skill Want (the
    // default-ability resolution path needs the real BMS and is out of scope here).
    status.abilityName_ = "SkillHostAbility";
    status.queriedFlags_ = 0;
    status.queriedUserId_ = -1;
    status.samgrQueriedCount_ = 0;
}

void InstallSkillSaChain()
{
    if (!g_skillSaChainInstalled.exchange(true)) {
        g_skillSkillMgr = new MockBundleSkillManagerForSkill();
        g_skillBms = new MockBundleMgrForSkill();
        g_skillSamgr = new MockSystemAbilityManagerForSkill();
    }
}

void UninstallSkillSaChain()
{
    if (g_skillSaChainInstalled.exchange(false)) {
        g_skillSamgr = nullptr;
        g_skillBms = nullptr;
        g_skillSkillMgr = nullptr;
    }
}

ErrCode MockBundleSkillManagerForSkill::GetSkillInfoForSelf(const std::string &moduleName,
    const std::string &skillName, uint32_t flags, AppExecFwk::SkillInfo &skillInfo)
{
    return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
}

ErrCode MockBundleSkillManagerForSkill::GetSkillInfosForSelf(uint32_t flags,
    std::vector<AppExecFwk::SkillInfo> &skillInfos)
{
    return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
}

ErrCode MockBundleSkillManagerForSkill::GetSkillInfo(const std::string &bundleName,
    const std::string &moduleName, const std::string &skillName, uint32_t flags,
    int32_t userId, AppExecFwk::SkillInfo &skillInfo)
{
    auto &status = SkillSaChain();
    status.queriedFlags_ = flags;
    status.queriedUserId_ = userId;
    if (status.getSkillInfoRet_ != 0) {
        return status.getSkillInfoRet_;
    }
    skillInfo.bundleName = status.bundleName_;
    skillInfo.moduleName = status.moduleName_;
    skillInfo.skillName = status.skillName_;
    skillInfo.abilityName = status.abilityName_;
    return ERR_OK;
}

ErrCode MockBundleSkillManagerForSkill::GetSkillInfos(const std::string &bundleName,
    const uint32_t flags, int32_t userId, std::vector<AppExecFwk::SkillInfo> &skillInfos)
{
    return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
}

ErrCode MockBundleSkillManagerForSkill::GetAllSkillInfos(uint32_t flags, int32_t userId,
    std::vector<AppExecFwk::SkillInfo> &skillInfos)
{
    return ERR_APPEXECFWK_SERVICE_INTERNAL_ERROR;
}

sptr<AppExecFwk::IBundleSkillManager> MockBundleMgrForSkill::GetSkillManagerProxy()
{
    return g_skillSkillMgr;
}

std::vector<std::u16string> MockSystemAbilityManagerForSkill::ListSystemAbilities(
    unsigned int dumpFlags)
{
    return {};
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::GetSystemAbility(int32_t systemAbilityId)
{
    if (systemAbilityId == BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) {
        ++SkillSaChain().samgrQueriedCount_;
        return g_skillBms;
    }
    return nullptr;
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::CheckSystemAbility(int32_t systemAbilityId)
{
    return nullptr;
}

int32_t MockSystemAbilityManagerForSkill::RemoveSystemAbility(int32_t systemAbilityId)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::SubscribeSystemAbility(int32_t systemAbilityId,
    const sptr<ISystemAbilityStatusChange> &listener)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::UnSubscribeSystemAbility(int32_t systemAbilityId,
    const sptr<ISystemAbilityStatusChange> &listener)
{
    return ERR_INVALID_OPERATION;
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::GetSystemAbility(int32_t systemAbilityId,
    const std::string &deviceId)
{
    return GetSystemAbility(systemAbilityId);
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::CheckSystemAbility(int32_t systemAbilityId,
    const std::string &deviceId)
{
    return nullptr;
}

int32_t MockSystemAbilityManagerForSkill::AddOnDemandSystemAbilityInfo(int32_t systemAbilityId,
    const std::u16string &localAbilityManagerName)
{
    return ERR_INVALID_OPERATION;
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::CheckSystemAbility(int32_t systemAbilityId,
    bool &isExist)
{
    isExist = false;
    return nullptr;
}

int32_t MockSystemAbilityManagerForSkill::AddSystemAbility(int32_t systemAbilityId,
    const sptr<IRemoteObject> &ability, const SAExtraProp &extraProp)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::AddSystemProcess(const std::u16string &procName,
    const sptr<IRemoteObject> &procObject)
{
    return ERR_INVALID_OPERATION;
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::LoadSystemAbility(int32_t systemAbilityId,
    int32_t timeout)
{
    return nullptr;
}

int32_t MockSystemAbilityManagerForSkill::LoadSystemAbility(int32_t systemAbilityId,
    const sptr<ISystemAbilityLoadCallback> &callback)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::LoadSystemAbility(int32_t systemAbilityId,
    const std::string &deviceId, const sptr<ISystemAbilityLoadCallback> &callback)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::UnloadSystemAbility(int32_t systemAbilityId)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::CancelUnloadSystemAbility(int32_t systemAbilityId)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::UnloadAllIdleSystemAbility()
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetSystemProcessInfo(int32_t systemAbilityId,
    SystemProcessInfo &systemProcessInfo)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetRunningSystemProcess(
    std::list<SystemProcessInfo> &systemProcessInfos)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::SubscribeSystemProcess(
    const sptr<ISystemProcessStatusChange> &listener)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::SendStrategy(int32_t type,
    std::vector<int32_t> &systemAbilityIds, int32_t level, std::string &action)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::UnSubscribeSystemProcess(
    const sptr<ISystemProcessStatusChange> &listener)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetExtensionSaIds(const std::string &extension,
    std::vector<int32_t> &saIds)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetExtensionRunningSaList(const std::string &extension,
    std::vector<sptr<IRemoteObject>> &saList)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetRunningSaExtensionInfoList(const std::string &extension,
    std::vector<SaExtensionInfo> &infoList)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetCommonEventExtraDataIdlist(int32_t saId,
    std::vector<int64_t> &extraDataIdList, const std::string &eventName)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetOnDemandReasonExtraData(int64_t extraDataId,
    MessageParcel &extraDataParcel)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetOnDemandPolicy(int32_t systemAbilityId,
    OnDemandPolicyType type, std::vector<SystemAbilityOnDemandEvent> &abilityOnDemandEvents)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::UpdateOnDemandPolicy(int32_t systemAbilityId,
    OnDemandPolicyType type, const std::vector<SystemAbilityOnDemandEvent> &abilityOnDemandEvents)
{
    return ERR_INVALID_OPERATION;
}

int32_t MockSystemAbilityManagerForSkill::GetOnDemandSystemAbilityIds(
    std::vector<int32_t> &systemAbilityIds)
{
    return ERR_INVALID_OPERATION;
}

sptr<IRemoteObject> MockSystemAbilityManagerForSkill::GetLocalAbilityManagerProxy(
    int32_t systemAbilityId)
{
    return nullptr;
}

} // namespace AAFwk
} // namespace OHOS

namespace OHOS {
// Same-symbol override of the samgr_proxy client (the linked libsamgr_proxy.so carries
// the production definitions; the executable's strong local definitions win symbol
// resolution, the same technique mock/src/mock_app_mgr_client.cpp already uses). When
// the skill SA chain is NOT installed, GetSystemAbilityManager keeps the production
// "no samgr in this process" behavior (nullptr).
SystemAbilityManagerClient &SystemAbilityManagerClient::GetInstance()
{
    static SystemAbilityManagerClient instance;
    return instance;
}

sptr<ISystemAbilityManager> SystemAbilityManagerClient::GetSystemAbilityManager()
{
    return AAFwk::g_skillSamgr; // null when the skill SA chain is not installed
}
} // namespace OHOS
