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

// In-process samgr -> BMS -> BundleSkillManager chain for the ability-manager-side skill dispatch
// tests: the test-side SystemAbilityManagerClient (same-symbol override in
// mock/src/mock_skill_sa_chain.cpp) hands out MockSystemAbilityManagerForSkill, whose
// GetSystemAbility(BMS) returns MockBundleMgrForSkill, whose GetSkillManagerProxy()
// returns MockBundleSkillManagerForSkill. The skill manager answers every GetSkillInfo
// from the knobs below, so the production AbilityManagerService::ExecuteInAppSkillWithTokenId
// runs its real pre-filter / caller-uid-degrade / record-creation path in-process.

#ifndef OHOS_ABILITY_RUNTIME_MOCK_SKILL_SA_CHAIN_H
#define OHOS_ABILITY_RUNTIME_MOCK_SKILL_SA_CHAIN_H

#include <string>

#include "bundle_mgr_interface.h"
#include "if_system_ability_manager.h"
#include "iremote_stub.h"
#include "skill_manager_interface.h"

namespace OHOS {
namespace AAFwk {

// Answer knobs consumed by MockBundleSkillManagerForSkill::GetSkillInfo (reset by the
// test before each dispatch case).
struct SkillSaChainStatus {
    // GetSkillInfo verdict: ERR_OK fills skillInfo from the fields below; any other
    // value is returned verbatim (the query failure branch).
    int32_t getSkillInfoRet_ = 0;
    std::string bundleName_;
    std::string moduleName_;
    std::string skillName_;
    std::string abilityName_;
    // Observability: the last flags/userId handed over the query.
    uint32_t queriedFlags_ = 0;
    int32_t queriedUserId_ = -1;
    // Observability: how many times the samgr GetSystemAbility(BMS) ran.
    int samgrQueriedCount_ = 0;
};

SkillSaChainStatus &SkillSaChain();

// Resets the knobs to a permissive APP_SKILL profile for the given target bundle.
void ResetSkillSaChain(const std::string &bundleName, const std::string &moduleName,
    const std::string &skillName);

// Installs/removes the mock samgr behind SystemAbilityManagerClient (install before the
// dispatch call; uninstall restores the nullptr "no samgr" behavior of the process).
void InstallSkillSaChain();
void UninstallSkillSaChain();

class MockBundleSkillManagerForSkill : public IRemoteStub<AppExecFwk::IBundleSkillManager> {
public:
    ErrCode GetSkillInfoForSelf(const std::string &moduleName, const std::string &skillName,
        uint32_t flags, AppExecFwk::SkillInfo &skillInfo) override;
    ErrCode GetSkillInfosForSelf(uint32_t flags, std::vector<AppExecFwk::SkillInfo> &skillInfos) override;
    ErrCode GetSkillInfo(const std::string &bundleName, const std::string &moduleName,
        const std::string &skillName, uint32_t flags, int32_t userId,
        AppExecFwk::SkillInfo &skillInfo) override;
    ErrCode GetSkillInfos(const std::string &bundleName, const uint32_t flags,
        int32_t userId, std::vector<AppExecFwk::SkillInfo> &skillInfos) override;
    ErrCode GetAllSkillInfos(uint32_t flags, int32_t userId,
        std::vector<AppExecFwk::SkillInfo> &skillInfos) override;
};

class MockBundleMgrForSkill : public IRemoteStub<AppExecFwk::IBundleMgr> {
public:
    sptr<AppExecFwk::IBundleSkillManager> GetSkillManagerProxy() override;
};

// Minimal ISystemAbilityManager: only GetSystemAbility is wired (BMS only); every other
// entry keeps the "not available" default so unrelated production paths see the same
// behavior they see without samgr in the test process.
class MockSystemAbilityManagerForSkill : public IRemoteStub<ISystemAbilityManager> {
public:
    std::vector<std::u16string> ListSystemAbilities(unsigned int dumpFlags) override;
    sptr<IRemoteObject> GetSystemAbility(int32_t systemAbilityId) override;
    sptr<IRemoteObject> CheckSystemAbility(int32_t systemAbilityId) override;
    int32_t RemoveSystemAbility(int32_t systemAbilityId) override;
    int32_t SubscribeSystemAbility(int32_t systemAbilityId,
        const sptr<ISystemAbilityStatusChange> &listener) override;
    int32_t UnSubscribeSystemAbility(int32_t systemAbilityId,
        const sptr<ISystemAbilityStatusChange> &listener) override;
    sptr<IRemoteObject> GetSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;
    sptr<IRemoteObject> CheckSystemAbility(int32_t systemAbilityId, const std::string &deviceId) override;
    int32_t AddOnDemandSystemAbilityInfo(int32_t systemAbilityId,
        const std::u16string &localAbilityManagerName) override;
    sptr<IRemoteObject> CheckSystemAbility(int32_t systemAbilityId, bool &isExist) override;
    int32_t AddSystemAbility(int32_t systemAbilityId, const sptr<IRemoteObject> &ability,
        const SAExtraProp &extraProp) override;
    int32_t AddSystemProcess(const std::u16string &procName, const sptr<IRemoteObject> &procObject) override;
    sptr<IRemoteObject> LoadSystemAbility(int32_t systemAbilityId, int32_t timeout) override;
    int32_t LoadSystemAbility(int32_t systemAbilityId,
        const sptr<ISystemAbilityLoadCallback> &callback) override;
    int32_t LoadSystemAbility(int32_t systemAbilityId, const std::string &deviceId,
        const sptr<ISystemAbilityLoadCallback> &callback) override;
    int32_t UnloadSystemAbility(int32_t systemAbilityId) override;
    int32_t CancelUnloadSystemAbility(int32_t systemAbilityId) override;
    int32_t UnloadAllIdleSystemAbility() override;
    int32_t GetSystemProcessInfo(int32_t systemAbilityId, SystemProcessInfo &systemProcessInfo) override;
    int32_t GetRunningSystemProcess(std::list<SystemProcessInfo> &systemProcessInfos) override;
    int32_t SubscribeSystemProcess(const sptr<ISystemProcessStatusChange> &listener) override;
    int32_t SendStrategy(int32_t type, std::vector<int32_t> &systemAbilityIds, int32_t level,
        std::string &action) override;
    int32_t UnSubscribeSystemProcess(const sptr<ISystemProcessStatusChange> &listener) override;
    int32_t GetExtensionSaIds(const std::string &extension, std::vector<int32_t> &saIds) override;
    int32_t GetExtensionRunningSaList(const std::string &extension,
        std::vector<sptr<IRemoteObject>> &saList) override;
    int32_t GetRunningSaExtensionInfoList(const std::string &extension,
        std::vector<SaExtensionInfo> &infoList) override;
    int32_t GetCommonEventExtraDataIdlist(int32_t saId, std::vector<int64_t> &extraDataIdList,
        const std::string &eventName) override;
    int32_t GetOnDemandReasonExtraData(int64_t extraDataId, MessageParcel &extraDataParcel) override;
    int32_t GetOnDemandPolicy(int32_t systemAbilityId, OnDemandPolicyType type,
        std::vector<SystemAbilityOnDemandEvent> &abilityOnDemandEvents) override;
    int32_t UpdateOnDemandPolicy(int32_t systemAbilityId, OnDemandPolicyType type,
        const std::vector<SystemAbilityOnDemandEvent> &abilityOnDemandEvents) override;
    int32_t GetOnDemandSystemAbilityIds(std::vector<int32_t> &systemAbilityIds) override;
    sptr<IRemoteObject> GetLocalAbilityManagerProxy(int32_t systemAbilityId) override;
};

} // namespace AAFwk
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_MOCK_SKILL_SA_CHAIN_H
