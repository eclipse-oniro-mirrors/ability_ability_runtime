/*
 * Copyright (c) 2025-2026 Huawei Device Co., Ltd.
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

#include "ability_manager_errors.h"
#include "ability_util.h"
#define private public
#define protected public
#include "ability_record.h"
#include "app_mgr_util.h"
#include "scene_board/ui_ability_lifecycle_manager.h"
#undef protected
#undef private
#include "ability_start_setting.h"
#include "app_scheduler.h"
#include "app_utils.h"
#include "app_mgr_client.h"
#include "mock_ability_info_callback_stub.h"
#include "param.h"
#include "process_options.h"
#include "session/host/include/session.h"
#include "session_info.h"
#include "global_constant.h"
#include "server_constant.h"
#include "startup_util.h"
#define private public
#define protected public
#include "ability_manager_service.h"
#undef protected
#undef private
#include "ability_scheduler_mock.h"
#include "hilog_tag_wrapper.h"
#include "mock_my_flag.h"
#include "mock_permission_verification.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
#ifdef WITH_DLP
const std::string DLP_INDEX = "ohos.dlp.params.index";
#endif // WITH_DLP
constexpr int32_t TEST_UID = 20010001;
};
class UIAbilityLifecycleManagerSecondTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
    UIAbilityRecordPtr InitAbilityRecord();
};

void UIAbilityLifecycleManagerSecondTest::SetUpTestCase() {}

void UIAbilityLifecycleManagerSecondTest::TearDownTestCase() {}

void UIAbilityLifecycleManagerSecondTest::SetUp() {}

void UIAbilityLifecycleManagerSecondTest::TearDown() {}

class UIAbilityLifecycleManagerSecondTestStub : public IRemoteStub<IAbilityConnection> {
public:
    UIAbilityLifecycleManagerSecondTestStub() {};
    virtual ~UIAbilityLifecycleManagerSecondTestStub() {};

    virtual int OnRemoteRequest(
        uint32_t code, MessageParcel& data, MessageParcel& reply, MessageOption& option)
    {
        return 0;
    };

    virtual void OnAbilityConnectDone(
        const AppExecFwk::ElementName& element, const sptr<IRemoteObject>& remoteObject, int resultCode) {};

    /**
     * OnAbilityDisconnectDone, AbilityMs notify caller ability the result of disconnect.
     *
     * @param element, service ability's ElementName.
     * @param resultCode, ERR_OK on success, others on failure.
     */
    virtual void OnAbilityDisconnectDone(const AppExecFwk::ElementName& element, int resultCode) {};
};

UIAbilityRecordPtr UIAbilityLifecycleManagerSecondTest::InitAbilityRecord()
{
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.example.unittest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    UIAbilityRecordPtr abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    return abilityRecord;
}

/**
 * @tc.name: UIAbilityLifecycleManager_HandleLegacyAcceptWantDone_0100
 * @tc.desc: HandleLegacyAcceptWantDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, HandleLegacyAcceptWantDone_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "HandleLegacyAcceptWantDone_001 begin.");
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    Want want;
    AbilityRequest abilityRequest;
    want.SetParam("ohos.anco.param.missionAffinity", false);
    abilityRequest.want = want;
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    sessionInfo->persistentId = 100;
    abilityRequest.sessionInfo = sessionInfo;
    UIAbilityRecordPtr abilityRecord = InitAbilityRecord();
    abilityRecord->collaboratorType_ = CollaboratorType::RESERVE_TYPE;
    mgr->sessionAbilityMap_.emplace(sessionInfo->persistentId, abilityRecord);
    bool reuse = false;
    std::string flag = "";
    int32_t requestId = 1;
    SpecifiedRequest specifiedRequest(requestId, abilityRequest);
    mgr->HandleLegacyAcceptWantDone(specifiedRequest, flag, want);
    EXPECT_EQ(specifiedRequest.abilityRequest.specifiedFlag, "");
    flag = "specified";
    mgr->HandleLegacyAcceptWantDone(specifiedRequest, flag, want);
    EXPECT_EQ(specifiedRequest.abilityRequest.specifiedFlag, flag);
    TAG_LOGI(AAFwkTag::TEST, "HandleLegacyAcceptWantDone_001 end.");
}

/**
 * @tc.name: UIAbilityLifecycleManager_FindRecordFromSessionMap_001
 * @tc.desc: FindRecordFromSessionMap
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, FindRecordFromSessionMap_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_NE(mgr, nullptr);

    AbilityRequest abilityRequest;
    int32_t appIndex = 0;
    const int32_t sessionId = 100;
    int32_t dlpIndex = 1001;
    abilityRequest.want.SetParam(DLP_INDEX, dlpIndex);

    auto ret = mgr->FindRecordFromSessionMap(abilityRequest);
    EXPECT_EQ(ret, nullptr);
    abilityRequest.want.RemoveParam(DLP_INDEX);

    appIndex = abilityRequest.abilityInfo.applicationInfo.appIndex;
    auto instanceKey = abilityRequest.want.GetStringParam(Want::APP_INSTANCE_KEY);
    std::unordered_map<int32_t, UIAbilityRecordPtr> sessionAbilityMap_;

    abilityRequest.appInfo.bundleName = "com.example.unittest";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    UIAbilityRecordPtr abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    mgr->sessionAbilityMap_[sessionId] = abilityRecord;

    const auto info = abilityRecord->GetAbilityInfo();

    ret = mgr->FindRecordFromSessionMap(abilityRequest);
    EXPECT_NE(ret, nullptr);
    EXPECT_EQ(ret, abilityRecord);
    EXPECT_EQ(info.bundleName, abilityRequest.abilityInfo.bundleName);
    EXPECT_EQ(info.moduleName, abilityRequest.abilityInfo.moduleName);
    EXPECT_EQ(appIndex, abilityRecord->GetAppIndex());
    EXPECT_EQ(instanceKey, abilityRecord->GetInstanceKey());
}

/**
 * @tc.name: UIAbilityLifecycleManager_IsSpecifiedModuleLoaded_0100
 * @tc.desc: IsSpecifiedModuleLoaded PrepareTerminateAppAndGetRemainingInner
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, IsSpecifiedModuleLoaded_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsSpecifiedModuleLoaded_001 begin.");
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    bool isDebug = false;
    EXPECT_FALSE(mgr->IsSpecifiedModuleLoaded(abilityRequest, false, isDebug));
    TAG_LOGI(AAFwkTag::TEST, "IsSpecifiedModuleLoaded_001 end.");
}

/**
 * @tc.name: UIAbilityLifecycleManager_IsSpecifiedModuleLoaded_003
 * @tc.desc: IsSpecifiedModuleLoaded
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, IsSpecifiedModuleLoaded_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "IsSpecifiedModuleLoaded_003 begin.");
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    bool isDebug = false;
    auto ret = mgr->IsSpecifiedModuleLoaded(abilityRequest, true, isDebug);
    EXPECT_EQ(ret, false);

    mgr->sessionAbilityMap_.emplace(0, nullptr);

    int32_t uid = 100;
    std::string instanceKey = "testInstanceKey";
    abilityRequest.abilityInfo.uid = uid;
    abilityRequest.want.SetParam(Want::APP_INSTANCE_KEY, instanceKey);
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    mgr->sessionAbilityMap_.emplace(1, abilityRecord);

    ret = mgr->IsSpecifiedModuleLoaded(abilityRequest, true, isDebug);
    EXPECT_EQ(ret, false);

    abilityRecord->SetInstanceKey(instanceKey);
    ret = mgr->IsSpecifiedModuleLoaded(abilityRequest, true, isDebug);
    EXPECT_EQ(ret, true);
    TAG_LOGI(AAFwkTag::TEST, "IsSpecifiedModuleLoaded_003 end.");
}

/**
 * @tc.name: UIAbilityLifecycleManager_PrepareTerminateAppAndGetRemainingInner_0100
 * @tc.desc: PrepareTerminateAppAndGetRemainingInner
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, PrepareTerminateAppAndGetRemainingInner_001, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_shared<UIAbilityLifecycleManager>();
    EXPECT_NE(uiAbilityLifecycleManager, nullptr);

    int32_t pid = 1;
    std::string moduleName = "testModuleName";
    std::vector<sptr<IRemoteObject>> tokens;
    std::vector<sptr<IRemoteObject>> remainingTokens;

    auto ret = uiAbilityLifecycleManager->PrepareTerminateAppAndGetRemainingInner(pid, moduleName, tokens);
    EXPECT_EQ(ret, remainingTokens);

    std::shared_ptr<UIAbilityLifecycleManager::PrepareTerminateByPidRecord> record =
        std::make_shared<UIAbilityLifecycleManager::PrepareTerminateByPidRecord>(
        pid, moduleName, false, 0, false);
    uiAbilityLifecycleManager->prepareTerminateByPidRecords_.push_back(record);
    ret = uiAbilityLifecycleManager->PrepareTerminateAppAndGetRemainingInner(pid, moduleName, tokens);
    EXPECT_EQ(ret, remainingTokens);
}

/**
 * @tc.name: UIAbilityLifecycleManager_PrepareTerminateAppAndGetRemaining_001
 * @tc.desc: PrepareTerminateAppAndGetRemaining
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, PrepareTerminateAppAndGetRemaining_001, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    EXPECT_NE(uiAbilityLifecycleManager, nullptr);

    int32_t pid = 1;
    std::vector<sptr<IRemoteObject>> tokens;
    std::vector<sptr<IRemoteObject>> remainingTokens;
    auto ret = uiAbilityLifecycleManager->PrepareTerminateAppAndGetRemaining(pid, tokens);
    EXPECT_EQ(ret, remainingTokens);

    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    abilityRequest.sessionInfo = nullptr;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->abilityInfo_.applicationInfo.accessTokenId = 1;
    uiAbilityLifecycleManager->sessionAbilityMap_.emplace(0, abilityRecord);
    sptr<IRemoteObject> token = abilityRecord->GetToken()->AsObject();
    tokens.push_back(token);
    AAFwk::MyFlag::flag_ = 1;
    AppUtils::isStartOptionsWithAnimation_ = true;
    ret = uiAbilityLifecycleManager->PrepareTerminateAppAndGetRemaining(pid, tokens);
    EXPECT_EQ(ret, remainingTokens);
}

/**
 * @tc.name: UIAbilityLifecycleManager_ProcessColdStartBranch_001
 * @tc.desc: ProcessColdStartBranch
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, ProcessColdStartBranch_001, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    bool isColdStart = false;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    auto sessionInfo = sptr<SessionInfo>(new SessionInfo());
    auto ret = uiAbilityLifecycleManager->ProcessColdStartBranch(abilityRequest, sessionInfo,
        abilityRecord, isColdStart);
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_ProcessColdStartBranch_002
 * @tc.desc: ProcessColdStartBranch
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, ProcessColdStartBranch_002, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    sessionInfo->requestId = 100;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->SetIsHook(true);
    bool isColdStart = true;
    auto ret = uiAbilityLifecycleManager->ProcessColdStartBranch(abilityRequest, sessionInfo, abilityRecord,
        isColdStart);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_ProcessColdStartBranch_003
 * @tc.desc: ProcessColdStartBranch with preload start process options
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, ProcessColdStartBranch_003, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.startOptions.processOptions = std::make_shared<ProcessOptions>();
    abilityRequest.startOptions.processOptions->isPreloadStart = true;
    bool isColdStart = false;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    auto sessionInfo = sptr<SessionInfo>(new SessionInfo());
    auto ret = uiAbilityLifecycleManager->ProcessColdStartBranch(abilityRequest, sessionInfo,
        abilityRecord, isColdStart);
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_001
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_001, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(0, abilityRequest);
    auto ret = uiAbilityLifecycleManager->TryProcessHookModule(*specifiedRequest, false);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_002
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_002, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    int32_t appIndex = 0;
    const int32_t sessionId = 100;
    appIndex = abilityRequest.abilityInfo.applicationInfo.appIndex;
    auto instanceKey = abilityRequest.want.GetStringParam(Want::APP_INSTANCE_KEY);

    abilityRequest.appInfo.bundleName = "com.example.unittest";
    UIAbilityRecordPtr abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->SetIsHook(true);
    abilityRecord->SetHookOff(true);
    uiAbilityLifecycleManager->sessionAbilityMap_[sessionId] = abilityRecord;

    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(0, abilityRequest);
    auto ret = uiAbilityLifecycleManager->TryProcessHookModule(*specifiedRequest, true);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_003
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_003, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    int32_t appIndex = 0;
    const int32_t sessionId = 100;
    appIndex = abilityRequest.abilityInfo.applicationInfo.appIndex;
    auto instanceKey = abilityRequest.want.GetStringParam(Want::APP_INSTANCE_KEY);

    abilityRequest.appInfo.bundleName = "com.example.unittest";
    UIAbilityRecordPtr abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->SetIsHook(true);
    uiAbilityLifecycleManager->sessionAbilityMap_[sessionId] = abilityRecord;
    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(100, abilityRequest);
    auto ret = uiAbilityLifecycleManager->TryProcessHookModule(*specifiedRequest, true);
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_001
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_001, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    sptr<IRemoteObject> token = nullptr;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(token);
    EXPECT_EQ(ret, ERR_INVALID_CONTEXT);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_002
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_002, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    Rosen::SessionInfo info;
    sptr<Rosen::ISession> session = new Rosen::Session(info);
    EXPECT_NE(session, nullptr);
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(session->AsObject());
    EXPECT_EQ(ret, ERR_INVALID_CONTEXT);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_003
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_003, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    auto abilityRecord = InitAbilityRecord();
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_INVALID_CONTEXT);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_004
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_004, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->currentState_ = AbilityState::BACKGROUND;
    abilityRecord->isAbilityForegrounding_ = false;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_ABILITY_NOT_FOREGROUND);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_005
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_005, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->isAbilityForegrounding_ = true;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_NOT_HOOK);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_006
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_006, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->isAbilityForegrounding_ = true;
    abilityRecord->isHook_ = true;
    abilityRecord->abilityInfo_.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_OK);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_007
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_007, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->isAbilityForegrounding_ = true;
    abilityRecord->isHook_ = true;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_008
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_008, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.sessionInfo = new SessionInfo();
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->isAbilityForegrounding_ = true;
    abilityRecord->isHook_ = true;
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_009
 * @tc.desc: RevokeDelegator
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_009, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.sessionInfo = new SessionInfo();
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);
    abilityRecord->isAbilityForegrounding_ = true;
    abilityRecord->isHook_ = true;
    abilityRecord->SetLaunchWant(std::make_shared<Want>());
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_FROM_WINDOW);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RevokeDelegator_010
 * @tc.desc: RevokeDelegator with a non-ui ability record token, which should be rejected before
 *           the static_pointer_cast to UIAbilityRecord
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RevokeDelegator_010, TestSize.Level1)
{
    auto uiAbilityLifecycleManager = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.accessTokenId = IPCSkeleton::GetCallingTokenID();
    auto abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    ASSERT_NE(abilityRecord, nullptr);
    EXPECT_EQ(abilityRecord->GetAbilityRecordType(), AbilityRecordType::BASE_ABILITY);
    auto ret = uiAbilityLifecycleManager->RevokeDelegator(abilityRecord->GetToken());
    EXPECT_EQ(ret, ERR_INVALID_CONTEXT);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AbilityWindowConfigTransactionDone_0100
 * @tc.desc: AbilityWindowConfigTransactionDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AbilityWindowConfigTransactionDone_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    WindowConfig windowConfig;

    auto ret = mgr->AbilityWindowConfigTransactionDone(nullptr, windowConfig);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddStartCallerTimestamp_0100
 * @tc.desc: AddStartCallerTimestamp
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddStartCallerTimestamp_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    std::map<int32_t, std::vector<int64_t>> startUIAbilityCallerTimestamps;
    std::vector<int64_t> callerTimestamps = {};
    constexpr int32_t START_UI_ABILITY_PER_SECOND_UPPER_LIMIT = 20;
    auto curTimeNs = AbilityUtil::GetSysTimeNs();
    for (int i = 0; i < START_UI_ABILITY_PER_SECOND_UPPER_LIMIT + 2; i++) {
        callerTimestamps.emplace_back(curTimeNs);
    }
    startUIAbilityCallerTimestamps.emplace(2, callerTimestamps);
    mgr->startUIAbilityCallerTimestamps_ = startUIAbilityCallerTimestamps;

    auto ret = mgr->AddStartCallerTimestamp(2);

    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddStartCallerTimestamp_0200
 * @tc.desc: AddStartCallerTimestamp
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddStartCallerTimestamp_002, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    std::map<int32_t, std::vector<int64_t>> startUIAbilityCallerTimestamps_;
    constexpr int32_t START_UI_ABILITY_PER_SECOND_UPPER_LIMIT = 20;
    for (int i = 0; i < START_UI_ABILITY_PER_SECOND_UPPER_LIMIT - 3; i++) {
        startUIAbilityCallerTimestamps_.emplace(i, std::vector<int64_t>{1, 2});
    }

    auto ret = mgr->AddStartCallerTimestamp(2);

    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: UIAbilityLifecycleManager_NotifySCBToRecoveryAfterInterception_0100
 * @tc.desc: NotifySCBToRecoveryAfterInterception
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, NotifySCBToRecoveryAfterInterception_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest = {};

    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    abilityRequest.abilityInfo.isStageBasedModel = false;
    abilityRequest.abilityInfo.launchMode == AppExecFwk::LaunchMode::SPECIFIED;

    auto ret = mgr->NotifySCBToRecoveryAfterInterception(abilityRequest);

    EXPECT_EQ(ret, 22);
}

/**
 * @tc.name: UIAbilityLifecycleManager_NotifySCBToRecoveryAfterInterception_0200
 * @tc.desc: NotifySCBToRecoveryAfterInterception
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, NotifySCBToRecoveryAfterInterception_002, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest ={};
    bool isNewProcessMode = abilityRequest.startOptions.processOptions &&
    ProcessOptions::IsNewProcessMode(abilityRequest.startOptions.processOptions->processMode);
    abilityRequest.startOptions.processOptions = nullptr;
    abilityRequest.abilityInfo.isolationProcess = true;
    abilityRequest.abilityInfo.type = AppExecFwk::AbilityType::PAGE;
    abilityRequest.abilityInfo.isStageBasedModel = true;
    AppUtils::GetInstance().isStartOptionsWithAnimation_ = true;

    auto ret = mgr->NotifySCBToRecoveryAfterInterception(abilityRequest);

    EXPECT_EQ(ret, ERR_OK);
}

/**
 * @tc.name: UIAbilityLifecycleManager_DispatchBackground_0100
 * @tc.desc: DispatchBackground
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, DispatchBackground_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->currentState_ = AbilityState::INITIAL;

    auto ret = mgr->DispatchBackground(abilityRecord);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_BackToCallerAbilityWithResult_0700
 * @tc.desc: BackToCallerAbilityWithResult
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BackToCallerAbilityWithResult_007, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    Want resultWant;
    auto ret = mgr->BackToCallerAbilityWithResult(nullptr, 1, resultWant, 0);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_BackToCallerAbilityWithResult_0800
 * @tc.desc: BackToCallerAbilityWithResult
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BackToCallerAbilityWithResult_008, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.abilityInfo.name = "TestAbility";
    abilityRequest.abilityInfo.applicationInfo.accessTokenId = 12345;
    auto abilityRecord = UIAbilityRecord::CreateAbilityRecord(abilityRequest);

    int64_t callerRequestCode = 123456789;
    CallerRequestInfo requestInfo;
    requestInfo.requestCode = 1;
    requestInfo.pid = 100;
    requestInfo.backFlag = false;

    Want resultWant;
    auto ret = mgr->BackToCallerAbilityWithResult(abilityRecord, 0, resultWant, callerRequestCode);

    EXPECT_EQ(ret, ERR_CALLER_NOT_EXISTS);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetLastExitReason_0100
 * @tc.desc: SetLastExitReason
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetLastExitReason_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    UIAbilityRecordPtr abilityRecord = InitAbilityRecord();
    abilityRecord->abilityInfo_.bundleName = "not empty";
    abilityRecord->sessionInfo_ = nullptr;

    mgr->SetLastExitReason(abilityRecord);

    EXPECT_NE(abilityRecord, nullptr);
    EXPECT_NE(abilityRecord->GetAbilityInfo().bundleName.empty(), true);
    EXPECT_EQ(abilityRecord->GetSessionInfo(), nullptr);
}

/**
 * @tc.name: UIAbilityLifecycleManager_PrepareCloseUIAbility_0100
 * @tc.desc: PrepareCloseUIAbility
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, PrepareCloseUIAbility_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->terminateAbilityList_.clear();

    mgr->PrepareCloseUIAbility(nullptr, 0, nullptr, true);

    auto listSize = mgr->terminateAbilityList_.size();
    EXPECT_EQ(listSize, 0);
}

/**
 * @tc.name: UIAbilityLifecycleManager_NotifySCBToHandleAtomicServiceException_0100
 * @tc.desc: NotifySCBToHandleAtomicServiceException
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, NotifySCBToHandleAtomicServiceException_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    auto sessionInfo = sptr<SessionInfo>::MakeSptr();
    sessionInfo->sessionToken = nullptr;
    sessionInfo->errorCode = 0;
    std::string errorReason = "";

    mgr->NotifySCBToHandleAtomicServiceException(sessionInfo, 5, errorReason);

    EXPECT_EQ(sessionInfo->errorCode, 0);
}

/**
 * @tc.name: UIAbilityLifecycleManager_PrepareTerminateAbilityDone_0100
 * @tc.desc: PrepareTerminateAbilityDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, PrepareTerminateAbilityDone_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->isPrepareTerminate_ = true;

    mgr->PrepareTerminateAbilityDone(abilityRecord, false);
    EXPECT_EQ(abilityRecord->isPrepareTerminate_, true);
}

/**
 * @tc.name: UIAbilityLifecycleManager_PrepareTerminateAbilityDone_0200
 * @tc.desc: PrepareTerminateAbilityDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, PrepareTerminateAbilityDone_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->isPrepareTerminate_ = true;
    abilityRecord->isPrepareTerminateAbilityCalled_.store(true);

    mgr->PrepareTerminateAbilityDone(abilityRecord, false);
    EXPECT_EQ(abilityRecord->isPrepareTerminate_, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckPrepareTerminateTokens_0100
 * @tc.desc: CheckPrepareTerminateTokens
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckPrepareTerminateTokens_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    std::vector<sptr<IRemoteObject>> tokens = {};
    uint32_t tokenId = 0;
    std::map<std::string, std::vector<sptr<IRemoteObject>>> tokensPerModuleName = {};
    AppUtils::isStartOptionsWithAnimation_ = true;

    auto ret = mgr->CheckPrepareTerminateTokens(tokens, tokenId, tokensPerModuleName);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CancelPrepareTerminate_0100
 * @tc.desc: CancelPrepareTerminate
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CancelPrepareTerminate_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    auto prepareTerminateByPidRecords1 = std::make_shared<UIAbilityLifecycleManager::PrepareTerminateByPidRecord>(
        1,
        "HelloWorld",
        false,
        0,
        false
    );
    auto prepareTerminateByPidRecords2 = std::make_shared<UIAbilityLifecycleManager::PrepareTerminateByPidRecord>(
        2,
        "HiWorld",
        false,
        0,
        false
    );
    mgr->prepareTerminateByPidRecords_.emplace_back(prepareTerminateByPidRecords1);
    mgr->prepareTerminateByPidRecords_.emplace_back(prepareTerminateByPidRecords2);
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->pid_ = 1;
    abilityRecord->abilityInfo_.moduleName = "HelloWorld";

    mgr->CancelPrepareTerminate(abilityRecord);
    auto recordSize = mgr->prepareTerminateByPidRecords_.size();
    EXPECT_EQ(recordSize, 1);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CleanUIAbility_0100
 * @tc.desc: CleanUIAbility
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CleanUIAbility_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    auto ret = mgr->CleanUIAbility(nullptr);
    EXPECT_EQ(ret, ERR_UI_ABILITY_MANAGER_NULL_ABILITY_RECORD);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_0400
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_004, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(100, abilityRequest);

    auto ret = mgr->TryProcessHookModule(*specifiedRequest, false);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_0500
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_005, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->sessionAbilityMap_.clear();
    AbilityRequest abilityRequest;
    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(100, abilityRequest);

    auto ret = mgr->TryProcessHookModule(*specifiedRequest, true);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_TryProcessHookModule_0600
 * @tc.desc: TryProcessHookModule
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, TryProcessHookModule_006, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    int32_t appIndex = 0;
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->SetIsHook(true);
    abilityRecord->SetHookOff(false);
    abilityRecord->abilityInfo_.bundleName = "HelloWorld";
    abilityRecord->abilityInfo_.moduleName = "HelloWorld";
    abilityRecord->SetInstanceKey("HelloWorld");

    mgr->sessionAbilityMap_.clear();
    mgr->sessionAbilityMap_.emplace(1, abilityRecord);
    
    AbilityRequest abilityRequest2;
    abilityRequest2.abilityInfo.bundleName = "HelloWorld";
    abilityRequest2.abilityInfo.moduleName = "HelloWorld";
    abilityRequest2.want.SetParam(Want::APP_INSTANCE_KEY, std::string("HelloWorld"));
    appIndex = abilityRequest2.abilityInfo.applicationInfo.appIndex;
    abilityRecord->SetAppIndex(appIndex);

    auto specifiedRequest = std::make_shared<AAFwk::SpecifiedRequest>(100, abilityRequest2);

    auto ret = mgr->TryProcessHookModule(*specifiedRequest, true);
    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddSpecifiedRequest_0100
 * @tc.desc: AddSpecifiedRequest
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddSpecifiedRequest_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->specifiedRequestList_.clear();

    mgr->AddSpecifiedRequest(nullptr);
    EXPECT_EQ(mgr->specifiedRequestList_.size(), 0);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddSpecifiedRequest_0200
 * @tc.desc: AddSpecifiedRequest
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddSpecifiedRequest_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->specifiedRequestList_.clear();

    AbilityRequest abilityRequest;
    auto request = std::make_shared<SpecifiedRequest>(1, abilityRequest);

    mgr->AddSpecifiedRequest(request);
    EXPECT_EQ(mgr->specifiedRequestList_.size(), 1);
}

/**
 * @tc.name: UIAbilityLifecycleManager_HandleColdAcceptWantDone_0100
 * @tc.desc: HandleColdAcceptWantDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, HandleColdAcceptWantDone_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AAFwk::Want want;
    std::string flag = "";
    AbilityRequest abilityRequest;
    SpecifiedRequest specifiedRequest(1, abilityRequest);

    mgr->sessionAbilityMap_.clear();

    auto ret = mgr->HandleColdAcceptWantDone(want, flag, specifiedRequest);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_HandleColdAcceptWantDone_0200
 * @tc.desc: HandleColdAcceptWantDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, HandleColdAcceptWantDone_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AAFwk::Want want;
    std::string flag = "";
    AbilityRequest abilityRequest;
    SpecifiedRequest specifiedRequest(1, abilityRequest);
    specifiedRequest.persistentId = 1;

    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->specifiedFlag_ = "";

    mgr->sessionAbilityMap_.clear();
    mgr->sessionAbilityMap_.emplace(1, abilityRecord);

    auto ret = mgr->HandleColdAcceptWantDone(want, flag, specifiedRequest);
    EXPECT_EQ(ret, true);
}


/**
 * @tc.name: UIAbilityLifecycleManager_IsBundleStarting_0100
 * @tc.desc: IsBundleStarting
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, IsBundleStarting_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {1, 2, 3};
    pid_t pid = 1;

    auto ret = mgr->IsBundleStarting(pid);

    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: UIAbilityLifecycleManager_IsBundleStarting_0200
 * @tc.desc: IsBundleStarting
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, IsBundleStarting_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {2, 3};
    pid_t pid = 1;

    auto ret = mgr->IsBundleStarting(pid);

    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddStartingPid_0100
 * @tc.desc: AddStartingPid
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddStartingPid_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {1, 2, 3};
    pid_t pid = 3;

    mgr->AddStartingPid(pid);

    EXPECT_NE(mgr->startingPids_.size(), 4);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddStartingPid_0200
 * @tc.desc: AddStartingPid
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddStartingPid_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {1, 2, 3};
    pid_t pid = 4;

    mgr->AddStartingPid(pid);

    EXPECT_EQ(mgr->startingPids_.size(), 4);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RemoveStartingPid_0100
 * @tc.desc: RemoveStartingPid
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RemoveStartingPid_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {1, 2, 3};
    pid_t pid = 4;

    mgr->RemoveStartingPid(pid);

    EXPECT_EQ(mgr->startingPids_.size(), 3);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RemoveStartingPid_0200
 * @tc.desc: RemoveStartingPid
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RemoveStartingPid_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    mgr->startingPids_ = {1, 2, 3};
    pid_t pid = 3;

    mgr->RemoveStartingPid(pid);

    EXPECT_EQ(mgr->startingPids_.size(), 2);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RecordPidKilling_0100
 * @tc.desc: RecordPidKilling
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RecordPidKilling_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    abilityRecord->pid_ = 1;
    std::unordered_map<int32_t, UIAbilityRecordPtr> sessionAbilityMap =
    {
        {1, abilityRecord},
    };
    mgr->sessionAbilityMap_ = sessionAbilityMap;
    pid_t pid = 1;
    std::string reason = "HelloWorld";
    bool isKillPrecedeStart = true;
    
    mgr->RecordPidKilling(pid, reason, isKillPrecedeStart);
    EXPECT_EQ(mgr->sessionAbilityMap_[1]->killReason_, "HelloWorld");
    EXPECT_EQ(mgr->sessionAbilityMap_[1]->isKillPrecedeStart_, true);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AbilityWindowConfigTransactionDone_0100
 * @tc.desc: AbilityWindowConfigTransactionDone
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AbilityWindowConfigTransactionDone_002, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);

    auto token = sptr<Token>::MakeSptr(abilityRecord);
    abilityRecord->token_ = token;
    
    std::list<UIAbilityRecordPtr> terminateAbilityList_ =
    {
        abilityRecord,
    };
    
    WindowConfig windowConfig;

    auto ret = mgr->AbilityWindowConfigTransactionDone(token, windowConfig);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_AddStartCallerTimestamp_0300
 * @tc.desc: AddStartCallerTimestamp
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, AddStartCallerTimestamp_003, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    mgr->startUIAbilityCallerTimestamps_.clear();
    mgr->startUIAbilityCallerTimestamps_.emplace(1, std::vector<int64_t>{100000, 300000});

    auto ret = mgr->AddStartCallerTimestamp(1);

    EXPECT_EQ(ret, true);
}

/**
 * @tc.name: BackToCallerAbilityWithResultLocked_001
 * @tc.desc: BackToCallerAbilityWithResultLocked
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BackToCallerAbilityWithResultLocked_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    auto currentSessionInfo = sptr<AAFwk::SessionInfo>::MakeSptr();
    Rosen::SessionInfo info;
    sptr<Rosen::ISession> session = sptr<Rosen::Session>::MakeSptr(info);
    currentSessionInfo->sessionToken = session->AsObject();

    AbilityRequest abilityRequest;
    auto callerAbilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    callerAbilityRecord->sessionInfo_ = nullptr;

    auto ret = mgr->BackToCallerAbilityWithResultLocked(currentSessionInfo, callerAbilityRecord);
    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0100
 * @tc.desc: CacheAbilitySessionInfo with null sessionInfo returns early without crash.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = true;

    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);

    EXPECT_EQ(sessionInfo, nullptr);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0200
 * @tc.desc: CacheAbilitySessionInfo with isWebSandBoxClone false caches specifyTokenId only.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = false;
    abilityRequest.specifyTokenId = 13579;
    abilityRequest.abilityInfo.applicationInfo.appIndex = 2000;
    const uint32_t callerToken = 11111;
    const int32_t callerUid = 22222;
    const int32_t callerPid = 33333;
    const std::string callerBundleName = "com.test.caller";
    const std::string callerNativeName = "_native_proc";
    const std::string callerAbilityName = "CallerAbility";
    const std::string callerAppId = "com.test.caller_appId";
    const std::string callerAppIdentifier = "com.test.caller_appIdentifier";
    const int32_t callerAppCloneIndex = 44444;
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(callerToken));
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, callerAbilityName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_ID, callerAppId);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, callerAppIdentifier);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, callerAppCloneIndex);
    // The snapshot source is the want actually sent: caller params live on sessionInfo->want.
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(callerToken));
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, callerAbilityName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_ID, callerAppId);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, callerAppIdentifier);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, callerAppCloneIndex);

    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);

    // Clone-specific params must not be set for non-clone launches.
    EXPECT_EQ(sessionInfo->want.GetIntParam(
        AbilityRuntime::GlobalConstant::SANDBOX_CLONE_INDEX, -1), -1);
    // specifyTokenId is always cached for trusted SCB callback retrieval.
    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_FALSE(info.isWebSandBoxClone);
    EXPECT_EQ(info.specifyTokenId, 13579u);
    // Caller info from want is cached.
    EXPECT_EQ(info.callerTokenId, callerToken);
    EXPECT_EQ(info.callerUid, callerUid);
    EXPECT_EQ(info.callerPid, callerPid);
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    EXPECT_EQ(info.callerNativeName, callerNativeName);
    EXPECT_TRUE(info.hasCallerNativeName);
    EXPECT_EQ(info.callerAbilityName, callerAbilityName);
    EXPECT_EQ(info.callerAppId, callerAppId);
    EXPECT_EQ(info.callerAppIdentifier, callerAppIdentifier);
    EXPECT_EQ(info.callerAppCloneIndex, callerAppCloneIndex);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0300
 * @tc.desc: CacheAbilitySessionInfo with isWebSandBoxClone true stores caller info in the map,
 *           not in sessionInfo->want.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_003, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 12345;
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = true;
    abilityRequest.abilityInfo.applicationInfo.appIndex = 2000;
    const std::string callerBundleName = "com.test.cli.caller";
    const uint32_t callerTokenId = 537919265;
    const uint32_t specifyTokenId = 24680;
    const uint32_t callerToken = 11111;
    const int32_t callerUid = 22222;
    const int32_t callerPid = 33333;
    const std::string callerNativeName = "_native_proc";
    const std::string callerAbilityName = "CallerAbility";
    const std::string callerAppId = "com.test.cli.appId";
    const std::string callerAppIdentifier = "com.test.cli.appIdentifier";
    const int32_t callerAppCloneIndex = 44444;
    abilityRequest.specifyTokenId = specifyTokenId;
    abilityRequest.sandboxCloneParams = std::make_shared<SandboxCloneParams>();
    abilityRequest.sandboxCloneParams->callerBundleName = callerBundleName;
    abilityRequest.sandboxCloneParams->callerTokenId = callerTokenId;
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(callerToken));
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, callerAbilityName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_ID, callerAppId);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, callerAppIdentifier);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, callerAppCloneIndex);
    // The snapshot source is the want actually sent: the want-carried caller params the
    // restore side reads back live on sessionInfo->want; clone params come from the request.
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(callerToken));
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, callerAbilityName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_ID, callerAppId);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, callerAppIdentifier);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, callerAppCloneIndex);
    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);
    EXPECT_EQ(sessionInfo->want.GetIntParam(AbilityRuntime::GlobalConstant::SANDBOX_CLONE_INDEX, -1), -1);
    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    EXPECT_EQ(info.callerTokenId, callerTokenId);
    EXPECT_TRUE(info.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, abilityRequest.abilityInfo.applicationInfo.appIndex);
    EXPECT_EQ(info.specifyTokenId, specifyTokenId);
    EXPECT_EQ(info.callerUid, callerUid);
    EXPECT_EQ(info.callerNativeName, callerNativeName);
    EXPECT_TRUE(info.hasCallerNativeName);
    EXPECT_EQ(info.callerAbilityName, callerAbilityName);
    EXPECT_EQ(info.callerAppId, callerAppId);
    EXPECT_EQ(info.callerAppIdentifier, callerAppIdentifier);
    EXPECT_EQ(info.callerAppCloneIndex, callerAppCloneIndex);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0400
 * @tc.desc: CacheAbilitySessionInfo without PARAM_RESV_CALLER_NATIVE_NAME caches hasCallerNativeName false.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_004, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = false;
    abilityRequest.specifyTokenId = 13579;
    const int32_t callerUid = 22222;
    const int32_t callerPid = 33333;
    const std::string callerBundleName = "com.test.caller";
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    // The snapshot source is the want actually sent: caller params live on sessionInfo->want.
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);

    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_FALSE(info.hasCallerNativeName);
    EXPECT_TRUE(info.callerNativeName.empty());
    EXPECT_EQ(info.callerUid, callerUid);
    EXPECT_EQ(info.callerPid, callerPid);
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0500
 * @tc.desc: CacheAbilitySessionInfo caches the isCallBySCB flag (false) from the want.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_005, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = false;
    abilityRequest.want.SetParam(AbilityRuntime::ServerConstant::IS_CALL_BY_SCB, false);

    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_FALSE(info.isCallByScb);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0600
 * @tc.desc: CacheAbilitySessionInfo caches the isCallBySCB flag (true) from the want,
 *           and defaults to true when the want has no flag.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_006, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> flaggedSession(new SessionInfo());
    ASSERT_NE(flaggedSession, nullptr);
    AbilityRequest flaggedRequest;
    flaggedRequest.isWebSandBoxClone = false;
    flaggedRequest.want.SetParam(AbilityRuntime::ServerConstant::IS_CALL_BY_SCB, true);

    mgr->CacheAbilitySessionInfo(flaggedSession, flaggedRequest);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(flaggedSession->requestId, info));
    EXPECT_TRUE(info.isCallByScb);
    mgr->RemoveAbilitySessionInfo(flaggedSession->requestId);

    sptr<SessionInfo> unflaggedSession(new SessionInfo());
    ASSERT_NE(unflaggedSession, nullptr);
    AbilityRequest unflaggedRequest;
    unflaggedRequest.isWebSandBoxClone = false;

    mgr->CacheAbilitySessionInfo(unflaggedSession, unflaggedRequest);

    EXPECT_TRUE(mgr->GetAbilitySessionInfo(unflaggedSession->requestId, info));
    EXPECT_TRUE(info.isCallByScb);
    mgr->RemoveAbilitySessionInfo(unflaggedSession->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CacheAbilitySessionInfo_0700
 * @tc.desc: The snapshot source is the want actually sent: when the request want and the
 *           sent want carry different caller params, the sent want's values win.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CacheAbilitySessionInfo_007, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    AbilityRequest abilityRequest;
    abilityRequest.isWebSandBoxClone = false;
    // The request want carries stale/empty caller params (e.g. the hook-delegated reuse
    // path assembles the authoritative want on the session directly): the snapshot must
    // be measured against the sent want, not the request want.
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, std::string("com.test.stale"));

    const std::string sentCallerBundleName = "com.test.sent";
    const int32_t sentCallerUid = 44444;
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, sentCallerBundleName);
    sessionInfo->want.SetParam(Want::PARAM_RESV_CALLER_UID, sentCallerUid);

    mgr->CacheAbilitySessionInfo(sessionInfo, abilityRequest);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_EQ(info.callerBundleName, sentCallerBundleName);
    EXPECT_EQ(info.callerUid, sentCallerUid);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_0400
 * @tc.desc: SetSandboxCloneParamsForSession (record overload) with null sessionInfo returns early.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_004, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo = nullptr;
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    abilityRecord->SetAppIndex(2000);

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    EXPECT_EQ(sessionInfo, nullptr);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_0500
 * @tc.desc: SetSandboxCloneParamsForSession (record overload) with null abilityRecord returns early.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_005, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 30010;
    UIAbilityRecordPtr abilityRecord = nullptr;

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    EXPECT_EQ(sessionInfo->want.GetIntParam("ohos.dlp.params.index", -1), -1);
    AbilitySessionInfo info;
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_0600
 * @tc.desc: SetSandboxCloneParamsForSession (record overload) with non-sandbox-clone index is no-op.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_006, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 30020;
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    abilityRecord->SetAppIndex(0);

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    EXPECT_EQ(sessionInfo->want.GetIntParam("ohos.dlp.params.index", -1), -1);
    AbilitySessionInfo info;
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_0700
 * @tc.desc: SetSandboxCloneParamsForSession (record overload) with valid sandbox-clone index and
 *           sandboxCloneParams stores AbilitySessionInfo in map without setting DLP_INDEX in want.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_007, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 40010;
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    constexpr int32_t sandboxCloneIndex = 2000;
    abilityRecord->SetAppIndex(sandboxCloneIndex);
    const std::string callerBundleName = "com.test.cli.caller";
    const uint32_t callerTokenId = 537919265;
    const std::string creatorBundleName = "com.test.creator";
    auto params = std::make_shared<SandboxCloneParams>();
    params->callerBundleName = callerBundleName;
    params->callerTokenId = callerTokenId;
    params->creatorBundleName = creatorBundleName;
    abilityRecord->SetSandboxCloneParams(params);

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    EXPECT_EQ(sessionInfo->want.GetIntParam("ohos.dlp.params.index", -1), -1);
    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_TRUE(info.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, sandboxCloneIndex);
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    EXPECT_EQ(info.callerTokenId, callerTokenId);
    EXPECT_EQ(info.creatorBundleName, creatorBundleName);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_0800
 * @tc.desc: SetSandboxCloneParamsForSession (record overload) with valid sandbox-clone index but
 *           null sandboxCloneParams stores AbilitySessionInfo with empty caller info.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_008, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 40020;
    AbilityRequest abilityRequest;
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    constexpr int32_t sandboxCloneIndex = 2500;
    abilityRecord->SetAppIndex(sandboxCloneIndex);

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    EXPECT_EQ(sessionInfo->want.GetIntParam("ohos.dlp.params.index", -1), -1);
    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_TRUE(info.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, sandboxCloneIndex);
    EXPECT_TRUE(info.callerBundleName.empty());
    EXPECT_EQ(info.callerTokenId, 0u);
    EXPECT_TRUE(info.creatorBundleName.empty());
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_009
 * @tc.desc: SetSandboxCloneParamsForSession with sandboxCloneParams and want caller fields caches all caller info.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_009, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 40030;
    AbilityRequest abilityRequest;
    const int32_t callerUid = 22222;
    const int32_t callerPid = 33333;
    const std::string callerNativeName = "_native_proc";
    const std::string callerAbilityName = "CallerAbility";
    const std::string callerAppId = "com.test.caller_appId";
    const std::string callerAppIdentifier = "com.test.caller_appIdentifier";
    const int32_t callerAppCloneIndex = 44444;
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, callerAbilityName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_ID, callerAppId);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, callerAppIdentifier);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, callerAppCloneIndex);
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    constexpr int32_t sandboxCloneIndex = 2000;
    abilityRecord->SetAppIndex(sandboxCloneIndex);
    const std::string callerBundleName = "com.test.cli.caller";
    const uint32_t callerTokenId = 537919265;
    const std::string creatorBundleName = "com.test.creator";
    auto params = std::make_shared<SandboxCloneParams>();
    params->callerBundleName = callerBundleName;
    params->callerTokenId = callerTokenId;
    params->creatorBundleName = creatorBundleName;
    abilityRecord->SetSandboxCloneParams(params);
    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);
    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_TRUE(info.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, sandboxCloneIndex);
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    EXPECT_EQ(info.callerTokenId, callerTokenId);
    EXPECT_EQ(info.creatorBundleName, creatorBundleName);
    EXPECT_EQ(info.callerUid, callerUid);
    EXPECT_EQ(info.callerNativeName, callerNativeName);
    EXPECT_TRUE(info.hasCallerNativeName);
    EXPECT_EQ(info.callerAbilityName, callerAbilityName);
    EXPECT_EQ(info.callerAppId, callerAppId);
    EXPECT_EQ(info.callerAppIdentifier, callerAppIdentifier);
    EXPECT_EQ(info.callerAppCloneIndex, callerAppCloneIndex);
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: UIAbilityLifecycleManager_SetSandboxCloneParamsForSession_010
 * @tc.desc: SetSandboxCloneParamsForSession with null sandboxCloneParams falls back to want caller info.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, SetSandboxCloneParamsForSession_010, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    sptr<SessionInfo> sessionInfo(new SessionInfo());
    ASSERT_NE(sessionInfo, nullptr);
    sessionInfo->requestId = 40040;
    AbilityRequest abilityRequest;
    const uint32_t callerToken = 11111;
    const int32_t callerUid = 22222;
    const int32_t callerPid = 33333;
    const std::string callerBundleName = "com.test.caller";
    const std::string callerNativeName = "_native_proc";
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_TOKEN, static_cast<int32_t>(callerToken));
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_UID, callerUid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_PID, callerPid);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, callerBundleName);
    abilityRequest.want.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, callerNativeName);
    auto abilityRecord = std::make_shared<UIAbilityRecord>(
        abilityRequest.want, abilityRequest.abilityInfo, abilityRequest.appInfo, abilityRequest.requestCode);
    ASSERT_NE(abilityRecord, nullptr);
    constexpr int32_t sandboxCloneIndex = 2500;
    abilityRecord->SetAppIndex(sandboxCloneIndex);

    mgr->SetSandboxCloneParamsForSession(sessionInfo, abilityRecord);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(sessionInfo->requestId, info));
    EXPECT_TRUE(info.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, sandboxCloneIndex);
    EXPECT_EQ(info.callerBundleName, callerBundleName);
    EXPECT_EQ(info.callerTokenId, callerToken);
    EXPECT_EQ(info.callerUid, callerUid);
    EXPECT_EQ(info.callerPid, callerPid);
    EXPECT_EQ(info.callerNativeName, callerNativeName);
    EXPECT_TRUE(info.hasCallerNativeName);
    EXPECT_TRUE(info.creatorBundleName.empty());
    mgr->RemoveAbilitySessionInfo(sessionInfo->requestId);
}

/**
 * @tc.name: QueryCallerTokenIdForAnco_001
 * @tc.desc: Test QueryCallerTokenIdForAnco with empty callerInfoMap_
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, QueryCallerTokenIdForAnco_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();
    const std::string sessionId = "non_existent_session_id";
    uint32_t callerTokenId = 0;

    auto ret = mgr->QueryCallerTokenIdForAnco(sessionId, callerTokenId);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: QueryCallerTokenIdForAnco_002
 * @tc.desc: Test QueryCallerTokenIdForAnco with non-existent session ID
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, QueryCallerTokenIdForAnco_002, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with test data
    UIAbilityLifecycleManager::CallerInfo callerInfo;
    callerInfo.callerTokenId = 12345;
    callerInfo.targetWant.SetParam("testKey", std::string("testValue"));
    mgr->callerInfoMap_["existing_session_id"] = callerInfo;

    const std::string nonExistentSessionId = "non_existent_session_id";
    uint32_t callerTokenId = 0;

    auto ret = mgr->QueryCallerTokenIdForAnco(nonExistentSessionId, callerTokenId);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
}

/**
 * @tc.name: QueryCallerTokenIdForAnco_003
 * @tc.desc: Test QueryCallerTokenIdForAnco successfully
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, QueryCallerTokenIdForAnco_003, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with test data
    const std::string sessionId = "test_session_id";
    UIAbilityLifecycleManager::CallerInfo callerInfo;
    callerInfo.callerTokenId = 67890;
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_TOKEN, 11111);
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, std::string("com.test.bundle"));
    mgr->callerInfoMap_[sessionId] = callerInfo;

    uint32_t callerTokenId = 0;

    auto ret = mgr->QueryCallerTokenIdForAnco(sessionId, callerTokenId);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(callerTokenId, 67890);
}

/**
 * @tc.name: QueryCallerTokenIdForAnco_004
 * @tc.desc: Test QueryCallerTokenIdForAnco with multiple entries in callerInfoMap_
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, QueryCallerTokenIdForAnco_004, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with multiple entries
    UIAbilityLifecycleManager::CallerInfo callerInfo1;
    callerInfo1.callerTokenId = 11111;
    mgr->callerInfoMap_["session_id_1"] = callerInfo1;

    UIAbilityLifecycleManager::CallerInfo callerInfo2;
    callerInfo2.callerTokenId = 22222;
    mgr->callerInfoMap_["session_id_2"] = callerInfo2;

    UIAbilityLifecycleManager::CallerInfo callerInfo3;
    callerInfo3.callerTokenId = 33333;
    mgr->callerInfoMap_["session_id_3"] = callerInfo3;

    uint32_t callerTokenId = 0;

    // Query the second entry
    auto ret = mgr->QueryCallerTokenIdForAnco("session_id_2", callerTokenId);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_EQ(callerTokenId, 22222);
}

/**
 * @tc.name: UpdateTokenIdAndWantWithRealCallerInfo_001
 * @tc.desc: Test UpdateTokenIdAndWantWithRealCallerInfo with empty session ID in want
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, UpdateTokenIdAndWantWithRealCallerInfo_001, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    Want want;
    uint32_t realCallerTokenId = 0;

    mgr->UpdateTokenIdAndWantWithRealCallerInfo(want, realCallerTokenId);

    // Should return early without updating anything
    EXPECT_EQ(realCallerTokenId, 0);
}

/**
 * @tc.name: UpdateTokenIdAndWantWithRealCallerInfo_002
 * @tc.desc: Test UpdateTokenIdAndWantWithRealCallerInfo with non-existent session ID
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, UpdateTokenIdAndWantWithRealCallerInfo_002, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    const std::string nonExistentSessionId = "non_existent_session_id";
    Want want;
    want.SetParam("ohos.ability.param.sessionId", nonExistentSessionId);

    uint32_t realCallerTokenId = 0;

    mgr->UpdateTokenIdAndWantWithRealCallerInfo(want, realCallerTokenId);

    // Should return early without updating anything
    EXPECT_EQ(realCallerTokenId, 0);
}

/**
 * @tc.name: UpdateTokenIdAndWantWithRealCallerInfo_003
 * @tc.desc: Test UpdateTokenIdAndWantWithRealCallerInfo successfully
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, UpdateTokenIdAndWantWithRealCallerInfo_003, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with test data
    const std::string sessionId = "test_update_session_id";
    UIAbilityLifecycleManager::CallerInfo callerInfo;
    callerInfo.callerTokenId = 99999;
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_TOKEN, 11111);
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_UID, 22222);
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_PID, 33333);
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, std::string("com.update.test"));
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_ABILITY_NAME, std::string("UpdateAbility"));
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, 44444);
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_NATIVE_NAME, std::string("nativeName"));
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_APP_ID, std::string("appId"));
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER, std::string("appIdentifier"));
    mgr->callerInfoMap_[sessionId] = callerInfo;

    Want want;
    want.SetParam("ohos.ability.param.sessionId", sessionId);

    uint32_t realCallerTokenId = 0;

    mgr->UpdateTokenIdAndWantWithRealCallerInfo(want, realCallerTokenId);

    // Verify realCallerTokenId was updated
    EXPECT_EQ(realCallerTokenId, 99999);

    // Verify want parameters were updated
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_TOKEN, 0), 11111);
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_UID, 0), 22222);
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_PID, 0), 33333);
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME), "com.update.test");
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_ABILITY_NAME), "UpdateAbility");
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_APP_CLONE_INDEX, 0), 44444);
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_NATIVE_NAME), "nativeName");
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_APP_ID), "appId");
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_APP_IDENTIFIER), "appIdentifier");

    // Verify the entry was removed from callerInfoMap_
    EXPECT_TRUE(mgr->callerInfoMap_.empty());
}

/**
 * @tc.name: UpdateTokenIdAndWantWithRealCallerInfo_004
 * @tc.desc: Test UpdateTokenIdAndWantWithRealCallerInfo with partial caller info
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, UpdateTokenIdAndWantWithRealCallerInfo_004, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with partial data
    const std::string sessionId = "partial_session_id";
    UIAbilityLifecycleManager::CallerInfo callerInfo;
    callerInfo.callerTokenId = 55555;
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_TOKEN, 66666);
    // Only set some parameters
    callerInfo.targetWant.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, std::string("com.partial.test"));
    mgr->callerInfoMap_[sessionId] = callerInfo;

    Want want;
    want.SetParam("ohos.ability.param.sessionId", sessionId);

    uint32_t realCallerTokenId = 0;

    mgr->UpdateTokenIdAndWantWithRealCallerInfo(want, realCallerTokenId);

    // Verify realCallerTokenId was updated
    EXPECT_EQ(realCallerTokenId, 55555);

    // Verify set parameters were updated
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_TOKEN, 0), 66666);
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME), "com.partial.test");

    // Verify unset parameters use default values
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_UID, 0), 0);
    EXPECT_EQ(want.GetIntParam(Want::PARAM_RESV_CALLER_PID, 0), 0);

    // Verify the entry was removed from callerInfoMap_
    EXPECT_TRUE(mgr->callerInfoMap_.empty());
}

/**
 * @tc.name: UpdateTokenIdAndWantWithRealCallerInfo_005
 * @tc.desc: Test UpdateTokenIdAndWantWithRealCallerInfo with multiple entries
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, UpdateTokenIdAndWantWithRealCallerInfo_005, TestSize.Level1)
{
    auto mgr = std::make_unique<UIAbilityLifecycleManager>();

    // Populate callerInfoMap_ with multiple entries
    UIAbilityLifecycleManager::CallerInfo callerInfo1;
    callerInfo1.callerTokenId = 11111;
    mgr->callerInfoMap_["session_1"] = callerInfo1;

    UIAbilityLifecycleManager::CallerInfo callerInfo2;
    callerInfo2.callerTokenId = 22222;
    callerInfo2.targetWant.SetParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME, std::string("com.session2.test"));
    mgr->callerInfoMap_["session_2"] = callerInfo2;

    UIAbilityLifecycleManager::CallerInfo callerInfo3;
    callerInfo3.callerTokenId = 33333;
    mgr->callerInfoMap_["session_3"] = callerInfo3;

    Want want;
    want.SetParam("ohos.ability.param.sessionId", std::string("session_2"));

    uint32_t realCallerTokenId = 0;

    mgr->UpdateTokenIdAndWantWithRealCallerInfo(want, realCallerTokenId);

    // Verify correct entry was processed
    EXPECT_EQ(realCallerTokenId, 22222);
    EXPECT_EQ(want.GetStringParam(Want::PARAM_RESV_CALLER_BUNDLE_NAME), "com.session2.test");

    // Verify only one entry was removed
    EXPECT_EQ(mgr->callerInfoMap_.size(), 2);
    EXPECT_TRUE(mgr->callerInfoMap_.find("session_1") != mgr->callerInfoMap_.end());
    EXPECT_TRUE(mgr->callerInfoMap_.find("session_3") != mgr->callerInfoMap_.end());
    EXPECT_TRUE(mgr->callerInfoMap_.find("session_2") == mgr->callerInfoMap_.end());
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_001
 * @tc.desc: Test CheckStartByOEExt with non-OE extension request
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    
    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = false;  // Not an OE extension request

    int32_t requestId = 123;
    int32_t persistentId = 0;
    bool reuse = false;

    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);  // Should return true for non-OE extension
    EXPECT_EQ(persistentId, 0);
    EXPECT_EQ(reuse, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_002
 * @tc.desc: Test CheckStartByOEExt with valid OE extension request in SPECIFIED mode with empty flag
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = true;
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    abilityRequest.specifiedFlag = "";  // Empty flag

    int32_t requestId = 456;
    int32_t persistentId = 1;
    bool reuse = true;

    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);  // Should return true
    EXPECT_EQ(persistentId, 0);  // Should set persistentId to 0
    EXPECT_EQ(reuse, false);  // Should set reuse to false
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_003
 * @tc.desc: Test CheckStartByOEExt with valid OE extension request in SPECIFIED mode with non-empty flag
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_003, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = true;
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    abilityRequest.specifiedFlag = "test_flag";  // Non-empty flag

    int32_t requestId = 789;
    int32_t persistentId = 0;
    bool reuse = false;
    
    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);  // Should return true
    EXPECT_EQ(persistentId, 0);
    EXPECT_EQ(reuse, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_004
 * @tc.desc: Test CheckStartByOEExt with valid OE extension request in non-SPECIFIED mode
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_004, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = true;
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;  // Not SPECIFIED
    abilityRequest.specifiedFlag = "test_flag";

    int32_t requestId = 101;
    int32_t persistentId = 0;
    bool reuse = false;

    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);  // Should return true
    EXPECT_EQ(persistentId, 0);
    EXPECT_EQ(reuse, false);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_005
 * @tc.desc: Test CheckStartByOEExt with duplicate start detection (persistentId != 0)
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_005, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = true;
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;
    abilityRequest.specifiedFlag = "test_flag";

    int32_t requestId = 202;
    int32_t persistentId = 100;  // Non-zero persistentId
    bool reuse = true;  // Reuse is true - this indicates duplicate start

    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);
    EXPECT_EQ(persistentId, 100);  // Should remain unchanged
    EXPECT_EQ(reuse, true);  // Should remain unchanged

    abilityRequest.specifiedFlag.clear();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);

    EXPECT_TRUE(ret);
    EXPECT_EQ(persistentId, 100);  // Should remain unchanged
    EXPECT_EQ(reuse, true);  // Should remain unchanged

    auto abilityRecord = InitAbilityRecord();
    mgr->sessionAbilityMap_[persistentId] = abilityRecord;
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);

    abilityRequest.callerToken = abilityRecord->GetToken();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);

    abilityRecord->SetPid(0);
    auto ability2 = InitAbilityRecord();
    ability2->SetPid(1);
    abilityRequest.callerToken = ability2->GetToken();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_CheckStartByOEExt_006
 * @tc.desc: Test CheckStartByOEExt specified persistentId != 0
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, CheckStartByOEExt_006, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();

    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = true;
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    abilityRequest.specifiedFlag = "test_flag";

    int32_t requestId = 303;
    int32_t persistentId = 100;  // Non-zero persistentId
    bool reuse = false;

    auto ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);  // Should return true (not duplicate)

    auto abilityRecord = InitAbilityRecord();
    mgr->sessionAbilityMap_.emplace(persistentId, abilityRecord);
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);  // Should return true (not duplicate)

    abilityRequest.callerToken = abilityRecord->GetToken();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);  // Should return true (not duplicate)

    mgr->sessionAbilityMap_.clear();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);  // Should return true (not duplicate)

    mgr->sessionAbilityMap_[persistentId] = abilityRecord;
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_TRUE(ret);  // Should return true (not duplicate)

    abilityRecord->SetPid(0);
    auto ability2 = InitAbilityRecord();
    ability2->SetPid(1);
    abilityRequest.callerToken = ability2->GetToken();
    ret = mgr->CheckStartByOEExt(abilityRequest, requestId, persistentId, reuse);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: UIAbilityLifecycleManager_ExactSpecified_001
 * @tc.desc: ExactSpecified
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, ExactSpecified_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    // 000
    AbilityRequest abilityRequest;
    abilityRequest.isStartByOEExt = false;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, false);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    EXPECT_TRUE(mgr->ExactSpecified(abilityRequest));

    // 100
    abilityRequest.isStartByOEExt = true;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, false);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 110
    abilityRequest.isStartByOEExt = true;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 101
    abilityRequest.isStartByOEExt = true;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, false);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 111
    abilityRequest.isStartByOEExt = true;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 010
    abilityRequest.isStartByOEExt = false;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SPECIFIED;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 011
    abilityRequest.isStartByOEExt = false;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, true);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));

    // 001
    abilityRequest.isStartByOEExt = false;
    abilityRequest.want.SetParam(AAFwk::Want::DESTINATION_PLUGIN_ABILITY, false);
    abilityRequest.abilityInfo.launchMode = AppExecFwk::LaunchMode::SINGLETON;
    EXPECT_FALSE(mgr->ExactSpecified(abilityRequest));
}

/**
 * @tc.name: UIAbilityLifecycleManager_GetAbilitySessionInfo_001
 * @tc.desc: GetAbilitySessionInfo returns false when the map is empty.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, GetAbilitySessionInfo_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo info;
    int32_t requestId = 100;
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(requestId, info));
}

/**
 * @tc.name: UIAbilityLifecycleManager_GetAbilitySessionInfo_002
 * @tc.desc: GetAbilitySessionInfo returns false for a requestId that was never stored.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, GetAbilitySessionInfo_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo storeInfo;
    storeInfo.callerBundleName = "com.example.caller";
    storeInfo.callerTokenId = TEST_UID;
    storeInfo.isWebSandBoxClone = true;
    storeInfo.sandBoxCloneIndex = 1;
    mgr->StoreAbilitySessionInfo(1, storeInfo);

    AbilitySessionInfo info;
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(999, info));
}

/**
 * @tc.name: UIAbilityLifecycleManager_GetAbilitySessionInfo_003
 * @tc.desc: GetAbilitySessionInfo returns true and correct data after StoreAbilitySessionInfo.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, GetAbilitySessionInfo_003, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo storeInfo;
    storeInfo.callerBundleName = "com.example.caller";
    storeInfo.callerTokenId = TEST_UID;
    storeInfo.isWebSandBoxClone = true;
    storeInfo.sandBoxCloneIndex = 2;
    storeInfo.creatorBundleName = "com.example.creator";
    int32_t requestId = 200;
    mgr->StoreAbilitySessionInfo(requestId, storeInfo);

    AbilitySessionInfo info;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(requestId, info));
    EXPECT_EQ(info.callerBundleName, storeInfo.callerBundleName);
    EXPECT_EQ(info.callerTokenId, storeInfo.callerTokenId);
    EXPECT_EQ(info.isWebSandBoxClone, storeInfo.isWebSandBoxClone);
    EXPECT_EQ(info.sandBoxCloneIndex, storeInfo.sandBoxCloneIndex);
    EXPECT_EQ(info.creatorBundleName, storeInfo.creatorBundleName);
}

/**
 * @tc.name: UIAbilityLifecycleManager_GetAbilitySessionInfo_004
 * @tc.desc: GetAbilitySessionInfo retrieves the correct entry among multiple stored entries.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, GetAbilitySessionInfo_004, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo info1;
    info1.callerBundleName = "com.example.first";
    info1.callerTokenId = 1001;
    info1.isWebSandBoxClone = false;
    mgr->StoreAbilitySessionInfo(10, info1);

    AbilitySessionInfo info2;
    info2.callerBundleName = "com.example.second";
    info2.callerTokenId = 2002;
    info2.isWebSandBoxClone = true;
    info2.sandBoxCloneIndex = 3;
    mgr->StoreAbilitySessionInfo(20, info2);

    AbilitySessionInfo result1;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(10, result1));
    EXPECT_EQ(result1.callerBundleName, "com.example.first");
    EXPECT_EQ(result1.callerTokenId, 1001);
    EXPECT_FALSE(result1.isWebSandBoxClone);

    AbilitySessionInfo result2;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(20, result2));
    EXPECT_EQ(result2.callerBundleName, "com.example.second");
    EXPECT_EQ(result2.callerTokenId, 2002);
    EXPECT_TRUE(result2.isWebSandBoxClone);
    EXPECT_EQ(result2.sandBoxCloneIndex, 3);
}

/**
 * @tc.name: UIAbilityLifecycleManager_StoreAbilitySessionInfo_001
 * @tc.desc: StoreAbilitySessionInfo overwrites an existing entry for the same requestId.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, StoreAbilitySessionInfo_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    int32_t requestId = 300;
    AbilitySessionInfo info1;
    info1.callerBundleName = "com.example.original";
    info1.callerTokenId = 3001;
    info1.isWebSandBoxClone = false;
    mgr->StoreAbilitySessionInfo(requestId, info1);

    AbilitySessionInfo info2;
    info2.callerBundleName = "com.example.updated";
    info2.callerTokenId = 3002;
    info2.isWebSandBoxClone = true;
    info2.sandBoxCloneIndex = 5;
    mgr->StoreAbilitySessionInfo(requestId, info2);

    AbilitySessionInfo result;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(requestId, result));
    EXPECT_EQ(result.callerBundleName, "com.example.updated");
    EXPECT_EQ(result.callerTokenId, 3002);
    EXPECT_TRUE(result.isWebSandBoxClone);
    EXPECT_EQ(result.sandBoxCloneIndex, 5);
}

/**
 * @tc.name: UIAbilityLifecycleManager_StoreAbilitySessionInfo_002
 * @tc.desc: StoreAbilitySessionInfo stores default-constructed info and retrieves it correctly.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, StoreAbilitySessionInfo_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo info;
    int32_t requestId = 400;
    mgr->StoreAbilitySessionInfo(requestId, info);

    AbilitySessionInfo result;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(requestId, result));
    EXPECT_TRUE(result.callerBundleName.empty());
    EXPECT_EQ(result.callerTokenId, 0u);
    EXPECT_FALSE(result.isWebSandBoxClone);
    EXPECT_EQ(result.sandBoxCloneIndex, 0);
    EXPECT_TRUE(result.creatorBundleName.empty());
}

/**
 * @tc.name: UIAbilityLifecycleManager_RemoveAbilitySessionInfo_001
 * @tc.desc: RemoveAbilitySessionInfo removes a previously stored entry.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RemoveAbilitySessionInfo_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    int32_t requestId = 500;
    AbilitySessionInfo info;
    info.callerBundleName = "com.example.remove";
    info.callerTokenId = 5001;
    mgr->StoreAbilitySessionInfo(requestId, info);

    AbilitySessionInfo result;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(requestId, result));

    mgr->RemoveAbilitySessionInfo(requestId);
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(requestId, result));
}

/**
 * @tc.name: UIAbilityLifecycleManager_RemoveAbilitySessionInfo_002
 * @tc.desc: RemoveAbilitySessionInfo on a non-existent requestId does not crash and leaves other entries intact.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RemoveAbilitySessionInfo_002, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo info;
    info.callerBundleName = "com.example.keep";
    info.callerTokenId = 6001;
    mgr->StoreAbilitySessionInfo(600, info);

    mgr->RemoveAbilitySessionInfo(999);

    AbilitySessionInfo result;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(600, result));
    EXPECT_EQ(result.callerBundleName, "com.example.keep");
    EXPECT_EQ(result.callerTokenId, 6001);
}

/**
 * @tc.name: UIAbilityLifecycleManager_RemoveAbilitySessionInfo_003
 * @tc.desc: RemoveAbilitySessionInfo only removes the targeted entry among multiple entries.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, RemoveAbilitySessionInfo_003, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    AbilitySessionInfo info1;
    info1.callerBundleName = "com.example.first";
    mgr->StoreAbilitySessionInfo(700, info1);

    AbilitySessionInfo info2;
    info2.callerBundleName = "com.example.second";
    mgr->StoreAbilitySessionInfo(701, info2);

    AbilitySessionInfo info3;
    info3.callerBundleName = "com.example.third";
    mgr->StoreAbilitySessionInfo(702, info3);

    mgr->RemoveAbilitySessionInfo(701);

    AbilitySessionInfo result1;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(700, result1));
    EXPECT_EQ(result1.callerBundleName, "com.example.first");

    AbilitySessionInfo result2;
    EXPECT_FALSE(mgr->GetAbilitySessionInfo(701, result2));

    AbilitySessionInfo result3;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(702, result3));
    EXPECT_EQ(result3.callerBundleName, "com.example.third");
}

/**
 * @tc.name: UIAbilityLifecycleManager_StoreGetRemoveAbilitySessionInfo_001
 * @tc.desc: Store, get, remove, then get again to verify the full lifecycle.
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, StoreGetRemoveAbilitySessionInfo_001, TestSize.Level1)
{
    auto mgr = std::make_shared<UIAbilityLifecycleManager>();
    ASSERT_NE(mgr, nullptr);

    int32_t requestId = 800;
    AbilitySessionInfo info;
    info.callerBundleName = "com.example.lifecycle";
    info.callerTokenId = TEST_UID;
    info.isWebSandBoxClone = true;
    info.sandBoxCloneIndex = 8;
    info.creatorBundleName = "com.example.creator";

    mgr->StoreAbilitySessionInfo(requestId, info);
    EXPECT_EQ(mgr->abilitySessionInfoMap_.size(), 1u);

    AbilitySessionInfo getResult;
    EXPECT_TRUE(mgr->GetAbilitySessionInfo(requestId, getResult));
    EXPECT_EQ(getResult.callerBundleName, info.callerBundleName);
    EXPECT_EQ(getResult.callerTokenId, info.callerTokenId);
    EXPECT_EQ(getResult.isWebSandBoxClone, info.isWebSandBoxClone);
    EXPECT_EQ(getResult.sandBoxCloneIndex, info.sandBoxCloneIndex);
    EXPECT_EQ(getResult.creatorBundleName, info.creatorBundleName);

    mgr->RemoveAbilitySessionInfo(requestId);
    EXPECT_EQ(mgr->abilitySessionInfoMap_.size(), 0u);

    EXPECT_FALSE(mgr->GetAbilitySessionInfo(requestId, getResult));
}

/**
 * @tc.name: UIAbilityLifecycleManager_BuildStartSpecifiedParam_001
 * @tc.desc: BuildStartSpecifiedParam with null processOptions keeps defaults
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BuildStartSpecifiedParam_001, TestSize.Level1)
{
    AbilityRequest request;
    request.customProcess = "com.test.custom";
    request.startOptions.processOptions = nullptr;

    AbilityRuntime::StartSpecifiedParam param;
    UIAbilityLifecycleManager::BuildStartSpecifiedParam(request, 1001, param);

    EXPECT_EQ(param.requestId, 1001);
    EXPECT_EQ(param.customProcess, "com.test.custom");
    EXPECT_EQ(param.processMode, 0);
    EXPECT_FALSE(param.isPreloadStart);
}

/**
 * @tc.name: UIAbilityLifecycleManager_BuildStartSpecifiedParam_002
 * @tc.desc: BuildStartSpecifiedParam propagates processMode and isPreloadStart
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BuildStartSpecifiedParam_002, TestSize.Level1)
{
    AbilityRequest request;
    request.customProcess = "";
    request.startOptions.processOptions = std::make_shared<ProcessOptions>();
    request.startOptions.processOptions->processMode = ProcessMode::NEW_PROCESS_ATTACH_TO_PARENT;
    request.startOptions.processOptions->isPreloadStart = true;

    AbilityRuntime::StartSpecifiedParam param;
    UIAbilityLifecycleManager::BuildStartSpecifiedParam(request, 2002, param);

    EXPECT_EQ(param.requestId, 2002);
    EXPECT_EQ(param.processMode, static_cast<int32_t>(ProcessMode::NEW_PROCESS_ATTACH_TO_PARENT));
    EXPECT_TRUE(param.isPreloadStart);
}

/**
 * @tc.name: UIAbilityLifecycleManager_BuildStartSpecifiedParam_003
 * @tc.desc: BuildStartSpecifiedParam propagates customProcess
 * @tc.type: FUNC
 */
HWTEST_F(UIAbilityLifecycleManagerSecondTest, BuildStartSpecifiedParam_003, TestSize.Level1)
{
    AbilityRequest request;
    request.customProcess = "com.example.proc";
    request.startOptions.processOptions = std::make_shared<ProcessOptions>();
    request.startOptions.processOptions->processMode = ProcessMode::UNSPECIFIED;
    request.startOptions.processOptions->isPreloadStart = false;

    AbilityRuntime::StartSpecifiedParam param;
    UIAbilityLifecycleManager::BuildStartSpecifiedParam(request, 0, param);

    EXPECT_EQ(param.customProcess, "com.example.proc");
    EXPECT_EQ(param.processMode, static_cast<int32_t>(ProcessMode::UNSPECIFIED));
    EXPECT_FALSE(param.isPreloadStart);
}
}  // namespace AAFwk
}  // namespace OHOS