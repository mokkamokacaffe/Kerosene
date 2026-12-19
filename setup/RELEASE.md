**Windows x64 community preview** · Bundles [Kerosene 0.14.0-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.14.0-alpha) for offline story mode.

[Download Kerosene Setup](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.exe) · [Download the interactive HTML preview](https://github.com/mokkamokacaffe/Kerosene/releases/download/setup-v0.1.0/Kerosene-Setup.html) · [Read the guide](https://github.com/mokkamokacaffe/Kerosene/tree/setup-v0.1.0/setup)

Close your emulator and choose **Install Kerosene**. Select your locations, add any trusted plugins and review the changes. If you already have a custom menu, back it up before replacing it with the upstream build.

- **Install addons only** keeps the existing menu and settings. Drop extracted addon folders into Setup or put one folder per plugin in `Addons` beside the EXE and click **Find nearby**.
- **Keep Kerosene up to date** enables release notices in game. You choose when to install a new version. Eligible Workshop addons have a separate automatic update checkbox.
- **Manage installations** checks for updates, repairs files and removes Kerosene while keeping personal data.

This is an unsigned test build for .NET Framework 4.8. Verify downloads against the attached SHA-256 file. The HTML preview runs locally in a browser and simulates all changes.

49 Windows checks passed using disposable emulator folders. The offline browser checks covered installation, maintenance, addon trust, conflicts, cancellation and rollback. Live gameplay and third-party plugin compatibility still need player testing.
