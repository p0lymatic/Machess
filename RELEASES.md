# Machess release procedure

`VERSION` is the only application version source. Stable releases accept exactly
`vMAJOR.MINOR.PATCH`, with decimal components, no leading zeroes (except `0`),
no suffix, and at most nine digits per component. A release tag must equal `v` +
`VERSION`. No Fremantle compatibility is implied.

The binary embeds that version and the build's Debian architecture. Meson checks
the compiler's amd64 / ARM hard-float ABI against dpkg-architecture. Hildon linkage
selects `leste`; absence selects `desktop`. Required target builds use
`-Dhildon=enabled`; GTK2 is always required. Packaging independently checks actual
ELF architecture and Hildon linkage in CI. Desktop packages cannot satisfy a Leste
request, including Leste amd64. ARM `armel` is unsupported by the updater.

Each release has these exact assets (with the current VERSION substituted):

- `machess_VERSION_desktop_amd64.deb`
- `machess_VERSION_leste_amd64.deb`
- `machess_VERSION_leste_armhf.deb`
- `machess-update.json`
- `SHA256SUMS`

The schema-1 UTF-8 JSON manifest is generated from final package bytes by
`scripts/release_contract.py manifest FILE...`. Example shape (values abbreviated;
this is not a usable manifest or a live release):

```json
{"schema":1,"version":"0.2.0","assets":[
  {"platform":"leste","architecture":"armhf",
   "name":"machess_0.2.0_leste_armhf.deb","size":12345,
   "sha256":"<64 lowercase hexadecimal digits>"}
]}
```

Manifest entries must be unique by platform/architecture, have the exact basename,
and match Debian `Package: machess`, `Version`, `Architecture`, and
`X-Machess-Platform`. GitHub release asset sizes must match the manifest, as must
actual downloaded bytes and SHA256. The updater also reads Debian metadata with a
bounded, cancellable `dpkg-deb --field` subprocess; it never installs with dpkg.
The local HTTP fixture uses the real Python manifest producer and inert packages.
Digest verification binds the package to the HTTPS GitHub manifest, not to an
independent offline signing identity.

## Local verification

Reuse the existing development image; no new image or host installation is needed:

```sh
docker run --rm --cpus=2 --memory=2g --memory-swap=2g \
  --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/work" -w /work \
  machess-build:input scripts/build.sh -Dhildon=disabled
```

Inside that image: `scripts/updates-smoke.sh` runs native GTK fixtures under Xvfb;
`MACHESS_PACKAGE_OUTPUT=artifacts/updates-ci/packages scripts/package.sh -Dhildon=disabled`
produces the desktop deb and manifest. `scripts/verify-package.sh DIR desktop amd64`
checks the actual ELF and metadata, then runs the extracted executable.
`scripts/verify-updates-installed.sh` installs that desktop package in a fresh,
network-isolated existing build container and runs fixtures without application
sources/data mounted; it never invokes a real update handler.
`python3 tests/ci_test.py` requires PyYAML (included in the CI image).
`build/updater-probe` explicitly checks the public GitHub endpoint without auth;
it is not a deterministic test and does not download or install anything.

`SOURCE_DATE_EPOCH` fixes package staging mtimes. CI obtains it from the checked-out
commit and uses compiler prefix maps. Packages use bounded xz compression with
root ownership. Environment/package versions are logged; repositories are signed
live apt repositories, not frozen dependency snapshots. Identical outputs across
arbitrary future dependency versions are not promised.

## Hosted CI and review gate

`.github/workflows/ci.yml` runs on PRs, pushes, tags and manual dispatch. Three jobs
build in matching Bookworm containers; Leste adds the signed daedalus archive and
requires libhildon1-dev. The primary key fingerprint is pinned to
`4AA81E3E026EFE82E47D6901545FEC4E0927F6FD`. Apt verifies archive signatures and
expiry normally; failures must be fixed at the repository/key source, never by
disabling signature or TLS checks. armhf uses QEMU `linux/arm/v7` on GitHub only.
These are hosted target-library builds, not device tests.

All Meson suites run from source. Native updater fixtures run on each target;
desktop additionally exercises the ordinary game, offline persistence, input and
online engine boundary. Inert HTTP/UCI fixtures are not authenticated Lichess or
real-device update evidence. Logs, screenshots and final packages are retained as
separate artifacts, including failure logs. No local images, ignored fixture
artifacts, VPS paths or personal tokens are required.

Only after **all three build jobs succeed**, an existing matching `vX.Y.Z` tag
push, or manual dispatch on that tag with `draft_release=true`, may run the draft
job. It has a job-scoped GitHub token, `contents: write` and `actions: read`;
validation has only `contents: read`. Fork PRs cannot run the write job. Checkout
does not persist credentials. The draft helper requires the complete three-target
matrix, regenerates the manifest/checksums, then uses `gh release create --draft
--verify-tag --latest=false`. It cannot create a tag or silently publish latest.
An existing release makes creation fail; no release is overwritten.

Parent must publish source, inspect actual hosted logs and artifacts, and arrange
real Leste testing. Publishing the reviewed draft is a **separate explicitly
authorized operation**. Until a stable release is published, the client must say
«Пока нет релизов». No workflow, tag, draft or public release was created during
local implementation.

## Runtime behavior

One nonblocking startup check per 24 hours, recorded before the request, can be
disabled with «Проверять при запуске». Manual «Обновления» → «Проверить» is always
available. There is no daemon/polling or automatic download/install; a startup
result never presents a window over a game. All transport is separate from the
Lichess client and sends no account credentials. Draft/prerelease/current/older
releases do not offer upgrades. Release text/HTML is never rendered.

HTTP has TLS verification, connect/total/low-speed limits, at most three validated
CDN redirects, 64 KiB JSON and 32 MiB package bounds. Only the exact official
repository download path and HTTPS GitHub release CDN hosts
`release-assets.githubusercontent.com` / `objects.githubusercontent.com` are
accepted. 404 means no releases; 403/429 give a bounded in-process Retry-After
cooldown (default one hour). There are no automatic retries. Conditional ETag/304
caching is not implemented; unexpected statuses produce a concise error.

The private `updates/` directory beside the application's durable state contains
preferences (0600) and verified packages (0600), with a 0700 directory and checked
ancestors. Downloads are bounded in worker memory; only verified bytes reach a
private `.part`, metadata is checked, then the file is atomically finalized.
Cancelled/incomplete files are removed. Cancellation and shutdown stop the worker;
stale completion cannot restore an offer. Explicitly downloaded verified files
may remain for manual installation; no periodic cleanup daemon is created.

«Установить» is an explicit action that dispatches the verified file through the
system's registered Debian MIME handler using GIO and a file argument. No shell,
sudo, privileged helper or root installer is invoked by Machess. A live online
party disables installation. No handler means the package is kept and its path
shown. The actual handler and device privilege prompt depend on the installed
system and remain to be verified on Leste. Tests inject harmless success/failure
handlers; they never perform an upgrade.
