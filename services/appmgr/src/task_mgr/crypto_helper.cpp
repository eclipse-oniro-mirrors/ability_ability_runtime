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
#include "el5_filekey_user_access_callback.h"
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
class AcquireResultWaiter : public OHOS::Security::AccessToken::El5FilekeyUserAccessCallback {
public:
    AcquireResultWaiter() : resultFuture_(resultPromise_.get_future()) {}
    ~AcquireResultWaiter() override = default;

    void OnAcquireResult(int32_t userId, int32_t resultCode) override
    {
        TAG_LOGI(AAFwkTag::APPMGR, "el5 user access acquire result, userId: %{public}d, ret: %{public}d",
            userId, resultCode);
        std::lock_guard<std::mutex> lock(resultMutex_);
        if (!resultDelivered_) {
            resultDelivered_ = true;
            resultPromise_.set_value(resultCode);
        }
    }

    void OnReleaseResult(int32_t userId, int32_t resultCode) override
    {
        TAG_LOGW(AAFwkTag::APPMGR, "unexpected el5 user access release result, userId: %{public}d, ret: %{public}d",
            userId, resultCode);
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
    std::mutex resultMutex_;
    std::promise<int32_t> resultPromise_;
    std::future<int32_t> resultFuture_;
    bool resultDelivered_ = false;
};

// Fire-and-forget release logger: no caller consumes the release outcome, so the
// asynchronous result only needs to reach the log.
class ReleaseResultLogger : public OHOS::Security::AccessToken::El5FilekeyUserAccessCallback {
public:
    ~ReleaseResultLogger() override = default;

    void OnAcquireResult(int32_t userId, int32_t resultCode) override
    {
        TAG_LOGW(AAFwkTag::APPMGR, "unexpected el5 user access acquire result, userId: %{public}d, ret: %{public}d",
            userId, resultCode);
    }

    void OnReleaseResult(int32_t userId, int32_t resultCode) override
    {
        if (resultCode != OHOS::Security::AccessToken::EFM_SUCCESS) {
            TAG_LOGE(AAFwkTag::APPMGR, "el5 user access release result failed, userId: %{public}d, ret: %{public}d",
                userId, resultCode);
            return;
        }
        TAG_LOGI(AAFwkTag::APPMGR, "el5 user access released, userId: %{public}d", userId);
    }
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
    // the real outcome arrives on the callback. Wait for it here so the task is only created
    // when the lock is really held, exactly like the former synchronous interface (and the
    // acquire still strictly follows the successful DecryptUserKey above).
    std::shared_ptr<AcquireResultWaiter> waiter = std::make_shared<AcquireResultWaiter>();
    int32_t ret = OHOS::Security::AccessToken::El5FilekeyManagerKit::AcquireUserAccess(userId, waiter);
    if (ret != OHOS::Security::AccessToken::EFM_SUCCESS) {
        TAG_LOGE(AAFwkTag::APPMGR, "request el5 user access failed, userId: %{public}d, ret: %{public}d",
            userId, ret);
        return ret;
    }
    int32_t resultCode = AAFwk::INNER_ERR;
    if (!waiter->WaitForResult(resultCode)) {
        // The request was accepted but the result callback was lost, so the lock state is
        // unknown: fail closed and send a best-effort release as the safety net. The el5
        // service processes its requests in arrival order, so the release lands behind a
        // still-running acquire and cannot drop a lock held by someone else.
        TAG_LOGE(AAFwkTag::APPMGR, "wait el5 user access result timeout, userId: %{public}d", userId);
        ReleaseUserAccess(userId);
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
    std::shared_ptr<ReleaseResultLogger> logger = std::make_shared<ReleaseResultLogger>();
    int32_t ret = OHOS::Security::AccessToken::El5FilekeyManagerKit::ReleaseUserAccess(userId, logger);
    if (ret != OHOS::Security::AccessToken::EFM_SUCCESS) {
        TAG_LOGE(AAFwkTag::APPMGR, "request el5 user access release failed, userId: %{public}d, ret: %{public}d",
            userId, ret);
        return ret;
    }
    return ERR_OK;
}
}  // namespace AppExecFwk
}  // namespace OHOS
