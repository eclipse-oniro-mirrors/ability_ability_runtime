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

#include <cstdint>

#include "app_spawn_client.h"
#include "appspawn.h"

namespace {
int g_forkResultPid = -1;
}

// Test hook: -1 fails every fork attempt at socket connect; 0 connects but
// fails the fork itself; a positive pid makes the whole path succeed.
void SetStubForkResultPid(int pid)
{
    g_forkResultPid = pid;
}

int AppSpawnClientInit(const char *serviceName, AppSpawnClientHandle *handle)
{
    return -1;
}

int AppSpawnClientDestroy(AppSpawnClientHandle handle)
{
    return 0;
}

int AppSpawnReqMsgCreate(AppSpawnMsgType msgType, const char *processName,
    AppSpawnReqMsgHandle *reqHandle)
{
    if (reqHandle != nullptr && g_forkResultPid >= 0) {
        *reqHandle = reinterpret_cast<AppSpawnReqMsgHandle>(static_cast<uintptr_t>(0x1));
        return 0;
    }
    return -1;
}

int AppSpawnClientSendMsg(AppSpawnClientHandle handle,
    AppSpawnReqMsgHandle reqHandle, AppSpawnResult *result)
{
    if (result != nullptr && g_forkResultPid > 0) {
        result->pid = g_forkResultPid;
        return 0;
    }
    return -1;
}

void AppSpawnReqMsgFree(AppSpawnReqMsgHandle reqHandle)
{
}

int AppSpawnReqMsgAddStringInfo(AppSpawnReqMsgHandle reqHandle,
    const char *name, const char *value)
{
    return 0;
}

int AppSpawnReqMsgAddExtInfo(AppSpawnReqMsgHandle reqHandle,
    const char *name, const uint8_t *value, uint32_t valueLen)
{
    return 0;
}

char *GetSubSpawnSocketName(int uid)
{
    return nullptr;
}

int AppSpawnClientInitSubspawn(const char *socketName, AppSpawnClientHandle *handle)
{
    if (handle != nullptr && g_forkResultPid >= 0) {
        *handle = reinterpret_cast<AppSpawnClientHandle>(static_cast<uintptr_t>(0x2));
        return 0;
    }
    return -1;
}

namespace {
bool g_isSupportSubSpawn = true;
}

bool IsSupportSubSpawn(void)
{
    return g_isSupportSubSpawn;
}

void SetSubSpawnSupported(bool supported)
{
    g_isSupportSubSpawn = supported;
}

namespace OHOS {
namespace AppExecFwk {

// Link-level stubs for the appspawn C++ wrapper used by SubSpawnManager.
// The stubbed C API fails every fork attempt, and StartSubSpawn mirrors the
// failed create at the client level, so the subspawn path stays inert; the
// bodies only satisfy the symbol references of sub_spawn_manager.cpp. Every
// virtual must be defined because the destructor definition emits the
// vtable, whose slots address all virtual functions.
AppSpawnClient::AppSpawnClient(bool isNWebSpawn)
{
}

AppSpawnClient::AppSpawnClient(const char *serviceName)
{
}

AppSpawnClient::~AppSpawnClient()
{
}

int32_t AppSpawnClient::PreStartNWebSpawnProcess()
{
    return 0;
}

int32_t AppSpawnClient::StartProcess(const AppSpawnStartMsg &startMsg, pid_t &pid)
{
    return -1;
}

int32_t AppSpawnClient::StartSubSpawn(const AppSpawnStartMsg &startMsg, pid_t &subSpawnPid)
{
    return -1;
}

int32_t AppSpawnClient::StartImageProcess(const AppSpawnStartMsg &startMsg,
    pid_t &pid, uint64_t &checkpointId)
{
    return -1;
}

int32_t AppSpawnClient::GetRenderProcessTerminationStatus(const AppSpawnStartMsg &startMsg,
    int &status)
{
    return -1;
}

int32_t AppSpawnClient::AppspawnCreateDefaultMsg(const AppSpawnStartMsg &startMsg,
    AppSpawnReqMsgHandle reqHandle)
{
    return 0;
}

} // namespace AppExecFwk
} // namespace OHOS
