# MacroPro

Windows edit macro for Fortnite. Hold a select key to drag a build edit, then release to confirm with the edit key. A Win32 window sets the keys and delays, and profiles are saved as JSON.

Using input automation in Fortnite can break Epic's rules and risk a ban. Use it only where you accept that.

## Requirements

- Windows 10 or later
- [CMake](https://cmake.org/) 3.20 or newer
- Visual Studio 2022 with the **Desktop development with C++** workload

CMake downloads [nlohmann/json](https://github.com/nlohmann/json) the first time you configure the project. You need a network connection for that step.

## Build

From this folder:

```bat
cmake -S . -B build -A x64
cmake --build build --config Release
```

The executable is `build\Release\MacroPro.exe`.

The app asks for administrator rights on launch. Fortnite runs elevated, and the macro has to send input at the same level.

## Use

1. Start `MacroPro.exe` and accept the UAC prompt.
2. Click **Start Hook**. Status changes from Stopped to running.
3. Hold the select binding to run the drag edit. Default is **P**.
4. Release it. The macro scrolls, holds the select input while you drag, then taps the edit key to confirm. Default edit key is **E**.
5. Press the toggle key to turn the macro on or off without stopping the hook. Default is **F8**.

**Save**, **Load**, and **Reset** manage profiles. On startup the app loads `%LOCALAPPDATA%\MacroPro\Profiles\default-profile.json` when that file exists. Other profiles in that folder can be opened from **Load**.

## Defaults

| Setting | Default |
| --- | --- |
| Edit key | E |
| Toggle key | F8 |
| Select binding | Keyboard, P |
| Drag delay | 8 ms |
| Release delay | 6 ms |
| Confirm hold | 22 ms |
| Edit presses | 1 |
| Gap between edit presses | 20 ms |

Set **Edit presses** to 2 for a reset-edit (confirm, then open and reset). **Tap / hold mode** treats a short press as a tap instead of a drag. **Post-edit switch** presses another key after the confirm. **Edit verification** checks a screen pixel color before accepting the confirm.

Turn on **Debug** to print timing lines in the log box.
