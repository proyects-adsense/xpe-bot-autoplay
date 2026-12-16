# XPE Bot Internal DLL

Independent Windows x64 DLL loaded inside the Adobe AIR/Brawlhalla process.

## Build

```powershell
cmake -S projects/internal_dll -B build-internal-dll -G "Visual Studio 17 2022" -A x64
cmake --build build-internal-dll --config Release
```

The target is `xpe_internal.dll`. It has no source dependency on
`projects/loader` or on any external process-memory target.

## UI

Press `INSERT` to show or hide the internal panel. The panel contains:

- Dashboard with process, entity, focus and actor telemetry.
- Playstyles & AI with Passive, Balanced, Aggressive and Custom profiles.
- Combat / Offstage policy controls for counter, dodge, recovery and edge guard.
- ESP / Visuals controls that remain diagnostic-only without a validated camera.
- Settings / Slots with Save, Load, Reset, hotkeys and offset diagnostics.

`F1` toggles automation intent, `F2` toggles visual diagnostics, `F3` forces a
CSV diagnostic sample, `END` is the panic switch and `F10` requests the clean
self-unload path.

## Safety boundary

The reader is read-only and keeps `Entity +0x4C8` → DisplayCache `Y +0x140`,
`X +0x148`, plus Vector probes `+0x38/+0x48`. A local/opponent pair must be
conclusive, the process/window must be safe and focused, and the decision
engine must authorize the path before input could be sent. The current attack
source is intentionally not promoted from an Entity byte, so decisions remain
`observe-only` and no autoplay input is emitted.

## Combat layer

The combat layer is split into `ComboEngine`, `MobilityEngine`,
`OffstageEngine`, `CounterEngine` and `CombatEngine`. The coordinator only
produces a telemetry candidate and a reason. A true-combo candidate requires a
confirmed `attack_id`, frame, opponent hitstun, valid positions and matching
entries in `attack_table.h`, `hitbox_table.h` and `frame_hitbox_table.h`.
Gravity Cancel additionally requires confirmed aerial state, frame and dodge
availability. Offstage decisions require validated stage/ledge geometry.

The internal panel and reader run on separate threads. Slots are stored in the
user's local application-data directory and never write game memory. Combat
candidates are currently observe-only; every module returns `inputReady = false`
until a separate runtime action source and explicit review arm are added.
