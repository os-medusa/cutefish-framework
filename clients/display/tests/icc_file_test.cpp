// SPDX-License-Identifier: BSD-3-Clause
#include <gtest/gtest.h>
#include <fcntl.h>
#include <cstdlib>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>
#include "cutefish/display/icc_file.h"

using cutefish::display::openIccProfile;

TEST(IccFile, OpensRegularReadOnlyFileAndRefusesUnsafeOrLargeSelections)
{
    char pattern[] = "/tmp/cutefish-icc-client-XXXXXX";
    const auto* dir = mkdtemp(pattern);
    ASSERT_NE(dir, nullptr);
    struct Cleanup {
        const char* path;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(path,error); }
    } cleanup{dir};
    const auto file = std::string(dir) + "/profile.icc";
    const int raw = open(file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    ASSERT_GE(raw, 0);
    const auto owned = cutefish::base::dbus::UnixFd::adopt(raw);
    ASSERT_EQ(ftruncate(raw, 132), 0);
    auto selected = openIccProfile(file);
    ASSERT_TRUE(selected.isValid());
    EXPECT_EQ(fcntl(selected.fd(), F_GETFL) & O_ACCMODE, O_RDONLY);
    EXPECT_NE(fcntl(selected.fd(), F_GETFD) & FD_CLOEXEC, 0);
    const auto link = std::string(dir) + "/symlink.icc";
    ASSERT_EQ(symlink(file.c_str(), link.c_str()), 0);
    EXPECT_FALSE(openIccProfile(link).isValid());
    const auto fifo = std::string(dir) + "/fifo.icc";
    ASSERT_EQ(mkfifo(fifo.c_str(), 0600), 0);
    EXPECT_FALSE(openIccProfile(fifo).isValid());
    EXPECT_FALSE(openIccProfile(dir).isValid());
    EXPECT_FALSE(openIccProfile("relative.icc").isValid());
    ASSERT_EQ(ftruncate(raw, 4 * 1024 * 1024 + 1), 0);
    EXPECT_FALSE(openIccProfile(file).isValid());
    ASSERT_EQ(ftruncate(raw, 131), 0);
    EXPECT_FALSE(openIccProfile(file).isValid());
}
