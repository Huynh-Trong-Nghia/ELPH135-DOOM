# Prebuilt files of each release

One folder per tagged release: `releases/<tag>/`. Each holds the files built for that tag, a `SHA256SUMS` and a `README.md` saying what they were built with. **The same files are attached to the GitHub Release of that tag.**

| Release | Folder |
|---|---|
| `v0.9.0-beta` (public beta) | [v0.9.0-beta/](v0.9.0-beta/README.md) |

Rules: only files built **from the source of the same tag**; never WADs other than PrBoom's own `PRBOOM.WAD`; never game artwork. Verify a download with `sha256sum -c SHA256SUMS` inside the folder. Anyone can rebuild everything from the source ([../docs/INSTALL.md](../docs/INSTALL.md)); the GPL source for these binaries is this repository at the tag.
