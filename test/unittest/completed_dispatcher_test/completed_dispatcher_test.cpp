/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
#include "completed_callback.h"
#define private public
#define protected public
#include "completed_dispatcher.h"
#undef private
#undef protected
#include "element_name.h"
#include "event_handler.h"
#include "pending_want.h"
#include "base_types.h"
#include "want.h"
#include "want_params.h"
#include "want_receiver_stub.h"
#include "bool_wrapper.h"

using namespace testing::ext;
using namespace OHOS::AAFwk;
using namespace OHOS;
using OHOS::AppExecFwk::ElementName;
using namespace OHOS::AppExecFwk;
using vector_str = std::vector<std::string>;
namespace {
const int32_t SEND_FINISHED_CODE = 100;
}

namespace OHOS::AbilityRuntime::WantAgent {
class CompletedDispatcherTest : public testing::Test {
public:
    CompletedDispatcherTest()
    {}
    ~CompletedDispatcherTest()
    {}
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
    Want MakeWant(std::string deviceId, std::string abilityName, std::string bundleName);

    class CompletedCallbackSon : public CompletedCallback {
        /**
         * Called when a Send operation as completed.
         *
         * @param want The original Want that was sent.
         * @param resultCode The final result code determined by the Send.
         * @param resultData The final data collected by a broadcast.
         * @param resultExtras The final extras collected by a broadcast.
         */
    public:
        void OnSendFinished(const AAFwk::Want& want, int resultCode, const std::string& resultData,
            const AAFwk::WantParams& resultExtras) override;
        static int code;
    };
};

int CompletedDispatcherTest::CompletedCallbackSon::code = 0;

void CompletedDispatcherTest::CompletedCallbackSon::OnSendFinished(
    const AAFwk::Want& want, int resultCode, const std::string& resultData, const AAFwk::WantParams& resultExtras)
{
    code = SEND_FINISHED_CODE;
}

Want CompletedDispatcherTest::MakeWant(std::string deviceId, std::string abilityName, std::string bundleName)
{
    ElementName element(deviceId, bundleName, abilityName);
    Want want;
    want.SetElement(element);
    return want;
}

void CompletedDispatcherTest::SetUpTestCase(void)
{}

void CompletedDispatcherTest::TearDownTestCase(void)
{}

void CompletedDispatcherTest::SetUp(void)
{}

void CompletedDispatcherTest::TearDown(void)
{}

/*
 * @tc.number    : CompletedDispatcher_0100
 * @tc.name      : CompletedDispatcher Constructors
 * @tc.desc      : 1.The parameter is nullptr
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0100, Function | MediumTest | Level1)
{
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, nullptr, nullptr);
    EXPECT_EQ(completedDispatcher.pendingWant_, nullptr);
    EXPECT_EQ(completedDispatcher.callback_, nullptr);
    EXPECT_EQ(completedDispatcher.handler_, nullptr);
}

/*
 * @tc.number    : CompletedDispatcher_0200
 * @tc.name      : CompletedDispatcher Constructors
 * @tc.desc      : 1.The parameter is not nullptr
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0200, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, callBack, nullptr);
    EXPECT_EQ(completedDispatcher.pendingWant_, nullptr);
    EXPECT_EQ(completedDispatcher.callback_, callBack);
    EXPECT_EQ(completedDispatcher.handler_, nullptr);
}

/*
 * @tc.number    : CompletedDispatcher_0300
 * @tc.name      : CompletedDispatcher PerformReceive
 * @tc.desc      : 1.The parameter is not nullptr
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0300, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, callBack, nullptr);

    Want want = MakeWant("device", "ability", "bundleName");
    std::string key = "key";
    bool value = true;
    WantParams wParams;
    wParams.SetParam(key, Boolean::Box(value));
    completedDispatcher.PerformReceive(want, 10, "test", wParams, 0, 0, 1);
    EXPECT_EQ(completedDispatcher.want_.GetElement().GetBundleName(), "bundleName");
    EXPECT_EQ(completedDispatcher.want_.GetElement().GetAbilityName(), "ability");
    EXPECT_EQ(completedDispatcher.resultCode_, 10);
    EXPECT_EQ(completedDispatcher.resultData_, "test");
    EXPECT_EQ(Boolean::Unbox(IBoolean::Query(completedDispatcher.resultExtras_.GetParam(key))), value);
    EXPECT_EQ(CompletedCallbackSon::code, 100);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_0400
 * @tc.name      : CompletedDispatcher PerformReceive
 * @tc.desc      : 1.The parameter is not nullptr
 *                 2.called callBack
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0400, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<EventHandler> handler = std::make_shared<EventHandler>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, callBack, handler);

    Want want = MakeWant("device", "ability", "bundleName");
    std::string key = "key";
    bool value = false;
    WantParams wParams;
    wParams.SetParam(key, Boolean::Box(value));
    completedDispatcher.PerformReceive(want, 10, "test", wParams, 0, 0, 1);
    EXPECT_EQ(completedDispatcher.GetWant().GetElement().GetBundleName(), "bundleName");
    EXPECT_EQ(completedDispatcher.want_.GetElement().GetAbilityName(), "ability");
    EXPECT_EQ(completedDispatcher.GetResultCode(), 10);
    EXPECT_EQ(completedDispatcher.GetResultData(), "test");
    EXPECT_EQ(Boolean::Unbox(IBoolean::Query(completedDispatcher.GetResultExtras().GetParam(key))), value);
    EXPECT_EQ(CompletedCallbackSon::code, 0);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_0500
 * @tc.name      : CompletedDispatcher Run
 * @tc.desc      : 1.The parameter is not nullptr
 *                 2.called callBack
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0500, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, callBack, nullptr);
    EXPECT_EQ(completedDispatcher.callback_, callBack);
    completedDispatcher.Run();
    EXPECT_EQ(CompletedCallbackSon::code, 100);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_0600
 * @tc.name      : CompletedDispatcher Run
 * @tc.desc      : 1.The parameter is nullptr
 *                 2.no called callBack
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0600, Function | MediumTest | Level1)
{
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher(pendingWant, nullptr, nullptr);
    EXPECT_EQ(completedDispatcher.callback_, nullptr);
    completedDispatcher.Run();
    EXPECT_EQ(CompletedCallbackSon::code, 0);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_0700
 * @tc.name      : CompletedDispatcher Run
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0700, Function | MediumTest | Level1)
{
    CompletedDispatcher completedDispatcher;
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    CompletedDispatcher completedDispatcher2(pendingWant, nullptr, nullptr);
    completedDispatcher = std::move(completedDispatcher2);
    EXPECT_EQ(completedDispatcher.GetPendingWant(), nullptr);
}

/*
 * @tc.number    : CompletedDispatcher_0800
 * @tc.name      : CompletedDispatcher KeepAliveUntilCallback
 * @tc.desc      : 1.anchor at send handoff keeps object alive after external reference dropped
 *                 2.PerformReceive releases the anchor and delivers the callback
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0800, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    sptr<CompletedDispatcher> dispatcher = new (std::nothrow) CompletedDispatcher(pendingWant, callBack, nullptr);
    ASSERT_NE(dispatcher, nullptr);
    EXPECT_EQ(dispatcher->selfRef_.GetRefPtr(), nullptr);
    dispatcher->KeepAliveUntilCallback();
    EXPECT_EQ(dispatcher->selfRef_.GetRefPtr(), dispatcher.GetRefPtr());

    CompletedDispatcher *raw = dispatcher.GetRefPtr();
    dispatcher = nullptr;
    EXPECT_EQ(raw->resultCode_, 0);

    Want want = MakeWant("device", "ability", "bundleName");
    WantParams wParams;
    raw->PerformReceive(want, 10, "test", wParams, false, false, 0);
    EXPECT_EQ(CompletedCallbackSon::code, 100);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_0900
 * @tc.name      : CompletedDispatcher KeepAliveUntilCallback
 * @tc.desc      : 1.constructors must not self-anchor: shared_ptr snapshot and stack object
 *                 destruct cleanly without PerformReceive (CC-001 regression)
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_0900, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcher> snapshot = std::make_shared<CompletedDispatcher>();
    ASSERT_NE(snapshot, nullptr);
    EXPECT_EQ(snapshot->selfRef_.GetRefPtr(), nullptr);
    snapshot.reset();

    std::shared_ptr<PendingWant> pendingWant = nullptr;
    {
        CompletedDispatcher stackDispatcher(pendingWant, nullptr, nullptr);
        EXPECT_EQ(stackDispatcher.selfRef_.GetRefPtr(), nullptr);
    }
    EXPECT_EQ(CompletedCallbackSon::code, 0);
}

/*
 * @tc.number    : CompletedDispatcher_1000
 * @tc.name      : CompletedDispatcher WaitForResultFilled
 * @tc.desc      : 1.PerformReceive sets the filled flag and the wait returns immediately
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_1000, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    sptr<CompletedDispatcher> dispatcher = new (std::nothrow) CompletedDispatcher(pendingWant, callBack, nullptr);
    ASSERT_NE(dispatcher, nullptr);
    EXPECT_EQ(dispatcher->WaitForResultFilled(0), false);
    Want want = MakeWant("device", "ability", "bundleName");
    WantParams wParams;
    dispatcher->PerformReceive(want, 10, "test", wParams, false, false, 0);
    EXPECT_EQ(dispatcher->WaitForResultFilled(CompletedDispatcher::RESULT_FILL_WAIT_TIMEOUT_MS), true);
    EXPECT_EQ(dispatcher->GetResultCode(), 10);
    CompletedCallbackSon::code = 0;
}

/*
 * @tc.number    : CompletedDispatcher_1100
 * @tc.name      : CompletedDispatcher WaitForResultFilled timeout
 * @tc.desc      : 1.Without PerformReceive the wait returns false after a short timeout
 */
HWTEST_F(CompletedDispatcherTest, CompletedDispatcher_1100, Function | MediumTest | Level1)
{
    std::shared_ptr<CompletedDispatcherTest::CompletedCallbackSon> callBack =
        std::make_shared<CompletedDispatcherTest::CompletedCallbackSon>();
    std::shared_ptr<PendingWant> pendingWant = nullptr;
    sptr<CompletedDispatcher> dispatcher = new (std::nothrow) CompletedDispatcher(pendingWant, callBack, nullptr);
    ASSERT_NE(dispatcher, nullptr);
    EXPECT_EQ(dispatcher->WaitForResultFilled(10), false);
    EXPECT_EQ(dispatcher->GetResultCode(), 0);
}
}  // namespace OHOS::AbilityRuntime::WantAgent
