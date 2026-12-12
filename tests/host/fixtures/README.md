# Host test fixtures

- `spleen-8x16.psf`: Spleen 8x16 (release 2.3.0,
  https://github.com/fcambus/spleen), Frederic Cambus's font under the BSD
  2-Clause license (`spleen-LICENSE`), converted to PSF2 by userland's
  `scripts/bdf2psf.py` as KoraOS's fonts are. `font_test.c` loads it through
  libconsole's PSF2 reader. Userland vendors Spleen and builds `sys:fonts`.
