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

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <iterator>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>

#include <gtest/gtest.h>

#include "child_process_args.h"
#include "child_process_request.h"
#include "hilog_tag_wrapper.h"
#include "message_parcel.h"
#include "string_ex.h"

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AppExecFwk {
namespace {
constexpr int32_t FD_KEY_MAX_LENGTH = CHILD_PROCESS_ARGS_FD_KEY_MAX_LENGTH;
constexpr int32_t FDS_MAX_COUNT = CHILD_PROCESS_ARGS_FDS_MAX_COUNT;

int32_t OpenTestFd()
{
    return open("/dev/null", O_RDONLY);
}

bool IsFdClosed(int32_t fd)
{
    return (fd < 0) || (fcntl(fd, F_GETFD) == -1 && errno == EBADF);
}

// Snapshot the current process fd table, used to detect fd leaks.
std::set<int32_t> ListOpenFds()
{
    std::set<int32_t> fds;
    DIR *dir = opendir("/proc/self/fd");
    if (dir == nullptr) {
        return fds;
    }
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (!isdigit(static_cast<unsigned char>(entry->d_name[0]))) {
            continue;
        }
        int32_t fd = atoi(entry->d_name);
        if (fd >= 0) {
            fds.insert(fd);
        }
    }
    closedir(dir);
    return fds;
}

std::vector<int32_t> GetNewlyOpenedFds(const std::set<int32_t> &before, const std::set<int32_t> &after)
{
    std::vector<int32_t> diff;
    std::set_difference(after.begin(), after.end(), before.begin(), before.end(), std::back_inserter(diff));
    return diff;
}

// Warm up hilog before taking fd snapshots, so that the lazily opened hilog socket
// will not be mistaken for a leaked fd.
void WarmUpHilog()
{
    TAG_LOGD(AAFwkTag::TEST, "warm up hilog before fd snapshot");
}
} // namespace

class ChildProcessArgsTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp() override;
    void TearDown() override;
};

void ChildProcessArgsTest::SetUpTestCase()
{}

void ChildProcessArgsTest::TearDownTestCase()
{}

void ChildProcessArgsTest::SetUp()
{
    WarmUpHilog();
}

void ChildProcessArgsTest::TearDown()
{}

/**
 * @tc.number: ChildProcessArgs_0100
 * @tc.desc: Test ChildProcessArgs Marshalling and ReadFromParcel round trip with real fds
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0100, TestSize.Level1)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0100 called.");
    int32_t fd1 = OpenTestFd();
    int32_t fd2 = OpenTestFd();
    ASSERT_GE(fd1, 0);
    ASSERT_GE(fd2, 0);

    MessageParcel parcel;
    ChildProcessArgs src;
    src.entryParams = "entryParams";
    src.fds.emplace("k1", fd1);
    src.fds.emplace("k2", fd2);
    ASSERT_TRUE(src.Marshalling(parcel));

    auto before = ListOpenFds();
    ChildProcessArgs dst;
    EXPECT_TRUE(dst.ReadFromParcel(parcel));
    auto after = ListOpenFds();

    // fds read from the parcel are newly owned by dst, they are open now.
    EXPECT_EQ(dst.entryParams, "entryParams");
    ASSERT_EQ(dst.fds.size(), 2UL);
    EXPECT_NE(dst.fds.find("k1"), dst.fds.end());
    EXPECT_NE(dst.fds.find("k2"), dst.fds.end());
    int32_t readFd1 = dst.fds["k1"];
    int32_t readFd2 = dst.fds["k2"];
    EXPECT_FALSE(IsFdClosed(readFd1));
    EXPECT_FALSE(IsFdClosed(readFd2));
    // Reading the fds does not leak: only the two owned by dst appear, they are closed below.
    auto newFds = GetNewlyOpenedFds(before, after);
    EXPECT_TRUE(newFds.size() <= 2) << "unexpected extra fds opened";

    // CloseFds releases the ownership: dst fds closed, caller owned fds unaffected.
    dst.CloseFds();
    EXPECT_TRUE(dst.fds.empty());
    EXPECT_TRUE(IsFdClosed(readFd1));
    EXPECT_TRUE(IsFdClosed(readFd2));
    EXPECT_FALSE(IsFdClosed(fd1));
    EXPECT_FALSE(IsFdClosed(fd2));

    close(fd1);
    close(fd2);
}

/**
 * @tc.number: ChildProcessArgs_0200
 * @tc.desc: Test ReadFromParcel fails and closes fds already read when a key is over length
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0200, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0200 called.");
    int32_t fd1 = OpenTestFd();
    int32_t fd2 = OpenTestFd();
    ASSERT_GE(fd1, 0);
    ASSERT_GE(fd2, 0);

    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(3)); // fdsSize
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("k1")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd1));
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("k2")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd2));
    // third key exceeds CHILD_PROCESS_ARGS_FD_KEY_MAX_LENGTH
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16(std::string(FD_KEY_MAX_LENGTH + 1, 'a'))));

    auto before = ListOpenFds();
    ChildProcessArgs args;
    EXPECT_FALSE(args.ReadFromParcel(parcel));
    auto after = ListOpenFds();

    // fds read before the failure must be closed, no fd leak.
    auto newFds = GetNewlyOpenedFds(before, after);
    std::string leaked;
    for (auto fd : newFds) {
        leaked += std::to_string(fd) + ",";
    }
    EXPECT_TRUE(newFds.empty()) << "leaked fds: " << leaked;
    EXPECT_TRUE(args.fds.empty());

    close(fd1);
    close(fd2);
}

/**
 * @tc.number: ChildProcessArgs_0300
 * @tc.desc: Test ReadFromParcel fails and closes fds when keys are duplicated
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0300, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0300 called.");
    int32_t fd1 = OpenTestFd();
    int32_t fd2 = OpenTestFd();
    int32_t fd3 = OpenTestFd();
    ASSERT_GE(fd1, 0);
    ASSERT_GE(fd2, 0);
    ASSERT_GE(fd3, 0);

    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(3)); // fdsSize
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("dup")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd1));
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("dup")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd2));
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("dup")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd3));

    auto before = ListOpenFds();
    ChildProcessArgs args;
    EXPECT_FALSE(args.ReadFromParcel(parcel));
    auto after = ListOpenFds();

    // the fd of the duplicated key must be closed instead of being dropped silently, no fd leak.
    auto newFds = GetNewlyOpenedFds(before, after);
    std::string leaked;
    for (auto fd : newFds) {
        leaked += std::to_string(fd) + ",";
    }
    EXPECT_TRUE(newFds.empty()) << "leaked fds: " << leaked;
    EXPECT_TRUE(args.fds.empty());

    close(fd1);
    close(fd2);
    close(fd3);
}

/**
 * @tc.number: ChildProcessArgs_0400
 * @tc.desc: Test ReadFromParcel fails and closes fds already read when fd object is missing
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0400, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0400 called.");
    int32_t fd1 = OpenTestFd();
    ASSERT_GE(fd1, 0);

    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(2)); // fdsSize claims 2
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("k1")));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd1));
    // key of the second entry, but no fd object follows, ReadFileDescriptor will fail.
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("k2")));

    auto before = ListOpenFds();
    ChildProcessArgs args;
    EXPECT_FALSE(args.ReadFromParcel(parcel));
    auto after = ListOpenFds();

    auto newFds = GetNewlyOpenedFds(before, after);
    std::string leaked;
    for (auto fd : newFds) {
        leaked += std::to_string(fd) + ",";
    }
    EXPECT_TRUE(newFds.empty()) << "leaked fds: " << leaked;
    EXPECT_TRUE(args.fds.empty());

    close(fd1);
}

/**
 * @tc.number: ChildProcessArgs_0500
 * @tc.desc: Test ReadFromParcel fails when fds size is negative
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0500, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0500 called.");
    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(-1)); // negative fdsSize

    ChildProcessArgs args;
    EXPECT_FALSE(args.ReadFromParcel(parcel));
    EXPECT_TRUE(args.fds.empty());
}

/**
 * @tc.number: ChildProcessArgs_0600
 * @tc.desc: Test ReadFromParcel fails when fds size exceeds the max count
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessArgs_0600, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessArgs_0600 called.");
    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(FDS_MAX_COUNT + 1)); // fdsSize exceeds max

    ChildProcessArgs args;
    EXPECT_FALSE(args.ReadFromParcel(parcel));
    EXPECT_TRUE(args.fds.empty());
}

/**
 * @tc.number: CloseFds_0100
 * @tc.desc: Test CloseFds closes real fds, skips invalid fds and clears the map
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, CloseFds_0100, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "CloseFds_0100 called.");
    // empty map: no-op
    ChildProcessArgs args;
    args.CloseFds();
    EXPECT_TRUE(args.fds.empty());

    // map with invalid fd mixed: skipped safely
    int32_t fd1 = OpenTestFd();
    ASSERT_GE(fd1, 0);
    args.fds.emplace("k1", fd1);
    args.fds.emplace("k2", -1);
    args.CloseFds();
    EXPECT_TRUE(args.fds.empty());
    EXPECT_TRUE(IsFdClosed(fd1));

    // idempotent: second call is a no-op
    args.CloseFds();
    EXPECT_TRUE(args.fds.empty());
}

/**
 * @tc.number: Unmarshalling_0100
 * @tc.desc: Test ChildProcessArgs Unmarshalling returns nullptr and does not leak fds on failure
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, Unmarshalling_0100, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "Unmarshalling_0100 called.");
    int32_t fd1 = OpenTestFd();
    ASSERT_GE(fd1, 0);

    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entryParams")));
    ASSERT_TRUE(parcel.WriteInt32(1)); // fdsSize
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16(std::string(FD_KEY_MAX_LENGTH + 1, 'a'))));
    ASSERT_TRUE(parcel.WriteFileDescriptor(fd1));

    auto before = ListOpenFds();
    ChildProcessArgs *obj = ChildProcessArgs::Unmarshalling(parcel);
    EXPECT_EQ(obj, nullptr);
    auto after = ListOpenFds();

    auto newFds = GetNewlyOpenedFds(before, after);
    std::string leaked;
    for (auto fd : newFds) {
        leaked += std::to_string(fd) + ",";
    }
    EXPECT_TRUE(newFds.empty()) << "leaked fds: " << leaked;

    close(fd1);
}

/**
 * @tc.number: ChildProcessRequest_0100
 * @tc.desc: Test ChildProcessRequest ReadFromParcel closes args fds when options read fails
 * @tc.type: FUNC
 */
HWTEST_F(ChildProcessArgsTest, ChildProcessRequest_0100, TestSize.Level2)
{
    TAG_LOGD(AAFwkTag::TEST, "ChildProcessRequest_0100 called.");
    int32_t fd1 = OpenTestFd();
    int32_t fd2 = OpenTestFd();
    ASSERT_GE(fd1, 0);
    ASSERT_GE(fd2, 0);

    MessageParcel parcel;
    ASSERT_TRUE(parcel.WriteString16(Str8ToStr16("entry/Entry"))); // srcEntry
    ASSERT_TRUE(parcel.WriteInt32(1)); // childProcessType
    ASSERT_TRUE(parcel.WriteInt32(1)); // childProcessCount
    ASSERT_TRUE(parcel.WriteBool(false)); // isStartWithDebug
    ASSERT_TRUE(parcel.WriteBool(false)); // isStaticChildProcess
    // args parcelable: valid marker + marshalling
    ASSERT_TRUE(parcel.WriteInt32(1));
    ChildProcessArgs src;
    src.entryParams = "entryParams";
    src.fds.emplace("k1", fd1);
    src.fds.emplace("k2", fd2);
    ASSERT_TRUE(src.Marshalling(parcel));
    // options parcelable: null marker, ReadParcelable returns nullptr
    ASSERT_TRUE(parcel.WriteInt32(0));

    auto before = ListOpenFds();
    ChildProcessRequest request;
    EXPECT_FALSE(request.ReadFromParcel(parcel));
    auto after = ListOpenFds();

    // args were read successfully before options failed, they must be closed, no fd leak.
    auto newFds = GetNewlyOpenedFds(before, after);
    std::string leaked;
    for (auto fd : newFds) {
        leaked += std::to_string(fd) + ",";
    }
    EXPECT_TRUE(newFds.empty()) << "leaked fds: " << leaked;
    EXPECT_TRUE(request.args.fds.empty());

    close(fd1);
    close(fd2);
}
} // namespace AppExecFwk
} // namespace OHOS
