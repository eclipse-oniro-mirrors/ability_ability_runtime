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

#include "abilitymgrinsightintentexecuteresultsecond_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <fuzzer/FuzzedDataProvider.h>
#include <memory>
#include <string>
#include <vector>

#include "insight_intent_execute_result.h"

using namespace OHOS::AAFwk;
using namespace OHOS::AppExecFwk;

namespace OHOS {
namespace {
constexpr size_t STRING_MAX_LENGTH = 128;
}

void ExerciseInteractionUIMarshalling(FuzzedDataProvider &fdp)
{
    // Base InteractionUI marshalling / unmarshalling.
    InteractionUI base;
    base.interactionUIType = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    Parcel baseParcel;
    base.Marshalling(baseParcel);
    auto baseBack = InteractionUI::Unmarshalling(baseParcel);

    // Modal UI extension round trip.
    auto modal = std::make_shared<InteractionModalUIExtension>();
    modal->interactionUIType = INTERACTION_UI_TYPE_MODAL_UIEXTENSION;
    modal->bundleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    modal->abilityName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    modal->moduleName = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    modal->uiExtensionType = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    modal->uri = fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH);
    Parcel modalParcel;
    modal->Marshalling(modalParcel);
    auto modalBack = InteractionModalUIExtension::UnmarshallingModal(modalParcel);

    // Text UI round trip.
    auto text = std::make_shared<InteractionText>();
    text->interactionUIType = INTERACTION_UI_TYPE_TEXT;
    text->buttons.push_back(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    text->buttons.push_back(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    Parcel textParcel;
    text->Marshalling(textParcel);
    auto textBack = InteractionText::UnmarshallingText(textParcel);

    // InteractionInfo marshalling / ReadFromParcel with a modal UI.
    InteractionInfo info;
    info.interactionUI = modal;
    Parcel infoParcel;
    info.Marshalling(infoParcel);
    InteractionInfo infoBack;
    infoBack.ReadFromParcel(infoParcel);

    // InteractionInfo with no UI.
    InteractionInfo emptyInfo;
    Parcel emptyInfoParcel;
    emptyInfo.Marshalling(emptyInfoParcel);
    InteractionInfo emptyInfoBack;
    emptyInfoBack.ReadFromParcel(emptyInfoParcel);
}

void ExerciseResultMarshalling(FuzzedDataProvider &fdp)
{
    // Marshal then unmarshal a result without interaction info.
    auto result = std::make_shared<InsightIntentExecuteResult>();
    result->innerErr = fdp.ConsumeIntegral<int32_t>();
    result->code = fdp.ConsumeIntegral<int32_t>();
    result->flags = fdp.ConsumeIntegral<int32_t>();
    result->uris.push_back("file:///data/fuzz");
    result->isDecorator = fdp.ConsumeBool();
    result->isNeedDelayResult = fdp.ConsumeBool();
    result->isQueryEntity = fdp.ConsumeBool();

    Parcel parcel;
    result->Marshalling(parcel);
    auto unmarshalled = InsightIntentExecuteResult::Unmarshalling(parcel);
    if (unmarshalled != nullptr) {
        delete unmarshalled;
    }

    (void)result->ToJsonString();
    (void)result->BuildFunctionResult();
    InsightIntentExecuteResult::CheckResult(result->result);
}

void ExerciseFromJsonString(FuzzedDataProvider &fdp)
{
    // FromJsonString: invalid inputs.
    InsightIntentExecuteResult fromInvalid;
    fromInvalid.FromJsonString(fdp.ConsumeRandomLengthString(STRING_MAX_LENGTH));
    fromInvalid.FromJsonString("");

    // FromJsonString: valid modal UI extension.
    const std::string kModalJson =
        R"({"innerErr":0,"code":1,"flags":2,"uris":["file:///a"],"isDecorator":true,)"
        R"("isNeedDelayResult":true,"isQueryEntity":true,"result":null,"queryResults":[],)"
        R"("interactionInfo":{"interactionUI":{"interactionUIType":"MODAL_UIEXTENSION",)"
        R"("bundleName":"com.example","moduleName":"entry","abilityName":"MainAbility",)"
        R"("uiExtensionType":"sys/commonUI","uri":"datashare:///com.example"}}})";
    InsightIntentExecuteResult fromModal;
    fromModal.FromJsonString(kModalJson);

    // FromJsonString: valid text UI.
    const std::string kTextJson =
        R"({"interactionInfo":{"interactionUI":)"
        R"({"interactionUIType":"TEXT","buttons":["Yes","No"]}}})";
    InsightIntentExecuteResult fromText;
    fromText.FromJsonString(kTextJson);
}

void ExerciseCheckInteractionInfo()
{
    // CheckInteractionInfo: valid / invalid branches.
    InteractionInfo validModal;
    auto validUI = std::make_shared<InteractionModalUIExtension>();
    validUI->interactionUIType = INTERACTION_UI_TYPE_MODAL_UIEXTENSION;
    validUI->bundleName = "com.example";
    validUI->moduleName = "entry";
    validUI->abilityName = "MainAbility";
    validUI->uiExtensionType = "sys/commonUI";
    validModal.interactionUI = validUI;
    InsightIntentExecuteResult::CheckInteractionInfo(validModal);

    InteractionInfo invalidModal;
    auto invalidUI = std::make_shared<InteractionModalUIExtension>();
    invalidUI->interactionUIType = INTERACTION_UI_TYPE_MODAL_UIEXTENSION;
    invalidModal.interactionUI = invalidUI;
    InsightIntentExecuteResult::CheckInteractionInfo(invalidModal);

    InteractionInfo nullUI;
    InsightIntentExecuteResult::CheckInteractionInfo(nullUI);

    InteractionInfo badType;
    auto badTypeUI = std::make_shared<InteractionUI>();
    badTypeUI->interactionUIType = "UNKNOWN_TYPE";
    badType.interactionUI = badTypeUI;
    InsightIntentExecuteResult::CheckInteractionInfo(badType);

    InteractionInfo emptyType;
    auto emptyTypeUI = std::make_shared<InteractionUI>();
    emptyTypeUI->interactionUIType = "";
    emptyType.interactionUI = emptyTypeUI;
    InsightIntentExecuteResult::CheckInteractionInfo(emptyType);

    InteractionInfo textUI;
    auto textValid = std::make_shared<InteractionText>();
    textValid->interactionUIType = INTERACTION_UI_TYPE_TEXT;
    textUI.interactionUI = textValid;
    InsightIntentExecuteResult::CheckInteractionInfo(textUI);
}

bool DoSomethingInterestingWithMyAPI(const uint8_t *data, size_t size)
{
    FuzzedDataProvider fdp(data, size);
    ExerciseInteractionUIMarshalling(fdp);
    ExerciseResultMarshalling(fdp);
    ExerciseFromJsonString(fdp);
    ExerciseCheckInteractionInfo();
    return true;
}
} // namespace OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == nullptr || size == 0) {
        return 0;
    }
    OHOS::DoSomethingInterestingWithMyAPI(data, size);
    return 0;
}