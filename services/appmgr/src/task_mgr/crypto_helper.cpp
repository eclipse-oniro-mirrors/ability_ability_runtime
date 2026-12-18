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

#include "task_mgr/crypto_helper.h"

#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <vector>

#include "ability_manager_errors.h"
#include "el5_filekey_manager_error.h"
#include "el5_filekey_manager_kit.h"
#include "el5_filekey_user_access_receiver.h"
#include "hilog_tag_wrapper.h"
#include "if_system_ability_manager.h"
#include "iservice_registry.h"
#include "istorage_manager.h"
#include "system_ability_definition.h"

namespace OHOS {
namespace AppExecFwk {
namespace {
// The el5 filekey manager takes and releases the user access lock asynchronously: the kit
// call returns once the request is accepted (caller and parameter validation are still
// synchronous), the real result is delivered on a binder callback thread, and the service
// retries a flaky callback delivery on its own (50/100/200ms, ~0.4s in total), so the
// result normally arrives within milliseconds. This bound is only the backstop for a lost
// result, and it runs in a binder thread of the critical foundation process, so it is
// sized to just cover the legitimate slow paths: the service-side retry tail (~0.4s) plus
// headroom for the el5 work and the IPC latency. Exceeding it is safe: the task start
// fails closed and the safety-net release is ordered behind the still-unknown acquire,
// because the el5 service runs its requests in arrival order.
constexpr int32_t EL5_USER_ACCESS_RESULT_WAIT_MS = 1000;

// Collects the asynchronous acquire result for the bounded in-call wait of AcquireUserAccess.
// The receiver form carries only the result code, so the user id is bound in for logging.
class AcquireResultWaiter : public OHOS::Security::AccessToken::El5FilekeyUserAccessResultReceiver {
public:
    explicit AcquireResultWaiter(int32_t userId) : userId_(userId), resultFuture_(resultPromise_.get_future()) {}
    ~AcquireResultWaiter() override = default;

    // Called exactly once per request by the sdk (also with EFM_ERR_REMOTE_CONNECTION
    // when the el5 service dies before the result is delivered); the guard only exists
    // as defense in depth against a double delivery.
    void OnResult(int32_t resultCode) override
    {
        TAG_LOGI(AAFwkTag::APPMGR, "el5 user access acquire result, userId: %{public}d, ret: %{public}d",
            userId_, resultCode);
        std::lock_guard<std::mutex> lock(resultMutex_);
        if (!resultDelivered_) {
            resultDelivered_ = true;
            resultPromise_.set_value(resultCode);
        }
    }

    /**
     * @brief Waits for the asynchronous acquire result within the bounded window.
     * @param resultCode Indicates the delivered result code when true is returned.
     * @return Returns true once the result is delivered; false means the bounded wait
     *         expired and the real lock state stays unknown (a late result is still
     *         accepted and logged, the waiter dies only after delivery).
     */
    bool WaitForResult(int32_t &resultCode)
    {
        if (resultFuture_.wait_for(std::chrono::milliseconds(EL5_USER_ACCESS_RESULT_WAIT_MS)) !=
            std::future_status::ready) {
            return false;
        }
        resultCode = resultFuture_.get();
        return true;
    }

private:
    int32_t userId_;
    std::mutex resultMutex_;
    std::promise<int32_t> resultPromise_;
    std::future<int32_t> resultFuture_;
    bool resultDelivered_ = false;
};

// Fire-and-forget release logger: no caller consumes the release outcome, so the
// asynchronous result only needs to reach the log (user id bound in for context).
class ReleaseResultLogger : public OHOS::Security::AccessToken::El5FilekeyUserAccessResultReceiver {
public:
    explicit ReleaseResultLogger(int32_t userId) : userId_(userId) {}
    ~ReleaseResultLogger() override = default;

    void OnResult(int32_t resultCode) override
    {
        if (resultCode != OHOS::Security::AccessToken::EFM_SUCCESS) {
            TAG_LOGE(AAFwkTag::APPMGR, "el5 user access release result failed, userId: %{public}d, ret: %{public}d",
                userId_, resultCode);
            return;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "el5 user access released, userId: %{public}d", userId_);
    }

private:
    int32_t userId_;
};
}  // namespace

CryptoHelper &CryptoHelper::GetInstance()
{
    static CryptoHelper instance;
    return instance;
}

sptr<StorageManager::IStorageManager> CryptoHelper::GetStorageManager()
{
    auto systemAbilityMgr = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityMgr == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null systemAbilityMgr");
        return nullptr;
    }
    return iface_cast<StorageManager::IStorageManager>(
        systemAbilityMgr->GetSystemAbility(STORAGE_MANAGER_MANAGER_ID));
}

int32_t CryptoHelper::DecryptUserKey(uint32_t userId, const std::vector<uint8_t> &token)
{
    auto mgr = GetStorageManager();
    if (mgr == nullptr) {
        TAG_LOGE(AAFwkTag::APPMGR, "null storageManager, userId: %{public}d", static_cast<int32_t>(userId));
        return AAFwk::INNER_ERR;
    }
    // token-only unlock: the secret stays empty by storage-side contract
    return mgr->DecryptEl5UserKey(userId, token, std::vector<uint8_t>());
}

int32_t CryptoHelper::AcquireUserAccess(int32_t userId)
{
    // The el5 interface holds the lock asynchronously: the kit call only accepts the request,
    // the real outcome arrives on the receiver. Wait for it here so the task is only created
    // when the lock is really held, exactly like the former synchronous interface (and the
    // acquire still strictly follows the successful DecryptUserKey above).
    std::shared_ptr<AcquireResultWaiter> waiter = std::make_shared<AcquireResultWaiter>(userId);
    int32_t ret = OHOS::Security::AccessToken::El5FilekeyManagerKit::AcquireUserAccessLock(userId, waiter);
    if (ret != OHOS::Security::AccessToken::EFM_SUCCESS) {
        TAG_LOGE(AAFwkTag::APPMGR, "request el5 user access failed, userId: %{public}d, ret: %{public}d",
            userId, ret);
        return ret;
    }
    int32_t resultCode = AAFwk::INNER_ERR;
    if (!waiter->WaitForResult(resultCode)) {
        // The request was accepted but the result was lost, so the lock state is unknown:
        // fail closed and send the safety-net release. An accepted release pairs with this
        // acquire (the el5 service processes its requests in arrival order), but the
        // safety net is only as good as its own acceptance: a rejected release never
        // reached the service, so a hold that actually acquired persists until the el5
        // service reclaims its state. That residual is deliberately not retried here — a
        // retry inside the kit re-attempts LoadSystemAbility and may stall this binder
        // thread of the critical process — it is surfaced by the error log below and left
        // to the el5 lifecycle. The mirror residual also stands: a lost result may hide
        // a business failure of the acquire, in which case the release is spurious.
        TAG_LOGE(AAFwkTag::APPMGR, "wait el5 user access result timeout, userId: %{public}d", userId);
        int32_t releaseRet = ReleaseUserAccess(userId);
        if (releaseRet != ERR_OK) {
            TAG_LOGE(AAFwkTag::APPMGR, "safety net release rejected, el5 user access may leak, "
                "userId: %{public}d, ret: %{public}d", userId, releaseRet);
        } else {
            TAG_LOGI(AAFwkTag::APPMGR, "safety net release requested, userId: %{public}d", userId);
        }
        return AAFwk::INNER_ERR;
    }
    if (resultCode != OHOS::Security::AccessToken::EFM_SUCCESS) {
        TAG_LOGE(AAFwkTag::APPMGR, "acquire el5 user access failed, userId: %{public}d, ret: %{public}d",
            userId, resultCode);
        return resultCode;
    }
    return ERR_OK;
}

int32_t CryptoHelper::ReleaseUserAccess(int32_t userId)
{
    // Fire-and-forget: the release outcome is never consumed by the task lifecycle, so the
    // finish path only waits for the request acceptance and the asynchronous result goes to
    // the log through ReleaseResultLogger (kept alive by the kit until the result delivery).
    std::shared_ptr<ReleaseResultLogger> logger = std::make_shared<ReleaseResultLogger>(userId);
    int32_t ret = OHOS::Security::AccessToken::El5FilekeyManagerKit::ReleaseUserAccessLock(userId, logger);
    if (ret != OHOS::Security::AccessToken::EFM_SUCCESS) {
        TAG_LOGE(AAFwkTag::APPMGR, "request el5 user access release failed, userId: %{public}d, ret: %{public}d",
            userId, ret);
        return ret;
    }
    return ERR_OK;
}
}  // namespace AppExecFwk
}  // namespace OHOS
