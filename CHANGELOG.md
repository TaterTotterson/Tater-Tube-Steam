# Changes

## 1.9.9 — December 12, 2026

- Finds ROMs for all six bundled game ports by filename, without scanning ROM
  contents for MD5/SHA checks or starting an extraction preflight. The engine
  checks game-version compatibility when it starts.
- Shows the selected game, download progress, transferred bytes and speed.
  Home cancels preparation, removes partial downloads and prevents launch.
- Uses a shared limit for downloaded games and port ROM copies. The default
  uses half the data drive, capped at 128 GB; Game Center settings offer fixed
  limits up to 256 GB. Tater removes the least recently played copies when
  space is needed, preserving saves, settings and source libraries.
- Supports the same preparation and storage controls for mounted RetroNAS
  libraries and the download-only fallback when FUSE is unavailable.
- Keeps the Steam release builder working with Debian's archived packages.
- Adds regression coverage for filename matching, download progress, safe
  cancellation, retrying downloads and cache eviction.

Existing installs can update from **Settings → System → Check For Updates**.
New users can follow the [Steam Deck installation guide](docs/STEAM-DECK-INSTALL.md).
