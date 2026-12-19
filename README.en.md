<p align="center">
  <a href="https://simbaproduz.com"><img src=".github/logo.png" width="128" alt="SIMBAproduz"></a>
</p>

<h1 align="center">SMB Display</h1>

<p align="center">
  <strong>Move the cursor where your screens actually meet.</strong><br>
  Mark the part of your monitor hidden by your laptop and snap windows into the space you can see.
</p>

<p align="center">
  <a href="#build-from-source"><img src="https://img.shields.io/badge/v0.4.0-ff1b8d?style=flat-square" alt="Preview 0.4.0"></a>
  <img src="https://img.shields.io/badge/Windows-11%20x64-27669e?style=flat-square" alt="Windows 11 x64">
  <a href="src"><img src="https://img.shields.io/badge/C%2B%2B20-Win32-5346aa?style=flat-square" alt="C++20 and Win32"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/MIT-168565?style=flat-square" alt="MIT license for the code"></a>
</p>

<p align="center">
  <a href="https://github.com/smbprdz/smb-display/archive/refs/heads/main.zip" title="Download the source code as a ZIP file"><strong>Source ZIP</strong></a> ·
  <a href="#build-from-source">Build</a> ·
  <a href="#first-run">First run</a> ·
  <a href="README.md">Português</a>
</p>

<p align="center">
  <img src="docs/media/passagens.gif" width="920" alt="A green dot leaves the laptop through the left edge, comes back, crosses the top edge in both directions and repeats the trip on the right. Window zones surround the laptop.">
</p>
<p align="center"><sub>The green dot is the simulated cursor. The editor is rendering a sample two-screen setup. <a href="docs/media/mesa.png">View still image</a></sub></p>

## One map for the whole desk

Put a laptop in front of a TV and it hides the bottom of the picture. You still have room to work on either side and above the laptop. Draw its outline once in SMB Display and use that same map to move your cursor and arrange windows.

- **Cross three edges in either direction.** Move off the left, right or top edge of the laptop and back again. Tune each crossing and the relative cursor speed.
- **Hold Shift to snap.** [Draw zones](docs/media/zona.png) where the screen is visible. Hold **Shift**, drag a window by its title bar and release the mouse over the highlighted zone. Then release Shift.
- **Switch layouts without recalibrating.** Save [profiles](docs/media/perfis.png) for different tasks. When you raise the laptop, [anchored zones](docs/media/encaixe.png) can follow the new outline. The editor flags conflicts and preserves your layouts.

## Build from source

Version 0.4.0 is a source preview. To build it, use **Windows 11 x64**, **PowerShell 7** and **Visual Studio 2022** with the **Desktop development with C++** workload, MSVC x64 and the Windows SDK.

Extract the source ZIP. Open PowerShell in the directory containing `VERSION` and run the following command.

```powershell
pwsh -NoProfile -File .\tools\build.ps1 -Rebuild
```

The script builds the project and runs the tests. Once you see **PASS** and the build finishes, open `build\Release\SMBDisplay.exe`. For daily use, copy the executable to a writable folder where it can save settings.

## First run

The interface is in Brazilian Portuguese. The names below match the controls in the app.

1. Set the displays to **Extend** in Windows. A fresh manual launch starts with cursor routing paused.
2. In **Opções** (Options), check the rear display (**Atrás**) and the laptop (**À frente**). Drag the striped rectangle and resize its edges to cover the part of the rear screen hidden by the laptop.
3. Press **P** and drag the green dot across the three edges. Press **P** again to exit simulation.
4. Hold **Ctrl + Alt + Shift + F10** briefly. Once the footer confirms the emergency shortcut, choose **Teste real 15 s** to try the real cursor for 15 seconds.
5. Choose **Aplicar tudo** (Apply all). To keep routing active, open the system tray menu and choose **Ativar cursor** (Enable cursor). The icon turns green.

> **Press Ctrl + Alt + Shift + F10 to pause immediately.** This stops both cursor routing and window snapping, even during a trial.

### Shortcuts

| Default shortcut | Action |
| --- | --- |
| **Ctrl + Alt + F8** | Open **Editar mesa** to edit the laptop and window zones together |
| **H** or **N** in the editor | Select the laptop or draw a zone |
| **Ctrl + Z** or **Ctrl + Y** | Undo or redo a change to the map |
| **Ctrl + Alt + Shift + 1 to 9** | Send the active window to a numbered zone |
| **Ctrl + Alt + Shift + 0** | Restore the previous window position when available |

Click the tray icon to reopen the editor. Closing it can resume a previously active session after safety checks. To launch at sign-in, select **Iniciar com o Windows**. To enable cursor routing on a recognized setup at sign-in, also select **Ativar o cursor na mesa reconhecida**. Turn off startup before moving the folder.

## Compatibility and privacy

SMB Display handles one pair of displays at a time. It runs locally without PowerToys, a background service, a custom driver or an account. Settings and profiles live next to the executable. [Data and privacy](PRIVACY.md#english)

Some apps require a larger window or handle dragging themselves. In Windows Terminal, drag the empty area next to the tabs. Elevated windows may refuse placement. Keep the app paused for games that capture the mouse exclusively. Mixed DPI and monitor reconnection still need testing on more systems.

[Technical guide in Portuguese](docs/OPERACAO.md) · [Contributing and tests](CONTRIBUTING.md#english) · [MIT license](LICENSE) · [Brand and credits](NOTICE.md#english)

---

<p align="center">Made by <a href="https://simbaproduz.com"><strong>SIMBAproduz</strong></a></p>
