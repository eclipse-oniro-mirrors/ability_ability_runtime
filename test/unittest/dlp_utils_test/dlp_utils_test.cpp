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

#include <chrono>
#include <thread>

#include <gtest/gtest.h>

#ifdef WITH_DLP
#include "dlp_utils.h"
#endif // WITH_DLP

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
class DlpUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void DlpUtilsTest::SetUpTestCase()
{}

void DlpUtilsTest::TearDownTestCase()
{}

void DlpUtilsTest::SetUp()
{}

void DlpUtilsTest::TearDown()
{}

#ifdef WITH_DLP
/**
 * @tc.name: OtherAppsAccessDlpCheck_0100
 * @tc.desc: OtherAppsAccessDlpCheck Test
 * @tc.type: FUNC
 * @tc.require: issueI581SE
 */
HWTEST_F(DlpUtilsTest, OtherAppsAccessDlpCheck_0100, TestSize.Level2)
{
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    abilityRecord->SetAppIndex(1);
    Want want;
    bool result = DlpUtils::OtherAppsAccessDlpCheck(abilityRecord->GetToken(), want);
    EXPECT_TRUE(result);
}

/**
 * @tc.name: OtherAppsAccessDlpCheck_0200
 * @tc.desc: OtherAppsAccessDlpCheck Test
 * @tc.type: FUNC
 * @tc.require: issueI581RO
 */
HWTEST_F(DlpUtilsTest, OtherAppsAccessDlpCheck_0200, TestSize.Level2)
{
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    Want want;
    bool result = DlpUtils::OtherAppsAccessDlpCheck(abilityRecord->GetToken(), want);
    EXPECT_TRUE(result);
}

/**
 * @tc.name: DlpAccessOtherAppsCheck_0100
 * @tc.desc: DlpAccessOtherAppsCheck test
 * @tc.type: FUNC
 * @tc.require: issueI581RO
 */
HWTEST_F(DlpUtilsTest, DlpAccessOtherAppsCheck_0100, TestSize.Level2)
{
    AbilityRequest abilityRequest;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    EXPECT_NE(abilityRecord, nullptr);
    Want want;
    bool result = DlpUtils::DlpAccessOtherAppsCheck(abilityRecord->GetToken(), want);
    EXPECT_TRUE(result);
}
#endif // WITH_DLP

#ifdef WITH_DLP_ASYNC
using AuthType = Security::DlpPermission::SandBoxExternalAuthorType;

/**
 * @tc.name: DlpAuthSession_WaitForAllow_0100
 * @tc.desc: WaitForAllow returns true for a settled allow reply
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_WaitForAllow_0100, TestSize.Level1)
{
    DlpUtils::DlpAuthSession session;
    session.OnAuthResult(0, AuthType::ALLOW_START_ABILITY, ERR_OK);
    EXPECT_TRUE(session.WaitForAllow(3000));
}

/**
 * @tc.name: DlpAuthSession_WaitForAllow_0200
 * @tc.desc: WaitForAllow fails closed when resultCode is not ERR_OK
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_WaitForAllow_0200, TestSize.Level1)
{
    DlpUtils::DlpAuthSession session;
    session.OnAuthResult(0, AuthType::ALLOW_START_ABILITY, -1);
    EXPECT_FALSE(session.WaitForAllow(3000));
}

/**
 * @tc.name: DlpAuthSession_WaitForAllow_0300
 * @tc.desc: WaitForAllow fails closed when authType is not ALLOW_START_ABILITY
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_WaitForAllow_0300, TestSize.Level1)
{
    auto denyType = static_cast<AuthType>(static_cast<int32_t>(AuthType::ALLOW_START_ABILITY) + 1);
    DlpUtils::DlpAuthSession session;
    session.OnAuthResult(0, denyType, ERR_OK);
    EXPECT_FALSE(session.WaitForAllow(3000));
}

/**
 * @tc.name: DlpAuthSession_WaitForAllow_Timeout_0100
 * @tc.desc: WaitForAllow fails closed within the bound when no reply arrives
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_WaitForAllow_Timeout_0100, TestSize.Level1)
{
    DlpUtils::DlpAuthSession session;
    auto begin = std::chrono::steady_clock::now();
    EXPECT_FALSE(session.WaitForAllow(50));
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - begin).count();
    EXPECT_GE(elapsed, 50);
    EXPECT_LT(elapsed, 1500);
}

/**
 * @tc.name: DlpAuthSession_LateReply_0100
 * @tc.desc: reply arriving after timeout is dropped and the failure stays settled
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_LateReply_0100, TestSize.Level1)
{
    DlpUtils::DlpAuthSession session;
    EXPECT_FALSE(session.WaitForAllow(50));
    session.OnAuthResult(0, AuthType::ALLOW_START_ABILITY, ERR_OK);
    EXPECT_FALSE(session.WaitForAllow(3000));
}

/**
 * @tc.name: DlpAuthSession_SecondReply_0100
 * @tc.desc: the first reply wins and a conflicting second reply is dropped
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_SecondReply_0100, TestSize.Level1)
{
    auto denyType = static_cast<AuthType>(static_cast<int32_t>(AuthType::ALLOW_START_ABILITY) + 1);
    DlpUtils::DlpAuthSession session;
    session.OnAuthResult(0, AuthType::ALLOW_START_ABILITY, ERR_OK);
    session.OnAuthResult(0, denyType, -1);
    EXPECT_TRUE(session.WaitForAllow(3000));
}

/**
 * @tc.name: DlpAuthSession_ThreadedReply_0100
 * @tc.desc: WaitForAllow is woken by a reply delivered on another thread
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, DlpAuthSession_ThreadedReply_0100, TestSize.Level1)
{
    DlpUtils::DlpAuthSession session;
    std::thread reply([&session]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        session.OnAuthResult(0, AuthType::ALLOW_START_ABILITY, ERR_OK);
    });
    EXPECT_TRUE(session.WaitForAllow(3000));
    reply.join();
}

/**
 * @tc.name: GenerateDlpRequestId_0100
 * @tc.desc: request ids are unique across calls
 * @tc.type: FUNC
 */
HWTEST_F(DlpUtilsTest, GenerateDlpRequestId_0100, TestSize.Level1)
{
    EXPECT_NE(DlpUtils::GenerateDlpRequestId(), DlpUtils::GenerateDlpRequestId());
}
#endif // WITH_DLP_ASYNC
}  // namespace AAFwk
}  // namespace OHOS
