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

#include "support_system_ability_permission.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <limits>
#include <set>

#include "hilog_tag_wrapper.h"
#include "ipc_skeleton.h"
#include "nlohmann/json.hpp"

namespace OHOS {
namespace AAFwk {
namespace SupportSystemAbilityPermission {
namespace {
constexpr const char* AMS_SERVICE_CONFIG_FILE_PATH = "/system/etc/ams_service_config.json";
constexpr const char* SUPPORTED_SA_CALL_UIDS_KEY = "supportedSaCallUids";

// Default fallback of the supported system ability call uid whitelist
const std::set<int32_t> DEFAULT_SUPPORTED_SA_CALL_UIDS = {
    1002, 1003, 1004, 1007, 1010, 1013, 1014, 1016, 1017, 1019, 1021, 1022, 1023, 1024, 1027, 1028,
    1029, 1032, 1036, 1037, 1043, 1047, 1048, 1065, 1077, 1080, 1088, 1089, 1097, 1098, 1100, 1101,
    1102, 1103, 1112, 1113, 1114, 1115, 1201, 1202, 1250, 2001, 3001, 3006, 3007, 3009, 3010, 3011,
    3012, 3013, 3019, 3020, 3021, 3022, 3023, 3024, 3025, 3026, 3027, 3028, 3029, 3030, 3031, 3032,
    3033, 3034, 3035, 3036, 3037, 3038, 3039, 3040, 3041, 3042, 3043, 3044, 3045, 3047, 3048, 3049,
    3053, 3056, 3058, 3059, 3060, 3061, 3062, 3064, 3065, 3068, 3070, 3071, 3072, 3073, 3074, 3075,
    3077, 3079, 3080, 3081, 3085, 3090, 3093, 3094, 3095, 3096, 3097, 3100, 3101, 3127, 3333, 3350,
    3500, 3508, 3510, 3520, 3522, 3815, 3816, 3817, 3818, 3819, 3820, 3821, 3822, 3824, 4444, 4998,
    4999, 5000, 5001, 5003, 5004, 5005, 5006, 5007, 5200, 5201, 5206, 5300, 5520, 5522, 5524, 5525,
    5526, 5530, 5535, 6000, 6066, 6100, 6101, 6253, 6254, 6255, 6256, 6257, 6258, 6259, 6260, 6261,
    6262, 6263, 6264, 6265, 6266, 6267, 6268, 6666, 6667, 6696, 6699, 6700, 6701, 7000, 7001, 7002,
    7003, 7005, 7006, 7007, 7008, 7009, 7010, 7012, 7013, 7015, 7016, 7018, 7021, 7022, 7025, 7027,
    7028, 7030, 7031, 7032, 7033, 7035, 7036, 7055, 7056, 7058, 7072, 7080, 7099, 7101, 7111, 7119,
    7120, 7123, 7140, 7166, 7200, 7211, 7212, 7224, 7234, 7259, 7336, 7337, 7338, 7339, 7340, 7342,
    7343, 7344, 7352, 7356, 7391, 7444, 7445, 7500, 7508, 7518, 7555, 7558, 7654, 7655, 7700, 7710,
    7748, 7777, 7778, 7779, 7780, 7789, 7799, 7811, 7812, 7851, 7878, 7886, 7890, 7958, 7992, 7993,
    7994, 7995, 7999, 8000, 8002, 8020, 8030, 8050, 8064, 8100, 8666, 8668, 8866, 8879, 8888, 9998,
    10000};

constexpr std::array SUPPORTED_KILL_UIDS{1111, 1096, 1003, 5523, 7345, 7655, 1202};

bool ParseSupportedSaCallUids(const nlohmann::json& config, std::set<int32_t>& parsedUids)
{
    if (!config.contains(SUPPORTED_SA_CALL_UIDS_KEY)) {
        TAG_LOGW(AAFwkTag::DEFAULT, "supportedSaCallUids is not configured, use default");
        return false;
    }
    const nlohmann::json& uidsJson = config.at(SUPPORTED_SA_CALL_UIDS_KEY);
    if (uidsJson.is_null() || !uidsJson.is_array()) {
        TAG_LOGE(AAFwkTag::DEFAULT, "supportedSaCallUids is not an array, use default");
        return false;
    }
    for (const auto& uid : uidsJson) {
        if (!uid.is_number_integer()) {
            TAG_LOGE(AAFwkTag::DEFAULT, "supportedSaCallUids contains non-integer value, use default");
            return false;
        }
        int64_t uidValue = uid.get<int64_t>();
        if (uidValue <= 0 || uidValue > std::numeric_limits<int32_t>::max()) {
            TAG_LOGE(AAFwkTag::DEFAULT, "supportedSaCallUids contains out-of-range uid, use default");
            return false;
        }
        parsedUids.insert(static_cast<int32_t>(uidValue));
    }
    return true;
}

const std::set<int32_t>& GetSupportedSaCallUids()
{
    // The whitelist is loaded once per process on first use. Pushing an updated
    // ams_service_config.json takes effect after the service process restarts.
    static const std::set<int32_t> supportedSaCallUids = []() {
        std::set<int32_t> parsedUids;
        std::ifstream inFile;
        inFile.open(AMS_SERVICE_CONFIG_FILE_PATH, std::ios::in);
        if (!inFile.is_open()) {
            TAG_LOGW(AAFwkTag::DEFAULT, "can not open %{public}s, use default", AMS_SERVICE_CONFIG_FILE_PATH);
            return DEFAULT_SUPPORTED_SA_CALL_UIDS;
        }
        nlohmann::json config;
        config = nlohmann::json::parse(inFile, nullptr, false);
        inFile.close();
        if (config.is_discarded()) {
            TAG_LOGE(AAFwkTag::DEFAULT, "ams_service_config.json is invalid, use default");
            return DEFAULT_SUPPORTED_SA_CALL_UIDS;
        }
        if (ParseSupportedSaCallUids(config, parsedUids)) {
            TAG_LOGI(AAFwkTag::DEFAULT, "load supportedSaCallUids success, size: %{public}zu",
                parsedUids.size());
            return parsedUids;
        }
        return DEFAULT_SUPPORTED_SA_CALL_UIDS;
    }();
    return supportedSaCallUids;
}
}  // namespace

bool IsSupportSaCallPermission()
{
    int32_t callingUid = static_cast<int32_t>(IPCSkeleton::GetCallingUid());
    TAG_LOGD(AAFwkTag::DEFAULT, "call IsSupportSaCallPermission, CallingUid: %{public}d", callingUid);
    bool hasSaCallPermission =  GetSupportedSaCallUids().count(callingUid) > 0;
    return hasSaCallPermission;
}

bool IsSupportSaKillPermission()
{
    TAG_LOGD(AAFwkTag::DEFAULT, "call IsSupportSaKillPermission, CallingUid: %{public}d", IPCSkeleton::GetCallingUid());
    bool hasSaKillPermission =
        std::find(SUPPORTED_KILL_UIDS.begin(), SUPPORTED_KILL_UIDS.end(), IPCSkeleton::GetCallingUid()) !=
        SUPPORTED_KILL_UIDS.end();
    return hasSaKillPermission;
}
}  // namespace SupportSystemAbilityPermission
}  // namespace AAFwk
}  // namespace OHOS
