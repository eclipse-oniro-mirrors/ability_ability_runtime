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

#include "sainterceptormanager_fuzzer.h"

#include <cstdint>
#include <string>
#include <vector>

#include "message_parcel.h"
#include "message_option.h"
#include "sa_interceptor_manager.h"
#include "ability_fuzz_util.h"

#include <fuzzer/FuzzedDataProvider.h>

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr uint32_t U32_MIN_SIZE = 4;
constexpr size_t STRING_MAX = 128;
constexpr uint8_t PRINTABLE_MIN = 0x20;
constexpr uint8_t PRINTABLE_MAX = 0x7e;

std::vector<uint8_t> ToPrintable(const uint8_t *data, size_t size)
{
    std::vector<uint8_t> sanitized(data, data + size);
    for (auto &byte : sanitized) {
        byte = PRINTABLE_MIN + (byte % (PRINTABLE_MAX - PRINTABLE_MIN + 1));
    }
    return sanitized;
}
} // namespace

namespace AbilityRuntime {
// Mock remote object implementing the IRemoteObject interface.
class MockIRemoteObject : public IRemoteObject {
public:
    MockIRemoteObject() : IRemoteObject(u"mock_i_remote_object") {}
    ~MockIRemoteObject() {}

    int32_t GetObjectRefCount() override
    {
        return 0;
    }
    int SendRequest(uint32_t code, MessageParcel &data, MessageParcel &reply, MessageOption &option) override
    {
        (void)code;
        (void)data;
        (void)reply;
        (void)option;
        return 0;
    }
    bool IsProxyObject() const override
    {
        return true;
    }
    bool CheckObjectLegality() const override
    {
        return true;
    }
    bool AddDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
    bool RemoveDeathRecipient(const sptr<DeathRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
    bool AddRefreshRecipient(const sptr<RefreshRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
    bool RemoveRefreshRecipient(const sptr<RefreshRecipient> &recipient) override
    {
        (void)recipient;
        return true;
    }
    bool Marshalling(Parcel &parcel) const override
    {
        (void)parcel;
        return true;
    }
    sptr<IRemoteBroker> AsInterface() override
    {
        return nullptr;
    }
    int Dump(int fd, const std::vector<std::u16string> &args) override
    {
        (void)fd;
        (void)args;
        return 0;
    }
    std::u16string GetObjectDescriptor() const
    {
        std::u16string descriptor;
        return descriptor;
    }
};

// Mock SA interceptor implementing the ISAInterceptor interface.
class MockSAInterceptor : public ISAInterceptor {
public:
    DECLARE_INTERFACE_DESCRIPTOR(u"ohos.AbilityRuntime.ISAInterceptor");
    MockSAInterceptor() : mockObj_(new MockIRemoteObject()) {}
    ~MockSAInterceptor() {}

    int32_t OnCheckStarting(const std::string &params, Rule &rule) override
    {
        (void)params;
        (void)rule;
        return 0;
    }
    sptr<IRemoteObject> AsObject() override
    {
        return mockObj_;
    }
private:
    sptr<IRemoteObject> mockObj_;
};
} // namespace AbilityRuntime
} // namespace OHOS

namespace OHOS {
bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    // GenerateSAInterceptorParams() dumps fuzz strings (dialogSessionId, want URI,
    // abilityInfo fields) to JSON via nlohmann::json::dump(); raw bytes there are
    // invalid UTF-8 and abort the process. Map input to printable ASCII first.
    std::vector<uint8_t> sanitized = ToPrintable(data, size);
    FuzzedDataProvider fdp(sanitized.data(), sanitized.size());
    AbilityRuntime::SAInterceptorManager &manager =
        AbilityRuntime::SAInterceptorManager::GetInstance();

    sptr<AbilityRuntime::MockSAInterceptor> interceptor =
        new AbilityRuntime::MockSAInterceptor();
    (void)manager.AddSAInterceptor(interceptor);
    (void)manager.SAInterceptorListIsEmpty();

    std::string params = fdp.ConsumeRandomLengthString(STRING_MAX);
    AbilityRuntime::Rule rule;
    rule.type = static_cast<AbilityRuntime::RuleType>(
        fdp.ConsumeIntegralInRange<int32_t>(0,
            static_cast<int32_t>(AbilityRuntime::RuleType::NOT_ALLOW_FROZEN)));
    (void)manager.ExecuteSAInterceptor(params, rule);

    // Generate SA interceptor params (json dump path).
    AAFwk::Want want;
    want.SetAction(fdp.ConsumeRandomLengthString(STRING_MAX));
    AppExecFwk::AbilityInfo abilityInfo;
    AppExecFwk::AbilityFuzzUtil::GenerateAbilityInfo(fdp, abilityInfo);
    std::string dialogSessionId = fdp.ConsumeRandomLengthString(STRING_MAX);
    sptr<IRemoteObject> callerToken = nullptr;
    (void)manager.GenerateSAInterceptorParams(want, callerToken, abilityInfo, dialogSessionId);

    // Death recipient / observer death path.
    AbilityRuntime::SAInterceptorRecipient recipient(
        [](const wptr<IRemoteObject> &remote) { (void)remote; });
    wptr<IRemoteObject> observer;
    recipient.OnRemoteDied(observer);
    manager.OnObserverDied(observer);

    (void)manager.RemoveSAInterceptor(interceptor->AsObject());
    (void)manager.SAInterceptorListIsEmpty();

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr) {
        return 0;
    }

    /* Validate the length of size */
    if (size < OHOS::U32_MIN_SIZE) {
        return 0;
    }

    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}