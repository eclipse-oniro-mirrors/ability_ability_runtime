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

#include "mock_flag.h"

#include "common_event_support.h"

namespace {
constexpr int32_t DEFAULT_ACTIVE_ACCOUNT_ID = 100;
}

void MockFlag::Reset()
{
    singletonNull = false;
    getBundleInfosRet = true;
    bundleInfos.clear();
    getBundleInfoRet = true;
    bundleInfo = OHOS::AppExecFwk::BundleInfo();
    versionRecords.clear();
    insertOrUpdateRet = 0;
    currentActiveAccountId = DEFAULT_ACTIVE_ACCOUNT_ID;
}

bool MockFlag::singletonNull = false;
bool MockFlag::getBundleInfosRet = true;
std::vector<OHOS::AppExecFwk::BundleInfo> MockFlag::bundleInfos;
bool MockFlag::getBundleInfoRet = true;
OHOS::AppExecFwk::BundleInfo MockFlag::bundleInfo;
std::map<std::string, uint32_t> MockFlag::versionRecords;
int32_t MockFlag::insertOrUpdateRet = 0;
int32_t MockFlag::currentActiveAccountId = DEFAULT_ACTIVE_ACCOUNT_ID;

const std::string OHOS::EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED = "usual.event.USER_SWITCHED";
const std::string OHOS::EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_SCAN_FINISHED =
    "usual.event.BUNDLE_SCAN_FINISHED";
const std::string OHOS::EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED = "usual.event.PACKAGE_ADDED";
const std::string OHOS::EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED = "usual.event.PACKAGE_REMOVED";
const std::string OHOS::EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED = "usual.event.PACKAGE_CHANGED";
