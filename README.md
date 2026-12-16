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

Extract SpyNodeJoin.exe and dinput8.dll from the build artifact alongside mc2.exe. Enable the previously documented SpyNode search, auto-selection and navigation options in mc2hook.ini.

Double-click SpyNodeJoin.exe in File Explorer and confirm registration. No PowerShell, execution policy changes or administrator privileges are required. Double-click it again to remove registration if desired. Existing registration from the previous script for the same installation is recognized; another installation's registration is not overwritten.

Test by opening this address in your browser or Windows Run:

```text
spynode://join/mclub2pc/SpyNode%20QR2%20Test
```

Replace the name with an active lobby name, percent-encoding spaces. Accept the launcher confirmation. The browser may also request permission to open the application. The launcher invokes only mc2.exe in its own installation folder, without a shell. It accepts ASCII letters, digits, spaces and hyphens (1–32 characters, no leading or trailing spaces). It does not change the INI or download anything. Windows SmartScreen may still warn about unsigned executables.

The launcher parser self-tests run in CI; registration and browser-to-game behavior require Windows runtime testing.

### Experimental FastJoin (test branch only)

Keep the existing SpyNode automatic navigation options enabled and add `FastJoin=1` to [SpyNode]. This initial test skips the host-name dialog after native Internet login has completed. It sets the same hostname variable and specific-search flag as the native submit handler (0x42AD0C–0x42ADBA), then queues the native lobby list. It does not call -netjoin, skip profile or login initialization, or bypass NAT negotiation. If prerequisites are missing before the screen transition it uses the original auto-navigation path. If the experimental transition fails after it is queued, restart with FastJoin=0. Test with the same exact lobby name and compare the am2hook.log trace and elapsed time. No runtime verification yet.

### FastJoin v2 (experimental)

FastJoin=1 now enables the required search, selection and navigation hooks even if their individual flags are disabled. Keep Enabled=1. AutoSelectProfile and TraceFrontend remain independent. With a saved or explicitly configured ASCII nickname (1–16 letters, digits, underscores or hyphens), FastJoin attempts the game's native direct Internet login role, skipping the nickname screen. Other names, missing prerequisites or special online-service states retain normal navigation. Native login and NAT negotiation remain intact. If a transition fails after submission, restart with FastJoin=0 and the previous individual flags enabled. Test branch only; do not merge before runtime validation.

### FastJoin v3 (experimental, based on v2)

Set FastJoin=1 and FastJoinEarlyLogin=1 under [SpyNode] to test direct queuing of the native login screen as soon as the main menu is active and has completed its first native update, without waiting for its confirmation button. The profile flow and main-menu stack entry are deliberately retained because native login pops back to that menu. The existing nickname validation and native login remain in use. If prerequisites are unavailable before queuing, v2 navigation is retained. If the experimental transition fails afterward, restart with FastJoinEarlyLogin=0 (the default). TraceFrontend=1 enables additional screen-queue timing; Join timing entries measure milliseconds since hook installation, not process creation or confirmed peer connectivity. Compare several runs with early login disabled and enabled using the same profile and lobby. No measured speedup or runtime success claimed yet.

### FastJoin v4 login diagnostics (experimental)

Add FastJoinLoginTiming=1 with FastJoin=1 and optionally FastJoinEarlyLogin=1. The four checked call sites measure native pre-login animation completion, network login entry/return, the native connected-success path and post-login animation completion. These diagnostics do not alter timers, network state or login behavior. No nickname contents are logged. If the native path uses a different login mechanism or fails, some entries may be absent. Compare the elapsed stages to identify avoidable animation time before attempting acceleration. Based on the v3 test branch; do not merge before runtime validation.

### FastJoin v5 (experimental)

Set FastJoinLoginAnimations=1 to attempt acceleration of the two local login animations. The original animation update at 446390 is used to complete each animation after adjusting its start time; the network state and native success/pop path are unchanged. Only a confirmed successful login's exit animation is eligible. The two career/main-menu transitions remain unchanged for this test. Set FastJoinLoginAnimations=0 to restore v4 behavior. Compare timings from the same lobby and verify normal multiplayer operation. No runtime validation yet.

### FastJoin v6 (experimental)

Use the v5 INI settings unchanged. The native success handler at 43D757 invokes 446290 on login+DC, initializing animation state 1, not 2. Correct the post-login guard and attempt completion immediately after native success setup, with the existing successful-object and connected-state checks. Preserve the normal pop and main-menu stack for this test; direct replacement of the login screen needs separate stack-lifecycle verification. Compare timing entries and verify multiplayer interaction. Set FastJoinLoginAnimations=0 to restore the v4 animation behavior.

### FastJoin v7 (experimental)

Add FastJoinDirectSearch=1 to the v6 configuration. At the verified native login pop call (43E0A5), after successful login and native state 7, prepare the existing specific-search mode using the main menu object. Preserve the original pop and append the search request to the engine's native transition FIFO, rather than modifying the stack. This attempts to avoid waiting for a main-menu update; it does not guarantee the engine will suppress the intermediate menu animation. Failed prerequisites retain v6 navigation. Restart with FastJoinDirectSearch=0 if the queued transition fails. Test joining, leaving the lobby, normal menu navigation and login failure. No runtime validation yet.
