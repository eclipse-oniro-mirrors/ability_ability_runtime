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

#ifndef OHOS_APP_EXECFWK_TASK_MGR_CRYPTO_HELPER_H
#define OHOS_APP_EXECFWK_TASK_MGR_CRYPTO_HELPER_H

#include <cstdint>
#include <vector>

#include "refbase.h"

namespace OHOS {
namespace StorageManager {
class IStorageManager;
}

namespace AppExecFwk {
/**
 * @brief Bridges the task lifecycle to the EL5 user-key crypto interface of the
 *        storage manager and the EL5 key access lock of the el5 filekey manager:
 *        StartTask unlocks (decrypts) the caller user's EL5 key with the SAF agent
 *        fence token (the secret stays empty by design), and acquires / releases
 *        the user's EL5 key access lock on task start / finish (lock semantics
 *        across concurrent tasks, e.g. reference counting, are owned by the
 *        el5 filekey manager).
 * @note Stateless singleton. The el5 filekey manager interface is asynchronous
 *       (request acceptance is synchronous, the result is delivered on a receiver,
 *       exactly once per request): AcquireUserAccess waits for the result in-call,
 *       so callers must not hold locks across the calls (OH-7 lock rule);
 *       ReleaseUserAccess is fire-and-forget and only reports the request
 *       acceptance. Unit tests replace DecryptUserKey by symbol interposition
 *       (mock_crypto_helper.cpp).
 */
class CryptoHelper {
public:
    static CryptoHelper &GetInstance();

    /**
     * @brief Unlocks (decrypts) the user's EL5 user key through the storage manager.
     * @param userId Indicates the OS account id of the task creator.
     * @param token Indicates the auth token bytes retrieved by the SAF agent fence;
     *               never logged and wiped by the caller after use.
     * @return Returns ERR_OK on success, or the storage manager error code on
     *         failure (the caller maps it into its own error space).
     */
    [[nodiscard]] int32_t DecryptUserKey(uint32_t userId, const std::vector<uint8_t> &token);

    /**
     * @brief Holds the user's EL5 key access lock through the el5 filekey manager:
     *        while held, the user's app keys are not unloaded on screen lock.
     *        Must only be called after DecryptUserKey succeeded for the user: the
     *        el5 filekey manager does not take the lock for an undecrypted key.
     *        The el5 interface is asynchronous: this helper posts the request and
     *        restores the former synchronous contract by waiting (bounded) for the
     *        asynchronous result (delivered exactly once on the result receiver),
     *        so it returns only once the lock is really held (or the outcome is
     *        definitely known).
     * @param userId Indicates the OS account id of the task creator.
     * @return Returns ERR_OK on success (including the policy-disabled best-effort
     *         success); the el5 filekey manager error code when the request was
     *         rejected or the asynchronous result reported failure; INNER_ERR when
     *         the result was lost (a best-effort safety-net release is sent then;
     *         if that release is itself rejected, the possible residual hold is
     *         reported by an error log and left to the el5 service lifecycle).
     */
    [[nodiscard]] int32_t AcquireUserAccess(int32_t userId);

    /**
     * @brief Releases the user's EL5 key access lock held by AcquireUserAccess.
     *        Fire-and-forget: returns after the asynchronous release request is
     *        accepted, the real outcome is logged asynchronously and never waited
     *        for, so this never adds the lock-operation latency to the caller.
     * @param userId Indicates the OS account id of the task creator.
     * @return Returns ERR_OK when the request was accepted, or the el5 filekey
     *         manager error code on rejection.
     */
    [[nodiscard]] int32_t ReleaseUserAccess(int32_t userId);

private:
    CryptoHelper() = default;
    ~CryptoHelper() = default;

    sptr<StorageManager::IStorageManager> GetStorageManager();
};
}  // namespace AppExecFwk
}  // namespace OHOS
#endif  // OHOS_APP_EXECFWK_TASK_MGR_CRYPTO_HELPER_H
