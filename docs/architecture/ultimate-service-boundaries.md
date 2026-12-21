# Moonlight Ultimate — Architecture Decision Record

- Status: Proposed baseline
- Scope: Windows-first Ultimate architecture, preserving upstream Moonlight compatibility
- Decision date: 2026-12-21
- Related branch: `ultimate/audit-and-baseline`

## Context

Moonlight is not a blank application. The current Qt application already contains distinct subsystems:
- Qt/QML owns the desktop interface and user-facing navigation.
- `Session` coordinates a streaming session and connects the UI/application lifecycle to Limelight callbacks.
- `IVideoDecoder` abstracts decoder implementations; FFmpeg and platform-specific implementations remain in the streaming layer.
- SDL is used for windowing/input and parts of the audio/video lifecycle.
- `StreamingPreferences` owns streaming configuration.

The build definition in `app/app.pro` compiles these components into one application. This is an intentional in-process architecture with platform-specific compilation and linking.

The VODKA launcher is a useful reference for explicit boundaries between UI, orchestration, and native platform integration. It is not evidence that Moonlight should be rewritten in Rust or moved to Tauri.

## Decision

Keep Qt/QML and C++ as the primary application architecture for the first Ultimate releases. Introduce clearer internal service boundaries without adding a second runtime or process.

### Target boundaries

1. **Presentation — Qt/QML**
   - Views, navigation, settings, accessibility, keyboard/gamepad focus, and presentation of state.
   - QML must not read decoder internals or own streaming-thread synchronization.
   - QML consumes typed Qt properties, signals, and immutable snapshots.

2. **Application services — C++/Qt**
   - Own host discovery/pairing orchestration, preferences, diagnostics, update coordination, and application-level state.
   - Expose narrow QObject interfaces to QML.
   - Keep service lifetimes explicit and independent of view lifetimes.

3. **Streaming core — existing C++ stack**
   - Limelight, Session, decoder selection, FFmpeg, SDL, audio, input, renderers, and pacing remain in their current native stack.
   - Do not move hot-path frame processing, input delivery, audio callbacks, or decoder operations across IPC.
   - Avoid broad refactors while establishing service contracts.

4. **Platform integration — isolated native adapters**
   - Windows-specific functionality belongs behind platform-specific C++ interfaces and implementation files.
   - Keep platform headers and APIs out of QML-facing contracts where possible.
   - Preserve existing build guards and non-Windows compilation paths.

5. **Telemetry — snapshot boundary**
   - Streaming threads own collection; the UI receives snapshots, never references to mutable `VIDEO_STATS`.
   - A snapshot must carry an explicit availability/state indicator. Unsupported metrics must not be represented as measured zero.
   - The provider must define synchronization at the point of collection. A mutex around decoder lifetime alone is not sufficient to make every field in `VIDEO_STATS` race-free.
   - Start with a modest UI refresh cadence (target 4 Hz); do not poll at frame rate.
   - The first implementation should expose only metrics whose collection and synchronization are proven. Existing bandwidth accessors are a precedent, not a licence to expose the entire statistics struct.

## Current code observations

- `app/app.pro` compiles `main.cpp`, `streaming/session.cpp`, `streaming/bandwidth.cpp`, GUI models, and the optional FFmpeg decoder in the same application target.
- `Session` is a QObject and currently exposes launch warnings and video bandwidth properties to QML.
- `Session::averageVideoBitrateMbps()`, `peakVideoBitrateMbps()`, and `videoBandwidthStatsAvailable()` take `m_DecoderLock` while querying the decoder.
- `IVideoDecoder::getBandwidthStats()` is an optional interface with a default unavailable result.
- `VIDEO_STATS` contains counters and timing fields updated by more than one streaming thread. The pacer also updates a drop counter. Exposing this structure directly would create a data-race risk unless all writers and readers share a complete synchronization strategy.
- The current UI has a PC dashboard and a performance overlay. A separate live-stream dashboard must not assume the PC browsing view remains visible while streaming.

## Rust / separate-process gate

Do not add Rust in this phase.

Reconsider a Rust module only when all of the following are true:
- A concrete service has a stable, narrow contract and does not need to touch the streaming hot path.
- There is a demonstrated Windows capability, safety, maintainability, or testability advantage over a small C++/Qt implementation.
- The module can be tested independently and has a clear ownership and failure model.
- The integration cost, packaging, diagnostics, and update burden are justified by measured benefit.

Use a separate process only when isolation or independent lifecycle is a real requirement. Do not introduce IPC merely to imitate VODKA.

## Implementation sequence

1. **Inventory and boundaries** — map existing QObject exposure, object lifetimes, thread ownership, and Windows-specific code. No runtime behavior changes.
2. **Telemetry contract** — define a value-type snapshot and explicit availability/state semantics. Prove synchronization before adding fields.
3. **Provider integration** — add a provider at the Session/application boundary and expose it to QML through Qt properties/signals.
4. **UI integration** — show only verified metrics and distinguish unavailable, starting, and active states.
5. **Windows adapters** — move only genuinely platform-specific operations behind interfaces, preserving behavior and build guards.
6. **Validation** — QML lint, Qt build, Windows x64 build, runtime launch, Sunshine session tests, and regression comparison against upstream Moonlight.

Each step should be a separate reviewable change with focused tests. Do not mark the feature complete based on a source-only review or isolated smoke harness.

## Non-goals

- Replacing Qt/QML with Tauri.
- Rewriting the streaming engine in Rust.
- Introducing a daemon or IPC service without a proven requirement.
- Exposing all FFmpeg statistics before thread-safety is established.
- Claiming Windows/Sunshine validation until those tests have actually run.

## Acceptance criteria

- The upstream streaming path remains functionally unchanged unless a focused change is required and tested.
- QML depends on typed application-facing contracts, not decoder implementation details.
- Every exposed metric has documented units, update semantics, availability behavior, and synchronization.
- Windows-specific code remains isolated and build-guarded.
- CI and real Sunshine validation are green before the PR is promoted from Draft.


## First telemetry implementation

The initial UI-facing contract is implemented on `Session`:
- `averageVideoBitrateMbps` — average incoming video bitrate in Mbps.
- `peakVideoBitrateMbps` — peak incoming video bitrate in Mbps, according to the existing `BandwidthTracker` window semantics.
- `videoBandwidthStatsAvailable` — whether the active decoder currently exposes bandwidth telemetry.
- `videoBandwidthStatsChanged` — notification emitted when any of the three cached values changes.

The Session refreshes this snapshot at 4 Hz. The getter methods return cached values only. A decoder lifetime lock protects the decoder pointer while querying it; the bandwidth tracker protects its own counters. No `VIDEO_STATS` fields are read by this provider.

This is deliberately a first, narrow provider boundary rather than a new generic telemetry framework. It can be expanded after the remaining metrics have proven synchronization and test coverage.
