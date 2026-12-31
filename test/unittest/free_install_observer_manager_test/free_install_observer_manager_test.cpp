/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include <atomic>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#define private public
#include "ability_manager_service.h"
#include "free_install_observer_manager.h"
#include "task_handler_wrap.h"
#undef private

#include "ability_record.h"
#include "ipc_types.h"
#include "iremote_object.h"
#include "message_parcel.h"
#include "sa_mgr_client.h"
#include "hilog_tag_wrapper.h"
#include "hilog_wrapper.h"


using namespace testing::ext;
using namespace OHOS::AAFwk;

namespace OHOS {
namespace AppExecFwk {
namespace {
const int BUNDLE_MGR_SERVICE_SYS_ABILITY_ID = 401;
}
class FreeInstallObserverManagerTest : public testing::Test {
public:
    FreeInstallObserverManagerTest()
    {}
    ~FreeInstallObserverManagerTest()
    {}
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
    sptr<Token> MockToken();
    std::shared_ptr<FreeInstallObserverManager> freeInstallObserverManager_ = nullptr;
};

void FreeInstallObserverManagerTest::SetUpTestCase(void) {}

void FreeInstallObserverManagerTest::TearDownTestCase(void) {}

void FreeInstallObserverManagerTest::SetUp(void) {}

void FreeInstallObserverManagerTest::TearDown(void)
{}

sptr<Token> FreeInstallObserverManagerTest::MockToken()
{
    sptr<Token> token = nullptr;
    AbilityRequest abilityRequest;
    abilityRequest.appInfo.bundleName = "com.test.demo";
    abilityRequest.abilityInfo.name = "MainAbility";
    abilityRequest.abilityInfo.type = AbilityType::PAGE;
    std::shared_ptr<AbilityRecord> abilityRecord = AbilityRecord::CreateAbilityRecord(abilityRequest);
    if (!abilityRecord) {
        return nullptr;
    }
 
    return abilityRecord->GetToken();
}

class IFreeInstallObserverMock : public IFreeInstallObserver {
public:
    IFreeInstallObserverMock() = default;
    virtual ~IFreeInstallObserverMock() = default;
    void OnInstallFinished(const std::string &bundleName, const std::string &abilityName,
    const std::string &startTime, int32_t resultCode) override {};

    void OnInstallFinishedByUrl(const std::string &startTime, const std::string &url,
    int32_t resultCode) override {};
    sptr<IRemoteObject> AsObject() override {return nullptr;};
};

class IFreeInstallObserverWithRemoteMock : public IFreeInstallObserver {
public:
    explicit IFreeInstallObserverWithRemoteMock(const sptr<IRemoteObject> &remote) : remote_(remote) {}
    virtual ~IFreeInstallObserverWithRemoteMock() = default;
    void OnInstallFinished(const std::string &bundleName, const std::string &abilityName,
    const std::string &startTime, int32_t resultCode) override {};

    void OnInstallFinishedByUrl(const std::string &startTime, const std::string &url,
    int32_t resultCode) override {};
    sptr<IRemoteObject> AsObject() override {return remote_;};

private:
    sptr<IRemoteObject> remote_;
};

// Remote object mock recording pointers seen by AddDeathRecipient / RemoveDeathRecipient,
// so the lazy-creation fix can be asserted in-process (DTS2026113001386 race regression):
// the recipient must be created exactly once and every call must observe that one object.
class MockDeathRecordRemoteObject : public IRemoteObject {
public:
    MockDeathRecordRemoteObject() : IRemoteObject(u"mock_death_record_remote_object") {}
    ~MockDeathRecordRemoteObject() override = default;

    int32_t GetObjectRefCount() override
    {
        return 0;
    }

    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        return ERR_OK;
    }

    bool IsProxyObject() const override
    {
        return true;
    }

    bool CheckObjectLegality() const override
    {
        return true;
    }

    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (recipient != nullptr) {
            addedRecipients_.insert(recipient.GetRefPtr());
        }
        return true;
    }

    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (recipient != nullptr) {
            removedRecipients_.insert(recipient.GetRefPtr());
        }
        return true;
    }

    bool Marshalling(Parcel &parcel) const override
    {
        return true;
    }

    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }

    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        return 0;
    }

    // true when every recorded add/remove saw exactly the given object
    // (pointer values are compared only, never dereferenced).
    bool SawSingleRecipient(const IRemoteObject::DeathRecipient *recipient) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        bool sawAdded = addedRecipients_.size() == 1 && *addedRecipients_.begin() == recipient;
        bool sawRemoved = removedRecipients_.empty() ||
            (removedRecipients_.size() == 1 && *removedRecipients_.begin() == recipient);
        return sawAdded && sawRemoved;
    }

private:
    mutable std::mutex mutex_;
    std::set<const IRemoteObject::DeathRecipient *> addedRecipients_;
    std::set<const IRemoteObject::DeathRecipient *> removedRecipients_;
};
/**
 * @tc.number: AddObserver_001
 * @tc.name: AddObserver
 * @tc.desc: Test AddObserver when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, AddObserver_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_001 is start");
    auto info = std::make_shared<FreeInstallObserverManager>();
    int32_t recordId = 0;
    sptr<AbilityRuntime::IFreeInstallObserver> observer;
    int32_t res = info->AddObserver(recordId, observer);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_001 is end");
}

/**
 * @tc.number: AddObserver_002
 * @tc.name: AddObserver
 * @tc.desc: Test AddObserver when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, AddObserver_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_002 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    int32_t recordId = 0;
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    int32_t res = freeInstallObserverManager_->AddObserver(recordId, observer);
    freeInstallObserverManager_->deathRecipient_ = nullptr;
    EXPECT_EQ(res, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_002 is end");
}

/**
 * @tc.number: RemoveObserver_001
 * @tc.name: RemoveObserver
 * @tc.desc: Test RemoveObserver when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, RemoveObserver_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<AbilityRuntime::IFreeInstallObserver> observer;
    int32_t res = freeInstallObserverManager_->RemoveObserver(observer);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_001 is end");
}

/**
 * @tc.number: RemoveObserver_002
 * @tc.name: RemoveObserver
 * @tc.desc: Test RemoveObserver when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, RemoveObserver_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_002 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    int32_t res = freeInstallObserverManager_->RemoveObserver(observer);
    EXPECT_EQ(res, ERR_INVALID_VALUE);
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_002 is end");
}

/**
 * @tc.number: RemoveObserver_003
 * @tc.name: RemoveObserver
 * @tc.desc: Test RemoveObserver when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, RemoveObserver_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_003 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    freeInstallObserverManager_->observerMap_[0] = observer;
    freeInstallObserverManager_->observerMap_[1] = observer;
    int32_t res = freeInstallObserverManager_->RemoveObserver(observer);
    EXPECT_EQ(res, ERR_OK);
    TAG_LOGI(AAFwkTag::TEST, "RemoveObserver_003 is end");
}

/**
 * @tc.number: OnInstallFinished_001
 * @tc.name: OnInstallFinished
 * @tc.desc: Test OnInstallFinished when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, OnInstallFinished_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInstallFinished_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    std::string bundleName = "FreeInstallObserverManagerTest";
    std::string abilityName = "OnInstallFinished";
    std::string startTime = "2024-07-17 00:00:00";
    freeInstallObserverManager_->OnInstallFinished(0, bundleName, abilityName, startTime, 0);
    EXPECT_EQ(bundleName, "FreeInstallObserverManagerTest");
    TAG_LOGI(AAFwkTag::TEST, "OnInstallFinished_001 is end");
}

/**
 * @tc.number: OnInstallFinishedByUrl_001
 * @tc.name: OnInstallFinishedByUrl
 * @tc.desc: Test OnInstallFinishedByUrl when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, OnInstallFinishedByUrl_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnInstallFinishedByUrl_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    const std::string url = "FreeInstallObserverManagerTest";
    std::string startTime = "2024-07-17 00:00:00";
    freeInstallObserverManager_->OnInstallFinishedByUrl(0, startTime, url, 0);
    EXPECT_EQ(url, "FreeInstallObserverManagerTest");
    TAG_LOGI(AAFwkTag::TEST, "OnInstallFinishedByUrl_001 is end");
}

/**
 * @tc.number: HandleOnInstallFinished_001
 * @tc.name: HandleOnInstallFinished
 * @tc.desc: Test HandleOnInstallFinished when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, HandleOnInstallFinished_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "HandleOnInstallFinished_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    std::string bundleName = "FreeInstallObserverManagerTest";
    std::string abilityName = "OnInstallFinished";
    std::string startTime = "2024-07-17 00:00:00";
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    freeInstallObserverManager_->observerMap_[0] = observer;
    freeInstallObserverManager_->HandleOnInstallFinished(0, bundleName, abilityName, startTime, 0);
    EXPECT_EQ(bundleName, "FreeInstallObserverManagerTest");
    TAG_LOGI(AAFwkTag::TEST, "HandleOnInstallFinished_001 is end");
}

/**
 * @tc.number: HandleOnInstallFinishedByUrl_001
 * @tc.name: HandleOnInstallFinishedByUrl
 * @tc.desc: Test HandleOnInstallFinishedByUrl when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, HandleOnInstallFinishedByUrl_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "HandleOnInstallFinishedByUrl_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    const std::string url = "FreeInstallObserverManagerTest";
    std::string startTime = "2024-07-17 00:00:00";
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    freeInstallObserverManager_->observerMap_[0] = observer;
    freeInstallObserverManager_->HandleOnInstallFinishedByUrl(0, startTime, url, 0);
    EXPECT_EQ(url, "FreeInstallObserverManagerTest");
    TAG_LOGI(AAFwkTag::TEST, "HandleOnInstallFinishedByUrl_001 is end");
}

/**
 * @tc.number: OnObserverDied_001
 * @tc.name: OnObserverDied
 * @tc.desc: Test OnObserverDied when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, OnObserverDied_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_001 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    wptr<IRemoteObject> remote = nullptr;
    freeInstallObserverManager_->OnObserverDied(remote);
    EXPECT_EQ(remote, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_001 is end");
}

/**
 * @tc.number: OnObserverDied_002
 * @tc.name: OnObserverDied
 * @tc.desc: Test OnObserverDied when callback is success.
 */
HWTEST_F(FreeInstallObserverManagerTest, OnObserverDied_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_002 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverMock();
    freeInstallObserverManager_->observerMap_[0] = observer;
    freeInstallObserverManager_->deathRecipient_ = nullptr;
    sptr<Token> remoteObject = MockToken();
    wptr<IRemoteObject> remote(remoteObject);
    freeInstallObserverManager_->OnObserverDied(remote);
    EXPECT_NE(remote, nullptr);
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_002 is end");
}

/**
 * @tc.number: AddObserver_003
 * @tc.name: AddObserver
 * @tc.desc: Concurrent AddObserver from cold start creates the death recipient exactly once
 *           and every AddDeathRecipient call receives the same single recipient object.
 */
HWTEST_F(FreeInstallObserverManagerTest, AddObserver_003, TestSize.Level3)
{
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_003 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<MockDeathRecordRemoteObject> remote = new MockDeathRecordRemoteObject();
    constexpr int32_t THREAD_NUM = 8;
    constexpr int32_t LOOP_NUM = 10;
    std::atomic<int32_t> errCount(0);
    std::atomic<bool> start(false);
    std::vector<std::thread> threads;
    for (int32_t i = 0; i < THREAD_NUM; i++) {
        threads.emplace_back([this, remote, &errCount, &start, i]() {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (int32_t j = 0; j < LOOP_NUM; j++) {
                sptr<AbilityRuntime::IFreeInstallObserver> observer =
                    new IFreeInstallObserverWithRemoteMock(remote);
                if (freeInstallObserverManager_->AddObserver(i, observer) != ERR_OK) {
                    errCount.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }
    // release all threads at once to hit the cold-start creation window
    start.store(true, std::memory_order_release);
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_EQ(errCount.load(), 0);
    EXPECT_NE(freeInstallObserverManager_->deathRecipient_, nullptr);
    EXPECT_TRUE(remote->SawSingleRecipient(freeInstallObserverManager_->deathRecipient_.GetRefPtr()));
    TAG_LOGI(AAFwkTag::TEST, "AddObserver_003 is end");
}

/**
 * @tc.number: OnObserverDied_003
 * @tc.name: OnObserverDied
 * @tc.desc: OnObserverDied with a live death recipient removes the observer from the map
 *           and RemoveDeathRecipient receives the same recipient object as registration.
 */
HWTEST_F(FreeInstallObserverManagerTest, OnObserverDied_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_003 is start");
    freeInstallObserverManager_ = std::make_shared<FreeInstallObserverManager>();
    sptr<MockDeathRecordRemoteObject> remote = new MockDeathRecordRemoteObject();
    sptr<AbilityRuntime::IFreeInstallObserver> observer = new IFreeInstallObserverWithRemoteMock(remote);
    EXPECT_EQ(freeInstallObserverManager_->AddObserver(0, observer), ERR_OK);
    wptr<IRemoteObject> remoteWptr(remote);
    freeInstallObserverManager_->OnObserverDied(remoteWptr);
    EXPECT_TRUE(freeInstallObserverManager_->observerMap_.empty());
    EXPECT_TRUE(remote->SawSingleRecipient(freeInstallObserverManager_->deathRecipient_.GetRefPtr()));
    TAG_LOGI(AAFwkTag::TEST, "OnObserverDied_003 is end");
}
}  // namespace AppExecFwk
}  // namespace OHOS