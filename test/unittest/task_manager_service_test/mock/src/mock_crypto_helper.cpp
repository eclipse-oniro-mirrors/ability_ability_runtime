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

#include "mock_crypto_helper.h"

#include <utility>

#include "task_mgr/crypto_helper.h"

namespace OHOS {
namespace AppExecFwk {
namespace {
std::function<int32_t(uint32_t, const std::vector<uint8_t> &)> g_mockCryptoFunc;
}  // namespace

void SetMockCryptoFunc(std::function<int32_t(uint32_t, const std::vector<uint8_t> &)> func)
{
    g_mockCryptoFunc = std::move(func);
}

// Interposed over the real implementation: the unit-test process has no storage
// manager SA, so the real path could only ever fail with INNER_ERR.
int32_t CryptoHelper::DecryptUserKey(uint32_t userId, const std::vector<uint8_t> &token)
{
    if (g_mockCryptoFunc) {
        return g_mockCryptoFunc(userId, token);
    }
    return 0;  // default: el5 unlock succeeds
}
}  // namespace AppExecFwk
}  // namespace OHOS
