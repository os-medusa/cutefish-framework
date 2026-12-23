// SPDX-License-Identifier: BSD-3-Clause
#include <CutefishSettingsModules/Manifest.h>
#include <cstdio>
int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fputs("Usage: cutefish-csm-validate MODULE-ID.json\n", stderr);
        return 2;
    }
    if (!cutefish::csm::validateManagedManifest(argv[1])) {
        std::fputs("Invalid managed manifest, filename, or module ID.\n", stderr);
        return 1;
    }
    std::puts("Valid Cutefish Settings Module (manifest 2, protocol 1).");
    return 0;
}
