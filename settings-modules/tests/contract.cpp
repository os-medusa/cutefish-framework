// SPDX-License-Identifier: BSD-3-Clause
#include <CutefishSettingsModules/Manifest.h>
#include <CutefishSettingsModules/Protocol.h>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>

#define CHECK(x)                                                                                                  \
    do {                                                                                                          \
        if (!(x)) {                                                                                               \
            std::cerr << "CSM contract mismatch: " << #x << '\n';                                                 \
            return 1;                                                                                             \
        }                                                                                                         \
    } while (false)

int main(int argc, char** argv)
{
    using namespace cutefish::csm;
    CHECK(argc == 2);
    const int dir = open(argv[1], O_RDONLY | O_CLOEXEC | O_DIRECTORY);
    CHECK(dir >= 0);
    const auto manifest = readManifestFile(dir, "org.example.ChromaAtlas.json", "ru_RU.UTF-8");
    close(dir);
    CHECK(manifest && !manifest->controls && manifest->title == "Атлас палитр");

    Request page;
    page.id = 1;
    page.locale = "ru_RU";
    CHECK(encodeRequest(page));
    auto listing
        = parseReply(R"({"v":1,"id":1,"status":"partial","message":"One source offline","filters":[]})", page);
    CHECK(listing && listing->status == Status::Partial && listing->collection);
    const auto form
        = R"({"v":1,"id":1,"status":"ok","sections":[{"title":"Notes","controls":[{"id":"sync","label":"Sync notes","type":"toggle","value":false}]}]})";
    CHECK(!parseReply(form, page));
    page.allowControls = true;
    auto editable = parseReply(form, page);
    CHECK(editable && !editable->collection && editable->sections.front().controls.size() == 1);

    Request edit;
    edit.id = 2;
    edit.locale = "C";
    edit.method = Method::Set;
    edit.control = "sync";
    edit.declared = editable->sections.front().controls.front();
    edit.value = true;
    CHECK(!encodeRequest(edit)); // A descriptor alone is not a package capability.
    edit.allowControls = true;
    CHECK(encodeRequest(edit));
    auto confirm = parseReply(R"({"v":1,"id":2,"status":"ok","value":true})", edit);
    CHECK(confirm && confirm->value && std::get<bool>(*confirm->value));
}
