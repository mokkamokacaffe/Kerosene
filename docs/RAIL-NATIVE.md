# Native rail playtest

> **Historical playtest notes.** For the current layout see [Vehicle controls](VEHICLE-CONTROLS.md). In this development branch, **Vehicle → Diagnostics → Railway Research** contains Formation Planner, Train Composition, Track Alerts, Saved Trains and Metro Door Y. Standard spawns are under **Spawner → Train Spawner**. Older paths and experimental labels below describe the builds used for those tests.

This Windows playtest targets story mode on Xbox build 1.0.2.1 (1794606036) through Larp and ViceHook. Keep Experimental Options on only for the experiment. Start on a disposable session with Spawn Inside off. The engine can refuse an experimental call or terminate the session. Do not rely on the mod to detect all traffic or to protect an active save.

## What is being tried

The [formation catalogue](https://six.mics.dev/vehicles/trains) lists two four-car metro configurations and a short conventional passenger service. Spawn Metro requests metrotrain2_config0, with metrotrain_config0 as a second **lookup** only if the first definition does not match. Both expect four metrotrain2 cars with alternating orientation. Spawn Passenger Train requests passenger_config0 and expects a train locomotive followed by three traincar2 coaches. Spawn Freight Train checks [Ambient_Freight_Config0](https://six.mics.dev/vehicles/trains#ambient_freight_config0) against the ten-car formation logged on 19 December at 00:18. The expected order is freight, four freightcar, three freightgrain and two tankercar. Each button submits at most one creation request.

The old generic model experiment returned an on-track flag even when the body later sank. That path has been removed from the menu. Generic vehicle spawning still rejects railway models.

## API evidence and open questions

- [RageTools](https://github.com/ragetools/vi-natives/blob/a8b349159fd28da7a86da203204b39dc5d92173c/natives/VEHICLE/_CreateTrainAsync.md) identifies the train configuration handler. [VISE for 1.0.2.1](https://github.com/letilav0/VISE/blob/1a6a9f2487507a63940264ef77bb9f781b0c0e61/docs/natives-verified-1.0.2.1.md#L203) reports the 48-byte parameter layout, including the 32-bit configuration, three position floats, heading and two flag bytes.
- [VI ScriptHook](https://github.com/vi-city/vi-scripthook/blob/839ac234e5a6d3a7531f669041eb324c3b740980/crates/vi-natives/src/generated/c.rs#L9806-L9830) describes six parameter cells, cancellation and a type index, returning a managed vehicle task. The names in these projects differ. They refer to the same native ID. The local task helper uses the current program's vehicle task type. It aborts if absent and does not borrow a different script program.
- [ViceHook's spawning guide](https://github.com/0x000NULL/vicehook/blob/5e65d6d19300c9e4151c9f4ccf8929c53dfda79a/docs/SPAWNING.md) documents task lifetime for generic creators. This build passes a value-initialized parameter block with the configuration, position and heading set, both flags clear and no cancellation requested. Public evidence does not establish the flag meanings or demonstrate this combination in Larp. Treat this as an experimental request.
- [Car lookup](https://github.com/ragetools/vi-natives/blob/a8b349159fd28da7a86da203204b39dc5d92173c/natives/VEHICLE/_GetBoxcarModelFromTrainConfig.md) is indexed from zero. Read the full 64-bit model key before comparing and streaming. [Pool capacity](https://github.com/ragetools/vi-natives/blob/a8b349159fd28da7a86da203204b39dc5d92173c/natives/VEHICLE/_HasSpaceForMissionTrain.md) is a separate check from physical clearance.

## Placement and validation

Aim across a straight, empty line from roughly six metres away. While Spawner > Train Spawner is open, the mod observes nearby multi-car trains. A recent matching metro or conventional observation close to the intended point supplies a position and heading. Otherwise the request uses a point six metres ahead, with the train crossing the player's facing direction. Only the engine can attach it to a track. This is not a map-wide rail search. Avoid stacked lines, curves, junctions and occupied stations. The player's nearby lists are bounded and cannot establish complete clearance.

The worker records the request, checks the returned lead and enumerates its actual chain. Ten consecutive samples must agree on four or ten unique handles, model order, track readings, near-zero speed, relative alignment, spacing and limited drift. A metro also needs alternating headings. The loaded hint is logged separately. A successful check still needs a visual wheel and motion test. Receipt tracking prevents deleting an ambient train or sending a second request while the first is unresolved. Late results are excluded from the normal single-vehicle cleanup path.

Each creation gets an ID for this session. The spawner reads carriage indices from the returned lead directly. A partial list keeps its observed prefix. Three matching, separated observations can complete it later, even after driving. Delayed recognition never teleports the player. The initial stability result remains historical. A moving train can show stoppedAligned=0. Use Vehicle > Diagnostics > Log Spawned Train to record the selected train.

Creation still requires a clear place on foot. Existing occupied trains can remain on another line. The engine checks available pool capacity. Selection controls logging and removal only. The removal worker rechecks the selected ID, lead, ordered car handles and models, speeds and riders. Stay outside on foot. Creation and removal have no fixed player distance cutoff. Creation rechecks aim and clearance after streaming. Removal requires the original formation to remain available. Distant standing riders may fall outside the game’s nearby list. Nearby people can stay. Seat, attachment, bench, carriage floor and aisle checks guard actual riders during both removal checks. The pedestrian and vehicle lists are local and bounded. Visually check both ends of long formations.

A stopped driver's short Y tap keeps the ordinary exit input. After release, a verified clear floor in the metro cab car or first linked AML coach can receive the standing player. A hold, movement, missing floor or occupied landing leaves the native exit alone. Round six recorded three successful metro aisle placements. The new hold-Y action targets a visible clear opening on a stopped metro with an open panel. It probes the passage at two heights, checks support and overhead clearance on the chosen side and rejects changed targets or unsafe landings. This is a Kerosene overlay and position change. It requires Experimental Options and a visible HUD. Round seven recorded a prompt and successful cab-to-aisle placement. Players reported exits with both leaves moving, but no overlay transfer was logged. The AML aisle still needs in-game verification.

## Metro door observations

For manual requests on metrotrain2 reporting 12 doors, the observed car-local defaults are Left 0, 1, 6, 8 and Right 2, 3, 9, 11. Carriage heading converts the operator side into the local side once. Explicit assignments take priority and conflicting shared labels remain unresolved. Station automation still requires deliberate calibration. Leave 4, 5, 7 and 10 alone unless a supported panel reading is available. Through round eight only the middle doorways opened both leaves under All. On the four-car metro the local masks flipped correctly for cars 2 and 4. The observed Y samples showed no readable panel movement.

Door controls default to Entire Train on a new ride. Both menu routes share this setting. A diagnostic selection leaves it alone and resets paint and wheel changes to the selected car. Log Door States now samples the entire consist in the same order as Choose Carriage. Logged sides are relative to the lead. Metro All requests also log each skipped slot and the reason.

On the AML passenger formation the locomotive and the three coaches responded to slots 0 and 2 under All. Round nine confirmed slot 0 on the left and slot 2 on the right of four-slot traincar2 coaches. These sides now default automatically for manual controls. A stopped cab driver with cruise and automatic driving off can tap D-pad Left or Right to toggle the corresponding side in the door scope. A mixed side closes first. The cab has a different model. A measured open panel alone does not establish a walkable doorway.

The request log records the requested local side and a hexadecimal mask of eligible slots. Bit n represents slot n. A full observed Left set is 143 and Right is A0C. These are requests. Check settled angles and physical motion separately. Log Door States distinguishes absent, damaged and invalid-angle readings. RAIL EXIT Y records whether the overlay took the press. The following RAIL EXIT panels readings record availability, partial movement and open panels on that same car. Only RAIL EXIT doorway with a residual records an overlay placement.

The generic panel availability call rejected IDs 4, 5, 7 and 10 on every metro car in the round nine log. The SDK forwards requests to game handlers. It does not enumerate missing door leaves. Do not infer the highest supported ID from the reported count alone. The locomotive reported two doors with IDs 0 and 2.

Round ten adds read-only RAIL PASSAGE observations. An aisle Y press pins a camera-facing line across a stopped metro doorway and samples the player and transport flags for about three seconds. An aimed value of zero means no line could be pinned. Log Cab Doorway pins the point beside a stationary AML locomotive and allows a repeat from the same cab within 180 seconds. It samples both the standing height and a second line 75 cm higher. Collision masks use the low three bits for shin height and the high three for shoulders. Each triplet reads centre, 21 cm behind and 21 cm ahead. A clear reading does not prove a player can walk through. Unknown means the query did not resolve. No samples issue door, movement or collision commands.

Formation Planner retains saved points and drafts independently. Live switching, splitting and rejoining remain outside this playtest. See [the gameplay checks](VEHICLE-PLAYTEST.md#spawner--train-spawner).

## Round 11 metro comparison

A fresh on-foot Y press inside a moving or stopped metro starts a bounded, read-only observation. The extra 40 cm at the sill is for measurement and for excluding crosshair boarding. The exit prompt still requires a stopped car, an open panel on the correct side and a clear passage. Landing checks run before placement.

- RAIL PASSAGE metro records local position, speed in metres per second and an aimed line when available. A speed of -1 means unavailable. The overlay flag records whether Kerosene took the press. Zero cannot establish that the native prompt appeared. RAIL PASSAGE Y distinguishes a release from interrupted input. A spawnId of zero means the formation could not be verified as a local spawn.
- RAIL EXIT panels records readable, partially open and fully open slot masks for about three seconds. RAIL EXIT moving gives intermediate angles. Changes can be correlated with player observations, even when the engine exposes a single slot for a visible pair.
- RAIL PAIR compares samples 40 cm either side of the centre at local Y +8.20, 0 or -8.20 m. These are estimates from the previous metro run. Both height triplets read centre, negative Y and positive Y. For a nearby side-facing Y press the observer takes an initial sample and repeats after 1.2 seconds. A manual request on a verified spawn checks the selected car after 1.6 seconds, one doorway at a time. Keep car 1 selected and stay there for the comparison. The probe describes collision. Neither visible animation nor walkability can be inferred from it alone.
- RAIL CAB records arming and requesting the seat on a short solo Y tap. Only an empty lead on the same verified, stationary metro qualifies. The player must be standing in the front aisle facing forward. Door prompts take priority. A long hold never commands the cab. Check the actual seat afterwards.

## Round 12 metro interaction

On the previous Larp build, an NPC metro's native Y interaction opened rear-right slot 3 while moving. A 1.556-second press in a stopped spawned metro registered on foot with no overlay takeover and no detected opening. Both started at the same closed rear-right reference mask. The exact cause remains undetermined. The SDK exposes vehicle door requests but does not establish which train service or interaction supplies the native Y prompt. Round 12 records per-car lock state and driver-seat occupancy at press time, with -1 for unavailable readings. It never changes locks or enables a station service.

**Opening from the aisle.** A fresh, solo Y hold lasting 0.60 seconds can request the facing doorway on a verified, fully stopped four-car player metro. The selected carriage in the menu has no effect. An NPC train, moving car, conflicting calibration, missing or damaged panel, cruise or automatic driving blocks the request. The original doorway, side, player, intent and spawn receipt must still match. The action releases manual corrections for that doorway only and asks the game to open its closed leaves once. A new press is required to exit after real clearance is measured.

| Local doorway | Left slots | Right slots |
|---|---|---|
| Front | 0 | 2 |
| Middle | 6 and 8 | 9 and 11 |
| Rear | 1 | 3 |

The end slots each report just one control. Dual motion there remains unverified. Do not infer leaf count from a fully open angle. The exit check can relocate its line up to 65 cm within the same end doorway if the original line is blocked. Every accepted line needs full shin and shoulder clearance, then a checked landing. Seated readings alone were all clear even with closed doors in round 11.

**Reading the log.** RAIL OPEN gives the requested group and sent masks. RAIL PROFILE compares six on-foot columns at absolute local Y of 7.20, 7.45, 7.70, 7.95, 8.20 and 8.45 m in bits 0–5. The carToClear mask requires a prior car hit, two resolved baseline heights and both heights clear later. Profiles are observations only. RAIL PAIR marks seated samples. RAIL EXIT records actual assisted placement. RAIL CAB distinguishes a tap to drive from a hold and reports whether placement succeeded.

**Cab doorway.** In the front aisle, point forward while the verified stopped lead is empty. Tap Y to enter the cab. Hold Y for assisted placement beside the car on the Rail Driver Exit side. Off disables assisted placement. The shortcut checks ground, overhead room, nearby vehicles and pedestrians. It will not evict a driver, switch sides or open a side door.

## Round 13 · Passenger metro end doors

The previous Larp test showed the same visible slot change (rear left, 1) in two different openings. From inside, native Y cleared five columns (00 → 3E) while the spawned hold cleared two (00 → 06). The native car was moving with a driver and the spawned car was stopped without one. The difference identifies the missing half of the opening. It cannot identify the control by itself.

The [presence query](https://github.com/ragetools/vi-natives/blob/a8b349159fd28da7a86da203204b39dc5d92173c/natives/VEHICLE/_DoesVehicleHaveDoor.md) checks a door key. [ScriptHook's lookup notes](https://github.com/vi-city/vi-scripthook/blob/839ac234e5a6d3a7531f669041eb324c3b740980/crates/vi-natives/src/generated/d.rs#L3942-L3955) describe lookup by key. A two-door locomotive exposed keys 0 and 2. The twelve-door metro exposed 0, 1, 2, 3, 6, 8, 9 and 11 in the original menu range. Keys 12–15 are experimental candidates. The generic twelve-slot array is unchanged. Each angle read requires presence, an undamaged panel and a plausible reading. This experiment makes no assumption about a built-in service or an undocumented station switch.

1. On an aimed end-door Y press, `RAIL PARTNER start` records the readable layout. `extras=0000` means no additional readable control in this range. No new command is available in that case.
2. A native press outside the local spawn registry can teach one candidate per car-local end and side. The primary and exactly one extra must be moving together, finish open and clear the inner and outer parts of the original obstruction. The low-key layout must be B4F. Movement elsewhere, conflicting associations, changed presence or ambiguous rays cannot validate a pair. No input is replayed on the native train.
3. An explicit hold on the same end of the same model on a verified stationary four-car local spawn still opens the original panel. Only after a narrow opening, unchanged independent candidate and matching layout does the control path issue one additional [open command](https://github.com/ragetools/vi-natives/blob/a8b349159fd28da7a86da203204b39dc5d92173c/natives/VEHICLE/SetVehicleDoorOpen.md). The observer itself makes no door calls. While testing, stay just inside for five seconds so the second width scan has time to finish.
4. `RAIL PARTNER result` with `verified=1` requires both leaves to finish open without adjacent movement and newly clear columns spanning both halves. Only then do future holds and stopped operator commands include the secondary automatically. Closing may also release a trial leaf on its original spawn. An interrupted measurement is inconclusive. A failed completed comparison disables the association. Reset or reload clears learned state. There is no symmetry inference for the opposite side or the other end.

The two known middle pairs, train coaches, cab shortcuts and assisted walk-through remain separate. A pass for rear left does not establish front left or either right side. Physical confirmation is required on each end before treating this as a full fix.

## Round 14 · Native passenger Y

The round 13 observations recorded a five-column opening with the game's Y interaction at each left end. The spawned rear-left hold cleared two columns. No key from 12 to 15 was readable on these metros. The character's arm movement came from player observation. A fresh press with no overlay on the spawned metro lasted only 0.469 seconds, and its outcome cannot settle what happens on a sustained native hold.

### Input routing

**Carriage Doors → Metro Door Y** starts in Native at load and reset. The seat code resolves the cab first. At passenger doors Native leaves Y with the game whether the door is closed, moving or open. A fresh, aimed press inside a stopped metro drops Kerosene's pending corrections on that doorway alone. At a passenger doorway beside a platform, the crosshair shortcut defers to the game within 3 m of the car centreline. Aim at the cab from the front or use Take Driver Seat for direct boarding. The forward-facing cab tap and hold work as before. So do road, trailer and train controls.

Native neither injects a button nor substitutes an overlay. The game decides whether to show Y OPEN and animate a character. The [station flag](https://github.com/ragetools/vi-natives/blob/main/natives/VEHICLE/_SetTrainStationDoorsEnabled.md) has uncertain semantics. The [nearby boardable train query](https://github.com/ragetools/vi-natives/blob/main/natives/VEHICLE/_IsPlayerNearBoardableMetroTrain.md) cannot grant service status. Registering a new HUD element would not establish a game interaction. No speculative task, station flags, service registration, driver replacement or lock manipulation was added. Custom gamepad shortcuts using Y retain their normal chord window.

**Assisted** is an explicit session-only fallback for the previous stopped metro interaction. After closing the menu, release Y before using either mode. Kerosene never retries a failed native press with an assisted one.

### Reading a comparison

1. RAIL INPUT reports the mode, overlay and final Y hide and replay masks on a fresh press. All three flags should be zero during the Native test with default controls. These flags do not prove a game prompt appeared.
2. RAIL ACTIVITY samples scenario status, task and type if available. A player observation is still required for the prompt and arm motion.
3. RAIL PROFILE compares closed and later openings in six columns across two heights. A sustained, aimed native hold on the spawned metro can yield a second result around four seconds after the press. The width describes the post-state. Compare the baseline and carToClear to distinguish motion from an existing gap. The observation cannot command a partner.
4. RAIL OPERATOR records the left or right end openings on the same stationary spawned lead after a D-pad request and a return to the aisle within 30 seconds. It samples from the aisle with the same columns, independent of seated RAIL PAIR traces. A newer operator request or passenger press supersedes pending comparison work. These are post-state snapshots. They do not count leaves or trigger passenger actions. The driver still requests only known controls.

## Round 15 · Spawned passenger doors

The round 14 native comparison passed Y through on the spawned rear-left door. The closed profile stayed at 00 through the delayed check after a 2.543-second hold. On the service train a shorter hold opened the corresponding door. The two cars differed in driver occupancy and motion.

Assisted now starts enabled for a verified spawned metro. The game retains passenger Y on service metros. The two actions track the spawned formation, carriage, side, doorway and action separately. Finishing the opening hold cannot also place the player outside. A new exit hold rechecks that the formation is intact and stationary, the passage is open and the landing is clear. Native remains a session option on spawned metros. The cab shortcut, operator commands and observation markers are unchanged.
