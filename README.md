# mc2hook
A hook for Midnight Club 2 that allows for custom vehicles, multi-dat loading, and more

## Building
Using a recent version of the Visual Studio IDE (including Visual Studio 2022 14.39)

Note that this still requires installing parts of the [Build Tools for Visual Studio](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022) to work:

- `C++/CLI support for v143 build tools` 
- `MSVC v143 - VS 2022 C++ x64/x86 build tools`
- `C++ ATL for latest v143 build tools (x86 & x64)`
- `C++ MFC for latest v143 build tools (x86 & x64)`
- `Windows 10 SDK (10.0.18362.0)`
- `Windows Universal C Runtime`
- `C++ Build Tools core features`
- `C++ core features`


## Experimental SpyNode lobby search

This is an opt-in first step toward browser-to-game joining, not automatic joining yet. Back up your existing DLL and INI before testing. Build the Win32 DLL using the existing Visual Studio solution and install it alongside a legally obtained compatible game executable.

In mc2hook.ini:

```ini
[SpyNode]
Enabled=1
ExperimentalLobbySearch=1

[Debug]
EnableLogFile=1
```

Launch from the game directory:

```powershell
.\mc2.exe -skipintro -spynodejoin "Test Lobby"
```

Enter Internet multiplayer normally, choose Join Specific Game, enter a placeholder if required and submit. The hook substitutes the startup lobby name at the native hostname search call. Select the intended result manually. Only ASCII letters, digits, spaces and hyphens, maximum 32 characters, are supported. Native search is substring-based; duplicate names can occur. Password-protected lobbies still require normal game interaction. Without the option, the normal search and default OpenSpy endpoints are unchanged. With SpyNode enabled, the four existing GameSpy hostname patches use spynode.net instead.

Static analysis of the operator-provided executable (SHA-256 058610949fa7edb7106400b4a90e2c5233dea485da618a478565c5280b6221f2): native hostname search at 0x418470, caller at 0x4372F8; the new hook checks the original CALL bytes before installing. Native host selection routine begins at 0x436140. These are observations for this executable only, not universal addresses. No game executable is included. The existing upstream hooks still have their own version assumptions.

Test plan: compare unmodified search, valid startup name, invalid startup name, no results, multiple results, a password-protected result and a normal manual join. Record whether the log contains the SpyNode search message and the expected lobby appears. Do not use -netjoin, which entered the LAN-oriented state during operator testing.

Remaining work: identify safe frontend navigation and session selection, resolve an opaque lobby ID via a trusted SpyNode endpoint, register an explicitly installed Windows URL handler and only expose a website join button once the full flow is verified. No browser protocol is registered by this build.

### Frontend navigation diagnostics

For an opt-in diagnostic run toward fully automatic joining, add `TraceFrontend=1` to the existing `[SpyNode]` section and enable `EnableLogFile=1` in `[Debug]`. Launch with the normal `-spynodejoin "Test Lobby"` command and manually select your profile, enter Internet multiplayer, search and join an active lobby. Send the resulting am2hook.log to the developer (review it for private details before sharing). The trace records native frontend transition numbers and call sites only; it does not record typed credentials or automate any action. All 27 call instructions are checked before installation. The trace is off by default. No automatic profile selection or lobby joining is claimed in this diagnostic build.

### Experimental automatic lobby selection

Add `ExperimentalAutoSelect=1` to the existing SpyNode section (alongside Enabled and ExperimentalLobbySearch). Launch with the exact case-sensitive lobby name, select your profile, enter Internet multiplayer and submit Join Specific Game with a placeholder. When the native list reports completion, the hook attempts the game's original selection handler once if exactly one usable, non-password-protected result has that exact name. Otherwise it leaves the list for manual selection. No retries and no automatic profile/menu navigation yet. This is an untested runtime prototype; disable ExperimentalAutoSelect if anything behaves unexpectedly. Check am2hook.log for Selecting unique exact lobby match or a fallback message.

### Experimental automatic navigation

With the previous experimental search and selection options enabled, set `AutoNavigate=1` in [SpyNode]. Keep `AutoSelectProfile=0` (default) to manually choose your save profile; set it to 1 to confirm an already highlighted existing save profile only (not necessarily the last used profile). The experimental navigation uses the native menu events, not timed keyboard input. If the multiplayer name field is blank you may need to enter your nickname; optionally set `Nickname=YourName` (1–16 ASCII letters, digits, underscores or hyphens) in [SpyNode]. The game retains control of login and error screens. If any step fails, use the normal UI or disable AutoNavigate. Without a valid -spynodejoin argument no automatic navigation occurs. This prototype requires runtime testing; the existing manual search/auto-selection path remains available.


### Joining from a web link (experimental)

Extract SpyNodeJoin.exe and Register-SpyNode.ps1 from the build artifact alongside mc2.exe and the compatible SpyNode dinput8.dll. Enable the previously documented SpyNode search, auto-selection and navigation options in mc2hook.ini. In PowerShell in the game directory, inspect the registration script and run:

```powershell
.\Register-SpyNode.ps1
Start-Process 'spynode://join/mclub2pc/Test%20Lobby'
```

Replace Test%20Lobby with the exact active lobby name, percent-encoding spaces. Accept the launcher confirmation. The browser may also request permission to open the application. The launcher invokes only mc2.exe in its own installation folder, without a shell. It accepts the same ASCII letters, digits, spaces and hyphens (1–32 characters, no leading or trailing spaces) as the hook. It does not change the INI, download anything, or request administrator privileges. Registration is per Windows user; it refuses to overwrite another installation's handler. To remove it, run ` .\Register-SpyNode.ps1 -Unregister `. If PowerShell execution policy blocks the script, inspect it and follow your local policy; do not disable policy globally.

This adds the Windows side only; no website or Discord changes yet. The native hook retains its existing matching and profile-selection behavior. The launcher parser self-tests run in CI; browser-to-game behavior still needs a Windows test.
