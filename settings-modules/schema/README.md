# CSM JSON Schemas

These self-contained JSON Schema **draft 2020-12** documents describe the
structures used by Cutefish Settings Modules. They have no remote schema
dependencies. The manifests are metadata, not a second protocol.

- [Manifest v2](manifest-v2.schema.json): packaged metadata, localizable
  labels, theme icon and optional `controls` capability. An editor may
  associate this schema with package manifests externally. Do not add a
  `$schema` member to an actual manifest: metadata has a closed shape.
- [Wire v1](wire-v1.schema.json): one parsed message at a time, in either
  direction. Its `#/$defs/request` and `#/$defs/reply` definitions can
  also be used separately. Forms, lists, partial snapshots and read-only
  providers all use this protocol. An error response has no method payload.

## What a schema cannot check

Passing a schema is useful in editors and CI; it is not authorization and is
not sufficient to accept a package, grant a write, or consume a wire message.
The Framework package also supplies the strict C++ codec and the offline
`cutefish-csm-validate MODULE-ID.json` metadata/filename checker. Settings
makes package trust, lifecycle and user-interaction decisions separately.
Providers can implement the same wire contract in any language.

- **Before JSON decoding:** enforce file/line and depth limits, strict UTF-8
  and JSON, no duplicate members. Never emit escaped member names; the strict host codec rejects them. A wire frame, including
  its trailing LF, must fit in 65,536 bytes. One manifest is at most 65,536
  bytes. The schemas cannot examine the original encoding, integer spelling
  or framing. Use JSON integer tokens (no fraction or exponent) for integer
  fields; use a lossless representation for the 64-bit sequence ID.
- **Text and package:** JSON Schema measures Unicode code points, while
  the protocol's string limits are UTF-8 *bytes*. Check both. Reject
  duplicate normalized locale keys (case-insensitive; hyphen and underscore
  equivalent) and require the manifest's ID to match its filename. Trust a
  manifest and executable only in the host's configured package locations.
- **Session:** require an increasing request ID and matching response ID,
  a response appropriate for the outstanding method, and only the current
  page/view/selection. A view switch returns the selected view among its
  descriptors. Stable opaque row IDs must remain meaningful across pages;
  rows cannot exceed the requested limit. An error is not a partial snapshot.
- **Form state:** no more than 64 controls across all sections; control IDs
  are unique across a view, as are IDs within each choice, filter, view or
  row list. Check `min < max` and `min <= value <= max` for sliders;
  check actual membership for combo values. The proposed and acknowledged
  value must match the published control and type. Require the package's
  explicit capability, a successful current snapshot and a user edit before
  `SetValue`. Never infer permission to write from a valid message shape.

See the [protocol and packaging guide](../docs/managed-settings-modules.md)
for method behavior and examples.
