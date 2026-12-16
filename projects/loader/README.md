# XPE Bot Loader

Independent Windows x64 loader for `xpe_internal.dll`.

## Build

```powershell
cmake -S projects/loader -B build-loader -G "Visual Studio 17 2022" -A x64
cmake --build build-loader --config Release
```

The executable is `xpe_loader.exe`. It opens the same dark/amber XPE Bot
visual interface as the internal DLL, but keeps only loader-owned status:
target discovery, architecture checks, DLL path, load state and optional RPC.
It must not contain AVM/entity readers, ESP, attack tables or combat logic.

Place the independently built `xpe_internal.dll` next to it, or pass the DLL
path as the first argument.

```text
xpe_loader.exe [path-to-xpe_internal.dll] [--once|--stay]
```

The default launch shows the external loader panel and stays resident
without opening a console window. `--once` keeps the terminal-friendly
one-shot loading mode. The loader validates `Brawlhalla.exe`, its architecture
and top-level window before loading the DLL. Safe unload remains deliberately
reserved for the maintenance pass; it never performs a raw remote
`FreeLibrary`.

## Optional Discord RPC

The loader owns the optional Discord IPC client. The DLL has no Discord
runtime dependency. Set `XPE_DISCORD_CLIENT_ID` before using `--stay`:

```powershell
$env:XPE_DISCORD_CLIENT_ID = "your-discord-application-client-id"
.\xpe_loader.exe --stay
```

If no client ID or Discord IPC is available, loading still works and RPC stays
disabled. No SDK or external binary is bundled.

## Scope boundary

This project must not receive AVM/entity readers, AI decisions, ESP code,
attack tables or hitboxes. Those belong exclusively to
`projects/internal_dll`.
