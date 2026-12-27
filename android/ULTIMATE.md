# Moonlight Ultimate — Android

Vendored copy of the official Android client
([`moonlight-stream/moonlight-android`](https://github.com/moonlight-stream/moonlight-android)),
branded as **Moonlight Ultimate** to match the desktop client in this repository.

## Provenance

| | |
|---|---|
| Upstream repo | `moonlight-stream/moonlight-android` |
| Upstream commit | `10ce79fc844d15c387bc2e2fbd8750ec5d602c5f` ("Update dependency com.squareup.okhttp3:okhttp to v5.5.1", 2026-12-19, post-v12.2) |
| Vendored in | commit `69d541d` on `arena/09fe2f6e-moonlight-ultimate` (nested `.git` metadata stripped; recursive submodules included as plain files) |
| Submodule pins | `moonlight-common-c @ 97dd7dd` (+ `enet dc2b340`, `nanors 5438d0e`) — note the desktop tree uses the same `moonlight-common-c` pin |
| License | GPLv3 (`LICENSE.txt` preserved) |

The Android app and public sideload APK use the name **Luar Play** (`Luar-Play.apk`, `app_label`, in-app wordmark, and performance overlay header). Upstream Moonlight Android authorship/copyright notices and the GPLv3 license remain intact, and the `applicationId` stays `com.vigiamap.moonlightultimate` for in-place updates.

## Ultimate changes (single follow-up commit — reappliable on upstream bumps)

- **Own `applicationId`** (`com.vigiamap.moonlightultimate`, root flavor `…​.root`), as upstream asks of forks in `app/build.gradle`. This lets Ultimate install side-by-side with the official app and is a prerequisite for ever publishing it. The Java `namespace`/packages (`com.limelight`) are intentionally unchanged.
- **Labels:** `app_label` → "Luar Play" ("Luar Play (Debug)" / "Luar Play (Root)" / "Luar Play (Root Debug)" variants).
- **Version:** `versionName 12.2-ultimate.16` (versionCode 330).
- **Theme:** new `res/values/colors.xml` palette (`ultimate_background #0D1721`, surface `#12202E`, accent `#35D6E8` — same identity as the desktop dark theme); `AppTheme.windowBackground` and the API-21+ status/navigation bar colors use it. The `StreamTheme` itself is untouched; only the in-stream performance overlay panel was restyled (ultimate.3, below).
- **Visible branding (ultimate.2):** "MOONLIGHT ULTIMATE" cyan wordmark header on the PC screens (portrait + landscape), cyan discovery text, PC/app grid items become surface cards with a cyan outline on focus/press (`ultimate_grid_item_background`), the app-list title turns bold cyan, and the launcher tile background goes `#565C64` → `#0D1721`. (v1 only changed label/version/backgrounds, which looked near-identical to the official app.)
- **In-stream overlay (ultimate.3):** the performance overlay gets the same identity as the desktop client's new stats panel — `MOONLIGHT ULTIMATE` header line (prepended in `MediaCodecDecoderRenderer`), cyan text on a dark navy panel with cyan border (`ultimate_perf_overlay_background` in `activity_game.xml`, also used by the notification overlay). Stats content itself is unchanged upstream data.
- **Launcher header (ultimate.4):** following the approved concept in `docs/mockups/`, the PC screens' wordmark becomes a header block — cyan crescent moon mark (`ultimate_moon_logo` vector) + wordmark + `STREAM YOUR PC GAMES ANYWHERE` tagline (portrait and landscape) — and PC tile names turn bold Ultimate white. The mockup's combined PCs+Games home and bottom nav were not copied literally: browsing is PC-first (games load per host) and the top bar already carries settings/help/add-PC actions, so a bottom bar would duplicate them; per-host GPU/OS card data is also not exposed by the protocol model.
- **Layout pass (ultimate.5, per user feedback that v4 did not match the mockup layout):** PC tiles become wide horizontal host cards (icon left, name + live status line right — Online/Pairing required/Offline/Checking bound in `PcGridAdapter` from the real computer state) in 2 columns; game tiles move to 3-column width (118dp, 118×158dp covers); a bottom navigation bar (HOME/GAMES/SETTINGS/ADD PC) is added to `PcView` and `AppView` with real actions (Games opens the first online paired PC's app list; Home finishes `AppView`). Still not faked: GPU/OS card subtitles (not in the protocol model) and a combined PCs+Games feed on one screen (games are per-host; the GAMES tab is the entry point).
- **Combined home + Add PC (ultimate.6, approved concepts `docs/mockups/launcher-layout-v2.png` / `add-machine.png`):** portrait `PcView` becomes the mockup's single-screen layout — COMPUTERS label + wide host cards, then a GAMES header with ALL GAMES pill and a 3-column games grid on the same scrolling home screen. The games grid is fed from the first paired PC's AppView cache (`applist` cache file, real boxart via `AppGridAdapter`); tiles/ALL GAMES open the full `AppView`, which polls and refreshes the cache. Landscape keeps the v5 PC-grid layout. `AddComputerManually` is restyled to the concept (cyan title, PC + plus illustration block, Address→Pair→PIN step indicator with step 1 active, Ultimate input field, helper text, full-width CONNECT button); ids and flow unchanged (pairing/PIN still follow in `PcView`).

- **Menu polish (ultimate.8, approved concept `docs/mockups/menu-android-home-v3.png`):** portrait combined home keeps the ultimate.6 single-screen layout (user confirmed keeping it over the official PC-only home, where tapping a PC opens that PC's games with real server boxart). Header becomes stacked and left-aligned (moon mark over two-tone MOONLIGHT/ULTIMATE wordmark + tagline) with the duplicate gear/add header buttons hidden in portrait (bottom nav owns those actions; Help stays top-right); the active HOME bottom-nav item gains a cyan pill background (`ultimate_nav_pill`); the GAMES section label turns white. Landscape layout unchanged.
- **Bottom-nav insets (ultimate.9):** with targetSdk 36 the app is edge-to-edge, so the ultimate.5/8 bottom navigation rendered underneath the system navigation bar (gesture pill / 3-button bar) and its labels were covered. `PcView` and `AppView` now pad `ultimateBottomNav` by `WindowInsets.getSystemWindowInsets().bottom` via `applyBottomNavInsets()`, lifting the bar above the system buttons. No XML layout change was needed (the bar is already parent-bottom aligned with a 1dp divider).
- **Settings refresh (ultimate.10):** adds device-aware Maximum quality, Balanced (720p60), and Fast/battery saver (720p30) presets; manual resolution/FPS/bitrate changes mark Custom. HDR is disabled when video format is forced to H.264, performance overlay moved into Basic/Streaming, OSC reset depends on OSC being enabled, and stretch-video now warns about aspect-ratio distortion. Portuguese (Portugal) labels/descriptions are supplied for the new controls. Existing preference keys and stream transport values are preserved.

- **Connection & controller tools (ultimate.11):** a Settings entry opens a local diagnostic screen. Network check reports Android's active transport and OS internet-validation status (does not claim PC reachability or measure ping); controller check lists attached physical gamepads and displays button presses/releases plus active joystick axes. No new permissions or network probes are used.

- **Preset/HDR follow-up (ultimate.12):** Maximum quality now chooses a real display mode resolution/FPS pair, with a safe 720p60 fallback; tests cover mode ordering, tie-breaking, malformed and empty candidates. Forcing H.264 disables HDR, clears a stale persisted HDR flag and explains the restriction. The controller test screen refreshes the attached-device list on live add/remove/change events and unregisters the listener while paused.

- **Virtual gamepad visual refresh (ultimate.13, approved mockup `docs/mockups/virtual-gamepad-neon-ultimate.png`):** landscape touch controls adopt translucent navy surfaces, cyan outlines and active-state feedback, distinct ABXY accents, and layered analog-stick rings. Existing touch-event/input mapping, move/resize editor and opacity setting are retained; visual changes only.

- **Gamepad visual correction (ultimate.14):** after the user's device screenshot showed ABXY idle rings all cyan and the legacy polygonal D-pad still present, ABXY rings/fills now use their individual green/red/blue/amber accents at rest as well as pressed; D-pad rendering is a compact cross with four directional chevrons. Touch mapping and hit areas are untouched; opacity continues to scale visual alpha.

- **Virtual gamepad neon pass (ultimate.15, PRs #12–#13):** virtual gamepad visual refresh closer to the neon mockup — ABXY keep colored borders at rest with a dark inner veil, shoulder/trigger buttons render as rounded pills with bottom glow, D-pad chevrons scale with opacity, analog sticks use a cached radial glow with left-stick directional guides, and the idle stick knob border respects the opacity setting.

- **Luar Play UX suite & branding (ultimate.16, PRs #14–#16):**
  - Renamed Android `app_label`, in-app header/wordmark (`LUAR PLAY`), and in-stream overlay header to **Luar Play** while keeping `applicationId` (`com.vigiamap.moonlightultimate`) and GPLv3/upstream attribution intact.
  - Settings (`StreamSettings`): dark Ultimate header with back button, styled dark list, dynamic summaries for `ListPreference`/`SeekBarPreference`, in-place preset/video-format updates without scroll jumps, and a new *Updates & Help* section with in-app GitHub Releases updates (`UltimateUpdateChecker`, `UltimateUpdateHelper`, `UpdateApkProvider` with `REQUEST_INSTALL_PACKAGES`, HTTPS host allowlist, redirect validation, streaming SHA-256 verification, progress dialog, and unit tests).
  - Launcher (`PcView`, `AppView`): unified portrait and landscape home (PCs + Games grid without duplicated side buttons), direct game launch on tap, automatic app-list fetch when online without cache, PC selector for 2+ paired PCs, real-time game search in `AppView` (`stateHidden` for TV/D-pad), and direct **WAKE PC** button on offline PC cards with a saved MAC address.
  - Virtual gamepad Quick HUD (`VirtualController`, `Game`): gear button opens a Quick Menu (hide/show controls, keyboard toggle, `ESC`/`ALT+TAB`/`Windows` shortcuts, FPS/latency overlay toggle, move/resize, live opacity slider, reset layout, disconnect) plus auto-hide when a physical Bluetooth/USB gamepad is connected (`checkbox_auto_hide_osc`).
  - Diagnostics & network (`UltimateToolsActivity`, `Game`): dark header with back button, vibration test, real TCP reachability/ms check for saved PCs (port `47989`), and automatic mobile data saver (8 Mbps cap on cellular-only links via `checkbox_mobile_data_saver`).
  - Translations: added missing PT-BR strings and new EN/PT/PT-BR strings across all new controls.

Not yet ported from desktop: the bandwidth telemetry QML properties (the Android client already has its own in-stream performance overlay and now includes `UltimateUpdateChecker` for Android GitHub Releases).

## Building an installable APK (sideload)

CI: `.github/workflows/build-android.yml` in this repository builds `:app:assembleNonRootDebug` on `ubuntu-latest` (JDK 25, as upstream) and uploads the debug-signed APK as an artifact. Debug APKs install directly on any Android 5.0+ phone/TV (note the `.debug` applicationId suffix, so it coexists with release/flavor installs).

Locally (requires JDK 17+, Android SDK platform 37 + NDK `30.0.16248370`):

```bash
cd android
./gradlew :app:assembleNonRootDebug
# APK: app/build/outputs/apk/nonRoot/debug/app-nonRoot-debug.apk
```

## Signing test builds (stable key, in-place updates)

Android refuses to update an installed app whose signature differs, and
per-run CI debug keys change every build — that is why pre-v7 test APKs
could not be updated in place ("couldn't install"). Test builds are
therefore signed with a **stable Ultimate test key** held only in GitHub
Actions secrets (never committed):

| Secret | Value |
|---|---|
| `ULTIMATE_KEYSTORE_BASE64` | base64 of the PKCS12 keystore |
| `ULTIMATE_STORE_PASSWORD` | keystore password |
| `ULTIMATE_KEY_PASSWORD` | key password (may equal store password) |
| `ULTIMATE_KEY_ALIAS` | key alias (e.g. `ultimate`) |

`app/build.gradle` applies this signing config to debug builds only when
the `ULTIMATE_KEYSTORE` project property is passed (the workflows decode
the secret when present and run `apksigner verify`). Without the secrets,
builds fall back to default per-machine debug signing.

One-time transition: uninstall any pre-v7 build once (pairings are lost and
must be redone), then every future test build updates in place — as long as
the secrets/keystore survive. **Back up the keystore file**: losing it means
another uninstall transition for everyone. This test key only signs sideload
builds; a Play Store upload key is a separate, better-guarded key.

Release/Play: requires your own upload keystore (see `bundleNonRootRelease`); never reuse the official Moonlight applicationId or signing key.

## CI validation (2026-12-21)

[Run 50756691133](https://github.com/VIGIAMap/moonlight-ultimate/actions/runs/50756691133) — ✅ success (1m43s): `assembleNonRootDebug` built and the `MoonlightUltimate-Android-nonRoot-debug` artifact (13.3 MB zip containing the debug-signed APK) was uploaded. The desktop workflows in this repository were unaffected and re-validated green on the same HEAD.

Still untested: installing/running the APK on a real device or emulator (UI, pairing, streaming) — do that before distributing beyond sideload testing.

## Publishing a test release (APK on GitHub)

Releases are published from GitHub's side: create a prerelease with a
tag like `android-12.2-ultimate.10` targeting the desired commit. The
`release:published`/`prereleased` trigger in
`.github/workflows/release-android.yml` (checked out from the tagged
tree) then builds the APK in CI and attaches it to the release as
`Luar-Play.apk` (filename omits version by design) — permanent and
publicly downloadable, unlike CI artifacts. First such release:
[`android-12.2-ultimate.1`](https://github.com/VIGIAMap/moonlight-ultimate/releases/tag/android-12.2-ultimate.1)
(workflow run 50761099286).

## Syncing with upstream / extracting to a standalone fork

The Ultimate delta is one small commit on top of the vendored tree, so it can be cherry-picked onto a fresh upstream clone. To extract this into its own repository later: copy `android/` to a new repo, `git init`, restore submodule handling from `.gitmodules`, and re-apply that branding commit. Re-vendoring a future upstream: clone upstream recursively, strip nested `.git` dirs, replace the tree, re-apply the branding commit.
