# Vehicle Windows 0.1.0

A standalone story-mode addon for testing individual panes with Kerosene API 1.1 or later.

Build with this folder’s `build.bat` in Visual Studio 2022 x64. With the game closed, put only **VehicleWindows.asi** beside **Kerosene.asi** in the mods folder. Open **Addons → Vehicle Windows** while seated. Press **Left** to lower or **Right** to raise. The selector returns to **Ready** so either direction works again immediately. All Windows applies to slots 0–3. Exit the game and remove the addon to uninstall.

Each input sends a single request per eligible slot. It leaves persistence and manual controls to the game. **[No glass]** means the intact check returned false and the command will skip that slot. The SDK labels the roll commands inferred. Slot names follow the door layout provisionally and need vehicle tests. No glass is removed, repaired or replaced.

## Validate in free roam

1. Choose an intact, stationary four-door sedan. Start with all panes visibly up. Select **Log Window Marker** and note the WIN number.
2. Use the game's own window control to lower the driver window. As soon as it stops, log another marker. Repeat after raising it. Note the actual window position beside each number.
3. In the addon tap Left once on Front Left. Wait two seconds before doing anything else. Record which pane moved, its direction and whether it stayed there. Tap Right, wait two seconds and repeat for all four rows.
4. Try All Windows in both directions. Then lower one pane manually, close the menu and reopen it. Confirm the addon did not change it. If a window is already broken, check whether the addon skips it.
5. Share just the vehicle model, observations and matching redacted **vehicle-windows** lines from **ViceHook.log**. REQUEST records the direction before sending, AFTER samples about 1.5 seconds later if still in the same vehicle, and OBSERVE marks a manual check. The next action supersedes any pending sample. Slot -1 denotes a group or snapshot. Intact values are 1 for intact, 0 for absent or damaged and -1 for unavailable. They do not measure opening height.

## Simulator

From the repository root on Linux with Bash, g++ and Python 3, run

```sh
bash examples/vehicle-windows/test.sh /path/to/vicehook/data/natives-1794606036.json
```

This checks menu input, one-shot dispatch, markers, missing natives, exiting and slot bounds with simulated game responses.
