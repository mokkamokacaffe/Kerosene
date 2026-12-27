# Director Mode mission selection

This experimental branch adds mission selection to Kerosene 0.15.6-alpha for story mode on game build 1.0.2.1. Use **ViceHook 0.38.1** for testing, with only one copy of Kerosene loaded.

Use a disposable profile and keep an independent copy of saves you care about. Save your progress in the game before picking a mission. Check that ViceHook found the save folder your runner is using, especially with a custom data directory. ViceHook copies files already written to disk. A replay can still change progress.

## Pick a mission to film

1. Start in free roam as your usual character. Turn off freecam and Wear Their Look. Leave **Pause Mission Timers** off so timed steps can advance. Wait for saving to finish.
2. Open **Creator & Freecam → Director Mode → Story Missions**. **Mission → Mission Picker** opens the same list.
3. Browse by chapter, pick a random entry, or use **Find Mission** to search across chapters by title or ID. For example, search for `gear` and compare the numbered variants. The first row on the confirmation page shows the game ID. Global Search All omits the mission titles to avoid spoilers.
4. Choose **Yes, Start It** to request a backup. Use **Back** or **Stop** during copying to abandon the pick. ViceHook can still finish the backup.
5. Confirm the replay in the game's **Progress → Missions** page. If the page doesn't open automatically, open it within 90 seconds. The game controls availability and may decline the selection.

**Recent Picks** keeps up to eight distinct requests sent during this session. Each row shows the backup ID in the description. Selecting a row repeats the confirmation and backup steps. A request can appear here even if you declined it in the game.

**Cancel Mission Pick**, **Turn Everything Off** and **Reset Kerosene** forget a pending selection. Once the game has the request, use its own cancel option. Resume gameplay before starting another pick. The picker never queues or cancels a restore.

## Save boundaries

- Requires ViceHook 0.32.0 or later with the save APIs and a working free-roam autosave check. The picker leaves the normal save system running. It never writes game files directly, suppresses saves, changes story progress flags, or forces completion.
- The request waits up to 30 seconds for ViceHook. It checks the selected save folder, the reported result, and the list of ordinary backups for a nonempty copy with a story slot. For an unchanged save it can reuse the existing copy. A queued restore, missing story slot or ambiguous response stops the request.
- ViceHook shares one result across callers. It provides no per-request receipt. Avoid concurrent backup operations. Listing a backup cannot prove its contents will load or that a particular runner supports restoration. The game or another mod can still save between the copy and the replay.
- For recovery, review **ViceMenu → Mods → Save backups**. The menu shows times to the minute. To distinguish copies made in the same minute, match the ID from Recent Picks or `ViceHook.log` to a folder under `%LOCALAPPDATA%\ViceHook\save-backups`. Check the source folder in `backup.json`. Restoring affects **all slots in that save folder** on the next launch. Later saves are also affected. Copies can expire as ViceHook rotates backups. Read [ViceHook's recovery and runner limits](https://github.com/0x000NULL/vicehook/blob/v0.38.1/docs/wiki/files-and-logs.md#copies-of-your-saves) before choosing a restore.

## Implementation and provenance

This branch extends maqrashi's [mission events](https://github.com/ACDevkit/Kerosene/pull/528) and [Mission Picker](https://github.com/ACDevkit/Kerosene/pull/535). The shared picker uses their game UI handoff and catalog. The 145 chapter, title and ID entries come from the MIT-licensed [Menyoo DX12 4.3.1 release](https://github.com/joeplenty/menyoo-dx12/releases/tag/v4.3.1), in `config/names.json` under `missions`. The original notice is in [THIRD-PARTY.txt](../release/THIRD-PARTY.txt).

VIper Mission Selector was a reference for the pre-replay backup workflow. This implementation uses Kerosene's C++ menu, ViceHook save APIs and Kerosene's JSON parser. It incorporates no source code or mission data from VIper Mission Selector.

## Before submitting upstream

Build with Visual Studio using `build.bat` or the supported clang-cl build. The simulator substitutes the event receiver and in-memory save records. Real dispatch requires the Windows MSVC-compatible build. Test with a disposable profile on each target runner.

- Decline the first replay at the game's prompt. Match the ID in Recent Picks to the backup on disk. Check the save folder, story slots and player data. Repeat with an unchanged save.
- Try Turn Everything Off and Reset Kerosene during the backup and while waiting for Progress. Check that the menu stays responsive over a pause and the game receives no late replay request.
- Try an unavailable mission, a repeated title, an already open Progress page, cancellation, and reopening the menu during a pause. Confirm that only the chosen variant reaches the replay prompt.
- Verify a failed backup, pending restore, character change, or timeout prevents dispatch. Test hot reload during a pending selection.
- Verify an actual replay starts and exits. Separately check next-launch restoration on a disposable profile, including inventory, cash, story progress and unrelated slots.
