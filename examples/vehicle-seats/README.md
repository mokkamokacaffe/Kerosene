# Vehicle Seats 0.4.0

Standalone Kerosene story-mode addon for [#234](https://github.com/ACDevkit/Kerosene/issues/234). Requires addon API 1.1 or later. Build with this directory’s `build.bat` using Visual Studio 2022 x64, Desktop development with C++ and the Windows SDK.

With the game closed, put one copy of **VehicleSeats.asi** beside **Kerosene.asi** in the mods folder. Open **Addons → Vehicle Seats**. To uninstall, close the game and remove VehicleSeats.asi.

## Target on foot

**Range** now sets a maximum. Leave **Exact Bands** off to keep close targets eligible as you increase the range. Turn it on to reproduce the original distance bands.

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

1. **Get in Passenger Seat** requests the first free passenger slot. It sets the game's passenger protection before moving you. If the game still shuffles you to the wheel, the addon tries to return you to the chosen seat while it is free, up to twice. **Release Seat Hold** stops correction or cancels a pending driver handoff. Exiting the vehicle, changing players and Turn Everything Off also release the hold.
2. **Get in Driver Seat** requests that an NPC driver move to the first available passenger slot. It checks both that the wheel is free and that the same NPC is in the requested seat on two consecutive ticks. If the NPC is still driving after 1.5 seconds, it tries the next free seat. Full cars and failed transfers cancel entry. There is no forced exit for road vehicles. The game can still change what an NPC does after a successful move.
3. **Switch Seat** lists up to 64 seats. Seat 1 is the driver (script index -1). The first four labels assume a regular car. Other models can differ. Choose a numbered row or **Next Available Seat** to skip unavailable positions and wrap around.

The player and the relocating NPC use flag 51, `PCF_PreventAutoShuffleToDriversSeat`, as documented in [VISE's 1.0.2.1 flag table](https://github.com/letilav0/VISE/blob/c7dbaae95db574380e746c29ef195404c1e40a88/docs/re-deep/ped-flags-anims-tasks-1.0.2.1.md#L117). The addon reads the setting back and only clears flags it enabled. Other game builds need validation.

## Metro experiment

A carriage can report a driver slot and no passenger seats even while you are sitting on a bench. Board manually in that case. The addon checks vehicle occupancy, transport membership and the rail vehicle that owns an active scenario point, if available. A nearby train or a generic seated activity alone never establishes a ride. The addon does not create passenger slots.

**Rail Driver Exit** defaults to **Off**. On a stopped train with a single reported seat, select the clear platform side relative to the carriage, **Left 3 m** or **Right 3 m**. The addon cannot check platform clearance. On foot, aim at the cab and request driver entry. It asks the NPC to exit, then tries one lateral move only if the original NPC is still driving and the train remains stopped. The player stays outside if the seat remains occupied or reserved.

**Rail Stop** appears only for a confirmed rail driver. It requests zero train speed once and records speed before and after. Normal vehicle Stop, AI cruise speed, routes and Grip are unchanged. Getting into the cab does not establish manual control of a train.

## Capture a result

Select **Log Seat Marker** to save a numbered snapshot in `ViceHook.log`. The number after `SEAT #` identifies the event. The `seat=` field is the game's raw index. Share only relevant redacted addon lines and what you saw.

| Log entry | What to check |
| --- | --- |
| TARGET | Method, distance limits, source, candidate count and distance. A direct hit needs no list. A distance of -1 means no distance was determined. |
| HOLD | Expected menu seat, number of corrections and live flag 51 while the hold is active. |
| RESEAT / AFTER_HANDOFF | Destination and whether the same NPC was still there about two seconds later. |
| ACTIVITY / RAIL | Scenario, task, owner, attachment and carriage-relative position. Compare platform, seated, moving and standing markers. |
| MOTION | While driving a train, a marker starts a control trace. Rail Stop starts its own trace. Wait 10 seconds without another marker or command. |

## Simulator

On Linux with g++, Bash, Python 3 and a ViceHook native database, run from the repository root

```sh
bash examples/vehicle-seats/test.sh /path/to/vicehook/data/natives-1794606036.json
```

The focused suite exercises the addon host, real menu actions and simulated game responses. Actual targeting distance, passenger behavior, NPC retention and rail speed still need game validation.
