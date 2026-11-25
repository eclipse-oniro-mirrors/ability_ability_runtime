/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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
#include <memory>
#include "appfreeze_state.h"

#define private public
#include "appfreeze_inner.h"
#undef private

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AbilityRuntime;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace AbilityRuntime {
class AppFreezeStateTest : public testing::Test {
public:
    AppFreezeStateTest()
    {}
    ~AppFreezeStateTest()
    {}
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void AppFreezeStateTest::SetUpTestCase(void)
{}

void AppFreezeStateTest::TearDownTestCase(void)
{}

void AppFreezeStateTest::SetUp(void)
{}

void AppFreezeStateTest::TearDown(void)
{}

/**
 * @tc.number: AppfreezeStateTest_001
 * @tc.desc: Verify that function SetAppFreezeState and CancelAppFreezeState.
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_001, TestSize.Level0)
{
    GTEST_LOG_(INFO) << "AppfreezeStateTest_001 start";
    uint32_t flag = 1;
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState> ();
    auto inner = AppfreezeInner::GetInstance();
    appFreezeState->SetAppFreezeState(flag);
    EXPECT_FALSE(inner->IsHandleAppfreeze());

    flag = -1;
    appFreezeState->CancelAppFreezeState(flag);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
    GTEST_LOG_(INFO) << "AppfreezeStateTest_001 end";
}

/**
 * @tc.number: AppfreezeStateTest_002
 * @tc.desc: Verify SetAppFreezeState with DEBUG_LAUNCH_MODE flag
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_002, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_003
 * @tc.desc: Verify SetAppFreezeState with ATTACH_DEBUG_MODE flag
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_003, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_004
 * @tc.desc: Verify SetAppFreezeState with ASSERT_DEBUG_MODE flag
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_004, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(AppFreezeState::ASSERT_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::ASSERT_DEBUG_MODE);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_005
 * @tc.desc: Verify multiple flags set and partial cancel keeps debug mode
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_005, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    appFreezeState->SetAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_006
 * @tc.desc: Verify SetAppFreezeState with flag 0 does not enable debug
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_006, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(0);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(0);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_007
 * @tc.desc: Verify all three flags set and cancel one by one
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_007, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    appFreezeState->SetAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    appFreezeState->SetAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    appFreezeState->SetAppFreezeState(AppFreezeState::ASSERT_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::ASSERT_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::ATTACH_DEBUG_MODE);
    EXPECT_FALSE(inner->IsHandleAppfreeze());
    appFreezeState->CancelAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
    EXPECT_TRUE(inner->IsHandleAppfreeze());
}

/**
 * @tc.number: AppfreezeStateTest_008
 * @tc.desc: Verify cancel when no flag is set does not crash
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_008, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    EXPECT_NO_FATAL_FAILURE(appFreezeState->CancelAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE));
    EXPECT_NO_FATAL_FAILURE(appFreezeState->CancelAppFreezeState(0xFFFFFFFF));
}

/**
 * @tc.number: AppfreezeStateTest_009
 * @tc.desc: Verify repeated set and cancel of the same flag
 * @tc.type: FUNC
 */
HWTEST_F(AppFreezeStateTest, AppfreezeStateTest_009, TestSize.Level1)
{
    auto appFreezeState = std::make_shared<AbilityRuntime::AppFreezeState>();
    ASSERT_NE(appFreezeState, nullptr);
    auto inner = AppfreezeInner::GetInstance();
    ASSERT_NE(inner, nullptr);
    for (int i = 0; i < 3; i++) {
        appFreezeState->SetAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
        EXPECT_FALSE(inner->IsHandleAppfreeze());
        appFreezeState->CancelAppFreezeState(AppFreezeState::DEBUG_LAUNCH_MODE);
        EXPECT_TRUE(inner->IsHandleAppfreeze());
    }
}
}  // namespace AbilityRuntime
}  // namespace OHOS
