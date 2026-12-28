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

#include "hisyseventreport_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <fuzzer/FuzzedDataProvider.h>

#include "fuzz_util.h"

#define private public
#include "hisysevent_report.h"
#undef private

using namespace OHOS::AAFwk;

namespace OHOS {
namespace {
std::vector<uint64_t> BuildUint64Vector(FuzzedDataProvider& fdp)
{
    std::vector<uint64_t> vec;
    uint8_t count = fdp.ConsumeIntegral<uint8_t>() % FuzzUtil::VEC_MAX_SIZE;
    for (uint8_t i = 0; i < count; ++i) {
        vec.push_back(fdp.ConsumeIntegral<uint64_t>());
    }
    return vec;
}

std::vector<int64_t> BuildInt64Vector(FuzzedDataProvider& fdp)
{
    std::vector<int64_t> vec;
    uint8_t count = fdp.ConsumeIntegral<uint8_t>() % FuzzUtil::VEC_MAX_SIZE;
    for (uint8_t i = 0; i < count; ++i) {
        vec.push_back(fdp.ConsumeIntegral<int64_t>());
    }
    return vec;
}

std::vector<bool> BuildBoolVector(FuzzedDataProvider& fdp)
{
    std::vector<bool> vec;
    uint8_t count = fdp.ConsumeIntegral<uint8_t>() % FuzzUtil::VEC_MAX_SIZE;
    for (uint8_t i = 0; i < count; ++i) {
        vec.push_back(fdp.ConsumeBool());
    }
    return vec;
}
} // namespace

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    int32_t len = fdp.ConsumeIntegralInRange<int32_t>(1, static_cast<int32_t>(SYSTEM_PARAM_MAX_LEN));
    HisyseventReport report(len);

    std::string name = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    std::string strValue = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);

    report.InsertParam(name.c_str(), fdp.ConsumeBool());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<int8_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<uint8_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<int16_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<uint16_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<int32_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<uint32_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<int64_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeIntegral<uint64_t>());
    report.InsertParam(name.c_str(), fdp.ConsumeFloatingPoint<float>());
    report.InsertParam(name.c_str(), fdp.ConsumeFloatingPoint<double>());
    report.InsertParam(name.c_str(), strValue);
    report.InsertParam(name.c_str(), strValue.c_str());

    std::vector<int32_t> int32Vec = FuzzUtil::BuildInt32Vector(fdp);
    report.InsertParam(name.c_str(), int32Vec);

    std::vector<uint64_t> uint64Vec = BuildUint64Vector(fdp);
    report.InsertParam(name.c_str(), uint64Vec);

    std::vector<int64_t> int64Vec = BuildInt64Vector(fdp);
    report.InsertParam(name.c_str(), int64Vec);

    std::vector<bool> boolVec = BuildBoolVector(fdp);
    report.InsertParam(name.c_str(), boolVec);

    auto strVec = FuzzUtil::BuildStringVector(fdp);
    std::vector<char*> charVec;
    for (auto& item : strVec) {
        charVec.push_back(item.data());
    }
    report.InsertParam(name.c_str(), charVec);

    std::string domain = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    std::string event = fdp.ConsumeRandomLengthString(FuzzUtil::STRING_MAX_LENGTH);
    auto type = static_cast<HiSysEventEventType>(fdp.ConsumeIntegral<int32_t>());
    (void)report.Report(domain.c_str(), event.c_str(), type);

    // An over-limit length leaves params_ null, exercising the Report() early-return path.
    HisyseventReport emptyReport(SYSTEM_PARAM_MAX_LEN + 1);
    (void)emptyReport.Report(domain.c_str(), event.c_str(), type);

    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}