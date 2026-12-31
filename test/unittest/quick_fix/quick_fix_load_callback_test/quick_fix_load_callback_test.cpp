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

#include <climits>
#include <vector>

#include "hilog_tag_wrapper.h"
#include "mock_quick_fix_manager_stub.h"
#include "quick_fix_load_callback.h"
#include "quick_fix_manager_client.h"
#include "system_ability_definition.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
class QuickFixLoadCallbackTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;

    std::shared_ptr<QuickFixManagerClient> client_ = nullptr;
    sptr<IQuickFixManager> savedProxy_ = nullptr;
    bool savedLoadSaFinished_ = false;
    sptr<MockQuickFixManagerStub> mockService_ = nullptr;
    sptr<QuickFixLoadCallback> loadCallback_ = nullptr;
};

void QuickFixLoadCallbackTest::SetUpTestCase(void)
{}

void QuickFixLoadCallbackTest::TearDownTestCase(void)
{}

void QuickFixLoadCallbackTest::SetUp()
{
    client_ = QuickFixManagerClient::GetInstance();
    ASSERT_NE(client_, nullptr);
    savedProxy_ = client_->quickFixMgr_;
    savedLoadSaFinished_ = client_->loadSaFinished_;

    mockService_ = new (std::nothrow) MockQuickFixManagerStub();
    ASSERT_NE(mockService_, nullptr);
    loadCallback_ = new (std::nothrow) QuickFixLoadCallback();
    ASSERT_NE(loadCallback_, nullptr);

    client_->quickFixMgr_ = nullptr;
    client_->loadSaFinished_ = false;
}

void QuickFixLoadCallbackTest::TearDown()
{
    if (client_ != nullptr) {
        client_->quickFixMgr_ = savedProxy_;
        client_->loadSaFinished_ = savedLoadSaFinished_;
    }
}

/**
 * @tc.name: OnLoadSystemAbilitySuccess_001
 * @tc.desc: valid SA id with non-null object updates the client proxy and load completion state.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixLoadCallbackTest, OnLoadSystemAbilitySuccess_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    auto expectedProxy = iface_cast<IQuickFixManager>(mockService_->AsObject());
    ASSERT_NE(expectedProxy, nullptr);

    loadCallback_->OnLoadSystemAbilitySuccess(QUICK_FIX_MGR_SERVICE_ID, mockService_);

    EXPECT_EQ(client_->quickFixMgr_, expectedProxy);
    EXPECT_TRUE(client_->loadSaFinished_);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: OnLoadSystemAbilityFail_001
 * @tc.desc: valid SA id clears the cached proxy and marks the load as finished.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixLoadCallbackTest, OnLoadSystemAbilityFail_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    client_->quickFixMgr_ = mockService_;

    loadCallback_->OnLoadSystemAbilityFail(QUICK_FIX_MGR_SERVICE_ID);

    EXPECT_EQ(client_->quickFixMgr_, nullptr);
    EXPECT_TRUE(client_->loadSaFinished_);
    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

} // namespace AAFwk
} // namespace OHOS
