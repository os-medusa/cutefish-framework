// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cutefish::display {

struct SdrIccState {
    bool configured = false, active = false;
    std::string status; // A path-free backend diagnostic; not a profile filename.
    // configured means the saved choice; previewing can temporarily change the
    // actual accepted frame before a new choice has been persisted.
    bool previewing = false, previewPresented = false;
};

// A single physical output in DisplayConfig1.GetOutputColorState v1. A
// request is not the accepted output state. Peak/white are render targets
// (cd/m²), not measurements of the panel. Zero denotes no reported value.
struct OutputColorState {
    std::string instance, id, status, reason, encoding;
    uint64_t generation = 0, revision = 0;
    bool supported = false, requested = false, active = false;
    bool iccSelectable = false; // Actual current route supports live SDR ICC preview.
    int white = 203, effectiveWhite = 0, scanoutBits = 0, peak = 0;
    std::optional<double> targetHeadroom; // HDR render-target peak / effective SDR white.
    std::optional<SdrIccState> sdrIcc;
};

// The configured transport is distinct from a proven physical route. A
// disabled CRTC cannot be described as showing SDR (or HDR).
enum class CrtcPresentationState { Unknown, Enabled, Disabled };
enum class OutputPresentationRoute { Unknown, Sdr, HdrPq, Blanked, None };

struct OutputPresentationState {
    std::optional<bool> configuredHdrTransport;
    CrtcPresentationState crtc = CrtcPresentationState::Unknown;
    OutputPresentationRoute route = OutputPresentationRoute::Unknown;

    bool pixelsPresented() const
    {
        return route == OutputPresentationRoute::Sdr || route == OutputPresentationRoute::HdrPq;
    }
};

// Screen-space rendering gain in linear light (not hardware backlight,
// perceived brightness, power or DC/PWM control). 1000 is the neutral gain.
struct SoftwareLuminanceState {
    bool selectable = false;
    int requestedPermille = 1000;
    std::optional<int> effectivePermille;
    int confirmedPermille = 1000;
    std::string reason;
};

// Keep OutputColorState's C++ layout unchanged for existing DisplayClient
// consumers. New diagnostic groups are returned by the extended reader.
struct OutputColorSnapshot {
    OutputColorState color;
    std::optional<OutputPresentationState> presentation;
    std::optional<SoftwareLuminanceState> softwareLuminance;
};

std::optional<OutputColorSnapshot> readOutputColorSnapshot(std::string_view json, std::string_view selected);

// Select exactly one physical output. Unsupported versions, missing outputs
// and invalid required fields fail closed. Additive optional fields may be
// absent on older compositors. Compare the instance/generation/revision with
// GetState before exposing mutating controls.
std::optional<OutputColorState> readOutputColorState(std::string_view json, std::string_view selected);

} // namespace cutefish::display
