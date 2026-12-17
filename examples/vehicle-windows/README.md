# Vehicle Windows 0.2.0

A standalone story-mode addon for Kerosene API 1.1 or later.

Build with this folder’s `build.bat` in Visual Studio 2022 x64. With the game closed, replace the previous **VehicleWindows.asi** beside **Kerosene.asi** in the mods folder. Keep one copy. Open **Addons → Vehicle Windows** while seated. Press **Left** to lower or **Right** to raise. The selector returns to **Ready** after each command. Exit the game and remove the addon to uninstall.

| Window | Slot on the tested four-door vehicle |
| --- | ---: |
| Front Left | 0 |
| Front Right | 1 |
| Rear Left | 2 |
| Rear Right | 3 |

**All Windows** requests the same direction once for each of these four slots. The game handles persistence and manual controls. Vehicle layouts vary. A missing, broken or fixed pane may ignore the request. The addon never repairs, replaces or removes glass.

In 0.1.0 a false `IS_VEHICLE_WINDOW_INTACT` reading blocked both commands. [VISE's 1.0.2.1 reference](https://github.com/letilav0/VISE/blob/c7dbaae95db574380e746c29ef195404c1e40a88/docs/re-deep/vehicle-physics-controls-1.0.2.1.md#L139-L145) reports that the check includes rolled state as well as glass and collision data. The addon now records that signal only for diagnostics. It no longer labels a pane as missing. The SDK labels the roll commands inferred, so confirm movement visually.

## Validate in free roam

1. Start with an intact, stationary four-door sedan and all panes visibly up. Select **Log Window Marker** and note the WIN number.
2. Lower **Front Left** in the addon. Wait two seconds, then raise it in the addon. Wait two more seconds. Mark any difference between the request and what you see.
3. Use the game's own controls to lower and raise the driver window. Mark each position after movement stops. Try lowering and raising it again using the addon.
4. Test **Front Right** and **Rear Left** independently. Confirm the correct pane moves both ways. Repeat with **Rear Right**, then use **All Windows** down and up. Allow at least two seconds between commands.
5. Share just the model, observed positions and matching redacted **vehicle-windows** lines from **ViceHook.log**. Keep `REQUEST_UP` or `REQUEST_DOWN`, `SENT_UP` or `SENT_DOWN`, `AFTER` and any `OBSERVE` entries. `SENT` counts calls issued. It cannot confirm movement.

A command and its follow-up use the same WIN number and slot. A manual marker gets its own number without canceling the pending sample. The latest command supersedes any earlier sample. The addon samples after about 1.5 seconds if you are still in the same vehicle. Slot -1 means all four panes or a manual snapshot. The intact readings are raw booleans (1 or 0), or -1 when unavailable. They cannot measure opening height.

## Simulator

From the repository root on Linux with Bash, g++ and Python 3, run

```sh
bash examples/vehicle-windows/test.sh /path/to/vicehook/data/natives-1794606036.json
```

The simulator checks menu input, slot mapping, both directions with stale zero readings, one-shot dispatch, marker numbering, missing natives, vehicle changes and exit handling. It uses simulated game responses.
