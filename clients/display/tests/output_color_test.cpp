// SPDX-License-Identifier: BSD-3-Clause
#include <gtest/gtest.h>
#include "cutefish/display/output_color.h"

namespace {
using cutefish::display::readOutputColorState;
const std::string start = R"({"version":1,"instance":"a","generation":"18446744073709551615","revision":"0","outputs":[)";
const std::string sdr = R"({"id":"DP-1","supported":true,"requested":true,"active":false,"referenceWhite":203)";
const std::string hdr = R"({"id":"DP-2","supported":true,"requested":true,"active":true,"referenceWhite":200,"effectiveReferenceWhite":200,"targetPeakLuminance":1000)";

TEST(OutputColorState, LegacyAndUnknownOptionalFieldsDoNotChangeTransport)
{
    auto s = readOutputColorState(start + sdr + R"(,"futureData":42}]})", "DP-1");
    ASSERT_TRUE(s);
    EXPECT_TRUE(s->requested);
    EXPECT_FALSE(s->active);
    EXPECT_FALSE(s->sdrIcc.has_value());
    EXPECT_FALSE(s->targetHeadroom.has_value());
    EXPECT_EQ(s->generation, UINT64_MAX);
}

TEST(OutputColorState, RejectDuplicateSelectedOrStaleUnsupportedVersion)
{
    EXPECT_FALSE(readOutputColorState(start + sdr + "}," + sdr + "}]}", "DP-1"));
    EXPECT_FALSE(readOutputColorState(start + sdr + "}]}", "DP-other"));
    auto wrongVersion = start;
    wrongVersion.replace(wrongVersion.find("1"), 1, "2");
    EXPECT_FALSE(readOutputColorState(wrongVersion + sdr + "}]}", "DP-1"));
}

TEST(OutputColorState, HeadroomIsAnOptionalHdrRenderingRatioNotPanelCapability)
{
    auto s = readOutputColorState(start + hdr + R"(,"targetHeadroom":5}]})", "DP-2");
    ASSERT_TRUE(s);
    EXPECT_EQ(s->targetHeadroom, 5.);
    for (const auto *bad : {"1.5", "0", "null", "true", "\"5\""}) {
        s = readOutputColorState(start + hdr + ",\"targetHeadroom\":" + bad + "}]}", "DP-2");
        ASSERT_TRUE(s);
        EXPECT_FALSE(s->targetHeadroom.has_value());
    }
    s = readOutputColorState(start + sdr + R"(,"effectiveReferenceWhite":200,"targetPeakLuminance":1000,"targetHeadroom":5}]})", "DP-1");
    ASSERT_TRUE(s);
    EXPECT_FALSE(s->targetHeadroom.has_value());
}

TEST(OutputColorState, IccIsReadOnlyAndCannotBeActiveInHdr)
{
    const auto fields = R"(,"sdrIcc":{"configured":true,"active":true,"status":"active"}}]})";
    auto s = readOutputColorState(start + sdr + fields, "DP-1");
    ASSERT_TRUE(s && s->sdrIcc);
    EXPECT_TRUE(s->sdrIcc->active);
    s = readOutputColorState(start + hdr + fields, "DP-2");
    ASSERT_TRUE(s);
    EXPECT_FALSE(s->sdrIcc);
    s = readOutputColorState(start + hdr + R"(,"sdrIcc":{"configured":true,"active":false,"status":"suspended"}}]})", "DP-2");
    ASSERT_TRUE(s && s->sdrIcc);
    EXPECT_FALSE(s->sdrIcc->active);
    EXPECT_EQ(s->sdrIcc->status, "suspended");
}

TEST(OutputColorState, InvalidOptionalNumbersDoNotLeakIntoDiagnostics)
{
    const auto s = readOutputColorState(start + sdr + R"(,"scanoutBitsPerChannel":1e20,"targetPeakLuminance":1.5}]})", "DP-1");
    ASSERT_TRUE(s);
    EXPECT_EQ(s->scanoutBits, 0);
    EXPECT_EQ(s->peak, 0);
}
} // namespace

TEST(OutputColorState, IccChooserRequiresLiteralCapabilityAndValidSdrDiagnostics)
{
    const std::string prefix = R"({"version":1,"instance":"A","generation":"1","revision":"2","outputs":[{"id":"DP-1","supported":true,"requested":false,"referenceWhite":203,)";
    const auto read = [&](std::string suffix) {
        return cutefish::display::readOutputColorState(prefix + suffix + "}]}","DP-1");
    };
    for (const auto* tail : {
         "\"active\":false",
         "\"active\":false,\"iccSelectable\":true",
         "\"active\":false,\"iccSelectable\":\"true\",\"sdrIcc\":{\"configured\":false,\"active\":false,\"status\":\"Not configured\"}",
         "\"active\":true,\"iccSelectable\":true,\"sdrIcc\":{\"configured\":true,\"active\":false,\"status\":\"Suspended\"}"}) {
        auto state = read(tail);
        ASSERT_TRUE(state);
        EXPECT_FALSE(state->iccSelectable);
    }
    auto state = read("\"active\":false,\"iccSelectable\":true,\"sdrIcc\":{\"configured\":false,\"active\":false,\"status\":\"Not configured\"}");
    ASSERT_TRUE(state);
    EXPECT_TRUE(state->iccSelectable);
    EXPECT_FALSE(state->sdrIcc->configured);
}

TEST(OutputColorState, PreviewMayBeActuallyActiveBeforeItIsSaved)
{
    const auto parse = [](std::string_view previewFields) {
        const std::string begin = R"({"version":1,"instance":"A","generation":"1","revision":"2","outputs":[{"id":"DP-1","supported":false,"requested":false,"active":false,"referenceWhite":203,"iccSelectable":true,"sdrIcc":{"configured":false,"active":true,"status":"Pending")";
        return cutefish::display::readOutputColorState(begin + std::string(previewFields) + "}}]}","DP-1");
    };
    const auto old = parse("");
    ASSERT_TRUE(old);
    EXPECT_FALSE(old->sdrIcc);
    const auto pending = parse(R"(,"previewing":true,"previewPresented":false)");
    ASSERT_TRUE(pending && pending->sdrIcc);
    EXPECT_TRUE(pending->sdrIcc->previewing);
    EXPECT_FALSE(pending->sdrIcc->previewPresented);
    EXPECT_FALSE(pending->iccSelectable);
    const auto presented = parse(R"(,"previewing":true,"previewPresented":true)");
    ASSERT_TRUE(presented && presented->sdrIcc);
    EXPECT_TRUE(presented->sdrIcc->active);
    EXPECT_FALSE(presented->sdrIcc->configured);
    EXPECT_TRUE(presented->sdrIcc->previewPresented);
    EXPECT_FALSE(presented->iccSelectable);
}

namespace {
using cutefish::display::CrtcPresentationState;
using cutefish::display::OutputPresentationRoute;
using cutefish::display::readOutputColorSnapshot;

std::optional<cutefish::display::OutputColorSnapshot> snapshotWith(
        std::string_view fields, bool active = false)
{
    const std::string begin = R"({"version":1,"instance":"A","generation":"1","revision":"2","outputs":[{"id":"DP-1","supported":true,"requested":true,"referenceWhite":203,"effectiveReferenceWhite":200,"scanoutBitsPerChannel":10,"targetPeakLuminance":800,"targetHeadroom":4,"active":)";
    return readOutputColorSnapshot(begin + (active ? "true" : "false")
                                    + std::string(fields) + "}]}","DP-1");
}
}

TEST(OutputColorSnapshot, ParkedConfiguredHdrIsNotAnActiveSdrOrHdrOutput)
{
    auto s = snapshotWith(R"(,"configuredHdrTransport":true,"crtcState":"disabled","presentationRoute":"none","iccSelectable":true,"sdrIcc":{"configured":true,"active":true,"status":"Old profile"})");
    ASSERT_TRUE(s && s->presentation && s->color.sdrIcc);
    EXPECT_EQ(s->presentation->configuredHdrTransport, true);
    EXPECT_EQ(s->presentation->crtc, CrtcPresentationState::Disabled);
    EXPECT_EQ(s->presentation->route, OutputPresentationRoute::None);
    EXPECT_FALSE(s->presentation->pixelsPresented());
    EXPECT_FALSE(s->color.active);
    EXPECT_TRUE(s->color.requested);
    EXPECT_EQ(s->color.encoding, "No presentation");
    EXPECT_EQ(s->color.effectiveWhite, 0);
    EXPECT_EQ(s->color.scanoutBits, 0);
    EXPECT_FALSE(s->color.targetHeadroom);
    EXPECT_FALSE(s->color.sdrIcc->active);
    EXPECT_FALSE(s->color.iccSelectable);
}

TEST(OutputColorSnapshot, UsesOnlyConsistentConfirmedPresentation)
{
    auto hdr = snapshotWith(R"(,"configuredHdrTransport":true,"crtcState":"enabled","presentationRoute":"hdr-pq")", true);
    ASSERT_TRUE(hdr && hdr->presentation);
    EXPECT_EQ(hdr->presentation->route, OutputPresentationRoute::HdrPq);
    EXPECT_TRUE(hdr->color.active);
    EXPECT_EQ(hdr->color.targetHeadroom, 4.0);
    EXPECT_EQ(hdr->color.effectiveWhite, 200);
    EXPECT_EQ(hdr->color.scanoutBits, 10);

    auto sdr = snapshotWith(R"(,"configuredHdrTransport":null,"crtcState":"enabled","presentationRoute":"sdr")");
    ASSERT_TRUE(sdr && sdr->presentation);
    EXPECT_FALSE(sdr->presentation->configuredHdrTransport);
    EXPECT_EQ(sdr->presentation->route, OutputPresentationRoute::Sdr);
    EXPECT_TRUE(sdr->presentation->pixelsPresented());

    for (const auto* inconsistent : {
             R"(,"configuredHdrTransport":true,"crtcState":"disabled","presentationRoute":"hdr-pq")",
             R"(,"configuredHdrTransport":true,"crtcState":"enabled","presentationRoute":"sdr")",
             R"(,"configuredHdrTransport":true,"crtcState":"enabled","presentationRoute":"none")",
             R"(,"configuredHdrTransport":true,"crtcState":"enabled")",
             R"(,"configuredHdrTransport":"true","crtcState":"enabled","presentationRoute":"hdr-pq")"}) {
        const auto unknown = snapshotWith(inconsistent, true);
        ASSERT_TRUE(unknown && unknown->presentation);
        EXPECT_EQ(unknown->presentation->route, OutputPresentationRoute::Unknown);
        EXPECT_FALSE(unknown->color.active);
        EXPECT_EQ(unknown->color.encoding, "Unknown");
        EXPECT_FALSE(unknown->color.targetHeadroom);
    }

    const auto blanked = snapshotWith(R"(,"configuredHdrTransport":false,"crtcState":"enabled","presentationRoute":"blanked")");
    ASSERT_TRUE(blanked && blanked->presentation);
    EXPECT_EQ(blanked->presentation->route, OutputPresentationRoute::Blanked);
    EXPECT_FALSE(blanked->presentation->pixelsPresented());
    const auto legacy = snapshotWith("", true);
    ASSERT_TRUE(legacy);
    EXPECT_FALSE(legacy->presentation);
    EXPECT_TRUE(legacy->color.active);
}

TEST(OutputColorSnapshot, SoftwareLuminanceRequiresBoundedNumericReadback)
{
    const auto legacy = snapshotWith("");
    ASSERT_TRUE(legacy);
    EXPECT_FALSE(legacy->softwareLuminance);
    const auto good = snapshotWith(R"(,"softwareLuminance":{"selectable":true,"requestedPermille":750,"effectivePermille":740,"confirmedPermille":1000,"reason":""})");
    ASSERT_TRUE(good && good->softwareLuminance);
    EXPECT_TRUE(good->softwareLuminance->selectable);
    EXPECT_EQ(good->softwareLuminance->requestedPermille,750);
    EXPECT_EQ(good->softwareLuminance->effectivePermille,740);
    EXPECT_EQ(good->softwareLuminance->confirmedPermille,1000);
    for (const auto* bad : {
            R"(,"softwareLuminance":{"selectable":true,"requestedPermille":99,"effectivePermille":800,"confirmedPermille":1000,"reason":""})",
            R"(,"softwareLuminance":{"selectable":true,"requestedPermille":750,"effectivePermille":"740","confirmedPermille":1000,"reason":""})",
            R"(,"softwareLuminance":{"selectable":true,"requestedPermille":750,"effectivePermille":740,"confirmedPermille":1001,"reason":""})",
            R"(,"softwareLuminance":{"selectable":true,"requestedPermille":750,"confirmedPermille":1000,"reason":""})",
            R"(,"softwareLuminance":{"selectable":"true","requestedPermille":750,"effectivePermille":740,"confirmedPermille":1000,"reason":""})"}) {
        const auto s = snapshotWith(bad);
        ASSERT_TRUE(s);
        EXPECT_FALSE(s->softwareLuminance);
    }
    const auto pending = snapshotWith(R"(,"softwareLuminance":{"selectable":true,"requestedPermille":750,"effectivePermille":null,"confirmedPermille":1000,"reason":"Pending"})");
    ASSERT_TRUE(pending && pending->softwareLuminance);
    EXPECT_FALSE(pending->softwareLuminance->effectivePermille);
    EXPECT_FALSE(pending->softwareLuminance->selectable);
    const auto dark = snapshotWith(R"(,"configuredHdrTransport":true,"crtcState":"disabled","presentationRoute":"none","softwareLuminance":{"selectable":true,"requestedPermille":750,"effectivePermille":740,"confirmedPermille":1000,"reason":""})");
    ASSERT_TRUE(dark && dark->softwareLuminance);
    EXPECT_FALSE(dark->softwareLuminance->effectivePermille);
    EXPECT_FALSE(dark->softwareLuminance->selectable);
}
