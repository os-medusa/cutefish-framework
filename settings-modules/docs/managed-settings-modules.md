# Cutefish Settings Modules (CSM)

A module is one metadata manifest and one unprivileged provider. All external
pages use the **same discovery, protocol, renderer and lifecycle**. The host can
show application preferences, a searchable inventory with details, or both in
the same view. The provider sends typed data; Settings draws the native widgets.
No Qt/KDE, compositor changes, writable system service, D-Bus property bridge,
C++ ABI, or in-process plugin is needed.

Source of truth: [manifest schema 2](../schema/manifest-v2.schema.json), [wire schema 1](../schema/wire-v1.schema.json), and the contextual validation rules below. The Framework library and offline validator enforce the contract; discovery, process launch and rendering are responsibilities of Settings.

## Package layout

Choose a reverse-DNS ID. A package supplies exactly two files in the **fixed
directories configured at Settings build time**:

- `<datadir>/cutefish/settings/pages/<id>.json` (default with prefix /usr:
  `/usr/share/cutefish/settings/pages/`).
- `<libexecdir>/cutefish-settings/modules/<id>` (with /usr and libexecdir=libexec:
  `/usr/libexec/cutefish-settings/modules/`). Executable regular file, not a symlink,
  no setuid/setgid. A script needs an absolute interpreter shebang.

A distribution may override `CSM_DATA_DIR` and `CSM_MODULE_DIR` in CMake;
package the helper using those same installation paths. No app can choose its
own executable path via an external manifest. The default build requires files
and all directory components to belong to root and not be group/other writable.
Only this fixed metadata directory is scanned: an XDG or user file cannot
replace a packaged page or register an executable. Restart Settings after installing a module.

```json
{"version":2,"kind":"managed","id":"org.example.ChromaAtlas",
 "title":{"default":"Chroma Atlas","ru":"Атлас палитр"},
 "icon":"applications-graphics","category":{"default":"Graphics","ru":"Графика"},
 "keywords":[{"default":"colors","ru":"цвета"},"palette"]}
```

**Manifest schema 2** describes a package; **wire version 1** describes the
messages after opening it. These are not two page formats. Only the manifest
shown above is supported, optionally with `"capabilities":["controls"]` for
editable preferences. Omit it (or use `[]`) for a read-only module. Unknown or
duplicate capabilities invalidate the manifest. There are no commands, URLs,
D-Bus destinations, property names, control declarations or executable paths in
metadata. Version 1 manifests from the prerelease prototype are not loaded.

Use a reverse-DNS ID (at least three segments, each starts with an ASCII letter;
other characters are ASCII letters, digits or underscore; max 160 bytes) as the
manifest basename and executable filename. The desktop's built-in IDs and
`org.cutefish.`, `com.cutefish.`, `io.cutefish.`, `org.freedesktop.`,
`org.dbus.` are reserved. `icon` is a theme icon name. Plain strings or
`{"default":"…","ru":"…"}` localize title, category and each keyword.
An invalid manifest is skipped. Files are regular, not symlinks and at most
64 KiB. Discovery and global search read only static metadata and never start
a helper or index control values, personal data or list rows. Supply relevant
static keywords. Open via the Applications sidebar or `cutefish-settings -m <id>`.

## Write a module

- **Preferences:** [Harbor Notes](../examples/harbor/) uses the public
  [Python SDK](../sdk/cutefish_csm.py). Subclass `Preferences`, implement
  `get_page(locale, view)` to return `{"sections":[section(title,[…])]}` using
  `toggle`, `combo`, `slider`. Implement `set_value(locale,view,control,value)`
  to apply one declared edit and return the authoritative scalar. Raise
  `ValueError` to reject or `OSError` on storage failure. The SDK handles
  framing and rejects undeclared/out-of-range requests before calling your
  setter. Validate your own domain rules too. Launch with `serve(instance)`.
- **Read-only catalog:** [Chroma Atlas](../examples/managed-page/) implements
  `get_page`, `list_items(locale, view, filter_id, query, offset, limit)`,
  and `details(locale, view, item)`. No writable manifest capability and no
  `Preferences` subclass or setter needed. The Sfera certificate browser uses
  the same read-only contract in Rust; it never requests editing privileges.
- A single `GetPage` snapshot can include both `sections` and `filters`.
  Handlers for absent features need not be implemented. Install the
  provider alongside its manifest, **not** compiled into Settings. The SDK
  is installed under `<datadir>/cutefish/settings/sdk/1/` and the examples under
  `<datadir>/cutefish/settings/examples/1/`. Installing these recipes does not register demo pages. Import the SDK from
  a trusted package location, not the working directory. Other languages can
  implement the wire API below without any internal Settings headers.

**Development without system installation:** configure a separate **Settings** build with
`-DCSM_DEVELOPMENT_ROOTS=ON` and absolute `CSM_DATA_DIR` / `CSM_MODULE_DIR`
under a directory owned by the build user (e.g. below a private home directory,
not /tmp). Put the example files there; deny group and other write access on all
path components. The test build can provision its synthetic fixtures in
`<build>/fixtures/data/cutefish/settings/pages` and `<build>/fixtures/libexec`
when those are the exact configured roots. Use `cutefish-csm-validate MODULE-ID.json`
for an **offline** schema/filename check (never launches the provider).
Preview via that build's `cutefish-settings -m <id>` in an isolated session.
Do not distribute binaries built with development trust enabled.

## Process and framing

Only opening the module creates a fresh, unprivileged helper. It receives no
arguments and runs in `/` with only stdin/stdout for protocol, stderr discarded,
unrelated descriptors closed, a narrow locale/user-session environment and
Linux no-new-privileges. Nothing runs while listing or globally searching
pages. Settings refuses to spawn when run as root or with mismatched real and
effective credentials. It will not proxy any operation to a system bus, relay
an FD, or grant a helper permission. **A separate process is not a sandbox**:
a packaged helper still has the user's normal file and D-Bus access.

Use UTF-8 newline-delimited JSON on standard streams (a private Unix socket
attached to stdin/stdout). Flush after *every* reply. One outstanding request;
exactly one reply, same integer ID/version. Max **65,536 bytes including LF**
per frame; no diagnostics or unsolicited notifications on stdout. No file
descriptors in either direction. Unknown methods/versions/keys or duplicate
JSON members, wrong types/IDs, malformed UTF-8 or oversized input are protocol
errors; do not invent fallbacks. Host timeout is 15 seconds **per request**.
Keep cached bounded snapshots or return partial results before the timeout.

### Request envelope

`{"v":1,"id":1,"method":"GetPage","locale":"ru_RU"}`.
`id`: positive signed 64-bit monotonic per instance; not an authorization
token. `locale` is the display locale (may be `C`); localize the dynamic
strings yourself. `view` is optional; absent for a provider with no sections.
All sizes below are in **UTF-8 bytes**.

| Method | Other request fields | Successful response payload |
|---|---|---|
| `GetPage` | Optional `view` on section change / refresh | `filters: [{id,label}]` declares a collection (even `[]`); optional `sections` declares a form. Supply at least one. Optional `views: [{id,label}]` (up to 8). The first view/filter is initially selected. Up to 64 filters. |
| `List` | `filter` (empty string if no filters), `query` (0–512), `offset` (0..2³¹−1), `limit` (1..32), selected `view` if any | `rows: [{id,title,subtitle?}]`, `more: bool`. At most limit rows. A continuation must return at least one row. Next offset is current offset + number returned. |
| `Details` | Selected opaque `item` and optional `view` | `title`, `fields: [{label,value}]` (max 64); labels/values plain text. |
| `SetValue` | `control`: declared ID, `value`: exactly the permitted scalar, selected `view` if any | On success `value` is the authoritative, allowed scalar; on error omit it. Never `partial`. No arbitrary method names. |

Every response contains `v`, `id`, `status` (`ok`, `partial`, `error`) and
optional localized plain-text `message`. For `partial`, return the normal
payload plus a concise account of what's unavailable. For `error`, **omit**
normal payload. Keep title/labels ≤256; message/subtitle/detail values/item IDs
≤1024. Titles, labels, field values and identities are nonempty. Optional text
may be omitted. View/filter IDs use ASCII A–Z/a–z/0–9/dot/underscore/hyphen,
1..128 bytes; choice/row IDs must be unique in each set. No controls, injected
line breaks, or Unicode directional controls in data. Strings are drawn as
text, never markup. Rows have stable, opaque identities **across queries and
pages**, not indices or translated names. Keep deterministic ordering for the
lifetime of a snapshot; never recycle an identity for a different item.

```json
{"v":1,"id":1,"status":"ok","filters":[{"id":"all","label":"All"}]}
{"v":1,"id":2,"method":"List","locale":"C","filter":"all","query":"","offset":0,"limit":24}
{"v":1,"id":2,"status":"ok","rows":[{"id":"marine","title":"Marine","subtitle":"Cool colors"}],"more":false}
{"v":1,"id":3,"method":"Details","locale":"C","item":"marine"}
{"v":1,"id":3,"status":"ok","title":"Marine","fields":[{"label":"Accent","value":"Teal"}]}
```

When `views` are supplied the first `GetPage` gives filters for the first
view. Changing sections issues `GetPage(view)`; provide the full set of views
including that selection, and filters for the chosen view. Filter/query edits
only issue `List`; details are requested by ID. The list's filter, search,
pagination and focus survive opening details and going Back. Host polls neither
app data nor background services. A refresh explicitly requests `GetPage` again.
If one source is unavailable, keep the other sources' rows and return `partial`.
An empty successful list is not a transport error.

### Typed controls and a single edit

Each section is `{"title":"…","controls":[…]}` (1–16 sections; 1–64
controls **total**, each section nonempty). IDs are unique across the current
view and obey the same token rule as filter IDs. All controls have `id`,
`label`, `type` and an authoritative `value`; never substitute a guess when a
preference is unavailable.

| Type | Value | Additional fields |
|---|---|---|
| `toggle` | JSON boolean, **not** 0/1 | None |
| `combo` | One exact opaque choice ID | `choices:[{id,label}]`, 1–32 unique IDs |
| `slider` | JSON integer, **not** a boolean/float | Integer `min,max` with −100000 ≤ min < max ≤ 100000 inclusive, step 1 |

Example exchange in a form-only module (no empty list and no `List` call):

```json
{"v":1,"id":1,"method":"GetPage","locale":"en_US"}
{"v":1,"id":1,"status":"ok","sections":[{"title":"Notes","controls":[{"id":"reminders","type":"toggle","label":"Enable reminders","value":false}]}]}
{"v":1,"id":2,"method":"SetValue","locale":"en_US","control":"reminders","value":true}
{"v":1,"id":2,"status":"ok","value":true}
```

**Write gate:** the fixed manifest must declare `controls`, the provider
must have returned an `ok` snapshot with that control in the current view,
and the user must edit that native widget. A `partial` form remains readable
but its controls are disabled. Discovery, open, focus, search, refresh, Back,
list selection, initial widget display, and programmatic restoration never send
`SetValue`. A drag commits on release. Only one edit can be outstanding; the
host does not queue edits. Validate the ID, type, enum or bounds independently
at both ends. A control is not a shell command, free-text field, pathname, URL,
or system setting. Migrate an early property-backed prototype by packaging a
provider with a validated getter/setter for ordinary application preferences,
not by exposing arbitrary method calls.

On success show the value actually acknowledged by the provider (which can
differ from the proposal within the declared schema). On explicit refusal
restore the last confirmed display and offer a read. Invalid/missing reply,
timeout, or disconnect after a request leaves the outcome **unknown**. Do not
guess whether it was saved. Retry opens a fresh session, reads `GetPage` and
**never resends the edit**. Dropping the page invalidates all pending responses,
snapshots and IDs; providers must release connections. Host neither replays
mutations nor treats process exit as a success.

There is no generic action, markup, file transfer, PIN/password, signing,
privileged action or system-bus proxy. Capabilities describe the *wire surface*,
not OS permissions or a sandbox. A read-only provider such as Sfera must reject
unknown methods even when directly invoked; the Settings host cannot emit
`SetValue` to it.
