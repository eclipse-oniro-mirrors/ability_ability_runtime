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

#include "utils/broker_update_want_utils.h"

#include "dll_wrapper.h"
#include "errors.h"
#include "hilog_tag_wrapper.h"
#include "permission_verification.h"

namespace OHOS {
namespace AAFwk {
namespace {
// Broker adapter: still libams_broker_ext.z.so (the same so FilePermissionManager loads),
// exporting the dedicated symbol UpdatePendingWant. The so owns the specific uri rules,
// updates the want to the in-lake display component itself and returns 0 on hit, non-0 on
// miss. dlopen refcounts the shared handle, so the two wrappers resolve their own symbols
// from the same so without conflict.
constexpr const char* BROKER_WANT_ADAPTER_SO = "libams_broker_ext.z.so";
constexpr const char* BROKER_WANT_ADAPTER_FUNC = "UpdatePendingWant";

using BrokerUpdatePendingWantFunc = int32_t (*)(Want &want);

DllWrapper<BrokerUpdatePendingWantFunc>& GetBrokerDllWrapper()
{
    static DllWrapper<BrokerUpdatePendingWantFunc> dll(AAFwkTag::ABILITYMGR);
    return dll;
}
}  // namespace

void BrokerUpdateWantUtils::ProcessBrokerPendingWant(Want &want, int32_t requestCode, bool isFromOpenLink)
{
    // Only startAbilityForResult requests are processed (openLink-originated starts are excluded
    // via isFromOpenLink)
    if (requestCode <= 0 || !want.GetBoolParam(Want::PARAM_RESV_FOR_RESULT, false) || isFromOpenLink) {
        return;
    }
    // OpenAtomicService-with-result also carries a positive requestCode and stamps
    // PARAM_RESV_FOR_RESULT; it is the only JUMP screen mode writer, so exclude it here.
    if (want.GetIntParam(SCREEN_MODE_KEY, ScreenMode::IDLE_SCREEN_MODE)  == ScreenMode::JUMP_SCREEN_MODE) {
        return;
    }
    // Only third-party callers remove RemoteObject params; trusted callers (SA / shell / system app) do not.
    bool isThirdPartyCaller = !PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI();

    auto& dll = GetBrokerDllWrapper();
    (void)dll.InitDlSymbol(BROKER_WANT_ADAPTER_SO, BROKER_WANT_ADAPTER_FUNC);
    BrokerUpdatePendingWantFunc updateFunc = dll.GetFunc();
    if (updateFunc == nullptr) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "broker adapter unavailable, strip pending want params");
        if (isThirdPartyCaller) {
            RemoveRemoteObjectParams(want);
        }
        return;
    }
    // Hit (ret 0): the so has updated the want to the display component, keep the params.
    // Miss (non-0): strip them for third-party callers, fail-closed.
    int32_t ret = updateFunc(want);
    if (ret != ERR_OK) {
        TAG_LOGW(AAFwkTag::ABILITYMGR,
            "pending want not hit in-lake component, ret: %{public}d", ret);
        if (isThirdPartyCaller) {
            TAG_LOGD(AAFwkTag::ABILITYMGR, "isThirdPartyCaller, remove remote object params");
            RemoveRemoteObjectParams(want);
        }
        return;
    }
    TAG_LOGI(AAFwkTag::ABILITYMGR, "pending want hit in-lake component, bundle: %{public}s, "
        "keep remote object params", want.GetElement().GetBundleName().c_str());
}

void BrokerUpdateWantUtils::RemoveRemoteObjectParams(Want &want)
{
    auto keys = want.GetParams().KeySet();
    for (const auto &key : keys) {
        if (want.GetRemoteObject(key) != nullptr) {
            TAG_LOGI(AAFwkTag::ABILITYMGR, "remove remote object param: %{public}s", key.c_str());
            want.RemoveParam(key);
        }
    }
}
}  // namespace AAFwk
}  // namespace OHOS
