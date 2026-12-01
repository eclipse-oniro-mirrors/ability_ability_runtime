/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include "ability.h"
#include "ability_handler.h"
#include "insight_intent_executor_info.h"
#include "ohos_application.h"
#include "mock_ability_token.h"
#include "runtime.h"
#include "service_extension.h"
#include "service_extension_context.h"

#include "iremote_object.h"

using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
class AbilityServiceExtensionTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void AbilityServiceExtensionTest::SetUpTestCase(void)
{}

void AbilityServiceExtensionTest::TearDownTestCase(void)
{}

void AbilityServiceExtensionTest::SetUp()
{}

void AbilityServiceExtensionTest::TearDown()
{}

/*
 * Minimal Runtime implementation: ServiceExtension::Create only reaches the creator/language switch
 * with a non-null runtime, so SetCreator tests need an instantiable Runtime.
 */
class MockRuntime : public Runtime {
public:
    MockRuntime() = default;
    ~MockRuntime() override = default;

    Language GetLanguage() const override
    {
        return Language::UNKNOWN;
    }

    void StartDebugMode(const DebugOption debugOption) override {}
    void DumpHeapSnapshot(bool isPrivate) override {}
    void DumpCpuProfile() override {}
    void DestroyHeapProfiler() override {}
    void ForceFullGC() override {}
    void ForceFullGC(uint32_t tid) override {}
    void DumpHeapSnapshot(uint32_t tid, bool isFullGC, bool isBinary = false) override {}
    void AllowCrossThreadExecution() override {}
    void GetHeapPrepare() override {}
    void NotifyApplicationState(bool isBackground) override {}
    bool SuspendVM(uint32_t tid) override
    {
        return false;
    }
    void ResumeVM(uint32_t tid) override {}
    void PreloadSystemModule(const std::string& moduleName) override {}
    void PreloadMainAbility(const std::string& moduleName, const std::string& srcPath,
        const std::string& hapPath, bool isEsMode, const std::string& srcEntrance) override {}
    void PreloadModule(const std::string& moduleName, const std::string& srcPath,
        const std::string& hapPath, bool isEsMode, bool useCommonTrunk) override {}
    void FinishPreload() override {}
    bool LoadRepairPatch(const std::string& patchFile, const std::string& baseFile) override
    {
        return false;
    }
    bool NotifyHotReloadPage() override
    {
        return false;
    }
    bool UnLoadRepairPatch(const std::string& patchFile) override
    {
        return false;
    }
    void RegisterQuickFixQueryFunc(const std::map<std::string, std::string>& moduleAndPath) override {}
    void StartProfiler(const DebugOption debugOption) override {}
    void SetDeviceDisconnectCallback(const std::function<bool()> &cb) override {}
};

/*
 * creator_ is a static member of ServiceExtension: restore it no matter how a test exits so the
 * default Create path of the other cases in this binary stays intact.
 */
struct CreatorResetGuard {
    ~CreatorResetGuard()
    {
        ServiceExtension::SetCreator(nullptr);
    }
};

/*
 * Feature: ServiceExtension
 * Function: SetCreator
 * SubFunction: NA
 * FunctionPoints: SetCreator
 * EnvConditions: NA
 * CaseDescription: Test that Create uses the creator registered by SetCreator when runtime is valid.
 */
HWTEST_F(AbilityServiceExtensionTest, SetCreator_0100, TestSize.Level1)
{
    CreatorResetGuard guard;
    bool creatorInvoked = false;
    ServiceExtension* creatorResult = new ServiceExtension();
    ServiceExtension::SetCreator(
        [&creatorInvoked, creatorResult](const std::unique_ptr<Runtime>& runtime) {
            creatorInvoked = (runtime != nullptr);
            return creatorResult;
        });

    std::unique_ptr<Runtime> runtime = std::unique_ptr<Runtime>(new MockRuntime());
    ServiceExtension* serviceExtension = ServiceExtension::Create(runtime);
    EXPECT_EQ(serviceExtension, creatorResult);
    EXPECT_TRUE(creatorInvoked);

    delete serviceExtension;
}

/*
 * Feature: ServiceExtension
 * Function: SetCreator
 * SubFunction: NA
 * FunctionPoints: SetCreator
 * EnvConditions: NA
 * CaseDescription: Test that Create falls back to the default branch after SetCreator(nullptr).
 */
HWTEST_F(AbilityServiceExtensionTest, SetCreator_0200, TestSize.Level1)
{
    CreatorResetGuard guard;
    ServiceExtension::SetCreator(nullptr);

    std::unique_ptr<Runtime> runtime = std::unique_ptr<Runtime>(new MockRuntime());
    ServiceExtension* serviceExtension = ServiceExtension::Create(runtime);
    EXPECT_NE(serviceExtension, nullptr);

    delete serviceExtension;
}

/*
 * Feature: ServiceExtension
 * Function: SetCreator
 * SubFunction: NA
 * FunctionPoints: SetCreator
 * EnvConditions: NA
 * CaseDescription: Test that SetCreator(nullptr) takes effect after a creator was registered.
 */
HWTEST_F(AbilityServiceExtensionTest, SetCreator_0300, TestSize.Level1)
{
    CreatorResetGuard guard;
    bool creatorInvoked = false;
    ServiceExtension::SetCreator(
        [&creatorInvoked](const std::unique_ptr<Runtime>& runtime) {
            creatorInvoked = true;
            return new ServiceExtension();
        });

    std::unique_ptr<Runtime> runtime = std::unique_ptr<Runtime>(new MockRuntime());
    ServiceExtension* first = ServiceExtension::Create(runtime);
    EXPECT_NE(first, nullptr);
    EXPECT_TRUE(creatorInvoked);
    delete first;

    ServiceExtension::SetCreator(nullptr);
    creatorInvoked = false;
    ServiceExtension* second = ServiceExtension::Create(runtime);
    EXPECT_NE(second, nullptr);
    EXPECT_FALSE(creatorInvoked);
    delete second;
}

/*
 * Feature: ServiceExtension
 * Function: Create
 * SubFunction: NA
 * FunctionPoints: Create
 * EnvConditions: NA
 * CaseDescription: Test the function of Create to create a ServiceExtension instance.
 */
HWTEST_F(AbilityServiceExtensionTest, Create_0100, TestSize.Level1)
{
    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);
}

/*
 * Feature: ServiceExtension
 * Function: CreateAndInitContext
 * SubFunction: NA
 * FunctionPoints: CreateAndInitContext
 * EnvConditions: NA
 * CaseDescription: Test the function of CreateAndInitContext.
 */
HWTEST_F(AbilityServiceExtensionTest, CreateAndInitContext_0100, TestSize.Level1)
{
    std::shared_ptr<AbilityInfo> abilityInfo = std::make_shared<AbilityInfo>();
    sptr<IRemoteObject> token(new (std::nothrow) MockAbilityToken());

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    std::shared_ptr<AbilityRuntime::ContextImpl> contextImpl = std::make_shared<AbilityRuntime::ContextImpl>();
    std::shared_ptr<AbilityRuntime::ApplicationContext> applicationContext =
        AbilityRuntime::ApplicationContext::GetInstance();
    applicationContext->AttachContextImpl(contextImpl);
    application->SetApplicationContext(applicationContext);

    auto record = std::make_shared<AbilityLocalRecord>(abilityInfo, token, nullptr, 0);
    std::shared_ptr<AbilityHandler> handler = std::make_shared<AbilityHandler>(nullptr);

    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);

    serviceExtension->Init(record, application, handler, token);

    std::shared_ptr<ServiceExtensionContext> context =
        serviceExtension->CreateAndInitContext(record, application, handler, token);
    EXPECT_NE(context, nullptr);
}

/*
 * Feature: ServiceExtension
 * Function: Init
 * SubFunction: NA
 * FunctionPoints: Init
 * EnvConditions: NA
 * CaseDescription: Test the function of Init.
 */
HWTEST_F(AbilityServiceExtensionTest, Init_0100, TestSize.Level1)
{
    std::shared_ptr<AbilityInfo> abilityInfo = std::make_shared<AbilityInfo>();
    sptr<IRemoteObject> token(new (std::nothrow) MockAbilityToken());

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    std::shared_ptr<AbilityRuntime::ContextImpl> contextImpl = std::make_shared<AbilityRuntime::ContextImpl>();
    std::shared_ptr<AbilityRuntime::ApplicationContext> applicationContext =
        AbilityRuntime::ApplicationContext::GetInstance();
    applicationContext->AttachContextImpl(contextImpl);
    application->SetApplicationContext(applicationContext);

    auto record = std::make_shared<AbilityLocalRecord>(abilityInfo, token, nullptr, 0);
    std::shared_ptr<AbilityHandler> handler = std::make_shared<AbilityHandler>(nullptr);

    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);

    GTEST_LOG_(INFO) << "service extension Init start";

    serviceExtension->Init(record, application, handler, token);

    GTEST_LOG_(INFO) << "service extension Init end";
}

/*
 * Feature: ServiceExtension
 * Function: Init
 * SubFunction: NA
 * FunctionPoints: OnConfigurationUpdated
 * EnvConditions: NA
 * CaseDescription: Test the function of OnConfigurationUpdated.
 */
HWTEST_F(AbilityServiceExtensionTest, OnConfigurationUpdated_0100, TestSize.Level1)
{
    std::shared_ptr<AbilityInfo> abilityInfo = std::make_shared<AbilityInfo>();
    sptr<IRemoteObject> token(new (std::nothrow) MockAbilityToken());

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    std::shared_ptr<AbilityRuntime::ContextImpl> contextImpl = std::make_shared<AbilityRuntime::ContextImpl>();
    std::shared_ptr<AbilityRuntime::ApplicationContext> applicationContext =
        AbilityRuntime::ApplicationContext::GetInstance();
    applicationContext->AttachContextImpl(contextImpl);
    application->SetApplicationContext(applicationContext);

    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);

    GTEST_LOG_(INFO) << "service extension Init start";

    AppExecFwk::Configuration configuration;
    serviceExtension->OnConfigurationUpdated(configuration);
    
    uint64_t intentId = 0;
    AppExecFwk::InsightIntentExecuteResult result;
    serviceExtension->OnInsightIntentExecuteDone(intentId, result);

    GTEST_LOG_(INFO) << "service extension Init end";
}

/*
 * Feature: ServiceExtension
 * Function: GetInsightIntentExecutorInfo
 * SubFunction: NA
 * FunctionPoints: GetInsightIntentExecutorInfo
 * EnvConditions: NA
 * CaseDescription: Test the function of GetInsightIntentExecutorInfo.
 */
HWTEST_F(AbilityServiceExtensionTest, GetInsightIntentExecutorInfo_0100, TestSize.Level1)
{
    Want want;
    OHOS::AbilityRuntime::InsightIntentExecutorInfo executorInfo;
    auto executeParam = std::make_shared<InsightIntentExecuteParam>();
    EXPECT_NE(executeParam, nullptr);
    std::shared_ptr<AbilityInfo> abilityInfo = std::make_shared<AbilityInfo>();
    sptr<IRemoteObject> token(new (std::nothrow) MockAbilityToken());

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    std::shared_ptr<AbilityRuntime::ContextImpl> contextImpl = std::make_shared<AbilityRuntime::ContextImpl>();
    std::shared_ptr<AbilityRuntime::ApplicationContext> applicationContext =
        AbilityRuntime::ApplicationContext::GetInstance();
    applicationContext->AttachContextImpl(contextImpl);
    application->SetApplicationContext(applicationContext);

    auto record = std::make_shared<AbilityLocalRecord>(abilityInfo, token, nullptr, 0);
    std::shared_ptr<AbilityHandler> handler = std::make_shared<AbilityHandler>(nullptr);

    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);

    GTEST_LOG_(INFO) << "service extension Init start";

    serviceExtension->Init(record, application, handler, token);

    GTEST_LOG_(INFO) << "service extension Init end";
    auto ret = serviceExtension->GetInsightIntentExecutorInfo(want, executeParam, executorInfo);
    EXPECT_TRUE(ret);
}

/*
 * Feature: ServiceExtension
 * Function: GetInsightIntentExecutorInfo
 * SubFunction: NA
 * FunctionPoints: GetInsightIntentExecutorInfo
 * EnvConditions: NA
 * CaseDescription: Test the function of GetInsightIntentExecutorInfo.
 */
HWTEST_F(AbilityServiceExtensionTest, GetInsightIntentExecutorInfo_0200, TestSize.Level1)
{
    Want want;
    auto abilityInfo_ = std::make_shared<AbilityInfo>();
    EXPECT_NE(abilityInfo_, nullptr);
    OHOS::AbilityRuntime::InsightIntentExecutorInfo executorInfo;
    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);
    auto ret = serviceExtension->GetInsightIntentExecutorInfo(want, nullptr, executorInfo);
    EXPECT_FALSE(ret);
}

/*
 * Feature: ServiceExtension
 * Function: OnInsightIntentExecuteDone
 * SubFunction: NA
 * FunctionPoints: OnInsightIntentExecuteDone
 * EnvConditions: NA
 * CaseDescription: Test the function of OnInsightIntentExecuteDone.
 */
HWTEST_F(AbilityServiceExtensionTest, OnInsightIntentExecuteDone_0100, TestSize.Level1)
{
    uint64_t intentId = 0;
    InsightIntentExecuteResult result;
    std::shared_ptr<AbilityInfo> abilityInfo = std::make_shared<AbilityInfo>();
    sptr<IRemoteObject> token(new (std::nothrow) MockAbilityToken());

    std::shared_ptr<OHOSApplication> application = std::make_shared<OHOSApplication>();
    std::shared_ptr<AbilityRuntime::ContextImpl> contextImpl = std::make_shared<AbilityRuntime::ContextImpl>();
    std::shared_ptr<AbilityRuntime::ApplicationContext> applicationContext =
        AbilityRuntime::ApplicationContext::GetInstance();
    applicationContext->AttachContextImpl(contextImpl);
    application->SetApplicationContext(applicationContext);

    auto record = std::make_shared<AbilityLocalRecord>(abilityInfo, token, nullptr, 0);
    std::shared_ptr<AbilityHandler> handler = std::make_shared<AbilityHandler>(nullptr);

    ServiceExtension* serviceExtension = ServiceExtension::Create(nullptr);
    EXPECT_NE(serviceExtension, nullptr);

    GTEST_LOG_(INFO) << "service extension Init start";

    serviceExtension->Init(record, application, handler, token);

    GTEST_LOG_(INFO) << "service extension Init end";
    auto ret = serviceExtension->OnInsightIntentExecuteDone(intentId, result);
    EXPECT_TRUE(ret);
}
}  // namespace AbilityRuntime
}  // namespace OHOS