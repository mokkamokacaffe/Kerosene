# Vehicle controls

## Place a single rail vehicle

Stand on foot facing a large, flat, open area. In **Spawner → Vehicle Spawner → Trailers & Trains**, use **Select** or **Right** on a rail model. **Free Placement** puts that one model across your view, about 6 m ahead. Leave space for both ends and keep clear of traffic, buildings and live tracks. The game can reject a placement.

**Spawn on Tracks** places just the selected model. Stand about 6 m from a straight track and face across it. Keep the model page open while a train passes, wait for the line to clear, then select the action. Kerosene also remembers where a complete train successfully spawned or was removed. Observations expire after five minutes. Metro and conventional track positions are kept separate.

Both choices create a parked display. The on-track option copies an observed position and heading and adjusts for the model's height when needed. Check the wheels visually, especially on bends or slopes. The car has no train controller or collision protection from approaching traffic. Stay clear of active traffic and remove the display promptly.

Both choices ignore **Spawn Inside** and preserve your existing vehicles. **Remove Placed Vehicle** on the same page removes the most recently placed example of that model when empty. A later road vehicle spawn with **Despawn Previous** enabled can remove empty displays too.

## Drive a complete train

Use the dedicated **Train Spawner** for a working locomotive or metro with its carriages.

1. Stand beside a clear line, about 6 m away, and face across the tracks.
2. Open **Main Menu → Spawner → Train Spawner**. Turn on **Spawn Inside** if you want the empty driver seat after the train settles.
3. Choose **Spawn Metro** on metro tracks or **Spawn Passenger Train** or **Spawn Freight Train** on railway tracks. Use a long, unobstructed straight for freight. Check 210 m in both directions.

The metro has four cars. The passenger locomotive pulls three coaches and the freight locomotive pulls nine wagons. Standard trains need no saved station or formation. Wait for the spawn to finish before trying another. The game can reject a placement.

To remove one of your trains, stop it, empty it, step off and choose it in **Manage Spawned Trains**. Confirm the selected number before using **Despawn Selected Train**.

## Drive and board

Open **Vehicle → Trains & Railway** for driver controls, carriage management, passenger management and railway automation. Passenger management and automation are experimental. Use **Railway Automation → Stations** to save stops.

- To board from outside, close the menu, face the locomotive within 20 m and tap Y. Use RT to accelerate and LT to brake.
- Bring the passenger or freight locomotive to a complete stop, release the triggers and tap Y. Once the driver seat is free, Kerosene looks for solid ground beside the cab. **Driver Controls → Rail Driver Exit** defaults to **Left 3 m**. Choose **Right 3 m** for the other side or **Off** for the game's normal exit. If the selected side is blocked, Kerosene leaves the normal exit in place. It never sends you into a passenger coach.
- On the metro, a stopped driver still steps into the aisle when there is room. Face the cab doorway to get back in or follow the assisted exit prompt.
- As the driver, stop and switch off cruise and automatic driving before operating the doors. With the menu closed, tap D-pad left or right to toggle that side.
- **Vehicle → Doors → Carriage Doors** starts on **Entire Train**. Set **Apply Doors To** to **Selected** to use **Choose Carriage** right there. Choose **All**, **Left** or **Right**. The same page is available under **Carriage Management → Doors**. **Apply Parts To** controls paint and wheels separately. **Repair Selected Carriage** always targets one car.
- In **Passenger Management**, use **Choose Carriage** to check the number and model before **Board Train**.
- Inside your stopped, spawned metro, face a passenger doorway and follow the assisted Y prompt. The game handles passenger doors on NPC services. The front and rear doorways can still open only partway on some cars.

## Road vehicles

Use **Vehicle → Doors** to control individual panels and **Vehicle → Headlights** to change the lighting mode. Use **Vehicle → Windows** for each pane or all four. The indicator shows the last request for the current car. **Vehicle → Engine** includes engine-only repair and a keep-running option. In the front passenger seat, tap Y to exit or hold it to take over from an NPC.

## Manage a trailer

Open **Cargo → Existing Cargo** while stopped. Without a hitch, choose a trailer within 50 m. Each attached object has a separate entry, even when several have the same model. Select an entry for its model, position and attachment type. A nested object is linked through another object.

Use **Rescan** after moving and stopping. **Cargo Report** lists nearby objects separately. The scanner checks loaded objects twice and probes the bed from above and both sides between checks. Hidden props may be missed, and attachments can include accessories. The list is a snapshot. Opening it leaves the load alone.

Park with a supported trailer hitched and open **Existing Cargo**. Select an item to mark it with a cyan cross. **Replace With** is available for recognized, directly attached cargo. Select a category or **All Compatible Objects**. Kerosene checks the new object's dimensions and attachment before requesting removal of the old object. If the game refuses removal, Kerosene tries to discard the replacement. Rescan to confirm the result. Replacing a natural prop removes it from the world. Emptying the bed won't restore it.

**Add Cargo** looks for an unoccupied area using measured object bounds. **Randomize Cargo Load** replaces the generated group and keeps individual additions. On the flatbed, small utility trailer and Quad Trailer, randomization checks available space first. Other supported models use a fixed layout. The scanner can miss props, and deck heights are approximate. The **Apply Load** sliders use manual offsets and can overlap existing objects.

**Empty Bed** clears generated objects and individual edits, leaving untouched game props alone. Saved configurations describe the manual load layout only. They do not preserve individual edits or automatically calculated positions.

Open **Cargo → Inspect Cargo** while stopped for a snapshot of the hitched trailer. For a parked trailer within 50 m, use **Inspect Nearby Trailer** and choose its model and distance. This leaves the hitch and load alone.

**Attached Objects** includes any accessories linked directly or through another object. **Nearby Objects** lists possible loads and can include scenery. An empty Cargo slot can coexist with visible objects. Compare two scans after moving the trailer a few metres and stopping again.

**Trace Prop Sets** watches game script activity for up to 90 seconds. Start it before approaching a loaded trailer, inspect the trailer, then select **Stop Prop Trace** or let it expire. Search **ViceHook.log** for `TRAILER CARGO` and `TRAILER PROPSET`. A quiet trace can mean the game created the load earlier. These tools never remove or replace the game's props.

Stop in the driver's seat with a free hitch. Open **Vehicle → Trailer Management → Select Trailer**. **Spawn Trailer** parks one road trailer behind you and leaves your tow vehicle in place. **Nearby Trailers** lets you pick a specific trailer by name and distance. Line up the hitch and select the trailer to attach it. Use **Rescan** if you moved.

**Attach Trailer** on the main management page still picks an aligned, available trailer behind the cab. The same page updates when you reverse into a hitch. **Detach Trailer** checks that both vehicles are stopped. Release the controls and keep the page open until the result appears. For 90 seconds, the scan also checks the last trailer you towed or spawned with this vehicle.

While towing with the menu closed, tap D-pad left or right to signal. Tap the same side again to cancel or the opposite side to switch. Hold D-pad left for the game's radio and vehicle options. Hold D-pad right when stopped to unhook the trailer.

**Unhookable Trailer [EXP]** protects the attached trailer against damage and punctures. A hard impact can still break the hitch. Stop with the same trailer lined up behind you within 12 seconds for one automatic reconnection attempt. Switch the option off to cancel. **Detach Trailer** and holding D-pad right both release the trailer intentionally and end protection.

**Repair Trailer**, **Doors** and **Cargo** are on the first page. Open **Design** for wheels, paint, body parts, plates and the saved configuration for this model. In **Wheels & Tires**, enable **Show Every Slot** to try **Wheel Size → Every Part in the Game**. Some parts may not fit. Use **Restore Original** while still attached to undo a change. Enable **Show Every Slot** again before loading a configuration with custom wheels.

Use **Fix Tires** for punctures. For missing rims or rubber, try **Recover Wheels [EXP]**. It checks fitted parts and compatible factory replacements. Even a successful slot check can leave the wheel missing. Inspect both sides visually.

**Save Trailer Configuration** saves one design per model. If you already have one, choose **Cancel** to keep it or **Replace Configuration** to overwrite it.

With the trailer stopped, **Design → Reset Trailer Configuration** reverts the parts you edited and clears Kerosene's visual cargo. It keeps your saved configuration. For a trailer made by the vehicle spawner, Kerosene remembers the original parts at spawn. For one you found, it uses the parts present at your first edit. These records last for the session. The game may reject some parts.

If you use [Drivetrain & Sound](DRIVETRAIN.md), leave **Range Button**, **Splitter Button** and **Range Mode Button** set to **Off** or bind them away from D-pad left and right. Otherwise a signal tap can also change the gearing.
