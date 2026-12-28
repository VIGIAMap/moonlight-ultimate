param(
    [Parameter(Mandatory = $true)][string]$PackagePath,
    [Parameter(Mandatory = $true)][string]$ExpectedSha256,
    [Parameter(Mandatory = $true)][string]$InstallDirectory,
    [Parameter(Mandatory = $true)][int]$ProcessId,
    [string]$ExecutableName = "LuarPlay.exe"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

function Fail([string]$Message) {
    Write-Error $Message
    exit 1
}

if (-not (Test-Path -LiteralPath $PackagePath -PathType Leaf)) {
    Fail "Update package not found."
}
if ($ExpectedSha256 -notmatch '^[A-Fa-f0-9]{64}$') {
    Fail "Expected SHA-256 is invalid."
}

$package = (Resolve-Path -LiteralPath $PackagePath).Path
$install = [System.IO.Path]::GetFullPath($InstallDirectory)
$actualHash = (Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash
if ($actualHash -ne $ExpectedSha256.ToUpperInvariant()) {
    Fail "SHA-256 verification failed. Installation was not changed."
}

if (-not (Test-Path -LiteralPath $install -PathType Container)) {
    Fail "Install directory does not exist."
}

try {
    $running = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
    if ($running -and -not $running.WaitForExit(120000)) {
        Fail "Moonlight did not exit within 120 seconds. Installation was cancelled."
    }
}
catch {
    Fail "Could not wait for the Moonlight process to exit."
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("MoonlightUltimate-" + [guid]::NewGuid().ToString("N"))
$stage = Join-Path $tempRoot "stage"
$backup = Join-Path $tempRoot "backup"
New-Item -ItemType Directory -Path $stage -Force | Out-Null
New-Item -ItemType Directory -Path $backup -Force | Out-Null

try {
    Expand-Archive -LiteralPath $package -DestinationPath $stage -Force
    $payload = Join-Path $stage "payload"
    if (-not (Test-Path -LiteralPath $payload -PathType Container)) {
        Fail "Package layout invalid: expected payload directory."
    }

    $files = Get-ChildItem -LiteralPath $payload -File -Recurse
    if ($files.Count -eq 0) {
        Fail "Package payload is empty."
    }

    # Validate the executable before touching the current installation (supports legacy Moonlight.exe payloads).
    $stagedExecutable = Join-Path $payload $ExecutableName
    if (-not (Test-Path -LiteralPath $stagedExecutable -PathType Leaf)) {
        if (Test-Path -LiteralPath (Join-Path $payload "Moonlight.exe") -PathType Leaf) {
            $ExecutableName = "Moonlight.exe"
            $stagedExecutable = Join-Path $payload $ExecutableName
        } else {
            Fail "Package payload does not contain the expected application executable."
        }
    }

    # Bound expanded payload size to reduce decompression-bomb risk.
    $expandedBytes = ($files | Measure-Object -Property Length -Sum).Sum
    if ($expandedBytes -gt 2GB) {
        Fail "Expanded update payload exceeds the 2 GB safety limit."
    }

    # Refuse path traversal and only replace files present in the payload.
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($payload.Length).TrimStart('\','/')
        $destination = [System.IO.Path]::GetFullPath((Join-Path $install $relative))
        if (-not $destination.StartsWith($install.TrimEnd('\') + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
            Fail "Package contains an unsafe path."
        }
    }

    # Back up all destination files before replacing anything.
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($payload.Length).TrimStart('\','/')
        $destination = Join-Path $install $relative
        if (Test-Path -LiteralPath $destination -PathType Leaf) {
            $backupFile = Join-Path $backup $relative
            New-Item -ItemType Directory -Path (Split-Path -Parent $backupFile) -Force | Out-Null
            Copy-Item -LiteralPath $destination -Destination $backupFile -Force
        }
    }

    $newFiles = @()
    try {
        foreach ($file in $files) {
            $relative = $file.FullName.Substring($payload.Length).TrimStart('\','/')
            $destination = Join-Path $install $relative
            New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
            if (-not (Test-Path -LiteralPath $destination -PathType Leaf)) {
                $newFiles += $destination
            }
            Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
        }
    }
    catch {
        # Restore previous files if any copy fails.
        foreach ($newFile in $newFiles) {
            Remove-Item -LiteralPath $newFile -Force -ErrorAction SilentlyContinue
        }
        foreach ($backupFile in Get-ChildItem -LiteralPath $backup -File -Recurse) {
            $relative = $backupFile.FullName.Substring($backup.Length).TrimStart('\','/')
            $destination = Join-Path $install $relative
            New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
            Copy-Item -LiteralPath $backupFile.FullName -Destination $destination -Force
        }
        throw
    }

    $executablePath = Join-Path $install $ExecutableName
    if (-not (Test-Path -LiteralPath $executablePath -PathType Leaf)) {
        throw "Updated application executable was not found."
    }

    try {
        $started = Start-Process -FilePath $executablePath -WorkingDirectory $install -PassThru
        Start-Sleep -Seconds 5
        $started.Refresh()
        if ($started.HasExited) {
            throw "Updated application exited during startup."
        }
    }
    catch {
        foreach ($newFile in $files) {
            $relative = $newFile.FullName.Substring($payload.Length).TrimStart('\','/')
            $destination = Join-Path $install $relative
            if (Test-Path -LiteralPath $destination -PathType Leaf) {
                Remove-Item -LiteralPath $destination -Force -ErrorAction SilentlyContinue
            }
        }
        foreach ($backupFile in Get-ChildItem -LiteralPath $backup -File -Recurse) {
            $relative = $backupFile.FullName.Substring($backup.Length).TrimStart('\','/')
            $destination = Join-Path $install $relative
            New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
            Copy-Item -LiteralPath $backupFile.FullName -Destination $destination -Force
        }
        throw
    }

    Write-Output "Update installed and application startup confirmed."
}
finally {
    Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
}
