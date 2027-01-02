param(
    [Parameter(Mandatory = $true)][string]$PackagePath,
    [Parameter(Mandatory = $true)][string]$ExpectedSha256,
    [Parameter(Mandatory = $true)][string]$InstallDirectory,
    [Parameter(Mandatory = $true)][int]$ProcessId,
    [string]$ExecutableName = "LuarPlay.exe",
    [string]$CompanionScriptPath = "",
    [switch]$InstallSunshine,
    [switch]$AutoConfigSunshine,
    [switch]$InstallTailscale
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$logPath = Join-Path ([System.IO.Path]::GetTempPath()) "LuarPlay-update-last.log"
try {
    "[" + (Get-Date -Format "o") + "] Luar Play Windows updater started (PID=$PID, TargetPID=$ProcessId, Install='$InstallDirectory')" |
        Set-Content -LiteralPath $logPath -Encoding UTF8
} catch {}

function Write-UpdateLog([string]$Message) {
    try {
        "[" + (Get-Date -Format "o") + "] " + $Message | Add-Content -LiteralPath $logPath -Encoding UTF8
    } catch {}
}

function Show-UpdateFailureDialog([string]$Message) {
    try {
        Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop
        [System.Windows.Forms.MessageBox]::Show(
            ($Message + "`r`n`r`nLog: " + $logPath),
            "Luar Play - Atualizacao",
            [System.Windows.Forms.MessageBoxButtons]::OK,
            [System.Windows.Forms.MessageBoxIcon]::Error
        ) | Out-Null
    } catch {}
}

function Fail([string]$Message, [switch]$ShowDialog) {
    Write-UpdateLog ("ERROR: " + $Message)
    if ($ShowDialog) {
        Show-UpdateFailureDialog $Message
    }
    Write-Error $Message
    exit 1
}

if (-not (Test-Path -LiteralPath $PackagePath -PathType Leaf)) {
    Fail "Update package not found: $PackagePath" -ShowDialog
}
if ($ExpectedSha256 -notmatch '^[A-Fa-f0-9]{64}$') {
    Fail "Expected SHA-256 is invalid." -ShowDialog
}

$package = (Resolve-Path -LiteralPath $PackagePath).Path
$install = [System.IO.Path]::GetFullPath($InstallDirectory)
$actualHash = (Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash
if ($actualHash -ne $ExpectedSha256.ToUpperInvariant()) {
    Fail "SHA-256 verification failed. Installation was not changed." -ShowDialog
}
Write-UpdateLog "SHA-256 verified OK ($actualHash)"

if (-not (Test-Path -LiteralPath $install -PathType Container)) {
    Fail "Install directory does not exist: $install" -ShowDialog
}

# Wait safely for the parent process to exit (avoids races if it already exited during UAC).
$waitDeadline = (Get-Date).AddSeconds(120)
while ($true) {
    $running = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
    if (-not $running) {
        break
    }
    if ((Get-Date) -ge $waitDeadline) {
        Fail "Luar Play did not exit within 120 seconds. Installation was cancelled." -ShowDialog
    }
    Start-Sleep -Milliseconds 250
}
Start-Sleep -Milliseconds 500
Write-UpdateLog "Target process $ProcessId exited cleanly."

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("MoonlightUltimate-" + [guid]::NewGuid().ToString("N"))
$stage = Join-Path $tempRoot "stage"
$backup = Join-Path $tempRoot "backup"
New-Item -ItemType Directory -Path $stage -Force | Out-Null
New-Item -ItemType Directory -Path $backup -Force | Out-Null

$isElevated = $false
try {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    $isElevated = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
} catch {}
Write-UpdateLog "Updater elevated=$isElevated"

try {
    Expand-Archive -LiteralPath $package -DestinationPath $stage -Force
    $payload = Join-Path $stage "payload"
    if (-not (Test-Path -LiteralPath $payload -PathType Container)) {
        Fail "Package layout invalid: expected payload directory." -ShowDialog
    }

    $files = Get-ChildItem -LiteralPath $payload -File -Recurse
    if ($files.Count -eq 0) {
        Fail "Package payload is empty." -ShowDialog
    }

    # Validate the executable before touching the current installation (supports legacy Moonlight.exe payloads).
    $stagedExecutable = Join-Path $payload $ExecutableName
    if (-not (Test-Path -LiteralPath $stagedExecutable -PathType Leaf)) {
        if (Test-Path -LiteralPath (Join-Path $payload "Moonlight.exe") -PathType Leaf) {
            $ExecutableName = "Moonlight.exe"
            $stagedExecutable = Join-Path $payload $ExecutableName
        } else {
            Fail "Package payload does not contain the expected application executable." -ShowDialog
        }
    }

    # Bound expanded payload size to reduce decompression-bomb risk.
    $expandedBytes = ($files | Measure-Object -Property Length -Sum).Sum
    if ($expandedBytes -gt 2GB) {
        Fail "Expanded update payload exceeds the 2 GB safety limit." -ShowDialog
    }

    # Refuse path traversal and only replace files present in the payload.
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($payload.Length).TrimStart('\','/')
        $destination = [System.IO.Path]::GetFullPath((Join-Path $install $relative))
        if (-not $destination.StartsWith($install.TrimEnd('\') + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
            Fail "Package contains an unsafe path." -ShowDialog
        }
    }

    Write-UpdateLog "Staging OK ($($files.Count) files, $expandedBytes bytes). Backing up..."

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
        Write-UpdateLog "Payload copied to '$install'."
    }
    catch {
        Write-UpdateLog ("Copy failed, rolling back: " + $_.Exception.Message)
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

    if (($InstallSunshine -or $AutoConfigSunshine -or $InstallTailscale) -and
        -not [string]::IsNullOrWhiteSpace($CompanionScriptPath) -and
        (Test-Path -LiteralPath $CompanionScriptPath -PathType Leaf)) {
        try {
            Write-UpdateLog "Running optional companions setup (Sunshine=$InstallSunshine, AutoConfig=$AutoConfigSunshine, Tailscale=$InstallTailscale)..."
            $compArgs = @{}
            if ($InstallSunshine) { $compArgs["InstallSunshine"] = $true }
            if ($AutoConfigSunshine) { $compArgs["AutoConfigSunshine"] = $true }
            if ($InstallTailscale) { $compArgs["InstallTailscale"] = $true }
            & $CompanionScriptPath @compArgs | Out-Null
            Write-UpdateLog "Optional companions setup finished."
        } catch {
            Write-UpdateLog ("Optional companions setup warning (Luar Play update kept): " + $_.Exception.Message)
        }
    }

    try {
        $procName = [System.IO.Path]::GetFileNameWithoutExtension($ExecutableName)
        if ($isElevated) {
            # Relaunch de-elevated via explorer.exe when the updater ran as Administrator.
            Write-UpdateLog "Relaunching de-elevated via explorer.exe: $executablePath"
            Start-Process -FilePath "explorer.exe" -ArgumentList ('"' + $executablePath + '"') | Out-Null
            $launched = $false
            for ($i = 0; $i -lt 16; $i++) {
                Start-Sleep -Milliseconds 500
                if (Get-Process -Name $procName -ErrorAction SilentlyContinue) {
                    $launched = $true
                    break
                }
            }
            if (-not $launched) {
                Write-UpdateLog "explorer.exe relaunch not detected; falling back to direct Start-Process."
                $started = Start-Process -FilePath $executablePath -WorkingDirectory $install -PassThru
                Start-Sleep -Seconds 3
                $started.Refresh()
                if ($started.HasExited) {
                    throw "Updated application exited during startup."
                }
            }
        } else {
            Write-UpdateLog "Relaunching directly: $executablePath"
            $started = Start-Process -FilePath $executablePath -WorkingDirectory $install -PassThru
            Start-Sleep -Seconds 4
            $started.Refresh()
            if ($started.HasExited) {
                throw "Updated application exited during startup."
            }
        }
    }
    catch {
        Write-UpdateLog ("Startup failed, rolling back: " + $_.Exception.Message)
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

    Write-UpdateLog "Update installed and application startup confirmed."
    Write-Output "Update installed and application startup confirmed."
}
catch {
    $errMsg = $_.Exception.Message
    Write-UpdateLog ("FATAL: " + $errMsg)
    Show-UpdateFailureDialog ("Falha ao atualizar o Luar Play: " + $errMsg)
    Write-Error $errMsg
    exit 1
}
finally {
    Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
    try {
        $selfPath = $PSCommandPath
        if ($selfPath) {
            $tempDir = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\') + '\'
            $leaf = [System.IO.Path]::GetFileName($selfPath)
            if ($selfPath.StartsWith($tempDir, [System.StringComparison]::OrdinalIgnoreCase) -and $leaf -like "LuarPlay-update-*.ps1") {
                Remove-Item -LiteralPath $selfPath -Force -ErrorAction SilentlyContinue
            }
        }
        if (-not [string]::IsNullOrWhiteSpace($CompanionScriptPath)) {
            $tempDir = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\') + '\'
            $compFull = [System.IO.Path]::GetFullPath($CompanionScriptPath)
            $compLeaf = [System.IO.Path]::GetFileName($compFull)
            if ($compFull.StartsWith($tempDir, [System.StringComparison]::OrdinalIgnoreCase) -and $compLeaf -like "LuarPlay-companions-*.ps1") {
                Remove-Item -LiteralPath $compFull -Force -ErrorAction SilentlyContinue
            }
        }
    } catch {}
}
