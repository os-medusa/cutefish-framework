// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <optional>
#include <string>

namespace cutefish::csm {
inline constexpr int manifestVersion = 2;
struct Manifest {
    std::string id, title, icon, category, keywords;
    bool controls = false; // Absent by default; never an OS privilege.
};

bool validModuleId(const std::string& id);
// Offline packaging validation, never executes a module.
bool validateManagedManifest(const std::string& path);
// Validate one basename at an already opened directory descriptor, rejecting symlinks.
// The caller owns the fd; determining whether the directory is trusted is host policy.
std::optional<Manifest> readManifestFile(int dirfd, const std::string& filename, const std::string& locale);
}
