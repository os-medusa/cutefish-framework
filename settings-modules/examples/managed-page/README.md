# Chroma Atlas: independent CSM provider

A complete, read-only example for a different application than Sfera. Its six
hand-authored palettes use the versioned `sdk/cutefish_csm.py` and the Python standard library. It has no bus
connection, does not read application data, and does not modify the session.

Package `org.example.ChromaAtlas.json` in the host's configured CSM metadata
directory and the executable `org.example.ChromaAtlas` under exactly that name
in its configured CSM libexec directory. Use normal packaging/ownership rules;
the metadata has no executable path. Discovery and search read metadata only.
Opening the page starts the provider, closing it releases the process.

For a source-tree run, copy the recipe and the real SDK into a private temporary directory
(the installed SDK package normally provides the SDK in `/usr/share/cutefish/settings/sdk/1`):

```sh
demo=$(mktemp -d)
mkdir "$demo/sdk"
cp ../../sdk/cutefish_csm.py "$demo/sdk/"
cp org.example.ChromaAtlas "$demo/"
"$demo/org.example.ChromaAtlas" <<'NDJSON'
{"v":1,"id":1,"method":"GetPage","locale":"en_US"}
{"v":1,"id":2,"method":"List","locale":"en_US","filter":"cool","query":"","offset":0,"limit":2}
{"v":1,"id":3,"method":"Details","locale":"en_US","item":"lagoon"}
NDJSON
```

Russian labels are available by requesting `ru_RU`. The example intentionally
supports only GetPage, List and Details. A mutation is never inferred from an
unknown method or a request with unknown fields.
