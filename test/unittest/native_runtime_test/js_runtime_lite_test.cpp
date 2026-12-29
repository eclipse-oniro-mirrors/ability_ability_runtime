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

#include <atomic>
#include <gtest/gtest.h>
#include <thread>

#define private public
#define protected public
#include "hilog_tag_wrapper.h"
#include "js_runtime.h"
#include "js_environment.h"
#include "js_runtime_lite.h"
#undef private
#undef protected

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityRuntime {

class JsRuntimeLiteTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void JsRuntimeLiteTest::SetUpTestCase() {}

void JsRuntimeLiteTest::TearDownTestCase() {}

void JsRuntimeLiteTest::SetUp() {}

void JsRuntimeLiteTest::TearDown() {}

/**
 * @tc.name: JsRuntimeLiteTest_001
 * @tc.desc: basic function test.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, JsRuntimeLiteTest_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_001 start");
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    auto err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    EXPECT_EQ(err, napi_status::napi_ok);

    err = JsRuntimeLite::GetInstance().RemoveJsEnv(reinterpret_cast<napi_env>(jsEnv->GetNativeEngine()));
    EXPECT_EQ(err, napi_status::napi_ok);
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_001 end");
}

/**
 * @tc.name: JsRuntimeLiteTest_002
 * @tc.desc: basic function test.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, JsRuntimeLiteTest_002, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_002 start");
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    auto err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    EXPECT_EQ(err, napi_status::napi_ok);

    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv2 = nullptr;
    err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv2);
    EXPECT_EQ(err, napi_status::napi_create_ark_runtime_only_one_env_per_thread);

    err = JsRuntimeLite::GetInstance().RemoveJsEnv(reinterpret_cast<napi_env>(jsEnv->GetNativeEngine()));
    EXPECT_EQ(err, napi_status::napi_ok);

    err = JsRuntimeLite::GetInstance().RemoveJsEnv(reinterpret_cast<napi_env>(jsEnv2->GetNativeEngine()));
    EXPECT_EQ(err, napi_status::napi_destroy_ark_runtime_env_not_exist);
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_002 end");
}

/**
 * @tc.name: JsRuntimeLiteTest_003
 * @tc.desc: basic function test.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, JsRuntimeLiteTest_003, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_003 start");
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    auto err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    EXPECT_EQ(err, napi_status::napi_ok);

    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    err = JsRuntimeLite::GetInstance().Init(options, env);
    EXPECT_EQ(err, napi_status::napi_ok);

    err = JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    EXPECT_EQ(err, napi_status::napi_ok);
    TAG_LOGI(AAFwkTag::TEST, "JsRuntimeLiteTest_003 end");
}

/**
 * @tc.name: GetChildOptions_0100
 * @tc.desc: JsRuntime test for GetChildOptions.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetChildOptions_0100, TestSize.Level1)
{
    auto child = JsRuntimeLite::GetInstance().GetChildOptions();
    EXPECT_TRUE(child == nullptr);
}

/**
 * @tc.name: GetPkgContextInfoListMap_0100
 * @tc.desc: JsRuntimeLiteTest test for GetPkgContextInfoListMap.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetPkgContextInfoListMap_0100, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0100 start");

    std::map<std::string, std::string> modulePkgContentMap;
    std::string pkgContentJsonString = R"({"library":{"packageName":"library","bundleName":"com.xxx.xxxx","moduleName":
                "library","version":"1.0.0","entryPath":"","isSO":false}})";
    modulePkgContentMap["entry"] = pkgContentJsonString;

    AbilityRuntime::Runtime::Options options;
    options.preload = true;
    auto jsRuntime = AbilityRuntime::JsRuntime::Create(options);
    std::map<std::string, std::vector<std::vector<std::string>>> ret;
    std::map<std::string, std::string> pkgAliasMap;
    JsRuntimeLite::GetInstance().GetPkgContextInfoListMap(modulePkgContentMap, ret, pkgAliasMap);
    std::string expectString = "library:packageName:library:bundleName:";
    expectString += "com.xxx.xxxx:moduleName:library:version:1.0.0:entryPath::isSO:false:";
    auto it = ret.find("entry");
    ASSERT_EQ(it, ret.end());
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0100 end");
}

/**
 * @tc.name: GetPkgContextInfoListMap_0200
 * @tc.desc: JsRuntimeLiteTest test for GetPkgContextInfoListMap.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetPkgContextInfoListMap_0200, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0200 start");

    std::map<std::string, std::string> modulePkgContentMap;
    std::string pkgContentJsonString = R"({"library":{"packageName":"library","bundleName":"com.xxx.xxxx","moduleName":
                "library","version":"1.0.0","entryPath":"","isSO":false}})";
    modulePkgContentMap["entry"] = pkgContentJsonString;

    std::string libraryString = R"({"library":{"packageName":"library","bundleName":"com.xxx.xxxx","moduleName":
                "library","version":"1.0.0","entryPath":"","isSO":false}})";
    modulePkgContentMap["library"] = libraryString;

    AbilityRuntime::Runtime::Options options;
    options.preload = true;
    auto jsRuntime = AbilityRuntime::JsRuntime::Create(options);
    std::map<std::string, std::vector<std::vector<std::string>>> ret;
    std::map<std::string, std::string> pkgAliasMap;
    JsRuntimeLite::GetInstance().GetPkgContextInfoListMap(modulePkgContentMap, ret, pkgAliasMap);
    std::string expectString = "library:packageName:library:bundleName:";
    expectString += "com.xxx.xxxx:moduleName:library:version:1.0.0:entryPath::isSO:false:";
    auto it = ret.find("entry");
    ASSERT_EQ(it, ret.end());
    auto libraryIt = ret.find("library");
    ASSERT_EQ(libraryIt, ret.end());
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0200 end");
}

/**
 * @tc.name: GetPkgContextInfoListMap_0300
 * @tc.desc: JsRuntimeLiteTest test for GetPkgContextInfoListMap.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetPkgContextInfoListMap_0300, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0300 start");

    std::map<std::string, std::string> modulePkgContentMap;
    std::string pkgContentJsonString = R"({"library":{"packageName":"library","bundleName":"com.xxx.xxxx","moduleName":
                "library","version":"1.0.0","entryPath":"","isSO":false}})";
    modulePkgContentMap["entry"] = pkgContentJsonString;

    std::string libraryString = R"({"library":{"packageName":"library","bundleName":"com.xxx.xxxx","moduleName":
                "library","version":"1.0.0","entryPath":"","isSO":false}})";
    modulePkgContentMap["library"] = libraryString;

    AbilityRuntime::Runtime::Options options;
    options.preload = true;
    auto jsRuntime = AbilityRuntime::JsRuntime::Create(options);
    std::unordered_map<std::string, std::pair<std::unique_ptr<uint8_t[]>, size_t>> pkgInfoMap;
    JsRuntimeLite::GetInstance().GetPkgContextInfoListMap(modulePkgContentMap, pkgInfoMap);
    std::string expectString = "library:packageName:library:bundleName:";
    expectString += "com.xxx.xxxx:moduleName:library:version:1.0.0:entryPath::isSO:false:";
    auto it = pkgInfoMap.find("entry");
    ASSERT_EQ(it, pkgInfoMap.end());
    auto libraryIt = pkgInfoMap.find("library");
    ASSERT_EQ(libraryIt, pkgInfoMap.end());
    TAG_LOGI(AAFwkTag::TEST, "GetPkgContextInfoListMap_0300 end");
}

/**
 * @tc.name: Init_0100
 * @tc.desc: JsRuntimeLiteTest test for Init.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, Init_0100, TestSize.Level1)
{
    napi_env env = {};
    Options options;
    JsRuntimeLite::GetInstance().envMap_.clear();
    JsRuntimeLite::GetInstance().preloadedMap_.clear();

    auto ret = JsRuntimeLite::GetInstance().Init(options, env);
    EXPECT_EQ(ret, napi_status::napi_generic_failure);
}

/**
 * @tc.name: Init_0200
 * @tc.desc: JsRuntimeLiteTest test for Init.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, Init_0200, TestSize.Level1)
{
    napi_env env = {};
    Options options;
    auto jsEnv = std::make_shared<JsEnv::JsEnvironment>();
    jsEnv->vm_ = nullptr;
    JsRuntimeLite::GetInstance().envMap_.emplace(env, jsEnv);

    auto ret = JsRuntimeLite::GetInstance().Init(options, env);
    EXPECT_EQ(ret, napi_status::napi_generic_failure);
    // reset private state to keep envMap_ and preloadedMap_ in sync for later cases
    JsRuntimeLite::GetInstance().envMap_.clear();
    JsRuntimeLite::GetInstance().preloadedMap_.clear();
}

/**
 * @tc.name: AddEnv_0100
 * @tc.desc: JsRuntimeLiteTest test for AddEnv.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, AddEnv_0100, TestSize.Level1)
{
    napi_env env = {};
    auto jsEnv = std::make_shared<JsEnv::JsEnvironment>();
    JsRuntimeLite::GetInstance().threadIds_.clear();
    JsRuntimeLite::GetInstance().envMap_.clear();
    JsRuntimeLite::GetInstance().preloadedMap_.clear();
    JsRuntimeLite::GetInstance().envMap_.emplace(env, jsEnv);

    auto ret = JsRuntimeLite::GetInstance().AddEnv(env, jsEnv);
    EXPECT_EQ(ret, napi_status::napi_generic_failure);
    // AddEnv inserted the current thread id before failing, reset it for later cases
    JsRuntimeLite::GetInstance().threadIds_.clear();
    JsRuntimeLite::GetInstance().envMap_.clear();
    JsRuntimeLite::GetInstance().preloadedMap_.clear();
}

/**
 * @tc.name: GetEcmaVm_0100
 * @tc.desc: JsRuntimeLiteTest test for GetEcmaVm.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetEcmaVm_0100, TestSize.Level1)
{
    auto ret = JsRuntimeLite::GetInstance().GetEcmaVm(nullptr);
    EXPECT_EQ(ret, nullptr);
}

/**
 * @tc.name: GetJsEnv_0100
 * @tc.desc: JsRuntimeLiteTest test for GetJsEnv.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, GetJsEnv_0100, TestSize.Level1)
{
    napi_env env = {};
    JsRuntimeLite::GetInstance().envMap_.clear();
    JsRuntimeLite::GetInstance().preloadedMap_.clear();
    
    auto ret = JsRuntimeLite::GetInstance().GetJsEnv(env);
    EXPECT_EQ(ret, nullptr);
}

/**
 * @tc.name: InitLoop_0100
 * @tc.desc: JsRuntimeLiteTest test for InitLoop.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, InitLoop_0100, TestSize.Level1)
{
    auto ret = JsRuntimeLite::GetInstance().InitLoop(nullptr);
    EXPECT_EQ(ret, false);
}

/**
 * @tc.name: ParsePkgContextInfoJsonString_0100
 * @tc.desc: JsRuntimeLiteTest test for ParsePkgContextInfoJsonString.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, ParsePkgContextInfoJsonString_0100, TestSize.Level1)
{
    nlohmann::json itemObject;
    itemObject["key"] = "value";
    std::string key = "key";
    std::vector<std::string> items = {};
    JsRuntimeLite::GetInstance().ParsePkgContextInfoJsonString(itemObject, key, items);
    auto rBeginIt = items.rbegin();
    EXPECT_EQ(*rBeginIt, "value");
}

/**
 * @tc.name: ParsePkgContextInfoJsonString_0200
 * @tc.desc: JsRuntimeLiteTest test for ParsePkgContextInfoJsonString.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, ParsePkgContextInfoJsonString_0200, TestSize.Level1)
{
    nlohmann::json itemObject;
    itemObject["key"] = "value";
    std::string key = "FakeKey";
    std::vector<std::string> items = {};
    JsRuntimeLite::GetInstance().ParsePkgContextInfoJsonString(itemObject, key, items);
    auto rBeginIt = items.rbegin();
    EXPECT_EQ(*rBeginIt, "");
}

/**
 * @tc.name: Init_001
 * @tc.desc: preloadedMap_ per-env state machine: AddEnv inserts initial false, preload-to-real
 *           double Init updates true then false, RemoveJsEnv erases the entry.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, Init_001, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "Init_001 start");
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv = nullptr;
    auto err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_EQ(err, napi_status::napi_ok);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    auto &preloadedMap = JsRuntimeLite::GetInstance().preloadedMap_;

    // AddEnv registers initial false for the new env
    auto it = preloadedMap.find(env);
    ASSERT_NE(it, preloadedMap.end());
    EXPECT_FALSE(it->second);

    // preload phase: Init with preload=true marks this env as preloaded
    options.preload = true;
    err = JsRuntimeLite::GetInstance().Init(options, env);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_TRUE(preloadedMap[env]);

    // real phase: Init with preload=false runs full init and clears the flag,
    // console module is not initialized twice for the same env
    options.preload = false;
    err = JsRuntimeLite::GetInstance().Init(options, env);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_FALSE(preloadedMap[env]);

    // RemoveJsEnv erases the per-env entry
    err = JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_EQ(preloadedMap.find(env), preloadedMap.end());
    TAG_LOGI(AAFwkTag::TEST, "Init_001 end");
}

/**
 * @tc.name: Init_002
 * @tc.desc: cross-env isolation: a stale preloaded state left by a removed env must not leak
 *           into a newly created env on the same thread.
 * @tc.type: FUNC
 */
HWTEST_F(JsRuntimeLiteTest, Init_002, TestSize.Level2)
{
    TAG_LOGI(AAFwkTag::TEST, "Init_002 start");
    auto &preloadedMap = JsRuntimeLite::GetInstance().preloadedMap_;

    // env1: preload init leaves per-env state true, then env1 is removed
    Options preloadOptions;
    preloadOptions.preload = true;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv1 = nullptr;
    auto err = JsRuntimeLite::GetInstance().CreateJsEnv(preloadOptions, jsEnv1);
    ASSERT_EQ(err, napi_status::napi_ok);
    napi_env env1 = reinterpret_cast<napi_env>(jsEnv1->GetNativeEngine());
    err = JsRuntimeLite::GetInstance().Init(preloadOptions, env1);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_TRUE(preloadedMap[env1]);
    err = JsRuntimeLite::GetInstance().RemoveJsEnv(env1);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_EQ(preloadedMap.find(env1), preloadedMap.end());

    // env2: fresh env must start from false instead of inheriting env1's stale preloaded state
    Options options;
    std::shared_ptr<OHOS::JsEnv::JsEnvironment> jsEnv2 = nullptr;
    err = JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv2);
    ASSERT_EQ(err, napi_status::napi_ok);
    napi_env env2 = reinterpret_cast<napi_env>(jsEnv2->GetNativeEngine());
    EXPECT_NE(preloadedMap.find(env2), preloadedMap.end());
    EXPECT_FALSE(preloadedMap[env2]);
    err = JsRuntimeLite::GetInstance().Init(options, env2);
    EXPECT_EQ(err, napi_status::napi_ok);
    EXPECT_FALSE(preloadedMap[env2]);
    err = JsRuntimeLite::GetInstance().RemoveJsEnv(env2);
    EXPECT_EQ(err, napi_status::napi_ok);
    TAG_LOGI(AAFwkTag::TEST, "Init_002 end");
}
}  // namespace AbilityRuntime
}  // namespace OHOS