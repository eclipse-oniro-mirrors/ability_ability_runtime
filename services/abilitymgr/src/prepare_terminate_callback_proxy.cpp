/*
 * Copyright (c) 2023-2024 Huawei Device Co., Ltd.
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

#include "prepare_terminate_callback_proxy.h"

#include "hilog_tag_wrapper.h"

namespace OHOS {
namespace AAFwk {
void PrepareTerminateCallbackProxy::DoPrepareTerminate()
{
    TAG_LOGD(AAFwkTag::ABILITYMGR, "call");
    MessageParcel data;
    if (!data.WriteInterfaceToken(IPrepareTerminateCallback::GetDescriptor())) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "write interface token failed");
        return;
    }
    MessageParcel reply;
    // DoPrepareTerminate is a fire-and-forget notification: the reply parcel is never read and
    // no caller depends on the remote side having finished execution. Use async IPC so the
    // AbilityManagerService thread is not blocked waiting for the app/SCB process (which may be
    // frozen or busy, and whose handler issues further synchronous IPC to WMS/SCB that could
    // deadlock).
    MessageOption option(MessageOption::TF_ASYNC);
    sptr<IRemoteObject> remote = Remote();
    if (remote == nullptr) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "null remote");
        return;
    }
    int error = remote->SendRequest(ON_DO_PREPARE_TERMINATE, data, reply, option);
    if (error != ERR_OK) {
        TAG_LOGE(AAFwkTag::ABILITYMGR, "SendRequest fail, error: %{public}d", error);
    }
}
}
}
