**Kerosene Setup 0.1.0 · Windows x64 · 20 December 2026**

Install [Kerosene 0.14.0-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha) and ViceHook for offline story mode, or add plugins to a copy you already use. This refresh updates the wizard and interactive preview. The bundled version of Kerosene stays the same.

[Download the Windows installer](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.exe) · [Try the offline HTML preview](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.html) · [Read the guide](https://github.com/mokkamokacaffe/Kerosene/tree/feature/windows-setup/setup) · [SHA-256 checksums](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/SHA256SUMS.txt)

### Choose what to install

- **Install Kerosene** sets up one or more emulator folders. Close the game first. You can add trusted plugins before reviewing the file changes.
- **Install addons only** keeps your current menu and settings. Use this option if you want to keep a custom build. Drop extracted addon folders into Setup or place them in an `Addons` folder beside the EXE and choose **Find nearby**.
- **Manage installations** lets you update, repair or remove Kerosene. Setup now explains which copies qualify for each action.

### What changed

- **Search again** remembers manually added folders and rechecks each selection. **Back** keeps your update choices when the folders and their settings are unchanged.
- **Automatically check for Kerosene updates** shows a notice in game. You decide when to install. Eligible Workshop addons have a separate automatic update option.
- Step counts now follow the task you selected. The preview includes examples of mixed settings, conflicts and rollback.

### Testing and requirements

This unsigned community preview requires Windows x64 and .NET Framework 4.8. Back up custom builds before replacing them with the upstream release. The HTML preview simulates setup in your browser.

All 66 Windows checks passed using disposable folders. The offline browser checks passed. A player confirmed the wizard opened, displayed the Kerosene artwork and detected a local addon. In-game addon loading remains unverified.

The refreshed EXE has SHA-256 `58771b2650bc4615fdbe1bc9aeafc8e34c134099c707057e05d93f72ca19f7fb`.
