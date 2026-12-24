<p align="center">
  <a href="https://simbaproduz.com"><img src=".github/logo.png" width="128" alt="SIMBAproduz"></a>
</p>

<h1 align="center">SMB Display</h1>

<p align="center">
  <strong>Move the cursor where your screens actually meet.</strong><br>
  Mark the part of your monitor hidden by your laptop and snap windows into the space you can see.
</p>

<p align="center">
  <a href="#build-from-source"><img src="https://img.shields.io/badge/v0.5.0-ff1b8d?style=flat-square" alt="Preview 0.5.0"></a>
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

If your laptop hides part of the monitor behind it, draw its outline on the map. The cursor can cross the top or either side in both directions. To snap a window, hold **Shift**, drag its title bar and release the mouse over a [highlighted zone](docs/media/zona.png). Then release Shift.

### New in 0.5.0

- **[Reconhecer minha mesa](docs/media/mesas.png)** builds a new desk from visible window frames. When the windows outline an opening along the bottom, the editor suggests a laptop position there. Review the preview before saving.
- **Mesas** stores up to 16 desk versions. Each has its own crossings, cursor settings and [zone profiles](docs/media/perfis.png). Duplicate a desk before rearranging it. [Anchored zones](docs/media/encaixe.png) can follow the laptop.
- **[Telas extras](docs/media/telas.png)** connects a TV or another monitor to an edge of the main pair. Choose an exit region, return through the opposite edge and draw zones on the extra screen. Your desk stays available when you disconnect the TV.
- **[Capturas](docs/media/capturas.png)** copies a rectangle or the visible area of a window to the clipboard. You can assign an alternative shortcut to a programmable button in your mouse software.

## Build from source

Version 0.5.0 is a source preview. To build it, use **Windows 11 x64**, **PowerShell 7** and **Visual Studio 2022** with the **Desktop development with C++** workload, MSVC x64 and the Windows SDK.

Extract the source ZIP. Open PowerShell in the directory containing `VERSION` and run the following command.

```powershell
pwsh -NoProfile -File .\tools\build.ps1 -Rebuild
```

The script builds the project and runs the tests. Once you see **PASS** and the build finishes, open `build\Release\SMBDisplay.exe`. For daily use, copy the executable to a writable folder where it can save settings.

## First run

The interface is in Brazilian Portuguese. The names below match the controls in the app.

1. Choose **Extend** in Windows. A fresh manual launch starts paused.
2. In **Opções**, check the rear screen (**Atrás**) and laptop (**À frente**). Adjust the striped rectangle on the map or select **Reconhecer minha mesa** and review the suggested layout.
3. If you have another monitor, choose the route under **Telas extras**. Attach it to the rear screen to keep all three laptop crossings.
4. Press **P** to simulate crossings with the green dot. Press **P** again to leave the simulation.
5. Click **Salvar e ativar** (Save and enable). The app checks the emergency shortcut and the tray icon turns green. **Só salvar** keeps routing paused. When editing an active desk, use **Salvar e voltar** to resume.

> **Press Ctrl + Alt + Shift + F10 to pause immediately.** This stops both cursor routing and window snapping, even during a trial.

### Shortcuts

| Default shortcut | Action |
| --- | --- |
| **Ctrl + Alt + F8** | Open **Editar mesa** to edit the laptop and window zones together |
| **H** or **N** in the editor | Select the laptop or draw a zone |
| **M** or **T** in the editor | Manage desk versions or extra screens |
| **Print Screen** or **Ctrl + Alt + F9** | Drag a rectangle to copy it |
| **Shift + Print Screen** or **Ctrl + Alt + Shift + F9** | Pick a visible window or menu |
| **Esc** or right-click during a capture | Cancel the capture |
| **Ctrl + Z** or **Ctrl + Y** | Undo or redo a change to the map |
| **Ctrl + Alt + Shift + 1 to 9** | Send the active window to a numbered zone |
| **Ctrl + Alt + Shift + 0** | Restore the previous window position when available |

Photo shortcuts work with the desk active and the editor closed. Paste with **Ctrl + V**. If Windows reserves Print Screen, use the alternative shortcut. To use a programmable mouse, assign **Ctrl + Alt + F9** to a button and hold **Shift** while pressing it to select a window.

Click the tray icon to reopen the editor. Closing it can resume a previously active session after safety checks. To launch at sign-in, select **Iniciar com o Windows**. To enable cursor routing on a recognized setup at sign-in, also select **Ativar o cursor na mesa reconhecida**. Turn off startup before moving the folder.

## Compatibility and privacy

SMB Display works with a main pair and additional displays. It runs locally without PowerToys, a background service, a custom driver or an account. Settings and profiles live next to the executable. [Data and privacy](PRIVACY.md#english)

Some apps require a larger window or handle dragging themselves. In Windows Terminal, drag the empty area next to the tabs. For elevated terminals, **Reabrir como administrador** requests Windows consent and elevates the entire app. Pause routing in games that confine the cursor. The full-screen pause setting is under **Opções**. Mixed DPI and monitor reconnection still need testing on more systems.

[Technical guide in Portuguese](docs/OPERACAO.md) · [Contributing and tests](CONTRIBUTING.md#english) · [MIT license](LICENSE) · [Brand and credits](NOTICE.md#english)

---

<p align="center">Made by <a href="https://simbaproduz.com"><strong>SIMBAproduz</strong></a></p>
