# Bundled test fonts

A handful of freely redistributable PSF fonts, so `cclock` works out of the
box on systems with no console fonts (hello, macOS) and so we have something
to throw at the PSF parser. `cclock` searches `./fonts` by default, so running
it from the repository root picks these up.

| File                        | Format | Size  | Source           | What it exercises                   |
|-----------------------------|--------|-------|------------------|-------------------------------------|
| `Lat7-Terminus32x16.psf.gz` | PSF v2 | 16x32 | Debian Terminus  | the default font, 2 bytes per row   |
| `Lat7-Terminus16.psf.gz`    | PSF v1 | 8x16  | Debian Terminus  | the PSF v1 path                     |
| `Lat7-Terminus14.psf.gz`    | PSF v1 | 8x14  | Debian Terminus  | PSF v1 heights that aren't 8 or 16  |
| `Uni2-Terminus24x12.psf.gz` | PSF v2 | 12x24 | Debian Terminus  | odd widths (currently fails)        |
| `spleen-8x16.psfu`          | PSF v1 | 8x16  | Spleen 2.3.0     | PSF v1 with 512 glyphs, no gzip     |
| `spleen-12x24.psfu`         | PSF v2 | 12x24 | Spleen 2.3.0     | odd widths (currently fails)        |
| `spleen-16x32.psfu`         | PSF v2 | 16x32 | Spleen 2.3.0     | 2 bytes per row, 512 glyphs         |
| `spleen-32x64.psfu`         | PSF v2 | 32x64 | Spleen 2.3.0     | an oversized font (currently fails) |

Known failures, which is sort of the point of test fonts:

- The 12-pixel-wide fonts trip the `char_size` consistency check because
  `bytes_per_row` is calculated with integer division (`ceil(12 / 8)` is 1,
  not 2). That's tracked in
  [#5](https://github.com/chicks-net/curses-clock/issues/5).
- `spleen-32x64.psfu` is about 130 KB, which exceeds the 128 KiB font buffer,
  so it gets rejected before the "more than 2 bytes per row" check ever gets
  a look at it. That's tracked in
  [#19](https://github.com/chicks-net/curses-clock/issues/19).

## Licenses

- **Terminus** fonts are Copyright (C) Dimitar Toshkov Zhekov and licensed
  under the SIL Open Font License 1.1; see [LICENSE.terminus](LICENSE.terminus).
  The `Lat7-` and `Uni2-` PSF files here are unmodified copies of the ones
  Debian builds from Terminus in the `console-setup-linux` package
  (version 1.242~deb13u1).
- **Spleen** fonts are Copyright (c) Frederic Cambus and licensed under the
  BSD 2-Clause license; see [LICENSE.spleen](LICENSE.spleen). The files here
  are unmodified from the 2.3.0 release.

## Where to get more

- **Terminus** (<https://terminus-font.sourceforge.net/>, OFL). Running
  `./configure && make psf` in the source tarball builds `ter-u12n.psf`
  through `ter-u32b.psf`.
- **Spleen** (<https://github.com/fcambus/spleen>, BSD-2). Every release
  tarball ships `.psfu` files from 5x8 up to 32x64.
- **kbd project** (<https://github.com/legionus/kbd>, `data/consolefonts/`).
  The classic Linux console font collection (`default8x16`, `lat9w-16`, and
  friends), mostly 8 pixels wide and great for the PSF v1 path.
- **Debian/Ubuntu `console-setup-linux` package.** This is where the default
  `Lat7-Terminus32x16.psf.gz` comes from, along with dozens of other Terminus
  sizes and code pages. On Linux, `apt install console-setup-linux` drops them
  in `/usr/share/consolefonts`. On a Mac, grab the `.deb` from
  <https://packages.debian.org/stable/console-setup-linux> and unpack it:

  ```bash
  ar x console-setup-linux_*_all.deb
  tar xf data.tar.*
  ls usr/share/consolefonts/
  ```

Drop any of these in `./fonts`, `~/.local/share/consolefonts`, or one of the
other directories on the font search path described in the
[main project docs](../README.md).
