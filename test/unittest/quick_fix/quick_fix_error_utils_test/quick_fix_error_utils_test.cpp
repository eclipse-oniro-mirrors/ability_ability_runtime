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

#include <gtest/gtest.h>

#include <climits>
#include <string>
#include <utility>
#include <vector>

#include "quick_fix_error_utils.h"
#include "hilog_tag_wrapper.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AAFwk {
class QuickFixErrorUtilsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void QuickFixErrorUtilsTest::SetUpTestCase(void)
{}

void QuickFixErrorUtilsTest::TearDownTestCase(void)
{}

void QuickFixErrorUtilsTest::SetUp()
{}

void QuickFixErrorUtilsTest::TearDown()
{}

/**
 * @tc.name: GetErrorCode_0100
 * @tc.desc: basic function test.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorCode_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    int32_t errCode;

    // external error code
    errCode = QuickFixErrorUtil::GetErrorCode(ERR_QUICKFIX_PERMISSION_DENIED);
    EXPECT_EQ(errCode, ERR_QUICKFIX_PERMISSION_DENIED);

    // internal error code
    errCode = QuickFixErrorUtil::GetErrorCode(QUICK_FIX_COPY_FILES_FAILED);
    EXPECT_EQ(errCode, ERR_QUICKFIX_HQF_INVALID);

    // unknown error code
    errCode = QuickFixErrorUtil::GetErrorCode(1000); // 1000 is not a defined error code in quick fix
    EXPECT_EQ(errCode, ERR_QUICKFIX_INTERNAL_ERROR);

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetErrorMessage_0100
 * @tc.desc: basic function test.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorMessage_0100, TestSize.Level1)
{
    TAG_LOGI(AAFwkTag::TEST, "%{public}s start.", __func__);
    std::string errMsg;

    // external error code
    errMsg = QuickFixErrorUtil::GetErrorMessage(ERR_QUICKFIX_PARAM_INVALID);
    EXPECT_EQ(errMsg, "Invalid input parameter.");

    // internal error code
    errMsg = QuickFixErrorUtil::GetErrorMessage(QUICK_FIX_WRITE_PARCEL_FAILED);
    EXPECT_EQ(errMsg, "Internal error. Write parcel failed.");

    // unknown error code
    errMsg = QuickFixErrorUtil::GetErrorMessage(1000); // 1000 is not a defined error code in quick fix
    EXPECT_EQ(errMsg, "Internal error.");

    TAG_LOGI(AAFwkTag::TEST, "%{public}s end.", __func__);
}

/**
 * @tc.name: GetErrorCode_0200
 * @tc.desc: all internal error codes are mapped to the expected external error codes.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorCode_0200, TestSize.Level1)
{
    const std::vector<std::pair<int32_t, int32_t>> cases = {
        { QUICK_FIX_OK, ERR_OK },
        { QUICK_FIX_WRITE_PARCEL_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_READ_PARCEL_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_SEND_REQUEST_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_COPY_FILES_FAILED, ERR_QUICKFIX_HQF_INVALID },
        { QUICK_FIX_INVALID_PARAM, ERR_QUICKFIX_PARAM_INVALID },
        { QUICK_FIX_CONNECT_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_VERIFY_PERMISSION_FAILED, ERR_QUICKFIX_PERMISSION_DENIED },
        { QUICK_FIX_GET_BUNDLE_INFO_FAILED, ERR_QUICKFIX_BUNDLE_NAME_INVALID },
        { QUICK_FIX_DEPLOY_FAILED, ERR_QUICKFIX_HQF_DEPLOY_FAILED },
        { QUICK_FIX_SWICH_FAILED, ERR_QUICKFIX_HQF_SWITCH_FAILED },
        { QUICK_FIX_DELETE_FAILED, ERR_QUICKFIX_HQF_DELETE_FAILED },
        { QUICK_FIX_NOTIFY_LOAD_PATCH_FAILED, ERR_QUICKFIX_LOAD_PATCH_FAILED },
        { QUICK_FIX_NOTIFY_RELOAD_PAGE_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_REGISTER_OBSERVER_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_APPMGR_INVALID, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_BUNDLEMGR_INVALID, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_SET_INFO_FAILED, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_PROCESS_TIMEOUT, ERR_QUICKFIX_INTERNAL_ERROR },
        { QUICK_FIX_NOTIFY_UNLOAD_PATCH_FAILED, ERR_QUICKFIX_UNLOAD_PATCH_FAILED },
        { QUICK_FIX_NOT_SYSTEM_APP, ERR_QUICKFIX_NOT_SYSTEM_APP },
        { QUICK_FIX_DEPLOYING_TASK, ERR_QUICKFIX_DEPLOYING_TASK },
    };
    for (const auto &[internalCode, expectedCode] : cases) {
        SCOPED_TRACE(testing::Message() << "internalCode=" << internalCode);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorCode(internalCode), expectedCode);
    }
}

/**
 * @tc.name: GetErrorCode_0300
 * @tc.desc: external error codes are returned unchanged.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorCode_0300, TestSize.Level1)
{
    const std::vector<int32_t> externalCodes = {
        ERR_OK,
        ERR_QUICKFIX_PERMISSION_DENIED,
        ERR_QUICKFIX_NOT_SYSTEM_APP,
        ERR_QUICKFIX_PARAM_INVALID,
        ERR_QUICKFIX_BUNDLE_NAME_INVALID,
        ERR_QUICKFIX_HQF_INVALID,
        ERR_QUICKFIX_HQF_DEPLOY_FAILED,
        ERR_QUICKFIX_HQF_SWITCH_FAILED,
        ERR_QUICKFIX_HQF_DELETE_FAILED,
        ERR_QUICKFIX_LOAD_PATCH_FAILED,
        ERR_QUICKFIX_UNLOAD_PATCH_FAILED,
        ERR_QUICKFIX_INTERNAL_ERROR,
        ERR_QUICKFIX_DEPLOYING_TASK,
    };
    for (int32_t code : externalCodes) {
        SCOPED_TRACE(testing::Message() << "externalCode=" << code);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorCode(code), code);
    }
}

/**
 * @tc.name: GetErrorCode_0400
 * @tc.desc: undefined error codes fall back to internal error.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorCode_0400, TestSize.Level1)
{
    const std::vector<int32_t> unknownCodes = { -1, 22, 1000, INT32_MAX, INT32_MIN };
    for (int32_t code : unknownCodes) {
        SCOPED_TRACE(testing::Message() << "unknownCode=" << code);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorCode(code), ERR_QUICKFIX_INTERNAL_ERROR);
    }
}

/**
 * @tc.name: GetErrorMessage_0200
 * @tc.desc: external error codes return their public error messages.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorMessage_0200, TestSize.Level1)
{
    const std::vector<std::pair<int32_t, std::string>> cases = {
        { ERR_OK, "Success." },
        { ERR_QUICKFIX_PERMISSION_DENIED,
            "The application does not have permission to call the interface." },
        { ERR_QUICKFIX_NOT_SYSTEM_APP,
            "The application is not system-app, can not use system-api." },
        { ERR_QUICKFIX_PARAM_INVALID, "Invalid input parameter." },
        { ERR_QUICKFIX_BUNDLE_NAME_INVALID,
            "The bundle does not exist or no patch has been applied." },
        { ERR_QUICKFIX_HQF_INVALID,
            "The specified hqf is invalid. Hqf may not exist or inaccessible." },
        { ERR_QUICKFIX_HQF_DEPLOY_FAILED, "Deploy hqf failed." },
        { ERR_QUICKFIX_HQF_SWITCH_FAILED, "Switch hqf failed." },
        { ERR_QUICKFIX_HQF_DELETE_FAILED, "Failed to remove the patch package." },
        { ERR_QUICKFIX_LOAD_PATCH_FAILED, "Load patch failed." },
        { ERR_QUICKFIX_UNLOAD_PATCH_FAILED, "Unload patch failed." },
        { ERR_QUICKFIX_INTERNAL_ERROR, "Internal error." },
        { ERR_QUICKFIX_DEPLOYING_TASK, "The application has an ongoing quick fix task." },
    };
    for (const auto &[code, expectedMessage] : cases) {
        SCOPED_TRACE(testing::Message() << "externalCode=" << code);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorMessage(code), expectedMessage);
    }
}

/**
 * @tc.name: GetErrorMessage_0300
 * @tc.desc: internal error codes return the mapped external message and optional internal detail.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorMessage_0300, TestSize.Level1)
{
    const std::vector<std::pair<int32_t, std::string>> cases = {
        { QUICK_FIX_OK, "Success." },
        { QUICK_FIX_WRITE_PARCEL_FAILED, "Internal error. Write parcel failed." },
        { QUICK_FIX_READ_PARCEL_FAILED, "Internal error. Read parcel failed." },
        { QUICK_FIX_SEND_REQUEST_FAILED, "Internal error. Send request failed." },
        { QUICK_FIX_COPY_FILES_FAILED,
            "The specified hqf is invalid. Hqf may not exist or inaccessible." },
        { QUICK_FIX_INVALID_PARAM, "Invalid input parameter." },
        { QUICK_FIX_CONNECT_FAILED, "Internal error. Connect failed." },
        { QUICK_FIX_VERIFY_PERMISSION_FAILED,
            "The application does not have permission to call the interface." },
        { QUICK_FIX_GET_BUNDLE_INFO_FAILED,
            "The bundle does not exist or no patch has been applied." },
        { QUICK_FIX_DEPLOY_FAILED, "Deploy hqf failed." },
        { QUICK_FIX_SWICH_FAILED, "Switch hqf failed." },
        { QUICK_FIX_DELETE_FAILED, "Failed to remove the patch package." },
        { QUICK_FIX_NOTIFY_LOAD_PATCH_FAILED, "Load patch failed." },
        { QUICK_FIX_NOTIFY_RELOAD_PAGE_FAILED, "Internal error. Reload page failed." },
        { QUICK_FIX_REGISTER_OBSERVER_FAILED, "Internal error. Register observer failed." },
        { QUICK_FIX_APPMGR_INVALID, "Internal error. AppMgr invalid." },
        { QUICK_FIX_BUNDLEMGR_INVALID, "Internal error. BundleMgr invalid." },
        { QUICK_FIX_SET_INFO_FAILED, "Internal error. Set quickfix info failed." },
        { QUICK_FIX_PROCESS_TIMEOUT, "Internal error. Process timeout." },
        { QUICK_FIX_NOTIFY_UNLOAD_PATCH_FAILED, "Unload patch failed." },
        { QUICK_FIX_NOT_SYSTEM_APP,
            "The application is not system-app, can not use system-api." },
        { QUICK_FIX_DEPLOYING_TASK, "The application has an ongoing quick fix task." },
    };
    for (const auto &[internalCode, expectedMessage] : cases) {
        SCOPED_TRACE(testing::Message() << "internalCode=" << internalCode);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorMessage(internalCode), expectedMessage);
    }
}

/**
 * @tc.name: GetErrorMessage_0400
 * @tc.desc: undefined error codes return only the generic internal error message.
 * @tc.type: FUNC
 * @tc.require: issueI5OD2E
 */
HWTEST_F(QuickFixErrorUtilsTest, GetErrorMessage_0400, TestSize.Level1)
{
    const std::vector<int32_t> unknownCodes = { -1, 22, 1000, INT32_MAX, INT32_MIN };
    for (int32_t code : unknownCodes) {
        SCOPED_TRACE(testing::Message() << "unknownCode=" << code);
        EXPECT_EQ(QuickFixErrorUtil::GetErrorMessage(code), "Internal error.");
    }
}
} // namespace AAFwk
} // namespace OHOS