// SPDX-License-Identifier: BSD-3-Clause
#include "cutefish/display/output_color.h"

#include <charconv>
#include <cmath>
#include <utility>

#include "base/json.h"

namespace cutefish::display {
namespace {
using base::json::Value;

bool parseRevision(const Value &field, uint64_t &out)
{
    const auto text = field.toString();
    if (text.empty())
        return false;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && end == text.data() + text.size();
}

int positiveInteger(const Value &field, int max)
{
    const double n = field.toDouble();
    return std::isfinite(n) && n >= 1 && n <= max && std::trunc(n) == n ? static_cast<int>(n) : 0;
}
std::optional<OutputPresentationState> readPresentation(const Value& row, bool legacyActive)
{
    const bool hasTransport = row.contains("configuredHdrTransport");
    const bool hasCrtc = row.contains("crtcState");
    const bool hasRoute = row.contains("presentationRoute");
    if (!hasTransport && !hasCrtc && !hasRoute)
        return std::nullopt; // Legacy compositor: do not infer new diagnostics.

    OutputPresentationState p;
    auto valid = hasTransport && hasCrtc && hasRoute;
    const auto& transport = row["configuredHdrTransport"];
    if (transport.isBool())
        p.configuredHdrTransport = transport.toBool();
    else if (!transport.isNull())
        valid = false;

    const auto crtc = row["crtcState"].toString();
    if (crtc == "enabled")
        p.crtc = CrtcPresentationState::Enabled;
    else if (crtc == "disabled")
        p.crtc = CrtcPresentationState::Disabled;
    else if (crtc != "unknown")
        valid = false;

    const auto route = row["presentationRoute"].toString();
    if (route == "sdr")
        p.route = OutputPresentationRoute::Sdr;
    else if (route == "hdr-pq")
        p.route = OutputPresentationRoute::HdrPq;
    else if (route == "blanked")
        p.route = OutputPresentationRoute::Blanked;
    else if (route == "none")
        p.route = OutputPresentationRoute::None;
    else if (route != "unknown")
        valid = false;

    // Incomplete, inconsistent or unknown new data must not fall back to an
    // invented SDR/HDR presentation. Keep valid configured intent separately.
    if (!valid || (p.route == OutputPresentationRoute::None && p.crtc != CrtcPresentationState::Disabled)
        || ((p.pixelsPresented() || p.route == OutputPresentationRoute::Blanked)
            && p.crtc != CrtcPresentationState::Enabled)
        || legacyActive != (p.route == OutputPresentationRoute::HdrPq))
        p.route = OutputPresentationRoute::Unknown;
    return p;
}

std::optional<SoftwareLuminanceState> readSoftwareLuminance(
        const Value& row, const std::optional<OutputPresentationState>& presentation)
{
    const auto& field = row["softwareLuminance"];
    if (!field.isObject() || !field["selectable"].isBool() || !field["requestedPermille"].isNumber()
        || !field["confirmedPermille"].isNumber() || !field.contains("effectivePermille")
        || !field["reason"].isString())
        return std::nullopt;
    SoftwareLuminanceState state;
    state.requestedPermille = positiveInteger(field["requestedPermille"], 1000);
    state.confirmedPermille = positiveInteger(field["confirmedPermille"], 1000);
    if (state.requestedPermille < 100 || state.confirmedPermille < 100)
        return std::nullopt;

    const auto& effective = field["effectivePermille"];
    if (!effective.isNull()) {
        if (!effective.isNumber())
            return std::nullopt;
        const int gain = positiveInteger(effective, 1000);
        if (gain < 100)
            return std::nullopt;
        state.effectivePermille = gain;
    }
    if (presentation && !presentation->pixelsPresented())
        state.effectivePermille.reset();
    state.selectable = field["selectable"].toBool() && state.effectivePermille.has_value();
    state.reason = field["reason"].toString();
    return state;
}

std::string encodingFor(OutputPresentationRoute route)
{
    switch (route) {
    case OutputPresentationRoute::Sdr: return "SDR";
    case OutputPresentationRoute::HdrPq: return "BT.2020 RGB / ST 2084 (PQ)";
    case OutputPresentationRoute::Blanked: return "Blanked";
    case OutputPresentationRoute::None: return "No presentation";
    case OutputPresentationRoute::Unknown: return "Unknown";
    }
    return "Unknown";
}

} // namespace

std::optional<OutputColorSnapshot> readOutputColorSnapshot(std::string_view json, std::string_view selected)
{
    if (selected.empty() || json.size() > 1024 * 1024)
        return {};
    const auto doc = Value::parse(json);
    if (!doc || (*doc)["version"].toDouble() != 1 || !(*doc)["outputs"].isArray())
        return {};
    OutputColorSnapshot snapshot;
    auto& state = snapshot.color;
    state.instance = (*doc)["instance"].toString();
    if (state.instance.empty() || !parseRevision((*doc)["generation"], state.generation)
        || !parseRevision((*doc)["revision"], state.revision))
        return {};
    for (const auto &row : (*doc)["outputs"].toArray()) {
        if (row["id"].toString() != selected)
            continue;
        if (!state.id.empty() || !row["supported"].isBool() || !row["requested"].isBool()
            || !row["active"].isBool())
            return {};
        state.white = positiveInteger(row["referenceWhite"], 400);
        if (state.white < 80)
            return {};
        state.id = selected;
        state.status = row["status"].toString();
        state.reason = row["reason"].toString();
        state.encoding = row["outputEncoding"].toString();
        state.supported = row["supported"].toBool();
        state.requested = row["requested"].toBool();
        state.active = row["active"].toBool();
        snapshot.presentation = readPresentation(row, state.active);
        if (snapshot.presentation) {
            state.active = snapshot.presentation->route == OutputPresentationRoute::HdrPq;
            state.encoding = encodingFor(snapshot.presentation->route);
        }
        const bool sdrPresented = snapshot.presentation
                ? snapshot.presentation->route == OutputPresentationRoute::Sdr : !state.active;
        state.effectiveWhite = state.active ? positiveInteger(row["effectiveReferenceWhite"], 10000) : 0;
        state.peak = positiveInteger(row["targetPeakLuminance"], 10000);
        state.scanoutBits = (!snapshot.presentation || state.active)
                ? positiveInteger(row["scanoutBitsPerChannel"], 32) : 0;
        const double headroom = row["targetHeadroom"].toDouble();
        if (state.active && state.effectiveWhite > 0 && state.peak >= state.effectiveWhite
            && std::isfinite(headroom) && headroom >= 1
            && std::abs(headroom - double(state.peak) / state.effectiveWhite) <= headroom * 1e-5)
            state.targetHeadroom = headroom;
        const auto &icc = row["sdrIcc"];
        if (icc.isObject() && icc["configured"].isBool() && icc["active"].isBool()
            && icc["status"].isString()) {
            const bool configured = icc["configured"].toBool();
            const bool claimedActive = icc["active"].toBool();
            const bool active = claimedActive && sdrPresented;
            const bool previewing = icc["previewing"].isBool() && icc["previewing"].toBool() && !state.active;
            const bool presented = previewing && sdrPresented && icc["previewPresented"].isBool()
                                   && icc["previewPresented"].toBool();
            if (!(claimedActive && state.active) && (!active || (configured || previewing)))
                state.sdrIcc = SdrIccState{configured, active, icc["status"].toString(), previewing, presented};
        }
        state.iccSelectable = sdrPresented && state.sdrIcc.has_value() && !state.sdrIcc->previewing
                              && row["iccSelectable"].isBool() && row["iccSelectable"].toBool();
        snapshot.softwareLuminance = readSoftwareLuminance(row, snapshot.presentation);
    }
    if (state.id.empty())
        return {};
    return snapshot;
}

std::optional<OutputColorState> readOutputColorState(std::string_view json, std::string_view selected)
{
    auto result = readOutputColorSnapshot(json, selected);
    if (!result)
        return std::nullopt;
    return std::move(result->color);
}

} // namespace cutefish::display
