/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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
#ifndef OHOS_ABILITY_ABILITY_APPFREEZE_LOG_CLIENT_H
#define OHOS_ABILITY_ABILITY_APPFREEZE_LOG_CLIENT_H
#include <atomic>
#include <chrono>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <set>
#include <sys/types.h>
#include <condition_variable>
#include <utility>

#include "refbase.h"
#include "singleton.h"

#include "event_handler.h"
#include "app_mgr_client.h"
#include "app_mgr_interface.h"
#include "application_impl.h"
#include "fault_data.h"
#include "task_handler_wrap.h"
#include "ffrt.h"

#define OHOS_TEMP_FAILURE_RETRY(exp)               \
    ({                                             \
        long int _rc;                              \
        do {                                       \
            _rc = (long int)(exp);                 \
        } while ((_rc == -1) && (errno == EINTR)); \
        _rc;                                       \
    })

namespace panda {
struct GCStatistic;
}
namespace OHOS {
namespace AppExecFwk {
class AppfreezeInner {
public:
    AppfreezeInner();
    ~AppfreezeInner();
    static std::shared_ptr<AppfreezeInner> GetInstance();
    static void DestroyInstance();
    static void SetMainHandler(const std::shared_ptr<EventHandler>& eventHandler);
    void SetApplicationInfo(const std::shared_ptr<ApplicationInfo>& applicationInfo);
    void ThreadBlock(std::atomic_bool& isSixSecondEvent, uint64_t schedTime = 0,
        uint64_t now = 0, bool isInBackground = false);
    void ChangeFaultDateInfo(FaultData& faultData, const std::string& msgContent);
    void AppfreezeHandleOverReportCount(bool isSixSecondEvent);
    void GetMainHandlerDump(std::string& msgContent);
    int AppfreezeHandle(const FaultData& faultInfo, bool onlyMainThread);
    int AcquireStack(const FaultData& faultInfo, bool onlyMainThread);
    void SetAppDebug(bool isAppDebug);
    void SetAppInForeground(bool isInForeground);
    void SetMainThreadSample(bool isEnableMainThreadSample);
    void SetReportLifeCycleAsAppfreeze(bool reportLifecycleToFreeze);
    void SetAppfreezeApplication(const std::shared_ptr<OHOSApplication> &application);
    std::string GetProcessLifeCycle();
    void ResetMainFreezeCallback();
    void ResetMainFreezeHalfDetectTime();

private:
    static std::weak_ptr<EventHandler> appMainHandler_;
    std::weak_ptr<ApplicationInfo> applicationInfo_;
    void AppFreezeRecovery();
    int NotifyANR(const FaultData& faultData);
    bool IsExitApp(const std::string& name);
    bool IsAppFreeze(const std::string& name);
    bool IsAppFreezeWarning(const std::string& name);
    bool IsHandleAppfreeze();
    std::chrono::steady_clock::time_point GetMainFreezeEventTime(const FaultData& faultData);
    bool CheckMainFreezeCallback(const std::string& eventName,
        std::chrono::steady_clock::time_point eventTime, bool startProcessing);
    FaultData CreateThreadBlockFault(bool isSixSecondEvent);
    void SetThreadBlockDetectTime(FaultData& faultData, uint64_t detectTime);
    std::string GetProcStatm(int32_t pid);
    bool GetAppInForeground();
    bool GetMainThreadSample();
    bool GetReportLifeCycleAsAppfreeze();
    void EnableFreezeSample(FaultData& newFaultData);
    void ReportAppfreezeTask(const FaultData& faultData, bool onlyMainThread,
        std::chrono::steady_clock::time_point eventTime = std::chrono::steady_clock::now());
    void ReportAppfreezeFault(const FaultData& info, const std::string& msgContent);
    std::string LogFormatHeapSize(size_t totalSize, size_t objectSize, size_t sharedSize);
    bool IsAsanEnabled();
    void GetApplicationInfo(FaultData& faultData);
    bool ReadFdToString(int fd, std::string& content);
    int TransformHicollieFaultNumber(const std::string& faultName);
    std::string GetMainStackDump(int32_t pid);
    std::string LogFormatGC(const panda::GCStatistic& gCStatistic);
    std::string ParseIOValue(std::string ioStr);
    std::string GetProcessIOStr();
    int64_t GetFreezeCurrentTime();
    bool IsFreezeTimeInGCPeriod(uint64_t halfTime, uint64_t blockTime,
        uint64_t lastStartTime, uint64_t lastEndTime);
    bool CheckBlockInGC(const std::string& faultName, uint64_t lastStartTime, uint64_t lastEndTime);
    bool CheckGCType(std::string lastType);
    bool IsProcessDebug(int32_t pid, std::string bundleName);
    std::string GetBundleNameByApplication();

    static std::mutex singletonMutex_;
    static std::shared_ptr<AppfreezeInner> instance_;
    std::atomic<bool> isAppDebug_{false};
    std::atomic<bool> isInForeground_{true};
    std::atomic<bool> isEnableMainThreadSample_{false};
    std::atomic<bool> reportLifecycleToFreeze_{false};
    std::mutex handlingMutex_;
    std::list<std::pair<FaultData, std::chrono::steady_clock::time_point>> handlinglist_;
    std::shared_ptr<AAFwk::TaskHandlerWrap> appfreezeInnerTaskHandler_;
    std::mutex applicationMutex_;
    std::shared_ptr<OHOSApplication> application_ = nullptr;

    ffrt::mutex mainStackMutex_;
    ffrt::condition_variable mainStackCv_;
    std::string lastMainStack_ = "";
    std::atomic<int64_t> lastMainStackTime_ = 0;
    std::atomic<uint64_t> threadBlock3STime_ = 0;
    std::atomic<uint64_t> lifeCycleHalfTime_ = 0;
    std::mutex mainFreezeCallbackMutex_;
    uint64_t mainFreezeHalfDetectTime_ = 0;
    std::chrono::steady_clock::time_point mainFreezeRecoveryTime_ = std::chrono::steady_clock::time_point::min();
    std::chrono::steady_clock::time_point mainFreezeCallbackTime_ = std::chrono::steady_clock::time_point::min();
};

class MainHandlerDumper : public Dumper {
public:
    virtual void Dump(const std::string &message) override;
    virtual std::string GetTag() override;
    std::string GetDumpInfo();
private:
    std::string dumpInfo;
};
}  // namespace AppExecFwk
}  // namespace OHOS
#endif // OHOS_ABILITY_ABILITY_APPFREEZE_LOG_CLIENT_H
