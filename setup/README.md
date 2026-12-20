# Kerosene Setup for Windows

[Download the installer](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.exe) · [Try the interactive preview](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.html) · [Release notes and SHA-256 checksums](https://github.com/mokkamokacaffe/Kerosene/releases/tag/setup-v0.1.0)

This community preview installs [Kerosene v0.14.0-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha) and ViceHook for offline story mode. It includes both official Windows packages, so a fresh install works offline. The Windows executable is unsigned. It runs as the current user and needs Windows x64 with .NET Framework 4.8.

To try the flow first, download the HTML file and open it in your browser. **Scenarios** lets you try a fresh install, addons, maintenance, a running game, a loader conflict or an interrupted install. The HTML uses fictional folders and plugins. Reset clears the simulation.

![The interactive Kerosene Setup preview with its three installation modes](preview.png)

## Install

1. Close your game and emulator. Keep a separate backup if you have a custom menu build. This installer contains the upstream release, so replacing a custom `Kerosene.asi` can remove its extra features.
2. Run `Kerosene-Setup.exe`, choose **Install Kerosene** and read the licences.
3. Choose one or more emulator locations. Check the destination paths, especially if you have multiple copies. If a location is missing, choose **Browse** or paste a path to the emulator and press Enter. **Search again** rechecks folders you added and keeps valid selections. The retail content folder alone cannot identify the mod loader.
4. Optionally select addons and update preferences. Open **Review** to inspect the file list. Confirm any replacements, then choose **Install**.
5. Launch the game as usual. The completion page lists the default menu key for each location. For LARP and VODKA it is **F4** or **RB + D-pad Left** on an Xbox controller.

Setup checks common emulator folders, saved Kerosene locations and supported launcher settings. It recognises LARP and its common variants, VODKA, VODKA-RDNA, Nerr, MiniXS, SHADDER, bandaid, Darner and the shared VIctory family. Detection depends on the folder layout. For Nerr, disable its own local DLL/ASI loader if it would load the same plugins twice. Darner needs mods enabled, so Setup includes the change to `darner-settings.txt` in the review. The [upstream install guides](../release) describe special cases.

## Add local addons

Use **Install addons only** to keep the current menu, settings, ViceHook and loaders unchanged. To include addons with Kerosene, use the same picker on the **Addons & updates** page.

Extract each trusted download into its own folder. Drop the folders onto the page, browse to them, or use this layout and click **Find nearby**. Folder and plugin names below are examples.

```text
Kerosene-Setup.exe
Addons/
  First/
    First.asi
    First/
      settings.ini
  Second/
    mods/
      Second.asi
      Kerosene/
        addons/
          second/
            values.ini
```

Only approve plugins you trust. They can run native code with your Windows permissions when the game loads. Setup checks file structure and shows the plugin hashes. It cannot establish whether a plugin is trustworthy. It never launches a plugin or an addon installer.

- One x64 ASI per folder, with optional companion DLLs and supported data. For a standalone ASI, use **Add files**. Choose the folder if it also needs data.
- Up to 16 packages, 64 files and 64 MiB per package, 256 MiB combined. Duplicate destinations, reserved names, links, unsupported layouts and installer scripts are rejected.
- Existing addon data stays in place. Setup asks before replacing an existing plugin. These are manual installs and do not create [Workshop](../docs/WORKSHOP.md) ownership records.

## Updates and maintenance

| Choice | What happens |
| --- | --- |
| Automatically check for Kerosene updates | Sets `update_check` in `mods\Kerosene\settings.ini`. Kerosene checks for a release at game startup and notifies you. You choose when to install it. |
| Automatic updates for Workshop addons | Sets `workshop_auto_addons`. Off on a fresh install. Workshop needs its own consent and startup checks enabled. Only eligible Workshop addons can update this way. |
| Manage installations → Check for updates | Contacts the public ACDevkit/Kerosene GitHub release endpoint. If a newer supported release exists, Setup compares the release checksum list with the GitHub asset digests. Choose Update to review the newer package. |
| Update | Offers recognised copies older than the selected release. Setup checks the ZIP against its SHA-256 before applying it. |
| Repair | Restores missing or changed package files when the installed version matches the selected release. If the main ASI is missing, use Install. |
| Uninstall | Keeps personal settings, addons and changed data. Removes matching managed files and preserves shared dependencies. Without a receipt it can remove only an exact match of the selected stock ASI. |

A mixed checkbox keeps each copy’s current preference. **Back** keeps edited choices for the same locations. If you change the selected folders or their settings change outside Setup, review the options again. Addon-only mode leaves both preferences untouched. Setup does not add a scheduled task, install a service or sign you up for Workshop.

Setup saves its receipts, original loaders and backup indexes under `%LOCALAPPDATA%\Kerosene\Setup`. A full install also updates the upstream `installs.txt` list one level up. Each backup's `files.txt` maps numbered backups to original paths and before/after hashes. Keep this private as paths may include a Windows username. Cancellation and caught write errors trigger rollback. A power loss or process termination may require manual recovery from the index. Do not remove the backups before verifying the install.

## Build and check

Use Windows x64 with .NET Framework 4.8, PowerShell, Node.js 24, npm, Microsoft Edge and the GitHub CLI. From the repository root run the following.

```powershell
npm install --prefix setup/preview --no-save --no-package-lock sharp@0.35.6 playwright@1.62.1
gh release download v0.14.0-alpha --repo ACDevkit/Kerosene --pattern '*.zip' --dir dist/packages
.\setup\Build.ps1 -Test
```

The build verifies both pinned archives, packages the standalone HTML, renders the sunset locally, then uses the Framework C# compiler to embed the original ZIPs and artwork in the Windows executable. The EXE, HTML and checksums go to `dist`. The compiled test binary and test screenshots are local only. For preview development run `node setup/preview/package.cjs` and `node setup/preview/check.cjs`.

The desktop checks use disposable fixtures and synthetic plugins. They cover the native wizard, install layouts, preservation, consent, conflict handling, rollback, version checks and uninstall. They never start an emulator. To separately exercise live, read-only detection or the public release lookup, use `dist\SetupTests.exe --detect` or `dist\SetupTests.exe --release-check`.

Kerosene artwork and code © ACDevkit and contributors. See the [MIT licence](../LICENSE), [third-party notices](../release/THIRD-PARTY.txt) and the original licences bundled with each release package.
