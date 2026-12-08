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

#define private public
#define protected public
#include "ability_running_record.h"
#include "app_mgr_service_inner.h"
#include "app_running_record.h"
#include "app_state_observer_manager.h"
#undef private
#undef protected
#include "mock_ability_token.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int32_t RECORD_ID = 1;

// Test-local AppStateObserverManager instance injected via the link-time mock
// (AppMgrServiceInner::StateChangedNotifyObserver override below).
std::shared_ptr<AppStateObserverManager> g_appStateObserverManager = nullptr;
}

class MockApplicationStateObserver : public IApplicationStateObserver {
public:
    MockApplicationStateObserver() = default;
    virtual ~MockApplicationStateObserver() = default;
    MOCK_METHOD(void, OnForegroundApplicationChanged, (const AppStateData &appStateData), (override));
    MOCK_METHOD(void, OnAbilityStateChanged, (const AbilityStateData &abilityStateData), (override));
    MOCK_METHOD(void, OnExtensionStateChanged, (const AbilityStateData &abilityStateData), (override));
    MOCK_METHOD(void, OnProcessCreated, (const ProcessData &processData), (override));
    MOCK_METHOD(void, OnProcessStateChanged, (const ProcessData &processData), (override));
    MOCK_METHOD(void, OnProcessDied, (const ProcessData &processData), (override));
    MOCK_METHOD(void, OnApplicationStateChanged, (const AppStateData &appStateData), (override));
    MOCK_METHOD(void, OnAppStateChanged, (const AppStateData &appStateData), (override));

    sptr<IRemoteObject> AsObject() override
    {
        return {};
    }
};

class MockTaskHandlerWrap : public AAFwk::TaskHandlerWrap {
public:
    explicit MockTaskHandlerWrap(const std::string& queueName = "") : TaskHandlerWrap(queueName) {};
    virtual ~MockTaskHandlerWrap() {};

    std::shared_ptr<AAFwk::InnerTaskHandle> SubmitTaskInner(
        std::function<void()>&& task, const AAFwk::TaskAttribute& taskAttr) override
    {
        task();
        return nullptr;
    }

    bool CancelTaskInner(const std::shared_ptr<AAFwk::InnerTaskHandle>& taskHandle) override
    {
        return false;
    }

    void WaitTaskInner(const std::shared_ptr<AAFwk::InnerTaskHandle>& taskHandle) override
    {
        return;
    }
};

// Link-time mock: this strong definition in the executable interposes the same
// symbol exported by libappms.z.so. Calls from AppRunningRecord::StateChangedNotifyObserver
// (inside libappms) go through the PLT (R_ARM_JUMP_SLOT), so at runtime they resolve here
// (executable-first) instead of libappms's own forwarding implementation. This bypasses the
// DelayedSingleton<AppStateObserverManager> storage, which cannot be configured from the
// executable side across the DSO boundary, and routes the notification to the test-local
// instance configured by each case (see g_appStateObserverManager).
// The executable does not need -rdynamic for this: lld automatically exports
// executable-side definitions that match linked shared-library symbols, which also keeps
// this function alive under --gc-sections.
void AppMgrServiceInner::StateChangedNotifyObserver(const AbilityStateData abilityStateData, bool isAbility,
    bool isFromWindowFocusChanged, BundleType bundleType)
{
    if (g_appStateObserverManager != nullptr) {
        g_appStateObserverManager->StateChangedNotifyObserver(
            abilityStateData, isAbility, isFromWindowFocusChanged, bundleType);
    }
}

class AppRunningRecordSecondTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void AppRunningRecordSecondTest::SetUpTestCase()
{}

void AppRunningRecordSecondTest::TearDownTestCase()
{}

void AppRunningRecordSecondTest::SetUp()
{}

void AppRunningRecordSecondTest::TearDown()
{
    // Safety net for cases aborted by ASSERT failures: release the manager so a stale
    // instance never leaks into the next case.
    g_appStateObserverManager = nullptr;
}

/**
 * @tc.name: AppRunningRecord_AbilityFocused_UIExtension_0100
 * @tc.desc: Test AbilityFocused with UIExtension, no state notify but focus flag and process focus updated.
 * @tc.type: FUNC
 */
HWTEST_F(AppRunningRecordSecondTest, AppRunningRecord_AbilityFocused_UIExtension_0100, TestSize.Level1)
{
    auto manager = std::make_shared<AppStateObserverManager>();
    ASSERT_NE(manager, nullptr);
    manager->handler_ = std::make_shared<MockTaskHandlerWrap>();
    g_appStateObserverManager = manager;
    auto mockObserver = new MockApplicationStateObserver();
    sptr<IApplicationStateObserver> observer(mockObserver);
    manager->appStateObserverMap_.emplace(observer, AppStateObserverInfo{});

    auto serviceInner = std::make_shared<AppMgrServiceInner>();
    std::shared_ptr<ApplicationInfo> appInfo = std::make_shared<ApplicationInfo>();
    auto appRunningRecord = std::make_shared<AppRunningRecord>(appInfo, RECORD_ID, "processName");
    appRunningRecord->appMgrServiceInner_ = serviceInner;
    appRunningRecord->isFocused_ = false;

    auto abilityInfo = std::make_shared<AbilityInfo>();
    abilityInfo->type = AbilityType::EXTENSION;
    abilityInfo->extensionAbilityType = ExtensionAbilityType::UI;
    sptr<IRemoteObject> token = new (std::nothrow) MockAbilityToken();
    auto ability = std::make_shared<AbilityRunningRecord>(abilityInfo, token, 1);
    ability->SetState(AbilityState::ABILITY_STATE_FOREGROUND);

    EXPECT_CALL(*mockObserver, OnExtensionStateChanged(_)).Times(0);
    EXPECT_CALL(*mockObserver, OnAbilityStateChanged(_)).Times(0);

    auto result = appRunningRecord->AbilityFocused(ability);
    EXPECT_TRUE(result);
    EXPECT_TRUE(ability->GetFocusFlag());
    EXPECT_TRUE(appRunningRecord->isFocused_);

    manager->appStateObserverMap_.clear();
    manager->handler_ = nullptr;
    g_appStateObserverManager = nullptr;
}

/**
 * @tc.name: AppRunningRecord_AbilityFocused_Extension_0100
 * @tc.desc: Test AbilityFocused with non-UI extension still notifies extension state.
 * @tc.type: FUNC
 */
HWTEST_F(AppRunningRecordSecondTest, AppRunningRecord_AbilityFocused_Extension_0100, TestSize.Level1)
{
    auto manager = std::make_shared<AppStateObserverManager>();
    ASSERT_NE(manager, nullptr);
    manager->handler_ = std::make_shared<MockTaskHandlerWrap>();
    g_appStateObserverManager = manager;
    auto mockObserver = new MockApplicationStateObserver();
    sptr<IApplicationStateObserver> observer(mockObserver);
    manager->appStateObserverMap_.emplace(observer, AppStateObserverInfo{});

    auto serviceInner = std::make_shared<AppMgrServiceInner>();
    std::shared_ptr<ApplicationInfo> appInfo = std::make_shared<ApplicationInfo>();
    auto appRunningRecord = std::make_shared<AppRunningRecord>(appInfo, RECORD_ID, "processName");
    appRunningRecord->appMgrServiceInner_ = serviceInner;
    appRunningRecord->isFocused_ = false;

    auto abilityInfo = std::make_shared<AbilityInfo>();
    abilityInfo->type = AbilityType::EXTENSION;
    abilityInfo->extensionAbilityType = ExtensionAbilityType::SERVICE;
    sptr<IRemoteObject> token = new (std::nothrow) MockAbilityToken();
    auto ability = std::make_shared<AbilityRunningRecord>(abilityInfo, token, 1);

    EXPECT_CALL(*mockObserver, OnExtensionStateChanged(_)).Times(1);
    EXPECT_CALL(*mockObserver, OnAbilityStateChanged(_)).Times(0);

    auto result = appRunningRecord->AbilityFocused(ability);
    EXPECT_TRUE(result);

    manager->appStateObserverMap_.clear();
    manager->handler_ = nullptr;
    g_appStateObserverManager = nullptr;
}

/**
 * @tc.name: AppRunningRecord_AbilityFocused_UIAbility_0100
 * @tc.desc: Test AbilityFocused with UIAbility still notifies ability state.
 * @tc.type: FUNC
 */
HWTEST_F(AppRunningRecordSecondTest, AppRunningRecord_AbilityFocused_UIAbility_0100, TestSize.Level1)
{
    auto manager = std::make_shared<AppStateObserverManager>();
    ASSERT_NE(manager, nullptr);
    manager->handler_ = std::make_shared<MockTaskHandlerWrap>();
    g_appStateObserverManager = manager;
    auto mockObserver = new MockApplicationStateObserver();
    sptr<IApplicationStateObserver> observer(mockObserver);
    manager->appStateObserverMap_.emplace(observer, AppStateObserverInfo{});

    auto serviceInner = std::make_shared<AppMgrServiceInner>();
    std::shared_ptr<ApplicationInfo> appInfo = std::make_shared<ApplicationInfo>();
    auto appRunningRecord = std::make_shared<AppRunningRecord>(appInfo, RECORD_ID, "processName");
    appRunningRecord->appMgrServiceInner_ = serviceInner;
    appRunningRecord->isFocused_ = false;

    auto abilityInfo = std::make_shared<AbilityInfo>();
    abilityInfo->type = AbilityType::PAGE;
    sptr<IRemoteObject> token = new (std::nothrow) MockAbilityToken();
    auto ability = std::make_shared<AbilityRunningRecord>(abilityInfo, token, 1);

    EXPECT_CALL(*mockObserver, OnAbilityStateChanged(_)).Times(1);
    EXPECT_CALL(*mockObserver, OnExtensionStateChanged(_)).Times(0);

    auto result = appRunningRecord->AbilityFocused(ability);
    EXPECT_TRUE(result);

    manager->appStateObserverMap_.clear();
    manager->handler_ = nullptr;
    g_appStateObserverManager = nullptr;
}

/**
 * @tc.name: AppRunningRecord_AbilityUnfocused_UIExtension_0100
 * @tc.desc: Test AbilityUnfocused with UIExtension, no state notify but focus flag cleared.
 * @tc.type: FUNC
 */
HWTEST_F(AppRunningRecordSecondTest, AppRunningRecord_AbilityUnfocused_UIExtension_0100, TestSize.Level1)
{
    auto manager = std::make_shared<AppStateObserverManager>();
    ASSERT_NE(manager, nullptr);
    manager->handler_ = std::make_shared<MockTaskHandlerWrap>();
    g_appStateObserverManager = manager;
    auto mockObserver = new MockApplicationStateObserver();
    sptr<IApplicationStateObserver> observer(mockObserver);
    manager->appStateObserverMap_.emplace(observer, AppStateObserverInfo{});

    auto serviceInner = std::make_shared<AppMgrServiceInner>();
    std::shared_ptr<ApplicationInfo> appInfo = std::make_shared<ApplicationInfo>();
    auto appRunningRecord = std::make_shared<AppRunningRecord>(appInfo, RECORD_ID, "processName");
    appRunningRecord->appMgrServiceInner_ = serviceInner;
    appRunningRecord->isFocused_ = true;

    auto abilityInfo = std::make_shared<AbilityInfo>();
    abilityInfo->type = AbilityType::EXTENSION;
    abilityInfo->extensionAbilityType = ExtensionAbilityType::UI;
    sptr<IRemoteObject> token = new (std::nothrow) MockAbilityToken();
    auto ability = std::make_shared<AbilityRunningRecord>(abilityInfo, token, 1);
    ability->UpdateFocusState(true);

    EXPECT_CALL(*mockObserver, OnExtensionStateChanged(_)).Times(0);
    EXPECT_CALL(*mockObserver, OnAbilityStateChanged(_)).Times(0);

    auto result = appRunningRecord->AbilityUnfocused(ability);
    EXPECT_TRUE(result);
    EXPECT_FALSE(ability->GetFocusFlag());

    manager->appStateObserverMap_.clear();
    manager->handler_ = nullptr;
    g_appStateObserverManager = nullptr;
}
} // namespace AppExecFwk
} // namespace OHOS
