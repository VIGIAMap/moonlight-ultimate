# Moonlight Ultimate update package contract

The GitHub Release checker reports a newer stable release and can download a compatible package when GitHub exposes a SHA-256 asset digest. The current build workflow uploads ZIPs as workflow artifacts; a separate tag/release publishing workflow is still required to attach them to GitHub Releases.

## Package format

Publish one ZIP per supported Windows architecture:

- `MoonlightUltimate-win-x64.zip`
- `MoonlightUltimate-win-arm64.zip`

Each ZIP must contain a `payload/` directory whose contents mirror the application install directory. Do not include user settings, pairing certificates, logs, saves, caches, or other user data.

Publish a `SHA256SUMS.txt` asset beside the ZIP. Each line must use the standard format:

```text
<64-character SHA256>  MoonlightUltimate-win-x64.zip
<64-character SHA256>  MoonlightUltimate-win-arm64.zip
```

The updater must select the asset matching `QSysInfo::buildCpuArchitecture()`, download it over HTTPS, verify the SHA-256 from the release manifest, and only then invoke the helper.

## Windows helper

`scripts/update-windows.ps1` accepts a downloaded ZIP, an independently obtained expected SHA-256, and the installation directory. It verifies the hash before touching the installation, stages the payload, backs up files that will be replaced, and restores those files if a copy fails.

The helper accepts the original client process ID and waits up to 120 seconds for that process to exit before replacing files; if it does not exit, installation is cancelled. It then starts the updated `Moonlight.exe` and checks that the process remains alive for five seconds. If startup fails, it restores the backed-up files. The caller must launch PowerShell with an argument list (not a concatenated command string) and must not report success until the helper exits with code 0.

## Security and release requirements

- Protect the GitHub release workflow and signing secrets.
- Sign the Windows executable and installer with the project's code-signing certificate.
- Verify Authenticode signatures after extraction and before replacement.
- Never trust a checksum downloaded from an unrelated URL; fetch it from the same HTTPS release and bind it to the selected asset name.
- Do not silently install prereleases in the stable channel.
- Keep user data outside the payload.
- Keep the existing browser-based update flow until release assets, checksum generation, signing, and Windows integration tests are in place.
