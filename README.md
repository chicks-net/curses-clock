# curses-clock

[![Build](https://github.com/chicks-net/curses-clock/actions/workflows/build.yml/badge.svg)](https://github.com/chicks-net/curses-clock/actions/workflows/build.yml)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/chicks-net/curses-clock/badge)](https://scorecard.dev/viewer/?uri=github.com/chicks-net/curses-clock)
[![Codecov](https://codecov.io/gh/chicks-net/curses-clock/graph/badge.svg)](https://codecov.io/gh/chicks-net/curses-clock)
[![Open Source Love png2](https://badges.frapsoft.com/os/v2/open-source.png?v=103)](https://github.com/ellerbrock/open-source-badges/)
[![GPLv2 license](https://img.shields.io/badge/License-GPLv2-blue.svg)](https://github.com/chicks-net/curses-clock/blob/master/LICENSE)
[![Maintenance](https://img.shields.io/badge/Maintained%3F-yes-green.svg)](https://github.com/chicks-net/curses-clock/graphs/commit-activity)

A clock based on curses in C that uses fixed-sized fonts (PSF) to allow varied displays.

![screen shot of default config](/docs/clock001.png)

## Usage

Run `make` to generate `cclock` and then run `./cclock`.  Enjoy.
Or `make install` it (see [Installing](#installing)) and just run `cclock`
from anywhere.

Press any key to quit.

## Configuration

`cclock` reads `$XDG_CONFIG_HOME/curses-clock/config.json`, which is
`~/.config/curses-clock/config.json` unless you've moved it. No file, no
problem: you get the built-in defaults. To get a copy of those defaults to
edit, run:

```sh
./cclock --write-config
```

That creates the directory if it has to and writes the file, but it won't
clobber a config you already have unless you add `--force`. Something
shorter like this works too:

```json
{
  "timezones": ["America/Los_Angeles", "UTC", "Asia/Kolkata"],
  "font": "spleen-12x24.psfu",
  "fontpath": [".", "./fonts", "~/.local/share/consolefonts"]
}
```

Every setting is optional, and anything you leave out (or give the wrong
type, like a number for `font`) falls back to the default on its own, so a
file with nothing but `timezones` is fine. The local time is always shown
first; `timezones` lists the extra zones underneath it. `font` is a filename
to look for in each `fontpath` directory, or a path (with a `/` in it) to use
as-is. A `~` at the front of either means your home directory.

If the file is there but isn't valid JSON, `cclock` prints the filename,
line and column of the problem and exits rather than guessing what you meant.

## Debugging

`cclock` doesn't log anything by default.  Set `CCLOCK_DEBUG=1` to get a
firehose of glyph-by-glyph trace output in
`$XDG_STATE_HOME/curses-clock/curses_clock.log`, which is
`~/.local/state/curses-clock/curses_clock.log` unless you've moved it:

```sh
CCLOCK_DEBUG=1 ./cclock
```

It grows by hundreds of lines a second, so don't leave it on.

## Inspirations

- tablespoon's clock written with tput in shell script
- George Carlin

## Build Requirements

You need a C compiler, `make`, `pkg-config`, and the development packages for:

| Library    | Debian/Ubuntu      | Red Hat/Fedora    | macOS (Homebrew) |
|------------|--------------------|-------------------|------------------|
| ncurses    | `libncurses-dev`   | `ncurses-devel`   | `ncurses`        |
| glib/gio   | `libglib2.0-dev`   | `glib2-devel`     | `glib`           |
| json-glib  | `libjson-glib-dev` | `json-glib-devel` | `json-glib`      |
| pkg-config | `pkg-config`       | `pkgconf`         | `pkgconf`        |

GLib needs to be 2.68 or newer (released in 2021) for
`g_time_zone_new_identifier()`.

On macOS that boils down to:

```bash
brew install glib json-glib ncurses pkgconf
make
./cclock
```

## Installing

`make install` puts `cclock` in `$PREFIX/bin` and the bundled fonts, along
with their licenses, in `$PREFIX/share/curses-clock/fonts`. `PREFIX` defaults
to `/usr/local`, so on most systems that means:

```bash
make
sudo make install
```

or, for a copy that's all yours and needs no `sudo`:

```bash
make install PREFIX=~/.local
```

The font directory gets compiled into `cclock`, which is how an installed
copy finds its fonts no matter where you run it from. It's `FONTDIR` to
`make`, defaulting to `$PREFIX/share/curses-clock/fonts`, so give `make`
the same `PREFIX` (or `FONTDIR`) for the build as for the install, or just
pass it to `make install` and let that do the build. Changing `FONTDIR`
rebuilds `cclock`.

Packagers get the usual `DESTDIR` for staging, which is prepended to every
installed path but never compiled in:

```bash
make install PREFIX=/usr DESTDIR=/tmp/stage
```

Build with `FONTDIR=` (empty) to leave the font directory out of the search
path entirely, as before there was a `make install`. Then `make install`
installs only the binary, since nothing would look for the fonts. `make
uninstall`, with the same variables, takes it all back out.

macOS doesn't ship any PSF console fonts, so this repository bundles a few in
[`fonts/`](fonts/), including the default `spleen-12x24.psfu`. Run
`cclock` from the repository root, or `make install` it, and it'll find
them. See
[fonts/README.md](fonts/README.md) for licenses and where to get more.

Unless your config sets its own `fontpath`, `cclock` looks for the font in
these directories, in order, and uses the first match:

1. `.` (the directory you run `cclock` from)
2. `./fonts`
3. `FONTDIR`, where `make install` puts the bundled fonts (normally
   `/usr/local/share/curses-clock/fonts`; see [Installing](#installing))
4. `~/.local/share/consolefonts`
5. `/usr/share/consolefonts` (Debian/Ubuntu)
6. `/usr/lib/kbd/consolefonts` (Fedora/RHEL)

Fonts can be gzipped (`.psf.gz`, like most distro console fonts) or
uncompressed (`.psf`, `.psfu`, like Spleen's releases or Terminus built from
source). `cclock` checks for the gzip magic bytes rather than trusting the
file extension, and both PSF v1 and v2 are supported.

When a font carries a Unicode table (the `u` in `.psfu`, though plenty of
`.psf.gz` fonts have one too), `cclock` uses it to find the glyphs for the
digits, `:` and space. Fonts without a table are assumed to put each ASCII
character at the glyph with the same number, which holds for most Latin
console fonts.

If it can't find the font anywhere, it lists the directories it searched and
exits non-zero.

## Releases

Tags like `v1.0.0` are cut with `just release` and end up on the
[releases page](https://github.com/chicks-net/curses-clock/releases). Each
release carries:

| Asset | What it is |
| ------- | ------------ |
| `cclock-linux-x86_64` | Binary for 64-bit Linux |
| `cclock-darwin-arm64` | Binary for Apple silicon Macs |
| `curses-clock-<tag>.tar.gz` | The source at that tag, fonts included |
| `checksums.txt` | SHA-256 sums of the binaries, the tarball and the SBOM |
| `curses-clock-<tag>.tar.gz.cdx.json` | A CycloneDX SBOM of the tarball |
| `*.sigstore.json` | A cosign signature for each binary and for the tarball |
| `multiple.intoto.jsonl` | SLSA build provenance for the release |

GitHub's own "Source code" links on the release page aren't signed. The
signed source is the `curses-clock-<tag>.tar.gz` asset, which is a
`git archive` of the tag, so you can rebuild it and compare.

The binaries are built on GitHub's hosted runners and pass
`tests/smoke.sh` before they're uploaded. They use the system's shared
libraries rather than carrying their own:

- `cclock-linux-x86_64` was built on `ubuntu-latest`, so it needs a glibc
  at least as new as that Ubuntu release's and won't run on older
  distributions. It also needs the glib, json-glib and ncurses runtime
  packages from your distribution.
- `cclock-darwin-arm64` uses the ncurses that comes with macOS but expects
  `glib` and `json-glib` from Homebrew under `/opt/homebrew`. If you have
  those, `make` from the tarball is just as quick.

The binaries are built with the default `FONTDIR`, so wherever you unpack
one, it also looks for fonts in `/usr/local/share/curses-clock/fonts`. Copy
the `fonts/` directory from the tarball there, or to
`~/.local/share/consolefonts`, and the clock will run from any directory.

If a binary won't run where you are, build from the tarball.

To check a download, fetch the whole release into an empty directory and
compare the checksums:

```bash
gh release download v1.0.0 --repo chicks-net/curses-clock
sha256sum -c checksums.txt
```

(`sha256sum` is `gsha256sum` on a Mac with Homebrew's `coreutils`.)

Each binary and the tarball also have a signature made with
[cosign](https://docs.sigstore.dev/cosign/signing_with_blobs/). There is no
signing key to trust: the signature carries a certificate saying it was
produced by this repository's release workflow at that tag, and cosign
checks that:

```bash
cosign verify-blob \
  --bundle cclock-linux-x86_64.sigstore.json \
  --certificate-identity-regexp \
    '^https://github\.com/chicks-net/curses-clock/\.github/workflows/release\.yml@refs/tags/' \
  --certificate-oidc-issuer https://token.actions.githubusercontent.com \
  cclock-linux-x86_64
```

Swap in `curses-clock-v1.0.0.tar.gz` to check the tarball. GitHub also
holds a build attestation for each asset, and `multiple.intoto.jsonl` is
SLSA provenance for the binaries, the tarball and `checksums.txt`:

```bash
gh attestation verify cclock-linux-x86_64 --repo chicks-net/curses-clock

slsa-verifier verify-artifact \
  --provenance-path multiple.intoto.jsonl \
  --source-uri github.com/chicks-net/curses-clock \
  --source-tag v1.0.0 \
  curses-clock-v1.0.0.tar.gz
```

## TODO

Known bugs and planned work are tracked in
[GitHub issues](https://github.com/chicks-net/curses-clock/issues).

## My other clock projects

- [ctm](https://github.com/chicks-net/ctm) controls POE clocks over the network.
- [fini-clock](https://github.com/fini-net/fini-clock) is an attempt at making a clock app in Godot.
  (Currently this project is stuck in amber like `curses-clock` had been for so many years.)

## Acknowledgements

- <https://github.com/talamus/rw-psf> provided the best way to learn how to parse PSF that I have found yet.  Perl++  <http://linuxgazette.net/91/loozzr.html> is also informative.
- <http://stackoverflow.com/questions/111928/is-there-a-printf-converter-to-print-in-binary-format> made a good starting place for my byte_to_binary()
- <http://www.gtkforums.com/viewtopic.php?f=3&t=178486> for how to get time out of glib
