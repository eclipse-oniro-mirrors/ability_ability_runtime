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

#include "insight_intent_execute_manager.h"
#include "json_safe_util.h"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <new>
#include <unordered_map>

#include "ability_config.h"
#include "ability_util.h"
#include "ability_manager_errors.h"
#include "accesstoken_kit.h"
#include "distributed_ability_runtime/distributed_client.h"
#include "extract_insight_intent_profile.h"
#include "ffrt.h"
#include "app_scheduler.h"
#include "hilog_tag_wrapper.h"
#include "in_process_call_wrapper.h"
#include "insight_intent_execute_callback_interface.h"
#include "insight_intent_db_cache.h"
#include "insight_intent_utils.h"
#include "permission_verification.h"
#include "want_params_wrapper.h"
#include "time_util.h"
#include "res_sched_util.h"
#include "nlohmann/json.hpp"

namespace OHOS {
namespace AAFwk {
using AppExecFwk::InsightIntentParam;
using AppExecFwk::ParamType;

namespace {
constexpr size_t INSIGHT_INTENT_EXECUTE_RECORDS_MAX_SIZE = 256;
// Sticky cancel marks: bounded, with a short TTL so a stale mark cannot reject
// an unrelated future execution that reuses a signalId.
constexpr int64_t STICKY_CANCEL_MARK_TTL_MS = 10000;
constexpr size_t STICKY_CANCEL_MARK_MAX_SIZE = 1024;
constexpr char EXECUTE_INSIGHT_INTENT_PERMISSION[] = "ohos.permission.EXECUTE_INSIGHT_INTENT";
constexpr char ACCESS_PUBLIC_FUNCTION_PERMISSION[] = "ohos.permission.ACCESS_PUBLIC_FUNCTION";
constexpr char PERMISSION_GET_BUNDLE_INFO_PRIVILEGED[] = "ohos.permission.GET_BUNDLE_INFO_PRIVILEGED";
constexpr const char *KEY_INTERACTION_INFO = "interactionInfo";
constexpr int32_t OPERATION_DURATION = 10000;
constexpr int32_t DYING_CALLBACK_DELAY_MS = 100;
constexpr int64_t MICROSECONDS_PER_MILLISECOND = 1000;

ParamType StringToParamType(const std::string &typeStr)
{
    static const std::unordered_map<std::string, ParamType> typeMapping = {
        {"string", ParamType::STRING},
        {"number", ParamType::NUMBER},
        {"integer", ParamType::INTEGER},
        {"boolean", ParamType::BOOLEAN},
        {"object", ParamType::OBJECT},
        {"array", ParamType::ARRAY}
    };
    auto it = typeMapping.find(typeStr);
    return (it != typeMapping.end()) ? it->second : ParamType::UNKNOWN;
}

void GetMethodParamRequiredList(const nlohmann::json &jsonObj, std::vector<std::string> &requiredList)
{
    if (!jsonObj.contains("required") || !jsonObj["required"].is_array()) {
        return;
    }
    for (const auto &item : jsonObj["required"]) {
        if (item.is_string()) {
            requiredList.emplace_back(item.get<std::string>());
        }
    }
}

void GetMethodParamTypeMap(const nlohmann::json &jsonObj, std::unordered_map<std::string, ParamType> &typeMap)
{
    if (!jsonObj.contains("properties") || !jsonObj["properties"].is_object()) {
        return;
    }
    const auto &properties = jsonObj["properties"];
    for (auto it = properties.begin(); it != properties.end(); ++it) {
        if (!it.value().is_object() || !it.value().contains("type") || !it.value()["type"].is_string()) {
            typeMap[it.key()] = ParamType::UNKNOWN;
            continue;
        }
        typeMap[it.key()] = StringToParamType(it.value()["type"].get<std::string>());
    }
}

bool GetMethodParamNamesFromSchema(const std::vector<std::string> &methodParams, const std::string &parameters,
    std::vector<std::string> &encodedMethodParams)
{
    encodedMethodParams.clear();
    encodedMethodParams.reserve(methodParams.size());
    std::unordered_map<std::string, ParamType> typeMap;
    std::vector<std::string> requiredList;
    if (!parameters.empty()) {
        nlohmann::json jsonObj;
        if (!AbilityRuntime::SafeParse(parameters, jsonObj) || !jsonObj.is_object()) {
            TAG_LOGW(AAFwkTag::INTENT, "parameters parse failed or not object");
        } else {
            GetMethodParamTypeMap(jsonObj, typeMap);
            GetMethodParamRequiredList(jsonObj, requiredList);
        }
    }
    for (const auto &methodParamName : methodParams) {
        InsightIntentParam methodParamInfo;
        methodParamInfo.paramName = methodParamName;
        auto typeIt = typeMap.find(methodParamName);
        if (typeIt != typeMap.end()) {
            methodParamInfo.type = typeIt->second;
        }
        methodParamInfo.isRequired = std::find(requiredList.begin(), requiredList.end(), methodParamName) !=
            requiredList.end();
        encodedMethodParams.emplace_back(EncodeMethodParam(methodParamInfo));
    }
    return true;
}
}
using namespace AppExecFwk;
using InsightIntentType = AbilityRuntime::InsightIntentType;
using ExtractInsightIntentInfo = AbilityRuntime::ExtractInsightIntentInfo;
using InsightIntentPageInfo = AbilityRuntime::InsightIntentPageInfo;
using InsightIntentFunctionInfo = AbilityRuntime::InsightIntentFunctionInfo;
using InsightIntentEntryInfo = AbilityRuntime::InsightIntentEntryInfo;
void InsightIntentExecuteRecipient::OnRemoteDied(const wptr<OHOS::IRemoteObject> &remote)
{
    TAG_LOGD(AAFwkTag::INTENT, "InsightIntentExecuteRecipient OnRemoteDied, %{public}" PRIu64, intentId_);
    auto object = remote.promote();
    if (object == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null object");
        return;
    }
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->RemoteDied(intentId_);
}

void InsightIntentCancelListenerRecipient::OnRemoteDied(const wptr<OHOS::IRemoteObject> &remote)
{
    TAG_LOGD(AAFwkTag::INTENT, "InsightIntentCancelListenerRecipient OnRemoteDied, %{public}" PRIu64, intentId_);
    auto object = remote.promote();
    if (object == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null object");
        return;
    }
    DelayedSingleton<InsightIntentExecuteManager>::GetInstance()->OnCancelListenerDied(intentId_);
}

InsightIntentExecuteManager::InsightIntentExecuteManager() = default;

InsightIntentExecuteManager::~InsightIntentExecuteManager() = default;

int32_t InsightIntentExecuteManager::CheckAndUpdateParam(uint64_t key, const sptr<IRemoteObject> &callerToken,
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param, const ExecuteParam &execParam)
{
    // System entry (invokeFunction / ExecuteIntent): keeps the original fail-closed
    // system-API gate. CheckCallerPermission returns ERR_NOT_SYSTEM_APP for a
    // non-system caller, which is the contract this entry must not break.
    std::string targetBundleName = (param != nullptr) ? param->bundleName_ : "";
    int32_t result = CheckCallerPermission(execParam.specifiedFullTokenId, execParam.callerBundleName,
        targetBundleName);
    if (result != ERR_OK) {
        return result;
    }
    if (!execParam.isDistributed && callerToken == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null callerToken");
        return ERR_INVALID_VALUE;
    }
    if (param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null param");
        return ERR_INVALID_VALUE;
    }
    if (param->bundleName_.empty() || param->moduleName_.empty() ||
        (!execParam.ignoreAbilityName && param->abilityName_.empty()) || param->insightIntentName_.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid param");
        return ERR_INVALID_VALUE;
    }
    return AcquireExecuteRecord(key, callerToken, param, execParam);
}

int32_t InsightIntentExecuteManager::CheckAndUpdatePublicParam(uint64_t key, const sptr<IRemoteObject> &callerToken,
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param, const ExecuteParam &execParam)
{
    // Public invoke entry (invokePublicFunction): the target intent must be
    // exported and the caller must hold ACCESS_PUBLIC_FUNCTION, then the caller
    // must present consent evidence (automation control access). These run before
    // the shared validation + record acquisition below.
    std::string targetBundleName = (param != nullptr) ? param->bundleName_ : "";
    std::string targetModuleName = (param != nullptr) ? param->moduleName_ : "";
    std::string targetIntentName = (param != nullptr) ? param->insightIntentName_ : "";
    int32_t targetUserId = (param != nullptr) ? param->userId_ : 0;
    int32_t result = CheckExportedIntentCallerPermission(
        targetBundleName, targetModuleName, targetIntentName, targetUserId);
    if (result != ERR_OK) {
        return result;
    }
    result = CheckConsentGranted(targetBundleName);
    if (result != ERR_OK) {
        return result;
    }
    if (!execParam.isDistributed && callerToken == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null callerToken");
        return ERR_INVALID_VALUE;
    }
    if (param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null param");
        return ERR_INVALID_VALUE;
    }
    if (param->bundleName_.empty() || param->moduleName_.empty() ||
        (!execParam.ignoreAbilityName && param->abilityName_.empty()) || param->insightIntentName_.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid param");
        return ERR_INVALID_VALUE;
    }
    return AcquireExecuteRecord(key, callerToken, param, execParam);
}

int32_t InsightIntentExecuteManager::AcquireExecuteRecord(uint64_t key, const sptr<IRemoteObject> &callerToken,
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    const ExecuteParam &execParam)
{
    TAG_LOGD(AAFwkTag::INTENT, "called, key: %{public}" PRIu64 ", intentId: %{public}" PRIu64,
        key, param->insightIntentId_);
    if (param->insightIntentId_ == 0 || execParam.isDistributed) {
        // Fresh record: AddRecord allocates a new id and stamps it into param->insightIntentId_.
        // A distributed relay carries the SOURCE device's execute-record id inside the want
        // (INSIGHT_INTENT_EXECUTE_PARAM_ID) that never exists in the local records_ map;
        // allocating fresh here is what keeps the distributed relay route alive.
        InsightIntentExecuteRecordParam addParam;
        addParam.key = key;
        addParam.callerToken = callerToken;
        addParam.bundleName = param->bundleName_;
        addParam.execParam = execParam;
        addParam.taskId = param->taskId_;
        addParam.initialState = InsightIntentExecuteState::EXECUTING;
        addParam.callerUid = param->callerUid_;
        addParam.signalId = param->signalId_;
        return AddRecord(addParam, param->insightIntentId_);
    }
    // Reuse the record pre-registered by PreRegisterIntentRecord: same bundle and
    // PENDING_CONSENT (promote) or EXECUTING (reuse); any other state is rejected.
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(param->insightIntentId_);
    if (it == records_.end() || it->second == nullptr ||
        it->second->bundleName != param->bundleName_) {
        TAG_LOGE(AAFwkTag::INTENT, "specified intentId not usable: %{public}" PRIu64,
            param->insightIntentId_);
        return ERR_INVALID_VALUE;
    }
    // Ownership gate: only the caller that pre-registered the record (the IPC caller
    // token id captured at AddRecord time) may promote or reuse it. Prevents a
    // third-party caller from consuming a consent record it does not own.
    if (it->second->callerTokenId != IPCSkeleton::GetCallingTokenID()) {
        TAG_LOGE(AAFwkTag::INTENT, "caller token mismatch, deny reuse, intentId: %{public}" PRIu64,
            param->insightIntentId_);
        return ERR_PERMISSION_DENIED;
    }
    if (it->second->state == InsightIntentExecuteState::PENDING_CONSENT) {
        // Promote the pre-registered record and fill key/taskId/callerToken that
        // were not available at pre-check time.
        it->second->state = InsightIntentExecuteState::EXECUTING;
        it->second->key = key;
        it->second->taskId = param->taskId_;
        it->second->callerUid = param->callerUid_;
        if (it->second->callerToken == nullptr && callerToken != nullptr) {
            it->second->callerToken = callerToken;
            it->second->deathRecipient = sptr<InsightIntentExecuteRecipient>::MakeSptr(param->insightIntentId_);
            callerToken->AddDeathRecipient(it->second->deathRecipient);
        }
        TAG_LOGI(AAFwkTag::INTENT, "promoted pre-registered record to EXECUTING, id: %{public}" PRIu64,
            param->insightIntentId_);
        return ERR_OK;
    }
    if (it->second->state == InsightIntentExecuteState::EXECUTING) {
        return ERR_OK;
    }
    TAG_LOGE(AAFwkTag::INTENT, "record in unexpected state: %{public}d, id: %{public}" PRIu64,
        static_cast<int>(it->second->state), param->insightIntentId_);
    return ERR_INVALID_VALUE;
}

int32_t InsightIntentExecuteManager::RegisterExecuteRecord(uint64_t key, const sptr<IRemoteObject> &callerToken,
    const std::string &bundleName, const ExecuteParam &execParam, uint64_t &intentId)
{
    TAG_LOGD(AAFwkTag::INTENT, "called, bundleName: %{public}s", bundleName.c_str());
    // Park in PENDING_CONSENT: queryable while the consent dialog shows, consumed only
    // after UpdateRecordState moves it to EXECUTING.
    InsightIntentExecuteRecordParam addParam;
    addParam.key = key;
    addParam.callerToken = callerToken;
    addParam.bundleName = bundleName;
    addParam.execParam = execParam;
    addParam.initialState = InsightIntentExecuteState::PENDING_CONSENT;
    return AddRecord(addParam, intentId);
}

int32_t InsightIntentExecuteManager::CheckAndUpdateWant(Want &want, ExecuteMode executeMode, int32_t userId,
    std::string callerBundleName)
{
    auto uriVec = want.GetStringArrayParam(AbilityConfig::PARAMS_STREAM);
    auto uriVecTemp = want.GetStringArrayParam(INSIGHT_INTENT_EXECUTE_PARAM_URI);
    uriVec.insert(uriVec.begin(), uriVecTemp.begin(), uriVecTemp.end());
    want.SetParam(AbilityConfig::PARAMS_STREAM, uriVec);
    auto myflags = want.GetIntParam(INSIGHT_INTENT_EXECUTE_PARAM_FLAGS, 0);
    myflags |= want.GetFlags();
    want.SetFlags(myflags);

    int32_t result = IsValidCall(want);
    if (result != ERR_OK) {
        return result;
    }
    uint64_t intentId = 0;
    ElementName elementName = want.GetElement();
    ExecuteParam execParam;
    execParam.callerBundleName = callerBundleName;
    InsightIntentExecuteRecordParam addParam;
    addParam.bundleName = want.GetBundleNameRef();
    addParam.execParam = execParam;
    result = AddRecord(addParam, intentId);
    if (result != ERR_OK) {
        return result;
    }

    std::string srcEntry;
    std::string arkTSMode;
    std::string intentName = want.GetStringParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME);
    std::string decoratorClass;
    auto ret = AbilityRuntime::InsightIntentUtils::GetSrcEntry(
        elementName, intentName, executeMode, srcEntry, &arkTSMode, DEFAULT_INVAL_VALUE, &decoratorClass);
    if (ret != ERR_OK || srcEntry.empty()) {
        TAG_LOGW(AAFwkTag::INTENT, "empty srcEntry");
        if (UpdateEntryDecoratorParams(want, executeMode, userId) != ERR_OK) {
            return ERR_INVALID_VALUE;
        }
        srcEntry = want.GetStringParam(INSIGHT_INTENT_SRC_ENTRANCE);
    }

    want.SetParam(INSIGHT_INTENT_SRC_ENTRY, srcEntry);
    want.SetParam(INSIGHT_INTENT_ARKTS_MODE, arkTSMode);
    if (!decoratorClass.empty()) {
        want.SetParam("ohos.insightIntent.decoratorClass", decoratorClass);
    }
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_ID, std::to_string(intentId));
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_MODE, executeMode);
    TAG_LOGD(AAFwkTag::INTENT, "check done. insightIntentId: %{public}" PRIu64, intentId);
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::UpdateEntryDecoratorParams(Want &want, ExecuteMode executeMode, int32_t userId)
{
    std::string intentName = want.GetStringParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME);
    ExtractInsightIntentInfo info;
    if (userId == DEFAULT_INVAL_VALUE) {
        userId = IPCSkeleton::GetCallingUid() / AppExecFwk::Constants::BASE_USER_RANGE;
    }
    DelayedSingleton<AbilityRuntime::InsightIntentDbCache>::GetInstance()->GetInsightIntentInfo(
        AbilityRuntime::IntentKey{want.GetBundleNameRef(), want.GetModuleNameRef(), intentName, userId}, info);
    if (info.genericInfo.decoratorType != AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY) {
        TAG_LOGW(AAFwkTag::INTENT, "decorator %{public}s misMatch", info.genericInfo.decoratorType.c_str());
        return ERR_INVALID_VALUE;
    }
    InsightIntentType type = InsightIntentType::DECOR_ENTRY;
    want.SetParam(INSIGHT_INTENT_DECORATOR_TYPE, static_cast<int>(type));
    std::string srcEntrance = info.decoratorFile;
    want.SetParam(INSIGHT_INTENT_SRC_ENTRANCE, srcEntrance);
    std::vector<ExecuteMode> supportModes = info.genericInfo.get<InsightIntentEntryInfo>().executeMode;
    TAG_LOGD(AAFwkTag::INTENT, "support mode size %{public}zu", supportModes.size());
    bool found = std::find(supportModes.begin(), supportModes.end(), executeMode) != supportModes.end();
    if (!found) {
        TAG_LOGE(AAFwkTag::INTENT, "execute mode mismatch");
        return ERR_INVALID_VALUE;
    }
    if (want.GetAbilityNameRef() != info.genericInfo.get<InsightIntentEntryInfo>().abilityName) {
        TAG_LOGE(AAFwkTag::INTENT, "ability name mismatch");
        return ERR_INVALID_VALUE;
    }
    return ERR_OK;
}

void InsightIntentExecuteManager::RecordStickyCancel(const std::string &signalId, InsightIntentCancelReason reason)
{
    if (signalId.empty()) {
        return;
    }
    int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    // Prune expired marks to keep the map bounded.
    auto it = stickyCanceledSignalIds_.begin();
    while (it != stickyCanceledSignalIds_.end()) {
        if (it->second.expireTimeMs <= nowMs) {
            it = stickyCanceledSignalIds_.erase(it);
        } else {
            ++it;
        }
    }
    // Bound the map size: evict the (arbitrarily) smallest-keyed entry when full.
    if (stickyCanceledSignalIds_.size() >= STICKY_CANCEL_MARK_MAX_SIZE) {
        stickyCanceledSignalIds_.erase(stickyCanceledSignalIds_.begin());
    }
    stickyCanceledSignalIds_[signalId] = StickyCancelMark { reason, nowMs + STICKY_CANCEL_MARK_TTL_MS };
}

bool InsightIntentExecuteManager::ConsumeStickyCancelLocked(const std::string &signalId)
{
    if (signalId.empty()) {
        return false;
    }
    auto it = stickyCanceledSignalIds_.find(signalId);
    if (it == stickyCanceledSignalIds_.end()) {
        return false;
    }
    int64_t expireTimeMs = it->second.expireTimeMs;
    stickyCanceledSignalIds_.erase(it);
    // A mark past its TTL is treated as absent.
    int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return expireTimeMs > nowMs;
}

int32_t InsightIntentExecuteManager::AddRecord(const InsightIntentExecuteRecordParam &param, uint64_t &intentId)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    // A cancel that arrived before this execute IPC must reject the execution
    // instead of letting it run (sticky mark consumption).
    if (ConsumeStickyCancelLocked(param.signalId)) {
        TAG_LOGW(AAFwkTag::INTENT, "execute rejected by sticky cancel, signalId: %{public}s",
            param.signalId.c_str());
        return INTENT_CANCELED;
    }
    // ExecuteIntent re-enters AddRecord via ExecuteIntentCommon with the same
    // signalId; reuse the already-created record instead of leaking a duplicate.
    // Re-check the state so a cancel that landed between the two AddRecord calls
    // rejects the follow-up instead of letting the intent run after it was already
    // settled as cancelled.
    if (!param.signalId.empty()) {
        auto idIt = signalIdToIntentId_.find(param.signalId);
        if (idIt != signalIdToIntentId_.end()) {
            intentId = idIt->second;
            auto recIt = records_.find(intentId);
            if (recIt == records_.end() || recIt->second == nullptr) {
                // Stale mapping (record already removed): drop it and fall through
                // to create a fresh record.
                signalIdToIntentId_.erase(idIt);
            } else if (recIt->second->state != InsightIntentExecuteState::EXECUTING) {
                // The record was already cancelled (cancel landed between the two
                // AddRecord calls): reject the follow-up instead of re-executing.
                TAG_LOGW(AAFwkTag::INTENT, "execute rejected, signal already cancelled, signalId: %{public}s",
                    param.signalId.c_str());
                return INTENT_CANCELED;
            } else {
                TAG_LOGD(AAFwkTag::INTENT, "reuse existing record, signalId: %{public}s, intentId: %{public}" PRIu64,
                    param.signalId.c_str(), intentId);
                return ERR_OK;
            }
        }
    }
    intentId = ++intentIdCount_;
    auto record = CreateExecuteRecord(param, intentId);

    // replace
    records_[intentId] = record;
    if (!param.signalId.empty()) {
        signalIdToIntentId_[param.signalId] = intentId;
    }
    EvictOverflowRecordLocked(intentId);
    return ERR_OK;
}

std::shared_ptr<InsightIntentExecuteRecord> InsightIntentExecuteManager::CreateExecuteRecord(
    const InsightIntentExecuteRecordParam &param, uint64_t intentId)
{
    auto record = std::make_shared<InsightIntentExecuteRecord>();
    record->key = param.key;
    record->state = param.initialState;
    record->callerToken = param.callerToken;
    record->bundleName = param.bundleName;
    record->callerBundleName = param.execParam.callerBundleName;
    record->callerTokenId = IPCSkeleton::GetCallingTokenID();
    record->isDistributed = param.execParam.isDistributed;
    record->deviceId = param.execParam.srcDeviceId;
    record->requestCode = param.execParam.requestCode;
    record->taskId = param.taskId;
    record->callerUid = param.callerUid;
    record->signalId = param.signalId;
    if (param.callerToken != nullptr) {
        record->deathRecipient = sptr<InsightIntentExecuteRecipient>::MakeSptr(intentId);
        param.callerToken->AddDeathRecipient(record->deathRecipient);
    }
    return record;
}

void InsightIntentExecuteManager::EvictOverflowRecordLocked(uint64_t intentId)
{
    if (intentId <= INSIGHT_INTENT_EXECUTE_RECORDS_MAX_SIZE) {
        return;
    }
    // Keep only the latest INSIGHT_INTENT_EXECUTE_RECORDS_MAX_SIZE records.
    auto oldIt = records_.find(intentId - INSIGHT_INTENT_EXECUTE_RECORDS_MAX_SIZE);
    if (oldIt != records_.end() && oldIt->second != nullptr) {
        auto &oldRecord = oldIt->second;
        if (oldRecord->callerToken != nullptr && oldRecord->deathRecipient != nullptr) {
            oldRecord->callerToken->RemoveDeathRecipient(oldRecord->deathRecipient);
        }
    }
    records_.erase(intentId - INSIGHT_INTENT_EXECUTE_RECORDS_MAX_SIZE);
}

int32_t InsightIntentExecuteManager::RemoveExecuteIntent(uint64_t intentId)
{
    std::string taskId;
    int64_t attributionId = 0;
    int32_t callerUid = 0;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        auto it = records_.find(intentId);
        if (it != records_.end() && it->second != nullptr) {
            taskId = it->second->taskId;
            attributionId = it->second->attributionId;
            callerUid = it->second->callerUid;
            if (!it->second->signalId.empty()) {
                signalIdToIntentId_.erase(it->second->signalId);
            }
        }
        records_.erase(intentId);
        TAG_LOGI(AAFwkTag::INTENT, "remove intentId: %{public}" PRIu64 ", records_ size: %{public}zu",
            intentId, records_.size());
    }
    // Every intent failure path funnels into this removal, so the attribution
    // unregister must live here as the single point: by this moment most
    // failures happened before SetTargetPid (attributionId 0 -> helper no-op,
    // the attribution was never registered), which is the expected safe net.
    UnregisterAttributedProcess(taskId, callerUid, attributionId);
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::RemoveExecuteRecordIfCaller(uint64_t intentId)
{
    TAG_LOGD(AAFwkTag::INTENT, "called, intentId: %{public}" PRIu64, intentId);
    // Ownership gate: drop only the record the caller pre-registered (caller token
    // id must match the token id captured at AddRecord time).
    uint32_t callerTokenId = IPCSkeleton::GetCallingTokenID();
    std::string taskId;
    int64_t attributionId = 0;
    int32_t callerUid = 0;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        auto it = records_.find(intentId);
        if (it == records_.end() || it->second == nullptr) {
            return ERR_OK;  // already cleaned / never existed
        }
        if (it->second->callerTokenId != callerTokenId) {
            TAG_LOGE(AAFwkTag::INTENT, "caller token mismatch, deny remove, intentId: %{public}" PRIu64,
                intentId);
            return ERR_PERMISSION_DENIED;
        }
        taskId = it->second->taskId;
        attributionId = it->second->attributionId;
        callerUid = it->second->callerUid;
        records_.erase(intentId);
        TAG_LOGI(AAFwkTag::INTENT, "caller removed own record, intentId: %{public}" PRIu64
            ", records_ size: %{public}zu", intentId, records_.size());
    }
    UnregisterAttributedProcess(taskId, callerUid, attributionId);
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::ExecuteIntentDone(uint64_t intentId, int32_t resultCode,
    const AppExecFwk::InsightIntentExecuteResult &result, int32_t callerUid, uint32_t accessToken)
{
    TAG_LOGI(AAFwkTag::INTENT, "execute start, intentId: %{public}" PRIu64 ", resultCode: %{public}d",
        intentId, resultCode);
    // Attribution to unregister once the record is finalized: captured under the lock,
    // the unregister IPC itself runs outside mutex_ (same pattern as SetTargetPid and
    // RemoveExecuteIntent) because UnregisterAttributedProcess delegates to appmgr via
    // the AppScheduler IPC channel.
    std::string taskId;
    int64_t attributionId = 0;
    int32_t recordCallerUid = 0;
    int32_t ret = ERR_OK;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        EventInfo eventInfo;
        auto findResult = records_.find(intentId);
        if (findResult == records_.end()) {
            TAG_LOGE(AAFwkTag::INTENT, "intent not found, id: %{public}" PRIu64, intentId);
            eventInfo.errReason = "intent not found";
            SendIntentReport(eventInfo, INTENT_NOT_EXIST);
            return ERR_INVALID_VALUE;
        }

        std::shared_ptr<InsightIntentExecuteRecord> record = findResult->second;
        if (record == nullptr) {
            TAG_LOGE(AAFwkTag::INTENT, "null record, id: %{public}" PRIu64, intentId);
            return ERR_INVALID_VALUE;
        }

        TAG_LOGD(AAFwkTag::INTENT, "callback start, id:%{public}" PRIu64, intentId);
        if (record->state != InsightIntentExecuteState::EXECUTING) {
            TAG_LOGW(AAFwkTag::INTENT, "insight intent execute state is not EXECUTING, id:%{public}" PRIu64, intentId);
            eventInfo.errReason = "intent state error";
            SendIntentReport(eventInfo, INTENT_STATE_NOT_EXECUTING);
            return ERR_INVALID_OPERATION;
        }
        record->state = InsightIntentExecuteState::EXECUTE_DONE;
        // The intent lifecycle ends here (both success and error results funnel into
        // this state transition), so the task attribution registered in SetTargetPid
        // is no longer needed. Capture it and clear the record field immediately so a
        // concurrent completion path cannot double-unregister; attributionId 0
        // (SetTargetPid not reached, e.g. immediate-completion links) is skipped
        // inside the helper.
        taskId = record->taskId;
        attributionId = record->attributionId;
        recordCallerUid = record->callerUid;
        record->attributionId = 0;

        AppExecFwk::InsightIntentExecuteResult filteredResult = result;
        bool isSystemApp = PermissionVerification::GetInstance()->IsSACallByTokenId(accessToken) ||
            PermissionVerification::GetInstance()->IsShellCallByTokenId(accessToken) ||
            PermissionVerification::GetInstance()->IsSystemAppCallByTokenId(accessToken);
        if (!isSystemApp) {
            filteredResult.interactionInfo = nullptr;
            if (filteredResult.result != nullptr) {
                filteredResult.result->Remove(KEY_INTERACTION_INFO);
            }
            TAG_LOGE(AAFwkTag::INTENT, "filtered interactionInfo for non-system app");
        }

        if (record->isDistributed) {
            filteredResult.interactionInfo = nullptr;
            if (filteredResult.result != nullptr) {
                filteredResult.result->Remove(KEY_INTERACTION_INFO);
            }
            TAG_LOGW(AAFwkTag::INTENT, "filtered interactionInfo for distributed scenario");
            std::string msg = filteredResult.ToJsonString();
            Want want;
            want.SetElementName(record->deviceId, record->bundleName, "", "");
            IntentCallerInfo callerInfo;
            callerInfo.callerUid = callerUid;
            callerInfo.requestCode = record->requestCode;
            callerInfo.accessToken = accessToken;
            DistributedClient dmsClient;
            int32_t dmsRet = dmsClient.SendIntentResult(want, callerInfo, msg);
            if (dmsRet != ERR_OK) {
                TAG_LOGE(AAFwkTag::INTENT, "SendIntentResult failed: %{public}d", dmsRet);
            }
        } else {
            sptr<IInsightIntentExecuteCallback> remoteCallback =
                iface_cast<IInsightIntentExecuteCallback>(record->callerToken);
            if (remoteCallback == nullptr) {
                TAG_LOGE(AAFwkTag::INTENT, "intentExecuteCallback empty,"
                    " intentId: %{public}" PRIu64 ", records_ size: %{public}zu", intentId, records_.size());
                ret = ERR_INVALID_VALUE;
            } else {
                remoteCallback->OnExecuteDone(record->key, resultCode, filteredResult);
            }
        }

        // The death-recipient teardown and the completion log stay on the successful
        // callback path only, matching the previous early-return on an empty callback.
        if (ret == ERR_OK) {
            if (record->callerToken != nullptr) {
                record->callerToken->RemoveDeathRecipient(record->deathRecipient);
                record->callerToken = nullptr;
            }
            TAG_LOGI(AAFwkTag::INTENT, "execute done, intentId: %{public}" PRIu64 ", records_ size: %{public}zu",
                intentId, records_.size());
        }
    }

    UnregisterAttributedProcess(taskId, recordCallerUid, attributionId);
    return ret;
}
int32_t InsightIntentExecuteManager::RemoteDied(uint64_t intentId)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto result = records_.find(intentId);
    if (result == records_.end()) {
        TAG_LOGE(AAFwkTag::INTENT, "intent not found, id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    if (result->second == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null intent record , id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    result->second->callerToken = nullptr;
    result->second->state = InsightIntentExecuteState::REMOTE_DIED;
    return ERR_OK;
}

void InsightIntentExecuteManager::OnCancelListenerDied(uint64_t intentId)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGD(AAFwkTag::INTENT, "cancel listener died on missing record, intentId: %{public}" PRIu64, intentId);
        return;
    }
    TAG_LOGD(AAFwkTag::INTENT, "cancel listener died, intentId: %{public}" PRIu64, intentId);
    it->second->cancelListener = nullptr;
    it->second->cancelListenerDeathRecipient = nullptr;
}

int32_t InsightIntentExecuteManager::CancelIntent(const std::string &signalId)
{
    TAG_LOGI(AAFwkTag::INTENT, "cancel intent start, signalId: %{public}s", signalId.c_str());
    sptr<IInsightIntentCancelListener> listener = nullptr;
    sptr<IRemoteObject> callerToken = nullptr;
    uint64_t key = 0;
    int32_t reason = static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED);
    bool shouldNotify = false;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        shouldNotify = ResolveAndCancelIntentLocked(signalId, listener, callerToken, key, reason);
    }
    if (!shouldNotify) {
        return ERR_OK;
    }
    if (listener != nullptr) {
        listener->OnCanceled(reason);
    }
    sptr<IInsightIntentExecuteCallback> callerCallback = iface_cast<IInsightIntentExecuteCallback>(callerToken);
    if (callerCallback != nullptr) {
        AppExecFwk::InsightIntentExecuteResult cancelResult{};
        cancelResult.innerErr = INTENT_CANCELED;
        callerCallback->OnExecuteDone(key, INTENT_CANCELED, cancelResult);
    }
    TAG_LOGI(AAFwkTag::INTENT, "cancel intent done, signalId: %{public}s", signalId.c_str());
    return ERR_OK;
}

bool InsightIntentExecuteManager::ResolveAndCancelIntentLocked(const std::string &signalId,
    sptr<IInsightIntentCancelListener> &listener, sptr<IRemoteObject> &callerToken, uint64_t &key,
    int32_t &reason)
{
    if (signalId.empty()) {
        TAG_LOGW(AAFwkTag::INTENT, "cancel on empty signalId, no-op");
        return false;
    }
    auto idIt = signalIdToIntentId_.find(signalId);
    if (idIt == signalIdToIntentId_.end()) {
        TAG_LOGW(AAFwkTag::INTENT, "cancel on unknown signalId, record sticky, no-op: %{public}s",
            signalId.c_str());
        RecordStickyCancel(signalId, InsightIntentCancelReason::USER_CANCELLED);
        return false;
    }
    uint64_t intentId = idIt->second;
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "cancel on missing record, no-op, signalId: %{public}s", signalId.c_str());
        signalIdToIntentId_.erase(idIt);
        return false;
    }
    std::shared_ptr<InsightIntentExecuteRecord> record = it->second;
    if (record->isDistributed) {
        TAG_LOGW(AAFwkTag::INTENT, "distributed intent cancel not supported, no-op, signalId: %{public}s",
            signalId.c_str());
        return false;
    }
    if (record->state != InsightIntentExecuteState::EXECUTING) {
        TAG_LOGW(AAFwkTag::INTENT, "intent not executing, cancel no-op, signalId: %{public}s"
            ", state: %{public}d", signalId.c_str(), static_cast<int>(record->state));
        return false;
    }
    record->state = InsightIntentExecuteState::CANCELED;
    record->cancelReason = InsightIntentCancelReason::USER_CANCELLED;
    listener = record->cancelListener;
    callerToken = record->callerToken;
    key = record->key;
    reason = static_cast<int32_t>(record->cancelReason);
    if (record->callerToken != nullptr && record->deathRecipient != nullptr) {
        record->callerToken->RemoveDeathRecipient(record->deathRecipient);
        record->callerToken = nullptr;
    }
    return true;
}

int32_t InsightIntentExecuteManager::AttachCancelListener(uint64_t intentId, const sptr<IRemoteObject> &listener)
{
    TAG_LOGD(AAFwkTag::INTENT, "attach cancel listener, intentId: %{public}" PRIu64, intentId);
    if (listener == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null listener");
        return ERR_INVALID_VALUE;
    }
    sptr<IInsightIntentCancelListener> cancelListener = iface_cast<IInsightIntentCancelListener>(listener);
    if (cancelListener == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid cancel listener");
        return ERR_INVALID_VALUE;
    }

    bool alreadyCanceled = false;
    int32_t reason = static_cast<int32_t>(InsightIntentCancelReason::USER_CANCELLED);
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        auto it = records_.find(intentId);
        if (it == records_.end() || it->second == nullptr) {
            TAG_LOGE(AAFwkTag::INTENT, "intent not found, id: %{public}" PRIu64, intentId);
            return INTENT_NOT_EXIST;
        }
        std::shared_ptr<InsightIntentExecuteRecord> record = it->second;
        if (record->cancelListener != nullptr) {
            TAG_LOGW(AAFwkTag::INTENT, "cancel listener already attached, id: %{public}" PRIu64, intentId);
            return ERR_OK;
        }
        record->cancelListener = cancelListener;
        record->cancelListenerDeathRecipient =
            sptr<InsightIntentCancelListenerRecipient>::MakeSptr(intentId);
        listener->AddDeathRecipient(record->cancelListenerDeathRecipient);
        if (record->state == InsightIntentExecuteState::CANCELED) {
            alreadyCanceled = true;
            reason = static_cast<int32_t>(record->cancelReason);
        }
    }
    if (alreadyCanceled) {
        TAG_LOGI(AAFwkTag::INTENT, "already canceled, notify listener, intentId: %{public}" PRIu64, intentId);
        cancelListener->OnCanceled(reason);
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::GetBundleName(uint64_t intentId, std::string &bundleName) const
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto result = records_.find(intentId);
    if (result == records_.end()) {
        TAG_LOGE(AAFwkTag::INTENT, "intent not found, id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    if (result->second == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null intent record,id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    bundleName = result->second->bundleName;
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::GetCallerBundleName(uint64_t intentId, std::string &callerBundleName) const
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto result = records_.find(intentId);
    if (result == records_.end()) {
        TAG_LOGE(AAFwkTag::INTENT, "intent not found, id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    if (result->second == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null intent record,id: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    callerBundleName = result->second->callerBundleName;
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::GetInsightIntentCallerBundleName(uint64_t intentId,
    std::string &callerBundleName) const
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "record not found, id: %{public}" PRIu64, intentId);
        return ERR_CODE_INVALID_ID;
    }
    // Only a live invocation (waiting for user consent or actively executing)
    // exposes its caller. Stale EXECUTE_DONE / REMOTE_DIED entries are invalid.
    auto state = it->second->state;
    if (state != InsightIntentExecuteState::PENDING_CONSENT &&
        state != InsightIntentExecuteState::EXECUTING) {
        TAG_LOGW(AAFwkTag::INTENT, "record not live, id: %{public}" PRIu64, intentId);
        return ERR_CODE_INVALID_ID;
    }
    callerBundleName = it->second->callerBundleName;
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::UpdateRecordState(uint64_t intentId, InsightIntentExecuteState expected,
    InsightIntentExecuteState next)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "record not found, intentId: %{public}" PRIu64, intentId);
        return ERR_INVALID_VALUE;
    }
    if (it->second->state != expected) {
        TAG_LOGW(AAFwkTag::INTENT, "state mismatch, intentId: %{public}" PRIu64
            ", expect: %{public}d, actual: %{public}d", intentId, static_cast<int>(expected),
            static_cast<int>(it->second->state));
        return ERR_INVALID_OPERATION;
    }
    it->second->state = next;
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::AddWantUirsAndFlagsFromParam(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param, Want &want)
{
    if (param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null param");
        return ERR_INVALID_VALUE;
    }
    if (param->uris_.size() > 0) {
        auto uriVec = want.GetStringArrayParam(AbilityConfig::PARAMS_STREAM);
        for (auto &uri : param->uris_) {
            if (!uri.empty()) {
                uriVec.insert(uriVec.begin(), uri);
            }
        }
        want.SetParam(AbilityConfig::PARAMS_STREAM, uriVec);
        auto flags = want.GetFlags();
        flags |= param->flags_;
        want.SetFlags(flags);
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::UpdateFuncDecoratorParams(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    ExtractInsightIntentInfo &info, Want &want)
{
    if (param->executeMode_ != AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid execute mode %{public}d", param->executeMode_);
        return ERR_INVALID_VALUE;
    }

    if (param->abilityName_.empty()) {
        param->abilityName_ = GetMainElementName(param->bundleName_, param->moduleName_, param->userId_);
    }
    if (param->abilityName_.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "ability name empty");
        return ERR_INVALID_VALUE;
    }
    want.SetElementName(param->deviceId_, param->bundleName_, param->abilityName_, param->moduleName_);

    std::string srcEntrance = info.decoratorFile;
    want.SetParam(INSIGHT_INTENT_SRC_ENTRANCE, srcEntrance);

    std::string className = info.decoratorClass;
    std::string methodName = info.genericInfo.get<InsightIntentFunctionInfo>().functionName;
    std::string methodReturnType = info.genericInfo.get<InsightIntentFunctionInfo>().functionReturnType;
    std::vector<std::string> methodParams = info.genericInfo.get<InsightIntentFunctionInfo>().functionParams;
    const auto &parameters = info.genericInfo.get<InsightIntentFunctionInfo>().parameters;
    if (className.empty() || methodName.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid func param");
        return ERR_INVALID_VALUE;
    }
    if (!parameters.empty()) {
        std::vector<std::string> encodedMethodParams;
        if (!GetMethodParamNamesFromSchema(methodParams, parameters, encodedMethodParams)) {
            TAG_LOGE(AAFwkTag::INTENT, "encode method params from schema failed");
            return ERR_INVALID_VALUE;
        }
        methodParams = std::move(encodedMethodParams);
    }
    want.SetParam(INSIGHT_INTENT_FUNC_PARAM_CLASSNAME, className);
    want.SetParam(INSIGHT_INTENT_FUNC_PARAM_METHODNAME, methodName);
    want.SetParam(INSIGHT_INTENT_FUNC_PARAM_RETURNTYPE, methodReturnType);
    want.SetParam(INSIGHT_INTENT_FUNC_PARAM_METHODPARAMS, methodParams);
    want.SetParam(INSIGHT_INTENT_ARKTS_MODE, info.arkTSMode);
    return ERR_OK;
}

std::string InsightIntentExecuteManager::GetMainElementName(const std::string &bundleName,
    const std::string &moduleName, int32_t userId)
{
    auto bms = AbilityUtil::GetBundleManagerHelper();
    if (bms == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "get bms failed");
        return "";
    }

    if (userId == DEFAULT_INVAL_VALUE) {
        userId = IPCSkeleton::GetCallingUid() / AppExecFwk::Constants::BASE_USER_RANGE;
    }
    std::vector<AppExecFwk::AbilityInfo> abilityInfos;
    if (IN_PROCESS_CALL(bms->GetLauncherAbilityInfoSync(bundleName, userId, abilityInfos)) != ERR_OK) {
        TAG_LOGE(AAFwkTag::INTENT, "get launcher ability info failed");
        return "";
    }

    for (auto &info: abilityInfos) {
        TAG_LOGD(AAFwkTag::INTENT, "moduleName %{public}s", moduleName.c_str());
        if (info.moduleName == moduleName) {
            TAG_LOGI(AAFwkTag::INTENT, "ability matched %{public}s", info.name.c_str());
            return info.name;
        }
    }

    return "";
}

int32_t InsightIntentExecuteManager::UpdatePageDecoratorParams(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    ExtractInsightIntentInfo &info, Want &want)
{
    if (param->executeMode_ != AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid execute mode %{public}d", param->executeMode_);
        return ERR_INVALID_VALUE;
    }

    std::string srcEntrance = info.decoratorFile;
    want.SetParam(INSIGHT_INTENT_SRC_ENTRANCE, srcEntrance);

    std::string pagePath = info.genericInfo.get<InsightIntentPageInfo>().pagePath;
    std::string navigationId = info.genericInfo.get<InsightIntentPageInfo>().navigationId;
    std::string navDestinationName = info.genericInfo.get<InsightIntentPageInfo>().navDestinationName;
    std::string uiAbilityName = info.genericInfo.get<InsightIntentPageInfo>().uiAbility;
    if (pagePath.empty() || uiAbilityName != param->abilityName_) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid page param, pagePath %{public}s, uiability %{public}s, %{public}s",
            pagePath.c_str(), uiAbilityName.c_str(), param->abilityName_.c_str());
        return ERR_INVALID_VALUE;
    }
    if (uiAbilityName.empty()) {
        uiAbilityName = GetMainElementName(param->bundleName_, param->moduleName_);
    }
    if (uiAbilityName.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "ability name empty");
        return ERR_INVALID_VALUE;
    }
    param->abilityName_ = uiAbilityName;
    want.SetElementName(param->deviceId_, param->bundleName_, param->abilityName_, param->moduleName_);
    want.SetParam(INSIGHT_INTENT_PAGE_PARAM_PAGEPATH, pagePath);
    want.SetParam(INSIGHT_INTENT_PAGE_PARAM_NAVIGATIONID, navigationId);
    want.SetParam(INSIGHT_INTENT_PAGE_PARAM_NAVDESTINATIONNAME, navDestinationName);
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::UpdateEntryDecoratorParams(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    ExtractInsightIntentInfo &info, Want &want)
{
    TAG_LOGD(AAFwkTag::INTENT, "update entry params");
    std::string srcEntrance = info.decoratorFile;
    want.SetParam(INSIGHT_INTENT_SRC_ENTRANCE, srcEntrance);
    auto executeMode = param->executeMode_;
    std::vector<ExecuteMode> supportModes = info.genericInfo.get<InsightIntentEntryInfo>().executeMode;
    TAG_LOGD(AAFwkTag::INTENT, "support mode size %{public}zu", supportModes.size());
    bool found = std::find(supportModes.begin(), supportModes.end(), executeMode) != supportModes.end();
    if (!found) {
        TAG_LOGE(AAFwkTag::INTENT, "execute mode %{public}d mismatch", executeMode);
        return ERR_INVALID_VALUE;
    }
    if (param->abilityName_ != info.genericInfo.get<InsightIntentEntryInfo>().abilityName) {
        TAG_LOGE(AAFwkTag::INTENT, "ability name mismatch");
        return ERR_INVALID_VALUE;
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::CheckAndUpdateDecoratorParams(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    AbilityRuntime::ExtractInsightIntentInfo &extractInfo,
    Want &want)
{
    InsightIntentType type = InsightIntentType::DECOR_NONE;
    std::string decoratorType = extractInfo.genericInfo.decoratorType;
    TAG_LOGD(AAFwkTag::INTENT, "intentName %{public}s, decoratorType %{public}s", param->insightIntentName_.c_str(),
        decoratorType.c_str());
    static const std::unordered_map<std::string, InsightIntentType> mapping = {
        {AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_LINK, InsightIntentType::DECOR_LINK},
        {AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_PAGE, InsightIntentType::DECOR_PAGE},
        {AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_ENTRY, InsightIntentType::DECOR_ENTRY},
        {AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_FUNCTION, InsightIntentType::DECOR_FUNC},
        {AbilityRuntime::INSIGHT_INTENTS_DECORATOR_TYPE_FORM, InsightIntentType::DECOR_FORM}
    };
    auto it = mapping.find(decoratorType);
    if (it != mapping.end()) {
        type = it->second;
    }

    want.SetParam(INSIGHT_INTENT_DECORATOR_TYPE, static_cast<int>(type));
    TAG_LOGI(AAFwkTag::INTENT, "intentName %{public}s, type %{public}d", param->insightIntentName_.c_str(),
        static_cast<int8_t>(type));
    switch (type) {
        case InsightIntentType::DECOR_FUNC: {
            return UpdateFuncDecoratorParams(param, extractInfo, want);
        }
        case InsightIntentType::DECOR_PAGE: {
            return UpdatePageDecoratorParams(param, extractInfo, want);
        }
        case InsightIntentType::DECOR_ENTRY: {
            return UpdateEntryDecoratorParams(param, extractInfo, want);
        }
        case InsightIntentType::DECOR_NONE:
        case InsightIntentType::DECOR_LINK:
        case InsightIntentType::DECOR_FORM:
        default:
            break;
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::GenerateWant(
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    const AbilityRuntime::ExtractInsightIntentGenericInfo &decoratorInfo,
    AbilityRuntime::ExtractInsightIntentInfo &extractInfo,
    Want &want)
{
    if (param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null param");
        return ERR_INVALID_VALUE;
    }
    // A caller-provided cancellation signal only makes sense for a cancellable
    // intent. AbilityManagerService is the source of truth for cancellable_: reject the execution
    // (BusinessError 401 INVALID_PARAMETERS_ERR) when a signal is attached to a
    // non-cancellable intent, instead of silently dropping the signal.
    if (!param->cancellable_ && !param->signalId_.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "cancellation signal attached to non-cancellable intent");
        return AAFwk::INVALID_PARAMETERS_ERR;
    }
    want.SetElementName("", param->bundleName_, param->abilityName_, param->moduleName_);
    SetInsightIntentExecuteParam(want, param);

    auto srcRet = ResolveSrcEntry(want, param, decoratorInfo);
    if (srcRet != ERR_OK) {
        return srcRet;
    }
    SetInsightIntentBaseParams(want, param);

    auto intRet = AddWantUirsAndFlagsFromParam(param, want);
    if (intRet != ERR_OK) {
        return intRet;
    }

    intRet = CheckAndUpdateDecoratorParams(param, extractInfo, want);
    if (intRet != ERR_OK) {
        return intRet;
    }
    return ERR_OK;
}

void InsightIntentExecuteManager::SetInsightIntentExecuteParam(
    Want &want, const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param)
{
    if (!param->toolCallId_.empty()) {
        want.SetParam(INSIGHT_INTENT_TOOL_CALL_ID, param->toolCallId_);
        TAG_LOGI(AAFwkTag::INTENT, "GenerateWant with toolCallId: %{public}s", param->toolCallId_.c_str());
    }
    if (param->insightIntentParam_ != nullptr) {
        sptr<AAFwk::IWantParams> pExecuteParams = WantParamWrapper::Box(*param->insightIntentParam_);
        if (pExecuteParams != nullptr) {
            WantParams wantParams;
            wantParams.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_PARAM, pExecuteParams);
            WantParams merged = want.GetParams();
            for (const auto &p : wantParams.GetParams()) {
                merged.SetParam(p.first, p.second);
            }
            want.SetParams(merged);
        }
    }
}

void InsightIntentExecuteManager::SetInsightIntentBaseParams(
    Want &want, const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param)
{
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME, param->insightIntentName_);
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_MODE, param->executeMode_);
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_ID, std::to_string(param->insightIntentId_));
    want.SetParam(INSIGHT_INTENT_PARAM_USER_ID, param->userId_);
    want.SetParam(INSIGHT_INTENT_CALLER_BUNDLE_NAME, param->callerBundleName_);
    want.SetParam(INSIGHT_INTENT_CALLER_TOKEN_ID, param->callerTokenId_);
    want.SetParam(INSIGHT_INTENT_CALLER_UID, param->callerUid_);
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_CANCELLABLE, param->cancellable_);
    if (param->displayId_ != INVALID_DISPLAY_ID) {
        want.SetParam(Want::PARAM_RESV_DISPLAY_ID, param->displayId_);
        TAG_LOGD(AAFwkTag::INTENT, "Generate want with displayId: %{public}d", param->displayId_);
    }
    if (!param->deviceId_.empty()) {
        want.SetDeviceId(param->deviceId_);
    }
    if (!param->uris_.empty()) {
        want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_URI, param->uris_);
    }
}

int32_t InsightIntentExecuteManager::ResolveSrcEntry(Want &want,
    const std::shared_ptr<AppExecFwk::InsightIntentExecuteParam> &param,
    const AbilityRuntime::ExtractInsightIntentGenericInfo &decoratorInfo)
{
    std::string srcEntry;
    std::string arkTSMode;
    std::string decoratorClass;
    auto ret = AbilityRuntime::InsightIntentUtils::GetSrcEntry(want.GetElement(), param->insightIntentName_,
        static_cast<AppExecFwk::ExecuteMode>(param->executeMode_), srcEntry, &arkTSMode, param->userId_,
        &decoratorClass);
    if (!arkTSMode.empty()) {
        want.SetParam(INSIGHT_INTENT_ARKTS_MODE, arkTSMode);
    }
    if (!decoratorClass.empty()) {
        want.SetParam(INSIGHT_INTENT_DECORATOR_CLASS, decoratorClass);
    }
    if (!srcEntry.empty()) {
        want.SetParam(INSIGHT_INTENT_SRC_ENTRY, srcEntry);
    } else if (!decoratorClass.empty()) {
        srcEntry = want.GetStringParam(INSIGHT_INTENT_SRC_ENTRANCE);
        if (!srcEntry.empty()) {
            want.SetParam(INSIGHT_INTENT_SRC_ENTRY, srcEntry);
        }
    } else if (decoratorInfo.decoratorType == "" && ret == ERR_INSIGHT_INTENT_GET_PROFILE_FAILED &&
        param->executeMode_ == AppExecFwk::ExecuteMode::UI_ABILITY_FOREGROUND) {
        TAG_LOGI(AAFwkTag::INTENT, "insight intent srcEntry invalid, try free install ondemand");
        std::string startTime = std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
        want.SetParam(Want::PARAM_RESV_START_TIME, startTime);
        want.AddFlags(Want::FLAG_INSTALL_ON_DEMAND);
    } else if (decoratorInfo.decoratorType == "" && param->deviceId_.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "insight intent srcEntry invalid");
        return ERR_INVALID_VALUE;
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::IsValidCall(const Want &want)
{
    std::string insightIntentName = want.GetStringParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME);
    if (insightIntentName.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "empty insightIntentName");
        return ERR_INVALID_VALUE;
    }
    TAG_LOGD(AAFwkTag::INTENT, "insightIntentName: %{public}s", insightIntentName.c_str());

    int32_t ret = CheckCallerPermission();
    if (ret != ERR_OK) {
        return ret;
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::CheckCallerPermission(uint64_t specifiedFullTokenId,
    const std::string &callerBundleName, const std::string &targetBundleName)
{
    TAG_LOGI(AAFwkTag::INTENT, "specifiedFullTokenId: %{public}" PRIu64, specifiedFullTokenId);
    bool isSystemAppCall = false;
    if (specifiedFullTokenId != 0) {
        isSystemAppCall = PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPIByTokenId(
            specifiedFullTokenId);
    } else {
        isSystemAppCall = PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI();
    }
    if (PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGD(AAFwkTag::INTENT, "shell caller, skip permission check");
        return ERR_OK;
    }
    if (isSystemAppCall && !callerBundleName.empty() && callerBundleName == targetBundleName) {
        TAG_LOGI(AAFwkTag::INTENT, "system app execute own intent, skip permission check");
        return ERR_OK;
    }
    if (!isSystemAppCall) {
        TAG_LOGE(AAFwkTag::INTENT, "system-api cannot use");
        return ERR_NOT_SYSTEM_APP;
    }

    bool isCallingPerm = PermissionVerification::GetInstance()->VerifyCallingPermission(
        EXECUTE_INSIGHT_INTENT_PERMISSION, specifiedFullTokenId);
    if (!isCallingPerm) {
        TAG_LOGE(AAFwkTag::INTENT,
            "permission %{public}s verification failed",
            EXECUTE_INSIGHT_INTENT_PERMISSION);
        return ERR_PERMISSION_DENIED;
    }
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::CheckExportedIntentCallerPermission(const std::string &targetBundleName,
    const std::string &targetModuleName, const std::string &targetIntentName, int32_t userId)
{
    bool exported = GetInsightIntentExported(targetBundleName, targetModuleName, targetIntentName, userId);
    if (!exported) {
        TAG_LOGE(AAFwkTag::INTENT, "target intent not exported for third-party caller, bundle:%{public}s, "
            "module:%{public}s, intent:%{public}s, userId:%{public}d", targetBundleName.c_str(),
            targetModuleName.c_str(), targetIntentName.c_str(), userId);
        return INTENT_NOT_EXIST;
    }

    bool isCallingPerm = PermissionVerification::GetInstance()->VerifyCallingPermission(
        ACCESS_PUBLIC_FUNCTION_PERMISSION);
    if (!isCallingPerm) {
        TAG_LOGE(AAFwkTag::INTENT,
            "permission %{public}s verification failed",
            ACCESS_PUBLIC_FUNCTION_PERMISSION);
        return ERR_PERMISSION_DENIED;
    }
    return ERR_OK;
}

bool InsightIntentExecuteManager::GetInsightIntentExported(const std::string &targetBundleName,
    const std::string &targetModuleName, const std::string &targetIntentName, int32_t userId)
{
    if (targetBundleName.empty() || targetModuleName.empty() || targetIntentName.empty()) {
        TAG_LOGW(AAFwkTag::INTENT, "GetInsightIntentExported invalid param, bundle:%{public}s, module:%{public}s, "
            "intent:%{public}s", targetBundleName.c_str(), targetModuleName.c_str(), targetIntentName.c_str());
        return false;
    }
    AbilityRuntime::IntentKey key{targetBundleName, targetModuleName, targetIntentName, userId};
    auto cache = DelayedSingleton<AbilityRuntime::InsightIntentDbCache>::GetInstance();
    if (cache == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "GetInsightIntentExported null cache");
        return false;
    }
    TAG_LOGD(AAFwkTag::INTENT, "GetInsightIntentExported query, bundle:%{public}s, module:%{public}s, "
        "intent:%{public}s, userId:%{public}d", targetBundleName.c_str(), targetModuleName.c_str(),
        targetIntentName.c_str(), userId);
    // Dual-mode storage (mirrors GetInsightIntentExecuteInfo): config info first,
    // then the full extract info as a fallback.
    AbilityRuntime::InsightIntentInfo configInfo;
    cache->GetConfigInsightIntentInfo(key, configInfo);
    if (!configInfo.bundleName.empty()) {
        TAG_LOGD(AAFwkTag::INTENT, "GetInsightIntentExported config hit, exported:%{public}d",
            configInfo.exported ? 1 : 0);
        return configInfo.exported;
    }
    TAG_LOGW(AAFwkTag::INTENT, "GetInsightIntentExported config miss, fallback to extract, bundle:%{public}s, "
        "module:%{public}s, intent:%{public}s", targetBundleName.c_str(), targetModuleName.c_str(),
        targetIntentName.c_str());
    AbilityRuntime::ExtractInsightIntentInfo extractInfo;
    cache->GetInsightIntentInfo(key, extractInfo);
    TAG_LOGD(AAFwkTag::INTENT, "GetInsightIntentExported extract fallback, exported:%{public}d",
        extractInfo.exported ? 1 : 0);
    return extractInfo.exported;
}

int32_t InsightIntentExecuteManager::CheckConsentGranted(const std::string &targetBundleName)
{
    // Mirror the client TryAutomationControlShortcut decision on the server so a
    // direct IPC caller cannot bypass the consent dialog: the automation-control
    // access state (NO_POPUP_NEEDED_GRANTED) is the only objective grant evidence.
    // Applies to every public-entry caller, system app and third-party alike.
    auto controllerTokenId = static_cast<Security::AccessToken::AccessTokenID>(IPCSkeleton::GetCallingTokenID());
    Security::AccessToken::HapTokenInfo callerHapInfo;
    if (Security::AccessToken::AccessTokenKit::GetHapTokenInfo(controllerTokenId, callerHapInfo) !=
        Security::AccessToken::RET_SUCCESS) {
        TAG_LOGE(AAFwkTag::INTENT, "get caller hap token info failed, token:%{public}u", controllerTokenId);
        return ERR_PERMISSION_DENIED;
    }
    Security::AccessToken::AccessTokenID targetTokenId =
        Security::AccessToken::AccessTokenKit::GetHapTokenID(callerHapInfo.userID, targetBundleName, 0);
    if (targetTokenId == Security::AccessToken::INVALID_TOKENID) {
        TAG_LOGE(AAFwkTag::INTENT, "target token id invalid, bundle:%{public}s", targetBundleName.c_str());
        return ERR_PERMISSION_DENIED;
    }
    std::vector<Security::AccessToken::AccessTokenID> targetList{targetTokenId};
    std::vector<Security::AccessToken::AutomationControlAccessDecision> decisions;
    int32_t checkRet = Security::AccessToken::AccessTokenKit::CheckAutomationControlAccess(
        controllerTokenId, targetList, decisions);
    if (checkRet != Security::AccessToken::RET_SUCCESS || decisions.size() != 1) {
        TAG_LOGE(AAFwkTag::INTENT, "check automation control access failed, ret:%{public}d", checkRet);
        return ERR_PERMISSION_DENIED;
    }
    if (decisions[0] != Security::AccessToken::AutomationControlAccessDecision::NO_POPUP_NEEDED_GRANTED) {
        TAG_LOGE(AAFwkTag::INTENT, "caller not granted, decision:%{public}d",
            static_cast<int32_t>(decisions[0]));
        return ERR_PERMISSION_DENIED;
    }
    TAG_LOGI(AAFwkTag::INTENT, "caller automation control granted, target:%{public}s",
        targetBundleName.c_str());
    return ERR_OK;
}

std::string InsightIntentExecuteManager::GetCallerBundleNameByUid()
{
    int32_t callerUid = IPCSkeleton::GetCallingUid();
    auto bundleMgr = AbilityUtil::GetBundleManagerHelper();
    std::string bundleName;
    if (bundleMgr != nullptr) {
        IN_PROCESS_CALL(bundleMgr->GetNameForUid(callerUid, bundleName));
    }
    return bundleName;
}

int32_t InsightIntentExecuteManager::CheckGetInsightIntenInfoPermission(
    const std::string &targetBundleName)
{
    if (PermissionVerification::GetInstance()->IsShellCall()) {
        TAG_LOGD(AAFwkTag::INTENT, "shell caller, skip permission check");
        return ERR_OK;
    }

    bool isSystemAppCall =
        PermissionVerification::GetInstance()->JudgeCallerIsAllowedToUseSystemAPI();
    if (isSystemAppCall && !targetBundleName.empty()) {
        auto callerBundle = GetCallerBundleNameByUid();
        if (!callerBundle.empty() && callerBundle == targetBundleName) {
            TAG_LOGI(AAFwkTag::INTENT, "caller query own intent info, skip permission check");
            return ERR_OK;
        }
    }

    if (!isSystemAppCall) {
        TAG_LOGE(AAFwkTag::INTENT, "system-api cannot use");
        return ERR_NOT_SYSTEM_APP;
    }

    bool isCallingPerm =
        PermissionVerification::GetInstance()->VerifyGetBundleInfoPrivilegedPermission();
    if (!isCallingPerm) {
        TAG_LOGE(AAFwkTag::INTENT,
            "permission %{public}s verification failed",
            PERMISSION_GET_BUNDLE_INFO_PRIVILEGED);
        return ERR_PERMISSION_DENIED;
    }
    return ERR_OK;
}

void InsightIntentExecuteManager::SetIntentExemptionInfo(int32_t uid)
{
    std::lock_guard<ffrt::mutex> guard(intentExemptionLock_);
    std::map<int32_t, int64_t>::iterator iter = intentExemptionDeadlineTime_.find(uid);
    intentExemptionDeadlineTime_[uid] = AbilityRuntime::TimeUtil::CurrentTimeMillis();
}

bool InsightIntentExecuteManager::CheckIntentIsExemption(int32_t uid)
{
    std::lock_guard<ffrt::mutex> guard(intentExemptionLock_);
    if (intentExemptionDeadlineTime_.find(uid) != intentExemptionDeadlineTime_.end()) {
        if (AbilityRuntime::TimeUtil::CurrentTimeMillis() - INTENT_EXEMPTION_DURATION <=
            intentExemptionDeadlineTime_[uid]) {
            TAG_LOGD(AAFwkTag::ABILITYMGR, "exemption check uid:%{public}d", uid);
            return true;
        } else {
            intentExemptionDeadlineTime_.erase(uid);
            return false;
        }
    }
    return false;
}

std::map<int32_t, int64_t> InsightIntentExecuteManager::GetAllIntentExemptionInfo() const
{
    std::lock_guard<ffrt::mutex> guard(intentExemptionLock_);
    return intentExemptionDeadlineTime_;
}

void InsightIntentExecuteManager::SendIntentReport(EventInfo &eventInfo, int32_t errCode)
{
    eventInfo.errCode = errCode;
    EventReport::SendExecuteIntentEvent(EventName::EXECUTE_INSIGHT_INTENT_ERROR, HISYSEVENT_FAULT, eventInfo);
}

void InsightIntentExecuteManager::UnregisterAttributedProcess(const std::string &taskId, int32_t callerUid,
    int64_t attributionId)
{
    // Failure paths mostly happen before SetTargetPid, leaving attributionId 0
    // and no attribution registered yet; guard here to avoid noisy no-op calls.
    if (taskId.empty() || attributionId <= 0) {
        return;
    }
    // Best-effort: attribution is a side capability and its failure must never
    // affect the intent result flow. ERR_TASK_NOT_FOUND means the task already
    // finished, which is a legal timing rather than an error.
    auto ret = DelayedSingleton<AppScheduler>::GetInstance()->UnregisterManagedProcess(
        taskId, attributionId, callerUid);
    if (ret != ERR_OK && ret != AAFwk::ERR_TASK_NOT_FOUND && ret != AAFwk::ERR_ATTRIBUTION_NOT_FOUND) {
        TAG_LOGW(AAFwkTag::INTENT, "unregister attributed process failed, ret: %{public}d, "
            "attributionId: %{public}" PRId64, ret, attributionId);
    } else {
        TAG_LOGI(AAFwkTag::INTENT, "attributed process unregistered, taskId: %{public}s, "
            "attributionId: %{public}" PRId64, taskId.c_str(), attributionId);
    }
}

void InsightIntentExecuteManager::RegisterAttributedProcess(const std::string &taskId, int32_t callerUid,
    pid_t pid, int64_t &attributionId)
{
    attributionId = 0;
    // No anchor, no attribution: a non-positive callerUid (degraded value or
    // missing anchor) skips registration entirely — attributions always carry
    // their creator anchor, mirroring the skill-path rule.
    if (taskId.empty() || pid <= 0 || callerUid <= 0) {
        return;
    }
    // Best-effort: each intent registers its own attribution (server-allocated
    // attributionId) and unregisters exactly that id on completion, so warm
    // start re-invocations of the same process each get a fresh record.
    // Delegated to appmgr via AppScheduler; appmgr enforces creator ownership.
    auto ret = DelayedSingleton<AppScheduler>::GetInstance()->RegisterManagedProcess(
        taskId, static_cast<int32_t>(pid), ATTRIBUTION_TOOL_INSIGHT, callerUid, attributionId);
    if (ret != ERR_OK || attributionId <= 0) {
        // ERR_TASK_NOT_FOUND also covers a forged taskId — the ownership check
        // holds for the forwarded callerUid; a degraded uid never gets here.
        attributionId = 0;
        TAG_LOGW(AAFwkTag::INTENT, "register attributed process failed, ret: %{public}d, pid: %{public}d",
            ret, pid);
    } else {
        TAG_LOGI(AAFwkTag::INTENT, "attributed process registered, taskId: %{public}s, pid: %{public}d, "
            "attributionId: %{public}" PRId64, taskId.c_str(), pid, attributionId);
    }
}

void InsightIntentExecuteManager::OnInsightAppDied(const std::string &bundleName, pid_t pid)
{
    TAG_LOGD(AAFwkTag::INTENT, "app died: %{public}s, pid: %{public}d", bundleName.c_str(), pid);
    AppExecFwk::InsightIntentExecuteResult errorResult{};
    errorResult.innerErr = AbilityRuntime::InsightIntentInnerErr::INSIGHT_INTENT_EXECUTE_REPLY_FAILED;

    std::vector<uint64_t> toRemove;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        for (const auto &[intentId, record] : records_) {
            if (record == nullptr || bundleName != record->bundleName) {
                continue;
            }
            // Only clean records whose target pid exactly matches this died process;
            // skip targetPid == 0 (not reported yet, gap window) and other-process records.
            if (record->targetPid != pid) {
                continue;
            }
            toRemove.push_back(intentId);
        }
    }

    ffrt::submit([weakThis = weak_from_this(), errorResult, toRemove = std::move(toRemove)]() {
        auto self = weakThis.lock();
        if (self == nullptr) {
            TAG_LOGW(AAFwkTag::INTENT, "InsightIntentExecuteManager already destroyed");
            return;
        }
        self->HandleDiedRecordsCleanup(toRemove, errorResult);
        }, ffrt::task_attr().delay(static_cast<uint64_t>(DYING_CALLBACK_DELAY_MS) * MICROSECONDS_PER_MILLISECOND)
        .name("InsightIntentDiedCleanup"));
}

void InsightIntentExecuteManager::SetTargetPid(uint64_t intentId, pid_t pid)
{
    std::string taskId;
    int32_t callerUid = 0;
    AppExecFwk::InsightIntentExecutionInfo executionInfo;
    {
        std::lock_guard<ffrt::mutex> lock(mutex_);
        auto it = records_.find(intentId);
        if (it == records_.end() || it->second == nullptr) {
            TAG_LOGD(AAFwkTag::INTENT, "SetTargetPid: record not found, intentId: %{public}" PRIu64, intentId);
            return;
        }
        it->second->targetPid = pid;
        taskId = it->second->taskId;
        callerUid = it->second->callerUid;
        executionInfo = it->second->executionInfo;
        TAG_LOGD(AAFwkTag::INTENT, "SetTargetPid: intentId: %{public}" PRIu64 ", pid: %{public}d", intentId, pid);
    }
    NotifyInsightIntentWillExecute(pid, executionInfo);
    // The target process is attributed to the task here, delegated to appmgr's
    // TaskManagerService through the AppScheduler IPC channel. The call runs
    // outside mutex_: the server side takes its inner lock, and keeping that
    // ordering avoids any potential lock cycle.
    int64_t attributionId = 0;
    RegisterAttributedProcess(taskId, callerUid, pid, attributionId);
    if (attributionId <= 0) {
        return;
    }
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGD(AAFwkTag::INTENT, "SetTargetPid: record gone after register, intentId: %{public}" PRIu64,
            intentId);
        // The record was removed concurrently (RemoveExecuteIntent saw
        // attributionId 0 and skipped the unregister), so compensate here to
        // avoid leaking the attribution just registered.
        UnregisterAttributedProcess(taskId, callerUid, attributionId);
        return;
    }
    it->second->attributionId = attributionId;
}

void InsightIntentExecuteManager::HandleDiedRecordsCleanup(const std::vector<uint64_t> &toRemove,
    const AppExecFwk::InsightIntentExecuteResult &errorResult)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    for (uint64_t intentId : toRemove) {
        auto findResult = records_.find(intentId);
        if (findResult == records_.end() || findResult->second == nullptr) {
            TAG_LOGD(AAFwkTag::INTENT, "record already removed, intentId: %{public}" PRIu64, intentId);
            continue;
        }
        std::shared_ptr<InsightIntentExecuteRecord> record = findResult->second;
        if (record->state != InsightIntentExecuteState::EXECUTE_DONE) {
            sptr<IInsightIntentExecuteCallback> remoteCallback =
                iface_cast<IInsightIntentExecuteCallback>(record->callerToken);
            if (remoteCallback != nullptr) {
                TAG_LOGD(AAFwkTag::INTENT, "timeout notify caller, intentId: %{public}" PRIu64, intentId);
                remoteCallback->OnExecuteDone(record->key, errorResult.innerErr, errorResult);
            }
        } else {
            TAG_LOGD(AAFwkTag::INTENT,
                "ExecuteIntentDone already handled, skip error notify, intentId: %{public}" PRIu64, intentId);
        }
        if (record->callerToken != nullptr && record->deathRecipient != nullptr) {
            record->callerToken->RemoveDeathRecipient(record->deathRecipient);
        }
        records_.erase(intentId);
    }
    TAG_LOGD(AAFwkTag::INTENT, "removed %{public}zu records, remaining: %{public}zu",
        toRemove.size(), records_.size());
}

int32_t InsightIntentExecuteManager::CheckAndUpdateQueryEntityParam(uint64_t key,
    const sptr<IRemoteObject> &callerToken, std::shared_ptr<AppExecFwk::InsightIntentQueryParam> &param,
    const std::string &callerBundleName)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    int32_t result = CheckCallerPermission();
    if (result != ERR_OK) {
        return result;
    }

    if (callerToken == nullptr || param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null callerToken or param");
        return ERR_INVALID_VALUE;
    }

    const std::string &queryType = param->queryEntityParam_.queryType_;
    if (queryType.compare("all") != 0 && queryType.compare("byProperty") != 0) {
        TAG_LOGE(AAFwkTag::INTENT, "invalid queryType: %{public}s", queryType.c_str());
        return ERR_INVALID_VALUE;
    }

    if (param->userId_ == DEFAULT_INVAL_VALUE) {
        param->userId_ = IPCSkeleton::GetCallingUid() / AppExecFwk::Constants::BASE_USER_RANGE;
    }

    uint64_t intentId = 0;
    ExecuteParam execParam;
    execParam.callerBundleName = callerBundleName;
    InsightIntentExecuteRecordParam addParam;
    addParam.key = key;
    addParam.callerToken = callerToken;
    addParam.bundleName = param->bundleName_;
    addParam.execParam = execParam;
    result = AddRecord(addParam, intentId);
    if (result != ERR_OK) {
        TAG_LOGE(AAFwkTag::INTENT, "add record failed, result:%{public}d", result);
        return result;
    }
    param->intentId_ = intentId;
    return ERR_OK;
}

std::shared_ptr<AbilityRuntime::InsightIntentEntityInfo> InsightIntentExecuteManager::CheckEntityQueryable(
    const ExtractInsightIntentInfo& intentInfo, const std::string& className,
    const AppExecFwk::InsightIntentQueryEntityParam& queryEntityParam)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    if (className.empty()) {
        TAG_LOGW(AAFwkTag::INTENT, "className is empty");
        return nullptr;
    }

    if (queryEntityParam.queryType_.compare("byProperty") == 0 && queryEntityParam.parameters_ == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "parameters is nullptr");
        return nullptr;
    }

    if (intentInfo.entities.size() <= 0) {
        return nullptr;
    }

    for (size_t i = 0; i < intentInfo.entities.size(); i++) {
        const auto& entity = intentInfo.entities[i];
        TAG_LOGD(AAFwkTag::INTENT, "queryClassName:%{public}s, entityid:%{public}s, className:%{public}s,"
            "parentClassName:%{public}s, isQueryable:%{public}d, supportedProperty count:%{public}zu",
            className.c_str(), entity.entityId.c_str(), entity.className.c_str(), entity.parentClassName.c_str(),
            entity.isQueryable(), entity.supportedQueryProperties.size());

        if (!entity.isQueryable() || entity.className.compare(className) != 0) {
            continue;
        }

        if (queryEntityParam.queryType_.compare("all") == 0) {
            return std::make_shared<AbilityRuntime::InsightIntentEntityInfo>(entity);
        }

        bool found = true;
        auto queryKeys = queryEntityParam.parameters_->KeySet();
        for (const std::string& key : queryKeys) {
            TAG_LOGD(AAFwkTag::INTENT, "start check query key %{public}s", key.c_str());
            auto it = std::find(entity.supportedQueryProperties.begin(), entity.supportedQueryProperties.end(), key);
            if (it == entity.supportedQueryProperties.end()) {
                TAG_LOGW(AAFwkTag::INTENT, "query key %{public}s not found in supportedQueryProperties", key.c_str());
                found = false;
                break;
            }
        }
        if (found) {
            return std::make_shared<AbilityRuntime::InsightIntentEntityInfo>(entity);
        }
    }
    return nullptr;
}

std::string InsightIntentExecuteManager::GetAbilityNameFromMatched(
    AbilityRuntime::ExtractInsightIntentGenericInfo &info)
{
    if (info.currentType == AbilityRuntime::InfoType::Entry) {
        return info.get<AbilityRuntime::InsightIntentEntryInfo>().abilityName;
    }
    if (info.currentType == AbilityRuntime::InfoType::Page) {
        return info.get<AbilityRuntime::InsightIntentPageInfo>().uiAbility;
    }
    if (info.currentType == AbilityRuntime::InfoType::Form) {
        return info.get<AbilityRuntime::InsightIntentFormInfo>().abilityName;
    }
    return "";
}

int32_t InsightIntentExecuteManager::GenerateQueryEntityWant(
    const std::shared_ptr<AppExecFwk::InsightIntentQueryParam> &param, Want &want)
{
    TAG_LOGD(AAFwkTag::INTENT, "called");
    if (param == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "null param");
        return ERR_INVALID_VALUE;
    }

    ExtractInsightIntentInfo intentInfo;
    DelayedSingleton<AbilityRuntime::InsightIntentDbCache>::GetInstance()->GetInsightIntentInfo(
        AbilityRuntime::IntentKey{param->bundleName_, param->moduleName_, param->intentName_, param->userId_},
        intentInfo);

    auto entity = CheckEntityQueryable(intentInfo, param->className_, param->queryEntityParam_);
    if (entity == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "target intent is not queryable, bundle:%{public}s, module:%{public}s,"
            "intent:%{public}s", param->bundleName_.c_str(), param->moduleName_.c_str(), param->intentName_.c_str());
        return INTENT_NOT_EXIST;
    }

    auto abilityName = GetAbilityNameFromMatched(intentInfo.genericInfo);
    if (abilityName.empty()) {
        abilityName = GetMainElementName(param->bundleName_, param->moduleName_, param->userId_);
    }
    if (abilityName.empty()) {
        TAG_LOGE(AAFwkTag::INTENT, "ability name empty");
        return ERR_INVALID_VALUE;
    }
    want.SetElementName("", param->bundleName_, abilityName, param->moduleName_);

    BuildQueryEntityWantParams(want, *param);
    intentInfo.decoratorFile = entity->decoratorFile;
    TAG_LOGD(AAFwkTag::INTENT, "intentId %{public}" PRIu64 ", arkTSMode is %{public}s, srcEntry is %{public}s,"
        "intentName is %{public}s, className is %{public}s, queryType is %{public}s", param->intentId_,
        intentInfo.arkTSMode.c_str(), intentInfo.decoratorFile.c_str(), param->intentName_.c_str(),
        param->className_.c_str(), param->queryEntityParam_.queryType_.c_str());
    SetQueryEntityWantExtras(want, *param, intentInfo);
    return ERR_OK;
}

void InsightIntentExecuteManager::BuildQueryEntityWantParams(Want &want,
    const AppExecFwk::InsightIntentQueryParam &param)
{
    WantParams wantParams;
    sptr<AAFwk::IWantParams> pExecuteParams = WantParamWrapper::Box(wantParams);
    if (pExecuteParams != nullptr) {
        wantParams.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_PARAM, pExecuteParams);
    }
    if (param.queryEntityParam_.parameters_ != nullptr) {
        sptr<AAFwk::IWantParams> pQueryEntityParams = WantParamWrapper::Box(*param.queryEntityParam_.parameters_);
        wantParams.SetParam(INSIGHT_INTENT_QUERY_ENTITY_PARAM_PARAM, pQueryEntityParams);
    }
    want.SetParams(wantParams);
}

void InsightIntentExecuteManager::SetQueryEntityWantExtras(Want &want,
    const AppExecFwk::InsightIntentQueryParam &param,
    const AbilityRuntime::ExtractInsightIntentInfo &intentInfo)
{
    want.SetParam(INSIGHT_INTENT_ARKTS_MODE, intentInfo.arkTSMode);
    want.SetParam(INSIGHT_INTENT_SRC_ENTRANCE, intentInfo.decoratorFile);
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_NAME, param.intentName_);
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_MODE,
        static_cast<int32_t>(AppExecFwk::ExecuteMode::UI_ABILITY_BACKGROUND));
    want.SetParam(INSIGHT_INTENT_EXECUTE_PARAM_ID, std::to_string(param.intentId_));
    want.SetParam(INSIGHT_INTENT_DECORATOR_TYPE, static_cast<int>(InsightIntentType::DECOR_QUERY_ENTITY));
    want.SetParam(INSIGHT_INTENT_QUERY_ENTITY_CLASS_NAME, param.className_);
    want.SetParam(INSIGHT_INTENT_QUERY_TYPE, param.queryEntityParam_.queryType_);
}

namespace {
class InsightIntentWillExecuteDeathRecipient : public IRemoteObject::DeathRecipient {
public:
    explicit InsightIntentWillExecuteDeathRecipient(pid_t pid) : pid_(pid) {}

    void OnRemoteDied(const wptr<IRemoteObject> &remote) override
    {
        DelayedSingleton<InsightIntentExecuteManager>::GetInstance()
            ->RemoveInsightIntentWillExecuteCallback(pid_);
    }

private:
    pid_t pid_ = 0;
};
} // namespace

int32_t InsightIntentExecuteManager::RegisterWillInsightIntentExecuteCallback(
    pid_t pid, const sptr<IRemoteObject> &callback)
{
    TAG_LOGD(AAFwkTag::INTENT, "register will insight intent execute callback, pid:%{public}d", pid);
    auto proxy = iface_cast<IInsightIntentWillExecuteCallback>(callback);
    if (proxy == nullptr) {
        TAG_LOGE(AAFwkTag::INTENT, "iface_cast failed");
        return ERR_INVALID_VALUE;
    }
    sptr<IRemoteObject::DeathRecipient> deathRecipient =
        new (std::nothrow) InsightIntentWillExecuteDeathRecipient(pid);
    if (deathRecipient != nullptr) {
        callback->AddDeathRecipient(deathRecipient);
    } else {
        TAG_LOGE(AAFwkTag::INTENT, "new death recipient failed");
    }
    std::lock_guard<std::mutex> lock(insightIntentWillExecuteMutex_);
    insightIntentWillExecuteCallbacks_[pid] = proxy;
    return ERR_OK;
}

int32_t InsightIntentExecuteManager::UnregisterWillInsightIntentExecuteCallback(pid_t pid)
{
    TAG_LOGD(AAFwkTag::INTENT, "unregister will insight intent execute callback, pid:%{public}d", pid);
    std::lock_guard<std::mutex> lock(insightIntentWillExecuteMutex_);
    insightIntentWillExecuteCallbacks_.erase(pid);
    return ERR_OK;
}

void InsightIntentExecuteManager::NotifyInsightIntentWillExecute(
    pid_t pid, const AppExecFwk::InsightIntentExecutionInfo &info)
{
    TAG_LOGD(AAFwkTag::INTENT, "notify will insight intent execute, pid:%{public}d, intent:%{public}s",
        pid, info.intentName.c_str());
    sptr<IInsightIntentWillExecuteCallback> callback;
    {
        std::lock_guard<std::mutex> lock(insightIntentWillExecuteMutex_);
        auto it = insightIntentWillExecuteCallbacks_.find(pid);
        if (it == insightIntentWillExecuteCallbacks_.end()) {
            return;
        }
        callback = it->second;
    }
    if (callback != nullptr) {
        callback->OnWillInsightIntentExecute(info);
    }
}

void InsightIntentExecuteManager::RemoveInsightIntentWillExecuteCallback(pid_t pid)
{
    TAG_LOGD(AAFwkTag::INTENT, "remove will insight intent execute callback, pid:%{public}d", pid);
    std::lock_guard<std::mutex> lock(insightIntentWillExecuteMutex_);
    insightIntentWillExecuteCallbacks_.erase(pid);
}

void InsightIntentExecuteManager::SetInsightIntentExecutionInfo(uint64_t intentId,
    const AppExecFwk::InsightIntentExecutionInfo &info)
{
    std::lock_guard<ffrt::mutex> lock(mutex_);
    auto it = records_.find(intentId);
    if (it == records_.end() || it->second == nullptr) {
        TAG_LOGW(AAFwkTag::INTENT, "record not found, intentId: %{public}" PRIu64, intentId);
        return;
    }
    it->second->executionInfo = info;
}
} // namespace AAFwk
} // namespace OHOS
