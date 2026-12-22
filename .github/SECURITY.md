# Security Policy

`curses-clock` is a small, low-traffic hobby project: a clock that draws big
digits in your terminal. It's maintained by one person in their spare time, so
please set your expectations accordingly. That said, I do take security
reports seriously and I'd much rather hear about a problem than not.

## Supported Versions

Only the latest release and whatever's on `main` get fixes. There are no
backports to older releases. If you're running an older version, the fix is to
upgrade.

| Version          | Supported |
| ---------------- | --------- |
| `main`           | Yes       |
| Latest release   | Yes       |
| Anything older   | No        |

## Reporting a Vulnerability

Please **don't** open a public issue for security problems.

Instead, use GitHub's private vulnerability reporting:

1. Go to the [Security tab](https://github.com/chicks-net/curses-clock/security)
   of this repository.
2. Click **Report a vulnerability**.
3. Fill in as much detail as you can.

Or go straight to the
[new advisory form](https://github.com/chicks-net/curses-clock/security/advisories/new).

Helpful things to include:

- what you found and why it matters
- steps to reproduce, or a proof of concept
- the version or commit you tested against
- your OS and terminal, if they seem relevant

## What to Expect

- **Acknowledgment:** I'll aim to respond within **30 days**. Usually it'll be
  faster, but life happens and this isn't my day job.
- **Assessment:** Once I've looked at the report, I'll let you know whether I
  consider it a real vulnerability and roughly what I plan to do about it.
- **Fix and release:** Confirmed issues get fixed on `main` and shipped in a
  new release. How fast depends on severity and how gnarly the fix is.
- **Disclosure:** After a fix is released, I'll publish a GitHub security
  advisory. I'm happy to credit you in it unless you'd rather stay anonymous.

If you haven't heard anything after 30 days, feel free to nudge me on the
report thread.

## Verifying Releases

Every release is checksummed, signed and comes with build provenance, so you
can check that what you downloaded is what the release workflow built.
The [Releases](../README.md#releases) section of the README lists the assets.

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

## Scope

In scope: the code in this repository (`curses_clock.c`, the bundled fonts,
the build files, and the GitHub Actions workflows) and the release artifacts
published from it.

Out of scope: bugs in third-party dependencies like `ncurses` itself. Please
report those upstream, though I'm glad to hear about them if they affect this
project.
