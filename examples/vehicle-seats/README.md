# Vehicle Seats 0.5.0

Standalone Kerosene story-mode addon for [#234](https://github.com/ACDevkit/Kerosene/issues/234). Requires addon API 1.1 or later. Build with this directory’s `build.bat` using Visual Studio 2022 x64, Desktop development with C++ and the Windows SDK.

With the game closed, put one copy of **VehicleSeats.asi** beside **Kerosene.asi** in the mods folder. Open **Addons → Vehicle Seats**. To uninstall, close the game and remove VehicleSeats.asi.

## Target another vehicle

Both entry actions work on foot or while riding. Aim at another vehicle, wait for the target frame to settle, then request a passenger or driver position. The current ride is excluded from both target modes. A driver transfer is cancelled if your starting vehicle changes. For the vehicle you already occupy use **Switch Seat**.

**Range** sets a maximum. Leave **Exact Bands** off to keep close targets eligible as you increase the range. Turn it on to reproduce the original distance bands.

| Range | Maximum | Maximum in miles | With Exact Bands on |
| --- | ---: | ---: | --- |
| Close | 100 m | 0.062 | 0–100 m |
| Medium | 500 m | 0.311 | Over 100 through 500 m |
| Far | 3,000 m | 1.864 | Over 500 through 3,000 m |

- **Free Aim** checks the free-aim hit, then uses the camera if there was no hit. The center dot marks the sight line. The camera checks successive segments only while the path is clear. After a clear miss, it can also find a loaded vehicle beyond 100 m under the dot if a second line-of-sight check succeeds. A wall or another hit stops the search.
- **Nearest** picks the closest eligible vehicle returned by the game's nearby lists, including vehicles behind you. Longer ranges also check lists from up to four nearby pedestrians. Neither mode can force vehicles to load. Distant scenery can be visible without a usable vehicle.
- **Target** shows distance from the player in miles. A projected red frame marks the approximate screen position without changing the vehicle. Clean Mode hides the overlay. The API exposes page drawing without identifying the selected row.
- The preview refreshes about every 150 ms. Entry checks the target again. If it changed, wait for the frame to settle and try again.

## Entry and switching

1. **Get in Passenger Seat** requests the first available passenger slot. Flag 51 is read back before moving. If the game clears a flag enabled by the addon during the ride, the addon can reapply it up to three times. **Release Seat Hold** stops correction or cancels a pending handoff.
2. **Get in Driver Seat** first tries to relocate an NPC to a spare passenger slot. It requires a free driver slot and two consecutive confirmations that the original NPC is in the new position. If the NPC is still driving after 1.5 seconds, the next free slot is tried. A full car approached from outside keeps its driver.
3. **Switch Seat** offers numbered positions and **Next Available Seat**. Select **Seat 1** explicitly to request control from an NPC, including a pilot or boat driver. Cycling visits free positions only. The first four conventional labels are approximate. Vehicle seat lookups on 1.0.2.1 support script indices -1 through 14. The log compares the live passenger count with the model's separate seat count, using its 64-bit model key. A larger model count alone cannot add seats to a live aircraft.
4. **Full swap** is experimental. If there is no spare position and you occupy a confirmed passenger slot, select **Seat 1** a second time within five seconds to exchange places. The addon briefly unseats the player, checks the vacancy, moves the NPC and requests the wheel in the same callback. It attempts to restore the original seats if a step fails. The game can refuse a move or delay it. Test on a stationary vehicle on the ground first. A failed swap can leave the player outside. Never use this to move another player.
5. **Unstable** marks positions that shuffled during playtesting, extend beyond the model count, or repeatedly failed on the current ride. Automatic assignments skip them. The addon declines a risky move with a different driver at the wheel. With the wheel free, explicit selection tries the game's separate seating task. After two failed corrections it tries the previous free passenger seat if available. An apparent seat can be an exterior hold, and stable attachment is not guaranteed.

The player and the relocating NPC use flag 51, `PCF_PreventAutoShuffleToDriversSeat`, as documented in [VISE's 1.0.2.1 flag table](https://github.com/letilav0/VISE/blob/c7dbaae95db574380e746c29ef195404c1e40a88/docs/re-deep/ped-flags-anims-tasks-1.0.2.1.md#L117). The addon reads the setting back and only clears flags it enabled. Other game builds need validation.

## Metro experiment

A metro bench is a scenario point owned by the carriage. The observed point type was `4AC78505`, listed as Vehicle Interior Bus Sit #2 in [Kerosene's animation list](../../src/animations_data.inc#L694). On a **stopped** one-slot train, **Get in Passenger Seat** looks for a free existing point of that type on the targeted carriage. It confirms the exact point, active interaction, correct owner and player attachment within four seconds. If lookup or confirmation fails, board manually and log a marker. The addon never creates a point or clears an occupant. A nearby carriage alone cannot establish a ride.

While seated, request a stopped cab through **Switch Seat → Seat 1**. Choosing an occupied one-slot cab also requires choosing a clear platform side. A conventional train with a free second seat can move a driver there without a platform exit.

**Rail Driver Exit** defaults to **Off**. On a stopped train with a single reported seat, select the clear platform side relative to the carriage, **Left 3 m** or **Right 3 m**. The addon cannot check platform clearance. From outside, aim at the cab and request driver entry. It asks the NPC to exit, then tries one lateral move only if the original NPC is still driving and the train remains stopped. The player stays outside if the seat remains occupied or reserved.

**Rail Stop** appears only for a confirmed rail driver. It requests zero train speed once and records speed before and after. Normal vehicle Stop, AI cruise speed, routes and Grip are unchanged. Getting into the cab does not establish manual control of a train.

## Capture a result

Select **Log Seat Marker** to save a numbered snapshot in `ViceHook.log`. The number after `SEAT #` identifies the event. The `seat=` field is the game's raw index. Share only relevant redacted addon lines and what you saw.

| Log entry | What to check |
| --- | --- |
| TARGET | Method, distance limits, source, candidate count and distance. A direct hit needs no list. A distance of -1 means no distance was determined. |
| HOLD | Expected menu seat, number of corrections and live flag 51 while the hold is active. |
| RESEAT / AFTER_HANDOFF | Destination and whether the same NPC was still there about two seconds later. |
| BENCH | Point selection, confirmation or timeout. A manual observation reports point type and whether the user is the player. |
| ACTIVITY / RAIL | Scenario, task, owner, attachment and carriage-relative position. Compare platform, seated, moving and standing markers. |
| MOTION | While driving a train, a marker starts a control trace. Rail Stop starts its own trace. Wait 10 seconds without another marker or command. |

## References

- [VISE on seat limits, passenger count and model key width](https://github.com/letilav0/VISE/blob/c7dbaae95db574380e746c29ef195404c1e40a88/docs/re-deep/vehicle-physics-controls-1.0.2.1.md#L146-L150)
- [VISE on the two-cell scenario handles for type and occupancy](https://github.com/letilav0/VISE/blob/16a8d19a091af3adb9a4890d055df29f83554feb/docs/ragetools-prs/phase1-critical-45.md#L92-L93)
- [LitaeHQ's Auteur scenario search and use examples](https://github.com/LitaeHQ/auteur/blob/fe26dbe6f44a9850ce7259fbdf6eda8d55d69c99/addon/src/engine/scripts_anim_scene.cpp#L1863-L1921) informed the call arguments. The carriage checks and choice of bench type come from the playtest.

## Simulator

On Linux with g++, Bash, Python 3 and a ViceHook native database, run from the repository root

```sh
bash examples/vehicle-seats/test.sh /path/to/vicehook/data/natives-1794606036.json
```

The focused suite exercises the addon host, real menu actions and simulated game responses. Actual targeting distance, passenger behavior, NPC retention and rail speed still need game validation.
