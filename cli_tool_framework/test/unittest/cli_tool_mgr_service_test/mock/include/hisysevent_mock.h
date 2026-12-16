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

#ifndef OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_HISYSEVENT_MOCK_H
#define OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_HISYSEVENT_MOCK_H

#include <cstddef>
#include <map>
#include <string>

namespace OHOS {
namespace CliTool {
// Test-only recorder fed by the strong override of HiSysEvent_Write
// (mock/src/hisysevent_mock.cpp). Records the last write so tests can
// assert domain / event name / type / STRING params of behavior events.
// Reporting on the climgr path is synchronous on the calling (test) thread,
// so plain statics need no locking.
class HiSysEventRecorder {
public:
    static int32_t writeCount;
    static std::string lastDomain;
    static std::string lastEvent;
    static int32_t lastType;
    static size_t lastParamCount;
    // STRING-typed params of the last write: name -> value.
    static std::map<std::string, std::string> lastStringParams;

    static void Reset();
};
} // namespace CliTool
} // namespace OHOS

#endif // OHOS_ABILITY_RUNTIME_CLI_TOOL_MGR_SERVICE_TEST_HISYSEVENT_MOCK_H
