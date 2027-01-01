# PebbleGym 🏋️‍♂️

**Hevy Workout Routine Companion & History Tracker for Pebble Smartwatches**

> [!NOTE]
> **This is a Vibe-Coding project! 🎸✨**
> Built interactively using advanced agentic AI pair-programming to design, prototype, and build features on-the-fly.

PebbleGym brings your fitness routines directly to your wrist. Compatible with modern and classic Pebble platforms (`basalt`, `chalk`, `emery`, monochrome Pebble 2 Duo `flint`, and Pebble Round 2 `gabbro`), it allows you to sync your training plans from the **Hevy** app, track sets, adjust weights, and view your historical progress on the fly.

---

## 🌟 Key Features

*   🔗 **Hevy Routine Import**: Paste your public Hevy routine link (`https://hevy.com/routine/[id]`) in the offline bundled configuration page. The PebbleKit JS companion automatically fetches and parses the routine structure (with automatic background PKJS fallback if the mobile WebView restricts cross-origin requests).
*   🛠️ **Custom Routines**: Create new custom routines directly on the Settings Page if you prefer not to use Hevy. Add custom exercises, define your target weights, reps, and timers manually.
*   💡 **Button Hints**: Helpful on-screen hints to quickly reference button mappings during your workout (can be toggled off in settings).
*   📊 **Workout UI with Set Indicators**: Displays active exercise name, current set (e.g. `Set 2/4`), and targets (`10 x 80 kg`). Underneath, it highlights previous workout stats (`Last time: 10 x 75 kg`) for rapid progress tracking.
*   🟢 **Set Progress Ring/Dots**: Features custom-drawn progress dots showing completed sets (green), active sets (yellow ring), and upcoming sets (gray outline) directly on the screen.
*   🔒 **Accidental Click Protection**: Completing/logging a set requires a **long-press** on the *Select* button, preventing sweaty hands or accidental bumps from falsely marking sets as done.
*   🔀 **Exercise Jumping Menu**: Single-click on the *Select* button opens a quick scrollable list of all exercises. Jump around to any exercise if gym machines are busy, and skip/resume seamlessly.
*   ✏️ **Inline Weight & Reps Editor**: Long press the *Up* or *Down* buttons to dynamically tweak weight (+/- 2.5 kg/lbs) or reps (+/- 1) directly on the watch screen for the current set.
*   ⏱️ **Rest Timer & Haptics**: Triggers a customizable rest timer (60s, 90s, 120s, etc.) with a sleek progress bar. The watch double-pulses haptically when rest is finished.
*   💾 **Unlimited History & CSV Export**: The phone companion caches all completed workouts in `localStorage`, bypassing the watch's 4KB persistent storage limit. Export history into standard `.csv` spreadsheet files anytime.
*   🛡️ **Workout Persistence & Crash Recovery**: The active workout state is continuously saved. If the app closes or crashes, you can resume exactly where you left off without losing any logged sets.
*   ✅ **Workout Confirmation Dialog**: A safety prompt prevents accidental closure of your workout session from the quick exercise menu.
*   🏋️ **Custom Watch Launcher Icon**: Features a dedicated high-contrast dumbbell icon in the Pebble system launcher (App Drawer) across all target platforms.

---

## 🎮 On-Watch Button Map

| Button | Press Type | Action in Workout Screen | Action in Edit Mode |
| :--- | :--- | :--- | :--- |
| **SELECT (Middle)** | **Single Press** | Opens **Exercise Menu** (Jump or Finish) | Saves edits & returns |
| **SELECT (Middle)** | **Long Press** | **Logs active set as completed** | *None* |
| **UP (Top)** | **Single Press** | Scrolls up to previous set | Increments (+1 Rep / +2.5 weight) |
| **UP (Top)** | **Long Press** | Opens **Weight Editor** for current set | *None* |
| **DOWN (Bottom)** | **Single Press** | Scrolls down to next set | Decrements (-1 Rep / -2.5 weight) |
| **DOWN (Bottom)** | **Long Press** | Opens **Reps Editor** for current set | *None* |
| **BACK (Left)** | **Single Press** | Returns to sync screen / Dismisses rest timer | Cancels edits (discards changes) |

---

## 🔒 Permissions & Privacy (Manifest v2)

PebbleGym uses **Pebble Manifest v2** (`manifestVersion: 2`) with explicit, minimal, and optional (`required: false`) permissions:

*   **`Health` (optional):** Displays your live heart rate during workouts on watches equipped with a heart rate sensor.
*   **`Internet` — `api.hevyapp.com` only (optional):** Used exclusively to import and auto-reload workout routines from Hevy.

The smartphone settings page is bundled completely offline inside the `.pbw` (`data:text/html`), with no external fonts or analytics. If optional permissions are declined, custom routines and workout tracking continue to work fully offline.

---

## 🛠️ Technical Architecture

PebbleGym utilizes a split watchapp/phone-companion architecture:

```mermaid
graph TD
    subgraph Watch (C)
        main.c[main.c: UI / Workout State / Timer / Editor]
    end
    subgraph Phone (PebbleKit JS)
        index.js[index.js: AppMessage Sync / Hevy API Client]
        config.html[src/config-page/index.html: Offline Settings Page bundled via scripts/build_config_page.js]
    end
    
    config.html -- "data:text/html / Save Settings" --> index.js
    index.js -- "Sync Exercises & Sets (AppMessage)" --> main.c
    main.c -- "Log Completed Sets (AppMessage)" --> index.js
    index.js -- "Append to localStorage History" --> index.js
```

---

## 🚀 Building & Compiling

The watchapp compiles into a single Pebble bundle (`build/project.pbw` and `build/app.pbw`) using the modern Pebble SDK (4.44+ via `pebble-tool` 5.x) inside a self-contained Docker container defined by the repository [`Dockerfile`](Dockerfile).

1.  Make sure Docker is installed and running.
2.  Open your terminal inside the `pebble-gym-hevy` directory.
3.  Build the local Docker image once (or after `Dockerfile` changes):
    ```powershell
    docker build -t pebble-sdk-modern .
    ```
4.  Run the build script inside Docker:
    ```powershell
    docker run --rm -v "${PWD}:/app" pebble-sdk-modern bash /app/docker_build.sh
    ```
5.  The compiled watchapp bundle will be saved to `build/project.pbw` and `build/app.pbw`.

---

## 📦 Release Assets & App Store Listing

Fresh emulator screenshots for all 5 supported platforms (`basalt`, `chalk`, `emery`, `flint`, `gabbro`), store icons, banners, and copy-ready RePebble Developer Portal metadata for **v4.0** are maintained in [`release_assets/APPSTORE_LISTING.md`](release_assets/APPSTORE_LISTING.md).
