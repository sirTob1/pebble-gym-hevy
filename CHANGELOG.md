# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.0] - 2027-01-01

### Added
- **Pebble Round 2 (`gabbro`) Platform Support (US-51):** Added `"gabbro"` to `pebble.targetPlatforms` in `package.json` and adapted circular 260×260 (`#ifdef PBL_ROUND`, `bounds.size.h >= 240`) layout metrics across Sync, Workout (header, subheader with live heart rate, reps/weight, previous stats, progress dots, footer hints), Rest Timer, and Edit Mode in `src/c/main.c` (leaving `chalk` and all rectangular platforms untouched). Verified warning-free 5-platform build and circular rendering via headless `gabbro` emulator screenshots.
- **Pebble 2 Duo (`flint`) Platform Support (US-50):** Added `"flint"` to `pebble.targetPlatforms` in `package.json`, abstracted all color constants in `src/c/main.c` via semantic `PBL_IF_COLOR_ELSE` macros with distinct monochrome progress dot states (solid = completed, X = skipped, outline = upcoming, double ring = active), fixed compact `144×168` layout text-wrap/overlap issues (sync hint, subheader set label, rest timer progress dot clearance, edit & footer button hints, leaving `chalk` and `emery` untouched), fixed the GCC 14 `-Wformat-truncation` warning in `hr_buf`, added `libpng16-16` to `Dockerfile` for headless `qemu-pebble` emulator verification, and visually verified all key screens on `flint`.

### Changed
- **Release Assets, App Store Listing & `chalk` Layout Polish (US-52):** Refreshed headless emulator screenshots across all 5 supported platforms (`basalt`, `chalk`, `emery`, `flint`, `gabbro`) covering Workout View, Rest Timer, Weight Editor, and Exercise Menu in `release_assets/`, polished circular `180×180` (`chalk`) bezel clearance/spacing in `src/c/main.c` (leaving all other platforms unchanged), verified store icons (`48×48`, `144×144`) and banner (`720×320`), and added copy-ready Developer Portal metadata in `release_assets/APPSTORE_LISTING.md` for release `4.0`.
- **Pebble Manifest v2 & Explicit Permissions (US-49):** Migrated `package.json` to `"manifestVersion": 2` with explicit optional (`required: false`) `usesPermissions` for `Health` (live heart rate display) and domain-scoped `Internet` (`api.hevyapp.com` only), retaining `"capabilities": ["configurable", "health"]`, offline `data:text/html` settings, and Gadgetbridge dual-key compatibility.
- **Offline Bundled Settings Page (US-48):** Consolidated the smartphone settings page into `src/config-page/index.html` and added `scripts/build_config_page.js` (plus `npm run build:config` and `docker_build.sh` integration) to bundle it locally into `src/pkjs/config-page.generated.js` as a `data:text/html;charset=utf-8,...` URL, eliminating the external `sirtob1.github.io` dependency while preserving Pebble mobile app and Gadgetbridge compatibility (`showConfiguration` / `webviewclosed` and `return_to` fallback). Added opaque-origin `localStorage` guards, wrapped Hevy `XMLHttpRequest` calls in `try/catch` with automatic fallback to background PKJS `fetchHevyRoutine`, and replaced external Google Fonts (`fonts.googleapis.com` / `fonts.gstatic.com`) with system fonts so `api.hevyapp.com` remains the only external host.
- **Modern Pebble SDK Build Toolchain (US-47):** Added a self-contained repository `Dockerfile` installing Python 3.12, `uv`, `pebble-tool` 5.x, Node.js, SDL2/QEMU emulator dependencies, and Pebble SDK 4.44+ (alongside `.dockerignore` and `.gitattributes`). Updated `docker_build.sh` to build `build/project.pbw` and `build/app.pbw` cleanly without the legacy Python 2.7 `rebble/pebble-sdk` image or `report_memory_usage.py` workaround, aligned `package.json` to `<major>.<minor>` versioning (`4.0`), and updated `README.md` build instructions.

### Removed
- **Unused Legacy Message Keys (US-49):** Removed obsolete `APP_LOG_DATA` and `LOGGING_MODE` entries from the end of `messageKeys` in `package.json` without shifting any active key indices (`10000`–`10022`).
- **Legacy Config & Unused PKJS Files (US-48):** Removed the stale duplicate root `config.html`, replaced `src/pkjs/config.html` with `src/config-page/index.html`, and deleted unused legacy files `src/pkjs/graphics.js` and `src/pkjs/png.js`.

## [3.9.0] - 2026-10-24

### Added
- **Watch Launcher Icon:** Added a dedicated 25x25 dumbbell icon (`resources/images/menu_icon.png`) for the Pebble system launcher (App Drawer) across all supported platforms (`basalt`, `chalk`, `emery`). (Closes #49)

## [3.8.0] - 2026-08-14

### Fixed
- **Workout Persistence Resume:** Fixed a critical race condition bug where an interrupted workout session could not be resumed due to an empty routine ID being persisted. The watch will now correctly auto-resume or allow manual resume of the crashed session. (Closes #46)

## [3.7.0] - 2026-08-12

### Added
- **Resume Workout:** Added a dedicated "Resume Workout" option to the Routine Menu for interrupted sessions. (Closes #45)
- **Overwrite Protection:** Added a confirmation dialog if a user tries to start a new routine while a workout is already in progress, preventing accidental data loss.

## [3.6.0] - 2026-08-07

### Added
- **Custom Rest Timer:** Added the ability to specify a custom rest timer (in seconds) directly from the Settings page instead of being limited to predefined options. (Closes #35)

### Removed
- **App Logging:** Removed developer-centric logging features and UI from the app to streamline the codebase and settings page. (Closes #43)

### Fixed
- **Workout Persistence Crash:** Fixed a memory limit bug in the persistent storage structs that caused workout session progress to silently fail to save and subsequently be lost if the app crashed. (Closes #37)

## [3.5.0] - 2026-08-06

### Added
- **App Logging:** Implemented an efficient logging mechanism accessible via the Settings Page to assist with debugging app crashes.
- **Workout Confirmation:** Added a confirmation dialog when finishing or discarding a workout from the quick exercise menu to prevent accidental closures.

### Fixed
- **Workout Persistence:** Fixed a bug where starting a workout on the watch would not correctly track the active routine ID, causing the app to load the wrong routine or fail to recover if the app crashed during a workout.

## [3.4.0] - 2026-07-24

### Added
- **Workout Persistence:** The active workout state is now continuously saved. If the Pebble app or phone companion app crashes, closes, or restarts, your workout will automatically resume exactly where you left off without losing any logged sets.

### Fixed
- **Stability Fixes:** Resolved critical bugs that caused intermittent watch app crashes (Use-After-Free memory leaks and window stack corruption) during menu navigation and background syncs.

## [3.3.0] - 2026-06-25

### Added
- **Hold-to-Repeat Edit Mode:** You can now hold down the Up or Down buttons while editing weight or reps to continuously and quickly increase or decrease the values.

### Changed
- **Workout UI:** Increased font size of top status bar (time and current set) and previous performance stats for better legibility. Adjusted layout to prevent overlap with set indicator dots.

## [3.2.0] - 2026-06-17

### Added
- **Custom Workout Routines:** You can now create new custom workout routines directly from the watch's Settings page on your phone without relying on Hevy imports.
- **Add Exercises:** Added an "+ Exercise" button inside the Routine Editor to populate your custom routines.
- **Button Hints:** Helpful on-screen hints to quickly reference button mappings during your workout (can be toggled off in settings).

### Changed
- The Routine Editor now cleanly handles newly created empty routines and prevents saving blank templates.
