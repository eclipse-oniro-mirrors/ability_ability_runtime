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

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

#include "bundle_mgr_helper.h"
#include "common_event_support.h"
#include "mock_flag.h"
#include "modular_object_rdb_storage_mgr.h"

#include "modular_object/modular_object_event_receiver.h"

using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
namespace {
constexpr const char *KEY_USER_ID = "userId";
constexpr const char *KEY_APP_INDEX = "appIndex";

std::shared_ptr<AppExecFwk::BundleMgrHelper> Helper()
{
    return DelayedSingleton<AppExecFwk::BundleMgrHelper>::GetInstance();
}

std::shared_ptr<ModularObjectExtensionRdbStorageMgr> Storage()
{
    return DelayedSingleton<ModularObjectExtensionRdbStorageMgr>::GetInstance();
}

std::shared_ptr<ModularObjectEventReceiver> MakeReceiver()
{
    EventFwk::MatchingSkills skills;
    skills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(skills);
    return std::make_shared<ModularObjectEventReceiver>(subscribeInfo);
}

EventFwk::CommonEventData MakeEvent(const std::string &action, int32_t code = 0,
    const std::string &bundleName = "", int32_t userId = -1, int32_t appIndex = 0)
{
    AAFwk::Want want;
    want.SetAction(action);
    if (!bundleName.empty()) {
        want.SetBundleName(bundleName);
    }
    if (userId >= 0) {
        want.SetIntParam(KEY_USER_ID, userId);
    }
    want.SetIntParam(KEY_APP_INDEX, appIndex);
    EventFwk::CommonEventData data;
    data.SetWant(want);
    data.SetCode(code);
    return data;
}

AppExecFwk::Metadata MakeMetadata(const std::string &name, const std::string &value)
{
    AppExecFwk::Metadata metadata;
    metadata.name = name;
    metadata.value = value;
    return metadata;
}

AppExecFwk::ExtensionInfo MakeExtension(const std::string &bundleName, const std::string &moduleName,
    const std::string &abilityName, int32_t appIndex, AppExecFwk::ExtensionAbilityType type,
    const std::vector<AppExecFwk::Metadata> &metadata = {})
{
    AppExecFwk::ExtensionInfo extension;
    extension.bundleName = bundleName;
    extension.moduleName = moduleName;
    extension.name = abilityName;
    extension.appIndex = appIndex;
    extension.type = type;
    extension.metadata = metadata;
    return extension;
}

AppExecFwk::BundleInfo MakeBundleInfo(const std::string &name, int32_t appIndex, uint32_t versionCode,
    const std::vector<AppExecFwk::ExtensionInfo> &extensions)
{
    AppExecFwk::BundleInfo bundleInfo;
    bundleInfo.name = name;
    bundleInfo.appIndex = appIndex;
    bundleInfo.versionCode = versionCode;
    bundleInfo.extensionInfos = extensions;
    return bundleInfo;
}

AppExecFwk::BundleInfo MakeBundleWithMoeExtension(const std::string &name, uint32_t versionCode = 1,
    const std::vector<AppExecFwk::Metadata> &metadata = {})
{
    return MakeBundleInfo(name, 0, versionCode,
        { MakeExtension(name, "entry", "MoeAbility", 0, AppExecFwk::ExtensionAbilityType::MODULAR_OBJECT,
            metadata) });
}
}  // namespace

class ModularObjectEventReceiverTest : public testing::Test {
public:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override
    {
        MockFlag::Reset();
        auto helper = Helper();
        if (helper != nullptr) {
            helper->Reset();
        }
        auto storage = Storage();
        if (storage != nullptr) {
            storage->Reset();
        }
    }
    void TearDown() override {}
};

/**
 * @tc.name: OnReceiveEvent_001
 * @tc.desc: USER_SWITCHED with code equal to lastUserId_ (initial 0) returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_001, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 0));
    EXPECT_EQ(Helper()->getBundleInfosCount, 0);
    EXPECT_EQ(Storage()->queryVersionCount, 0);
}

/**
 * @tc.name: OnReceiveEvent_002
 * @tc.desc: BUNDLE_SCAN_FINISHED loads infos with current active account id.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_002, TestSize.Level1)
{
    MockFlag::currentActiveAccountId = 101;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_SCAN_FINISHED));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Helper()->lastGetBundleInfosUserId, 101);
}

/**
 * @tc.name: OnReceiveEvent_003
 * @tc.desc: PACKAGE_ADDED inserts modular object extension info.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_003, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app");
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Helper()->lastGetBundleInfoName, "com.test.app");
    EXPECT_EQ(Helper()->lastGetBundleInfoUserId, 100);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
}

/**
 * @tc.name: OnReceiveEvent_004
 * @tc.desc: PACKAGE_REMOVED removes modular object extension info.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_004, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Storage()->deleteDataCount, 1);
    EXPECT_EQ(Storage()->lastDeleteKey, "100_com.test.app_0");
}

/**
 * @tc.name: OnReceiveEvent_005
 * @tc.desc: PACKAGE_CHANGED updates modular object extension infos.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_005, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app");
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
}

/**
 * @tc.name: OnReceiveEvent_006
 * @tc.desc: Unknown action is ignored.
 */
HWTEST_F(ModularObjectEventReceiverTest, OnReceiveEvent_006, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent("usual.event.UNKNOWN"));
    EXPECT_EQ(Helper()->getBundleInfosCount, 0);
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleEventUserSwitched_001
 * @tc.desc: Negative switched user id returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleEventUserSwitched_001, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, -1));
    EXPECT_EQ(Helper()->getBundleInfosCount, 0);
}

/**
 * @tc.name: HandleEventUserSwitched_002
 * @tc.desc: Switch to a new user id loads infos; switching to the same id again does not.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleEventUserSwitched_002, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 101));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Helper()->lastGetBundleInfosUserId, 101);

    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 101));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
}

/**
 * @tc.name: HandleBundleScanFinished_001
 * @tc.desc: Current active account id is 0, MAIN_USER_ID is used instead.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleScanFinished_001, TestSize.Level1)
{
    MockFlag::currentActiveAccountId = 0;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_SCAN_FINISHED));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Helper()->lastGetBundleInfosUserId, 100);
}

/**
 * @tc.name: HandleBundleInstall_001
 * @tc.desc: Install event with empty bundle name returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_001, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_002
 * @tc.desc: Install event without valid user id returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_002, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app"));
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_003
 * @tc.desc: Install event with null bundle mgr helper returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_003, TestSize.Level1)
{
    MockFlag::singletonNull = true;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    MockFlag::singletonNull = false;
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_004
 * @tc.desc: Install event with GetBundleInfo failed returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_004, TestSize.Level1)
{
    MockFlag::getBundleInfoRet = false;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_005
 * @tc.desc: Install event for bundle without modular object extension does not insert.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_005, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleInfo("com.test.app", 0, 1,
        { MakeExtension("com.test.app", "entry", "OtherAbility", 0,
            AppExecFwk::ExtensionAbilityType::WORK_SCHEDULER) });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_006
 * @tc.desc: Install event for bundle with empty extension list does not insert.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_006, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleInfo("com.test.app", 0, 1, {});
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: HandleBundleInstall_007
 * @tc.desc: Install event inserts info with generated key, appIndex and versionCode.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_007, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 7);
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 2));
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
    EXPECT_EQ(Storage()->lastInsertKey, "100_com.test.app_2");
    EXPECT_EQ(Storage()->lastInsertVersion, 7u);
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].bundleName, "com.test.app");
    EXPECT_EQ(Storage()->lastInsertInfos[0].moduleName, "entry");
    EXPECT_EQ(Storage()->lastInsertInfos[0].abilityName, "MoeAbility");
}

/**
 * @tc.name: HandleBundleInstall_008
 * @tc.desc: Install event with IS_DISABLED metadata true.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_008, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("isDisabled", "true") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_TRUE(Storage()->lastInsertInfos[0].isDisabled);
}

/**
 * @tc.name: HandleBundleInstall_009
 * @tc.desc: Install event with IS_DISABLED metadata not true.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_009, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("isDisabled", "false") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_FALSE(Storage()->lastInsertInfos[0].isDisabled);
}

/**
 * @tc.name: HandleBundleInstall_010
 * @tc.desc: Install event with LAUNCH_MODE metadata IN_PROCESS.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_010, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("launchMode", "IN_PROCESS") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].launchMode, AAFwk::MoeLaunchMode::IN_PROCESS);
}

/**
 * @tc.name: HandleBundleInstall_011
 * @tc.desc: Install event with LAUNCH_MODE metadata CROSS_PROCESS.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_011, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("launchMode", "CROSS_PROCESS") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].launchMode, AAFwk::MoeLaunchMode::CROSS_PROCESS);
}

/**
 * @tc.name: HandleBundleInstall_012
 * @tc.desc: Install event with unknown LAUNCH_MODE metadata keeps default.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_012, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("launchMode", "UNKNOWN_MODE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].launchMode, AAFwk::MoeLaunchMode::IN_PROCESS);
}

/**
 * @tc.name: HandleBundleInstall_013
 * @tc.desc: Install event with THREAD_MODE metadata BUNDLE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_013, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("threadMode", "BUNDLE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].threadMode, AAFwk::MoeThreadMode::BUNDLE);
}

/**
 * @tc.name: HandleBundleInstall_014
 * @tc.desc: Install event with THREAD_MODE metadata TYPE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_014, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("threadMode", "TYPE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].threadMode, AAFwk::MoeThreadMode::TYPE);
}

/**
 * @tc.name: HandleBundleInstall_015
 * @tc.desc: Install event with THREAD_MODE metadata INSTANCE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_015, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("threadMode", "INSTANCE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].threadMode, AAFwk::MoeThreadMode::INSTANCE);
}

/**
 * @tc.name: HandleBundleInstall_016
 * @tc.desc: Install event with unknown THREAD_MODE metadata keeps default.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_016, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("threadMode", "UNKNOWN_MODE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].threadMode, AAFwk::MoeThreadMode::BUNDLE);
}

/**
 * @tc.name: HandleBundleInstall_017
 * @tc.desc: Install event with PROCESS_MODE metadata BUNDLE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_017, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("processMode", "BUNDLE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].processMode, AAFwk::MoeProcessMode::BUNDLE);
}

/**
 * @tc.name: HandleBundleInstall_018
 * @tc.desc: Install event with PROCESS_MODE metadata TYPE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_018, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("processMode", "TYPE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].processMode, AAFwk::MoeProcessMode::TYPE);
}

/**
 * @tc.name: HandleBundleInstall_019
 * @tc.desc: Install event with PROCESS_MODE metadata INSTANCE.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_019, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("processMode", "INSTANCE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].processMode, AAFwk::MoeProcessMode::INSTANCE);
}

/**
 * @tc.name: HandleBundleInstall_020
 * @tc.desc: Install event with unknown metadata name keeps defaults.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_020, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("unknownName", "whatever") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_FALSE(Storage()->lastInsertInfos[0].isDisabled);
    EXPECT_EQ(Storage()->lastInsertInfos[0].launchMode, AAFwk::MoeLaunchMode::IN_PROCESS);
    EXPECT_EQ(Storage()->lastInsertInfos[0].threadMode, AAFwk::MoeThreadMode::BUNDLE);
    EXPECT_EQ(Storage()->lastInsertInfos[0].processMode, AAFwk::MoeProcessMode::BUNDLE);
}

/**
 * @tc.name: HandleBundleInstall_021
 * @tc.desc: Install event with unknown PROCESS_MODE metadata keeps default.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleInstall_021, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 1,
        { MakeMetadata("processMode", "UNKNOWN_MODE") });
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED, 0,
        "com.test.app", 100, 0));
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].processMode, AAFwk::MoeProcessMode::BUNDLE);
}

/**
 * @tc.name: HandleBundleRemoved_001
 * @tc.desc: Removed event with empty bundle name returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleRemoved_001, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED, 0,
        "", 100, 0));
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleBundleRemoved_002
 * @tc.desc: Removed event without valid user id returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleRemoved_002, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED, 0,
        "com.test.app"));
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleBundleRemoved_003
 * @tc.desc: Removed event deletes data with generated key.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleRemoved_003, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED, 0,
        "com.test.app", 101, 3));
    EXPECT_EQ(Storage()->deleteDataCount, 1);
    EXPECT_EQ(Storage()->lastDeleteKey, "101_com.test.app_3");
}

/**
 * @tc.name: HandleBundleChanged_001
 * @tc.desc: Changed event with empty bundle name returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_001, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleBundleChanged_002
 * @tc.desc: Changed event without valid user id returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_002, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app"));
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleBundleChanged_003
 * @tc.desc: Changed event with null bundle mgr helper returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_003, TestSize.Level1)
{
    MockFlag::singletonNull = true;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app", 100, 0));
    MockFlag::singletonNull = false;
    EXPECT_EQ(Helper()->getBundleInfoCount, 0);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: HandleBundleChanged_004
 * @tc.desc: Changed event with GetBundleInfo failed returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_004, TestSize.Level1)
{
    MockFlag::getBundleInfoRet = false;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Helper()->getBundleInfoCount, 1);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: HandleBundleChanged_005
 * @tc.desc: Changed event for bundle without modular object extension deletes data.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_005, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleInfo("com.test.app", 0, 1, {});
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Storage()->deleteDataCount, 1);
    EXPECT_EQ(Storage()->lastDeleteKey, "100_com.test.app_0");
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: HandleBundleChanged_006
 * @tc.desc: Changed event for bundle with modular object extension inserts data.
 */
HWTEST_F(ModularObjectEventReceiverTest, HandleBundleChanged_006, TestSize.Level1)
{
    MockFlag::bundleInfo = MakeBundleWithMoeExtension("com.test.app", 9);
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED, 0,
        "com.test.app", 100, 0));
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
    EXPECT_EQ(Storage()->lastInsertKey, "100_com.test.app_0");
    EXPECT_EQ(Storage()->lastInsertVersion, 9u);
    EXPECT_EQ(Storage()->deleteDataCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_001
 * @tc.desc: Load with null bundle mgr helper returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_001, TestSize.Level1)
{
    MockFlag::singletonNull = true;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    MockFlag::singletonNull = false;
    EXPECT_EQ(Helper()->getBundleInfosCount, 0);
    EXPECT_EQ(Storage()->queryVersionCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_002
 * @tc.desc: Load with GetBundleInfos failed returns early.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_002, TestSize.Level1)
{
    MockFlag::getBundleInfosRet = false;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Storage()->queryVersionCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_003
 * @tc.desc: Load with empty bundle infos, no record is queried.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_003, TestSize.Level1)
{
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Storage()->queryVersionCount, 0);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_004
 * @tc.desc: Record exists and version changed, data is updated.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_004, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleWithMoeExtension("com.test.app", 5) };
    MockFlag::versionRecords["100_com.test.app_0"] = 4;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->queryVersionCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
    EXPECT_EQ(Storage()->lastInsertKey, "100_com.test.app_0");
    EXPECT_EQ(Storage()->lastInsertVersion, 5u);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_005
 * @tc.desc: Record exists and version changed, InsertOrUpdateData failed.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_005, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleWithMoeExtension("com.test.app", 5) };
    MockFlag::versionRecords["100_com.test.app_0"] = 4;
    MockFlag::insertOrUpdateRet = -1;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_006
 * @tc.desc: Record exists and version is the same, no update.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_006, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleWithMoeExtension("com.test.app", 5) };
    MockFlag::versionRecords["100_com.test.app_0"] = 5;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->queryVersionCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_007
 * @tc.desc: No record and infos empty, no insert.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_007, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleInfo("com.test.app", 0, 5, {}) };
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->queryVersionCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_008
 * @tc.desc: No record and infos not empty, data is inserted.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_008, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleWithMoeExtension("com.test.app", 5) };
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->queryVersionCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
    EXPECT_EQ(Storage()->lastInsertKey, "100_com.test.app_0");
    EXPECT_EQ(Storage()->lastInsertVersion, 5u);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_009
 * @tc.desc: No record and infos not empty, InsertOrUpdateData failed.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_009, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleWithMoeExtension("com.test.app", 5) };
    MockFlag::insertOrUpdateRet = -1;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
}

/**
 * @tc.name: LoadModularObjectExtensionInfos_010
 * @tc.desc: Multiple bundles are handled one by one in one load.
 */
HWTEST_F(ModularObjectEventReceiverTest, LoadModularObjectExtensionInfos_010, TestSize.Level1)
{
    MockFlag::bundleInfos = {
        MakeBundleWithMoeExtension("com.test.a", 5),   // record + version changed -> insert
        MakeBundleWithMoeExtension("com.test.b", 6),   // record + version same -> skip
        MakeBundleWithMoeExtension("com.test.c", 7),   // no record + infos not empty -> insert
        MakeBundleInfo("com.test.d", 0, 8, {})         // no record + infos empty -> skip
    };
    MockFlag::versionRecords["100_com.test.a_0"] = 4;
    MockFlag::versionRecords["100_com.test.b_0"] = 6;
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Helper()->getBundleInfosCount, 1);
    EXPECT_EQ(Storage()->queryVersionCount, 4);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 2);
}

/**
 * @tc.name: GetModularObjectExtensionInfos_001
 * @tc.desc: Extension with non MODULAR_OBJECT type is skipped in load.
 */
HWTEST_F(ModularObjectEventReceiverTest, GetModularObjectExtensionInfos_001, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleInfo("com.test.app", 0, 5,
        { MakeExtension("com.test.app", "entry", "MoeAbility", 0,
            AppExecFwk::ExtensionAbilityType::MODULAR_OBJECT),
          MakeExtension("com.test.app", "entry", "OtherAbility", 0,
            AppExecFwk::ExtensionAbilityType::WORK_SCHEDULER) }) };
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->insertOrUpdateCount, 1);
    ASSERT_EQ(Storage()->lastInsertInfos.size(), 1u);
    EXPECT_EQ(Storage()->lastInsertInfos[0].abilityName, "MoeAbility");
}

/**
 * @tc.name: GetModularObjectExtensionInfos_002
 * @tc.desc: Bundle without modular extension produces empty infos and no insert.
 */
HWTEST_F(ModularObjectEventReceiverTest, GetModularObjectExtensionInfos_002, TestSize.Level1)
{
    MockFlag::bundleInfos = { MakeBundleInfo("com.test.app", 0, 5,
        { MakeExtension("com.test.app", "entry", "OtherAbility", 0,
            AppExecFwk::ExtensionAbilityType::INPUT_METHOD) }) };
    auto receiver = MakeReceiver();
    receiver->OnReceiveEvent(MakeEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED, 100));
    EXPECT_EQ(Storage()->queryVersionCount, 1);
    EXPECT_EQ(Storage()->insertOrUpdateCount, 0);
}
}  // namespace AbilityRuntime
}  // namespace OHOS
