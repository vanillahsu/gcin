# FreeBSD Ports

Templates for updating `chinese/gcin` and all `chinese/gcin-*` slave ports (including the new `chinese/gcin-wayland`) in the FreeBSD ports tree.

## Layout

- `gcin/Makefile` — master port (`chinese/gcin`) using `USE_GITHUB=yes` (`GH_TAGNAME=v2.9.4-patchkit.6`).
  - Drops `ftp/curl` (`ts-contribute` was removed).
  - Drops `shebangfix` (helper scripts now use `/bin/sh`).
  - Defaults `GCIN_USE_WAYLAND=OFF` and handles every `BUILD_GCIN_LIST` target.
- `gcin-anthy/` — Anthy (Japanese) module
- `gcin-chewing/` — Chewing (`libchewing`) module
- `gcin-guanyinma/` — Guanyinma (好打注音) module (requires `polobread/KeyKey` commit `0f99c2ff90a64701af6e257bf68107c51fac12fc`)
- `gcin-mcbopomofo/` — McBopomofo (小麥注音) module (`GH_TUPLE` pinned to `openvanilla/fcitx5-mcbopomofo` commit `faa4972`)
- `gcin-gtk2/` / `gcin-gtk3/` / `gcin-gtk4/` — GTK IM modules
- `gcin-qt5/` / `gcin-qt6/` — Qt IM modules
- `gcin-wayland/` — optional native Wayland `input-method-v2` bridge (uses FreeBSD `kqueue` for key repeat)

## Updating in `/usr/ports/chinese/`

1. Copy/merge `gcin/Makefile` and each `gcin-*/` directory into `/usr/ports/chinese/`.
2. Remove the dropped `ts-contribute` entries from `chinese/gcin/pkg-plist`:
   - `bin/ts-contribute`
   - `bin/ts-contribute-en`
   - `share/man/man1/ts-contribute.1.gz`
3. Add `SUBDIR += gcin-wayland` to `chinese/Makefile` if enabling `gcin-wayland`.
4. Ensure `guanyinma.png` and `mcbopomofo.png` are only in their slave port plists, not in `chinese/gcin/pkg-plist`.
5. For `gcin-guanyinma`, preserve your existing `KeyKey` distfile / `CARGO_CRATES` entries and `GCIN_GUANYINMA_SOURCE` path.
6. Regenerate checksums and verify plists:
   ```sh
   cd /usr/ports/chinese/gcin
   make makesum
   make stage && make check-plist
   for p in ../gcin-*; do
     (cd "$p" && make check-plist) || echo "FAIL: $p"
   done
   ```
