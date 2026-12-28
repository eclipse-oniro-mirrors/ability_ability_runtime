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

#include "hisysevent_c.h"

#include "hisysevent_mock.h"

namespace OHOS {
namespace CliTool {
int32_t HiSysEventRecorder::writeCount = 0;
std::string HiSysEventRecorder::lastDomain;
std::string HiSysEventRecorder::lastEvent;
int32_t HiSysEventRecorder::lastType = -1;
size_t HiSysEventRecorder::lastParamCount = 0;
std::map<std::string, std::string> HiSysEventRecorder::lastStringParams;

void HiSysEventRecorder::Reset()
{
    writeCount = 0;
    lastDomain.clear();
    lastEvent.clear();
    lastType = -1;
    lastParamCount = 0;
    lastStringParams.clear();
}
} // namespace CliTool
} // namespace OHOS

// Strong override of the libhisysevent (shared) C entry point every
// AAFwk::HisyseventReport::Report call funnels into (OH_HiSysEvent_Write is a
// macro that forwards to this function with __FUNCTION__/__LINE__ prepended).
// Linked ahead of the shared library, so the test executable's own references
// (and the ones from the linked-in cli_common source_set) resolve here. The
// signature mirrors the hisysevent_c.h declaration, which keeps the symbol
// identical to the one hisysevent_report.cpp references. The return value
// mirrors a successful write; reporting is fire-and-forget in production
// code, so callers only log the result.
int HiSysEvent_Write(const char* func, int64_t line, const char* domain, const char* eventName,
    HiSysEventEventType eventType, const HiSysEventParam params[], size_t paramNum)
{
    (void)func;
    (void)line;
    OHOS::CliTool::HiSysEventRecorder::writeCount++;
    OHOS::CliTool::HiSysEventRecorder::lastDomain = (domain != nullptr) ? domain : "";
    OHOS::CliTool::HiSysEventRecorder::lastEvent = (eventName != nullptr) ? eventName : "";
    OHOS::CliTool::HiSysEventRecorder::lastType = static_cast<int32_t>(eventType);
    OHOS::CliTool::HiSysEventRecorder::lastParamCount = paramNum;
    OHOS::CliTool::HiSysEventRecorder::lastStringParams.clear();
    for (size_t i = 0; i < paramNum; ++i) {
        if (params[i].t == HISYSEVENT_STRING && params[i].v.s != nullptr) {
            OHOS::CliTool::HiSysEventRecorder::lastStringParams[params[i].name] = params[i].v.s;
        }
    }
    return 0;
}
