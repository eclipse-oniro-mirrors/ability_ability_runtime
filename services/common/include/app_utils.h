/*
 * Copyright (c) 2023-2026 Huawei Device Co., Ltd.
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

#ifndef OHOS_ABILITY_RUNTIME_APP_UTILS_H
#define OHOS_ABILITY_RUNTIME_APP_UTILS_H

#include <mutex>
#include <string>

#include "nocopyable.h"

namespace OHOS {
namespace AAFwk {
constexpr const int32_t DEFAULT_MAX_EXT_PER_PROC = 10;
constexpr const int32_t DEFAULT_MAX_EXT_PER_DEV = 100;
constexpr const int32_t DEFAULT_INVALID_VALUE = -1;
constexpr const int32_t DEFAULT_MAX_CHILD_PROCESS = 0;
template<typename T>
class DeviceConfiguration {
public:
    bool isLoaded = false;
    T value;
};

/**
 * @class AppUtils
 * provides app utils.
 */
class AppUtils {
public:
    /**
     * GetInstance, get an instance of AppUtils.
     *
     * @return An instance of AppUtils.
     */
    static AppUtils &GetInstance();

    static void ForbidStartCallback(const char *key, const char *, void *);

    /**
     * AppUtils, destructor.
     *
     */
    ~AppUtils();

    /**
     * IsLauncher, check if it is a launcher.
     *
     * @param bundleName The bundle name.
     * @return Whether it is a launcher.
     */
    bool IsLauncher(const std::string &bundleName) const;

    /**
     * IsLauncherAbility, check if it is a launcher ability.
     *
     * @param abilityName The ability name.
     * @return Whether it is a launcher ability.
     */
    bool IsLauncherAbility(const std::string &abilityName) const;

    /**
     * IsInheritWindowSplitScreenMode, check if it is inherit window split screen mode.
     *
     * @return Whether it is inherit window split screen mode.
     */
    bool IsInheritWindowSplitScreenMode();

    /**
     * IsSupportAncoApp, check if it supports anco app.
     *
     * @return Whether it supports anco app.
     */
    bool IsSupportAncoApp();

    /**
     * GetTimeoutUnitTimeRatio, get timeout unit time ratio.
     *
     * @return Timeout unit time ratio.
     */
    int32_t GetTimeoutUnitTimeRatio();

    /**
     * IsSelectorDialogDefaultPossion, check if selector dialog is on the default position.
     *
     * @return Whether selector dialog is on the default position.
     */
    bool IsSelectorDialogDefaultPossion();

    /**
     * IsStartSpecifiedProcess, check whether or not to start specified process.
     *
     * @return Whether or not to start specified process.
     */
    bool IsStartSpecifiedProcess();

    /**
     * IsUseMultiRenderProcess, check whether uses multi-render process.
     *
     * @return Whether uses multi-render process.
     */
    bool IsUseMultiRenderProcess();

    /**
     * IsLimitMaximumOfRenderProcess, check limit maximum of render process.
     *
     * @return Whether limit maximum of render process.
     */
    bool IsLimitMaximumOfRenderProcess();

    /**
     * IsGrantPersistUriPermission, check whether to grant persist uri permission.
     *
     * @return Whether to grant persist uri permission.
     */
    bool IsGrantPersistUriPermission();

    /**
     * IsSupportGrantUriPermission, check whether to grant temp uri permission, default true.
     *
     * @return Whether to grant temp uri permission.
     */
    bool IsSupportGrantUriPermission();

    /**
     * IsStartOptionsWithAnimation, check whether the start options have animation.
     *
     * @return Whether the start options have animation.
     */
    bool IsStartOptionsWithAnimation();

    /**
     * IsSupportBlockAllAppStart, check whether the BlockAllAppStart interceptor is supported.
     *
     * @return Whether the BlockAllAppStart interceptor is supported.
     */
    bool IsSupportBlockAllAppStart();

    /**
     * IsSupportStartAbilities, check whether the StartUIAbilities API is supported.
     *
     * @return Whether the StartUIAbilities API is supported.
     */
    bool IsSupportStartAbilities();

    /**
     * IsStartOptionsWithAnimation, check whether it is a multi-process model.
     *
     * @return Whether it is a multi-process model.
     */
    bool IsMultiProcessModel();

    /**
     * Allow starting child process in pc-type app
     *
     * @return allow or not allow
     */
    bool AllowChildProcessInMultiProcessFeatureApp();

    /**
     * IsStartOptionsWithProcessOptions, check whether the start options have process options.
     *
     * @return Whether the start options have process options.
     */
    bool IsStartOptionsWithProcessOptions();

    /**
     * EnableMoveUIAbilityToBackgroundApi, enable move ui-ability to background api.
     *
     * @return Whether the enable move ui-ability to background api is successful.
     */
    bool EnableMoveUIAbilityToBackgroundApi();

    /**
     * IsLaunchEmbededUIAbility, check if it is to launch embedded ui-ability.
     *
     * @return Whether it is to launch embedded ui-ability.
     */
    bool IsLaunchEmbededUIAbility();

    /**
     * IsSupportNativeChildProcess, check if it supports native child process.
     *
     * @return Whether it supports native child process.
     */
    bool IsSupportNativeChildProcess();

    /**
     * IsSupportMultiInstance, check if the multi-instance feature takes effect.
     * The feature requires the multi-instance switch enabled, and for devices
     * supporting window pc mode switch, the device must be in pc mode.
     *
     * @return Whether the multi-instance feature takes effect.
     */
    bool IsSupportMultiInstance();

    /**
     * IsSupportWindowPcModeSwitch, check if the device supports window pc mode switch.
     * The value is loaded from the system parameter once and cached.
     *
     * @return Whether the device supports window pc mode switch.
     */
    bool IsSupportWindowPcModeSwitch();

    /**
     * IsPcMode, check if the device is currently in pc mode.
     * The value is read from the system parameter on each call and is not cached,
     * so that a device form switch takes effect immediately.
     *
     * @return Whether the device is currently in pc mode.
     */
    bool IsPcMode();

    /**
     * IsPcModeSatisfied, check if the pc mode constraint is satisfied.
     * For devices supporting window pc mode switch, the device must be in pc mode;
     * for devices not supporting the switch, the constraint is always satisfied.
     *
     * @return Whether the pc mode constraint is satisfied.
     */
    bool IsPcModeSatisfied();

    /**
     * IsAllowResidentInExtremeMemory, check if it allows resident in extrem low memory.
     *
     * @param bundleName The bundle name.
     * @param abilityName The ability name.
     * @return Whether it allows resident in extrem low memory.
     */
    bool IsAllowResidentInExtremeMemory(const std::string& bundleName, const std::string& abilityName = "");

    /**
     * IsAllowNativeChildProcess, check if it allows native child process.
     *
     * @param appIdentifier The app identifier.
     * @return Whether it allows native child process.
     */
    bool IsAllowNativeChildProcess(const std::string &appIdentifier);

    /**
     * ReloadAllowNativeChildProcessApps, reload allow native child process apps from the local param path,
     * falling back to CCM if the local param is absent. Thread-safe.
     */
    void ReloadAllowNativeChildProcessApps();

    /**
     * GetLimitMaximumExtensionsPerProc, get limit max extensions per proc.
     *
     * @return Limit max extensions per proc.
     */
    int32_t GetLimitMaximumExtensionsPerProc();

    /**
     * IsBigMemoryUnrelatedKeepAliveProc, check if it refuses resident in memory quick kill.<unnamed>
     *
     * @param bundleName The bundle name.
     */
    bool IsBigMemoryUnrelatedKeepAliveProc(const std::string &bundleName);

    /**
     * IsRequireBigMemoryProcess, check if it requires big memory.
     *
     * @param bundleName The bundle name.
     */
    bool IsRequireBigMemoryProcess(const std::string &bundleName);

    /**
     * GetLimitMaximumExtensionsPerDevice, get limit max extensions per device.
     *
     * @return Limit max extensions per device.
     */
    int32_t GetLimitMaximumExtensionsPerDevice();

    /**
     * GetCacheExtensionTypeList, get cache extension type list.
     *
     * @return Cache extension type list.
     */
    std::string GetCacheExtensionTypeList();

    /**
     * IsSystemReasonMessage, get param of anco app identifier.
     *
     * @return identifiers.
     */
    std::string GetAncoAppIdentifiers();

    /**
     * GetBrokerDelegateBundleName, get broker delegate bundle name.
     *
     * @return Broker delegate bundle name.
     */
    std::string GetBrokerDelegateBundleName();

    /**
     * GetCollaboratorBrokerUID, get collaborator broker id.
     *
     * @return Collaborator broker id.
     */
    int32_t GetCollaboratorBrokerUID();

    /**
     * GetCollaboratorBrokerReserveUID, get collaborator broker reserve uid.
     *
     * @return Collaborator broker reserve uid.
     */
    int32_t GetCollaboratorBrokerReserveUID();

    /**
     * MaxChildProcess, get max child process.
     *
     * @return Max child process.
     */
    int32_t MaxChildProcess();

    /**
     * MaxMultiProcessFeatureChildProcess, get max child process of multi process feature app.
     *
     * @return Max child process count.
     */
    int32_t MaxMultiProcessFeatureChildProcess();

    /**
     * GetMigrateClientBundleName, get migrate client bundle name.
     *
     * @return Migrate client bundle name.
     */
    std::string GetMigrateClientBundleName();

    /**
     * IsConnectSupportCrossUser, check if it support cross-user.
     *
     * @return Whether it supports cross-user.
     */
    bool IsConnectSupportCrossUser();

    /**
     * IsSupportAppServiceExtension, check if it support app service extension.
     *
     * @return Whether it supports app service extension.
     */
    bool IsSupportAppServiceExtension();

    /**
     * IsAppServiceFullCapability, check if full app service extension capability is enabled.
     *
     * @return Whether full app service extension capability is enabled. Defaults to false.
     */
    bool IsAppServiceFullCapability();

    /**
     * IsPrepareTerminateEnabled, check if it supports prepare terminate.
     *
     * @return Whether it supports prepare terminate.
     */
    bool IsPrepareTerminateEnabled();

    /**
     * IsCacheExtensionAbilityByList, check if it allows cache extension ability by list.
     *
     * @param bundleName The bundle name.
     * @param abilityName The ability name.
     * @return Whether it allows cache extensionability.
     */
    bool IsCacheExtensionAbilityByList(const std::string& bundleName, const std::string& abilityName);

    /**
     * IsSystemReasonMessage, check if it supports launch reason message.
     *
     * @param reasonMessage The launch reason message.
     * @return Whether it supports launch reason message.
     */
    bool IsSystemReasonMessage(const std::string &reasonMessage);

    bool InResidentWhiteList(const std::string &bundleName);

    const std::vector<std::string> &GetResidentWhiteList();

    bool InOnNewProcessEnableList(const std::string &bundleName);

    bool IsPreloadApplicationEnabled();

    bool IsForbidStart();

    bool IsRescueMode();

    bool IsSupportRestartAppWithWindow();

    bool IsSupportAllowDebugPermission();

    bool IsStartUIAbilityInCurrentProcess();

    bool IsSupportModularObjectExtension();

    bool IsAutoStartupSupported();

    bool IsProductAppbootSettingEnabled();

    void LoadAppTransferList();

    bool InAppTransferList(const std::string &bundleName);

    bool IsHybridSpawnUnified();

    /**
     * IsSupportNativeUIAbility, check if it supports native UI ability.
     *
     * @return Whether it supports native UI ability.
     */
    bool IsSupportNativeUIAbility();

    bool IsSupportDelayedProcessExit();

    /**
     * IsBopdOrRescueMode, check if system is in bopd or rescue mode.
     *
     * @return Whether system is in bopd or rescue mode.
     */
    bool IsBopdOrRescueMode();

private:
    /**
     * LoadResidentProcessInExtremeMemory, load resident process in extreme low memory.
     *
     */
    void LoadResidentProcessInExtremeMemory();

    /**
     * LoadAllowNativeChildProcessApps, load allow native child process apps.
     *
     */
    void LoadAllowNativeChildProcessApps();

    /**
     * LoadAllowNativeChildProcessAppsLocal, load allow native child process apps from the local param path,
     * falling back to LoadAllowNativeChildProcessApps (CCM) if local is absent. Caller must hold lock.
     */
    void LoadAllowNativeChildProcessAppsLocal();

    /**
     * ParseAllowAppsJsonFromPath, parse allow native child process app identifiers from a direct file path.
     *
     * @param path The direct file path.
     * @param out The parsed identifiers, only modified on success.
     * @return Whether parsing succeeded.
     */
    static bool ParseAllowAppsJsonFromPath(const std::string &path, std::vector<std::string> &out);

    /**
     * IsCacheAbilityEnabled, check cache ability parameter switch.
     *
     */
    bool IsCacheAbilityEnabled();

     /**
     * LoadCacheAbilityList, load cache ability list from file.
     *
     */
    void LoadCacheAbilityList();

    /**
     * LoadProcessProhibitedFromRestarting, load process prohibited in big memory.
     *
     */
    void LoadProcessProhibitedFromRestarting();

    /**
     * LoadRequireBigMemoryApp, load app name that require big memory.
     *
     */
    void LoadRequireBigMemoryApp();

    /**
     * LoadResidentWhiteList, load resident white list.
     *
     */
    void LoadResidentWhiteList();

    /**
     * LoadOnNewProcessEnableList, load on new process enable list.
     *
     */
    void LoadOnNewProcessEnableList();

    /**
     * IsBopdMode, check bopd mode.
     *
     */
    bool IsBopdMode();

    /**
     * AppUtils, private constructor.
     *
     */
    AppUtils();

    volatile bool isSceneBoard_ = false;
    volatile DeviceConfiguration<bool> isInheritWindowSplitScreenMode_ = {false, true};
    volatile DeviceConfiguration<bool> isSupportAncoApp_ = {false, false};
    volatile DeviceConfiguration<int32_t> timeoutUnitTimeRatio_ = {false, 1};
    volatile DeviceConfiguration<bool> isSelectorDialogDefaultPossion_ = {false, true};
    volatile DeviceConfiguration<bool> isStartSpecifiedProcess_ = {false, false};
    volatile DeviceConfiguration<bool> isUseMultiRenderProcess_ = {false, true};
    volatile DeviceConfiguration<bool> isLimitMaximumOfRenderProcess_ = {false, true};
    volatile DeviceConfiguration<bool> isGrantPersistUriPermission_ = {false, false};
    volatile DeviceConfiguration<bool> isStartOptionsWithAnimation_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportBlockAllAppStart_ = {false, false};
    volatile DeviceConfiguration<bool> isMultiProcessModel_ = {false, false};
    volatile DeviceConfiguration<bool> allowChildProcessInMultiProcessFeatureApp_ = {false, false};
    volatile DeviceConfiguration<bool> isStartOptionsWithProcessOptions_ = {false, false};
    volatile DeviceConfiguration<bool> enableMoveUIAbilityToBackgroundApi_ = {false, true};
    volatile DeviceConfiguration<bool> isLaunchEmbededUIAbility_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportNativeChildProcess_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportMultiInstance_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportWindowPcModeSwitch_ = {false, false};
    std::mutex isConnectSupportCrossUserMutex_;
    volatile DeviceConfiguration<bool> isConnectSupportCrossUser_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportAppServiceExtension_ = {false, false};
    std::mutex appServiceFullCapabilityMutex_;
    DeviceConfiguration<bool> appServiceFullCapability_ = {false, false};
    volatile DeviceConfiguration<bool> isGrantTempUriPermission_ = {false, true};
    volatile DeviceConfiguration<bool> isSupportStartAbilities_ = {false, false};
    volatile DeviceConfiguration<bool> isPreloadApplicationEnabled_ = {false, false};
    volatile DeviceConfiguration<bool> isForbidStart_ = {true, false};
    volatile DeviceConfiguration<bool> isRescueMode_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportRestartAppWithWindow_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportAllowDebugPermission_ = {false, false};
    volatile DeviceConfiguration<bool> isStartUIAbilityInCurrentProcess_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportModularObjectExtension_ = {false, false};
    volatile DeviceConfiguration<bool> isAutoStartupSupported_ = {false, false};
    volatile DeviceConfiguration<bool> isProductAppbootSettingEnabled_ = {false, false};
    volatile DeviceConfiguration<bool> isHybridSpawnUnified_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportNativeUIAbility_ = {false, false};
    volatile DeviceConfiguration<bool> isSupportDelayedProcessExit_ = {false, false};
    volatile DeviceConfiguration<bool> isBopdOrRescueMode_ = {false, false};
    DeviceConfiguration<std::vector<std::pair<std::string, std::string>>>
        residentProcessInExtremeMemory_ = {false, {}};
    std::mutex residentProcessInExtremeMemoryMutex_;
    DeviceConfiguration<std::vector<std::string>> processProhibitedFromRestarting_ = {false, {}};
    std::mutex processProhibitedFromRestartingMutex_;
    DeviceConfiguration<std::vector<std::string>> requireBigMemoryApp_ = {false, {}};
    std::mutex requireBigMemoryAppMutex_;
    DeviceConfiguration<std::vector<std::string>>
        allowStartNativeProcessApps_ = {false, {}};
    std::mutex allowStartNativeProcessAppsMutex_;
    volatile DeviceConfiguration<int32_t> limitMaximumExtensionsPerProc_ = {false, DEFAULT_MAX_EXT_PER_PROC};
    volatile DeviceConfiguration<int32_t> limitMaximumExtensionsPerDevice_ = {false, DEFAULT_MAX_EXT_PER_DEV};
    DeviceConfiguration<std::string> brokerDelegateBundleName_ = {false, ""};
    volatile DeviceConfiguration<int32_t> collaboratorBrokerUid_ = {false, DEFAULT_INVALID_VALUE};
    volatile DeviceConfiguration<int32_t> collaboratorBrokerReserveUid_ = {false, DEFAULT_INVALID_VALUE};
    volatile DeviceConfiguration<int32_t> maxChildProcess_ = {false, DEFAULT_MAX_CHILD_PROCESS};
    volatile DeviceConfiguration<int32_t> maxMultiProcessFeatureChildProcess_ = {false, DEFAULT_MAX_CHILD_PROCESS};
    DeviceConfiguration<std::string> migrateClientBundleName_ = {true, "com.huwei.hmos.migratecilent"};
    std::mutex cacheAbilityListMutex_;
    DeviceConfiguration<std::vector<std::pair<std::string, std::string>>>
        cacheAbilityList_ = {false, {}};
    DeviceConfiguration<std::vector<std::string>> residentWhiteList_ = {false, {}};
    std::mutex residentWhiteListMutex_;
    DeviceConfiguration<std::vector<std::string>> onNewProcessEnableList_ = {false, {}};
    std::mutex onNewProcessEnableListMutex_;
    DeviceConfiguration<std::vector<std::string>> appTransferList_ = {false, {}};
    std::mutex appTransferListMutex_;
    DISALLOW_COPY_AND_MOVE(AppUtils);
};
}  // namespace AAFwk
}  // namespace OHOS
#endif  // OHOS_ABILITY_RUNTIME_APP_UTILS_H
