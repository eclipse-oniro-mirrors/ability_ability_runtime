/*
 * Copyright (c) 2025 Huawei Device Co., Ltd.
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

#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "ipc_object_stub.h"
#include "mock_app_mgr_service.h"
#include "mock_bundle_manager.h"
#include "mock_system_ability_manager.h"
#include "quick_fix_utils.h"
#include "system_ability_definition.h"
#include "bundle_mgr_helper.h"
#include "iservice_registry.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
namespace {
constexpr int32_t CUSTOM_SA_ID = 80001;

class NullQuickFixBundleMgrService : public AppExecFwk::BundleMgrService {
public:
    sptr<AppExecFwk::IQuickFixManager> GetQuickFixManagerProxy() override
    {
        ++callCount_;
        return nullptr;
    }

    int32_t callCount_ = 0;
};
} // namespace

class QuickFixUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    sptr<ISystemAbilityManager> savedSam_ = nullptr;
    sptr<AppExecFwk::MockSystemAbilityManager> mockSam_ = nullptr;
    sptr<AppExecFwk::IBundleMgr> savedBundleMgr_ = nullptr;
    bool savedBmsReady_ = true;
    std::shared_ptr<AppExecFwk::BundleMgrHelper> bundleMgrHelper_ = nullptr;
};

void QuickFixUtilsTest::SetUpTestCase(void)
{}

void QuickFixUtilsTest::TearDownTestCase(void)
{}

void QuickFixUtilsTest::SetUp()
{
    savedSam_ = SystemAbilityManagerClient::GetInstance().systemAbilityManager_;
    mockSam_ = new (std::nothrow) AppExecFwk::MockSystemAbilityManager();
    ASSERT_NE(mockSam_, nullptr);
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = mockSam_;

    bundleMgrHelper_ = DelayedSingleton<AppExecFwk::BundleMgrHelper>::GetInstance();
    ASSERT_NE(bundleMgrHelper_, nullptr);
    savedBundleMgr_ = bundleMgrHelper_->bundleMgr_;
    savedBmsReady_ = bundleMgrHelper_->bmsReady_;
    bundleMgrHelper_->bundleMgr_ = nullptr;
    bundleMgrHelper_->bmsReady_ = true;
}

void QuickFixUtilsTest::TearDown()
{
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = savedSam_;
    if (bundleMgrHelper_ != nullptr) {
        bundleMgrHelper_->bundleMgr_ = savedBundleMgr_;
        bundleMgrHelper_->bmsReady_ = savedBmsReady_;
    }
}

/**
 * @tc.name: GetRemoteObjectOfSystemAbility_001
 * @tc.desc: a system ability returned by samgr is passed through unchanged.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetRemoteObjectOfSystemAbility_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    sptr<IRemoteObject> remoteObject = new (std::nothrow) IPCObjectStub(u"test.remote");
    ASSERT_NE(remoteObject, nullptr);
    EXPECT_CALL(*mockSam_, GetSystemAbility(CUSTOM_SA_ID)).WillOnce(Return(remoteObject));

    auto result = QuickFixUtil::GetRemoteObjectOfSystemAbility(CUSTOM_SA_ID);

    EXPECT_EQ(result, remoteObject);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetRemoteObjectOfSystemAbility_002
 * @tc.desc: a null samgr causes GetRemoteObjectOfSystemAbility to return nullptr.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetRemoteObjectOfSystemAbility_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    SystemAbilityManagerClient::GetInstance().systemAbilityManager_ = nullptr;

    auto result = QuickFixUtil::GetRemoteObjectOfSystemAbility(CUSTOM_SA_ID);

    EXPECT_EQ(result, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetRemoteObjectOfSystemAbility_003
 * @tc.desc: a null system ability object causes GetRemoteObjectOfSystemAbility to return nullptr.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetRemoteObjectOfSystemAbility_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_CALL(*mockSam_, GetSystemAbility(CUSTOM_SA_ID)).WillOnce(Return(sptr<IRemoteObject>()));

    auto result = QuickFixUtil::GetRemoteObjectOfSystemAbility(CUSTOM_SA_ID);

    EXPECT_EQ(result, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetAppManagerProxy_001
 * @tc.desc: a valid app manager system ability is converted to a non-null proxy.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetAppManagerProxy_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    sptr<AppExecFwk::MockAppMgrService> appMgr = new (std::nothrow) AppExecFwk::MockAppMgrService();
    ASSERT_NE(appMgr, nullptr);
    auto remoteObject = appMgr->AsObject();
    ASSERT_NE(remoteObject, nullptr);
    EXPECT_CALL(*mockSam_, GetSystemAbility(APP_MGR_SERVICE_ID)).WillOnce(Return(remoteObject));

    auto proxy = QuickFixUtil::GetAppManagerProxy();

    ASSERT_NE(proxy, nullptr);
    EXPECT_EQ(proxy->AsObject(), remoteObject);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetAppManagerProxy_002
 * @tc.desc: a missing app manager system ability produces a null proxy.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetAppManagerProxy_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_CALL(*mockSam_, GetSystemAbility(APP_MGR_SERVICE_ID)).WillOnce(Return(sptr<IRemoteObject>()));

    auto proxy = QuickFixUtil::GetAppManagerProxy();

    EXPECT_EQ(proxy, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetBundleQuickFixMgrProxy_001
 * @tc.desc: a valid bundle manager returns its quick fix manager proxy.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetBundleQuickFixMgrProxy_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    sptr<AppExecFwk::BundleMgrService> bundleMgr = new (std::nothrow) AppExecFwk::BundleMgrService();
    ASSERT_NE(bundleMgr, nullptr);
    EXPECT_CALL(*mockSam_, GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID))
        .WillOnce(Return(bundleMgr->AsObject()));

    auto proxy = QuickFixUtil::GetBundleQuickFixMgrProxy();

    EXPECT_NE(proxy, nullptr);
    EXPECT_EQ(proxy, bundleMgr->GetQuickFixManagerProxy());
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetBundleQuickFixMgrProxy_002
 * @tc.desc: a bundle manager returning no quick fix manager proxy yields nullptr.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetBundleQuickFixMgrProxy_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    sptr<NullQuickFixBundleMgrService> bundleMgr = new (std::nothrow) NullQuickFixBundleMgrService();
    ASSERT_NE(bundleMgr, nullptr);
    EXPECT_CALL(*mockSam_, GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID))
        .WillOnce(Return(bundleMgr->AsObject()));

    auto proxy = QuickFixUtil::GetBundleQuickFixMgrProxy();

    EXPECT_EQ(proxy, nullptr);
    EXPECT_EQ(bundleMgr->callCount_, 1);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetBundleQuickFixMgrProxy_003
 * @tc.desc: a missing bundle manager system ability yields nullptr.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixUtilsTest, GetBundleQuickFixMgrProxy_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    EXPECT_CALL(*mockSam_, GetSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID))
        .WillOnce(Return(sptr<IRemoteObject>()));

    auto proxy = QuickFixUtil::GetBundleQuickFixMgrProxy();

    EXPECT_EQ(proxy, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}
} // namespace AAFwk
} // namespace OHOS
