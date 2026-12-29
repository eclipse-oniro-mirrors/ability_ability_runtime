/*
 * Copyright (c) 2022-2024 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_DLP_UTILS_H
#define OHOS_ABILITY_RUNTIME_DLP_UTILS_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include "ability_record.h"
#include "bundle_mgr_helper.h"
#ifdef WITH_DLP
#include "dlp_permission_kit.h"
#ifdef WITH_DLP_ASYNC
#include "dlp_sandbox_auth_callback_stub.h"
#endif // WITH_DLP_ASYNC
#endif // WITH_DLP
#include "global_constant.h"
#include "hilog_tag_wrapper.h"
#include "hitrace_meter.h"
#include "in_process_call_wrapper.h"
#include "iremote_object.h"
#include "permission_verification.h"
#include "server_constant.h"
#include "want.h"

namespace OHOS {
namespace AAFwk {
namespace DlpUtils {
#ifdef WITH_DLP
using Dlp = Security::DlpPermission::DlpPermissionKit;
#ifdef WITH_DLP_ASYNC
// Unique per-request id: result routing relies on the session object identity,
// but a unique id avoids any peer-side dedup/accounting collisions when
// concurrent requests are in flight.
inline int32_t GenerateDlpRequestId()
{
    static std::atomic<int32_t> nextRequestId = 0;
    return nextRequestId.fetch_add(1, std::memory_order_relaxed);
}
// Bounded async authorization wait in milliseconds (5s by design).
constexpr int32_t kDlpAuthTimeoutMs = 5000;

// One in-flight async authorization request: the session object is the callback,
// bounded wait + idempotent late-result drop. Timeout/failure/death settle
// fail-closed (false), matching today's synchronous failure semantics.
class DlpAuthSession : public Security::DlpPermission::DlpSandboxAuthCallbackStub {
public:
    DlpAuthSession() = default;
    ~DlpAuthSession() override = default;

    void OnAuthResult(int32_t requestId, Security::DlpPermission::SandBoxExternalAuthorType authType,
        int32_t resultCode) override
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (isFinished_) {
                // late result dropped: the request already settled
                return;
            }
            authType_ = static_cast<int32_t>(authType);
            resultCode_ = resultCode;
            isFinished_ = true;
        }
        cv_.notify_all();
    }

    // Returns true when an authorization result arrived within the bound and the
    // result allows the start.
    bool WaitForAllow(int32_t timeoutMs)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!isFinished_) {
            // Capture the flag by reference instead of this: the predicate only
            // needs the flag, and this keeps the lambda free of object captures.
            bool &finished = isFinished_;
            cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&finished]() { return finished; });
        }
        if (!isFinished_) {
            TAG_LOGE(AAFwkTag::ABILITYMGR,
                "GetSandboxExternalAuthorizationAsync timeout after %{public}dms", timeoutMs);
            // Settle on timeout so late results are consistently dropped.
            isFinished_ = true;
            return false;
        }
        if (resultCode_ != ERR_OK) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "auth failed, resultCode:%{public}d", resultCode_);
            return false;
        }
        if (authType_ != static_cast<int32_t>(
            Security::DlpPermission::SandBoxExternalAuthorType::ALLOW_START_ABILITY)) {
            TAG_LOGE(AAFwkTag::ABILITYMGR, "auth denied, authType:%{public}d", authType_);
            return false;
        }
        return true;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    int32_t authType_ = 0;
    int32_t resultCode_ = -1;
    bool isFinished_ = false;
};

[[maybe_unused]]static bool QuerySandboxExternalAuthorizationAsync(int32_t uid, const Want &want)
{
    auto session = sptr<DlpAuthSession>::MakeSptr();
    if (session == nullptr) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "create dlp auth session failed");
        return false;
    }
    int32_t result = Dlp::GetSandboxExternalAuthorizationAsync(uid, want, GenerateDlpRequestId(), session);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "GetSandboxExternalAuthorizationAsync failed %{public}d", result);
        return false;
    }
    return session->WaitForAllow(kDlpAuthTimeoutMs);
}
#endif // WITH_DLP_ASYNC
#endif // WITH_DLP

[[maybe_unused]]static bool DlpAccessOtherAppsCheck(const sptr<IRemoteObject> &callerToken, const Want &want)
{
#ifdef WITH_DLP
    auto isSaCall = AAFwk::PermissionVerification::GetInstance()->IsSACall();
    if (isSaCall) {
        return true;
    }
    if (callerToken == nullptr) {
        return true;
    }
    auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
    if (abilityRecord == nullptr) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "caller null");
        return true;
    }
    int32_t appIndex = abilityRecord->GetAppIndex();
    if (appIndex == 0 || appIndex == AbilityRuntime::GlobalConstant::PC_TABLET_INDEX ||
        AbilityRuntime::GlobalConstant::IsAppCloneIndex(appIndex) ||
        AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(appIndex)) {
        return true;
    }
    if (abilityRecord->GetApplicationInfo().bundleName == want.GetBundle()) {
        return true;
    }
    int32_t uid = abilityRecord->GetApplicationInfo().uid;
#ifdef WITH_DLP_ASYNC
    return QuerySandboxExternalAuthorizationAsync(uid, want);
#else
    Security::DlpPermission::SandBoxExternalAuthorType authResult;
    int result = Dlp::GetSandboxExternalAuthorization(uid, want, authResult);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "GetSandboxExternalAuthorization failed %{public}d", result);
        return false;
    }
    if (authResult != Security::DlpPermission::SandBoxExternalAuthorType::ALLOW_START_ABILITY) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "Auth failed, not allow start %{public}d", uid);
        return false;
    }
#endif // WITH_DLP_ASYNC
#endif // WITH_DLP
    return true;
}

[[maybe_unused]]static bool OtherAppsAccessDlpCheck(const sptr<IRemoteObject> &callerToken, const Want &want)
{
#ifdef WITH_DLP
    int32_t dlpIndex = want.GetIntParam(AbilityRuntime::ServerConstant::DLP_INDEX, 0);
    if ((dlpIndex != 0 && dlpIndex != AbilityRuntime::GlobalConstant::PC_TABLET_INDEX) &&
        (AbilityRuntime::GlobalConstant::IsAppCloneIndex(dlpIndex) ||
         AbilityRuntime::GlobalConstant::IsSandboxCloneIndex(dlpIndex))) {
        return false;
    }

    if (callerToken != nullptr) {
        auto abilityRecord = Token::GetAbilityRecordByToken(callerToken);
        if (abilityRecord != nullptr &&
            AbilityRuntime::GlobalConstant::IsDlpIndex(abilityRecord->GetAppIndex())) {
            return true;
        }
    }

    return PermissionVerification::GetInstance()->VerifyDlpPermission(const_cast<Want &>(want));
#else
    return true;
#endif // WITH_DLP
}


[[maybe_unused]]static bool SandboxAuthCheck(const AbilityRecord &callerRecord, const Want &want)
{
#ifdef WITH_DLP
    int32_t uid = callerRecord.GetApplicationInfo().uid;
#ifdef WITH_DLP_ASYNC
    return QuerySandboxExternalAuthorizationAsync(uid, want);
#else
    Security::DlpPermission::SandBoxExternalAuthorType authResult;
    int result = Dlp::GetSandboxExternalAuthorization(uid, want, authResult);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "GetSandboxExternalAuthorization failed %{public}d", result);
        return false;
    }
    if (authResult != Security::DlpPermission::SandBoxExternalAuthorType::ALLOW_START_ABILITY) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "Auth failed, not allow start %{public}d", uid);
        return false;
    }
#endif // WITH_DLP_ASYNC
#endif // WITH_DLP
    return true;
}

static bool CheckCallerIsDlpManager(const std::shared_ptr<AppExecFwk::BundleMgrHelper> &bundleManager)
{
    if (!bundleManager) {
        return false;
    }

    std::string bundleName;
    auto callerUid = IPCSkeleton::GetCallingUid();
    if (IN_PROCESS_CALL(bundleManager->GetNameForUid(callerUid, bundleName)) != ERR_OK) {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "Get Bundle Name failed");
        return false;
    }
    if (bundleName != "com.ohos.dlpmanager") {
        TAG_LOGW(AAFwkTag::ABILITYMGR, "Wrong Caller");
        return false;
    }
    return true;
}

static bool AccessCheck(const sptr<IRemoteObject> &callerToken, const Want &want)
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "CHECK_DLP");
    return DlpAccessOtherAppsCheck(callerToken, want) && OtherAppsAccessDlpCheck(callerToken, want);
}
}  // namespace DlpUtils
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_DLP_UTILS_H
