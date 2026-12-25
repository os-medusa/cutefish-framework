# Cutefish Framework

Shared system APIs for Cutefish components and applications, on the
[cutefish-toolkit](https://github.com/cutefishos/cutefish-toolkit) base
library:

- `clients/`: clients of system services (accounts, appearance, audio,
  BlueZ, display, NetworkManager, power profiles, time and date, UPower), one
  library each, in the `CutefishClients` package.
- `files/`: file listing, MIME types, operations, trash, volumes and
  thumbnails, in the `CutefishFiles` package.
- `pdf/`: PDF documents (pages, rendering, text, search, links, outline)
  read with [PDFium](https://pdfium.googlesource.com/pdfium/), in the
  `CutefishPdf` package.

Display clients can decode a `DisplayConfig1.GetOutputColorState` JSON reply
with `cutefish/display/output_color.h` (link `Cutefish::DisplayClient`).
Select by physical output ID, then compare the returned compositor instance,
topology generation and revision to the current display state before offering
a preview. A missing method or unknown version is not support for HDR.
Optional `targetHeadroom` and `sdrIcc` are read-only diagnostics.

## Dependencies

### Debian/Ubuntu

```shell
sudo apt install cmake pkg-config build-essential git curl \
    libicu-dev libpng-dev \
    libpipewire-0.3-dev libspa-0.2-dev libgtest-dev \
    libfreetype-dev libharfbuzz-dev liblcms2-dev libopenjp2-7-dev libjpeg-dev zlib1g-dev \
    libhwy-dev libabsl-dev
```

### Arch Linux

```shell
sudo pacman -S --needed base-devel cmake pkgconf git curl \
    icu libpng pipewire gtest \
    freetype2 harfbuzz lcms2 openjpeg2 libjpeg-turbo zlib highway abseil-cpp
```

and [cutefish-toolkit](https://github.com/cutefishos/cutefish-toolkit).

## Build and Install

PDFium is fetched at a pinned revision and built into `cutefish-pdf`:

```shell
scripts/fetch-pdfium.sh
mkdir build
cd build
cmake ..
make
sudo make install
```

## License

BSD-3-Clause; see [LICENSE](LICENSE). PDFium, built into `cutefish-pdf`, is
under its own BSD-style licence, in `third_party/pdfium/LICENSE` once
fetched; its bundled AGG 2.3 under the notices in its sources.

### Live SDR display profiles
The display client accepts only the optional `iccSelectable` capability and
valid per-output SDR diagnostics from GetOutputColorState v1. A portal-selected
local file may be opened with `openIccProfile`; only a UnixFd ("h") and the
exact compositor instance, generation, revision, and physical ID cross D-Bus
via PreviewOutputIcc. PreviewClearOutputIcc sends no dummy descriptor. The
compositor independently snapshots/validates bytes. Older compositors retain
their existing HDR/layout behavior and never gain a fake profile chooser.

One DisplayClient tracks shared operations and matches its own preview token
to the exact acknowledged revision. For ICC, Keep/Revert use the result-bearing
configuration methods so failed persistence is not mistaken for a confirmed
profile. Optional sdrIcc.previewing/previewPresented distinguish a physically
accepted but not-yet-saved profile from both a saved choice and a pending one. The compositor owns the preview deadline, rollback and durable store.

The versioned DisplayClient library has SONAME 2 (the C++ object layout
changed). Rebuild and deploy **all** DisplayClient consumers, including
cutefish-core services and Settings, against these headers/library. Do not
replace libcutefish-display-client.so.1 with a symlink to .so.2. This ABI bump
does not change existing D-Bus signatures.

### Confirmed output presentation and software luminance
`readOutputColorSnapshot` retains the v2 OutputColorState separately from
optional typed presentation/linear luminance diagnostics. Older or missing
groups do not acquire new controls; inconsistent/unknown routes cannot
certify visible HDR or SDR. Existing DisplayClient/OutputColorState/Screen
public object layouts and the legacy reader stay unchanged (SONAME 2).
`PreviewOutputSoftwareLuminance` accepts the exact instance, topology,
revision and physical output plus a 100–1000 permille linear rendering
gain. It uses the same owner-bound, result-bearing confirmation path as ICC.
The compositor supplies actual/saved values; this is not a hardware backlight,
PWM/DC or electrical-power API.
