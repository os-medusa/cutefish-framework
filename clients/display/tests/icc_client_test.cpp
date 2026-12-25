// SPDX-License-Identifier: BSD-3-Clause
#include <gtest/gtest.h>
#include <chrono>
#include <cstdlib>
#include <unistd.h>
#include "base/event_loop.h"
#include "base/timer.h"
#include "cutefish/display/display_client.h"

using namespace cutefish::base;
using namespace cutefish::display;
using namespace std::chrono_literals;

namespace {
constexpr const char* name = "org.cutefish.DisplayConfig.IccClientTest";

bool waitFor(EventLoop& loop, std::function<bool()> predicate)
{
    if (predicate())
        return true;
    Timer poll(&loop), timeout(&loop);
    poll.onTimeout = [&] { if (predicate()) loop.quit(); };
    timeout.setSingleShot(true);
    timeout.onTimeout = [&] { loop.quit(); };
    poll.start(5ms);
    timeout.start(3s);
    loop.run();
    return predicate();
}

struct Service {
    explicit Service(EventLoop& loop)
        : conn(dbus::Connection::open(dbus::Connection::Bus::Session, &loop))
    {
        if (!conn)
            return;
        object = std::make_unique<dbus::Object>(conn.get(), "/org/cutefish/DisplayConfig1", "org.cutefish.DisplayConfig1");
        object->addMethod("GetState", [&] {
            std::vector<PhysicalDisplay> outputs(2);
            outputs[0].sessionId = "A";
            outputs[1].sessionId = "B";
            return std::tuple(std::string("instance"), std::string("seat"), generation, revision,
                              outputs, std::vector<LogicalDisplay>(), std::vector<Placement>(),
                              preview, preview.empty() ? uint64_t(0) : uint64_t(9999999999999ull));
        });
        object->addMethod("PreviewOutputIcc", [&](std::string instance, uint64_t gen, uint64_t rev,
                                                 std::string id, dbus::UnixFd fd) {
            EXPECT_EQ(instance, "instance");
            EXPECT_EQ(gen, generation);
            EXPECT_EQ(rev, revision);
            output = id;
            ++imports;
            char byte = 0;
            EXPECT_EQ(pread(fd.fd(), &byte, 1, 0), 1);
            EXPECT_EQ(byte, 'Z');
            preview = "p-import";
            ++revision;
            return finished("op-import", ErrorCode::None);
        });
        object->addMethod("PreviewClearOutputIcc", [&](std::string instance, uint64_t gen, uint64_t rev,
                std::string id) {
            EXPECT_EQ(instance, "instance");
            EXPECT_EQ(gen, generation);
            EXPECT_EQ(rev, revision);
            output = id;
            ++clears;
            preview = "p-clear";
            ++revision;
            return finished("op-clear", ErrorCode::None);
        });
        object->addMethod("PreviewOutputSoftwareLuminance", [&](std::string instance, uint64_t gen, uint64_t rev,
                std::string id, int32_t gain) {
            EXPECT_EQ(instance, "instance");
            EXPECT_EQ(gen, generation);
            EXPECT_EQ(rev, revision);
            output = id;
            gainPermille = gain;
            ++dims;
            preview = "p-dim";
            ++revision;
            return finished("op-dim", ErrorCode::None);
        });
        object->addMethod("ConfirmConfigurationWithResult", [&](std::string token) {
            EXPECT_EQ(token,preview);
            ++confirms;
            if (saveFails)
                return finished("op-save-fail", ErrorCode::PersistenceFailed);
            preview.clear();
            return finished("op-save", ErrorCode::None);
        });
        object->addMethod("RevertConfigurationWithResult", [&](std::string token) {
            EXPECT_EQ(token,preview);
            ++reverts;
            preview.clear();
            ++revision;
            return finished("op-revert", ErrorCode::None);
        });
        object->addMethod("ConfirmConfiguration", [&](std::string) { ++legacyConfirms; });
        object->addSignal("StateChanged", "tt");
        object->addSignal("PreviewChanged", "sttt");
        object->addSignal("OperationFinished", "sbbusastt");
        ready = object->publish() && conn->requestName(name);
    }
    OutputColorState expected(std::string id) const
    {
        OutputColorState s;
        s.instance = "instance"; s.generation = generation; s.revision = revision; s.id = id;
        s.iccSelectable = true; s.sdrIcc = SdrIccState{true,true,"Active"};
        return s;
    }
    std::string finished(std::string token, ErrorCode code)
    {
        object->emitSignal("StateChanged",generation,revision);
        object->emitSignal("OperationFinished", token, code == ErrorCode::None, false, uint32_t(code),
                           std::string(), std::vector<std::string>(), generation, revision);
        return token; // Before-reply completion, as permitted by the real service.
    }
    bool ready = false;
    uint64_t generation = 1, revision = 1;
    std::string preview, output;
    int imports = 0, clears = 0, dims = 0, gainPermille = 1000;
    int confirms = 0, reverts = 0, legacyConfirms = 0;
    bool saveFails = false;
    std::unique_ptr<dbus::Connection> conn;
    std::unique_ptr<dbus::Object> object;
};
}

TEST(IccClient, SendsOnlyDescriptorToSelectedOutputAndConfirmsMatchedPreview)
{
    EventLoop loop;
    Service service(loop);
    ASSERT_TRUE(service.ready);
    DisplayClient client(name);
    ASSERT_TRUE(waitFor(loop, [&] { return client.available(); }));
    char tmp[] = "/tmp/cutefish-icc-dbus-XXXXXX";
    auto fd = dbus::UnixFd::adopt(mkstemp(tmp));
    ASSERT_TRUE(fd.isValid());
    unlink(tmp); // There is no source path the compositor could reopen.
    ASSERT_EQ(write(fd.fd(),"Z",1),1);
    auto old = service.expected("B");
    old.revision = 0;
    EXPECT_FALSE(client.previewOutputIcc(old,fd));
    EXPECT_FALSE(client.previewOutputIcc(service.expected("absent"),fd));
    EXPECT_FALSE(client.previewOutputIcc(service.expected("B"),{}));
    ASSERT_TRUE(client.previewOutputIcc(service.expected("B"),fd));
    fd = {};
    EXPECT_FALSE(client.previewClearOutputIcc(service.expected("A")));
    ASSERT_TRUE(waitFor(loop,[&] { return client.ownsPreview(); }));
    EXPECT_FALSE(client.busy());
    EXPECT_EQ(service.imports,1);
    EXPECT_EQ(service.output,"B");
    service.saveFails = true;
    client.confirm("p-import");
    ASSERT_TRUE(waitFor(loop,[&] { return service.confirms == 1 && !client.busy(); }));
    EXPECT_TRUE(client.ownsPreview()); // A failed persistence is not a successful Keep.
    service.saveFails = false;
    client.confirm("p-import");
    ASSERT_TRUE(waitFor(loop,[&] { return service.confirms == 2 && !client.busy() && !client.ownsPreview(); }));
    EXPECT_EQ(service.legacyConfirms,0);
    ASSERT_TRUE(client.previewClearOutputIcc(service.expected("A")));
    ASSERT_TRUE(waitFor(loop,[&] { return client.ownsPreview(); }));
    EXPECT_EQ(service.clears,1);
    EXPECT_EQ(service.output,"A");
    client.revert("p-clear");
    ASSERT_TRUE(waitFor(loop,[&] { return service.reverts==1 && !client.busy() && !client.ownsPreview(); }));
}

TEST(IccClient, ForeignPreviewNeverBecomesOwnOrAcceptsAnotherEdit)
{
    EventLoop loop;
    Service service(loop);
    ASSERT_TRUE(service.ready);
    service.preview = "foreign";
    ++service.revision;
    DisplayClient client(name);
    ASSERT_TRUE(waitFor(loop,[&] { return client.available(); }));
    EXPECT_EQ(client.state().previewToken,"foreign");
    EXPECT_FALSE(client.ownsPreview());
    EXPECT_FALSE(client.previewClearOutputIcc(service.expected("A")));
    client.confirm("foreign");
    client.revert("foreign");
    EXPECT_FALSE(waitFor(loop,[&] { return service.confirms || service.legacyConfirms || service.reverts; }));
}

TEST(SoftwareLuminanceClient, ExplicitGainPreviewSharesTheOwnerBoundResultTransaction)
{
    EventLoop loop;
    Service service(loop);
    ASSERT_TRUE(service.ready);
    DisplayClient client(name);
    ASSERT_TRUE(waitFor(loop,[&] { return client.available(); }));
    OutputColorSnapshot snapshot;
    snapshot.color = service.expected("B");
    snapshot.presentation = OutputPresentationState{false, CrtcPresentationState::Enabled, OutputPresentationRoute::Sdr};
    snapshot.softwareLuminance = SoftwareLuminanceState{true, 1000, 1000, 1000, ""};
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(snapshot, 99));
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(snapshot, 1001));
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(snapshot, 1000));
    auto unknown = snapshot;
    unknown.presentation->route = OutputPresentationRoute::Unknown;
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(unknown, 750));
    auto stale = snapshot;
    stale.color.revision = 0;
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(stale, 750));
    auto noReadback = snapshot;
    noReadback.softwareLuminance->effectivePermille.reset();
    EXPECT_FALSE(client.previewOutputSoftwareLuminance(noReadback, 750));
    ASSERT_TRUE(client.previewOutputSoftwareLuminance(snapshot, 750));
    ASSERT_TRUE(waitFor(loop,[&] { return client.ownsResultPreview(); }));
    EXPECT_EQ(service.dims,1);
    EXPECT_EQ(service.output,"B");
    EXPECT_EQ(service.gainPermille,750);
    EXPECT_FALSE(client.previewClearOutputIcc(service.expected("B")));
    client.confirm("p-dim");
    ASSERT_TRUE(waitFor(loop,[&] { return service.confirms == 1 && !client.busy() && !client.ownsPreview(); }));
    EXPECT_EQ(service.legacyConfirms,0);
}
