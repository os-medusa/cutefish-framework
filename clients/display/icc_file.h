// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "base/dbus_types.h"
#include <string_view>

namespace cutefish::display {
// The chooser supplied a local path; the compositor receives only the
// descriptor. This quick preflight is not ICC parsing/validation: the server
// validates and snapshots the bytes again before a preview.
base::dbus::UnixFd openIccProfile(std::string_view path);
}
