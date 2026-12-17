# mc2hook-spynode v0.1.0 — Experimental Preview

Windows x86 preview of the SpyNode fork of mc2hook for Midnight Club II PC.

- Opt-in SpyNode multiplayer server support.
- Experimental lobby search, exact-name selection and frontend navigation.
- Optional per-user Windows protocol registration via SpyNodeJoin.exe for spynode:// links.
- Includes dinput8.dll, SpyNodeJoin.exe, README, upstream license and SHA-256 checksums.

## Installation

Back up existing DLL and INI files. Extract the DLL and launcher alongside your legally obtained compatible mc2.exe. Follow the README to enable the experimental options and register the launcher if desired. No game executable is included. The launcher is unsigned; Windows may warn before running it.

## Known limitations

Automatic navigation and joining remain experimental and may fail or require manual interaction. The launcher asks for confirmation. Lobby names must be supported ASCII names and ambiguous search results may require manual selection. FastJoin is not advertised as a supported release feature. Build and launcher parser checks are automated; live multiplayer and browser-to-game behavior still require runtime testing. Report reproducible problems with sanitized logs.
