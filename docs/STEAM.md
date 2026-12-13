# Steam Deck and Linux desktop port

The desktop release is a Linux x86_64 build of the same open-source Tater Tube
application. It is distributed through GitHub and can be added to SteamOS as a
non-Steam application. It is not a Raspberry Pi image and does not fork the
product name or module names.

## ROM downloads and storage

Downloaded ROMs use a shared least-recently-played cache. The default budget is
50% of the filesystem containing Tater's data, capped at 128 GiB. Game Center →
ROM Download Cache Limit also offers fixed limits up to 256 GiB. Every download
leaves 5% of the filesystem free (at least 512 MiB, at most 2 GiB), even when the
selected cache limit is larger. If a game cannot fit, Tater explains the problem
before launching; existing saves are preserved.

The preparation screen shows the game title, transferred bytes, percentage and
speed; Home cancels. Network games are prepared locally before the emulator
starts, including CUE/BIN and M3U companions. Missing cache files are downloaded
again on the next selection. Only registered ROM copies are evicted, in order
of recent use; source libraries, saves, states, settings and generated port
assets are retained. Local ROM libraries are played in place. Port ROM copies
share the same budget. No ROM checksums are calculated for these downloads.

The same limit covers mounted RetroNAS games and the FUSE-less rclone download
fallback. Completed files are promoted from a disposable partial path; failed
and cancelled transfers are not launched. The remote catalog stores file sizes
for space checks without reading ROM contents. An emulator keeps its current disc
set protected; later selections can fetch any companions evicted from old sets.

## Steam Deck installation

Tagged releases publish the portable archive plus
`Install-Tater-Tube.desktop`, `install-steam-deck.sh`, and the Steam library
artwork archive. The desktop launcher downloads the current installer; the
installer verifies the application and artwork archives, installs them under
the current user's home directory, creates a Linux desktop entry, and uses
SteamOS's `steamos-add-to-steam` helper when available. It reads the generated
shortcut ID from Steam's local shortcut database and installs the matching
grid, portrait, hero, logo, and icon files without modifying the shortcut
record itself.

Re-running the installer updates the application while preserving the normal
Tater Tube data directory. Full user instructions are in
[`docs/STEAM-DECK-INSTALL.md`](STEAM-DECK-INSTALL.md).

## Current boundary

The `TATER_TUBE_STEAM` CMake option changes distribution behavior while keeping
the shared application and QML module code:

- PC Link remains available through a bundled Moonlight runtime.
- Game Center remains available through bundled RetroArch and approved cores.
- RetroNAS remains a first-class Game Center source. Steam builds use a bundled
  rclone SMB client and an unprivileged, read-only FUSE mount instead of the
  Pi-only `sudo mount.cifs` helper. If FUSE is unavailable, Tater Tube catalogs
  the share with rclone and downloads only the selected game into the managed local ROM
  cache. Referenced CUE/BIN and M3U files are fetched together. A user-selected
  local ROM folder remains available as a second fallback.
- The Pi-only RetroArch core installer is not exposed.
- Manual GitHub installations can update from **Settings > System > Check For
  Updates**. The user-level updater verifies the release, preserves application
  data, atomically replaces the portable app, and restarts Tater Tube.
- Pi service, SSH, Bluetooth-service, and Argon fan controls are not exposed.
  Controller mapping remains available; controller pairing is handled by Steam.
- The companion HTTP API is disabled by default. A user can opt in with
  `MP240_API_ENABLED=1`; its default Steam bind address is `127.0.0.1`.
- mpv, Moonlight, RetroArch, cores, yt-dlp, and rclone can be discovered under
  the depot's `usr/share/240mp/vendor` directory.

## Game Center scanning

Bundled ports match game filenames and extensions without reading ROM contents
for MD5/SHA checks or starting a preflight validator. Matching ignores case,
spaces and punctuation and recognizes canonical `baserom` names. The engine
handles ROM-version compatibility at launch.

Mounted RetroNAS and local folders use a saved catalog and report actual scan
stages. In the FUSE-less download-cache mode, ports are matched directly against
remote filenames without downloading ROMs; only the selected game is fetched.
Cached catalogs are rebuilt once for the filename-matching format. Port copying
runs outside the UI thread, and Home cancels it before an engine can start.

## Build

The release path builds the application inside Valve's official Steam Linux
Runtime 3.0 (sniper) SDK image. The image is digest-pinned and installs a
digest-pinned Qt and linuxdeploy toolchain:

```bash
./scripts/build-steam-sniper.sh
```

For a fast compile-only development build inside any x86_64 Linux environment:

```bash
./scripts/build-steam-linux.sh
```

The staged portable application is written to `out/steam/depot`. Its Linux
launch executable is:

```text
launch-tater-tube.sh
```

For a portable depot outside the sniper builder, set `LINUXDEPLOY` to the
linuxdeploy executable and make the linuxdeploy Qt plugin available:

```bash
LINUXDEPLOY=/path/to/linuxdeploy ./scripts/build-steam-linux.sh
```

Set `STEAM_REQUIRE_COMPLETE_RUNTIME=1` in release automation so a build fails
until mpv, Moonlight, RetroArch, approved cores, yt-dlp, rclone, the pinned
sm64coopdx, 2 Ship 2 Harkinian, Ship of Harkinian, and SpaghettiKart port
engines, and all third-party notices are present in their expected paths.

Vetted runtime bundles can be injected without checking binaries into the
source tree:

```bash
STEAM_MPV_BUNDLE=/runtime/mpv \
STEAM_MOONLIGHT_BUNDLE=/runtime/moonlight-sdl \
STEAM_RETROARCH_BUNDLE=/runtime/retroarch \
STEAM_YTDLP_BUNDLE=/runtime/yt-dlp \
STEAM_RCLONE_BUNDLE=/runtime/rclone \
STEAM_PORTS_BUNDLE=/runtime/ports \
STEAM_THIRD_PARTY_NOTICES_DIR=/runtime/notices \
STEAM_REQUIRE_COMPLETE_RUNTIME=1 \
LINUXDEPLOY=/tools/linuxdeploy \
./scripts/build-steam-linux.sh
```

Tagged releases download the immutable archive and SHA-256 recorded in
`packaging/steam/runtime-bundle.lock`. This prevents unchanged native engines
and cores from being rebuilt for every application release.

When an upstream runtime, port engine, core, toolchain, patch, or ABI changes,
build and package a new bundle locally:

```bash
./scripts/build-steam-runtimes.sh out/steam-runtime
./scripts/prepare-steam-static-tools.sh out/steam-runtime
./scripts/package-steam-runtime-bundle.sh
```

Publish the resulting archive as a new, never-overwritten GitHub Release asset,
then update the lock to its tag, filename, and SHA-256. The fetch script verifies
the archive before extraction:

```bash
./scripts/fetch-steam-runtime-bundle.sh out/steam-runtime
```

Build mpv, Moonlight, RetroArch, the approved x86-64 core bundle, and the
patched native port engines:

```bash
./scripts/build-steam-runtimes.sh ../Tater-Tube-Steam-Runtime
```

The build pins source revisions for mpv, FFmpeg, libplacebo, Moonlight,
RetroArch, and every core. Approved cores are written to `retroarch/cores`.
sm64coopdx is built from its pinned v1.5.1 commit in the Steam Runtime 3 SDK,
with the Tater Tube exit-menu and Steam compatibility patches, and is written
to `ports/sm64coopdx`.
2 Ship 2 Harkinian is built from pinned 4.0.2 source in the Steam Runtime
builder and is written to `ports/2ship2harkinian`. Its patch automatically uses
the ROM Game Center selected, keeps the generated `mm.o2r` under the
user's writable data directory, and provides **Exit to Tater Tube**.
Ship of Harkinian is built from pinned 9.2.3 source and is written to
`ports/shipwright`. Its patch processes Game Center's selected ROM without a
file picker, keeps `oot.o2r` or `oot-mq.o2r` in writable user data, and labels
its power action **Exit to Tater Tube**. The engine bundle includes its pinned
source information and available submodule licenses. Shipwright does not publish
a project-level license in its repository, so retain the confirmed upstream
redistribution permission with the GitHub release records.
SpaghettiKart is built from pinned 1.0.0 source and is written to
`ports/spaghettikart`. Its patch imports Game Center's selected Mario Kart 64
(USA) ROM without a file picker, keeps the generated `mk64.o2r` in writable user
data, enables controller navigation, and provides **Exit to Tater Tube**. Only
the port-owned `spaghetti.o2r` is bundled. SpaghettiKart does not publish a
project-level license in its repository, so retain the confirmed redistribution
permission with the GitHub release records.
Starship is built from pinned 2.0.0 source and is written to `ports/starship`.
Its patch imports Game Center's selected Star Fox 64 USA 1.0 or 1.1 ROM
without a file picker, keeps the generated `sf64.o2r` in writable user data,
enables controller navigation, and provides **Exit to Tater Tube**. The release
includes only the CC0 engine, extraction metadata, and port-owned
`starship.o2r`.
Dusklight is built from pinned 1.4.1 CC0 source and is written to
`ports/dusklight`. Its patch labels the controller-accessible quit menu
**Exit to Tater Tube**. Game Center streams a supported user-owned GameCube USA
or EUR Twilight Princess disc image directly from the configured library; the
engine performs its own game/supported-region check and no disc content enters the
depot. Dusklight supports ISO/GCM, CISO, GCZ, NFS, RVZ, WBFS, WIA, and TGC
containers and uses Vulkan on SteamOS.

The RetroArch cores' corresponding-source archives, upstream license files,
manifest, and SHA-256 inventories are written beneath `notices/retroarch-cores` and enter
the depot with the binaries. The source packager excludes common ROM, disc,
game-data, and firmware extensions so unrelated upstream test assets cannot
silently enter the portable archive. Each core is compiled from that repacked
archive rather than from the unfiltered download.

Use the prepared tools in a Sniper development depot with:

```bash
STEAM_MPV_BUNDLE=../Tater-Tube-Steam-Runtime/mpv \
STEAM_MOONLIGHT_BUNDLE=../Tater-Tube-Steam-Runtime/moonlight-sdl \
STEAM_RETROARCH_BUNDLE=../Tater-Tube-Steam-Runtime/retroarch \
STEAM_RCLONE_BUNDLE=../Tater-Tube-Steam-Runtime/rclone \
STEAM_YTDLP_BUNDLE=../Tater-Tube-Steam-Runtime/yt-dlp \
STEAM_PORTS_BUNDLE=../Tater-Tube-Steam-Runtime/ports \
STEAM_THIRD_PARTY_NOTICES_DIR=../Tater-Tube-Steam-Runtime/notices \
./scripts/build-steam-sniper.sh
```

Each bundle is copied beneath its matching `vendor` directory. The rclone
bundle must contain `bin/rclone`. The RetroArch bundle must include the approved
cores under `cores/`. When linuxdeploy is enabled, the app plus the bundled mpv,
Moonlight, and RetroArch executables are all scanned for shared-library
dependencies. The notices directory must contain:

```text
mpv.txt
moonlight-sdl.txt
retroarch.txt
retroarch-cores.txt
yt-dlp.txt
rclone.txt
qt.txt
APPROVED-CORES.txt
```

`APPROVED-CORES.txt` contains one exact `*_libretro.so` filename per line. The
depot validator rejects any bundled core not present in that list.
Sniper builds also copy Qt's official SPDX documents for Qt Base, Declarative,
and SVG into `THIRD_PARTY_NOTICES/qt-sbom`. Every depot includes Tater Tube's
`LICENSE.txt`, exact source revision, and corresponding-source location.

The Steam replacements intentionally omit the Pi edition's personal or
non-commercial cores. bsnes replaces Snes9x, BlastEm replaces Genesis Plus GX
for supported Mega Drive/Genesis cartridge formats, Geolith handles `.neo` and
Neo Geo CD content, and current MAME handles arcade and zipped Neo Geo sets.
There is currently no bundled Sega CD or Sega 32X replacement. BlastEm does
not accept SMD images in this build, and current MAME may require ROM sets
matching its newer database rather than old MAME 2000/2003 sets.
The distributable blueMSX databases and C-BIOS machine are bundled and seeded
to the user's writable RetroArch system directory; proprietary BIOS files are
never included.

Run the validator directly against an existing depot with:

```bash
STEAM_REQUIRE_COMPLETE_RUNTIME=1 \
STEAM_REQUIRE_PORTABLE_DEPOT=1 \
./scripts/validate-steam-depot.sh out/steam/depot
```

It checks required runtimes, Qt plugins, x86-64 ELF architecture, unresolved
shared libraries, core approvals, notices, leaked credentials, and common
ROM/disc-image extensions. The build also writes `DEPOT-SHA256SUMS.txt`.

## Runtime layout

```text
depot/
├── launch-tater-tube.sh
├── LICENSE.txt
├── SOURCE.txt
├── BUILD-COMMIT.txt
└── usr/
    ├── bin/tater-tube
    ├── lib/
    ├── plugins/
    ├── qml/
    └── share/240mp/
        ├── Main.qml
        ├── assets/
        ├── modules/
        ├── scripts/
        └── vendor/
            ├── mpv/bin/mpv
            ├── moonlight-sdl/bin/moonlight
            ├── retroarch/bin/retroarch
            ├── retroarch/cores/
            ├── ports/sm64coopdx/
            ├── ports/2ship2harkinian/
            ├── ports/shipwright/
            ├── ports/spaghettikart/
            ├── ports/starship/
            ├── ports/dusklight/
            ├── yt-dlp/bin/yt-dlp
            └── rclone/bin/rclone
```

## Steam Deck library artwork

The manual installer includes five assets from `assets/steam/library` and
attaches them to Tater Tube's non-Steam shortcut in Gaming Mode. Rebuild and
validate those assets with:

```bash
./scripts/build-steam-library-artwork.sh
```

The artwork sources and generated files remain outside the portable application
archive. The release workflow packages only the five generated shortcut assets
in `Tater-Tube-Steam-Artwork.tar.gz`.

## GitHub release gates

Before publishing a tagged GitHub release:

1. Build in the pinned Steam Linux Runtime SDK and test in Steam Deck Gaming
   Mode plus desktop Linux.
2. Bundle every required shared library and QML/Qt plugin; validate the depot
   on a clean machine.
3. Record license notices and exact source revisions for every bundled runtime.
4. Confirm the pinned core manifest and bundled license/source inventory still
   match the release.
5. Test controller-only navigation, suspend/resume, display scaling, video
   playback, Sunshine pairing, RetroNAS mounting/reconnection, and
   launching/returning from RetroArch.
6. Test RetroNAS in both FUSE and download-cache modes, including guest and
   authenticated SMB, sleep/resume, network loss, CUE/BIN games, and cache
   eviction.
7. Validate the user-level installer, updater manifest, release checksums, and
   generated What's changed notes.
