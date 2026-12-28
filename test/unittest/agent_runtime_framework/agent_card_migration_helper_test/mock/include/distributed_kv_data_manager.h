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

#ifndef OHOS_TEST_MOCK_DISTRIBUTED_KV_DATA_MANAGER_H
#define OHOS_TEST_MOCK_DISTRIBUTED_KV_DATA_MANAGER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace OHOS {
namespace DistributedKv {
enum Status : int32_t {
    SUCCESS = 0,
    ERROR = 14600000,
    INVALID_ARGUMENT = 14600001,
    STORE_NOT_FOUND = 14600100,
    ALREADY_CLOSED = 14600101,
};

enum SecurityLevel : int32_t {
    INVALID_LABEL = -1,
    NO_LABEL,
    S0,
    S1,
    S2,
    S3_EX,
    S3,
    S4,
};

enum Area : int32_t {
    EL0,
    EL1,
    EL2,
    EL3,
    EL4,
};

enum KvStoreType : int32_t {
    DEVICE_COLLABORATION,
    SINGLE_VERSION,
    MULTI_VERSION,
    LOCAL_ONLY,
    INVALID_TYPE,
};

struct AppId {
    std::string appId;
};

struct StoreId {
    std::string storeId;
};

class Blob {
public:
    Blob() = default;
    Blob(const std::string &str) : raw_(str) {}
    Blob(const char *str)
    {
        if (str != nullptr) {
            raw_ = str;
        }
    }
    std::string ToString() const
    {
        return raw_;
    }
    bool Empty() const
    {
        return raw_.empty();
    }
    size_t Size() const
    {
        return raw_.size();
    }

private:
    std::string raw_;
};

using Key = Blob;
using Value = Blob;

struct Entry {
    Key key;
    Value value;
};

struct Options {
    bool createIfMissing = true;
    bool encrypt = false;
    bool autoSync = false;
    bool syncable = true;
    int32_t securityLevel = INVALID_LABEL;
    int32_t area = EL1;
    KvStoreType kvStoreType = DEVICE_COLLABORATION;
    std::string baseDir;
};

class SingleKvStore {
public:
    virtual ~SingleKvStore() = default;
    virtual Status GetEntries(const Key &prefix, std::vector<Entry> &entries) const = 0;
};

class MockKvController {
public:
    static MockKvController &GetInstance()
    {
        static MockKvController instance;
        return instance;
    }

    void Reset()
    {
        openStatus = Status::SUCCESS;
        openReturnNull = false;
        getEntriesStatus = Status::SUCCESS;
        entries.clear();
        store = nullptr;
        getSingleKvStoreCount = 0;
        getEntriesCount = 0;
        closeKvStoreCount = 0;
        lastAppId = AppId();
        lastStoreId = StoreId();
        lastOptions = Options();
        lastGetEntriesPrefixEmpty = false;
    }

    Status openStatus = Status::SUCCESS;
    bool openReturnNull = false;
    Status getEntriesStatus = Status::SUCCESS;
    std::vector<Entry> entries;
    std::shared_ptr<SingleKvStore> store;
    int32_t getSingleKvStoreCount = 0;
    int32_t getEntriesCount = 0;
    int32_t closeKvStoreCount = 0;
    AppId lastAppId;
    StoreId lastStoreId;
    Options lastOptions;
    bool lastGetEntriesPrefixEmpty = false;
};

class MockSingleKvStore : public SingleKvStore {
public:
    Status GetEntries(const Key &prefix, std::vector<Entry> &entries) const override
    {
        MockKvController &controller = MockKvController::GetInstance();
        controller.getEntriesCount++;
        controller.lastGetEntriesPrefixEmpty = prefix.Empty();
        if (controller.getEntriesStatus != Status::SUCCESS) {
            return controller.getEntriesStatus;
        }
        entries = controller.entries;
        return Status::SUCCESS;
    }
};

class DistributedKvDataManager final {
public:
    DistributedKvDataManager() = default;
    ~DistributedKvDataManager() = default;

    Status GetSingleKvStore(const Options &options, const AppId &appId, const StoreId &storeId,
        std::shared_ptr<SingleKvStore> &singleKvStore)
    {
        MockKvController &controller = MockKvController::GetInstance();
        controller.getSingleKvStoreCount++;
        controller.lastOptions = options;
        controller.lastAppId = appId;
        controller.lastStoreId = storeId;
        singleKvStore = nullptr;
        if (controller.openStatus != Status::SUCCESS) {
            return controller.openStatus;
        }
        if (controller.openReturnNull) {
            return Status::SUCCESS;
        }
        if (controller.store == nullptr) {
            controller.store = std::make_shared<MockSingleKvStore>();
        }
        singleKvStore = controller.store;
        return Status::SUCCESS;
    }

    Status CloseKvStore(const AppId &appId, std::shared_ptr<SingleKvStore> kvStore)
    {
        MockKvController::GetInstance().closeKvStoreCount++;
        return Status::SUCCESS;
    }
};
}  // namespace DistributedKv
}  // namespace OHOS
#endif  // OHOS_TEST_MOCK_DISTRIBUTED_KV_DATA_MANAGER_H
