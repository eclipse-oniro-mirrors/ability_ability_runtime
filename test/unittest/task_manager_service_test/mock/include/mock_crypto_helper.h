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

#ifndef MOCK_CRYPTO_HELPER_H
#define MOCK_CRYPTO_HELPER_H

#include <cstdint>
#include <functional>
#include <vector>

namespace OHOS {
namespace AppExecFwk {
// Test seam: replaces CryptoHelper::DecryptUserKey at the dynamic-link level,
// same interposition pattern as mock_saf_agent_fence (libappms exports the
// CryptoHelper symbols in libappms.map, so its internal call is preemptible).
// nullptr restores the default stub, which reports a successful unlock.
void SetMockCryptoFunc(std::function<int32_t(uint32_t, const std::vector<uint8_t> &)> func);
}  // namespace AppExecFwk
}  // namespace OHOS

#endif  // MOCK_CRYPTO_HELPER_H
