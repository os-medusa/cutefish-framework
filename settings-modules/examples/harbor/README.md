# Harbor Notes

This is a form-only Settings module. Its manifest lists the `controls`
capability. Its provider uses the same CSM protocol and SDK as
[Chroma Atlas](../managed-page/); no D-Bus daemon, activation file, or
separate form format is involved. `get_page` reads settings and returns
two localized sections, and `set_value` commits exactly one preference.

Harbor retains its old private settings file:
`$XDG_CONFIG_HOME/harbor-notes/settings.json` (by default,
`~/.config/harbor-notes/settings.json`). Opening or searching the page
creates no settings file. Writes are type-checked by both the SDK and
the application. The temporary file and replacement are in the same
directory, and concurrent edits preserve other preferences.

To preview the example from this source directory without touching your preferences:

```sh
demo=$(mktemp -d)
mkdir "$demo/sdk"
cp ../../sdk/cutefish_csm.py "$demo/sdk/"
cp org.example.Harbor "$demo/"
XDG_CONFIG_HOME="$demo/config" "$demo/org.example.Harbor" <<'NDJSON'
{"v":1,"id":1,"method":"GetPage","locale":"en_US"}
{"v":1,"id":2,"method":"SetValue","locale":"en_US","control":"Height","value":48}
NDJSON
```

When packaging, put the manifest and executable in the same trusted
CSM directories as a read-only module. Either use the installed
`/usr/share/cutefish/settings/sdk/1/cutefish_csm.py` or ship the same
versioned SDK beside the executable in `sdk/`.
