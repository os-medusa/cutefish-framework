// SPDX-License-Identifier: BSD-3-Clause
#include "cutefish/display/icc_file.h"

#include <fcntl.h>
#include <string>
#include <sys/stat.h>

namespace cutefish::display {
base::dbus::UnixFd openIccProfile(std::string_view path)
{
    if (path.empty() || path.front() != '/' || path.find('\0') != std::string_view::npos)
        return {};
    const std::string name(path);
    auto fd = base::dbus::UnixFd::adopt(open(name.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
    struct stat st {};
    if (!fd.isValid() || fstat(fd.fd(), &st) != 0 || !S_ISREG(st.st_mode)
        || st.st_size < 132 || st.st_size > 4 * 1024 * 1024)
        return {};
    return fd;
}
}
