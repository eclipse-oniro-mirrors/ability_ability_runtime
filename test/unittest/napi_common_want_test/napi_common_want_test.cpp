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
#include <gmock/gmock.h>

#include "access_token.h"
#include "array_wrapper.h"
#include "bool_wrapper.h"
#include "hilog_tag_wrapper.h"
#include "ipc_object_stub.h"
#include "js_runtime_lite.h"
#include "napi_common_util.h"
#include "napi_common_want.h"
#include "napi/native_api.h"
#include "napi_remote_object.h"
#include "remote_object_wrapper.h"
#include "string_wrapper.h"
#include "token_setproc.h"
#include "want_params_wrapper.h"

using namespace testing;
using namespace testing::ext;
using namespace OHOS::AAFwk;

namespace OHOS {
namespace AppExecFwk {

class NapiCommonWantTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();
};

void NapiCommonWantTest::SetUpTestCase()
{
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest SetUpTestCase start");
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest SetUpTestCase end");
}

void NapiCommonWantTest::TearDownTestCase()
{
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest TearDownTestCase start");
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest TearDownTestCase end");
}

void NapiCommonWantTest::SetUp()
{
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest SetUp start");
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest SetUp end");
}

void NapiCommonWantTest::TearDown()
{
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest TearDown start");
    TAG_LOGI(AAFwkTag::TEST, "NapiCommonWantTest TearDown end");
}

class MockRemoteObject : public IPCObjectStub {
public:
    MockRemoteObject() : IPCObjectStub(u"mock_remote_object") {}

    ~MockRemoteObject() override = default;
};

/**
 * @tc.name: BlackListFilter_NotFilter_0100
 * @tc.desc: proNameNotFilter matches the property name, should not be filtered.
 */
HWTEST_F(NapiCommonWantTest, BlackListFilter_NotFilter_0100, Function | MediumTest | Level1)
{
    std::string strProName = "action";
    std::string proNameNotFilter = "action";
    bool isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);

    strProName = "parameters";
    proNameNotFilter = "parameters";
    isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);
}

/**
 * @tc.name: BlackListFilter_WindowMode_0100
 * @tc.desc: PARAM_RESV_WINDOW_MODE is reserved and should be filtered.
 */
HWTEST_F(NapiCommonWantTest, BlackListFilter_WindowMode_0100, Function | MediumTest | Level1)
{
    std::string strProName = Want::PARAM_RESV_WINDOW_MODE;
    std::string proNameNotFilter = "";
    bool isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_TRUE(isFiltered);

    proNameNotFilter = "proNameNotFilter";
    isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_TRUE(isFiltered);
}

/**
 * @tc.name: BlackListFilter_DisplayId_0100
 * @tc.desc: PARAM_RESV_DISPLAY_ID is reserved and should be filtered.
 */
HWTEST_F(NapiCommonWantTest, BlackListFilter_DisplayId_0100, Function | MediumTest | Level1)
{
    std::string strProName = Want::PARAM_RESV_DISPLAY_ID;
    std::string proNameNotFilter = "";
    bool isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_TRUE(isFiltered);

    proNameNotFilter = "proNameNotFilter";
    isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_TRUE(isFiltered);
}

/**
 * @tc.name: BlackListFilter_NonReserved_0100
 * @tc.desc: A normal property name should not be filtered.
 */
HWTEST_F(NapiCommonWantTest, BlackListFilter_NonReserved_0100, Function | MediumTest | Level1)
{
    std::string strProName = "normalKey";
    std::string proNameNotFilter = "";
    bool isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);

    strProName = "otherKey";
    isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);
}

/**
 * @tc.name: BlackListFilter_OriginStringNotFiltered_0100
 * @tc.desc: PARAM_SET_URI_WITH_ORIGIN_STRING must NOT be blacklisted so that the
 *          NAPI unwrap path can carry the pass-through flag to the server side.
 */
HWTEST_F(NapiCommonWantTest, BlackListFilter_OriginStringNotFiltered_0100, Function | MediumTest | Level1)
{
    std::string strProName = Want::PARAM_SET_URI_WITH_ORIGIN_STRING;
    std::string proNameNotFilter = "";
    bool isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);

    proNameNotFilter = "proNameNotFilter";
    isFiltered = BlackListFilter(strProName, proNameNotFilter);
    EXPECT_FALSE(isFiltered);
}

/**
 * @tc.name: SetUriWithPassThroughFlag_NoFlag_0100
 * @tc.desc: No pass-through flag set, uri is set directly.
 */
HWTEST_F(NapiCommonWantTest, SetUriWithPassThroughFlag_NoFlag_0100, Function | MediumTest | Level1)
{
    AAFwk::Want want;
    std::string uriString = "https://www.example.com/path";
    SetUriWithPassThroughFlag(uriString, want);
    EXPECT_EQ(want.GetUriString(), uriString);

    uriString = "https://www.example.com/another";
    SetUriWithPassThroughFlag(uriString, want);
    EXPECT_EQ(want.GetUriString(), uriString);
}

/**
 * @tc.name: SetUriWithPassThroughFlag_NonSystemApp_0100
 * @tc.desc: Pass-through flag set but caller is not a system app, uri is set directly.
 */
HWTEST_F(NapiCommonWantTest, SetUriWithPassThroughFlag_NonSystemApp_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    SetUriWithPassThroughFlag("https://www.example.com/path", want);
    EXPECT_EQ(want.GetUriString(), "https://www.example.com/path");

    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: SetUriWithPassThroughFlag_SystemApp_0100
 * @tc.desc: Pass-through flag set and caller is a system app, raw uri restored.
 */
HWTEST_F(NapiCommonWantTest, SetUriWithPassThroughFlag_SystemApp_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();

    uint64_t systemAppMask = (static_cast<uint64_t>(1) << 32);
    uint32_t tokenID = Security::AccessToken::DEFAULT_TOKEN_VERSION;
    Security::AccessToken::AccessTokenIDInner *idInner =
        reinterpret_cast<Security::AccessToken::AccessTokenIDInner *>(&tokenID);
    idInner->type = Security::AccessToken::TOKEN_HAP;
    uint64_t fullTokenId = systemAppMask | tokenID;
    SetSelfTokenID(fullTokenId);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    SetUriWithPassThroughFlag("https://www.example.com/path", want);
    EXPECT_EQ(want.GetUriString(), "https://www.example.com/path");

    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: SetUriWithPassThroughFlag_FlagNotSetOnWant_0100
 * @tc.desc: Flag param absent on the want, direct SetUri regardless of caller identity.
 */
HWTEST_F(NapiCommonWantTest, SetUriWithPassThroughFlag_FlagNotSetOnWant_0100, Function | MediumTest | Level1)
{
    AAFwk::Want want;
    std::string uriString = "https://www.example.com/path";
    bool passThroughFlag = want.GetBoolParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, false);
    EXPECT_FALSE(passThroughFlag);

    SetUriWithPassThroughFlag(uriString, want);
    EXPECT_EQ(want.GetUriString(), uriString);
}

/**
 * @tc.name: UnwrapWant_NullParam_0100
 * @tc.desc: Null param is rejected by the type guard.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_NullParam_0100, Function | MediumTest | Level1)
{
    AAFwk::Want want;
    napi_env env = nullptr;
    napi_value param = nullptr;
    bool result = UnwrapWant(env, param, want);
    EXPECT_FALSE(result);
}

/**
 * @tc.name: UnwrapWantParams_NullParam_0100
 * @tc.desc: Null param is rejected by the type guard.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWantParams_NullParam_0100, Function | MediumTest | Level1)
{
    AAFwk::WantParams wantParams;
    napi_env env = nullptr;
    napi_value param = nullptr;
    bool result = UnwrapWantParams(env, param, wantParams);
    EXPECT_FALSE(result);
}

/**
 * @tc.name: WrapWant_NonSystemApp_KeepsPassThroughFlag_0100
 * @tc.desc: Non-system app is the final hop, the pass-through flag is preserved
 *          when the want is wrapped to the JS layer.
 */
HWTEST_F(NapiCommonWantTest, WrapWant_NonSystemApp_KeepsPassThroughFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    napi_value jsWant = WrapWant(env, want);
    ASSERT_NE(jsWant, nullptr);

    napi_value jsParams = GetPropertyValueByPropertyName(env, jsWant, "parameters", napi_object);
    ASSERT_NE(jsParams, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsParams,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: WrapWant_SystemApp_KeepsPassThroughFlag_0100
 * @tc.desc: System app may keep forwarding, the pass-through flag is preserved
 *          when the want is wrapped to the JS layer.
 */
HWTEST_F(NapiCommonWantTest, WrapWant_SystemApp_KeepsPassThroughFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();

    uint64_t systemAppMask = (static_cast<uint64_t>(1) << 32);
    uint32_t tokenID = Security::AccessToken::DEFAULT_TOKEN_VERSION;
    Security::AccessToken::AccessTokenIDInner *idInner =
        reinterpret_cast<Security::AccessToken::AccessTokenIDInner *>(&tokenID);
    idInner->type = Security::AccessToken::TOKEN_HAP;
    uint64_t fullTokenId = systemAppMask | tokenID;
    SetSelfTokenID(fullTokenId);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    napi_value jsWant = WrapWant(env, want);
    ASSERT_NE(jsWant, nullptr);

    napi_value jsParams = GetPropertyValueByPropertyName(env, jsWant, "parameters", napi_object);
    ASSERT_NE(jsParams, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsParams,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: WrapWantParams_NonSystemApp_KeepsPassThroughFlag_0100
 * @tc.desc: WrapWantParams is invoked directly (bypassing WrapWant); the
 *          pass-through flag is preserved for a non-system app.
 */
HWTEST_F(NapiCommonWantTest, WrapWantParams_NonSystemApp_KeepsPassThroughFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    napi_value jsParams = WrapWantParams(env, want.GetParams());
    ASSERT_NE(jsParams, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsParams,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: WrapWantParams_SystemApp_KeepsPassThroughFlag_0100
 * @tc.desc: WrapWantParams is invoked directly (bypassing WrapWant); the
 *          pass-through flag must be preserved for a system app.
 */
HWTEST_F(NapiCommonWantTest, WrapWantParams_SystemApp_KeepsPassThroughFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();

    uint64_t systemAppMask = (static_cast<uint64_t>(1) << 32);
    uint32_t tokenID = Security::AccessToken::DEFAULT_TOKEN_VERSION;
    Security::AccessToken::AccessTokenIDInner *idInner =
        reinterpret_cast<Security::AccessToken::AccessTokenIDInner *>(&tokenID);
    idInner->type = Security::AccessToken::TOKEN_HAP;
    uint64_t fullTokenId = systemAppMask | tokenID;
    SetSelfTokenID(fullTokenId);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    AAFwk::Want want;
    want.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, true);
    napi_value jsParams = WrapWantParams(env, want.GetParams());
    ASSERT_NE(jsParams, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsParams,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: WrapWantParams_NestedKeepsPassThroughFlag_0100
 * @tc.desc: The pass-through flag is preserved at every layer of the want
 *          parameters, including a nested WantParams.
 */
HWTEST_F(NapiCommonWantTest, WrapWantParams_NestedKeepsPassThroughFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    AAFwk::WantParams nested;
    nested.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, AAFwk::Boolean::Box(true));

    AAFwk::WantParams wantParams;
    wantParams.SetParam(AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING, AAFwk::Boolean::Box(true));
    wantParams.SetParam("nestedKey", AAFwk::WantParamWrapper::Box(nested));

    napi_value jsParams = WrapWantParams(env, wantParams);
    ASSERT_NE(jsParams, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsParams,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    napi_value jsNested = GetPropertyValueByPropertyName(env, jsParams, "nestedKey", napi_object);
    ASSERT_NE(jsNested, nullptr);
    EXPECT_TRUE(IsExistsByPropertyName(env, jsNested,
        AAFwk::Want::PARAM_SET_URI_WITH_ORIGIN_STRING.c_str()));

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

bool InitIpcRemoteObject(napi_env env)
{
    napi_value exports = nullptr;
    if (napi_create_object(env, &exports) != napi_ok) {
        return false;
    }
    return NAPIRemoteObjectExport(env, exports) != nullptr;
}

napi_value CreateJsWantWithRemoteObject(napi_env env, const std::string &key)
{
    if (!InitIpcRemoteObject(env)) {
        return nullptr;
    }
    AAFwk::Want want;
    want.SetElementName("", "com.example.napi", "MainAbility", "");
    sptr<IRemoteObject> remoteObject = sptr<MockRemoteObject>::MakeSptr();
    want.SetParam(key, remoteObject);
    return WrapWant(env, want);
}

/**
 * @tc.name: UnwrapWant_RemoteObjectDroppedByDefault_0100
 * @tc.desc: Non-system app drops remote object when the default unwrap flags are used.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_RemoteObjectDroppedByDefault_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    const std::string key = "remoteObjectKey";
    napi_value jsWant = CreateJsWantWithRemoteObject(env, key);
    ASSERT_NE(jsWant, nullptr);

    AAFwk::Want want;
    EXPECT_TRUE(UnwrapWant(env, jsWant, want));
    EXPECT_EQ(want.GetRemoteObject(key).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: UnwrapWant_KeepRemoteObjectFlag_0100
 * @tc.desc: Non-system app keeps remote object when the remove flag bit is cleared.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_KeepRemoteObjectFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    const std::string key = "remoteObjectKey";
    napi_value jsWant = CreateJsWantWithRemoteObject(env, key);
    ASSERT_NE(jsWant, nullptr);

    AAFwk::Want want;
    EXPECT_TRUE(UnwrapWant(env, jsWant, want, WANT_UNWRAP_FLAG_NONE));
    EXPECT_NE(want.GetRemoteObject(key).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: UnwrapWant_RemoveRemoteObjectFlag_0100
 * @tc.desc: Non-system app drops remote object when the remove flag bit is set.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_RemoveRemoteObjectFlag_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    const std::string key = "remoteObjectKey";
    napi_value jsWant = CreateJsWantWithRemoteObject(env, key);
    ASSERT_NE(jsWant, nullptr);

    AAFwk::Want want;
    EXPECT_TRUE(UnwrapWant(env, jsWant, want, WANT_UNWRAP_FLAG_REMOVE_REMOTE_OBJECT));
    EXPECT_EQ(want.GetRemoteObject(key).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: UnwrapWant_SystemAppKeepsRemoteObject_0100
 * @tc.desc: System app keeps remote object regardless of the remove flag bit.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_SystemAppKeepsRemoteObject_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    uint64_t systemAppMask = (static_cast<uint64_t>(1) << 32);
    uint32_t tokenID = Security::AccessToken::DEFAULT_TOKEN_VERSION;
    Security::AccessToken::AccessTokenIDInner *idInner =
        reinterpret_cast<Security::AccessToken::AccessTokenIDInner *>(&tokenID);
    idInner->type = Security::AccessToken::TOKEN_HAP;
    SetSelfTokenID(systemAppMask | tokenID);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    const std::string key = "remoteObjectKey";
    napi_value jsWant = CreateJsWantWithRemoteObject(env, key);
    ASSERT_NE(jsWant, nullptr);

    AAFwk::Want wantByDefault;
    EXPECT_TRUE(UnwrapWant(env, jsWant, wantByDefault));
    EXPECT_NE(wantByDefault.GetRemoteObject(key).GetRefPtr(), nullptr);

    AAFwk::Want wantByRemoveFlag;
    EXPECT_TRUE(UnwrapWant(env, jsWant, wantByRemoveFlag, WANT_UNWRAP_FLAG_REMOVE_REMOTE_OBJECT));
    EXPECT_NE(wantByRemoveFlag.GetRemoteObject(key).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

/**
 * @tc.name: UnwrapWantParams_PublicKeepsDefaultRemove_0100
 * @tc.desc: Public UnwrapWantParams compatibility shell still drops remote object for non-system app.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWantParams_PublicKeepsDefaultRemove_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);

    const std::string key = "remoteObjectKey";
    AAFwk::Want source;
    source.SetParam(key, sptr<IRemoteObject>(sptr<MockRemoteObject>::MakeSptr()));
    ASSERT_TRUE(InitIpcRemoteObject(env));
    napi_value jsParams = WrapWantParams(env, source.GetParams());
    ASSERT_NE(jsParams, nullptr);

    AAFwk::WantParams wantParams;
    EXPECT_TRUE(UnwrapWantParams(env, jsParams, wantParams));
    EXPECT_EQ(wantParams.GetParam(key).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}

AAFwk::WantParams CreateRemoteObjectWantParams(const std::string &key, const sptr<IRemoteObject> &remoteObject)
{
    AAFwk::WantParams remoteObjectWrapper;
    remoteObjectWrapper.SetParam(AAFwk::TYPE_PROPERTY, AAFwk::String::Box(AAFwk::REMOTE_OBJECT));
    remoteObjectWrapper.SetParam(AAFwk::VALUE_PROPERTY, AAFwk::RemoteObjectWrap::Box(remoteObject));

    AAFwk::WantParams wantParams;
    wantParams.SetParam(key, AAFwk::WantParamWrapper::Box(remoteObjectWrapper));
    return wantParams;
}

sptr<IRemoteObject> GetRemoteObjectFromWantParams(const AAFwk::WantParams &wantParams, const std::string &key)
{
    AAFwk::Want want;
    want.SetParams(wantParams);
    return want.GetRemoteObject(key);
}

sptr<IRemoteObject> GetFirstArrayElementRemoteObject(const AAFwk::WantParams &wantParams,
    const std::string &arrayKey, const std::string &remoteObjectKey)
{
    AAFwk::IArray *array = AAFwk::IArray::Query(wantParams.GetParam(arrayKey));
    if (array == nullptr) {
        return nullptr;
    }
    long size = 0;
    if (array->GetLength(size) != ERR_OK || size <= 0) {
        return nullptr;
    }
    sptr<AAFwk::IInterface> element = nullptr;
    if (array->Get(0, element) != ERR_OK) {
        return nullptr;
    }
    AAFwk::IWantParams *elementWantParams = AAFwk::IWantParams::Query(element);
    if (elementWantParams == nullptr) {
        return nullptr;
    }
    return GetRemoteObjectFromWantParams(AAFwk::WantParamWrapper::Unbox(elementWantParams), remoteObjectKey);
}

/**
 * @tc.name: UnwrapWant_NestedRemoteObjectFlagPropagation_0100
 * @tc.desc: The unwrap flag is propagated into nested WantParams and WantParams arrays. For a non-system app
 *           the nested remote object is dropped by default and kept with WANT_UNWRAP_FLAG_NONE, while a
 *           system app always keeps it.
 */
HWTEST_F(NapiCommonWantTest, UnwrapWant_NestedRemoteObjectFlagPropagation_0100, Function | MediumTest | Level1)
{
    uint64_t originalToken = GetSelfTokenID();
    SetSelfTokenID(0);

    AbilityRuntime::Runtime::Options options;
    std::shared_ptr<JsEnv::JsEnvironment> jsEnv = nullptr;
    AbilityRuntime::JsRuntimeLite::GetInstance().CreateJsEnv(options, jsEnv);
    ASSERT_NE(jsEnv, nullptr);
    napi_env env = reinterpret_cast<napi_env>(jsEnv->GetNativeEngine());
    ASSERT_NE(env, nullptr);
    ASSERT_TRUE(InitIpcRemoteObject(env));

    const std::string remoteObjectKey = "remoteObjectKey";
    const std::string nestedKey = "nestedKey";
    const std::string arrayKey = "arrayKey";
    AAFwk::WantParams remoteObjectParams =
        CreateRemoteObjectWantParams(remoteObjectKey, sptr<MockRemoteObject>::MakeSptr());

    AAFwk::WantParams sourceParams;
    sourceParams.SetParam(nestedKey, AAFwk::WantParamWrapper::Box(remoteObjectParams));
    sptr<AAFwk::IArray> paramsArray = new (std::nothrow) AAFwk::Array(1, AAFwk::g_IID_IWantParams);
    ASSERT_NE(paramsArray, nullptr);
    ASSERT_EQ(paramsArray->Set(0, AAFwk::WantParamWrapper::Box(remoteObjectParams)), ERR_OK);
    sourceParams.SetParam(arrayKey, paramsArray);

    AAFwk::Want sourceWant;
    sourceWant.SetElementName("", "com.example.napi", "MainAbility", "");
    sourceWant.SetParams(sourceParams);
    napi_value jsWant = WrapWant(env, sourceWant);
    ASSERT_NE(jsWant, nullptr);

    AAFwk::Want droppedWant;
    ASSERT_TRUE(UnwrapWant(env, jsWant, droppedWant));
    EXPECT_EQ(GetRemoteObjectFromWantParams(
        droppedWant.GetParams().GetWantParams(nestedKey), remoteObjectKey).GetRefPtr(), nullptr);
    EXPECT_EQ(GetFirstArrayElementRemoteObject(
        droppedWant.GetParams(), arrayKey, remoteObjectKey).GetRefPtr(), nullptr);

    AAFwk::Want keptWant;
    ASSERT_TRUE(UnwrapWant(env, jsWant, keptWant, WANT_UNWRAP_FLAG_NONE));
    EXPECT_NE(GetRemoteObjectFromWantParams(
        keptWant.GetParams().GetWantParams(nestedKey), remoteObjectKey).GetRefPtr(), nullptr);
    EXPECT_NE(GetFirstArrayElementRemoteObject(
        keptWant.GetParams(), arrayKey, remoteObjectKey).GetRefPtr(), nullptr);

    uint64_t systemAppMask = (static_cast<uint64_t>(1) << 32);
    uint32_t tokenID = Security::AccessToken::DEFAULT_TOKEN_VERSION;
    Security::AccessToken::AccessTokenIDInner *idInner =
        reinterpret_cast<Security::AccessToken::AccessTokenIDInner *>(&tokenID);
    idInner->type = Security::AccessToken::TOKEN_HAP;
    SetSelfTokenID(systemAppMask | tokenID);

    AAFwk::Want systemAppWant;
    ASSERT_TRUE(UnwrapWant(env, jsWant, systemAppWant));
    EXPECT_NE(GetRemoteObjectFromWantParams(
        systemAppWant.GetParams().GetWantParams(nestedKey), remoteObjectKey).GetRefPtr(), nullptr);
    EXPECT_NE(GetFirstArrayElementRemoteObject(
        systemAppWant.GetParams(), arrayKey, remoteObjectKey).GetRefPtr(), nullptr);

    AbilityRuntime::JsRuntimeLite::GetInstance().RemoveJsEnv(env);
    SetSelfTokenID(originalToken);
}
} // namespace AppExecFwk
} // namespace OHOS
