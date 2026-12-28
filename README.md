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


## Custom GameSpy server

An explicit custom server takes precedence over the OpenSpy/SpyNode default.
For an isolated staging test, use:

```ini
[Network]
UseCustomServer=1
ServerHost=nodespy.net

[SpyNode]
Enabled=0
FastJoin=0
```

Configure the selected hostname to resolve directly to the intended game server.
The hook accepts dotted ASCII DNS names up to **11 characters**, with no URL
scheme, port, slash, IP literal, trailing dot, or whitespace. This is a
conservative limit based on the existing executable patch, not the DNS maximum.
An invalid explicit custom target is replaced by `bad.invalid`; the hook does
not silently redirect the test client to the production server. Check
`am2hook.log` for the selected domain or invalid/failed patch message (enable
`EnableLogFile=1` in `[Debug]`).

With `UseCustomServer=0` or absent, the defaults are unchanged:
`[SpyNode] Enabled=1` selects `spynode.net`; otherwise `openspy.net`.
The SpyNode switch also independently enables opt-in experimental features.
Keep experimental navigation disabled while testing basic multiplayer.
The existing executable version assumptions still apply.

### Network diagnostics (test branch only)

Enable `TraceNetwork=1` in `[Network]` and `EnableLogFile=1` in
`[Debug]`, then restart the game and attempt Internet multiplayer. In
`am2hook.log`, look for `[NetTrace]` lines. These report hostname-field
readback before/after the patch, how many existing executable Winsock import
slots were hooked, startup/socket results, resolver/connection results, and
up to 100 UDP destinations. No payloads are logged. Calls resolved dynamically
or from other modules may not be visible; zero imported slots or an absence
of a trace is not proof that no network calls happened. Turn tracing off after
the diagnostic run. The tracing hooks forward to the original functions and
preserve their Winsock error values; this is an untested diagnostic build.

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

Enter Internet multiplayer normally, choose Join Specific Game, enter a placeholder if required and submit. The hook substitutes the startup lobby name at the native hostname search call. Select the intended result manually. Only ASCII letters, digits, spaces and hyphens, maximum 32 characters, are supported. Native search is substring-based; duplicate names can occur. Password-protected lobbies still require normal game interaction. Without the option, the normal search and default OpenSpy endpoints are unchanged. With SpyNode enabled and no explicit custom target, the four existing GameSpy hostname patches use spynode.net instead.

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
