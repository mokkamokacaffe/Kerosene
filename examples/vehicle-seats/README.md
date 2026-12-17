# Vehicle Seats

Standalone Kerosene addon prototype for [#234](https://github.com/ACDevkit/Kerosene/issues/234). It uses the existing public addon API and ViceHook SDK. It can be tested without replacing Kerosene.

## Try it in story mode

1. Build the addon using this directory’s `build.bat` on Windows with Visual Studio 2022 or newer, Desktop development with C++ and the Windows SDK.
2. With the game closed, place **VehicleSeats.asi** in the [mods directory](../../docs/ADDONS.md#install-an-addon) beside **Kerosene.asi** and **ViceHook.dll**. Keep one copy. Start the game and open **Addons → Vehicle Seats**.
3. On foot, aim at a vehicle or an occupant through a window. Use **Get in Driver Seat** to take the wheel. If an NPC is driving, the addon tries the first free passenger seat for them. If the car is full or the move fails, it tries to make that driver exit. You enter only after the driver seat is free. This can interrupt the NPC’s current task.
4. Use **Get in Passenger Seat** to board without disturbing anyone. If all passenger seats are full or reserved, you stay on foot even if the driver seat is empty.
5. While seated, open **Switch Seat**. **Next Available Seat** skips unavailable seats and wraps around. Select a numbered row to move directly. **[You]** marks your seat. Grey **[Occupied]** rows include reserved seats.
6. To remove the addon, exit the game and remove only **VehicleSeats.asi**.

## Targeting and limits

The white dot marks screen center while you’re on foot on the Vehicle Seats page. The addon API exposes page drawing but does not identify the highlighted row. The dot disappears inside Switch Seat, when seated, when the menu closes and in Clean Mode. It is an aiming guide, not a lock indicator.

The addon uses the current free-aim hit, falling back to a camera ray on a miss. Both require a loaded vehicle within three miles (4,828.032 m) of the player. Actual targeting distance depends on game streaming and collision. A miss never selects the closest car. If the camera direction cannot be resolved, try aiming directly at the vehicle.

The driver is seat 1 (script index -1). Passenger labels use a conventional four-seat car layout. Other vehicles can map the indexes differently. Higher seats are numbered. The menu checks the live maximum passenger count plus the driver and rejects counts outside 1–64 total seats. If your addon page limit is lower than the number of rows, raise **Max Items Per Page** in Addon Settings or cycle through the available seats.

Driver takeover only targets the original NPC. If the seat stays occupied or a different driver takes it, the attempt stops. No occupant is deleted. The addon waits up to one second to confirm the player’s move and never repeats it automatically. Check **ViceHook.log** for `vehicle-seats` messages.

## Simulator

On Linux with g++, Bash, Python 3 and the ViceHook native database, run from the repository root:

```sh
bash examples/vehicle-seats/test.sh /path/to/vicehook/data/natives-1794606036.json
```

This compiles the actual addon into the simulator, exercises the host menu and checks the aiming dot, distance limits, driver handoff, passenger selection, capacity, occupancy changes, wrapping, missing natives, refused moves and delayed confirmation. The two menu key configurations simulate input only. Physical seat mapping and camera targeting still require a game test.
