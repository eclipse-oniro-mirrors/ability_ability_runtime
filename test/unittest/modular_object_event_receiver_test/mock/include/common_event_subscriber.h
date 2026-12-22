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

#ifndef MOCK_COMMON_EVENT_SUBSCRIBER_H
#define MOCK_COMMON_EVENT_SUBSCRIBER_H

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace OHOS {
namespace AAFwk {
class Want {
public:
    Want() = default;
    ~Want() = default;

    Want &SetAction(const std::string &action)
    {
        action_ = action;
        return *this;
    }

    const std::string &GetActionRef() const
    {
        return action_;
    }

    Want &SetBundleName(const std::string &bundleName)
    {
        bundleName_ = bundleName;
        return *this;
    }

    const std::string &GetBundleNameRef() const
    {
        return bundleName_;
    }

    Want &SetIntParam(const std::string &key, int32_t value)
    {
        intParams_[key] = value;
        return *this;
    }

    int32_t GetIntParam(const std::string &key, int32_t defaultValue) const
    {
        auto it = intParams_.find(key);
        return it == intParams_.end() ? defaultValue : it->second;
    }

private:
    std::string action_;
    std::string bundleName_;
    std::map<std::string, int32_t> intParams_;
};
}  // namespace AAFwk

namespace EventFwk {
class MatchingSkills {
public:
    MatchingSkills() = default;
    ~MatchingSkills() = default;

    void AddEvent(const std::string &event)
    {
        events_.push_back(event);
    }

private:
    std::vector<std::string> events_;
};

class CommonEventSubscribeInfo {
public:
    CommonEventSubscribeInfo() = default;
    ~CommonEventSubscribeInfo() = default;

    explicit CommonEventSubscribeInfo(const MatchingSkills &skills) : skills_(skills) {}

private:
    MatchingSkills skills_;
};

class CommonEventData {
public:
    CommonEventData() = default;
    ~CommonEventData() = default;

    void SetWant(const AAFwk::Want &want)
    {
        want_ = want;
    }

    const AAFwk::Want &GetWant() const
    {
        return want_;
    }

    void SetCode(int32_t code)
    {
        code_ = code;
    }

    int32_t GetCode() const
    {
        return code_;
    }

private:
    AAFwk::Want want_;
    int32_t code_ = 0;
};

class CommonEventSubscriber {
public:
    CommonEventSubscriber() = default;
    explicit CommonEventSubscriber(const CommonEventSubscribeInfo &subscribeInfo) {}
    virtual ~CommonEventSubscriber() = default;

    virtual void OnReceiveEvent(const CommonEventData &data) = 0;
};
}  // namespace EventFwk
}  // namespace OHOS
#endif  // MOCK_COMMON_EVENT_SUBSCRIBER_H
