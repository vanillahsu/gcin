# FreeBSD Ports

Templates for updating `chinese/gcin` and adding `chinese/gcin-wayland` in the FreeBSD ports tree.

## Files

- `gcin/Makefile` — master port (`chinese/gcin`) using `USE_GITHUB=yes` (`GH_TAGNAME=v2.9.4-patchkit.2`).
  - Drops `ftp/curl` (`ts-contribute` was removed).
  - Drops `shebangfix` (helper scripts now use `/bin/sh`).
  - Defaults `GCIN_USE_WAYLAND=OFF` and adds the `wayland` `BUILD_GCIN_LIST` branch.
- `gcin-wayland/Makefile` and `gcin-wayland/pkg-plist` — optional slave port (`chinese/gcin-wayland`).

## Updating `chinese/gcin`

1. Update `chinese/gcin/Makefile` from `gcin/Makefile`.
2. Remove the dropped `ts-contribute` entries from `chinese/gcin/pkg-plist`:
   - `bin/ts-contribute`
   - `bin/ts-contribute-en`
   - `share/man/man1/ts-contribute.1.gz`
3. Optionally copy `gcin-wayland/` to `chinese/gcin-wayland` and add `SUBDIR += gcin-wayland` to `chinese/Makefile`.
4. Regenerate checksums and verify plists:
   ```sh
   cd /usr/ports/chinese/gcin
   make makesum
   make stage && make check-plist
   for p in ../gcin-*; do
     (cd "$p" && make check-plist) || echo "FAIL: $p"
   done
   ```

## Notes for Slave Ports

- `chinese/gcin-mcbopomofo`: built against `openvanilla/fcitx5-mcbopomofo` commit `faa4972`.
- `chinese/gcin-guanyinma`: built against `polobread/KeyKey` commit `0f99c2ff90a64701af6e257bf68107c51fac12fc`.
- Ensure `guanyinma.png` and `mcbopomofo.png` are only listed in their respective slave port plists, not in `chinese/gcin/pkg-plist`.
