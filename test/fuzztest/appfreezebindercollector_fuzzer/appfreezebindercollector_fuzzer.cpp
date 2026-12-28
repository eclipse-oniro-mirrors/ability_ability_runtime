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

#include "appfreezebindercollector_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <fuzzer/FuzzedDataProvider.h>

#include "appfreeze_binder_collector.h"

using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;

FaultData BuildFaultData(FuzzedDataProvider& fdp, int32_t pid)
{
    FaultData faultData;
    faultData.pid = pid;
    faultData.errorObject.name = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    faultData.errorObject.message = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    return faultData;
}
}

void ExerciseFaultNotify(AppfreezeBinderCollector& collector, FuzzedDataProvider& fdp, int32_t pid)
{
    FaultData faultData = BuildFaultData(fdp, pid);
    collector.GetFaultNotifyData(faultData, pid);
    collector.CollectBinderAttachment(faultData, pid, []() { return false; });
}

void ExerciseBinderSync(AppfreezeBinderCollector& collector, FuzzedDataProvider& fdp, int32_t pid,
    const std::string& fileName, const std::string& catcherStack)
{
    std::set<int> syncPids;
    syncPids.insert(fdp.ConsumeIntegral<int32_t>());
    std::set<int> asyncPids;
    asyncPids.insert(fdp.ConsumeIntegral<int32_t>());
    AppfreezeBinderCollector::TerminalBinder terminalBinder;
    terminalBinder.pid = fdp.ConsumeIntegral<int32_t>();
    terminalBinder.tid = fdp.ConsumeIntegral<int32_t>();
    std::string binderInfo;
    collector.CollectSyncBinderAttachment(syncPids, terminalBinder, pid, []() { return false; }, binderInfo);
    collector.IsAncoProc(pid);
    collector.CatchASyncByPid(asyncPids, syncPids, pid);
    collector.ParseDecToHex(fdp.ConsumeIntegral<uint64_t>());
    collector.GetHitraceInfo();
    collector.WriteToFile(fileName, catcherStack);

    AppfreezeBinderCollector::ProcessKillInfo killInfo;
    killInfo.pid = pid;
    killInfo.callingPid = fdp.ConsumeIntegral<int32_t>();
    collector.GetProcessKillReason(killInfo, fdp.ConsumeIntegral<int32_t>(), catcherStack);
    collector.GetExitKernelReason(killInfo);
}

void ExerciseStackAndExit(AppfreezeBinderCollector& collector, FuzzedDataProvider& fdp, int32_t pid,
    const std::string& fileName, const std::string& bundleName)
{
    std::string line = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    collector.GetFileToList(line);
    collector.StrSplit(line, fdp.ConsumeIntegral<uint16_t>());

    std::string msg = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    collector.FindStackByPid(msg, pid);
    collector.DeleteStack(pid);

    collector.SetExitKernelReason(pid);
    collector.GetFreezeExitReason(bundleName);
    collector.GetFirstLine(fileName);
    collector.IsHalfTimeout(bundleName);

    std::string faultType = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    collector.CatchJsonStacktrace(pid, faultType);
    collector.CatcherStacktrace(pid);
}

void ExerciseBinderParser(AppfreezeBinderCollector& collector, FuzzedDataProvider& fdp)
{
    std::ifstream fin;
    std::string msg = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::set<int> parserAsyncPids;
    collector.BinderParser(fin, msg, parserAsyncPids);
    std::map<uint32_t, uint32_t> asyncBinderMap;
    std::vector<std::pair<uint32_t, uint64_t>> freeAsyncSpacePairs;
    collector.BinderLineParser(fin, msg, asyncBinderMap, freeAsyncSpacePairs);

    AppfreezeBinderCollector::ParseBinderParam params;
    params.eventPid = fdp.ConsumeIntegral<int32_t>();
    params.eventTid = fdp.ConsumeIntegral<int32_t>();
    params.pid = fdp.ConsumeIntegral<int32_t>();
    params.layer = fdp.ConsumeIntegral<int32_t>();
    AppfreezeBinderCollector::TerminalBinder terminalBinder;
    collector.GetBinderPeerPids(msg, params, parserAsyncPids, terminalBinder);
    std::map<int, std::list<AppfreezeBinderCollector::PeerBinderInfo>> binderInfos;
    std::set<int> pids;
    collector.ParseBinderPids(binderInfos, pids, params, fdp.ConsumeBool(), terminalBinder);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t* data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    AppfreezeBinderCollector collector;

    std::string memoryContent;
    collector.CollectFreezeSysMemory(memoryContent);

    std::string fileName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string catcherStack = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    std::string bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    int32_t pid = fdp.ConsumeIntegral<int32_t>();

    collector.GetCatcherStack(fileName, catcherStack);
    collector.IsHandleAppfreeze(bundleName);

    ExerciseFaultNotify(collector, fdp, pid);
    ExerciseBinderSync(collector, fdp, pid, fileName, catcherStack);
    ExerciseStackAndExit(collector, fdp, pid, fileName, bundleName);
    ExerciseBinderParser(collector, fdp);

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