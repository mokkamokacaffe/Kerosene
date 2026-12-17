# Vehicle Seats

Standalone Kerosene addon prototype for [#234](https://github.com/ACDevkit/Kerosene/issues/234). It uses the existing public addon API and ViceHook SDK. It can be tested without replacing Kerosene.

## Try it in story mode

1. Build the addon using this directory’s `build.bat` on Windows with Visual Studio 2022 or newer, Desktop development with C++ and the Windows SDK.
2. With the game closed, place **VehicleSeats.asi** in the [mods directory](../../docs/ADDONS.md#install-an-addon) beside **Kerosene.asi** and **ViceHook.dll**. Keep one copy. Start the game and open **Addons → Vehicle Seats**.
3. On foot, center the crosshair on an existing vehicle with an empty driver’s seat. Select **Drive That Vehicle** while it is still in view. The addon checks the current free-aim target or casts a camera ray when there is no free-aim hit. A miss never selects the closest car.
4. While seated, open **Switch Seat**. **Next Available Seat** skips unavailable seats and wraps around. Select an individual row to move directly. **[You]** marks your seat. Grey **[Occupied]** rows include reserved seats.
5. To remove the addon, exit the game and remove only **VehicleSeats.asi**.

The driver is seat 1 (script index -1). Passenger labels use a conventional four-seat car layout. Other vehicles can map the indexes differently. Higher seats are numbered. The menu checks the live maximum passenger count plus the driver and rejects counts outside 1–64 total seats. If your addon page limit is lower than the number of rows, raise **Max Items Per Page** in Addon Settings or cycle through the available seats.

If the camera direction cannot be resolved, try aiming directly at the vehicle. The addon never ejects an occupant, spawns a replacement or repeats a refused move. It waits up to one second for the requested occupant and vehicle to match. Check **ViceHook.log** for `vehicle-seats` messages.

## Simulator

On Linux with g++, Bash, Python 3 and the ViceHook native database, run from the repository root:

```sh
bash examples/vehicle-seats/test.sh /path/to/vicehook/data/natives-1794606036.json
```

This compiles the actual addon into the simulator, exercises the host menu and checks targeting, capacity, occupancy changes, wrapping, missing natives, refused moves and delayed confirmation. The two menu key configurations simulate input only. Physical seat mapping and camera targeting still require a game test.
