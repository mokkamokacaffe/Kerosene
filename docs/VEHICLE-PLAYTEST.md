# Vehicle and railway playtest

> **Historical playtest notes.** For the current layout see [Vehicle controls](VEHICLE-CONTROLS.md). In this development branch, **Vehicle → Diagnostics → Railway Research** contains Formation Planner, Train Composition, Track Alerts, Saved Trains and Metro Door Y. Standard spawns are under **Spawner → Train Spawner**. Older paths and experimental labels below describe the builds used for those tests.

Use a separate story-mode profile and keep a copy of your saves. These pages are part of Kerosene. They use the existing host menu and leave the addon API unchanged.

## Install the test build

1. Exit the game. Back up your existing `mods/Kerosene.asi` and the whole `mods/Kerosene/` folder outside the loader's search path. This protects your settings, saved vehicles and outfits.
2. Move the standalone `VehicleSeats.asi`, `VehicleWindows.asi` and `VehicleDoors.asi` out of the active mods folder. Also set aside any other test copy of Kerosene or a standalone trailer test plugin. Leave your loader in place.
3. Install the test ZIP's `mods/Kerosene.asi` and matching `mods/Kerosene/` folder together. The ZIP does not include ViceHook or a game executable. Use a working ViceHook setup compatible with Kerosene 0.13.1-alpha. The SDK and these tests target game build 1794606036 (1.0.2.1).
4. Launch and check `ViceHook.log` for **Vehicle tools integrated**. You should see one Kerosene host and none of the three old vehicle addons. Open Kerosene with the menu key in the log (normally F4 on LARP, F7 otherwise). **Settings > Experimental Options** enables controls marked EXP.
5. To roll back, exit the game, set aside the test plugin and its folder, then restore your original files.

The round seven local package is a Windows x64 MSVC build from build.bat. Its ZIP updates just the plugin and English menu in an existing installation. Leave other files in place for this update and its matching two-file rollback. The simulator exercises menu navigation and game-call arguments. Verify the actual animations, doors and physics in game.

## First five minutes

Start parked in a four-door car with an NPC driver. **Vehicle > Diagnostics** holds the manual log markers. Wait two seconds between window commands so each delayed sample reaches the log.

| Page under Vehicle | Try | Watch for |
| --- | --- | --- |
| Seats > Targeting | Use Free Aim, then Nearest. Aim from another vehicle. | A dot and pink frame identify a loaded target. Check near misses beside the roof and repeat behind a wall. The wall must block targeting. Close, Medium and Far cap the distance at 100, 500 and 3,000 m. Exact Distance Bands excludes the nearer ranges. |
| Seats | Choose Get in Passenger Seat, wait five seconds, then switch to a back seat. | The driver should remain in place. In the front passenger seat with an NPC driving, close the menu. Tap D-pad left to signal. Tap Y to exit, then reboard and hold Y for 0.6 s to request takeover. Check for a delayed seat correction. Log a seat marker before and after an unexpected move. Some exterior holds reject passengers and the game can still move a rider. |
| Exterior passenger positions | On a stationary Contender with the wheel empty, take Seat 2, wait ten seconds, then use **Log Seat Marker**. Select Seat 6, log immediately and again at 10 and 30 seconds without pressing Y. | Note the visible position at each marker. Compare the raw seat, verified occupant, hold and correction count. Two failed corrections should return to a free previous passenger seat when possible. Tap Y to verify a deliberate exit stays an exit. |
| Seats > Switch Seat | Select the occupied driver entry. Repeat on a parked two-seat aircraft. | The NPC should take a spare seat. A full cockpit requires a second selection to exchange seats. Only the positions the game reports are offered. |
| Seats > Kick Passengers Out | Stop and land, then choose one NPC. Select Kick All Passengers twice within five seconds to confirm a group. | The driver, player, bodyguards and mission passengers stay aboard. |
| Windows | Press left to lower Front Right and right to raise it. Repeat for Rear Left, then use both All commands. Raise a window with the game's controls and try lowering it again. | Window slots 0, 1, 2 and 3 address front left, front right, rear left and rear right. The log should show SENT_UP and SENT_DOWN even when intact reads zero. Check movement visually. Each pane displays the last request and returns to Unknown in a new vehicle. |
| Doors | Set one door to Force Open, then Force Closed. Try Auto and Release All. | The brackets show measured position. All Doors leaves hood and cargo alone. A model may expose only some panels, including on aircraft. |
| Doors > Door Groups | While parked, try Front Doors, Rear Passenger Doors and Rear Cargo Doors separately. In Assign Door Groups assign a verified van panel to Equipment Doors. Check each group again. | Only assigned, intact panels should move. Use Release All before driving. Use Trailer Doors to check that the tow vehicle stays unchanged. |
| Doors > Lock All Doors | From the driver seat, lock then unlock. Check outside NPC entry and exit the vehicle while locked. | Compare measured lock state with visible behavior. Leaving the driver seat releases a lock Kerosene applied. Special lock states should be left alone. |
| Headlights | At night select Off, Low Beam, High Beam and Automatic. Change vehicles while a manual mode is set. | The star shows the request. Check the actual beam visually and confirm the previous vehicle returns to automatic control. |
| Engine | Use Shut Engine Off, Start Engine and Fix Engine Only on a damaged vehicle. | The last request is shown. Engine health should recover without restoring bodywork, windows, tires or fuel. |

## Trailer Management

Drive a vehicle with a trailer already hitched. Check the trailer model and try one compatible part, a door and **Repair Trailer**. Confirm the cab stays unchanged. For an experimental hitch, park with the trailer directly behind and aligned with the tow vehicle. The menu checks for a free hitch and an unoccupied trailer.

**Cargo** offers compatible fitted parts where available. Supported beds can also carry visual hay bales, rubble or sandbags. **Empty Bed** removes only props placed by this tool. These are visual loads with no simulated material weight. Save Trailer Configuration stores one preset per trailer model.

With a trailer attached, use **Diagnostics > Log Trailer Information** before and after tapping D-pad right. Check the indicator and hitch visually. While parked, hold right for 0.6 s and repeat the marker.

## Trains & Railway

1. Aim at a stopped metro, then repeat on a slowly moving one. Choose **Passenger Management > Board Train** or **Sit on Available Bench**. Use **Diagnostics > Log Seat Marker** while seated and again after standing. A metro bench uses a carriage-owned activity rather than a numbered passenger seat. A refused interaction can still require manual boarding.
2. Try **Driver Controls > Take Driver Seat** from a bench. On foot with the menu closed, face the locomotive and press Y within 20 m. Repeat facing away and beyond 20 m. A moving NPC driver must have a confirmed spare seat, otherwise the transfer should be refused. On a one-seat cab, first check the adjacent platform visually. **Rail Driver Exit** defaults to Left 3 m. Check for a saved override. Left or Right allows a stopped driver's relocation by three metres on that side. A train with a spare seat uses it first.
3. Open **Carriage Management > Choose Carriage**. Your current car is first. Choose two different coaches in turn and use **Diagnostics > Log Train Composition** after each selection. Check the selected and occupied flags. Use **Board Selected Carriage** separately and check Next and Previous follow the physical order. **Apply Parts To** defaults to Selected. Door scope is independent. All Compatible Carriages skips the lead and Entire Train includes it. Test one listed paint or wheel part and wait for the readback before changing another. A missing part or rejected write can leave that carriage unchanged.
4. With the train stopped, choose **Carriage Management > Doors** or **Vehicle > Doors > Carriage Doors**. Check that **Apply Changes To** starts on **Entire Train**. Both routes share this setting. Choose **Side > All**, then **Open Doors** and **Close Doors**. Compare Selected with Entire Train. Use **Release Door Control** before observing a normal platform stop. In **Vehicle > Diagnostics > Rail Door Panels**, use **Learn Open as Left** or **Learn Open as Right** only when the platform side alone is fully open, looking toward the lead. Repeat separately for the other side. Matching models share assignments for this ride. Individual Test Slot controls are in Diagnostics. Log Door States and check the same Side on a reversed car. Release Door Control before moving.
5. Use a low **Target Speed** and **Apply Speed** on clear track. Close the menu and try RT to accelerate and LT to brake. Reopen it, start cruise from rest and use **Diagnostics > Log Railway Motion** after five seconds. Test **Emergency Stop**. It cancels cruise and records ten seconds of speed readings. Reverse Direction requires a full stop.
6. To try station service, stop the lead car at a platform with the coaches attached. Use **Diagnostics > Log Seat Marker** and **Log Train Composition** before saving. Under **Formation Planner > Track Points**, choose Station, set Platform Side and use Mark Current Track. Repeat at a second station on the same route. Markers match position, height, heading and lead model. Keep your first run slow.
7. Under **Railway Automation**, start with Automatic Doors off. Watch Service Status and check that the train stops, waits and departs. Then try calibrated doors. Only the car at the station marker gets automatic opening requests. A reported open panel on a linked carriage holds automatic departure. If held, turn off automation, inspect and close the doors, then restart. This does not provide other-train detection, signals or route dispatch.
8. As a passenger, enable **Exit at Next Station**. On a metro bench the action stands you up at the next recorded stop. Walk onto the platform yourself.

### Placement limit

9. Under **Track Alerts**, stop on a crossing or turnout to mark it for this drive. Move away and return along the same track. Check for a single approach warning. The log records cab passage and when all observed car centres pass a 25 m margin. A formation change cancels the alert. Alerts do not move barriers, operate switches, reroute traffic or establish that the track is clear.

10. In Driver Controls, compare Auto, Off, Low Beam and High Beam on the cab and the trailing car. Check the actual red lamps separately. Try Interior Lighting > Whole Train with Auto, Off and On, then use **Log Train Composition**. Verify visually on the second car.
11. Max Speed defaults to Restricted. With cruise off and the train stationary, verify that Unrestricted permits a target above 100 mph. Return to Restricted and verify the target returns to 100 or below before moving. Unrestricted removes the trigger cap. The numeric selector stops at 999 mph. Avoid high-speed runs during door and boarding checks.

## Spawner > Train Spawner

Use a temporary single-player session with Experimental Options on and Spawn Inside off. Place trains on foot about 6 m to one side of a clear, straight track, facing across it. Allow a single request to finish. Stay out if the train is incomplete, tilted, unstable or on an occupied track. Note the message and time and keep the log before restarting without saving.

1. **Spawn Metro** once. Expect four cars. Check **Manage Spawned Trains** and use **Vehicle > Diagnostics > Log Spawned Train**. If only two are detected, wait ten seconds, log again and report both counts. Do not board a partial train.
2. If all four are linked and aligned, take the cab, drive a short distance, stop fully and log again. Before leaving the cab, try the [metro door checks](#metro-door-checks). Close the menu, tap Y briefly and leave the controls alone for five seconds. Check whether you stand inside the first car. A normal exterior exit can mean the game did not confirm a clear floor. Use **Vehicle > Trains & Railway > Carriage Management > Doors** and **Open Doors** with Side set to All. Close the menu, stand inside the stopped metro and face an open doorway. Look for **Hold Y to exit** on that opening. Hold for 0.6 seconds, keeping the same door in view. Check the landing and note the time. Repeat on the opposite side when there is a clear platform. A bench interaction away from the opening should still work.
3. With everyone outside, test one removal from 5–10 m with people on the platform. Test another from beyond 65 m with the entire stopped train still loaded and empty. Choose the same numbered metro in **Manage Spawned Trains**, then **Despawn Selected Train**. Confirm all four disappear. Capture the precise warning if it refuses.
4. With a second empty stretch available, create a new metro and leave it in place. On a separate free railway use **Spawn Passenger Train**. Check the AML and three coaches. Confirm the two numbered entries, select the first by ID and remove only that empty train. The other must stay. Repeat the Y test in the AML and check the first coach.
5. On a long straight railway with 210 m visibly clear both ways try **Spawn Freight Train**. Expect ten connected vehicles including the locomotive and two tankers at the tail. Check both ends before driving. Freight retains normal Y exit.

The star marks the selected train. Recheck it before each removal. Save times for RAIL CREATE, RAIL SELECT, RAIL EXIT and RAIL DESPAWN. In-session numbers are local to the current plugin run.

[Research and limits](RAIL-NATIVE.md). Use **Formation Planner** for the existing track points and custom drafts. Split Draft Here and Rejoin Draft Tail affect only the draft. Coupling Diagnostics records handle order and spacing on a live train.

For failures, keep the few lines around the relevant `SEAT`, `WIN`, `vehicle-doors`, `trailer` or `RAIL` marker in `ViceHook.log`. Include the model, chosen carriage and whether you were moving. A screenshot helps when the game accepts a command without a visible change.

## Metro door checks

On a fresh AML passenger train, stay in the stopped cab. Leave the automatic labels alone. With **Entire Train** selected, cruise and automatic driving off, triggers released and the menu closed, tap D-pad Left, then Right, then Left, then Right. Let each motion finish. Expect left only, both, right only and closed on all three coaches. Use **Log Door States** for each observation. The locomotive has its own layout. Try a long press and a menu navigation step to verify neither issues a rail door request.

For the locomotive comparison stand on foot on the platform beside a stopped AML cab door. Use **Vehicle > Diagnostics > Log Cab Doorway**. Enter that cab within three minutes without moving the train. Use **Entire Train** and **Side > All**, close the doors and repeat the marker. Open the doors, wait for motion to stop and repeat the marker again. This compares exactly the same line from the platform at two heights. Release door control after closing all doors.

Stay aboard a stopped metro. Use **Vehicle > Trains & Railway > Carriage Management** and choose the lead. Under **Vehicle > Diagnostics** use **Log Train Composition** and **Log Door States**. Treat Left and Right as the driver's sides facing forward.

- With **Apply Changes To** set to **Selected**, use **Doors > Side > All > Close Doors** and wait for movement to stop. Choose **Left > Open Doors** and log the settled door states. Count the visible leaves. Close Left and repeat on Right. Do not calibrate before testing the defaults.
- Repeat under **Entire Train**. Check cars 2 and 4 from the same perspective as car 1. If a car does nothing, select that car, log its composition and door states before changing the doors. Choosing a diagnostic car leaves the door scope unchanged. Check that one **Log Door States** capture lists all cars.
- For the exit comparison, close all panels and **Release Door Control**. Tap Y from the stopped cab. Once standing, face an end doorway with a clear platform beyond it. Try the game's usual hold Y action with the menu closed. Note the time, whether a prompt appeared and which leaves moved. On a separate pass try the Kerosene prompt at an already open middle doorway. Stand centred in front of the door and look straight across the car when pressing Y. Wait at least four seconds before the next sample. The log samples readable panels, local movement and passage for about three seconds after an eligible press. A missing or unavailable reading cannot establish the position of a physical leaf.

## Round 12 gameplay tests

Use Larp first, with Experimental Options on. Use a disposable session. Close the menu and release the triggers before pressing Y. Face the doorway from the aisle, stand still and wait for the prompt. Use a single one-second hold, release, then wait four seconds before your next input. Note the time, prompt and visible leaves at each test. The input and doorway measurements are automatic.

1. **Native comparison.** In an NPC metro, face a closed end door from inside. Try the game's Y OPEN once, if shown. Stay aboard for four seconds. A closed NPC door should have no Kerosene open prompt. Record whether one or both leaves move. If no NPC metro is nearby, continue on your own metro.
2. **Middle doors.** Spawn a metro via **Main Menu → Spawner → Train Spawner**. Stop at a clear platform and switch off cruise and automatic driving. Close All and **Release Door Control** under **Vehicle → Doors → Carriage Doors**. Tap Y to leave the cab for the aisle. At the platform-side middle doorway, use **Hold Y to open**. Both panels of that one doorway should move. Check that adjacent doors stay closed and the same hold leaves you inside.
3. **End doors.** Still on foot, face the closed platform-side rear doorway of the first car. Aim straight across the seam, then use **Hold Y to open**. Stay inside and wait four seconds for the profile. Count the moving leaves and check for **Hold Y to exit**. Repeat at the front doorway if possible. Keep Y released after opening so the sample can finish.
4. **Cab return and exit.** Stand in the centre of the first car's front aisle facing the windscreen. Tap Y on **Tap Y to enter cab**. As driver, set **Vehicle → Trains & Railway → Driver Controls → Rail Driver Exit** to the clear platform side. Tap Y back to the aisle. Face forward until the two-line cue appears. Confirm its side, then hold Y. You should land outside on that side or receive a blocked-landing message and stay inside. Never expect an automatic switch to the opposite side.

Keep the current ViceHook log for comparison. No individual panel calibration or continuous logging is necessary.

## Round 11 metro playtest

Use one host for the whole run. Larp gives the closest comparison with round 10. Leave Experimental Options on. Take note of the time and which side you face. Keep the menu closed during Y and D-pad inputs. Make one press per observation and let four seconds pass before another input.

1. **Moving NPC metro.** From inside the carriage, face a closed end doorway straight on. When the game shows **Y OPEN**, hold Y once, then release. Remain inside. Note whether both leaves moved. If the native prompt never appears, record that and continue.
2. **Same NPC doorway at a station.** Once stopped, compare the native **Y OPEN** on a closed door with Kerosene’s **Hold Y to exit** on an open passage. Note which appeared first and how many leaves moved. There is no need to use the custom exit while collecting the comparison.
3. **Spawned metro.** Use **Main Menu → Spawner → Train Spawner → Spawn Metro**. Stop beside a platform. Keep car 1 selected, **Entire Train** scope, automatic driving and cruise off. As driver, release the triggers. Tap the platform-side D-pad direction once. Wait four seconds, count the open leaves at the first, middle and last doorways and use **Vehicle → Diagnostics → Log Door States**. Tap the same direction again to close. Wait four seconds. Use **Vehicle → Doors → Carriage Doors → Release Door Control**. Tap Y to stand in the aisle and face the closed front side doorway. Hold Y once even if the game shows no prompt. Wait four seconds. Note any movement or prompt. Stay inside.
4. **Back to the cab.** Stand in the middle of the first car’s front aisle, near where the cab exit left you. Look forward at the windscreen. Wait for **Tap Y to drive**. Look sideways to check it goes away, face forward again and tap Y briefly. Check that you return to the empty driver seat. If no cue appears, note the time and use **Vehicle → Diagnostics → Log Train Composition** and **Log Door States**. Use the normal seat menu if needed.

Keep the most recent ViceHook log until it has been checked. No continuous logging or individual panel survey is required.

## Round 13 gameplay tests

Use one uninterrupted Larp session, Experimental on, clean mode off. Use the leading car for both metros. Left and right refer to facing the driving cab. Keep all other panels closed during calibration. Stand about half a step inside the car, facing straight outward at the seam. Hold Y once until it responds, then release and stay still inside for five seconds. Do not open menus during that time.

1. On a regular NPC metro, use the game's Y Open prompt at the closed rear-left passenger door. Observe both leaves from inside. Repeat at the front-left passenger door when the other doors are still. Use the side doors, away from the cab's own entry prompt.
2. In the same session spawn a metro. Stop, disable cruise and automatic driving, close All, release door control and tap Y to reach the aisle. Repeat the rear-left hold using Kerosene's Hold Y to open prompt. The second half may follow the first after a pause. Check the adjacent and opposite sides stayed closed.
3. Close All and release control again. Repeat at the front-left passenger door. Note each result separately. If the first trial was inconclusive, keep the session open and provide approximate times for log comparison.
4. Tap Y at the cab, then use D-pad Left twice to open and close the left side from a stop. Check that learned doors on matching carriages and the middle pair move, with the right side unchanged. Reversed cars may need a separate right-side observation. If the right-side pair is still unknown repeat the same native and spawned test there before expecting both halves.

Record vehicle, side, end, prompt, whether one or two leaves moved, any other doorway affected and approximate times. The relevant markers are RAIL PARTNER, RAIL PROFILE, RAIL OPEN and RAIL DPAD. There is no need to assign diagnostic slots, upload logs or walk through a moving doorway.

## Round 14 gameplay tests

Use Larp first. Enable Experimental Options, with menus closed during each hold. Work from inside the first carriage, facing the left side as viewed toward the driving cab. Aim straight across the car at the seam, half a step back. Hold Y once for about one second even if the game shows no prompt. Release and remain in place for five seconds. Note the time, whether the game's Y OPEN symbol appeared, arm motion, panel count and any adjacent movement.

1. **Spawned rear left.** Spawn a fresh metro on a clear line. Keep it stopped with automatic driving and cruise off. Confirm Carriage Doors → Metro Door Y is Native, the selected car is the lead and the scope is Entire Train. Leave the doors untouched. Tap Y to enter the aisle, then test the closed rear-left passenger door.
2. **Spawned front left.** Repeat on the same car's front-left passenger door. Face sideways, away from the forward cab interaction. Stay inside. If the previous door is still open, note that too.
3. **Native service control.** On an NPC metro, repeat at a closed left end door from inside. Note whether it was stopped or moving. You can use the cab hold on a stopped spawned metro to reach a clear platform. Do not walk out of a moving car.
4. **D-pad comparison.** In the spawned lead cab, stop, close All and wait for the doors to shut. With the lead selected, tap D-pad Left once to open. Wait two seconds. Tap Y to return to the aisle within 30 seconds and stand still for three seconds without another press. Check how many panels opened at each end and whether the middle and opposite side behaved correctly.

If a native prompt is absent, finish the comparison before changing modes. For the former manual fallback, select Vehicle → Doors → Carriage Doors → Metro Door Y → Assisted and use a new hold. This setting resets to Native on reload. No slot assignment or continuous logging is required.

## Round 15 · Assisted doors on spawned metros

1. Spawn a metro, stop beside a clear platform and tap Y to leave the driver's seat for the aisle. Keep Experimental Options enabled. Metro Door Y starts at Assisted.
2. Face a closed passenger doorway and hold Y at **Hold Y to open**. Release the button and wait for a clear opening. Hold Y again at **Hold Y to exit** to step onto the platform. If the driver already opened a door, use the exit prompt directly. A blocked landing cancels the exit.
3. NPC passengers and service metros keep the game's own door interaction. To opt out on a spawned metro, choose **Vehicle → Doors → Carriage Doors → Metro Door Y → Native**. Reload or reset restores Assisted.

Front and rear openings may still be narrow. This change restores the previous interaction and keeps the cab and driver D-pad behaviour intact.
