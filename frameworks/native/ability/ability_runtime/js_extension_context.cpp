/*
 * Copyright (c) 2021-2022 Huawei Device Co., Ltd.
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

#include "js_extension_context.h"

#include "hilog_tag_wrapper.h"
#include "js_context_utils.h"
#include "js_data_struct_converter.h"
#include "js_resource_manager_utils.h"
#include "js_runtime.h"
#include "js_runtime_utils.h"

namespace OHOS {
namespace AbilityRuntime {
void JsExtensionContext::ConfigurationUpdated(napi_env env, const std::shared_ptr<NativeReference>& jsContext,
    const std::shared_ptr<AppExecFwk::Configuration> &config)
{
    HandleScope handleScope(env);
    if (env == nullptr || jsContext == nullptr || config == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null engine or jsContext or config");
        return;
    }

    napi_value object = jsContext->GetNapiValue();
    if (!CheckTypeForNapiValue(env, object, napi_object)) {
        TAG_LOGE(AAFwkTag::CONTEXT, "not object");
        return;
    }

    napi_value method = nullptr;
    napi_get_named_property(env, object, "onUpdateConfiguration", &method);
    if (method == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null method");
        return;
    }

    TAG_LOGD(AAFwkTag::CONTEXT, "call onUpdateConfiguration");
    napi_value argv[] = { CreateJsConfiguration(env, *config) };
    napi_call_function(env, object, method, 1, argv, nullptr);
}

bool JsExtensionContext::UpdateResourceManager(napi_env env,
    const std::shared_ptr<NativeReference>& jsContext, const std::shared_ptr<Context>& context)
{
    if (env == nullptr || jsContext == nullptr || context == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null engine or jsContext or context");
        return false;
    }
    auto resourceManager = context->GetResourceManager();
    if (resourceManager == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null resourceManager");
        return false;
    }
    HandleScope handleScope(env);
    napi_value object = jsContext->GetNapiValue();
    if (!CheckTypeForNapiValue(env, object, napi_object)) {
        TAG_LOGE(AAFwkTag::CONTEXT, "not object");
        return false;
    }
    napi_value implObj = nullptr;
    napi_get_named_property(env, object, "__context_impl__", &implObj);
    if (!CheckTypeForNapiValue(env, implObj, napi_object)) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null __context_impl__");
        return false;
    }
    napi_value jsResourceManager = CreateJsResourceManager(env, resourceManager, context);
    if (jsResourceManager == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null jsResourceManager");
        return false;
    }
    napi_status status = napi_set_named_property(env, implObj, "resourceManager", jsResourceManager);
    if (status != napi_ok) {
        TAG_LOGE(AAFwkTag::CONTEXT, "napi_set_named_property failed, status: %{public}d", status);
        return false;
    }
    return true;
}

napi_value CreateJsExtensionContext(napi_env env, const std::shared_ptr<ExtensionContext>& context,
    std::shared_ptr<OHOS::AppExecFwk::AbilityInfo> abilityInfo)
{
    if (context == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null context");
        return nullptr;
    }
    HandleEscape handleEscape(env);
    napi_value object = CreateJsBaseContext(env, context);
    if (object == nullptr) {
        TAG_LOGE(AAFwkTag::CONTEXT, "null object");
        return nullptr;
    }
    auto configuration = context->GetConfiguration();
    if (configuration != nullptr) {
        napi_set_named_property(env, object, "config", CreateJsConfiguration(env, *configuration));
    }

    auto hapModuleInfo = context->GetHapModuleInfo();
    if (abilityInfo && abilityInfo->applicationInfo.bundleType == AppExecFwk::BundleType::APP_PLUGIN) {
        context->InitPluginExtensionInfo(abilityInfo, context->GetBundleName());
    }
    auto pluginExtensionInfo = context->GetPluginExtensionInfo();
    if (abilityInfo && hapModuleInfo) {
        if (pluginExtensionInfo && pluginExtensionInfo->bundleName == abilityInfo->bundleName
            && pluginExtensionInfo->name == abilityInfo->name) {
            napi_set_named_property(env, object, "pluginExtensionInfo",
                CreateJsExtensionAbilityInfo(env, *pluginExtensionInfo));
        } else {
            auto isExist = [&abilityInfo](const AppExecFwk::ExtensionAbilityInfo& info) {
                TAG_LOGD(AAFwkTag::CONTEXT, "%{public}s, %{public}s", info.bundleName.c_str(), info.name.c_str());
                return info.bundleName == abilityInfo->bundleName && info.name == abilityInfo->name;
            };
            auto infoIter = std::find_if(
                hapModuleInfo->extensionInfos.begin(), hapModuleInfo->extensionInfos.end(), isExist);
            if (infoIter == hapModuleInfo->extensionInfos.end()) {
                TAG_LOGE(AAFwkTag::CONTEXT, "set extensionAbilityInfo fail");
            } else {
                napi_set_named_property(env, object, "extensionAbilityInfo",
                    CreateJsExtensionAbilityInfo(env, *infoIter));
            }
        }
    }

    std::string type = "ExtensionContext";
    napi_set_named_property(env, object, "contextType", CreateJsValue(env, type));

    return handleEscape.Escape(object);
}
} // namespace AbilityRuntime
} // namespace OHOS
