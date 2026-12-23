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

#ifndef OHOS_ABILITY_RUNTIME_ABILITY_SESSION_INFO_H
#define OHOS_ABILITY_RUNTIME_ABILITY_SESSION_INFO_H

#include <cstdint>
#include <string>

#include "want_params.h"

struct AbilitySessionInfo {
    std::string callerBundleName;
    uint32_t callerTokenId = 0;
    bool isWebSandBoxClone = false;
    int32_t sandBoxCloneIndex = 0;
    std::string creatorBundleName;
    uint32_t specifyTokenId = 0;
    int32_t callerUid = 0;
    int32_t callerPid = 0;
    std::string callerNativeName;
    bool hasCallerNativeName = false;
    std::string callerAbilityName;
    std::string callerAppId;
    std::string callerAppIdentifier;
    int32_t callerAppCloneIndex = 0;
    bool isCallByScb = true;
    // Task attribution key (ohos.aafwk.param.agent.taskId) cached from the original caller want.
    std::string taskId;
    // System-stamped intent and skill params snapshotted before the window-side round trip and
    // restored after it, so window-returned copies can't override the originals.
    OHOS::AAFwk::WantParams intentAndSkillParams;
    // Internal auto-startup markers snapshotted before the window-side round trip and re-injected
    // after it only from this snapshot: the relay entries strip them at the stub, and the
    // window-returned want is never trusted.
    bool hasHiddenStartAutoStartup = false;
    bool hasAppAutoStartupLaunchReason = false;
};

#endif // OHOS_ABILITY_RUNTIME_ABILITY_SESSION_INFO_H
