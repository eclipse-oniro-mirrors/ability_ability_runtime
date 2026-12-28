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

#include "appfreezecpufreqmanager_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>

#define private public
#include "appfreeze_cpu_freq_manager.h"
#undef private

using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
constexpr int32_t CPU_COUNT_MAX = 8;
}

void ExerciseCpuDataParse(AppfreezeCpuFreqManager& manager, FuzzedDataProvider& fdp)
{
    std::vector<CpuFreqData> parseDatas;
    TotalTime totalTime;
    manager.GetInfoByCpuCount(fdp.ConsumeIntegralInRange<int32_t>(0, CPU_COUNT_MAX), parseDatas, totalTime);

    std::vector<FrequencyPair> freqPairs;
    freqPairs.push_back({ fdp.ConsumeIntegral<uint64_t>(), fdp.ConsumeFloatingPoint<float>() });
    manager.GetCpuStr(fdp.ConsumeIntegral<int32_t>(), freqPairs, fdp.ConsumeFloatingPoint<float>());
}

void ExerciseCpuStat(AppfreezeCpuFreqManager& manager, FuzzedDataProvider& fdp, int32_t pid,
    const std::string& type)
{
    std::vector<TotalTime> warnTotalTimeList;
    std::vector<TotalTime> blockTotalTimeList;
    warnTotalTimeList.push_back(
        { fdp.ConsumeIntegral<uint64_t>(), fdp.ConsumeIntegral<uint64_t>() });
    blockTotalTimeList.push_back(
        { fdp.ConsumeIntegral<uint64_t>(), fdp.ConsumeIntegral<uint64_t>() });
    TotalTime mergedTotalTime;
    manager.GetCpuTotalValue(0, warnTotalTimeList, blockTotalTimeList, mergedTotalTime);

    std::vector<std::vector<CpuFreqData>> warnCpuDetailInfo;
    std::vector<std::vector<CpuFreqData>> blockCpuDetailInfo;
    manager.GetCpuInfoContent(warnTotalTimeList, warnCpuDetailInfo, blockTotalTimeList, blockCpuDetailInfo);

    CpuConsumeTime warnTimes;
    warnTimes.cpuFaultTime = fdp.ConsumeIntegral<uint64_t>();
    warnTimes.processCpuTime = fdp.ConsumeIntegral<uint64_t>();
    warnTimes.deviceRunTime = fdp.ConsumeIntegral<uint64_t>();
    warnTimes.cpuTime = fdp.ConsumeIntegral<uint64_t>();
    warnTimes.optimalCpuTime = fdp.ConsumeFloatingPoint<double>();
    CpuConsumeTime blockTimes;
    blockTimes.cpuFaultTime = fdp.ConsumeIntegral<uint64_t>();
    blockTimes.processCpuTime = fdp.ConsumeIntegral<uint64_t>();
    blockTimes.deviceRunTime = fdp.ConsumeIntegral<uint64_t>();
    blockTimes.cpuTime = fdp.ConsumeIntegral<uint64_t>();
    blockTimes.optimalCpuTime = fdp.ConsumeFloatingPoint<double>();
    manager.GetConsumeTimeInfo(pid, warnTimes, blockTimes);

    CpuDataProcessor cpuData;
    manager.IsContainHalfData(type, cpuData, pid);
}

void ExerciseCpuGetters(AppfreezeCpuFreqManager& manager, FuzzedDataProvider& fdp, int32_t pid,
    const std::string& bundleName)
{
    manager.GetProcessCpuTime(pid);
    manager.GetDeviceRuntime();
    manager.GetAppCpuTime(pid);
    manager.GetThreadCpuLoadFunc();
    manager.GetDimps();
    manager.GetOptimalCpuTime(pid);
    manager.GetTimeStampStr(fdp.ConsumeIntegral<uint64_t>());
    manager.GetStaticInfoHead();
    manager.GetFreezeLogHead(bundleName);
    manager.GetInterval(fdp.ConsumeIntegral<uint64_t>(), fdp.ConsumeIntegral<uint64_t>());
    manager.ClockTicksToMs(fdp.ConsumeIntegral<uint64_t>());
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    AppfreezeCpuFreqManager& manager = AppfreezeCpuFreqManager::GetInstance();

    std::string type = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t pid = fdp.ConsumeIntegral<int32_t>();
    manager.InsertCpuDetailInfo(type, pid);

    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t uid = fdp.ConsumeIntegral<int32_t>();
    manager.GetCpuInfoPath(type, bundleName, uid, pid);

    manager.RemoveOldInfo();
    manager.GetCpuDetailInfo(pid);

    ExerciseCpuDataParse(manager, fdp);
    ExerciseCpuStat(manager, fdp, pid, type);
    ExerciseCpuGetters(manager, fdp, pid, bundleName);

    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Run your code on data.
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}