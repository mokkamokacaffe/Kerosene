# Vehicle Seats 0.3.0

Standalone Kerosene story-mode addon for [#234](https://github.com/ACDevkit/Kerosene/issues/234). Requires addon API 1.1 or later. Build with this directory’s `build.bat` using Visual Studio 2022 x64, Desktop development with C++ and the Windows SDK.

With the game closed, replace your previous **VehicleSeats.asi** in the mods folder beside Kerosene.asi. Keep one copy. Open **Addons → Vehicle Seats**. Remove the addon with the game closed to uninstall.

## Target on foot

- **Free Aim** uses the first free-aim hit or a camera ray if there was no hit. The center dot marks the sight line. Aim at the vehicle or a visible occupant. A wall or another object can block the ray.
- **Nearest** chooses the closest eligible vehicle returned by the game's nearby list in the selected band, including vehicles behind you. The white dot follows a projected target. A car visible at long distance can be absent from this short list.
- **Target** shows distance in miles. A translucent red rectangle with a 70% opacity border marks the vehicle’s approximate screen position. The overlay leaves paint and materials alone. It is hidden in Clean Mode. The addon API exposes page drawing but does not identify the selected row.
- Preview is sampled about every 150 ms. Activation checks again and rejects a changed target. If the frame or distance looks wrong, wait before pressing Enter.

| Range | Exact player-to-vehicle distance | Approximate miles |
| --- | --- | --- |
| Close | 0–100 m | 0–0.062 |
| Medium | Over 100 through 500 m | 0.062–0.311 |
| Far | Over 500 through 3,000 m | 0.311–1.864 |

These are separate bands. The ray starts at the gameplay camera and ends at the upper limit. Longer ranges cannot load distant objects or see through obstructions.

## Entry and switching

1. **Get in Driver Seat** tries to move an NPC driver to the first free passenger slot. If full or refused, the addon requests their exit. It waits for the driver seat to be free and cancels if a different driver takes it.
2. **Get in Passenger Seat** takes the first free passenger slot without displacing anyone. If the game moves you into the driver seat, the addon tries to return you to the chosen seat while it is free. After two corrections it stops to avoid an endless animation loop. **Release Seat Hold** stops correction or cancels a pending handoff. Exit, changing vehicles and Turn Everything Off also stop correction.
3. **Switch Seat** lists up to 64 seats. Seat 1 is the driver (script index -1). The first four labels assume a regular car. Other models can differ. Choose a numbered row or **Next Available Seat** to skip unavailable positions and wrap around. Only a successful game confirmation establishes where you ended up.

## Metro experiment

The addon checks for a rail carriage and a transport passenger when the normal vehicle query is empty. It tries the reported model seat count if the rail passenger count is missing. A bench can still be a scenario with no controllable vehicle seat. A nearby train by itself does not establish that the player is aboard.

**Rail Driver Exit** defaults to **Off**. With a stopped train, choose the clear platform side relative to the carriage, **Left 3 m** or **Right 3 m**. The addon cannot check platform clearance. On foot, aim at the cab and request driver entry. If normal handoff fails and the original NPC is still confirmed as the driver, it attempts one lateral move. If the driver seat stays occupied or reserved the player stays outside. Reaching the seat does not enable train controls or change AI routing.

**Log Seat Marker** records a numbered snapshot in ViceHook.log. Capture one on the platform facing the carriage, one after sitting normally, and another after trying the feature. Share only the redacted vehicle-seats lines and what happened on screen. A NEARBY_RAIL line is diagnostic only.

## Simulator

On Linux with g++, Bash, Python 3 and a ViceHook native database, run from the repository root

```sh
bash examples/vehicle-seats/test.sh /path/to/vicehook/data/natives-1794606036.json
```

The focused suite exercises the addon host, real menu actions and simulated game responses. Range, occupancy changes, passenger correction and rail behavior still need game validation.
