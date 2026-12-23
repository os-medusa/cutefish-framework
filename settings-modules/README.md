# Cutefish Settings Modules

This Framework package defines one way for an application to contribute a
native Cutefish Settings page. The package supplies the **contract**, not a
renderer or a privileged broker. Listing a manifest never executes its provider.

**Application developers:** start with [the wire and packaging guide](docs/managed-settings-modules.md).
Use [Chroma Atlas](examples/managed-page/) for a read-only list, or
[Harbor](examples/harbor/) for ordinary editable preferences. Both are small
Python examples; Rust or any other language can implement the same protocol.
Install a manifest and a separate provider. Do not link Qt, Toolkit, C++ or
the native library merely to write a provider. Only Python providers that
import `cutefish_csm` need the Python SDK at runtime.

**Host developers:** link the versioned C++20 library for manifest loading,
validated request encoding and reply decoding:

```cmake
find_package(CutefishSettingsModules 1 CONFIG REQUIRED)
target_link_libraries(myhost PRIVATE Cutefish::SettingsModules)
```

Include `<CutefishSettingsModules/Manifest.h>` and
`<CutefishSettingsModules/Protocol.h>`. Discovery policy, package ownership
and trust checks, process supervision, enforcing the negotiated capability
upon interaction, and native rendering remain in the host. A positive result
from `cutefish-csm-validate` checks metadata; it does not assert that the
application is trusted.

**Build only this package** from the Framework repository root (requires CMake,
C++20, pkg-config and json-c ≥0.15; no Toolkit or PDFium):

```sh
prefix=$(mktemp -d)
cmake -S . -B build-csm -DCUTEFISH_SETTINGS_MODULES_ONLY=ON \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix"
cmake --build build-csm
ctest --test-dir build-csm --output-on-failure
cmake --install build-csm
"$prefix/bin/cutefish-csm-validate" settings-modules/examples/harbor/org.example.Harbor.json
# Pass -DCMAKE_PREFIX_PATH="$prefix" when configuring a separate host/consumer.
```

### Packaging

The shared library is `libcutefish-settings-modules.so.1`. Headers, an exported
CMake package, `cutefish-csm-validate`, two JSON schemas, documentation, a
standard-library-only Python adapter, and two inert example recipes ship with it.
Manifests in the example data directory do *not* register anything in Settings.
Distributors may split runtime, development and Python/data components. Settings
needs the library at runtime and the CMake development files to build. Sfera's
Rust viewer only speaks the wire protocol and needs neither C++ nor the Python SDK.

The relocatable CMake package exports `Cutefish::csm-validate` and
`CutefishSettingsModules_{SDK_DIR,SCHEMA_DIR,HARBOR_DIR,ATLAS_DIR}` (one variable per
suffix). When packaging for a nonstandard prefix, ensure Python providers import
the SDK from that trusted installation or ship their own copy beside the helper.
