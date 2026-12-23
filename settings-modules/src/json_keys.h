// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <string_view>
namespace cutefish::csm::detail {
// Reject duplicate (including escaped) member names after successful JSON syntax validation.
bool uniqueJsonKeys(std::string_view utf8);
}
