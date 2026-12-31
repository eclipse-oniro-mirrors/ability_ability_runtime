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

#include <string>
#include <variant>
#include <vector>

#include "ability_manager_errors.h"
#include "insight_intent_db_cache.h"
#include "insight_intent_matcher.h"
#include "insight_intent_profile.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {
namespace {
const std::string TEST_BUNDLE = "com.test.bundle";
const std::string TEST_SAMPLE_NAME = "com.test.bundle.Run";
constexpr int32_t TEST_USER_ID = 100;

std::vector<ExtractInsightIntentGenericInfo> g_genericCache;
std::vector<InsightIntentInfo> g_configCache;
IntentKey g_lastGenericKey;
IntentKey g_lastConfigKey;
bool g_hasGenericKey = false;
bool g_hasConfigKey = false;
} // namespace

// Minimal in-memory cache double for exercising InsightIntentMatcher without RDB.
InsightIntentDbCache::InsightIntentDbCache() {}

InsightIntentDbCache::~InsightIntentDbCache() {}

void InsightIntentDbCache::GetInsightIntentGenericInfoByName(IntentKey key,
    std::vector<ExtractInsightIntentGenericInfo> &genericInfos)
{
    g_lastGenericKey = key;
    g_hasGenericKey = true;
    genericInfos = g_genericCache;
}

void InsightIntentDbCache::GetConfigInsightIntentInfoByName(IntentKey key,
    std::vector<InsightIntentInfo> &infos)
{
    g_lastConfigKey = key;
    g_hasConfigKey = true;
    infos = g_configCache;
}

class InsightIntentMatcherTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void InsightIntentMatcherTest::SetUpTestCase()
{}

void InsightIntentMatcherTest::TearDownTestCase()
{}

void InsightIntentMatcherTest::SetUp()
{
    g_genericCache.clear();
    g_configCache.clear();
    g_lastGenericKey = IntentKey();
    g_lastConfigKey = IntentKey();
    g_hasGenericKey = false;
    g_hasConfigKey = false;
}

void InsightIntentMatcherTest::TearDown()
{
    g_genericCache.clear();
    g_configCache.clear();
}

ExtractInsightIntentGenericInfo MakeGenericInfo(const std::string &bundleName,
    const std::string &moduleName, const std::string &intentName,
    InfoType type = InfoType::Link)
{
    ExtractInsightIntentGenericInfo info;
    info.bundleName = bundleName;
    info.moduleName = moduleName;
    info.intentName = intentName;
    info.displayName = intentName + ".display";
    info.decoratorType = "@InsightIntentLink";
    info.cancellable = true;
    if (type == InfoType::Entry) {
        info.set<InsightIntentEntryInfo>();
        auto &entry = info.get<InsightIntentEntryInfo>();
        entry.abilityName = "EntryAbility";
        entry.executeMode = {AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND};
    } else if (type == InfoType::Page) {
        info.set<InsightIntentPageInfo>();
        auto &page = info.get<InsightIntentPageInfo>();
        page.pagePath = "pages/Index";
        page.uiAbility = "PageAbility";
    } else if (type == InfoType::Form) {
        info.set<InsightIntentFormInfo>();
        auto &form = info.get<InsightIntentFormInfo>();
        form.abilityName = "FormAbility";
        form.formName = "widget";
    } else {
        info.set<InsightIntentLinkInfo>();
        auto &link = info.get<InsightIntentLinkInfo>();
        link.uri = "https://example.test";
    }
    return info;
}

InsightIntentInfo MakeConfigInfo(const std::string &bundleName, const std::string &moduleName,
    const std::string &intentName)
{
    InsightIntentInfo info;
    info.bundleName = bundleName;
    info.moduleName = moduleName;
    info.intentName = intentName;
    info.uiAbilityIntentInfo.abilityName = "MainAbility";
    info.uiAbilityIntentInfo.supportExecuteMode = {
        AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND,
        AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND,
    };
    return info;
}

/**
 * @tc.name: ConvertConfigToGenericInfo_UiAbility_001
 * @tc.desc: UIAbility config InsightIntent converts to Entry info with its execute modes.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_UiAbility_001, TestSize.Level1)
{
    auto config = MakeConfigInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME);
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.bundleName, TEST_BUNDLE);
    EXPECT_EQ(generic.moduleName, "entry");
    EXPECT_EQ(generic.intentName, TEST_SAMPLE_NAME);
    EXPECT_TRUE(generic.decoratorType.empty());
    EXPECT_EQ(generic.currentType, InfoType::Entry);
    ASSERT_TRUE(std::holds_alternative<InsightIntentEntryInfo>(generic.data));
    const auto &entry = std::get<InsightIntentEntryInfo>(generic.data);
    EXPECT_EQ(entry.abilityName, "MainAbility");
    ASSERT_EQ(entry.executeMode.size(), 2U);
    EXPECT_EQ(entry.executeMode[0], AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND);
    EXPECT_EQ(entry.executeMode[1], AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND);
}

/**
 * @tc.name: ConvertConfigToGenericInfo_ServiceExtension_002
 * @tc.desc: ServiceExtension config InsightIntent converts to Entry info with SERVICE_EXTENSION mode.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_ServiceExtension_002, TestSize.Level1)
{
    InsightIntentInfo config;
    config.bundleName = TEST_BUNDLE;
    config.moduleName = "service";
    config.intentName = TEST_SAMPLE_NAME;
    config.serviceExtensionIntentInfo.abilityName = "SvcExt";
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.currentType, InfoType::Entry);
    const auto &entry = generic.get<InsightIntentEntryInfo>();
    EXPECT_EQ(entry.abilityName, "SvcExt");
    ASSERT_EQ(entry.executeMode.size(), 1U);
    EXPECT_EQ(entry.executeMode[0], AppExecFwk::ExecuteMode::SERVICE_EXTENSION_ABILITY);
}

/**
 * @tc.name: ConvertConfigToGenericInfo_UiExtension_003
 * @tc.desc: UIExtension config InsightIntent converts to Entry info with UI_EXTENSION mode.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_UiExtension_003, TestSize.Level1)
{
    InsightIntentInfo config;
    config.bundleName = TEST_BUNDLE;
    config.moduleName = "extension";
    config.intentName = TEST_SAMPLE_NAME;
    config.uiExtensionIntentInfo.abilityName = "UiExt";
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.currentType, InfoType::Entry);
    const auto &entry = generic.get<InsightIntentEntryInfo>();
    EXPECT_EQ(entry.abilityName, "UiExt");
    ASSERT_EQ(entry.executeMode.size(), 1U);
    EXPECT_EQ(entry.executeMode[0], AppExecFwk::ExecuteMode::UI_EXTENSION_ABILITY);
}

/**
 * @tc.name: ConvertConfigToGenericInfo_Form_004
 * @tc.desc: Form config InsightIntent converts to Form info with ability and form names.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_Form_004, TestSize.Level1)
{
    InsightIntentInfo config;
    config.bundleName = TEST_BUNDLE;
    config.moduleName = "form";
    config.intentName = TEST_SAMPLE_NAME;
    config.formIntentInfo.abilityName = "FormAbility";
    config.formIntentInfo.formName = "WidgetForm";
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.currentType, InfoType::Form);
    const auto &form = generic.get<InsightIntentFormInfo>();
    EXPECT_EQ(form.abilityName, "FormAbility");
    EXPECT_EQ(form.formName, "WidgetForm");
}

/**
 * @tc.name: ConvertConfigToGenericInfo_Empty_005
 * @tc.desc: Config InsightIntent without ability data only copies common fields and leaves data None.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_Empty_005, TestSize.Level1)
{
    InsightIntentInfo config;
    config.bundleName = TEST_BUNDLE;
    config.moduleName = "entry";
    config.intentName = TEST_SAMPLE_NAME;
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.bundleName, TEST_BUNDLE);
    EXPECT_EQ(generic.moduleName, "entry");
    EXPECT_EQ(generic.intentName, TEST_SAMPLE_NAME);
    EXPECT_TRUE(generic.decoratorType.empty());
    EXPECT_EQ(generic.currentType, InfoType::None);
}

/**
 * @tc.name: ConvertConfigToGenericInfo_Precedence_006
 * @tc.desc: Config with multiple ability types chooses UIAbility over service/UI/form.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, ConvertConfigToGenericInfo_Precedence_006, TestSize.Level1)
{
    InsightIntentInfo config;
    config.bundleName = TEST_BUNDLE;
    config.moduleName = "entry";
    config.intentName = TEST_SAMPLE_NAME;
    config.uiAbilityIntentInfo.abilityName = "MainAbility";
    config.serviceExtensionIntentInfo.abilityName = "SvcExt";
    config.uiExtensionIntentInfo.abilityName = "UiExt";
    config.formIntentInfo.abilityName = "FormAbility";
    ExtractInsightIntentGenericInfo generic;

    InsightIntentMatcher::ConvertConfigToGenericInfo(config, generic);

    EXPECT_EQ(generic.currentType, InfoType::Entry);
    EXPECT_EQ(generic.get<InsightIntentEntryInfo>().abilityName, "MainAbility");
}

/**
 * @tc.name: GetMatchedIntentInfos_GenericAndConfig_007
 * @tc.desc: GetMatchedIntentInfos returns matching generic and config entries.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_GenericAndConfig_007, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    g_configCache.emplace_back(MakeConfigInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 2U);
    EXPECT_EQ(matched[0].intentName, TEST_SAMPLE_NAME);
    EXPECT_EQ(matched[0].currentType, InfoType::Link);
    EXPECT_EQ(matched[1].intentName, TEST_SAMPLE_NAME);
    EXPECT_EQ(matched[1].currentType, InfoType::Entry);
    EXPECT_EQ(matched[1].get<InsightIntentEntryInfo>().abilityName, "MainAbility");
}

/**
 * @tc.name: GetMatchedIntentInfos_FiltersByName_008
 * @tc.desc: GetMatchedIntentInfos keeps only entries whose InsightIntent name equals the requested one.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_FiltersByName_008, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", "OtherIntent"));
    g_configCache.emplace_back(MakeConfigInfo(TEST_BUNDLE, "entry", "OtherIntent"));
    g_configCache.emplace_back(MakeConfigInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 2U);
    EXPECT_EQ(matched[0].intentName, TEST_SAMPLE_NAME);
    EXPECT_EQ(matched[1].intentName, TEST_SAMPLE_NAME);
}

/**
 * @tc.name: GetMatchedIntentInfos_MultipleModules_009
 * @tc.desc: GetMatchedIntentInfos returns matching entries across multiple modules.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_MultipleModules_009, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "moduleA", TEST_SAMPLE_NAME, InfoType::Entry));
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "moduleB", TEST_SAMPLE_NAME, InfoType::Page));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 2U);
    EXPECT_EQ(matched[0].moduleName, "moduleA");
    EXPECT_EQ(matched[0].currentType, InfoType::Entry);
    EXPECT_EQ(matched[1].moduleName, "moduleB");
    EXPECT_EQ(matched[1].currentType, InfoType::Page);
}

/**
 * @tc.name: GetMatchedIntentInfos_NoMatch_010
 * @tc.desc: GetMatchedIntentInfos returns INVALID_VALUE and clears previous output when nothing matches.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_NoMatch_010, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", "OtherIntent"));
    g_configCache.emplace_back(MakeConfigInfo(TEST_BUNDLE, "entry", "OtherConfig"));
    std::vector<ExtractInsightIntentGenericInfo> matched(2);
    matched[0].bundleName = "stale";

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_TRUE(matched.empty());
}

/**
 * @tc.name: GetMatchedIntentInfos_EmptyCaches_011
 * @tc.desc: GetMatchedIntentInfos returns INVALID_VALUE when both caches are empty.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_EmptyCaches_011, TestSize.Level1)
{
    std::vector<ExtractInsightIntentGenericInfo> matched(1);

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_INVALID_VALUE);
    EXPECT_TRUE(matched.empty());
}

/**
 * @tc.name: GetMatchedIntentInfos_KeyFields_012
 * @tc.desc: GetMatchedIntentInfos queries both cache methods with bundle and explicit user id.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_KeyFields_012, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    EXPECT_TRUE(g_hasGenericKey);
    EXPECT_TRUE(g_hasConfigKey);
    EXPECT_EQ(g_lastGenericKey.bundleName, TEST_BUNDLE);
    EXPECT_TRUE(g_lastGenericKey.moduleName.empty());
    EXPECT_TRUE(g_lastGenericKey.intentName.empty());
    EXPECT_EQ(g_lastGenericKey.userId, TEST_USER_ID);
    EXPECT_EQ(g_lastConfigKey.bundleName, TEST_BUNDLE);
    EXPECT_EQ(g_lastConfigKey.userId, TEST_USER_ID);
}

/**
 * @tc.name: GetMatchedIntentInfos_ConfigOnly_013
 * @tc.desc: GetMatchedIntentInfos succeeds when only config cache contains the InsightIntent.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_ConfigOnly_013, TestSize.Level1)
{
    g_configCache.emplace_back(MakeConfigInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 1U);
    EXPECT_EQ(matched[0].currentType, InfoType::Entry);
    EXPECT_EQ(matched[0].get<InsightIntentEntryInfo>().abilityName, "MainAbility");
}

/**
 * @tc.name: GetMatchedIntentInfos_GenericOnly_014
 * @tc.desc: GetMatchedIntentInfos succeeds when only generic cache contains the InsightIntent.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_GenericOnly_014, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME, InfoType::Form));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, TEST_SAMPLE_NAME, TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 1U);
    EXPECT_EQ(matched[0].currentType, InfoType::Form);
    EXPECT_EQ(matched[0].get<InsightIntentFormInfo>().formName, "widget");
}

/**
 * @tc.name: GetMatchedIntentInfos_EmptyIntentName_015
 * @tc.desc: GetMatchedIntentInfos matches an empty InsightIntent name only when cache entry is also empty.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(InsightIntentMatcherTest, GetMatchedIntentInfos_EmptyIntentName_015, TestSize.Level1)
{
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", ""));
    g_genericCache.emplace_back(MakeGenericInfo(TEST_BUNDLE, "entry", TEST_SAMPLE_NAME));
    std::vector<ExtractInsightIntentGenericInfo> matched;

    auto ret = InsightIntentMatcher::GetMatchedIntentInfos(TEST_BUNDLE, "", TEST_USER_ID, matched);

    EXPECT_EQ(ret, ERR_OK);
    ASSERT_EQ(matched.size(), 1U);
    EXPECT_TRUE(matched[0].intentName.empty());
}
} // namespace AbilityRuntime
} // namespace OHOS
