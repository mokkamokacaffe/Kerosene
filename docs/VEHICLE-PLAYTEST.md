# Vehicle and railway playtest

Use a separate story-mode profile and keep a copy of your saves. These pages are part of Kerosene. They use the existing host menu and leave the addon API unchanged.

## Install the test build

1. Exit the game. Back up your existing `mods/Kerosene.asi` and the whole `mods/Kerosene/` folder outside the loader's search path. This protects your settings, saved vehicles and outfits.
2. Move the standalone `VehicleSeats.asi`, `VehicleWindows.asi` and `VehicleDoors.asi` out of the active mods folder. Also set aside any other test copy of Kerosene or a standalone trailer test plugin. Leave your loader in place.
3. Install the test ZIP's `mods/Kerosene.asi` and matching `mods/Kerosene/` folder together. The ZIP does not include ViceHook or a game executable. Use a working ViceHook setup compatible with Kerosene 0.13.1-alpha. The SDK and these tests target game build 1794606036 (1.0.2.1).
4. Launch and check `ViceHook.log` for **Vehicle tools integrated**. You should see one Kerosene host and none of the three old vehicle addons. Open Kerosene with the menu key in the log (normally F4 on LARP, F7 otherwise). **Settings > Experimental Options** enables controls marked EXP.
5. To roll back, exit the game, set aside the test plugin and its folder, then restore your original files.

The packaged x64 plugin is a non-lab cross-build with Zig/Clang. Some unrelated features compiled only with MSVC, including First Person and Body Shape, can be unavailable. Use the repository's normal `build.bat` for a Windows build of the same source. The simulator exercises menu navigation and game-call arguments. Verify the actual animations, doors and physics in game.

## First five minutes

Start parked in a four-door car with an NPC driver. **Vehicle > Diagnostics** holds the manual log markers. Wait two seconds between window commands so each delayed sample reaches the log.

| Page under Vehicle | Try | Watch for |
| --- | --- | --- |
| Seats > Targeting | Use Free Aim, then Nearest. Aim from another vehicle. | A dot and red frame identify a loaded target. Close, Medium and Far cap the distance at 100, 500 and 3,000 m. Exact Distance Bands excludes the nearer ranges. |
| Seats | Choose Get in Passenger Seat, wait five seconds, then switch to a back seat. | The driver should remain in place. Log a seat marker before and after an unexpected move. Some exterior holds reject passengers and the game can still move a rider. |
| Seats > Switch Seat | Select the occupied driver entry. Repeat on a parked two-seat aircraft. | The NPC should take a spare seat. A full cockpit requires a second selection to exchange seats. Only the positions the game reports are offered. |
| Seats > Kick Passengers Out | Stop and land, then choose one NPC. Select Kick All Passengers twice within five seconds to confirm a group. | The driver, player, bodyguards and mission passengers stay aboard. |
| Windows | Press left to lower Front Right and right to raise it. Repeat for Rear Left, then use both All commands. Raise a window with the game's controls and try lowering it again. | Window slots 0, 1, 2 and 3 address front left, front right, rear left and rear right. The log should show SENT_UP and SENT_DOWN even when intact reads zero. Check movement visually. |
| Doors | Set one door to Force Open, then Force Closed. Try Auto and Release All. | The brackets show measured position. All Doors leaves hood and cargo alone. A model may expose only some panels, including on aircraft. |
| Engine | Use Shut Engine Off, Start Engine and Fix Engine Only on a damaged vehicle. | The last request is shown. Engine health should recover without restoring bodywork, windows, tires or fuel. |

## Trailer Management

Drive a vehicle with a trailer already hitched. Check the trailer model and try one compatible part, a door and **Repair Trailer**. Confirm the cab stays unchanged. For an experimental hitch, park with the trailer directly behind and aligned with the tow vehicle. The menu checks for a free hitch and an unoccupied trailer.

**Cargo** offers compatible fitted parts where available. Supported beds can also carry visual hay bales, rubble or sandbags. **Empty Bed** removes only props placed by this tool. These are visual loads with no simulated material weight. Save Trailer Configuration stores one preset per trailer model.

## Trains & Railway

1. Aim at a stopped metro and choose **Passenger Management > Board Train** or **Sit on Available Bench**. Use **Diagnostics > Log Seat Marker** while seated and again after standing. A metro bench uses a carriage-owned activity rather than a numbered passenger seat. A refused interaction can still require manual boarding.
2. Try **Driver Controls > Take Driver Seat** from a bench. On a one-seat cab, first check the adjacent platform visually. **Rail Driver Exit** is off by default. Left or Right allows a stopped driver's relocation by three metres on that side. A train with a spare seat uses it first.
3. Select **Carriage Management**. Your carriage is first. **Apply Changes To** defaults to Selected. All Compatible Carriages skips the lead and Entire Train includes it. Test one listed paint or wheel part and wait for the readback before changing another. A missing part or rejected write can leave that carriage unchanged.
4. With the train stopped, open **Carriage Management > Doors > Set Door Sides**. Choose a listed Test Slot and Toggle Test Panel. Face the front of that carriage, identify the panel and assign its side. Assign both halves of the same opening together. Repeat for each carriage on this ride. Verify Open and Close for Left, Right and All. Release Door Control before moving.
5. Use a low **Target Speed** and **Apply Speed** on clear track. Test **Emergency Stop**. It cancels cruise and records ten seconds of speed readings. Reverse Direction requires a full stop.
6. To try station service, stop the lead car at a platform. Under **Spawn Train > Track Points**, choose Station, set Platform Side and use Mark Current Track. Repeat at a second station on the same route. Markers match position, height, heading and lead model. Keep your first run slow.
7. Under **Railway Automation**, start with Automatic Doors off. Watch Service Status and check that the train stops, waits and departs. Then try calibrated doors. Only the car at the station marker gets automatic opening requests. A reported open panel on a linked carriage holds automatic departure. If held, turn off automation, inspect and close the doors, then restart. This does not provide other-train detection, signals or route dispatch.
8. As a passenger, enable **Exit at Next Station**. On a metro bench the action stands you up at the next recorded stop. Walk onto the platform yourself.

### Placement limit

**Spawn Train** records real track points and previews placement plans. **Train Composition** can copy reported cars, reorder a draft and save it to `trains_saved.ini`. These actions leave the existing train intact. Actual creation, coupling and removal are disabled. A safe track-aware call needs a verified train configuration, task token and full-length clearance check. The ordinary vehicle spawner refuses rail models to prevent loose cars appearing on roads.

For failures, keep the few lines around the relevant `SEAT`, `WIN`, `vehicle-doors`, `trailer` or `RAIL` marker in `ViceHook.log`. Include the model, chosen carriage and whether you were moving. A screenshot helps when the game accepts a command without a visible change.
