# PebbleGym — Pebble App Store Listing (v4.0)

Copy-ready metadata for the RePebble Developer Portal.

## Basic Information

- **App Name:** `PebbleGym`
- **Version:** `4.0`
- **UUID:** `da2774db-f542-491b-871d-f8ad7eb02e1c`
- **Category:** `Health & Fitness`
- **Source Code URL:** `https://github.com/sirTob1/pebble-gym-hevy`
- **Primary Package:** `build/app.pbw`
- **Supported Platforms:** `basalt`, `chalk`, `emery`, `flint`, `gabbro`

---

## App Store Description (<= 1,600 characters)

```text
PebbleGym brings your strength training routines straight to your wrist—with optional Hevy import, offline custom routines, rest timer, live heart rate, and full workout history.

Key Features:
- Hevy Routine Import: Paste a public Hevy routine link in the settings page to sync exercises, target sets, reps, weights, and timed sets (optional auto-reload before workouts).
- Offline Custom Routines: Build and edit your own routines directly on your phone without any Hevy account or internet connection.
- Wrist Tracking & Protection: Clear big-number reps/weight layout with previous workout stats and set progress dots. Long-press SELECT to log sets safely and avoid accidental taps.
- Inline Editor & Exercise Menu: Long-press UP/DOWN to adjust weight or reps on the fly (hold-to-repeat). Single-press SELECT to jump between exercises or finish/discard with confirmation.
- Rest Timer & Haptics: Customizable rest timer with progress bar and double-pulse alert when your next set starts.
- Crash Recovery & History: Active workouts are persisted continuously so sessions can be resumed after restarts. History is saved on your phone with CSV export.

Supported Watches:
Pebble Time / Time Steel (basalt), Pebble Time Round (chalk), Pebble Time 2 (emery), Pebble 2 Duo (flint), and Pebble Round 2 (gabbro).

Permissions (Manifest v2, all optional):
- Health: Live heart rate display during workouts on supported watches.
- Internet (api.hevyapp.com only): Importing and auto-reloading Hevy routines.
The settings page runs completely offline with no ads, trackers, or external fonts.
```

---

## Release Notes (v4.0)

```text
PebbleGym 4.0 brings full Manifest v2 permission transparency, an offline settings page, and support for Pebble 2 Duo (flint) and Pebble Round 2 (gabbro):

- Manifest v2 Permissions: Explicitly declares only two optional permissions—Health (live heart rate on supported watches) and Internet restricted exclusively to api.hevyapp.com (Hevy routine import/auto-reload). Offline custom routines work without granting either permission.
- Offline Settings Page: Bundled directly inside the app (data:text/html) with no external hosting or Google Fonts.
- New Platform Support: Native monochrome support for Pebble 2 Duo (flint) with distinct progress dot states, plus tailored 260x260 circular layouts for Pebble Round 2 (gabbro).
- Layout Polish: Fixed compact 144x168 (flint/basalt) and circular 180x180 (chalk) text wrapping, bezel clearance, and rest timer spacing.
- Modern SDK: Built with Pebble SDK 4.44+ across all 5 target platforms.
```

---

## Manifest v2 Permissions Summary

| Permission | Required | Scope | Purpose |
| :--- | :--- | :--- | :--- |
| `Health` | `false` (optional) | Watch heart rate | Displays live heart rate (`bpm`) during workouts on watches with an HR sensor. |
| `Internet` | `false` (optional) | `api.hevyapp.com` only | Imports and auto-reloads workout routines from Hevy. |

---

## Asset Upload Checklist

### Store Icons & Banner
- [ ] Small Icon (48×48): `release_assets/app_icon_small_48x48.png`
- [ ] Large Icon (144×144): `release_assets/app_icon_large_144x144.png`
- [ ] Banner (720×320): `release_assets/appstore_banner.png`
- [ ] Watchapp Binary: `build/app.pbw`

### Platform Screenshots (4 per platform)

| Platform | Watch Models | Resolution | Screenshots |
| :--- | :--- | :--- | :--- |
| `basalt` | Pebble Time / Time Steel | 144×168 | `screenshot_workout_144x168.png`, `screenshot_rest_144x168.png`, `screenshot_edit_144x168.png`, `screenshot_menu_144x168.png` |
| `chalk` | Pebble Time Round | 180×180 | `screenshot_workout_180x180.png`, `screenshot_rest_180x180.png`, `screenshot_edit_180x180.png`, `screenshot_menu_180x180.png` |
| `emery` | Pebble Time 2 | 200×228 | `screenshot_workout_200x228.png`, `screenshot_rest_200x228.png`, `screenshot_edit_200x228.png`, `screenshot_menu_200x228.png` |
| `flint` | Pebble 2 Duo | 144×168 (B/W) | `screenshot_workout_flint_144x168.png`, `screenshot_rest_flint_144x168.png`, `screenshot_edit_flint_144x168.png`, `screenshot_menu_flint_144x168.png` |
| `gabbro` | Pebble Round 2 | 260×260 | `screenshot_workout_260x260.png`, `screenshot_rest_260x260.png`, `screenshot_edit_260x260.png`, `screenshot_menu_260x260.png` |
