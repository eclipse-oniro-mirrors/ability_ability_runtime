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

#ifndef MOCK_MODULAR_OBJECT_RDB_STORAGE_MGR_H
#define MOCK_MODULAR_OBJECT_RDB_STORAGE_MGR_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "mock_flag.h"
#include "modular_object_extension_info.h"
#include "singleton.h"

namespace NativeRdb {
constexpr int32_t E_OK = 0;
}  // namespace NativeRdb

namespace OHOS {
namespace AbilityRuntime {

class ModularObjectExtensionRdbStorageMgr {
    DECLARE_DELAYED_SINGLETON(ModularObjectExtensionRdbStorageMgr);
public:
    ModularObjectExtensionRdbStorageMgr() = default;
    ~ModularObjectExtensionRdbStorageMgr() = default;

    void Reset()
    {
        queryVersionCount = 0;
        insertOrUpdateCount = 0;
        deleteDataCount = 0;
        lastQueryVersionKey.clear();
        lastInsertKey.clear();
        lastInsertVersion = 0;
        lastInsertInfos.clear();
        lastDeleteKey.clear();
    }

    bool QueryVersion(const std::string &key, uint32_t &versionCode)
    {
        queryVersionCount++;
        lastQueryVersionKey = key;
        auto it = MockFlag::versionRecords.find(key);
        if (it == MockFlag::versionRecords.end()) {
            return false;
        }
        versionCode = it->second;
        return true;
    }

    int32_t InsertOrUpdateData(const std::string &key,
        const std::vector<AAFwk::ModularObjectExtensionInfo> &infos, uint32_t versionCode)
    {
        insertOrUpdateCount++;
        lastInsertKey = key;
        lastInsertInfos = infos;
        lastInsertVersion = versionCode;
        return MockFlag::insertOrUpdateRet;
    }

    int32_t DeleteData(const std::string &key)
    {
        deleteDataCount++;
        lastDeleteKey = key;
        return 0;
    }

    int32_t queryVersionCount = 0;
    int32_t insertOrUpdateCount = 0;
    int32_t deleteDataCount = 0;
    std::string lastQueryVersionKey;
    std::string lastInsertKey;
    uint32_t lastInsertVersion = 0;
    std::vector<AAFwk::ModularObjectExtensionInfo> lastInsertInfos;
    std::string lastDeleteKey;
};
}  // namespace AbilityRuntime
}  // namespace OHOS
#endif  // MOCK_MODULAR_OBJECT_RDB_STORAGE_MGR_H
